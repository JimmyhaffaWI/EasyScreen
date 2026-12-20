"""Offline conversion worker, disabled until consolidated S9 validation.

No CLI or HTTP route calls this module. Never bypass the build-time gate.
Actual cryptsetup/mke2fs handle semantics, hot unplug, overlay persistence,
restore and interruption behavior must be validated on disposable media.
"""
import contextlib
import fcntl
import os
import stat
import subprocess
import time

from . import migration_plan
from .backup_format import confirm_passphrase, validate_passphrase
from .backup_restore import restore_into_pending
from .migration_identity import (MigrationError, _assert_topology, _dev_id,
                                 assert_mount_state, require_service_stopped)
from .migration_proof import _pin_recovery_evidence
from .secure_enrollment import EnrollmentStore
from .secure_storage import (EncryptedStorage, MountedVolume, _MOUNT_OPTIONS,
                             _check_raw, _dm_identity, _local_mounts, _mount_record,
                             _raw_volume, _trusted, _validated_mapping,
                             install_pending_automatic_key, mapper_name)
from .storage import MOUNT
from .storage_diagnostics import physical_disks, usb_system_exclusion

_ENV = {"PATH": "/usr/sbin:/usr/bin:/sbin:/bin", "LC_ALL": "C"}
_CHUNK = 4 * 1024 * 1024


def _enabled():
    if migration_plan.CONVERSION_ENABLED is not True:
        raise MigrationError("Offline conversion and restore execution disabled until S9 validation")


@contextlib.contextmanager
def _offline_lock():
    """Serialize offline workers on the Pi. Pending enrollment separately
    blocks normal auto-mount even if the service is started unexpectedly."""
    require_service_stopped()
    fd = os.open("/run/easyscreen-migration.lock", os.O_RDWR | os.O_CREAT |
                 os.O_NOFOLLOW | os.O_CLOEXEC | os.O_NONBLOCK, 0o600)
    try:
        info = os.fstat(fd)
        if not stat.S_ISREG(info.st_mode) or info.st_uid != 0 or info.st_mode & 0o077:
            raise MigrationError("Unsafe offline maintenance lock")
        fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        yield
    finally:
        os.close(fd)


def _physical_target(target):
    """Validate the preselected partition even after its old filesystem UUID
    is erased. Never use a guessed path, a newly enumerated disk, or a disk-wide
    command. This check is only for the offline conversion worker."""
    require_service_stopped()
    devices = usb_system_exclusion()
    matches = [(disk, part) for disk in devices for part in disk["partitions"]
               if part["major_minor"] == target.partition_device]
    if len(matches) != 1:
        raise MigrationError("Original partition identity unavailable")
    disk, part = matches[0]
    if (disk["system_disk"] is not False or len(disk["partitions"]) != 1 or
            disk["major_minor"] != target.disk_device or disk["path"] != target.disk_path or
            (disk.get("serial") or "") != target.serial or (disk.get("wwn") or "") != target.wwn or
            part["path"] != target.partition_path or part["partuuid"] != target.partuuid or
            part["capacity_bytes"] != target.capacity_bytes):
        raise MigrationError("Original partition identity changed")
    _assert_topology(target)
    assert_mount_state(target, "unmounted")


@contextlib.contextmanager
def _partition_handle(target, *, write=False):
    _enabled()
    _physical_target(target)
    # While wiping, Linux block-device O_EXCL prevents ordinary mounting.
    # cryptsetup subsequently takes its own claim using a pinned device FD;
    # never retry its command with an unpinned /dev/sdX path.
    flags = (os.O_RDWR | os.O_EXCL) if write else os.O_RDONLY
    fd = os.open(target.partition_path, flags | os.O_NOFOLLOW | os.O_CLOEXEC | os.O_NONBLOCK)
    try:
        info = os.fstat(fd)
        if (not stat.S_ISBLK(info.st_mode) or _dev_id(info.st_rdev) != target.partition_device or
                os.lseek(fd, 0, os.SEEK_END) != target.capacity_bytes):
            raise MigrationError("Pinned partition identity/size mismatch")
        os.lseek(fd, 0, os.SEEK_SET)
        _physical_target(target)
        yield fd
    finally:
        os.close(fd)


def _overwrite(target, *, deadline):
    """Overwrite only the claimed old logical partition and verify all bytes."""
    _enabled()
    from .migration_identity import _sysfs_number
    with _partition_handle(target, write=True) as fd:
        zeros = bytes(_CHUNK)
        offset = 0
        while offset < target.capacity_bytes:
            if time.monotonic() >= deadline or _sysfs_number(target.disk_device, "diskseq") != target.disk_sequence:
                raise MigrationError("Partition overwrite interrupted; recovery required")
            block = memoryview(zeros)[:min(_CHUNK, target.capacity_bytes - offset)]
            written = os.pwrite(fd, block, offset)
            if written <= 0:
                raise MigrationError("Incomplete logical overwrite")
            offset += written
        os.fsync(fd)
        offset = 0
        while offset < target.capacity_bytes:
            if time.monotonic() >= deadline or _sysfs_number(target.disk_device, "diskseq") != target.disk_sequence:
                raise MigrationError("Partition overwrite check interrupted")
            data = os.pread(fd, min(_CHUNK, target.capacity_bytes - offset), offset)
            if not data or data.count(0) != len(data):
                raise MigrationError("Logical overwrite readback failed")
            offset += len(data)
        _physical_target(target)


def _run(args, *, secret=None, fds=(), timeout=180):
    _enabled()
    result = subprocess.run(args, input=secret, stdin=subprocess.DEVNULL if secret is None else None,
                            pass_fds=fds, capture_output=True, check=False, timeout=timeout, env=_ENV)
    if result.returncode != 0:
        raise MigrationError("Offline storage utility failed; no automatic retry")


def _settle():
    utility = _trusted(("/usr/bin/udevadm", "/bin/udevadm"))
    _run([utility, "settle", "--timeout=15"], timeout=20)


def _format_luks(target, enrollment, recovery, crypt):
    with _partition_handle(target) as fd:
        _run([crypt, "luksFormat", "--type", "luks2", "--uuid", enrollment.luks_uuid,
              "--batch-mode", "--key-file", "-", "--keyfile-size", str(len(recovery)),
              "/proc/self/fd/" + str(fd)], secret=recovery, fds=(fd,), timeout=180)
    _settle()
    raw, mappings = _raw_volume(enrollment)
    if (raw.device != target.partition_device or raw.disk != target.disk_device or
            raw.sequence != target.disk_sequence or mappings):
        raise MigrationError("New LUKS2 identity did not match the original target")


def _open_for_filesystem(target, enrollment, crypt, mkfs, fsck):
    with _partition_handle(target) as fd:
        name = mapper_name(enrollment)
        if os.path.lexists("/dev/mapper/" + name):
            raise MigrationError("New encrypted mapper name is already occupied")
        _run([crypt, "open", "--type", "luks2", "--key-file", "-", "--keyfile-size", "64",
              "/proc/self/fd/" + str(fd), name], secret=enrollment.key, fds=(fd,))
    _settle()
    raw, mappings = _raw_volume(enrollment)
    if (raw.device != target.partition_device or raw.disk != target.disk_device or
            raw.sequence != target.disk_sequence or len(mappings) != 1 or
            mappings[0].get("filesystem_type") or mappings[0].get("uuid")):
        raise MigrationError("New encrypted mapping is not an empty verified filesystem target")
    device = mappings[0]["major_minor"]
    _dm_identity(enrollment, name, device)
    ancestors = physical_disks(device)
    if len(ancestors) != 1 or ancestors[0]["major_minor"] != target.disk_device:
        raise MigrationError("New mapping has unexpected disk ancestry")
    if any(m["device"] == device for m in _local_mounts()):
        raise MigrationError("New mapping is unexpectedly mounted")
    # Pin the verified dm device rather than giving mkfs the underlying raw
    # partition. No force option. UUID is the one durably enrolled earlier.
    fd = os.open("/dev/mapper/" + name, os.O_RDONLY | os.O_CLOEXEC | os.O_NONBLOCK)
    try:
        info = os.fstat(fd)
        if not stat.S_ISBLK(info.st_mode) or _dev_id(info.st_rdev) != device:
            raise MigrationError("Pinned mapper identity changed")
        require_service_stopped()
        _check_raw(raw)
        _dm_identity(enrollment, name, device)
        _run([mkfs, "-L", "EASYSCREEN", "-U", enrollment.filesystem_uuid,
              "-O", "has_journal", "-E", "lazy_itable_init=0,lazy_journal_init=0",
              "/proc/self/fd/" + str(fd)], fds=(fd,), timeout=3600)
        _check_raw(raw)
        _dm_identity(enrollment, name, device)
        _run([fsck, "-f", "-n", "/proc/self/fd/" + str(fd)], fds=(fd,), timeout=1800)
    finally:
        os.close(fd)
    _settle()
    fresh, mappings = _raw_volume(enrollment)
    if fresh != raw:
        raise MigrationError("LUKS identity changed while creating EXT4")
    session = _validated_mapping(enrollment, raw, mappings)
    EncryptedStorage()._check_journal("/dev/mapper/" + session.mapper)
    return session


def _mount_pending(enrollment, session, mount_dir):
    _enabled()
    require_service_stopped()
    row = _mount_record(_local_mounts(), mount_dir, session.device)
    if row is None:
        os.makedirs(mount_dir, mode=0o755, exist_ok=True)
        info = os.stat(mount_dir, follow_symlinks=False)
        if (not stat.S_ISDIR(info.st_mode) or info.st_uid != 0 or info.st_mode & 0o022 or
                os.listdir(mount_dir)):
            raise MigrationError("Target mount point is not empty and trusted")
        _check_raw(session.raw)
        _dm_identity(enrollment, session.mapper, session.device)
        mount = _trusted(("/usr/bin/mount", "/bin/mount"))
        _run([mount, "-t", "ext4", "-o", _MOUNT_OPTIONS, "/dev/mapper/" + session.mapper, mount_dir])
        row = _mount_record(_local_mounts(), mount_dir, session.device)
    if row is None:
        raise MigrationError("Encrypted migration mount did not appear")
    session.mount_id = row["id"]


def _close_pending(enrollment, session, mount_dir):
    if session is None:
        return
    controller = EncryptedStorage()
    controller.enrollment = enrollment
    controller.mounted = session
    controller.release(mount_dir)


def execute_offline_conversion(proof, confirmation, *, backup_passphrase,
                               drive_passphrase, drive_confirmation, timeout=43200):
    """Future offline worker. Requires final frozen-source proof, unmounted
    original partition, explicit confirmation, and the disabled build gate.

    The service is never automatically restarted here. A crash/failure leaves
    pending enrollment and the durable last stage; no reformat/retry or
    deletion of backups is attempted.
    """
    _enabled()
    import math
    if not math.isfinite(timeout) or timeout <= 0:
        raise ValueError("Positive finite conversion timeout required")
    validate_passphrase(backup_passphrase)
    recovery = confirm_passphrase(drive_passphrase, drive_confirmation,
                                  unlock_passphrase=backup_passphrase)
    del drive_passphrase, drive_confirmation
    recovery_bytes = bytearray(recovery, "utf-8")
    deadline = time.monotonic() + timeout
    store = EnrollmentStore()
    session = enrollment = None
    active = False
    phase = "prepared"
    try:
        migration_plan.validate_confirmation(proof.target, confirmation)
        dependencies = migration_plan.check_conversion_dependencies()
        migration_plan.plan_conversion(proof.target, proof, dependencies)
        with _offline_lock(), _pin_recovery_evidence(proof, timeout=timeout) as copies:
            # Authenticate the actual supplied recovery secret before any write.
            # A previously verified archive does not prove this secret is correct.
            from .backup_jobs import _backup_volume, _scratch, _file_identity
            from .backup_verify import verify_encrypted_backup
            with _backup_volume(mount_path=proof.primary.mount) as volume:
                if (volume[3], volume[4]) != (proof.primary.disk_device, proof.primary.filesystem_uuid):
                    raise MigrationError("Recovery disk changed before conversion")
                with _scratch(volume[0], volume[5]) as stage:
                    result = verify_encrypted_backup(volume[0] / proof.primary.name,
                                                     backup_passphrase, staging_directory=stage,
                                                     timeout=max(0.001, deadline-time.monotonic()))
                if (result.get("recovery_verified") is not True or
                        result["ciphertext_sha256"] != proof.primary.ciphertext_sha256 or
                        result["manifest_sha256"] != proof.primary.manifest_sha256 or
                        _file_identity(os.fstat(copies[0].fileno())) != proof.primary.identity):
                    raise MigrationError("Recovery secret or backup evidence invalid")
            require_service_stopped()
            # Pending record and evidence survive a car power cut before/during
            # the first destructive write; key is never regenerated on retry.
            enrollment = store.prepare_pending(proof.target)
            store.write_checkpoint(enrollment, proof, "prepared")
            phase = "overwrite_started"
            store.write_checkpoint(enrollment, proof, phase)
            _overwrite(proof.target, deadline=deadline)
            _format_luks(proof.target, enrollment, bytes(recovery_bytes), dependencies["cryptsetup"])
            phase = "luks_created"
            store.write_checkpoint(enrollment, proof, phase)
            with _partition_handle(proof.target) as fd:
                install_pending_automatic_key(enrollment, recovery, recovery,
                                              backup_passphrase=backup_passphrase, device_fd=fd)
            session = _open_for_filesystem(proof.target, enrollment, dependencies["cryptsetup"],
                                           dependencies["mkfs_ext4"], dependencies["e2fsck"])
            phase = "filesystem_created"
            store.write_checkpoint(enrollment, proof, phase)
            _mount_pending(enrollment, session, MOUNT)
            phase = "restoring"
            store.write_checkpoint(enrollment, proof, phase)
            receipt = restore_into_pending(enrollment, proof.primary, copies[0], backup_passphrase,
                                           timeout=max(0.001, deadline-time.monotonic()))
            phase = "restored"
            store.write_checkpoint(enrollment, proof, phase)
            store.activate_after_restore(enrollment, receipt)
            active = True
            _close_pending(enrollment, session, MOUNT)
            session = None
            return {"restored": True, "activated": True, "restart_required": True}
    except Exception:
        if enrollment is not None and not active and phase == "restoring":
            try:
                store.write_checkpoint(enrollment, proof, "restore_failed")
            except Exception:
                pass
        raise MigrationError("Offline conversion stopped; preserve both encrypted backups and inspect pending recovery state") from None
    finally:
        recovery_bytes[:] = b"\0" * len(recovery_bytes)
        del recovery, backup_passphrase
        # Failure may leave a verified mapping mounted. Never unmount or close
        # it outside the offline lock; supervised recovery must inspect it.

def resume_pending_restore(backup_passphrase, *, timeout=43200):
    """Supervised retry only after verified filesystem creation; never format.

    A fully published and hash-matching restore can be activated after a power
    cut. Nonempty partial staging/published data is left untouched.
    """
    _enabled()
    import math
    from .backup_jobs import _backup_volume, _scratch, _open_archive, _file_identity
    from .backup_restore import RestoreReceipt, verify_restored_volume
    from .backup_verify import verify_encrypted_backup
    from .migration_identity import _sysfs_number
    from .migration_proof import CopyProof
    from .storage import BACKUP_MOUNT, BACKUP_COPY_MOUNT

    if not math.isfinite(timeout) or timeout <= 0:
        raise ValueError("Positive finite recovery timeout required")
    validate_passphrase(backup_passphrase)
    deadline = time.monotonic() + timeout
    store = EnrollmentStore()
    with _offline_lock(), contextlib.ExitStack() as stack:
        enrollment = store.load()
        if enrollment is None or enrollment.state != "pending":
            raise MigrationError("No pending recovery enrollment")
        checkpoint = store.load_checkpoint(enrollment)
        if checkpoint["phase"] not in ("filesystem_created", "restoring", "restore_failed", "restored"):
            raise MigrationError("Earlier conversion stage interrupted; supervised inspection required")
        raw, mappings = _raw_volume(enrollment)
        first = stack.enter_context(_backup_volume(mount_path=BACKUP_MOUNT))
        second = stack.enter_context(_backup_volume(mount_path=BACKUP_COPY_MOUNT))
        if len({raw.disk, first[3], second[3]}) != 3 or len(
                {enrollment.filesystem_uuid, first[4], second[4]}) != 3:
            raise MigrationError("Both independent recovery drives required")
        copies = []
        for volume, location, prefix in ((first, BACKUP_MOUNT, "primary"),
                                         (second, BACKUP_COPY_MOUNT, "secondary")):
            directory, fd, mount, disk, uuid, encrypted = volume
            if uuid != checkpoint[prefix + "_uuid"]:
                raise MigrationError("Wrong independent recovery drive")
            seq = _sysfs_number(disk, "diskseq")
            name = checkpoint[prefix + "_name"]
            with _scratch(directory, encrypted) as stage:
                result = verify_encrypted_backup(directory / name, backup_passphrase,
                                                 staging_directory=stage, include_manifest=True,
                                                 timeout=max(0.001, deadline-time.monotonic()))
            if (result.get("recovery_verified") is not True or
                    result["ciphertext_sha256"] != checkpoint["ciphertext_sha256"] or
                    result["manifest_sha256"] != checkpoint["manifest_sha256"] or
                    _sysfs_number(disk, "diskseq") != seq):
                raise MigrationError("Recovery copy does not match durable evidence")
            info = result["file_identity"]
            identity = (info["device"], info["inode"], result["size_bytes"],
                        info["mtime_ns"], info["ctime_ns"])
            stream = stack.enter_context(_open_archive(directory, name))
            if _file_identity(os.fstat(stream.fileno())) != identity:
                raise MigrationError("Recovery archive changed")
            copies.append((CopyProof(location, disk, seq, uuid, name, identity,
                                     checkpoint["ciphertext_sha256"], checkpoint["manifest_sha256"]),
                           stream, result))
        require_service_stopped()
        fresh, mappings = _raw_volume(enrollment)
        if fresh != raw:
            raise MigrationError("Recovery USB changed")
        if not mappings:
            crypt = _trusted(("/usr/sbin/cryptsetup", "/sbin/cryptsetup", "/usr/bin/cryptsetup"))
            name = mapper_name(enrollment)
            if os.path.lexists("/dev/mapper/" + name):
                raise MigrationError("Recovery mapper name occupied")
            fd = os.open(raw.path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
            try:
                info = os.fstat(fd)
                if not stat.S_ISBLK(info.st_mode) or _dev_id(info.st_rdev) != raw.device:
                    raise MigrationError("Recovery USB handle changed")
                _check_raw(raw)
                _run([crypt, "open", "--type", "luks2", "--key-file", "-", "--keyfile-size", "64",
                      "/proc/self/fd/" + str(fd), name], secret=enrollment.key, fds=(fd,))
            finally:
                os.close(fd)
            _settle()
            fresh, mappings = _raw_volume(enrollment)
            if fresh != raw:
                raise MigrationError("Recovery USB changed after unlock")
        session = _validated_mapping(enrollment, raw, mappings)
        try:
            EncryptedStorage()._check_journal("/dev/mapper/" + session.mapper)
            _mount_pending(enrollment, session, MOUNT)
            store.advance_restore_checkpoint(enrollment, "restoring")
            copy, stream, result = copies[0]
            if set(os.listdir(MOUNT)).issubset({"lost+found"}):
                receipt = restore_into_pending(enrollment, copy, stream, backup_passphrase,
                                               timeout=max(0.001, deadline-time.monotonic()))
            else:
                receipt = RestoreReceipt(enrollment.partuuid, enrollment.luks_uuid, enrollment.filesystem_uuid,
                                         raw.sequence, session.device, session.mount_id, copy.ciphertext_sha256,
                                         copy.manifest_sha256, result["member_count"], result["payload_bytes"],
                                         result["manifest"])
                verify_restored_volume(enrollment, receipt, timeout=max(0.001, deadline-time.monotonic()))
            store.advance_restore_checkpoint(enrollment, "restored")
            store.activate_after_restore(enrollment, receipt)
            return {"restored": True, "activated": True, "restart_required": True}
        except Exception:
            if store.load() == enrollment:
                store.advance_restore_checkpoint(enrollment, "restore_failed")
            raise MigrationError("Pending restore stopped; existing data and both backups retained") from None
        finally:
            _close_pending(enrollment, session, MOUNT)
