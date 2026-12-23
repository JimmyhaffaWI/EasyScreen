"""Automatic unlock and mount of only the enrolled EasyScreen LUKS2 volume.

No formatting, keyslot deletion, plaintext fallback or forced unmount.
Recovery passphrase is never stored. Normal service accepts active enrollment
only; pending migration remains blocked until S8 verifies restoration.
"""
import hashlib
import os
import stat
import subprocess
from dataclasses import dataclass

from .backup_format import confirm_passphrase, validate_passphrase
from .migration_identity import _block, _dev_id, _sysfs_number, _read_mountinfo, require_service_stopped
from .secure_enrollment import Enrollment, EnrollmentStore, SecureStorageError
from .storage_diagnostics import physical_disks, usb_system_exclusion

_ENV = {"PATH": "/usr/sbin:/usr/bin:/sbin:/bin", "LC_ALL": "C"}
_MOUNT_OPTIONS = "noatime,data=ordered,errors=remount-ro,nodev,nosuid,noexec"


@dataclass(frozen=True)
class RawVolume:
    path: str
    device: str
    disk: str
    sequence: int


@dataclass
class MountedVolume:
    raw: RawVolume
    mapper: str
    device: str
    mount_id: str = ""


def mapper_name(enrollment):
    return "easyscreen-" + hashlib.sha256(enrollment.partuuid.encode("utf-8")).hexdigest()[:16]


def _trusted(candidates):
    from .migration_plan import _trusted_tool
    return _trusted_tool(candidates)


def _raw_volume(enrollment):
    devices = usb_system_exclusion()
    matches = []
    for disk in devices:
        for part in disk["partitions"]:
            if part["uuid"] == enrollment.luks_uuid:
                matches.append((disk, part))
    if len(matches) != 1:
        raise SecureStorageError("Enrolled LUKS USB is missing or ambiguous")
    disk, part = matches[0]
    encryption = part["filesystem"].get("encryption") or {}
    if (disk["system_disk"] is not False or len(disk["partitions"]) != 1 or
            part["partuuid"] != enrollment.partuuid or
            (disk.get("serial") or "") != enrollment.serial or
            (disk.get("wwn") or "") != enrollment.wwn or
            encryption.get("version") != 2):
        raise SecureStorageError("Enrolled USB identity or LUKS2 signature does not match")
    sequence = _sysfs_number(disk["major_minor"], "diskseq")
    if sequence <= 0:
        raise SecureStorageError("USB disk incarnation is unavailable")
    raw = RawVolume(part["path"], part["major_minor"], disk["major_minor"], sequence)
    _check_raw(raw)
    return raw, encryption.get("mappings", [])


def _check_raw(raw):
    _block(raw.path, raw.device)
    if _sysfs_number(raw.disk, "diskseq") != raw.sequence:
        raise SecureStorageError("Enrolled USB was disconnected or changed")


def _dm_identity(enrollment, mapper, device):
    info = os.stat("/dev/mapper/" + mapper)
    if not stat.S_ISBLK(info.st_mode) or _dev_id(info.st_rdev) != device:
        raise SecureStorageError("Encrypted device mapper identity changed")
    with open(f"/sys/dev/block/{device}/dm/uuid", encoding="ascii") as stream:
        identity = stream.read().strip()
    with open(f"/sys/dev/block/{device}/dm/name", encoding="ascii") as stream:
        name = stream.read().strip()
    if name != mapper or identity != "CRYPT-LUKS2-" + enrollment.luks_uuid.replace("-", "") + "-" + mapper:
        raise SecureStorageError("Device mapper does not belong to the enrolled LUKS volume")


def _validated_mapping(enrollment, raw, mappings):
    if len(mappings) != 1:
        raise SecureStorageError("Encrypted mapping is missing or ambiguous")
    mapping = mappings[0]
    if (mapping.get("filesystem_type") != "ext4" or
            mapping.get("uuid") != enrollment.filesystem_uuid):
        raise SecureStorageError("Encrypted EXT4 identity does not match enrollment")
    name = mapper_name(enrollment)
    device = mapping["major_minor"]
    _dm_identity(enrollment, name, device)
    ancestors = physical_disks(device)
    if len(ancestors) != 1 or ancestors[0]["major_minor"] != raw.disk:
        raise SecureStorageError("Encrypted mapping has unexpected physical ancestry")
    _check_raw(raw)
    return MountedVolume(raw, name, device)


def _local_mounts():
    return _read_mountinfo("/proc/self/mountinfo")


def _mount_record(mounts, target, device):
    at_target = [row for row in mounts if row["target"] == target]
    elsewhere = [row for row in mounts if row["device"] == device and row["target"] != target]
    if elsewhere or len(at_target) > 1 or (at_target and at_target[0]["device"] != device):
        raise SecureStorageError("Encrypted mapping or data mount is in use elsewhere")
    if any(row["target"].startswith(target + "/") for row in mounts):
        raise SecureStorageError("Unexpected nested data mount")
    if not at_target:
        return None
    row = at_target[0]
    if row["root"] != "/" or row.get("filesystem") != "ext4":
        raise SecureStorageError("Unexpected encrypted mount filesystem")
    return row


def _database(root, device):
    info = os.stat(root, follow_symlinks=False)
    db = os.stat(os.path.join(root, "drives.db"), follow_symlinks=False)
    if (not stat.S_ISDIR(info.st_mode) or not stat.S_ISREG(db.st_mode) or
            info.st_dev != db.st_dev or _dev_id(info.st_dev) != device):
        raise SecureStorageError("Restored intelligence database missing from the enrolled volume")


class EncryptedStorage:
    def __init__(self, persist=None, *, store=None, run=subprocess.run, plaintext_guard=None):
        self.store = store or EnrollmentStore(persist)
        self.plaintext_guard = plaintext_guard
        self.run = run
        self.enrollment = None
        self.mode = False
        self.known = False              # an enrollment record was really read once
        self.mounted = None
        self.status = "not_enrolled"

    def refresh_enrollment(self):
        try:
            enrolled = self.store.load()
            if enrolled is None:
                if self.plaintext_guard is not None and not self.plaintext_guard():
                    raise SecureStorageError("Replacement migration is pending; plaintext storage blocked")
                if self.known or getattr(self.store, "seen", False) is True:
                    raise SecureStorageError("Previously enrolled USB key is missing")
                # Never enrolled: an earlier failed check (the SD card was being saved to) must not block it for good.
                self.mode = False
                self.status = "not_enrolled"
                return None
            self.mode = self.known = True
            self.enrollment = enrolled
            if enrolled.state != "active":
                self.status = "pending_restore"
                raise SecureStorageError("Encrypted USB migration is pending verified restoration")
            return enrolled
        except Exception:
            self.mode = True
            if self.status != "pending_restore":
                self.status = "enrollment_unavailable"
            raise SecureStorageError("Encrypted USB enrollment is unavailable or pending") from None

    def _command(self, args, *, key=None):
        result = self.run(args, input=key, stdin=subprocess.DEVNULL if key is None else None,
                          capture_output=True, timeout=60, check=False, env=_ENV)
        if result.returncode != 0:
            # No subprocess diagnostics or key material in logs/UI.
            raise SecureStorageError("Encrypted USB operation failed")

    def _check_journal(self, mapper):
        inspect = _trusted(("/usr/sbin/dumpe2fs", "/sbin/dumpe2fs"))
        result = self.run([inspect, "-h", mapper], stdin=subprocess.DEVNULL,
                          capture_output=True, text=True, timeout=15, check=False, env=_ENV)
        features = next((line.split(":", 1)[1].split() for line in result.stdout.splitlines()
                         if line.startswith("Filesystem features:")), [])
        if result.returncode != 0 or "has_journal" not in features:
            raise SecureStorageError("Encrypted EXT4 journal could not be verified")

    def healthy(self, mount_dir):
        if self.enrollment is None or self.enrollment.state != "active" or self.mounted is None:
            return False
        session = self.mounted
        try:
            _check_raw(session.raw)
            _dm_identity(self.enrollment, session.mapper, session.device)
            row = _mount_record(_local_mounts(), mount_dir, session.device)
            if (not row or row["id"] != session.mount_id or "rw" not in row["options"] or
                    "rw" not in row["super"] or not {"nodev", "nosuid", "noexec"}.issubset(row["options"]) or
                    "errors=remount-ro" not in row["super"] or "data=writeback" in row["super"]):
                return False
            _database(os.path.join(mount_dir, "easyscreen"), session.device)
            return True
        except (OSError, RuntimeError, ValueError, KeyError):
            return False

    def ensure_mounted(self, mount_dir, enrolled=None):
        if enrolled is None:
            enrolled = self.refresh_enrollment()
        elif enrolled != self.enrollment or enrolled.state != "active":
            raise SecureStorageError("Active enrollment not verified")
        if enrolled is None:
            raise SecureStorageError("No encrypted USB enrollment")
        if self.healthy(mount_dir):
            self.status = "unlocked"
            return os.path.join(mount_dir, "easyscreen"), "/dev/mapper/" + self.mounted.mapper, enrolled.filesystem_uuid
        try:
            if self.mounted is not None:
                self.release(mount_dir)
            raw, mappings = _raw_volume(enrolled)
            name = mapper_name(enrolled)
            mapper = "/dev/mapper/" + name
            mounts = _local_mounts()
            if any(row["device"] == raw.device for row in mounts):
                raise SecureStorageError("Raw LUKS partition unexpectedly mounted")
            if not mappings:
                if os.path.lexists(mapper) or any(row["target"] == mount_dir for row in mounts):
                    raise SecureStorageError("Encrypted mapping or mount point is already occupied")
                crypt = _trusted(("/usr/sbin/cryptsetup", "/sbin/cryptsetup", "/usr/bin/cryptsetup"))
                _check_raw(raw)
                self._command([crypt, "open", "--type", "luks2", "--key-file", "-",
                               "--keyfile-size", "64", raw.path, name], key=enrolled.key)
                fresh, mappings = _raw_volume(enrolled)
                if fresh != raw:
                    raise SecureStorageError("USB identity changed during unlocking")
            session = _validated_mapping(enrolled, raw, mappings)
            self.mounted = session
            self._check_journal(mapper)
            row = _mount_record(_local_mounts(), mount_dir, session.device)
            if row is None:
                os.makedirs(mount_dir, mode=0o755, exist_ok=True)
                info = os.stat(mount_dir, follow_symlinks=False)
                if (not stat.S_ISDIR(info.st_mode) or info.st_uid != 0 or info.st_mode & 0o022 or
                        os.listdir(mount_dir)):
                    raise SecureStorageError("Data mount point is not an empty trusted directory")
                mount = _trusted(("/usr/bin/mount", "/bin/mount"))
                _check_raw(raw)
                _dm_identity(enrolled, name, session.device)
                self._command([mount, "-t", "ext4", "-o", _MOUNT_OPTIONS, mapper, mount_dir])
                row = _mount_record(_local_mounts(), mount_dir, session.device)
            if row is None:
                raise SecureStorageError("Encrypted mount did not appear")
            session.mount_id = row["id"]
            if not self.healthy(mount_dir):
                raise SecureStorageError("Encrypted mount or restored database failed validation")
            self.status = "unlocked"
            return os.path.join(mount_dir, "easyscreen"), mapper, enrolled.filesystem_uuid
        except (OSError, RuntimeError, subprocess.SubprocessError, ValueError, KeyError):
            self.status = "locked_or_unavailable"
            # Only release a mapping whose identity was established; never
            # close an unrelated mapping or force-unmount a busy filesystem.
            if self.mounted is not None:
                try:
                    self.release(mount_dir)
                except Exception:
                    pass
            raise SecureStorageError("Enrolled encrypted USB could not be opened safely") from None

    def release(self, mount_dir):
        session = self.mounted
        enrolled = self.enrollment
        if session is None:
            return
        if enrolled is None:
            raise SecureStorageError("Mapping enrollment identity unavailable")
        mapper = "/dev/mapper/" + session.mapper
        mounts = _local_mounts()
        row = _mount_record(mounts, mount_dir, session.device)
        if not os.path.lexists(mapper):
            if row is not None:
                if not session.mount_id or row["id"] != session.mount_id:
                    raise SecureStorageError("Stale mount ownership changed")
                umount = _trusted(("/usr/bin/umount", "/bin/umount"))
                self._command([umount, mount_dir])
                if any(m["device"] == session.device or m["target"] == mount_dir for m in _local_mounts()):
                    raise SecureStorageError("Stale encrypted mount remains")
            self.mounted = None
            self.status = "locked_or_unavailable"
            return
        _dm_identity(enrolled, session.mapper, session.device)
        if row is not None:
            if not session.mount_id or row["id"] != session.mount_id:
                raise SecureStorageError("Mount ownership changed; refusing unmount")
            umount = _trusted(("/usr/bin/umount", "/bin/umount"))
            self._command([umount, mount_dir])
        if any(m["device"] == session.device or m["target"] == mount_dir for m in _local_mounts()):
            raise SecureStorageError("Encrypted mapping is still mounted")
        _dm_identity(enrolled, session.mapper, session.device)
        crypt = _trusted(("/usr/sbin/cryptsetup", "/sbin/cryptsetup", "/usr/bin/cryptsetup"))
        self._command([crypt, "close", session.mapper])
        self.mounted = None
        self.status = "locked_or_unavailable"


def install_pending_automatic_key(enrollment, recovery_passphrase, confirmation, *,
                                  backup_passphrase, run=subprocess.run, device_fd=None):
    """Offline S8 helper: add/test an independent automatic keyslot.

    This never initializes a LUKS header. A pending enrollment's exact LUKS2
    UUID must already exist; source must be unmounted and normal service
    stopped. Key bytes go only via pipe and anonymous memory FD. No keyslot
    is removed. No call from installer or normal service.
    """
    if not isinstance(enrollment, Enrollment) or enrollment.state != "pending":
        raise SecureStorageError("Pending enrollment required")
    if EnrollmentStore().load() != enrollment:
        raise SecureStorageError("Durable pending automatic key not verified")
    require_service_stopped()
    validate_passphrase(backup_passphrase)
    recovery = confirm_passphrase(recovery_passphrase, confirmation, unlock_passphrase=backup_passphrase)
    del recovery_passphrase, confirmation, backup_passphrase
    secret = bytearray(recovery, "utf-8")
    del recovery
    fd = None
    try:
        raw, mappings = _raw_volume(enrollment)
        if mappings or any(row["device"] == raw.device for row in _local_mounts()):
            raise SecureStorageError("Pending LUKS partition is still in use")
        crypt = _trusted(("/usr/sbin/cryptsetup", "/sbin/cryptsetup", "/usr/bin/cryptsetup"))

        path = raw.path
        inherited = ()
        if device_fd is not None:
            info = os.fstat(device_fd)
            if not stat.S_ISBLK(info.st_mode) or _dev_id(info.st_rdev) != raw.device:
                raise SecureStorageError("Pinned keyslot device differs from enrolled volume")
            path = "/proc/self/fd/" + str(device_fd)
            inherited = (device_fd,)

        def check(key):
            _check_raw(raw)
            result = run([crypt, "open", "--test-passphrase", "--type", "luks2", "--key-file", "-",
                          "--keyfile-size", str(len(key)), path],
                         input=bytes(key), pass_fds=inherited, capture_output=True, timeout=60, check=False, env=_ENV)
            return result.returncode == 0

        if not check(secret):
            raise SecureStorageError("Drive recovery passphrase did not unlock the new LUKS2 container")
        if not check(enrollment.key):
            fd = os.memfd_create("easyscreen-automatic-key", os.MFD_CLOEXEC)
            if os.write(fd, enrollment.key) != len(enrollment.key):
                raise SecureStorageError("Unable to prepare anonymous automatic key")
            os.lseek(fd, 0, os.SEEK_SET)
            _check_raw(raw)
            result = run([crypt, "luksAddKey", "--key-file", "-", "--keyfile-size", str(len(secret)),
                          "--new-keyfile-size", "64", path, "/proc/self/fd/" + str(fd)],
                         input=bytes(secret), pass_fds=inherited + (fd,), capture_output=True,
                         timeout=120, check=False, env=_ENV)
            if result.returncode != 0:
                raise SecureStorageError("Unable to add automatic unlock keyslot")
        if not check(secret) or not check(enrollment.key) or _raw_volume(enrollment)[0] != raw:
            raise SecureStorageError("Independent LUKS keyslot validation failed")
        return True
    except (OSError, RuntimeError, subprocess.SubprocessError, ValueError):
        raise SecureStorageError("Automatic keyslot provisioning failed") from None
    finally:
        secret[:] = b"\0" * len(secret)
        if fd is not None:
            os.close(fd)

