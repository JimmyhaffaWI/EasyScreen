"""Internal portable backup encryption. No web endpoint or drive mutation.

The caller is responsible for authenticated requests, source writer quiescence,
and verification of independent, private staging/storage volumes. Success here
means age completed and ciphertext was synced, NOT that recovery was verified.
"""
import math
import os
import secrets
import selectors
import stat
import subprocess
import sys
import termios
import time
from pathlib import Path

from .backup_archive import stream_archive
from .backup_crypto import BackupEncryptionError, check_age
from .backup_format import EXTENSION, confirm_passphrase
from .backup_terminal import private_terminal

_ENV = {"PATH": "/usr/bin:/bin", "LC_ALL": "C"}
_ENTER = b"Enter passphrase (leave empty to autogenerate a secure one):"
_CONFIRM = b"Confirm passphrase:"
_HEADER = b"age-encryption.org/v1\n-> scrypt "
_MAX_PROMPT = 4096
# age clears its previous prompt with cursor-previous-line and erase-in-line.
# Accept only this exact terminal decoration, only before confirmation.
_CLEAR_PREVIOUS_PROMPT = b"\x1b[F\x1b[K"


def _remaining(deadline):
    remaining = deadline - time.monotonic()
    if remaining <= 0:
        raise BackupEncryptionError("Encrypted backup timed out")
    return remaining


def _wait_ready(fd, process, deadline, *, writing=False):
    with selectors.DefaultSelector() as selector:
        selector.register(fd, selectors.EVENT_WRITE if writing else selectors.EVENT_READ)
        while True:
            if process.poll() is not None:
                raise BackupEncryptionError("age exited before completing the operation")
            if selector.select(min(0.25, _remaining(deadline))):
                return


def _write_all(fd, data, process, deadline):
    view = memoryview(data)
    try:
        offset = 0
        while offset < len(view):
            _wait_ready(fd, process, deadline, writing=True)
            try:
                count = os.write(fd, view[offset:])
            except BlockingIOError:
                continue
            if count <= 0:
                raise BackupEncryptionError("Unable to write to age")
            offset += count
        return offset
    finally:
        view.release()


def _expect_prompt(master, process, expected, deadline, *, allow_clear=False):
    # Never return, log, or attach terminal contents to errors.
    received = bytearray()
    while True:
        _wait_ready(master, process, deadline)
        try:
            data = os.read(master, 1024)
        except BlockingIOError:
            continue
        if not data:
            raise BackupEncryptionError("age credential terminal closed")
        received.extend(data)
        if len(received) > _MAX_PROMPT:
            raise BackupEncryptionError("Unexpected age credential prompt")
        candidate = bytes(received).lstrip(b" \r\n\t")
        if allow_clear:
            if _CLEAR_PREVIOUS_PROMPT.startswith(candidate):
                # The escape sequence can arrive across multiple PTY reads.
                continue
            if candidate.startswith(_CLEAR_PREVIOUS_PROMPT):
                candidate = candidate[len(_CLEAR_PREVIOUS_PROMPT):].lstrip(b" \r\n\t")
        if candidate.startswith(expected):
            if candidate[len(expected):].strip(b" \r\n\t"):
                raise BackupEncryptionError("Unexpected age credential prompt")
            return
        if not expected.startswith(candidate):
            raise BackupEncryptionError("Unexpected age credential prompt")


def _send_credentials(master, slave, process, secret, deadline, *,
                      prompts=(_ENTER, _CONFIRM)):
    for prompt in prompts:
        _expect_prompt(master, process, prompt, deadline,
                       allow_clear=(prompt == _CONFIRM))
        if termios.tcgetattr(slave)[3] & (termios.ECHO | termios.ECHONL):
            raise BackupEncryptionError("Credential terminal echo is enabled")
        _write_all(master, secret, process, deadline)
        _write_all(master, b"\n", process, deadline)


class _EncryptionInput:
    """Bounded, nonblocking writer that cannot silently accept short writes."""
    def __init__(self, process, deadline):
        self.process = process
        self.deadline = deadline
        self.fd = process.stdin.fileno()
        os.set_blocking(self.fd, False)

    def write(self, data):
        return _write_all(self.fd, data, self.process, self.deadline)


def _abort(process):
    # Unbuffered stdin: closing cannot flush pending plaintext.
    if process.poll() is None:
        process.kill()
    try:
        if process.stdin is not None:
            process.stdin.close()
        if process.stdout is not None:
            process.stdout.close()
    finally:
        process.wait()


def _encrypt_to_fd(volume_root, inventory, snapshot, fd, secret,
                   *, deadline, prompt_timeout):
    dependency = check_age()
    launcher = str(Path(__file__).resolve().with_name("backup_terminal.py"))
    with private_terminal() as (master, slave):
        os.set_blocking(master, False)
        process = subprocess.Popen(
            [sys.executable, "-I", "-B", launcher,
             dependency["executable"], str(slave)],
            stdin=subprocess.PIPE, stdout=fd, stderr=slave, bufsize=0,
            close_fds=True, pass_fds=(slave,), start_new_session=True,
            env=_ENV, cwd="/")
        try:
            _send_credentials(master, slave, process, secret,
                              min(deadline, time.monotonic() + prompt_timeout))
            # Erase our mutable copy after delivery; Python/age may retain
            # other copies in memory, so this is not a secure-erasure claim.
            secret[:] = b"\0" * len(secret)
            manifest = stream_archive(volume_root, inventory, snapshot,
                                      _EncryptionInput(process, deadline))
            process.stdin.close()
            if process.wait(timeout=_remaining(deadline)) != 0:
                raise BackupEncryptionError("age encryption failed")
            os.lseek(fd, 0, os.SEEK_SET)
            if os.read(fd, len(_HEADER)) != _HEADER:
                raise BackupEncryptionError("Invalid age passphrase archive header")
            os.fsync(fd)
            return manifest
        finally:
            _abort(process)


def create_encrypted_backup(volume_root, inventory, snapshot, destination,
                            passphrase, confirmation, *, unlock_passphrase=None,
                            timeout=21600, prompt_timeout=30, same_device=False):
    """Create a new .tar.age in a private, caller-verified destination directory.

    The snapshot must already exist on approved private staging storage.
    Destination and source must be on different filesystems, but this check
    alone does not prove different physical disks. Caller must verify that
    independently. Never overwrite an existing backup. The destination
    filesystem must support atomic hard-link publication and directory fsync.
    """
    if not all(math.isfinite(t) and t > 0 for t in (timeout, prompt_timeout)):
        raise ValueError("Positive finite backup timeouts required")
    validated = confirm_passphrase(passphrase, confirmation,
                                   unlock_passphrase=unlock_passphrase)
    if not validated.isprintable():
        raise ValueError("Recovery passphrase must contain printable characters only")
    secret = bytearray(validated, "utf-8")
    del validated, passphrase, confirmation, unlock_passphrase
    output = Path(destination)
    directory_fd = fd = None
    temporary = ".backup-" + secrets.token_hex(16) + ".partial"
    created = published = complete = False
    try:
        if output.suffixes[-2:] != [".tar", ".age"] or not output.name.endswith(EXTENSION):
            raise BackupEncryptionError("Encrypted backup must use the .tar.age extension")
        directory_fd = os.open(output.parent, os.O_RDONLY | os.O_DIRECTORY |
                               os.O_NOFOLLOW)
        directory = os.fstat(directory_fd)
        if directory.st_uid != os.geteuid() or directory.st_mode & 0o077:
            raise BackupEncryptionError("Private destination directory required")
        if not same_device and directory.st_dev == inventory["source_device"]:
            raise BackupEncryptionError("Backup destination must be independent of source")
        try:
            os.stat(output.name, dir_fd=directory_fd, follow_symlinks=False)
        except FileNotFoundError:
            pass
        else:
            raise BackupEncryptionError("Backup destination already exists")
        fd = os.open(temporary, os.O_RDWR | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW,
                     0o600, dir_fd=directory_fd)
        created = True
        manifest = _encrypt_to_fd(volume_root, inventory, snapshot, fd, secret,
                                  deadline=time.monotonic() + timeout,
                                  prompt_timeout=prompt_timeout)
        size = os.fstat(fd).st_size
        if size <= len(_HEADER):
            raise BackupEncryptionError("Encrypted backup is incomplete")
        # Link only after successful age exit + file fsync. Atomic no-replace.
        # Unsupported filesystems fail closed rather than overwriting anything.
        os.link(temporary, output.name, src_dir_fd=directory_fd,
                dst_dir_fd=directory_fd, follow_symlinks=False)
        published = True
        os.unlink(temporary, dir_fd=directory_fd)
        created = False
        os.fsync(directory_fd)
        complete = True
        return {"path": output, "size_bytes": size, "manifest": manifest,
                "encrypted": True, "recovery_verified": False}
    except BackupEncryptionError:
        raise
    except (OSError, subprocess.SubprocessError, RuntimeError, ValueError):
        # Do not forward terminal contents, potentially sensitive archive
        # member names, or subprocess diagnostics into installer logs.
        raise BackupEncryptionError("Encrypted backup creation failed") from None
    finally:
        secret[:] = b"\0" * len(secret)
        try:
            if fd is not None:
                os.close(fd)
        finally:
            if directory_fd is not None:
                try:
                    if published and not complete:
                        os.unlink(output.name, dir_fd=directory_fd)
                    if created:
                        os.unlink(temporary, dir_fd=directory_fd)
                    if (published or created) and not complete:
                        os.fsync(directory_fd)
                finally:
                    os.close(directory_fd)
