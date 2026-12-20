"""Read-only verification of independently encrypted portable backups.

No formatting authorization, restore, or drive mutation occurs here.
Callers must approve the scratch directory as private encrypted storage
or RAM with no unencrypted swap, independent of the source before use.
Only the SQLite snapshot is materialized there, never the full archive.
"""
import hashlib
import math
import os
import selectors
import sqlite3
import stat
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from .backup_crypto import BackupEncryptionError, check_age
from .backup_encrypt import _ENV, _HEADER, _abort, _remaining, _send_credentials
from .backup_format import EXTENSION, validate_passphrase
from .backup_terminal import private_terminal
from .backup_verify_archive import BackupVerificationError, verify_archive

_DECRYPT_PROMPT = b"Enter passphrase:"
_CHUNK = 1024 * 1024


def _identity(info):
    return (info.st_dev, info.st_ino, info.st_size,
            info.st_mtime_ns, info.st_ctime_ns)


def _ciphertext_digest(fd, deadline):
    digest = hashlib.sha256()
    while True:
        _remaining(deadline)
        data = os.read(fd, _CHUNK)
        if not data:
            return digest.hexdigest()
        digest.update(data)


class _DecryptedInput:
    """Read age plaintext with an operation deadline, even after child exit.

    A successful EOF alone is insufficient: the caller must also check the
    age exit status, since the final authentication check may fail at EOF.
    """
    def __init__(self, process, deadline):
        self.fd = process.stdout.fileno()
        self.deadline = deadline
        self.selector = selectors.DefaultSelector()
        os.set_blocking(self.fd, False)
        self.selector.register(self.fd, selectors.EVENT_READ)

    def read(self, size):
        while True:
            if self.selector.select(min(0.25, _remaining(self.deadline))):
                try:
                    return os.read(self.fd, size)
                except BlockingIOError:
                    continue

    def close(self):
        self.selector.close()


def _decrypt_archive(fd, snapshot_output, secret, *, deadline, prompt_timeout,
                     max_bytes, database_relative, expected_manifest, payload_sink=None, include_manifest=False):
    dependency = check_age()
    launcher = str(Path(__file__).resolve().with_name("backup_terminal.py"))
    with private_terminal() as (master, slave):
        os.set_blocking(master, False)
        process = subprocess.Popen(
            [sys.executable, "-I", "-B", launcher, dependency["executable"],
             str(slave), "decrypt"],
            stdin=fd, stdout=subprocess.PIPE, stderr=slave, bufsize=0,
            close_fds=True, pass_fds=(slave,), start_new_session=True,
            env=_ENV, cwd="/")
        stream = None
        try:
            _send_credentials(master, slave, process, secret,
                              min(deadline, time.monotonic() + prompt_timeout),
                              prompts=(_DECRYPT_PROMPT,))
            secret[:] = b"\0" * len(secret)
            stream = _DecryptedInput(process, deadline)
            result = verify_archive(stream, snapshot_output, max_bytes=max_bytes,
                                    database_relative=database_relative,
                                    expected_manifest=expected_manifest, payload_sink=payload_sink,
                                    include_manifest=include_manifest)
            if process.wait(timeout=_remaining(deadline)) != 0:
                raise BackupVerificationError("age authentication or decryption failed")
            return result
        finally:
            if stream is not None:
                stream.close()
            _abort(process)


def _check_sqlite(snapshot, deadline, required_tables):
    """Open only the verified snapshot, read-only and without WAL creation."""
    _remaining(deadline)
    with snapshot.open("rb") as stream:
        if stream.read(16) != b"SQLite format 3\0":
            raise BackupVerificationError("Invalid SQLite recovery snapshot")
    db = sqlite3.connect(snapshot.resolve().as_uri() + "?mode=ro&immutable=1",
                         uri=True, timeout=1)
    try:
        db.set_progress_handler(lambda: int(time.monotonic() >= deadline), 1000)
        db.execute("PRAGMA query_only=ON")
        db.execute("PRAGMA trusted_schema=OFF")
        db.execute("PRAGMA temp_store=MEMORY")
        rows = db.execute("PRAGMA integrity_check")
        if rows.fetchone() != ("ok",) or rows.fetchone() is not None:
            raise BackupVerificationError("SQLite recovery integrity check failed")
        tables = {row[0] for row in db.execute(
            "SELECT name FROM sqlite_master WHERE type='table'")}
        if not set(required_tables).issubset(tables):
            raise BackupVerificationError("Required intelligence tables missing")
        _remaining(deadline)
        return len(tables)
    finally:
        db.close()


def verify_encrypted_backup(backup_path, passphrase, *, staging_directory,
                            expected_manifest=None, source_device=None,
                            database_relative="easyscreen/drives.db",
                            required_tables=("events", "learn"),
                            timeout=21600, prompt_timeout=30, include_manifest=False):
    """Authenticate ciphertext, validate every payload hash, and check SQLite.

    Caller must verify the scratch directory is encrypted or safe RAM, and
    not located on the source drive (same-device check alone is inadequate).
    A successful result binds verification to the exact ciphertext SHA-256
    and opened file identity. Source-manifest comparison is optional for
    portable recovery but must be required by any future migration gate.
    No successful result is a permission to format or proof of restoration.
    """
    if not all(math.isfinite(t) and t > 0 for t in (timeout, prompt_timeout)):
        raise ValueError("Positive finite verification timeouts required")
    validate_passphrase(passphrase)
    if not required_tables:
        raise ValueError("Required intelligence tables must be specified")
    try:
        secret = bytearray(passphrase, "utf-8")
    except UnicodeEncodeError:
        raise ValueError("Invalid recovery passphrase encoding") from None
    del passphrase
    fd = stage_fd = None
    deadline = time.monotonic() + timeout
    try:
        if len(secret) > 1024:
            raise BackupVerificationError("Recovery passphrase is too long")
        path = Path(backup_path)
        if not path.name.endswith(EXTENSION):
            raise BackupVerificationError("Expected a .tar.age backup file")
        fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
        original = os.fstat(fd)
        if not stat.S_ISREG(original.st_mode) or original.st_size <= len(_HEADER):
            raise BackupVerificationError("Invalid encrypted backup file")
        if os.read(fd, len(_HEADER)) != _HEADER:
            raise BackupVerificationError("Expected an age passphrase archive")
        os.lseek(fd, 0, os.SEEK_SET)
        digest = _ciphertext_digest(fd, deadline)
        if _identity(os.fstat(fd)) != _identity(original):
            raise BackupVerificationError("Encrypted backup changed during verification")
        os.lseek(fd, 0, os.SEEK_SET)

        stage_fd = os.open(staging_directory, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW)
        stage = os.fstat(stage_fd)
        if stage.st_uid != os.geteuid() or stage.st_mode & 0o077:
            raise BackupVerificationError("Private recovery staging directory required")
        if source_device is not None and stage.st_dev == source_device:
            raise BackupVerificationError("Recovery staging must be independent of source")

        # Anchor scratch allocation and cleanup to the validated directory FD,
        # even if its path is later renamed or replaced.
        with tempfile.TemporaryDirectory(prefix=".verify-", dir="/proc/self/fd/" + str(stage_fd)) as scratch_dir:
            snapshot = Path(scratch_dir) / "snapshot.db"
            with snapshot.open("xb") as output:
                os.fchmod(output.fileno(), 0o600)
                result = _decrypt_archive(
                    fd, output, secret, deadline=deadline,
                    prompt_timeout=prompt_timeout, max_bytes=original.st_size,
                    database_relative=database_relative, expected_manifest=expected_manifest,
                    include_manifest=include_manifest)
            # Never let SQLite parse unauthenticated or manifest-mismatched data.
            if _identity(os.fstat(fd)) != _identity(original):
                raise BackupVerificationError("Encrypted backup changed during verification")
            tables = _check_sqlite(snapshot, deadline, required_tables)
        if (_identity(os.fstat(fd)) != _identity(original) or
                _identity(path.lstat()) != _identity(original)):
            raise BackupVerificationError("Encrypted backup identity changed")
        return dict(result, ciphertext_sha256=digest, size_bytes=original.st_size,
                    file_identity={"device": original.st_dev, "inode": original.st_ino,
                                   "mtime_ns": original.st_mtime_ns, "ctime_ns": original.st_ctime_ns},
                    authenticated=True, sqlite_integrity_ok=True, sqlite_table_count=tables,
                    recovery_verified=True, restore_performed=False,
                    format_authorized=False)
    except BackupVerificationError:
        raise
    except (OSError, sqlite3.Error, subprocess.SubprocessError, BackupEncryptionError,
            RuntimeError, ValueError):
        raise BackupVerificationError("Encrypted backup verification failed") from None
    finally:
        secret[:] = b"\0" * len(secret)
        try:
            if stage_fd is not None:
                os.close(stage_fd)
        finally:
            if fd is not None:
                os.close(fd)
