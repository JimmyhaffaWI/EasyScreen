"""Installer backup jobs. Never format, mount, unmount, or restore a drive.

An administrator mounts an independent EXT4 USB volume at BACKUP_MOUNT.
Only authenticated local/tunnel requests may start jobs. The active USB
remains in use; SQLite online backup captures a consistent point in time.
"""
import contextlib
import datetime
import os
import re
import secrets
import stat
import tempfile
import threading
from pathlib import Path

from .backup_crypto import check_age
from .backup_encrypt import _HEADER, create_encrypted_backup
from .backup_format import confirm_passphrase, validate_passphrase
from .backup_prepare import backup_inventory, snapshot_database
from .backup_verify import verify_encrypted_backup
from .storage import BACKUP_COPY_MOUNT, BACKUP_DIR, BACKUP_MOUNT, MOUNT
from .storage_diagnostics import usb_system_exclusion

_NAME = re.compile(r"easyscreen-[0-9]{8}T[0-9]{6}Z-[0-9a-f]{16}\.tar\.age")
_DATABASE = "easyscreen/drives.db"
_MARGIN = 32 * 1024 * 1024


class BackupJobError(RuntimeError):
    pass


def _mount(path):
    matches = []
    with open("/proc/self/mountinfo", encoding="utf-8") as stream:
        for line in stream:
            left, right = line.rstrip("\n").split(" - ", 1)
            fields, fs = left.split(), right.split()
            if fields[4] == path:
                matches.append((fields[0], fields[2], fields[3], fields[5], fs[0]))
    if len(matches) != 1 or matches[0][2] != "/":
        raise BackupJobError("An independent, directly mounted storage volume is required")
    return matches[0]


def _block_identity(info):
    return f"{os.major(info.st_dev)}:{os.minor(info.st_dev)}"


def _file_identity(info):
    return (info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns, info.st_ctime_ns)


def _find_usb(devices, ident):
    matches = []
    for disk in devices:
        for part in [disk] + disk["partitions"]:
            if part["major_minor"] == ident:
                matches.append((disk, part, part.get("filesystem", {}).get("type"), False))
            encryption = part.get("filesystem", {}).get("encryption") or {}
            for mapping in encryption.get("mappings", []):
                if mapping["major_minor"] == ident:
                    matches.append((disk, part, mapping["filesystem_type"], True))
    if len(matches) != 1:
        raise BackupJobError("Storage device identity is missing or ambiguous")
    disk, part, fs, encrypted = matches[0]
    if disk["system_disk"] or not part.get("uuid"):
        raise BackupJobError("System, swap, or unidentified drives cannot be used")
    return disk["major_minor"], part["uuid"], fs, encrypted


def _mount_identity(path, fd):
    mount = _mount(path)
    if _block_identity(os.fstat(fd)) != mount[1]:
        raise BackupJobError("Mounted volume identity changed")
    return mount


@contextlib.contextmanager
def _backup_volume(*, create=False, mount_path=BACKUP_MOUNT):
    if mount_path not in (BACKUP_MOUNT, BACKUP_COPY_MOUNT):
        raise BackupJobError("Unknown backup mount location")
    fd = os.open(mount_path, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW)
    try:
        mount = _mount_identity(mount_path, fd)
        if mount[-1] != "ext4" or "rw" not in mount[3].split(","):
            raise BackupJobError("Backup destination must be a mounted writable EXT4 volume")
        disk, uuid, fs, encrypted = _find_usb(usb_system_exclusion(), mount[1])
        if fs != "ext4":
            raise BackupJobError("Backup destination filesystem could not be verified")
        if create:
            try:
                os.mkdir(BACKUP_DIR, 0o700, dir_fd=fd)
            except FileExistsError:
                pass
        directory = Path("/proc/self/fd") / str(fd) / BACKUP_DIR
        try:
            info = directory.lstat()
        except FileNotFoundError:
            if create:
                raise
            # Listing an empty destination must not create files.
            yield directory, fd, mount, disk, uuid, encrypted
            return
        if (not stat.S_ISDIR(info.st_mode) or info.st_uid != os.geteuid() or
                info.st_mode & 0o077 or info.st_dev != os.fstat(fd).st_dev or
                os.path.ismount(directory)):
            raise BackupJobError("Backup directory must be private and on the selected volume")
        yield directory, fd, mount, disk, uuid, encrypted
        if _mount_identity(mount_path, fd) != mount:
            raise BackupJobError("Backup destination changed")
    finally:
        os.close(fd)


def _source(app, destination_disk):
    storage = app.storage
    if storage is None:
        raise BackupJobError("No active USB storage")
    with storage.lock:
        if not storage.usb() or storage.root != os.path.join(MOUNT, "easyscreen"):
            raise BackupJobError("Connect the active EasyScreen USB at its standard mount")
        root = Path(MOUNT)
        info = root.stat()
        mount = _mount(MOUNT)
        active = os.stat(storage.dev)
        data_root = Path(storage.root).lstat()
        if (_block_identity(info) != mount[1] or not stat.S_ISBLK(active.st_mode) or
                active.st_rdev != info.st_dev or not stat.S_ISDIR(data_root.st_mode) or
                data_root.st_dev != info.st_dev):
            raise BackupJobError("Source mount identity changed")
        disk, uuid, fs, _ = _find_usb(usb_system_exclusion(), mount[1])
        if disk == destination_disk or not fs in ("exfat", "vfat", "ext4"):
            raise BackupJobError("Source and destination must be separate supported USB disks")
        if not storage.volume_id or storage.volume_id != storage.identity(storage.dev):
            raise BackupJobError("Active USB identity is not stable")
        # The ordinary ride history lives on SD. A custom configuration
        # writing it onto USB is not supported until that writer is quiesced.
        ride = getattr(app.hub, "ride_path", None)
        if ride:
            target = Path(ride).resolve()
            if root == target or root in target.parents or (
                    target.parent.exists() and target.parent.stat().st_dev == info.st_dev):
                raise BackupJobError("Custom USB ride-history writer must be stopped first")
        return root, (mount, disk, uuid, info.st_dev, info.st_ino)


def _stable_inventory(inventory):
    # Only the live SQLite database and its sidecars may change while copying.
    return (inventory["source_device"], inventory["source_inode"],
            [entry for entry in inventory["entries"]
             if entry["kind"] not in ("sqlite_snapshot", "sqlite_sidecar")])


def _space(path):
    info = os.statvfs(path)
    return info.f_bavail * info.f_frsize


@contextlib.contextmanager
def _scratch(directory, encrypted, source_device=None):
    # Encrypted EXT4 destination: plaintext is protected by that unlocked
    # LUKS volume. Otherwise only verified tmpfs with NO active swap is allowed.
    if encrypted:
        parent = directory
    else:
        mount = _mount("/run")
        if mount[-1] != "tmpfs" or _block_identity(os.stat("/run")) != mount[1]:
            raise BackupJobError("Safe RAM staging unavailable")
        with open("/proc/swaps", encoding="utf-8") as stream:
            lines = stream.read().splitlines()
        if not lines or lines[0].split() != ["Filename", "Type", "Size", "Used", "Priority"] or len(lines) != 1:
            raise BackupJobError("Active swap prevents private RAM staging; use encrypted backup storage")
        parent = "/run"
    with tempfile.TemporaryDirectory(prefix=".easyscreen-backup-", dir=parent) as scratch:
        if source_device is not None and os.stat(scratch).st_dev == source_device:
            raise BackupJobError("Scratch storage is on the source volume")
        yield Path(scratch)


def _name(value):
    if not isinstance(value, str) or not _NAME.fullmatch(value):
        raise BackupJobError("Unknown backup")
    return value


def _open_archive(directory, name):
    fd = os.open(directory / _name(name), os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
    try:
        info = os.fstat(fd)
        if (not stat.S_ISREG(info.st_mode) or info.st_size <= len(_HEADER) or
                os.pread(fd, len(_HEADER), 0) != _HEADER):
            raise BackupJobError("Invalid encrypted backup file")
        return os.fdopen(fd, "rb")
    except BaseException:
        os.close(fd)
        raise


class BackupManager:
    def __init__(self, app):
        self.app = app
        self.lock = threading.RLock()
        self.job = {"running": False, "phase": "idle", "message": ""}
        self.verified = {}
        self.exported = None

    @property
    def running(self):
        with self.lock:
            return self.job["running"]

    def status(self, *, secure=False):
        with self.lock:
            result = {"job": dict(self.job), "backups": [], "ready": False, "export": self.exported,
                      "secure_connection": secure, "format_authorized": False}
            verified = dict(self.verified)
        if not secure:
            result["reason"] = "Open the installer through a local SSH tunnel to enter a recovery passphrase."
            result["job"] = {"running": False, "phase": "unavailable", "message": ""}
            return result
        try:
            with _backup_volume() as (directory, fd, mount, disk, uuid, encrypted):
                for path in sorted(directory.glob("*.tar.age"), reverse=True):
                    if not _NAME.fullmatch(path.name):
                        continue
                    info = path.lstat()
                    if not stat.S_ISREG(info.st_mode):
                        continue
                    proof = verified.get((uuid, path.name))
                    valid = bool(proof and proof["identity"] == _file_identity(info))
                    result["backups"].append({"name": path.name, "size_bytes": info.st_size,
                                              "verified": valid, "source_manifest_matched": bool(valid and proof["source_manifest_matched"]),
                                              "sha256": proof["sha256"] if valid else None})
                result["available_bytes"] = _space(Path("/proc/self/fd") / str(fd))
                if result["job"]["running"]:
                    return result
                check_age()
                try:
                    _source(self.app, disk)
                    result["source_ready"] = True
                except (OSError, RuntimeError, ValueError):
                    result["source_ready"] = False
                # Probe only the staging prerequisites, not create any files.
                if not encrypted:
                    if _mount("/run")[-1] != "tmpfs":
                        raise BackupJobError("Safe RAM staging unavailable")
                    with open("/proc/swaps", encoding="utf-8") as stream:
                        if len(stream.read().splitlines()) != 1:
                            raise BackupJobError("Use encrypted backup storage when swap is active")
                result["ready"] = secure
                if not result["source_ready"]:
                    result["reason"] = "Connect the active EasyScreen data USB to create a new backup."
        except BackupJobError as exc:
            result["reason"] = str(exc)
        except (OSError, RuntimeError, ValueError):
            result["reason"] = "Connect a separate EXT4 backup USB at /mnt/easyscreen-backups and install age."
        return result

    def start(self, action, form):
        if action == "create":
            secret = confirm_passphrase(form.get("passphrase"), form.get("confirmation"))
        elif action == "verify":
            secret = validate_passphrase(form.get("passphrase"))
            if len(secret.encode("utf-8")) > 1024:
                raise ValueError("Recovery passphrase is too long")
        else:
            raise BackupJobError("Unknown backup operation")
        name = _name(form.get("name")) if action == "verify" else None
        with self.app.op_lock:
            self.app._not_busy()
            if action == "create" and getattr(getattr(self.app, "hardware_test", None), "recovery_required", False) is True:
                raise BackupJobError("Spare USB test recovery must be verified before creating backups")
            if getattr(self.app, "maintenance_pending", False):
                raise BackupJobError("Wait until the scheduled maintenance restart completes")
            with self.lock:
                if self.job["running"]:
                    raise BackupJobError("A backup job is already running")
                self.job = {"running": True, "phase": action, "message": "Checking storage"}
            worker = threading.Thread(target=self._work, args=(action, name, secret),
                                      name="usb-backup", daemon=True)
            try:
                worker.start()
            except BaseException:
                self._finish(False, "Unable to start backup job")
                raise
        return {"started": action}

    def _phase(self, phase, message):
        with self.lock:
            self.job.update(phase=phase, message=message)

    def _finish(self, ok, message):
        with self.lock:
            self.job = {"running": False, "phase": "complete" if ok else "failed",
                        "message": message}

    def _work(self, action, name, secret):
        try:
            with _backup_volume(create=action == "create") as (directory, fd, mount, disk, uuid, encrypted):
                check_age()
                expected = None
                source_device = None
                if action == "create":
                    root, identity = _source(self.app, disk)
                    source_device = identity[-2]
                    inventory = backup_inventory(root)
                    if inventory["source_device"] != source_device:
                        raise BackupJobError("Source identity changed")
                    db_bytes = sum(e.get("size_bytes", 0) for e in inventory["entries"]
                                   if e["kind"] in ("sqlite_snapshot", "sqlite_sidecar"))
                    needed = inventory["file_bytes"] + db_bytes + _MARGIN + len(inventory["entries"]) * 4096
                    if _space(directory) < needed:
                        raise BackupJobError("Insufficient space on the independent backup drive")
                    name = ("easyscreen-" + datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%SZ")
                            + "-" + secrets.token_hex(8) + ".tar.age")
                    with _scratch(directory, encrypted, source_device) as scratch:
                        if _space(scratch) < db_bytes + _MARGIN:
                            raise BackupJobError("Not enough safe snapshot staging space")
                        self._phase("snapshot", "Creating consistent intelligence database snapshot")
                        snapshot = snapshot_database(root / _DATABASE, scratch / "snapshot.db")
                        if _source(self.app, disk)[1] != identity:
                            raise BackupJobError("Source identity changed")
                        self._phase("encrypt", "Encrypting the complete USB inventory")
                        created = create_encrypted_backup(root, inventory, snapshot, directory / name,
                                                          secret, secret)
                        expected = created["manifest"]
                    if (_source(self.app, disk)[1] != identity or
                            _stable_inventory(backup_inventory(root)) != _stable_inventory(inventory)):
                        raise BackupJobError("Source files changed; the backup is not verified against the original source")
                self._phase("verify", "Checking authenticated decryption, file hashes and database integrity")
                with _scratch(directory, encrypted, source_device) as scratch:
                    checked = verify_encrypted_backup(directory / name, secret, staging_directory=scratch,
                                                      source_device=source_device, expected_manifest=expected)
                with _open_archive(directory, name) as stream:
                    info = os.fstat(stream.fileno())
                    identity_now = _file_identity(info)
                    expected_identity = checked["file_identity"]
                    if identity_now != (expected_identity["device"], expected_identity["inode"],
                                        checked["size_bytes"], expected_identity["mtime_ns"],
                                        expected_identity["ctime_ns"]):
                        raise BackupJobError("Backup file changed after verification")
            with self.lock:
                self.verified[(uuid, name)] = {"identity": identity_now, "sha256": checked["ciphertext_sha256"],
                                               "source_manifest_matched": checked["source_manifest_matched"]}
            self._finish(True, "Encrypted backup verified. Download and keep an independent copy.")
        except BackupJobError as exc:
            self._finish(False, str(exc))
        except Exception:
            # No paths, terminal output, archive names or passphrases in logs.
            self._finish(False, "Backup operation failed. Check storage, free space and recovery passphrase; no formatting occurred.")
        finally:
            del secret

    # ---- download straight from the data drive: no second drive, maps left out
    def export(self, form):
        secret = confirm_passphrase(form.get("passphrase"), form.get("confirmation"))
        with self.app.op_lock:
            self.app._not_busy()
            if getattr(self.app, "maintenance_pending", False):
                raise BackupJobError("Wait until the scheduled maintenance restart completes")
            with self.lock:
                if self.job["running"]:
                    raise BackupJobError("A backup job is already running")
                self.job = {"running": True, "phase": "export", "message": "Checking storage"}
            worker = threading.Thread(target=self._export, args=(secret,), name="usb-export", daemon=True)
            try:
                worker.start()
            except BaseException:
                self._finish(False, "Unable to start backup job")
                raise
        return {"started": "export"}

    def _export(self, secret):
        from .recovery import transfer_path
        try:
            check_age()
            root, identity = _source(self.app, None)
            if identity[0][-1] != "ext4":
                raise BackupJobError("Downloading needs an EXT4 data drive, such as an encrypted EasyScreen drive")
            encrypted = self.app.storage.secure is not None and self.app.storage.secure.status == "unlocked"
            directory = transfer_path(root)
            for old in directory.glob("easyscreen-*.tar.age"):
                old.unlink()
            inventory = backup_inventory(root, skip_maps=True)
            db_bytes = sum(e.get("size_bytes", 0) for e in inventory["entries"]
                           if e["kind"] in ("sqlite_snapshot", "sqlite_sidecar"))
            if _space(directory) < inventory["file_bytes"] + db_bytes * 2 + _MARGIN:
                raise BackupJobError("Not enough free space on the drive to build the backup")
            name = ("easyscreen-" + datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%SZ")
                    + "-" + secrets.token_hex(8) + ".tar.age")
            with _scratch(directory, encrypted) as scratch:
                self._phase("snapshot", "Copying the intelligence database")
                snapshot = snapshot_database(root / _DATABASE, scratch / "snapshot.db")
                self._phase("encrypt", "Encrypting your backup")
                created = create_encrypted_backup(root, inventory, snapshot, directory / name,
                                                  secret, secret, same_device=True)
            self._phase("verify", "Checking the backup")
            with _scratch(directory, encrypted) as scratch:
                verify_encrypted_backup(directory / name, secret, staging_directory=scratch,
                                        expected_manifest=created["manifest"])
            if _source(self.app, None)[1] != identity:
                (directory / name).unlink()
                raise BackupJobError("The data drive changed while the backup was made")
            with self.lock:
                self.exported = name
            self._finish(True, "Backup ready to download.")
        except BackupJobError as exc:
            self._finish(False, str(exc))
        except Exception:
            self._finish(False, "The backup could not be made. Check the drive and free space.")

    @contextlib.contextmanager
    def export_download(self, name):
        from .recovery import TRANSFER
        with _open_archive(Path(MOUNT) / TRANSFER, name) as stream:
            yield stream, os.fstat(stream.fileno()).st_size

    def receive(self, stream, length):
        """Save an uploaded backup onto the encrypted data drive. It is checked when restored."""
        from .recovery import UPLOAD, transfer_path
        with self.app.op_lock:
            self.app._not_busy()
            if getattr(self.app, "maintenance_pending", False):
                raise BackupJobError("Wait until the scheduled maintenance restart completes")
            with self.lock:
                if self.job["running"]:
                    raise BackupJobError("A backup job is already running")
                self.job = {"running": True, "phase": "upload", "message": "Receiving your backup file"}
        ok = False
        try:
            root, _ = _source(self.app, None)
            if self.app.storage.secure is None or self.app.storage.secure.status != "unlocked":
                raise BackupJobError("Set up or reconnect an encrypted drive first")
            directory = transfer_path(root)
            target = directory / UPLOAD
            target.unlink(missing_ok=True)
            if _space(directory) < length * 2 + _MARGIN:
                raise BackupJobError("Not enough free space on the drive for this backup")
            fd = os.open(target, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o600)
            try:
                with os.fdopen(fd, "wb") as output:
                    left = length
                    while left:
                        data = stream.read(min(left, 1 << 20))
                        if not data:
                            raise BackupJobError("The upload stopped early; try again")
                        output.write(data)
                        left -= len(data)
                    output.flush()
                    os.fsync(output.fileno())
                with open(target, "rb") as check:
                    if check.read(len(_HEADER)) != _HEADER:
                        raise BackupJobError("That file is not an EasyScreen backup")
                ok = True
            finally:
                if not ok:
                    target.unlink(missing_ok=True)
        finally:
            self._finish(ok, "Backup file received. Enter its passphrase to restore it." if ok
                         else "The upload did not finish.")

    @contextlib.contextmanager
    def download(self, name):
        with _backup_volume() as (directory, *_):
            with _open_archive(directory, name) as stream:
                yield stream, os.fstat(stream.fileno()).st_size

