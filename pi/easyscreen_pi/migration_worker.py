"""Offline conversion primitives and supervised replacement worker.

The original in-place conversion entry points remain build-gated off.
Only the separate replacement workflow may authorize the private executor.
Never invoke formatting from an HTTP route. Physical provisioning and
post-reboot enrollment still require supervised hardware validation.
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


def _enabled(*, replacement=False):
    if replacement:
        from .replacement import REPLACEMENT_ENABLED
        if REPLACEMENT_ENABLED is True:
            return
        raise MigrationError("Replacement provisioning is disabled")
    if migration_plan.CONVERSION_ENABLED is not True:
        raise MigrationError("Offline conversion and restore execution disabled until S9 validation")


@contextlib.contextmanager
def _maintenance_lock(*, shared=False):
    """Mutual exclusion with the running service, not just other workers."""
    fd = os.open("/run/easyscreen-migration.lock", os.O_RDWR | os.O_CREAT |
                 os.O_NOFOLLOW | os.O_CLOEXEC | os.O_NONBLOCK, 0o600)
    try:
        info = os.fstat(fd)
        if not stat.S_ISREG(info.st_mode) or info.st_uid != 0 or info.st_mode & 0o077:
            raise MigrationError("Unsafe offline maintenance lock")
        fcntl.flock(fd, (fcntl.LOCK_SH if shared else fcntl.LOCK_EX) | fcntl.LOCK_NB)
        yield
    finally:
        os.close(fd)


@contextlib.contextmanager
def _offline_lock():
    require_service_stopped()
    with _maintenance_lock():
        require_service_stopped()
        yield


def normal_service_lock():
    return _maintenance_lock(shared=True)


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
def _partition_handle(target, *, write=False, replacement=False):
    _enabled(replacement=replacement)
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


def _overwrite(target, *, deadline, replacement=False):
    """Overwrite only the claimed old logical partition and verify all bytes."""
    _enabled(replacement=replacement)
    from .migration_identity import _sysfs_number
    with _partition_handle(target, write=True, replacement=replacement) as fd:
        zeros = bytes(_CHUNK)
        offset = 0
        next_report = 1 << 30
        while offset < target.capacity_bytes:
            if time.monotonic() >= deadline or _sysfs_number(target.disk_device, "diskseq") != target.disk_sequence:
                raise MigrationError("Partition overwrite interrupted; recovery required")
            block = memoryview(zeros)[:min(_CHUNK, target.capacity_bytes - offset)]
            written = os.pwrite(fd, block, offset)
            if written <= 0:
                raise MigrationError("Incomplete logical overwrite")
            offset += written
            if replacement and offset >= next_report:
                from .replacement import verify_health
                require_service_stopped()
                verify_health()
                print(f"Overwrite: {offset * 100 // target.capacity_bytes}% (keep power connected)", flush=True)
                next_report += 1 << 30
        os.fsync(fd)
        offset = 0
        next_report = 1 << 30
        while offset < target.capacity_bytes:
            if time.monotonic() >= deadline or _sysfs_number(target.disk_device, "diskseq") != target.disk_sequence:
                raise MigrationError("Partition overwrite check interrupted")
            data = os.pread(fd, min(_CHUNK, target.capacity_bytes - offset), offset)
            if not data or data.count(0) != len(data):
                raise MigrationError("Logical overwrite readback failed")
            offset += len(data)
            if replacement and offset >= next_report:
                from .replacement import verify_health
                require_service_stopped()
                verify_health()
                print(f"Readback: {offset * 100 // target.capacity_bytes}% (keep power connected)", flush=True)
                next_report += 1 << 30
        _physical_target(target)


def _run(args, *, secret=None, fds=(), timeout=180, replacement=False):
    _enabled(replacement=replacement)
    result = subprocess.run(args, input=secret, stdin=subprocess.DEVNULL if secret is None else None,
                            pass_fds=fds, capture_output=True, check=False, timeout=timeout, env=_ENV)
    if result.returncode != 0:
        raise MigrationError("Offline storage utility failed; no automatic retry")


def _settle(*, replacement=False):
    utility = _trusted(("/usr/bin/udevadm", "/bin/udevadm"))
    _run([utility, "settle", "--timeout=15"], timeout=20, replacement=replacement)


def _format_luks(target, enrollment, recovery, crypt, *, replacement=False):
    with _partition_handle(target, replacement=replacement) as fd:
        _run([crypt, "luksFormat", "--type", "luks2", "--uuid", enrollment.luks_uuid,
              "--batch-mode", "--key-file", "-", "--keyfile-size", str(len(recovery)),
              "/proc/self/fd/" + str(fd)], secret=recovery, fds=(fd,), timeout=180, replacement=replacement)
    _settle(replacement=replacement)
    raw, mappings = _raw_volume(enrollment)
    if (raw.device != target.partition_device or raw.disk != target.disk_device or
            raw.sequence != target.disk_sequence or mappings):
        raise MigrationError("New LUKS2 identity did not match the original target")


def _open_for_filesystem(target, enrollment, crypt, mkfs, fsck, *, replacement=False):
    with _partition_handle(target, replacement=replacement) as fd:
        name = mapper_name(enrollment)
        if os.path.lexists("/dev/mapper/" + name):
            raise MigrationError("New encrypted mapper name is already occupied")
        _run([crypt, "open", "--type", "luks2", "--key-file", "-", "--keyfile-size", "64",
              "/proc/self/fd/" + str(fd), name], secret=enrollment.key, fds=(fd,), replacement=replacement)
    _settle(replacement=replacement)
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
              "/proc/self/fd/" + str(fd)], fds=(fd,), timeout=3600, replacement=replacement)
        _check_raw(raw)
        _dm_identity(enrollment, name, device)
        _run([fsck, "-f", "-n", "/proc/self/fd/" + str(fd)], fds=(fd,), timeout=1800, replacement=replacement)
    finally:
        os.close(fd)
    _settle(replacement=replacement)
    fresh, mappings = _raw_volume(enrollment)
    if fresh != raw:
        raise MigrationError("LUKS identity changed while creating EXT4")
    session = _validated_mapping(enrollment, raw, mappings)
    EncryptedStorage()._check_journal("/dev/mapper/" + session.mapper)
    return session


def _mount_pending(enrollment, session, mount_dir, *, replacement=False):
    _enabled(replacement=replacement)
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
        _run([mount, "-t", "ext4", "-o", _MOUNT_OPTIONS, "/dev/mapper/" + session.mapper, mount_dir], replacement=replacement)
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


def _reopen(enrollment, key, *, replacement=False):
    require_service_stopped()
    raw, mappings = _raw_volume(enrollment)
    name = mapper_name(enrollment)
    if mappings or os.path.lexists("/dev/mapper/" + name):
        raise MigrationError("Previous mapping did not close")
    crypt = _trusted(("/usr/sbin/cryptsetup", "/sbin/cryptsetup", "/usr/bin/cryptsetup"))
    fd = os.open(raw.path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK | os.O_CLOEXEC)
    try:
        info = os.fstat(fd)
        if not stat.S_ISBLK(info.st_mode) or _dev_id(info.st_rdev) != raw.device:
            raise MigrationError("Reopen handle identity changed")
        _check_raw(raw)
        _run([crypt, "open", "--type", "luks2", "--key-file", "-", "--keyfile-size", str(len(key)),
              "/proc/self/fd/" + str(fd), name], secret=key, fds=(fd,), replacement=replacement)
    finally:
        os.close(fd)
    _settle(replacement=replacement)
    fresh, mappings = _raw_volume(enrollment)
    if raw != fresh:
        raise MigrationError("Encrypted target changed while reopening")
    session = _validated_mapping(enrollment, fresh, mappings)
    EncryptedStorage()._check_journal("/dev/mapper/" + session.mapper)
    _mount_pending(enrollment, session, MOUNT, replacement=replacement)
    return session


def _verify_reopens(enrollment, session, receipt, recovery, *, replacement=False):
    import dataclasses
    from .backup_restore import verify_restored_volume
    for key in (recovery, enrollment.key):
        _close_pending(enrollment, session, MOUNT)
        _settle(replacement=replacement)
        session = _reopen(enrollment, key, replacement=replacement)
        receipt = dataclasses.replace(receipt, mapping_device=session.device, mount_id=session.mount_id)
        if verify_restored_volume(enrollment, receipt) is not True:
            raise MigrationError("Reopened filesystem did not verify")
    return session, receipt


def execute_offline_conversion(proof, confirmation, *, backup_passphrase,
                               drive_passphrase, drive_confirmation, timeout=43200):
    """Future offline worker. Requires final frozen-source proof, unmounted
    original partition, explicit confirmation, and the disabled build gate.

    The service is never automatically restarted here. A crash/failure leaves
    pending enrollment and the durable last stage; no reformat/retry or
    deletion of backups is attempted.
    """
    _enabled()
    return _execute_conversion(proof, confirmation, backup_passphrase=backup_passphrase,
                               drive_passphrase=drive_passphrase, drive_confirmation=drive_confirmation,
                               timeout=timeout, replacement=False)


def _execute_conversion(proof, confirmation, *, backup_passphrase, drive_passphrase,
                        drive_confirmation, timeout=43200, replacement=False):
    _enabled(replacement=replacement)
    import math
    if not math.isfinite(timeout) or timeout <= 0:
        raise ValueError("Positive finite conversion timeout required")
    validate_passphrase(backup_passphrase)
    recovery = confirm_passphrase(drive_passphrase, drive_confirmation,
                                  unlock_passphrase=backup_passphrase)
    del drive_passphrase, drive_confirmation
    recovery_bytes = bytearray(recovery, "utf-8")
    deadline = time.monotonic() + timeout
    started_at = time.time()
    store = EnrollmentStore()
    session = enrollment = None
    active = False
    phase = "prepared"
    try:
        from . import computer_migration as computer
        computer_mode = isinstance(proof, computer.ComputerProof)
        if computer_mode:
            if not replacement:
                raise MigrationError("Computer migration is offline replacement only")
            computer.validate_execution(proof, confirmation)
        elif replacement:
            from .replacement import validate_execution
            validate_execution(proof, confirmation)
        else:
            migration_plan.validate_confirmation(proof.target, confirmation)
        dependencies = migration_plan.check_conversion_dependencies()
        if not computer_mode:
            migration_plan.plan_conversion(proof.target, proof, dependencies)
        with _offline_lock(), contextlib.ExitStack() as evidence:
            if computer_mode:
                computer.validate_execution(proof, confirmation)
                record = computer.ComputerStore().load()
                copy, stream, result = evidence.enter_context(computer.authenticated_archive(
                    record, backup_passphrase, proof.target.disk_device, deadline=deadline))
                if copy != proof.primary:
                    raise MigrationError("Computer recovery archive changed")
                copies = (stream,)
            else:
                copies = evidence.enter_context(_pin_recovery_evidence(proof, timeout=timeout))
                # Authenticate the supplied passphrase before any write.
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
            if replacement:
                from .migration_proof import estimate_restore_bytes
                if (result["payload_bytes"] != proof.payload_bytes or
                        estimate_restore_bytes(result["payload_bytes"], result["member_count"],
                                               proof.target.capacity_bytes) > proof.target.capacity_bytes):
                    raise MigrationError("Authenticated payload cannot fit on the tested replacement")
                if computer_mode:
                    computer.validate_execution(proof, confirmation)
                    computer.mark_provisioning(proof)
                else:
                    from .replacement import validate_execution, mark_provisioning
                    validate_execution(proof, confirmation)
                    mark_provisioning(proof)
            # Pending record and evidence survive a car power cut before/during
            # the first destructive write; key is never regenerated on retry.
            enrollment = store.prepare_pending(proof.target)
            store.write_checkpoint(enrollment, proof, "prepared")
            phase = "overwrite_started"
            store.write_checkpoint(enrollment, proof, phase)
            if replacement:
                print("Overwriting and reading back the tested spare (can take hours).", flush=True)
            _overwrite(proof.target, deadline=deadline, replacement=replacement)
            if replacement:
                print("Creating LUKS2 and verifying independent unlock keys.", flush=True)
            _format_luks(proof.target, enrollment, bytes(recovery_bytes), dependencies["cryptsetup"],
                         replacement=replacement)
            phase = "luks_created"
            store.write_checkpoint(enrollment, proof, phase)
            with _partition_handle(proof.target, replacement=replacement) as fd:
                install_pending_automatic_key(enrollment, recovery, recovery,
                                              backup_passphrase=backup_passphrase, device_fd=fd)
            if replacement:
                print("Creating and checking journaled EXT4.", flush=True)
            session = _open_for_filesystem(proof.target, enrollment, dependencies["cryptsetup"],
                                           dependencies["mkfs_ext4"], dependencies["e2fsck"], replacement=replacement)
            phase = "filesystem_created"
            store.write_checkpoint(enrollment, proof, phase)
            _mount_pending(enrollment, session, MOUNT, replacement=replacement)
            phase = "restoring"
            store.write_checkpoint(enrollment, proof, phase)
            if replacement:
                print("Restoring and authenticating all archived data.", flush=True)
            receipt = restore_into_pending(enrollment, proof.primary, copies[0], backup_passphrase,
                                           timeout=max(0.001, deadline-time.monotonic()))
            phase = "restored"
            store.write_checkpoint(enrollment, proof, phase)
            if replacement:
                from .replacement import verify_health
                # Close and reopen the restored physical volume with both
                # independent keys before publishing an active enrollment.
                print("Verifying restored data after recovery and automatic-key reopen.", flush=True)
                session, receipt = _verify_reopens(enrollment, session, receipt, bytes(recovery_bytes),
                                                   replacement=True)
                verify_health(since=started_at)
            store.activate_after_restore(enrollment, receipt)
            active = True
            _close_pending(enrollment, session, MOUNT)
            if replacement:
                _settle(replacement=True)
                raw, mappings = _raw_volume(enrollment)
                if mappings or os.path.lexists("/dev/mapper/" + mapper_name(enrollment)):
                    raise MigrationError("Replacement mapping cleanup not verified")
            session = None
            return {"restored": True, "activated": True, "restart_required": True}
    except Exception:
        if enrollment is not None and not active and phase == "restoring":
            try:
                store.write_checkpoint(enrollment, proof, "restore_failed")
            except Exception:
                pass
        raise MigrationError("Offline conversion stopped at " + phase +
                             "; preserve both encrypted backups and inspect pending recovery state") from None
    finally:
        recovery_bytes[:] = b"\0" * len(recovery_bytes)
        del recovery, backup_passphrase
        # Failure may leave a verified mapping mounted. Never unmount or close
        # it outside the offline lock; supervised recovery must inspect it.

def resume_pending_restore(backup_passphrase, *, timeout=43200, replacement=False, drive_passphrase=None, computer=False):
    """Supervised retry only after verified filesystem creation; never format.

    A fully published and hash-matching restore can be activated after a power
    cut. Nonempty partial staging/published data is left untouched.
    """
    _enabled(replacement=replacement)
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
    started_at = time.time()
    store = EnrollmentStore()
    with _offline_lock(), contextlib.ExitStack() as stack:
        enrollment = store.load()
        if enrollment is None or enrollment.state != "pending":
            raise MigrationError("No pending recovery enrollment")
        checkpoint = store.load_checkpoint(enrollment)
        if computer != (checkpoint["version"] == 2) or (computer and not replacement):
            raise MigrationError("Use the matching supervised migration recovery command")
        if replacement:
            validate_passphrase(drive_passphrase)
            if backup_passphrase == drive_passphrase:
                raise MigrationError("Independent drive recovery passphrase required")
        if checkpoint["phase"] not in ("filesystem_created", "restoring", "restore_failed", "restored"):
            raise MigrationError("Earlier conversion stage interrupted; supervised inspection required")
        raw, mappings = _raw_volume(enrollment)
        if computer:
            from . import computer_migration as cm
            record = cm.validate_resume(enrollment, checkpoint, raw)
            copies = [stack.enter_context(cm.authenticated_archive(
                record, backup_passphrase, raw.disk, deadline=deadline))]
        else:
            if replacement:
                from .replacement import validate_resume
                validate_resume(enrollment, checkpoint)
            first = stack.enter_context(_backup_volume(mount_path=BACKUP_MOUNT))
            second = stack.enter_context(_backup_volume(mount_path=BACKUP_COPY_MOUNT))
            if replacement:
                from .replacement import _assert_disks, ReplacementStore
                record = ReplacementStore().load()
                _assert_disks(usb_system_exclusion(), raw.disk, (first[3], second[3]), source_ids=record["source_ids"])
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
                      "/proc/self/fd/" + str(fd), name], secret=enrollment.key, fds=(fd,), replacement=replacement)
            finally:
                os.close(fd)
            _settle(replacement=replacement)
            fresh, mappings = _raw_volume(enrollment)
            if fresh != raw:
                raise MigrationError("Recovery USB changed after unlock")
        session = _validated_mapping(enrollment, raw, mappings)
        try:
            EncryptedStorage()._check_journal("/dev/mapper/" + session.mapper)
            _mount_pending(enrollment, session, MOUNT, replacement=replacement)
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
            if replacement:
                from .replacement import verify_health
                session, receipt = _verify_reopens(enrollment, session, receipt, drive_passphrase.encode("utf-8"),
                                                   replacement=True)
                verify_health(since=started_at)
            store.activate_after_restore(enrollment, receipt)
            if replacement:
                _close_pending(enrollment, session, MOUNT)
                _settle(replacement=True)
                _, mappings = _raw_volume(enrollment)
                if mappings or os.path.lexists("/dev/mapper/" + mapper_name(enrollment)):
                    raise MigrationError("Replacement mapping cleanup not verified")
            return {"restored": True, "activated": True, "restart_required": True}
        except Exception:
            if store.load() == enrollment:
                store.advance_restore_checkpoint(enrollment, "restore_failed")
            raise MigrationError("Pending restore stopped; existing data and both backups retained") from None
        finally:
            _close_pending(enrollment, session, MOUNT)
            if replacement:
                _settle(replacement=True)
                _, mappings = _raw_volume(enrollment)
                if mappings or os.path.lexists("/dev/mapper/" + mapper_name(enrollment)):
                    raise MigrationError("Pending replacement mapping cleanup not verified")

