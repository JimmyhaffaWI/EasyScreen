"""Private, durable enrollment for automatic encrypted USB unlocking.

The automatic key never travels with the data USB or portable backup. The
record is read from the real system filesystem, even with SD overlay enabled.
Pending enrollment blocks plaintext fallback. Only S8's verified restore
worker may publish an active enrollment; no activation endpoint exists here.
"""
import base64
import contextlib
import dataclasses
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
CHECKPOINT = "migration-state.json"
QUICK = "new-drive-setup.json"
_RETIRED = "retired-"
_PHASES = {"prepared", "overwrite_started", "luks_created", "filesystem_created",
           "restoring", "restore_failed", "restored", "active"}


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
        """Missing directory means never enrolled; invalid/incomplete means blocked.

        Waits for a save to the protected SD card: while that is writable, its state cannot be trusted."""
        try:
            with _LOCK, self._directory() as directory:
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


    def _replace_private(self, filename, data):
        """Atomic durable replacement inside the existing private directory.

        Caller holds Persist's shared lock and has already validated state.
        No use of a writable overlay copy or an untrusted pathname.
        """
        root_identity = self._durable_root()
        with self.persist._rw():
            with self._directory(root_identity=root_identity) as directory:
                if directory is None:
                    raise SecureStorageError("Secure enrollment directory unavailable")
                temporary = ".state-" + secrets.token_hex(16)
                fd = os.open(temporary, os.O_WRONLY | os.O_CREAT | os.O_EXCL |
                             os.O_NOFOLLOW | os.O_CLOEXEC, 0o600, dir_fd=directory)
                try:
                    with os.fdopen(fd, "wb") as output:
                        output.write(data)
                        output.flush()
                        os.fsync(output.fileno())
                    os.replace(temporary, filename, src_dir_fd=directory, dst_dir_fd=directory)
                    os.fsync(directory)
                finally:
                    try:
                        os.unlink(temporary, dir_fd=directory)
                    except FileNotFoundError:
                        pass

    def write_checkpoint(self, enrollment, proof, phase):
        """Store nonsensitive migration evidence before irreversible stages."""
        from .migration_proof import MigrationProof
        from .computer_migration import ComputerProof, ComputerStore
        require_service_stopped()
        computer = isinstance(proof, ComputerProof)
        if (not isinstance(proof, (MigrationProof, ComputerProof)) or phase not in _PHASES or
                proof.target.partuuid != enrollment.partuuid or
                proof.target.serial != enrollment.serial or proof.target.wwn != enrollment.wwn or
                (not computer and (proof.primary.ciphertext_sha256 != proof.secondary.ciphertext_sha256 or
                 proof.primary.manifest_sha256 != proof.secondary.manifest_sha256))):
            raise SecureStorageError("Invalid migration checkpoint")
        record = {"version": 2 if computer else 1, "phase": phase, "luks_uuid": enrollment.luks_uuid,
                  "filesystem_uuid": enrollment.filesystem_uuid, "partuuid": enrollment.partuuid,
                  "primary_name": proof.primary.name, "primary_uuid": proof.primary.filesystem_uuid,
                  "ciphertext_sha256": proof.primary.ciphertext_sha256,
                  "manifest_sha256": proof.primary.manifest_sha256}
        if computer:
            evidence = ComputerStore(self.persist).load()
            if (not evidence or evidence["phase"] != "provisioning" or
                    evidence["pc_verified_sha256"] != proof.primary.ciphertext_sha256):
                raise SecureStorageError("Missing verified computer readback")
            record["pc_verified_sha256"] = evidence["pc_verified_sha256"]
        else:
            record.update(secondary_name=proof.secondary.name, secondary_uuid=proof.secondary.filesystem_uuid)
        with _LOCK:
            if self.load() != enrollment or enrollment.state != "pending":
                raise SecureStorageError("Pending enrollment changed")
            self._replace_private(CHECKPOINT, json.dumps(record, sort_keys=True).encode("ascii"))

    def load_checkpoint(self, enrollment):
        """Read only durable, root-private recovery evidence (never keys)."""
        with _LOCK:
            if self.load() != enrollment:
                raise SecureStorageError("Enrollment changed")
            try:
                with self._directory() as directory:
                    if directory is None:
                        raise SecureStorageError("Migration checkpoint unavailable")
                    fd = os.open(CHECKPOINT, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK |
                                 os.O_CLOEXEC, dir_fd=directory)
                    try:
                        info = os.fstat(fd)
                        if (not stat.S_ISREG(info.st_mode) or info.st_uid != 0 or info.st_mode & 0o077 or
                                info.st_nlink != 1 or info.st_dev != os.fstat(directory).st_dev or
                                not 0 < info.st_size <= MAX_RECORD):
                            raise SecureStorageError("Invalid migration checkpoint file")
                        with os.fdopen(os.dup(fd), "rb") as stream:
                            record = json.loads(stream.read(MAX_RECORD + 1), object_pairs_hook=_unique)
                    finally:
                        os.close(fd)
                common = {"version", "phase", "luks_uuid", "filesystem_uuid", "partuuid",
                          "primary_name", "primary_uuid", "ciphertext_sha256", "manifest_sha256"}
                if not isinstance(record, dict) or type(record.get("version")) is not int:
                    raise SecureStorageError("Migration checkpoint identity invalid")
                version = record["version"]
                extras = {"secondary_name", "secondary_uuid"} if version == 1 else {"pc_verified_sha256"}
                names = ("primary_name", "secondary_name") if version == 1 else ("primary_name",)
                if (version not in (1, 2) or set(record) != common | extras or
                        record["phase"] not in _PHASES or
                        (record["luks_uuid"], record["filesystem_uuid"], record["partuuid"]) !=
                        (enrollment.luks_uuid, enrollment.filesystem_uuid, enrollment.partuuid) or
                        any(not isinstance(record[k], str) or not re.fullmatch(r"[0-9a-f]{64}", record[k])
                            for k in ("ciphertext_sha256", "manifest_sha256")) or
                        any(not isinstance(record[k], str) or not re.fullmatch(
                            r"easyscreen-[0-9]{8}T[0-9]{6}Z-[0-9a-f]{16}\.tar\.age", record[k])
                            for k in names) or
                        (version == 2 and record["pc_verified_sha256"] != record["ciphertext_sha256"])):
                    raise SecureStorageError("Migration checkpoint identity invalid")
                return record
            except (OSError, ValueError, TypeError):
                raise SecureStorageError("Migration checkpoint unavailable or invalid") from None

    def advance_restore_checkpoint(self, enrollment, phase):
        """Advance only the restore portion; never replace recovery evidence."""
        require_service_stopped()
        if phase not in ("restoring", "restore_failed", "restored"):
            raise SecureStorageError("Invalid recovery phase")
        with _LOCK:
            record = self.load_checkpoint(enrollment)
            if enrollment.state != "pending" or record["phase"] not in (
                    "filesystem_created", "restoring", "restore_failed", "restored"):
                raise SecureStorageError("Filesystem creation not durably verified")
            record["phase"] = phase
            self._replace_private(CHECKPOINT, json.dumps(record, sort_keys=True).encode("ascii"))

    def activate_after_restore(self, enrollment, receipt):
        """Make exactly the existing pending key active only after disk verification.

        The restore receipt is internal evidence, not accepted from HTTP or
        directly trusted: re-read the actual published filesystem and SQLite.
        """
        from .backup_restore import RestoreReceipt, verify_restored_volume
        require_service_stopped()
        with _LOCK:
            if self.load() != enrollment or enrollment.state != "pending":
                raise SecureStorageError("Pending enrollment changed")
            checkpoint = self.load_checkpoint(enrollment)
            if (not isinstance(receipt, RestoreReceipt) or checkpoint["phase"] not in ("restoring", "restored", "restore_failed") or
                    receipt.ciphertext_sha256 != checkpoint["ciphertext_sha256"] or
                    receipt.manifest_sha256 != checkpoint["manifest_sha256"]):
                raise SecureStorageError("Restoration does not match durable migration evidence")
            if verify_restored_volume(enrollment, receipt) is not True:
                raise SecureStorageError("Restored volume verification incomplete")
            require_service_stopped()
            if self.load() != enrollment:
                raise SecureStorageError("Pending enrollment changed during verification")
            active = dataclasses.replace(enrollment, state="active")
            # The restore had already been fully fsynced and re-read. A power
            # cut here leaves either the original pending record or the active
            # record with the same previously generated key and volume IDs.
            self._replace_private(RECORD, json.dumps(_record(active), sort_keys=True).encode("ascii"))
            if self.load() != active:
                raise SecureStorageError("Durable activation could not be verified")
            return active


    # ---- Brand-new drive setup (no data to restore) ----
    #
    # There is never a moment without an enrollment record once one exists: the
    # new pending record atomically replaces the old one, whose copy is kept.
    # So a power cut cannot re-enable plaintext storage.

    def _marker(self):
        with self._directory() as directory:
            if directory is None or QUICK not in os.listdir(directory):
                return None
            fd = os.open(QUICK, os.O_RDONLY | os.O_NOFOLLOW | os.O_CLOEXEC, dir_fd=directory)
            with os.fdopen(fd, "rb") as stream:
                return json.loads(stream.read(MAX_RECORD))

    def quick_pending(self):
        """True only for an unfinished new-drive setup, never for a migration."""
        marker = self._marker()
        if marker and not marker.get("previous") and RECORD not in self._names():
            return True            # first-drive setup cut off before the key was written
        record = self.load()
        return bool(record and record.state == "pending" and marker
                    and marker.get("luks_uuid") == record.luks_uuid)

    def _names(self):
        with self._directory() as directory:
            return set() if directory is None else set(os.listdir(directory))

    def begin_new(self, target):
        """Enroll a new pending key, keeping any earlier enrollment on the SD card."""
        if not isinstance(target, TargetIdentity):
            raise SecureStorageError("Verified target required")
        require_service_stopped()
        with _LOCK:
            previous = self.load()
            if previous is not None and previous.state != "active":
                raise SecureStorageError("Finish or cancel the pending setup first")
            enrollment = Enrollment("pending", target.partuuid, target.serial, target.wwn,
                                    str(uuid.uuid4()), str(uuid.uuid4()), secrets.token_bytes(64))
            data = json.dumps(_record(enrollment), sort_keys=True).encode("ascii")
            _validate(json.loads(data))
            root_identity = self._durable_root()
            with self.persist._rw():
                with self._directory(create=True, root_identity=root_identity) as directory:
                    pass
            if previous is not None:
                old = previous.luks_uuid
                self._replace_private(_RETIRED + old + ".json",
                                      json.dumps(_record(previous), sort_keys=True).encode("ascii"))
                with self.persist._rw():
                    with self._directory(root_identity=root_identity) as directory:
                        if CHECKPOINT in os.listdir(directory):
                            os.rename(CHECKPOINT, _RETIRED + old + "." + CHECKPOINT,
                                      src_dir_fd=directory, dst_dir_fd=directory)
                            os.fsync(directory)
            self._replace_private(QUICK, json.dumps(
                {"luks_uuid": enrollment.luks_uuid,
                 "previous": previous.luks_uuid if previous else ""}).encode("ascii"))
            self._replace_private(RECORD, data)
            if self.load() != enrollment:
                raise SecureStorageError("Durable automatic unlock key could not be verified")
            return enrollment

    def adopt(self, enrollment):
        """Record a verified existing drive as active, keeping any earlier enrollment on the card."""
        require_service_stopped()
        with _LOCK:
            previous = self.load()
            if previous is not None and previous.state != "active":
                raise SecureStorageError("Finish or cancel the pending setup first")
            data = json.dumps(_record(enrollment), sort_keys=True).encode("ascii")
            _validate(json.loads(data))
            root_identity = self._durable_root()
            with self.persist._rw():
                with self._directory(create=True, root_identity=root_identity):
                    pass
            if previous is not None:
                self._replace_private(_RETIRED + previous.luks_uuid + ".json",
                                      json.dumps(_record(previous), sort_keys=True).encode("ascii"))
            self._replace_private(RECORD, data)
            if self.load() != enrollment:
                raise SecureStorageError("Durable automatic unlock key could not be verified")

    def cancel_quick(self):
        """Drop an unfinished new-drive key and put the earlier enrollment back."""
        require_service_stopped()
        with _LOCK:
            if not self.quick_pending():
                raise SecureStorageError("Only an unfinished new-drive setup can be cancelled")
            previous = self._marker().get("previous")
            root_identity = self._durable_root()
            with self.persist._rw():
                with self._directory(root_identity=root_identity) as directory:
                    names = set(os.listdir(directory))
                    if previous and _uuid(previous):
                        if _RETIRED + previous + ".json" not in names:
                            raise SecureStorageError("Earlier enrollment copy is missing")
                        if _RETIRED + previous + "." + CHECKPOINT in names:
                            os.rename(_RETIRED + previous + "." + CHECKPOINT, CHECKPOINT,
                                      src_dir_fd=directory, dst_dir_fd=directory)
                        os.rename(_RETIRED + previous + ".json", RECORD,
                                  src_dir_fd=directory, dst_dir_fd=directory)
                    elif RECORD in names:
                        os.unlink(RECORD, dir_fd=directory)
                    os.unlink(QUICK, dir_fd=directory)
                    os.fsync(directory)
                    empty = not os.listdir(directory)
                if empty:
                    # An empty key folder reads as damaged enrollment and blocks storage.
                    os.rmdir(os.path.join(root_identity[0], "etc", DIRECTORY))
                    self.seen = False

    def activate_new(self, enrollment):
        """Publish a new empty drive's key. The caller has verified both unlock keys."""
        require_service_stopped()
        with _LOCK:
            if self.load() != enrollment or not self.quick_pending():
                raise SecureStorageError("Pending new-drive setup changed")
            active = dataclasses.replace(enrollment, state="active")
            self._replace_private(RECORD, json.dumps(_record(active), sort_keys=True).encode("ascii"))
            if self.load() != active:
                raise SecureStorageError("Durable activation could not be verified")
            return active
