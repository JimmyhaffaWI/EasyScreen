"""Offline restoration of a verified age archive onto pending LUKS2/EXT4.

No tar extraction helpers, symlinks, hardlinks, special files, overwrites,
or plaintext staging outside the enrolled encrypted volume. A failed or
interrupted restore leaves the enrollment pending and keeps both backups.
"""
import contextlib
import ctypes
import hashlib
import os
import re
import secrets
import stat
import time
from dataclasses import dataclass, field
from pathlib import Path

from .backup_encrypt import _HEADER
from .backup_format import make_manifest, validate_passphrase
from .backup_jobs import _file_identity
from .backup_verify import _check_sqlite, _ciphertext_digest, _decrypt_archive
from .backup_verify_archive import _canonical_json
from .migration_identity import require_service_stopped
from .migration_proof import CopyProof
from .secure_enrollment import Enrollment, EnrollmentStore
from .secure_storage import EncryptedStorage, _local_mounts, _mount_record, _raw_volume, _validated_mapping
from .storage import MOUNT

_FLAGS = os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW | os.O_CLOEXEC
_DB = "easyscreen/drives.db"
_CHUNK = 1024 * 1024
_HEX = re.compile(r"[0-9a-f]{64}")


class RestoreError(RuntimeError):
    pass


@dataclass(frozen=True)
class RestoreReceipt:
    partuuid: str
    luks_uuid: str
    filesystem_uuid: str
    disk_sequence: int
    mapping_device: str
    mount_id: str
    ciphertext_sha256: str
    manifest_sha256: str
    member_count: int
    payload_bytes: int
    manifest: dict = field(repr=False)


def _remaining(deadline):
    if time.monotonic() >= deadline:
        raise RestoreError("Recovery operation timed out")


def _target(enrollment, mount_dir):
    if not isinstance(enrollment, Enrollment) or enrollment.state != "pending":
        raise RestoreError("Pending encrypted enrollment required")
    require_service_stopped()
    if EnrollmentStore().load() != enrollment:
        raise RestoreError("Durable pending enrollment changed")
    raw, mappings = _raw_volume(enrollment)
    session = _validated_mapping(enrollment, raw, mappings)
    row = _mount_record(_local_mounts(), mount_dir, session.device)
    if (row is None or "rw" not in row["options"] or "rw" not in row["super"] or
            not {"nodev", "nosuid", "noexec"}.issubset(row["options"]) or
            "errors=remount-ro" not in row["super"] or "data=writeback" in row["super"]):
        raise RestoreError("Verified writable encrypted EXT4 mount required")
    return raw, session, row


def _same_mount(fd, session):
    info = os.fstat(fd)
    if f"{os.major(info.st_dev)}:{os.minor(info.st_dev)}" != session.device:
        raise RestoreError("Restore target filesystem changed")
    return info.st_dev


def _parent_fd(root, relative, device):
    parts = relative.split("/")
    if any(not p or p in (".", "..") or "\x00" in p for p in parts):
        raise RestoreError("Invalid restore path")
    fd = os.dup(root)
    try:
        for component in parts[:-1]:
            child = os.open(component, _FLAGS, dir_fd=fd)
            os.close(fd)
            fd = child
            if os.fstat(fd).st_dev != device:
                raise RestoreError("Unexpected nested filesystem")
        return fd, parts[-1]
    except BaseException:
        os.close(fd)
        raise


def _set_time(fd, timestamp):
    # Existing format stores integer seconds. Never set archive-controlled
    # owners, privilege bits or world-accessible mode on private data.
    if type(timestamp) is not int:
        raise RestoreError("Invalid archive modification time")
    os.utime(fd, ns=(timestamp * 1000000000, timestamp * 1000000000))


class _StageSink:
    def __init__(self, fd, device, deadline):
        self.fd = fd
        self.device = device
        self.deadline = deadline
        self.directories = []

    def directory(self, relative, info):
        _remaining(self.deadline)
        parent, name = _parent_fd(self.fd, relative, self.device)
        try:
            os.mkdir(name, 0o700, dir_fd=parent)
            child = os.open(name, _FLAGS, dir_fd=parent)
            try:
                if os.fstat(child).st_dev != self.device:
                    raise RestoreError("Directory escaped the restore filesystem")
                os.fchmod(child, 0o700)
                os.fsync(child)
            finally:
                os.close(child)
            os.fsync(parent)
            self.directories.append((relative, info.mtime))
        finally:
            os.close(parent)

    @contextlib.contextmanager
    def file(self, relative, info):
        _remaining(self.deadline)
        parent, name = _parent_fd(self.fd, relative, self.device)
        try:
            fd = os.open(name, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW |
                         os.O_CLOEXEC, 0o600, dir_fd=parent)
            with os.fdopen(fd, "wb") as output:
                if os.fstat(output.fileno()).st_dev != self.device:
                    raise RestoreError("File escaped the restore filesystem")
                yield output
                output.flush()
                _set_time(output.fileno(), info.mtime)
                os.fsync(output.fileno())
            os.fsync(parent)
        finally:
            os.close(parent)

    def finish(self):
        for relative, timestamp in sorted(self.directories, key=lambda item: item[0].count("/"), reverse=True):
            _remaining(self.deadline)
            parent, name = _parent_fd(self.fd, relative, self.device)
            try:
                child = os.open(name, _FLAGS, dir_fd=parent)
                try:
                    _set_time(child, timestamp)
                    os.fsync(child)
                finally:
                    os.close(child)
            finally:
                os.close(parent)
        os.fsync(self.fd)


def _empty_lost_found(fd, device):
    try:
        child = os.open("lost+found", _FLAGS, dir_fd=fd)
    except FileNotFoundError:
        return False
    try:
        info = os.fstat(child)
        return info.st_dev == device and info.st_uid == 0 and not os.listdir(child)
    finally:
        os.close(child)


def _verify_tree(root_fd, manifest, *, deadline, ignore_generated_lost_found=False):
    """Independently re-read all restored files and recompute the manifest."""
    device = os.fstat(root_fd).st_dev
    entries = []
    expected_names = {member["name"] for member in manifest["members"]}

    def visit(fd, prefix=""):
        for name in sorted(os.listdir(fd)):
            _remaining(deadline)
            if (not prefix and name == "lost+found" and ignore_generated_lost_found and
                    "data/lost+found" not in expected_names and _empty_lost_found(fd, device)):
                continue
            relative = prefix + name
            if "data/" + relative not in expected_names:
                raise RestoreError("Unexpected restored file or directory")
            info = os.stat(name, dir_fd=fd, follow_symlinks=False)
            if info.st_dev != device:
                raise RestoreError("Unexpected nested filesystem in restored data")
            if stat.S_ISDIR(info.st_mode):
                child = os.open(name, _FLAGS, dir_fd=fd)
                try:
                    current = os.fstat(child)
                    if (current.st_dev, current.st_ino) != (info.st_dev, info.st_ino):
                        raise RestoreError("Restored directory identity changed")
                    entries.append({"path": relative, "kind": "directory"})
                    visit(child, relative + "/")
                finally:
                    os.close(child)
            elif stat.S_ISREG(info.st_mode) and info.st_nlink == 1:
                child = os.open(name, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK, dir_fd=fd)
                try:
                    before = os.fstat(child)
                    if _file_identity(before) != _file_identity(info):
                        raise RestoreError("Restored file identity changed")
                    digest = hashlib.sha256()
                    while True:
                        _remaining(deadline)
                        data = os.read(child, _CHUNK)
                        if not data:
                            break
                        digest.update(data)
                    if _file_identity(os.fstat(child)) != _file_identity(before):
                        raise RestoreError("Restored file changed while verifying")
                finally:
                    os.close(child)
                entries.append({"path": relative,
                                "kind": "sqlite_snapshot" if relative == _DB else "file",
                                "size_bytes": info.st_size, "sha256": digest.hexdigest()})
            else:
                raise RestoreError("Unsupported restored filesystem entry")
    visit(root_fd)
    if _canonical_json(make_manifest(entries)) != _canonical_json(manifest):
        raise RestoreError("Restored filesystem does not match the complete archive manifest")


def _rename_no_replace(source_fd, name, destination_fd):
    # Linux/Pi EXT4 supports RENAME_NOREPLACE. Never fall back to os.rename
    # which could replace a different existing regular file or empty directory.
    libc = ctypes.CDLL(None, use_errno=True)
    rename = getattr(libc, "renameat2", None)
    if rename is None:
        raise RestoreError("Atomic no-replace recovery publication unavailable")
    rename.argtypes = [ctypes.c_int, ctypes.c_char_p, ctypes.c_int, ctypes.c_char_p, ctypes.c_uint]
    rename.restype = ctypes.c_int
    encoded = os.fsencode(name)
    if rename(source_fd, encoded, destination_fd, encoded, 1) != 0:
        raise RestoreError("Restore publication failed; existing files were not overwritten")


def restore_into_pending(enrollment, copy, source_stream, passphrase, *,
                         mount_dir=MOUNT, timeout=21600, prompt_timeout=30):
    """Restore one previously verified independent ciphertext copy.

    The offline worker owns source_stream and must keep the independent
    backup disk attached. All partial plaintext exists only on the new
    encrypted target. No automatic cleanup of partially published user data.
    """
    import math
    if not all(math.isfinite(t) and t > 0 for t in (timeout, prompt_timeout)):
        raise ValueError("Positive finite recovery timeouts required")
    if not isinstance(copy, CopyProof) or not _HEX.fullmatch(copy.ciphertext_sha256) or not _HEX.fullmatch(copy.manifest_sha256):
        raise RestoreError("Verified independent archive evidence required")
    validate_passphrase(passphrase)
    secret = bytearray(passphrase, "utf-8")
    del passphrase
    deadline = time.monotonic() + timeout
    root_fd = stage_fd = None
    try:
        if len(secret) > 1024:
            raise RestoreError("Recovery passphrase is too long")
        raw, session, row = _target(enrollment, mount_dir)
        EncryptedStorage()._check_journal("/dev/mapper/" + session.mapper)
        root_fd = os.open(mount_dir, _FLAGS)
        device = _same_mount(root_fd, session)
        entries = set(os.listdir(root_fd))
        if entries and (entries != {"lost+found"} or not _empty_lost_found(root_fd, device)):
            raise RestoreError("Restore target contains data or an interrupted restore; supervised recovery required")
        source = source_stream.fileno()
        original = os.fstat(source)
        if (not stat.S_ISREG(original.st_mode) or original.st_dev == device or
                copy.disk_device == raw.disk or _file_identity(original) != copy.identity):
            raise RestoreError("Recovery copy is not the verified independent archive")
        os.lseek(source, 0, os.SEEK_SET)
        if os.read(source, len(_HEADER)) != _HEADER:
            raise RestoreError("Invalid passphrase-encrypted backup header")
        os.lseek(source, 0, os.SEEK_SET)
        if (_ciphertext_digest(source, deadline) != copy.ciphertext_sha256 or
                _file_identity(os.fstat(source)) != copy.identity):
            raise RestoreError("Recovery copy changed before extraction")
        os.lseek(source, 0, os.SEEK_SET)

        stage = ".easyscreen-restore-" + secrets.token_hex(16)
        os.mkdir(stage, 0o700, dir_fd=root_fd)
        os.fsync(root_fd)
        stage_fd = os.open(stage, _FLAGS, dir_fd=root_fd)
        if os.fstat(stage_fd).st_dev != device:
            raise RestoreError("Restore staging escaped encrypted volume")
        sink = _StageSink(stage_fd, device, deadline)
        verified = _decrypt_archive(
            source, None, secret, deadline=deadline, prompt_timeout=prompt_timeout,
            max_bytes=original.st_size, database_relative=_DB, expected_manifest=None,
            payload_sink=sink, include_manifest=True)
        if (verified["manifest_sha256"] != copy.manifest_sha256 or
                _file_identity(os.fstat(source)) != copy.identity):
            raise RestoreError("Restored archive does not match verified recovery evidence")
        manifest = verified["manifest"]
        sink.finish()
        # Only parse SQLite after complete authenticated decryption.
        _check_sqlite(Path("/proc/self/fd") / str(stage_fd) / _DB, deadline, ("events", "learn"))
        _verify_tree(stage_fd, manifest, deadline=deadline)
        fresh, mapping, current = _target(enrollment, mount_dir)
        if (fresh != raw or mapping.device != session.device or current["id"] != row["id"] or
                _same_mount(root_fd, mapping) != device):
            raise RestoreError("Encrypted target changed during recovery")

        # Archive may itself contain lost+found; remove ONLY a proven empty,
        # freshly generated one on this new filesystem, never its contents.
        if "lost+found" in os.listdir(stage_fd) and "lost+found" in os.listdir(root_fd):
            if not _empty_lost_found(root_fd, device):
                raise RestoreError("Existing lost+found is not empty")
            os.rmdir("lost+found", dir_fd=root_fd)
            os.fsync(root_fd)
        for name in sorted(os.listdir(stage_fd)):
            _remaining(deadline)
            _rename_no_replace(stage_fd, name, root_fd)
            os.fsync(stage_fd)
            os.fsync(root_fd)
        os.rmdir(stage, dir_fd=root_fd)
        os.fsync(root_fd)
        return RestoreReceipt(enrollment.partuuid, enrollment.luks_uuid, enrollment.filesystem_uuid,
                              raw.sequence, session.device, row["id"], copy.ciphertext_sha256,
                              copy.manifest_sha256, verified["member_count"], verified["payload_bytes"], manifest)
    except RestoreError:
        raise
    except (OSError, RuntimeError, ValueError, TypeError):
        raise RestoreError("Recovery failed; pending enrollment and independent backups retained") from None
    finally:
        secret[:] = b"\0" * len(secret)
        try:
            if stage_fd is not None:
                os.close(stage_fd)
        finally:
            if root_fd is not None:
                os.close(root_fd)


def verify_restored_volume(enrollment, receipt, *, mount_dir=MOUNT, timeout=21600):
    """Re-read the published filesystem immediately before durable activation."""
    import math
    if not math.isfinite(timeout) or timeout <= 0:
        raise ValueError("Positive finite recovery timeout required")
    if not isinstance(receipt, RestoreReceipt) or (
            receipt.partuuid, receipt.luks_uuid, receipt.filesystem_uuid) != (
            enrollment.partuuid, enrollment.luks_uuid, enrollment.filesystem_uuid):
        raise RestoreError("Restore receipt does not match pending enrollment")
    if hashlib.sha256(_canonical_json(receipt.manifest)).hexdigest() != receipt.manifest_sha256:
        raise RestoreError("Restore receipt manifest changed")
    deadline = time.monotonic() + timeout
    raw, session, row = _target(enrollment, mount_dir)
    if (raw.sequence, session.device, row["id"]) != (
            receipt.disk_sequence, receipt.mapping_device, receipt.mount_id):
        raise RestoreError("Restored volume identity changed")
    fd = os.open(mount_dir, _FLAGS)
    try:
        _same_mount(fd, session)
        _verify_tree(fd, receipt.manifest, deadline=deadline, ignore_generated_lost_found=True)
        _check_sqlite(Path("/proc/self/fd") / str(fd) / _DB, deadline, ("events", "learn"))
        os.fsync(fd)
        again, mapping, current = _target(enrollment, mount_dir)
        if again != raw or mapping.device != session.device or current["id"] != row["id"]:
            raise RestoreError("Restored volume changed before activation")
    finally:
        os.close(fd)
    return True
