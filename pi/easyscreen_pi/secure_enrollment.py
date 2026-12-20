"""Private, durable enrollment for automatic encrypted USB unlocking.

The automatic key never travels with the data USB or portable backup. The
record is read from the real system filesystem, even with SD overlay enabled.
Pending enrollment blocks plaintext fallback. Only S8's verified restore
worker may publish an active enrollment; no activation endpoint exists here.
"""
import base64
import contextlib
import json
import os
import re
import secrets
import stat
import uuid
from dataclasses import dataclass, field

from .migration_identity import TargetIdentity, require_service_stopped
from .persist import Persist, LOWER, _LOCK
from .storage_diagnostics import system_mounts

DIRECTORY = "easyscreen-pi-secure"
RECORD = "usb-enrollment.json"
MAX_RECORD = 4096


class SecureStorageError(RuntimeError):
    pass


@dataclass(frozen=True)
class Enrollment:
    state: str
    partuuid: str
    serial: str
    wwn: str
    luks_uuid: str
    filesystem_uuid: str
    key: bytes = field(repr=False)


def _uuid(value):
    return isinstance(value, str) and str(uuid.UUID(value)) == value


def _stable(value):
    return isinstance(value, str) and len(value) <= 256 and (
        not value or (value.isprintable() and value.strip() == value))


def _validate(record):
    if set(record) != {"version", "state", "partuuid", "serial", "wwn",
                       "luks_uuid", "filesystem_uuid", "automatic_key"} or (
            type(record["version"]) is not int or record["version"] != 1):
        raise SecureStorageError("Unsupported encrypted USB enrollment")
    if (record["state"] not in ("pending", "active") or
            not isinstance(record["partuuid"], str) or
            not re.fullmatch(r"[A-Za-z0-9-]{1,64}", record["partuuid"]) or
            not _stable(record["serial"]) or not _stable(record["wwn"]) or
            not (record["serial"] or record["wwn"]) or
            not _uuid(record["luks_uuid"]) or not _uuid(record["filesystem_uuid"])):
        raise SecureStorageError("Invalid encrypted USB enrollment identity")
    try:
        key = base64.b64decode(record["automatic_key"], validate=True)
    except (ValueError, TypeError):
        raise SecureStorageError("Invalid automatic unlock key") from None
    if len(key) != 64:
        raise SecureStorageError("Invalid automatic unlock key length")
    return Enrollment(record["state"], record["partuuid"], record["serial"], record["wwn"],
                      record["luks_uuid"], record["filesystem_uuid"], key)


def _unique(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise SecureStorageError("Duplicate encrypted USB enrollment field")
        result[key] = value
    return result


def _record(enrollment):
    return {"version": 1, "state": enrollment.state, "partuuid": enrollment.partuuid,
            "serial": enrollment.serial, "wwn": enrollment.wwn,
            "luks_uuid": enrollment.luks_uuid, "filesystem_uuid": enrollment.filesystem_uuid,
            "automatic_key": base64.b64encode(enrollment.key).decode("ascii")}


class EnrollmentStore:
    def __init__(self, persist=None):
        self.persist = persist or Persist()
        self.seen = False

    def _durable_root(self):
        mounts = system_mounts()
        roots = [m for m in mounts if m["target"] == "/"]
        if len(roots) != 1:
            raise SecureStorageError("System filesystem identity is ambiguous")
        overlay = roots[0]["filesystem"] in ("overlay", "overlayfs")
        if overlay != self.persist.active:
            raise SecureStorageError("SD protection state changed")
        if overlay:
            backing = [m for m in mounts if m["target"] == LOWER]
            if len(backing) != 1 or self.persist.lower != LOWER or backing[0]["filesystem"] != "ext4":
                raise SecureStorageError("Protected system storage is unavailable")
            return LOWER, backing[0]["major_minor"], backing[0]["filesystem"]
        # Never persist an automatic key to RAM or to a data USB mount.
        return "/", roots[0]["major_minor"], roots[0]["filesystem"]

    @contextlib.contextmanager
    def _directory(self, *, create=False, root_identity=None):
        root, expected, filesystem = root_identity or self._durable_root()
        root_fd = etc_fd = directory_fd = None
        try:
            flags = os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW | os.O_CLOEXEC
            root_fd = os.open(root, flags)
            root_info = os.fstat(root_fd)
            if f"{os.major(root_info.st_dev)}:{os.minor(root_info.st_dev)}" != expected:
                raise SecureStorageError("System storage identity changed")
            etc_fd = os.open("etc", flags, dir_fd=root_fd)
            etc = os.fstat(etc_fd)
            if etc.st_uid != 0 or etc.st_mode & 0o022 or etc.st_dev != root_info.st_dev:
                raise SecureStorageError("Unsafe system key-directory parent")
            if create:
                try:
                    os.mkdir(DIRECTORY, mode=0o700, dir_fd=etc_fd)
                    os.fsync(etc_fd)
                except FileExistsError:
                    pass
            try:
                directory_fd = os.open(DIRECTORY, flags, dir_fd=etc_fd)
            except FileNotFoundError:
                if self.seen or create:
                    raise SecureStorageError("Encrypted USB enrollment directory is missing") from None
                yield None
                return
            self.seen = True
            if filesystem != "ext4":
                raise SecureStorageError("Persistent EXT4 system filesystem required for enrolled key")
            info = os.fstat(directory_fd)
            if info.st_uid != 0 or info.st_mode & 0o077 or info.st_dev != root_info.st_dev:
                raise SecureStorageError("Unsafe encrypted USB key directory")
            yield directory_fd
        finally:
            for fd in (directory_fd, etc_fd, root_fd):
                if fd is not None:
                    os.close(fd)

    def load(self):
        """Missing directory means never enrolled; invalid/incomplete means blocked."""
        try:
            with self._directory() as directory:
                if directory is None:
                    return None
                fd = os.open(RECORD, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK | os.O_CLOEXEC,
                             dir_fd=directory)
                try:
                    info = os.fstat(fd)
                    if (not stat.S_ISREG(info.st_mode) or info.st_uid != 0 or info.st_mode & 0o077 or
                            info.st_nlink != 1 or info.st_dev != os.fstat(directory).st_dev or
                            not 0 < info.st_size <= MAX_RECORD):
                        raise SecureStorageError("Unsafe encrypted USB key record")
                    def signature(value):
                        return (value.st_dev, value.st_ino, value.st_size, value.st_mtime_ns, value.st_ctime_ns)
                    with os.fdopen(os.dup(fd), "rb") as stream:
                        data = stream.read(MAX_RECORD + 1)
                    if len(data) != info.st_size or signature(os.fstat(fd)) != signature(info):
                        raise SecureStorageError("Encrypted USB key record changed")
                    record = json.loads(data, object_pairs_hook=_unique)
                    if not isinstance(record, dict):
                        raise SecureStorageError("Invalid encrypted USB enrollment")
                    return _validate(record)
                finally:
                    os.close(fd)
        except SecureStorageError:
            raise
        except (OSError, ValueError, TypeError, RuntimeError):
            raise SecureStorageError("Encrypted USB enrollment unavailable or invalid") from None

    def prepare_pending(self, target):
        """Offline migration only. Generate key and UUIDs before any source write.

        The durable record is intentionally pending until verified restoration.
        Existing keys are never overwritten or regenerated by this function.
        """
        if not isinstance(target, TargetIdentity):
            raise SecureStorageError("Verified migration target required")
        require_service_stopped()
        with _LOCK:
            if self.load() is not None:
                raise SecureStorageError("An encrypted USB enrollment already exists")
            roots = system_mounts()
            durable = LOWER if self.persist.active else "/"
            if not any(m["target"] == durable and m["filesystem"] == "ext4" for m in roots):
                raise SecureStorageError("Persistent EXT4 system storage required for enrollment")
            enrollment = Enrollment("pending", target.partuuid, target.serial, target.wwn,
                                    str(uuid.uuid4()), str(uuid.uuid4()), secrets.token_bytes(64))
            data = json.dumps(_record(enrollment), sort_keys=True).encode("ascii")
            _validate(json.loads(data))
            # Use the existing SD remount lock; the lower layer is accessed
            # directly, not copied into the volatile overlay or the USB.
            root_identity = self._durable_root()
            with self.persist._rw():
                with self._directory(create=True, root_identity=root_identity) as directory:
                    temporary = ".pending-" + secrets.token_hex(16)
                    fd = os.open(temporary, os.O_WRONLY | os.O_CREAT | os.O_EXCL |
                                 os.O_NOFOLLOW | os.O_CLOEXEC, 0o600, dir_fd=directory)
                    try:
                        with os.fdopen(fd, "wb") as output:
                            output.write(data)
                            output.flush()
                            os.fsync(output.fileno())
                        # Atomic create, never replace an earlier enrollment.
                        os.link(temporary, RECORD, src_dir_fd=directory, dst_dir_fd=directory,
                                follow_symlinks=False)
                        os.unlink(temporary, dir_fd=directory)
                        os.fsync(directory)
                    finally:
                        try:
                            os.unlink(temporary, dir_fd=directory)
                        except FileNotFoundError:
                            pass
            if self.load() != enrollment:
                raise SecureStorageError("Durable automatic unlock key could not be verified")
            return enrollment
