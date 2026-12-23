"""Guided setup of a new, empty encrypted USB drive, plus the facts the setup page shows.

Destructive work happens only in setup_worker, with the normal service stopped.
A verified backup can be restored onto the new drive. Moving data off the
original drive is computer_migration.
"""
import contextlib
import os
import sqlite3
import stat
import subprocess
import threading
import time

from .backup_format import validate_passphrase, confirm_passphrase
from .migration_identity import (MigrationError, _dev_id, _read_mountinfo, identify_target,
                                 revalidate_target)
from .secure_enrollment import EnrollmentStore
from .secure_storage import _local_mounts, _raw_volume, _trusted, mapper_name
from .storage import BACKUP_DIR, BACKUP_MOUNT, MOUNT, ORIGINAL_MOUNT, PROBE_MOUNT
from .storage_diagnostics import usb_system_exclusion

_PROBE = threading.Lock()
_PLAIN = ("exfat", "vfat", "ext4")


def _protected_originals():
    """Disk identities recorded as originals: these must never be erased."""
    from .computer_migration import ComputerStore
    from .replacement import ReplacementStore
    found = []
    for store in (ComputerStore(), ReplacementStore()):
        record = store.load()
        if record and record["phase"] != "cancelled":
            found.append(record["source_ids"])
    return found


def phrase(target):
    return f"ERASE {target.capacity_bytes // 10 ** 9} GB {target.partuuid[-6:].upper()}"


def holds_backups(part, *, run=subprocess.run):
    """Look for an EasyScreen backup folder on a drive that may be erased. Read-only; fails when it can't look."""
    problem = "The drive could not be checked for backups, so it will not be erased. Format it on a computer first"

    def look(folder):                              # listed, not just tested for: a read error must not pass for "none"
        return BACKUP_DIR in os.listdir(folder)
    mounted = [m for m in _local_mounts() if m["device"] == part["major_minor"] and m.get("root", "/") == "/"]
    options = "ro,nodev,nosuid,noexec" + (",noload" if part["filesystem"]["type"] == "ext4" else "")
    with _PROBE:
        try:
            if mounted:
                return look(mounted[0]["target"])
            os.makedirs(PROBE_MOUNT, mode=0o700, exist_ok=True)
            mount, umount = _trusted(("/usr/bin/mount", "/bin/mount")), _trusted(("/usr/bin/umount", "/bin/umount"))
            if run([mount, "-o", options, part["path"], PROBE_MOUNT], capture_output=True, timeout=60).returncode:
                raise MigrationError(problem)
            try:
                return look(PROBE_MOUNT)
            finally:
                if run([umount, PROBE_MOUNT], capture_output=True, timeout=60).returncode:
                    raise MigrationError("The drive is busy; try again")
        except (OSError, subprocess.SubprocessError):
            raise MigrationError(problem) from None


def candidate(inventory=None):
    """The single drive that may be erased, or a plain reason why there is none."""
    from .replacement import _ids_match
    inventory = usb_system_exclusion() if inventory is None else inventory
    if any(d["system_disk"] not in (True, False) for d in inventory):
        raise MigrationError("A drive cannot be told apart from the system disk")
    backup = {m["device"] for m in _local_mounts() if m["target"] == BACKUP_MOUNT}
    disks = [d for d in inventory if d["system_disk"] is False
             and not backup & {p["major_minor"] for p in d["partitions"]}]
    if len(disks) != 1:
        raise MigrationError("Plug in exactly one USB drive: the one to erase" if disks else
                             "Plug in the USB drive to prepare")
    disk = disks[0]
    if any(_ids_match(ids, disk) for ids in _protected_originals()):
        raise MigrationError("This is your retained original drive. It will not be erased")
    parts = disk["partitions"]
    if len(parts) == 1 and parts[0]["filesystem"]["type"] == "crypto_luks":
        raise MigrationError("This drive is already encrypted. It will not be erased here")
    if len(parts) != 1 or parts[0]["filesystem"]["type"] not in _PLAIN:
        raise MigrationError("The drive needs a single exFAT, FAT32 or EXT4 partition. "
                             "Format it that way on a computer first")
    if holds_backups(parts[0]):
        raise MigrationError("This drive holds EasyScreen backups. It will not be erased. "
                             "Unplug it and plug in the drive to prepare")
    return identify_target(parts[0]["major_minor"], inventory=inventory), disk, parts[0]


def status():
    store = EnrollmentStore()
    cancellable = store.quick_pending()
    try:
        enrolled = store.load()
    except Exception:
        if not cancellable:
            raise
        enrolled = None
    result = {"enrolled": bool(enrolled and enrolled.state == "active"),
              "unfinished": cancellable or bool(enrolled and enrolled.state == "pending"),
              "cancellable": cancellable}
    try:
        target, disk, part = candidate()
        space = part.get("filesystem_space") or {}
        result["drive"] = {"model": (disk.get("model") or "USB drive").strip(),
                           "capacity_bytes": target.capacity_bytes, "filesystem": target.filesystem,
                           "used_bytes": space.get("used_bytes"), "confirmation": phrase(target),
                           "current_data": any(m["device"] == part["major_minor"] and m["target"] == MOUNT
                                               for m in _local_mounts())}
    except MigrationError as exc:
        result["reason"] = str(exc)
    except Exception:
        result["reason"] = "The connected drives could not be identified safely"
    return result


def check_request(request):
    """Reject a bad request before anything is stopped."""
    target = candidate()[0]
    if request.get("typed") != phrase(target):
        raise MigrationError("Type the confirmation exactly as shown")
    if request.get("no_data_needed") is not True:
        raise MigrationError("Confirm that nothing on the drive is needed")
    recovery = request.get("recovery")
    validate_passphrase(recovery)
    if recovery != request.get("repeat"):
        raise MigrationError("The two recovery passphrases differ")
    enrolled = EnrollmentStore().load()
    if enrolled is not None and enrolled.state != "active":
        raise MigrationError("Finish or cancel the unfinished setup first")
    if enrolled is not None and request.get("replace_enrolled") is not True:
        raise MigrationError("Confirm that the Pi should switch away from its current encrypted drive")
    return target


def unmount_data(target=None, *, run=subprocess.run):
    """Cleanly release the data mount once the service is stopped. Never forced."""
    if any(m["target"] == MOUNT for m in _local_mounts()):
        umount = _trusted(("/usr/bin/umount", "/bin/umount"))
        if run([umount, MOUNT], capture_output=True, timeout=60).returncode:
            raise MigrationError("The data drive is busy and could not be unmounted")
    store = EnrollmentStore()
    try:
        enrolled = store.load()
    except Exception:
        if not store.quick_pending():
            raise
        enrolled = None
    if enrolled is not None and os.path.lexists("/dev/mapper/" + mapper_name(enrolled)):
        crypt = _trusted(("/usr/sbin/cryptsetup", "/sbin/cryptsetup", "/usr/bin/cryptsetup"))
        if run([crypt, "close", mapper_name(enrolled)], capture_output=True, timeout=60).returncode:
            raise MigrationError("The previous encrypted mapping is still in use")


def mount_original(*, run=subprocess.run):
    """Mount the one other USB drive read-only, as the source of a migration."""
    from .migration_identity import active_target
    spare = active_target()
    others = [d for d in usb_system_exclusion()
              if d["system_disk"] is False and d["major_minor"] != spare.disk_device]
    if (len(others) != 1 or len(others[0]["partitions"]) != 1
            or others[0]["partitions"][0]["filesystem"]["type"] not in _PLAIN):
        raise MigrationError("Plug in the original drive next to the tested spare, and nothing else")
    part = others[0]["partitions"][0]
    if any(m["device"] == part["major_minor"] or m["target"] == ORIGINAL_MOUNT for m in _local_mounts()):
        raise MigrationError("The original drive or its mount point is already in use")
    os.makedirs(ORIGINAL_MOUNT, mode=0o755, exist_ok=True)
    if os.listdir(ORIGINAL_MOUNT):
        raise MigrationError("The original mount point is not empty")
    options = "ro,nodev,nosuid,noexec" + (",noload" if part["filesystem"]["type"] == "ext4" else "")
    mount = _trusted(("/usr/bin/mount", "/bin/mount"))
    if run([mount, "-o", options, part["path"], ORIGINAL_MOUNT], capture_output=True, timeout=60).returncode:
        raise MigrationError("The original drive could not be mounted read-only")


def _create_database(mount_dir):
    root = os.path.join(mount_dir, "easyscreen")
    os.mkdir(root, 0o755)
    path = os.path.join(root, "drives.db")
    with contextlib.closing(sqlite3.connect(path)) as db:
        db.execute("PRAGMA user_version=0")
        db.execute("VACUUM")
    fd = os.open(path, os.O_RDONLY)
    try:
        os.fsync(fd)
    finally:
        os.close(fd)
    fd = os.open(root, os.O_RDONLY | os.O_DIRECTORY)
    try:
        os.fsync(fd)
    finally:
        os.close(fd)
    os.sync()


def quick_initialize(request, stage, *, timeout=43200, fill=None):
    """LUKS2 + journaled EXT4 on an authorized empty drive. Offline only.

    Quick mode does not sanitize old plaintext; ``thorough`` overwrites and
    reads the old partition first (flash wear levelling still limits that).
    """
    from . import migration_worker as worker
    from . import migration_plan
    from .replacement import verify_health
    from .secure_storage import install_pending_automatic_key
    stage("checking")
    worker.require_service_stopped()
    recovery = confirm_passphrase(request.get("recovery"), request.get("repeat"))
    deadline, started = time.monotonic() + timeout, time.time()
    dependencies = migration_plan.check_conversion_dependencies()
    store = EnrollmentStore()
    with worker._offline_lock():
        unmount_data()
        target = revalidate_target(check_request(request), "unmounted")
        verify_health()
        enrollment = store.begin_new(target)
        session = None
        try:
            if request.get("thorough") is True:
                stage("overwriting")
                worker._overwrite(target, deadline=deadline, replacement=True)
            stage("encrypting")
            key_bytes = recovery.encode("utf-8")
            worker._format_luks(target, enrollment, key_bytes, dependencies["cryptsetup"], replacement=True)
            with worker._partition_handle(target, replacement=True) as fd:
                install_pending_automatic_key(enrollment, recovery, recovery,
                                              backup_passphrase=os.urandom(32).hex(), device_fd=fd)
            stage("formatting")
            session = worker._open_for_filesystem(target, enrollment, dependencies["cryptsetup"],
                        dependencies["mkfs_ext4"], dependencies["e2fsck"], replacement=True)
            worker._mount_pending(enrollment, session, MOUNT, replacement=True)
            if fill is None:
                _create_database(MOUNT)
            else:
                stage("restoring")
                fill(enrollment)
            stage("verifying")
            for key in (key_bytes, enrollment.key):
                worker._close_pending(enrollment, session, MOUNT)
                session = None
                worker._settle(replacement=True)
                session = worker._reopen(enrollment, key, replacement=True)
                info = os.stat(os.path.join(MOUNT, "easyscreen", "drives.db"))
                if not stat.S_ISREG(info.st_mode) or _dev_id(info.st_dev) != session.device:
                    raise MigrationError("Reopened drive did not verify")
            worker._close_pending(enrollment, session, MOUNT)
            session = None
            verify_health(since=started)
            store.activate_new(enrollment)
        except Exception:
            # Release what this run opened; a leftover pending record still
            # blocks plaintext fallback until the user cancels or retries.
            if session is not None:
                with contextlib.suppress(Exception):
                    worker._close_pending(enrollment, session, MOUNT)
            raise


def mount_backup(*, run=subprocess.run):
    """Mount the one unused EXT4 USB drive as the backup drive. Never formats."""
    mounts = _local_mounts()
    if any(m["target"] == BACKUP_MOUNT for m in mounts):
        raise MigrationError("A backup drive is already mounted")
    used = {m["device"] for m in mounts}
    found = [d["partitions"][0] for d in usb_system_exclusion()
             if d["system_disk"] is False and len(d["partitions"]) == 1
             and d["partitions"][0]["filesystem"]["type"] == "ext4"
             and d["partitions"][0]["major_minor"] not in used]
    if len(found) != 1:
        raise MigrationError("Plug in exactly one unused EXT4 USB drive for backups")
    os.makedirs(BACKUP_MOUNT, mode=0o755, exist_ok=True)
    if os.listdir(BACKUP_MOUNT):
        raise MigrationError("The backup mount point is not empty")
    mount = _trusted(("/usr/bin/mount", "/bin/mount"))
    if run([mount, "-o", "rw,nodev,nosuid,noexec", found[0]["path"], BACKUP_MOUNT],
           capture_output=True, timeout=60).returncode:
        raise MigrationError("The backup drive could not be mounted")


def release_backup(*, run=subprocess.run):
    """Cleanly unmount the backup drive so it can be unplugged and kept."""
    if not any(m["target"] == BACKUP_MOUNT for m in _local_mounts()):
        return
    umount = _trusted(("/usr/bin/umount", "/bin/umount"))
    if run([umount, BACKUP_MOUNT], capture_output=True, timeout=60).returncode:
        raise MigrationError("The backup drive is busy; try again")


def backup_mounted():
    return any(m["target"] == BACKUP_MOUNT for m in _local_mounts())


def check_restore_request(request):
    """Everything that can be refused before the service is stopped."""
    from .backup_jobs import _NAME
    name = request.get("name")
    if not isinstance(name, str) or not _NAME.fullmatch(name):
        raise MigrationError("Choose a backup to restore")
    validate_passphrase(request.get("backup"))
    if request.get("backup") == request.get("recovery"):
        raise MigrationError("The new drive needs a passphrase different from the backup's")
    if not backup_mounted():
        raise MigrationError("Mount the backup drive first")
    return check_request(request)


def restore(request, stage, *, timeout=43200):
    """Authenticate the whole backup, then prepare a new drive and restore onto it.

    Nothing is erased unless the backup verifies first. The backup is only read.
    """
    from . import migration_worker as worker
    from .backup_jobs import _backup_volume, _scratch, _open_archive, _file_identity
    from .backup_restore import restore_into_pending, verify_restored_volume
    from .backup_verify import verify_encrypted_backup
    from .migration_identity import _sysfs_number
    from .migration_proof import CopyProof
    stage("checking")
    worker.require_service_stopped()
    target = check_restore_request(request)
    name, secret = request["name"], request["backup"]
    with _backup_volume(mount_path=BACKUP_MOUNT) as (directory, _, _, disk, uuid, encrypted):
        if disk == target.disk_device:
            raise MigrationError("The backup drive cannot also be the drive to erase")
        stage("reading")
        with _scratch(directory, encrypted) as scratch:
            found = verify_encrypted_backup(directory / name, secret, staging_directory=scratch,
                                            include_manifest=True, timeout=timeout)
        # Leave room for LUKS2 and EXT4 overhead.
        if found["payload_bytes"] > target.capacity_bytes * 9 // 10:
            raise MigrationError("The new drive is too small for this backup")
        info = found["file_identity"]
        identity = (info["device"], info["inode"], found["size_bytes"], info["mtime_ns"], info["ctime_ns"])
        with _open_archive(directory, name) as stream:
            if _file_identity(os.fstat(stream.fileno())) != identity:
                raise MigrationError("The backup changed after it was checked")
            copy = CopyProof(BACKUP_MOUNT, disk, _sysfs_number(disk, "diskseq"), uuid, name, identity,
                             found["ciphertext_sha256"], found["manifest_sha256"])

            def fill(enrollment):
                receipt = restore_into_pending(enrollment, copy, stream, secret,
                                               mount_dir=MOUNT, timeout=timeout)
                verify_restored_volume(enrollment, receipt, mount_dir=MOUNT, timeout=timeout)

            quick_initialize(request, stage, timeout=timeout, fill=fill)


def release_original(*, run=subprocess.run):
    """Safely unmount the original so it can be unplugged and kept."""
    if not any(m["target"] == ORIGINAL_MOUNT for m in _local_mounts()):
        return
    umount = _trusted(("/usr/bin/umount", "/bin/umount"))
    if run([umount, ORIGINAL_MOUNT], capture_output=True, timeout=60).returncode:
        raise MigrationError("The original drive is busy; try again")


def migration_facts():
    """What the guided migration needs to show after the computer copy is verified."""
    from .computer_migration import ComputerStore
    record = ComputerStore().load()
    if not record or record["phase"] not in ("prepared", "provisioning"):
        return None
    facts = {"phase": record["phase"], "pc_verified": bool(record["pc_verified_sha256"]),
             "original_mounted": any(m["target"] == ORIGINAL_MOUNT for m in _local_mounts())}
    if record["phase"] == "prepared":
        from .migration_identity import active_target
        from .replacement import phrase as spare_phrase
        with contextlib.suppress(Exception):
            facts["confirmation"] = spare_phrase(active_target())
    return facts
