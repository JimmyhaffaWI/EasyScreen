"""Getting a box back: reconnect its encrypted drive, or restore an uploaded backup.

Both run in setup_worker with the normal service stopped. Neither formats a drive.
"""
import contextlib
import ctypes
import dataclasses
import os
import secrets
import shutil
import stat
import subprocess
import time
import uuid
from pathlib import Path

from . import settings_copy
from .backup_format import validate_passphrase
from .migration_identity import MigrationError, require_service_stopped
from .secure_enrollment import Enrollment, EnrollmentStore
from .secure_storage import EncryptedStorage, _local_mounts, _raw_volume, _trusted, _validated_mapping, mapper_name
from .storage import MOUNT
from .storage_diagnostics import usb_system_exclusion

TRANSFER = ".easyscreen-transfer"             # downloads and uploads, on the data drive itself
REPLACED = "easyscreen-before-restore"        # what a restore replaced; kept until the next one
UPLOAD = "upload.tar.age"
_DB = "easyscreen/drives.db"
_ENV = {"PATH": "/usr/sbin:/usr/bin:/sbin:/bin", "LC_ALL": "C"}


def encrypted_drive(inventory=None):
    """The one plugged-in LUKS2 drive, as (disk, partition)."""
    inventory = usb_system_exclusion() if inventory is None else inventory
    if any(d["system_disk"] not in (True, False) for d in inventory):
        raise MigrationError("A drive cannot be told apart from the system disk")
    found = []
    for disk in inventory:
        parts = disk["partitions"]
        if (disk["system_disk"] is False and len(parts) == 1 and parts[0]["filesystem"]["type"] == "crypto_luks"
                and (parts[0]["filesystem"].get("encryption") or {}).get("version") == 2):
            found.append((disk, parts[0]))
    if len(found) != 1:
        raise MigrationError("Plug in exactly one encrypted EasyScreen drive")
    return found[0]


def check_reconnect_request(request):
    validate_passphrase(request.get("recovery"))
    disk, part = encrypted_drive()
    previous = EnrollmentStore().load()
    if previous is not None and previous.state != "active":
        raise MigrationError("Finish or cancel the unfinished setup first")
    if previous is not None and previous.luks_uuid != part["uuid"] and request.get("replace_enrolled") is not True:
        raise MigrationError("Confirm that the Pi should switch away from its current encrypted drive")
    return disk, part


def _crypt():
    return _trusted(("/usr/sbin/cryptsetup", "/sbin/cryptsetup", "/usr/bin/cryptsetup"))


def _open_with(path, name, secret, *, run):
    return run([_crypt(), "open", "--type", "luks2", "--key-file", "-", "--keyfile-size", str(len(secret)),
                path, name], input=secret, capture_output=True, timeout=180, env=_ENV).returncode == 0


def _add_key(path, secret, key, *, run):
    """Add this card's own unlock key. No existing keyslot is changed or removed."""
    fd = os.memfd_create("easyscreen-automatic-key", os.MFD_CLOEXEC)
    try:
        os.write(fd, key)
        os.lseek(fd, 0, os.SEEK_SET)
        if run([_crypt(), "luksAddKey", "--key-file", "-", "--keyfile-size", str(len(secret)),
                "--new-keyfile-size", str(len(key)), path, "/proc/self/fd/%d" % fd],
               input=secret, pass_fds=(fd,), capture_output=True, timeout=180, env=_ENV).returncode:
            raise MigrationError("This card's unlock key could not be added to the drive")
    finally:
        os.close(fd)
    if run([_crypt(), "open", "--test-passphrase", "--type", "luks2", "--key-file", "-",
            "--keyfile-size", str(len(key)), path], input=key, capture_output=True,
           timeout=180, env=_ENV).returncode:
        raise MigrationError("The new unlock key did not verify")


def reconnect(request, stage, config, *, run=subprocess.run):
    """Enroll an already encrypted drive on this SD card. Nothing on it is erased."""
    from . import migration_worker as worker
    from .usb_setup import unmount_data
    stage("checking")
    worker.require_service_stopped()
    secret = validate_passphrase(request.get("recovery")).encode("utf-8")
    store = EnrollmentStore()
    with worker._offline_lock():
        unmount_data()
        disk, part = check_reconnect_request(request)
        enrollment = Enrollment("pending", part["partuuid"], disk.get("serial") or "", disk.get("wwn") or "",
                                part["uuid"], str(uuid.uuid4()), secrets.token_bytes(64))
        name = mapper_name(enrollment)
        if os.path.lexists("/dev/mapper/" + name):
            raise MigrationError("This drive is already open. Restart the Pi and try again")
        stage("unlocking")
        if not _open_with(part["path"], name, secret, run=run):
            raise MigrationError("That recovery passphrase did not unlock the drive")
        session = None
        try:
            worker._settle(replacement=True)
            _, fresh = encrypted_drive()
            mappings = (fresh["filesystem"].get("encryption") or {}).get("mappings", [])
            if len(mappings) != 1 or mappings[0].get("filesystem_type") != "ext4" or not mappings[0].get("uuid"):
                raise MigrationError("The drive opened but holds no EasyScreen data")
            enrollment = dataclasses.replace(enrollment, filesystem_uuid=mappings[0]["uuid"])
            raw, live = _raw_volume(enrollment)
            session = _validated_mapping(enrollment, raw, live)
            EncryptedStorage()._check_journal("/dev/mapper/" + name)
            worker._mount_pending(enrollment, session, MOUNT, replacement=True)
            info = os.lstat(os.path.join(MOUNT, _DB))
            if not stat.S_ISREG(info.st_mode):
                raise MigrationError("The drive opened but holds no EasyScreen data")
            stage("keying")
            _add_key(part["path"], secret, enrollment.key, run=run)
            store.adopt(dataclasses.replace(enrollment, state="active"))
            if request.get("restore_settings") is True:
                stage("settings")
                _restore_settings(config, os.path.join(MOUNT, "easyscreen"))
        finally:
            if session is not None:
                worker._close_pending(enrollment, session, MOUNT)
            else:
                run([_crypt(), "close", name], capture_output=True, timeout=60, env=_ENV)


def _restore_settings(config, root):
    from .config import Config
    from .persist import Persist
    cfg = Config(config)
    cfg.persist = Persist()
    saved = settings_copy.load(root)
    if saved and saved.get("maps"):
        _write_wanted(root, saved["maps"])
    return settings_copy.restore(cfg, config, root, cfg.persist)


# ---- maps are left out of downloaded backups and fetched again
WANTED = "maps-wanted.json"


def _write_wanted(root, states):
    import json
    with open(os.path.join(root, WANTED), "w", encoding="utf-8") as stream:
        json.dump(sorted(states), stream)


def wanted_maps(root):
    """States whose offline map still has to be downloaded again. Removes the note once all exist."""
    import json
    path = os.path.join(root, WANTED)
    try:
        with open(path, encoding="utf-8") as stream:
            states = [s for s in json.load(stream) if isinstance(s, str)]
    except (OSError, ValueError, TypeError):
        return []
    missing = [s for s in states if not os.path.exists(os.path.join(root, s + ".pmtiles"))]
    if not missing:
        with contextlib.suppress(OSError):
            os.remove(path)
    return missing


# ---- restore an uploaded backup onto the current encrypted drive
def check_import_request(request):
    validate_passphrase(request.get("backup"))
    enrolled = EnrollmentStore().load()
    if enrolled is None or enrolled.state != "active":
        raise MigrationError("Set up or reconnect an encrypted drive first")
    if not os.path.isfile(os.path.join(MOUNT, TRANSFER, UPLOAD)):
        raise MigrationError("Upload the backup file first")


def _exchange(first, second):
    """Swap two folders in one step, so a power cut leaves one complete copy in place."""
    libc = ctypes.CDLL(None, use_errno=True)
    rename = libc.renameat2
    rename.argtypes = [ctypes.c_int, ctypes.c_char_p, ctypes.c_int, ctypes.c_char_p, ctypes.c_uint]
    rename.restype = ctypes.c_int
    at_cwd = -100
    if rename(at_cwd, os.fsencode(first), at_cwd, os.fsencode(second), 2) != 0:
        raise MigrationError("The restored data could not be put in place; your data is unchanged")


def import_archive(mount_dir, secret, *, timeout=43200):
    """Authenticate the upload, unpack it beside the live data, check it, then swap it in."""
    from .backup_jobs import _scratch
    from .backup_restore import _FLAGS, _StageSink, _verify_tree
    from .backup_verify import _check_sqlite, _decrypt_archive, verify_encrypted_backup
    validate_passphrase(secret)
    transfer = os.path.join(mount_dir, TRANSFER)
    archive = os.path.join(transfer, UPLOAD)
    deadline = time.monotonic() + timeout
    with _scratch(transfer_path(mount_dir), True) as scratch:
        found = verify_encrypted_backup(archive, secret, staging_directory=scratch, timeout=timeout)
    if shutil.disk_usage(mount_dir).free < found["payload_bytes"] + 64 * 1024 * 1024:
        raise MigrationError("Not enough free space on the drive to unpack this backup")
    stage = os.path.join(transfer, "stage-" + secrets.token_hex(8))
    os.mkdir(stage, 0o700)
    fd = os.open(archive, os.O_RDONLY | os.O_NOFOLLOW)
    stage_fd = None
    try:
        stage_fd = os.open(stage, _FLAGS)
        sink = _StageSink(stage_fd, os.fstat(stage_fd).st_dev, deadline)
        result = _decrypt_archive(fd, None, bytearray(secret, "utf-8"), deadline=deadline, prompt_timeout=30,
                                  max_bytes=os.fstat(fd).st_size, database_relative=_DB,
                                  expected_manifest=None, payload_sink=sink, include_manifest=True)
        if result["manifest_sha256"] != found["manifest_sha256"]:
            raise MigrationError("The uploaded backup changed while it was read")
        sink.finish()
        restored = os.path.join(stage, "easyscreen")
        _check_sqlite(Path(restored) / "drives.db", deadline, ("events", "learn"))
        _verify_tree(stage_fd, result["manifest"], deadline=deadline)
        os.chmod(restored, 0o755)
        live = os.path.join(mount_dir, "easyscreen")
        for name in os.listdir(live):             # keep maps already downloaded
            if (name.endswith(".pmtiles") or name.startswith("places-")) and not os.path.exists(
                    os.path.join(restored, name)):
                os.link(os.path.join(live, name), os.path.join(restored, name))
        replaced = os.path.join(mount_dir, REPLACED)
        shutil.rmtree(replaced, ignore_errors=True)
        _exchange(restored, live)                 # restored now holds the previous data
        os.rename(restored, replaced)
        os.sync()
    finally:
        os.close(fd)
        if stage_fd is not None:
            os.close(stage_fd)
        shutil.rmtree(stage, ignore_errors=True)
    os.remove(archive)


def transfer_path(mount_dir=MOUNT):
    """The private folder for downloads and uploads."""
    path = os.path.join(mount_dir, TRANSFER)
    try:
        os.mkdir(path, 0o700)
    except FileExistsError:
        pass
    info = os.lstat(path)
    if not stat.S_ISDIR(info.st_mode) or info.st_uid != os.geteuid() or info.st_mode & 0o077:
        raise MigrationError("The transfer folder on the drive is not private")
    return Path(path)


def restore_upload(request, stage, config, *, run=subprocess.run):
    from . import migration_worker as worker
    from .persist import Persist
    stage("checking")
    require_service_stopped()
    with worker._offline_lock():
        controller = EncryptedStorage(Persist())
        controller.ensure_mounted(MOUNT)
        try:
            check_import_request(request)
            stage("restoring")
            import_archive(MOUNT, request["backup"])
            if request.get("restore_settings") is True:
                stage("settings")
                _restore_settings(config, os.path.join(MOUNT, "easyscreen"))
            else:
                saved = settings_copy.load(os.path.join(MOUNT, "easyscreen"))
                if saved and saved.get("maps"):
                    _write_wanted(os.path.join(MOUNT, "easyscreen"), saved["maps"])
        finally:
            controller.release(MOUNT)
