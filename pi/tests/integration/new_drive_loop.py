"""New-drive setup against a disposable disk image with real storage tools.

GitHub-hosted runners only, inside a private mount namespace. Real: lsblk parsing,
sysfs topology checks, cryptsetup, mkfs/e2fsck, mount, keyslots, key files and the
normal boot unlock. Faked: that the loop device is a USB disk, that no service is
running, the Pi power check and the SD card location. It never names a physical disk.
"""
import contextlib
import json
import os
import sqlite3
import subprocess
import tempfile
import traceback
from pathlib import Path
from unittest.mock import patch

from easyscreen_pi import (migration_worker as worker, secure_enrollment as enroll,
                           secure_storage as secure, storage_diagnostics as diagnostics, usb_setup)
from easyscreen_pi.migration_identity import (MigrationError, TargetIdentity, _assert_topology,
                                              _sysfs_number, assert_mount_state)
from easyscreen_pi.persist import Persist

FIRST = "disposable first drive passphrase 41"
SECOND = "disposable second drive passphrase 97"


def run(*args, **kw):
    return subprocess.run(args, check=True, capture_output=True, text=True, timeout=600, **kw).stdout


class Drive:
    """One image file exposed as a single-partition disk."""

    def __init__(self, path):
        with open(path, "wb") as stream:
            stream.truncate(320 * 1024 * 1024)
        run("sfdisk", path, input="label: dos\nstart=2048, type=c\n")
        self.disk = run("losetup", "--find", "--show", "--partscan", path).strip()
        self.part = self.disk + "p1"
        run("udevadm", "settle", "--timeout=15")
        run("mkfs.vfat", self.part)
        run("udevadm", "settle", "--timeout=15")

    def inventory(self):
        def lsblk(command, **kw):
            result = subprocess.run(list(command) + [self.disk], **kw)
            data = json.loads(result.stdout)
            data["blockdevices"][0].update(type="disk", tran="usb", serial=Path(self.disk).name)
            return subprocess.CompletedProcess(command, 0, json.dumps(data), "")
        devices = REAL_INVENTORY(run=lsblk)
        for device in devices:
            device["system_disk"] = False
        return devices

    def close(self):
        run("losetup", "--detach", self.disk)


REAL_INVENTORY = diagnostics.usb_inventory


def identify(partition_device, *, inventory=None):
    disk = inventory[0]
    part = disk["partitions"][0]
    target = TargetIdentity(disk["path"], disk["major_minor"], part["path"], part["major_minor"],
                            disk["serial"], "", _sysfs_number(disk["major_minor"], "diskseq"),
                            part["partuuid"], part["uuid"], part["filesystem"]["type"],
                            part["capacity_bytes"])
    _assert_topology(target)
    return target


def revalidate(target, state):
    _assert_topology(target)
    assert_mount_state(target, state)
    return target


def ancestors(device):
    """Real kernel parent of the mapping, reported as the owning whole disk."""
    slaves = os.listdir(f"/sys/dev/block/{device}/slaves")
    assert len(slaves) == 1, slaves
    disk = Path("/sys/class/block", slaves[0]).resolve().parent
    return [{"major_minor": (disk / "dev").read_text().strip()}]


def main():
    if not (os.geteuid() == 0 and os.environ.get("GITHUB_ACTIONS") == "true"
            and os.environ.get("RUNNER_ENVIRONMENT") == "github-hosted"):
        raise SystemExit("Only for a disposable GitHub-hosted runner")
    with tempfile.TemporaryDirectory(prefix="es-new-drive-") as work:
        work = Path(work)
        card = work / "card"
        (card / "etc").mkdir(parents=True)
        os.chmod(card / "etc", 0o755)
        info = card.stat()
        root = (str(card), f"{os.major(info.st_dev)}:{os.minor(info.st_dev)}", "ext4")
        mount = str(work / "data")
        os.mkdir(mount, 0o755)
        drives = [Drive(str(work / "first.img")), Drive(str(work / "second.img"))]
        current = [drives[0]]
        inventory = lambda *a, **k: current[0].inventory()
        fakes = [(usb_setup, "usb_system_exclusion", inventory), (worker, "usb_system_exclusion", inventory),
                 (secure, "usb_system_exclusion", inventory), (secure, "physical_disks", ancestors),
                 (worker, "physical_disks", ancestors), (usb_setup, "identify_target", identify),
                 (usb_setup, "revalidate_target", revalidate), (usb_setup, "_protected_originals", lambda: []),
                 (usb_setup, "MOUNT", mount), (worker, "MOUNT", mount),
                 (worker, "require_service_stopped", lambda: None),
                 (enroll, "require_service_stopped", lambda: None),
                 (secure, "require_service_stopped", lambda: None),
                 (enroll.EnrollmentStore, "_durable_root", lambda self: root)]
        patches = [patch.object(*fake) for fake in fakes] + [
            patch("easyscreen_pi.replacement.verify_health", lambda **k: None)]
        for active in patches:
            active.start()
        try:
            scenario(drives, current, mount, enroll.EnrollmentStore(Persist(active=False)))
        finally:
            subprocess.run(["umount", mount], capture_output=True)
            for name in os.listdir("/dev/mapper"):
                if name.startswith("easyscreen-"):
                    subprocess.run(["cryptsetup", "close", name], capture_output=True)
            for active in reversed(patches):
                active.stop()
            for drive in drives:
                drive.close()


def request(passphrase, **extra):
    target = usb_setup.candidate()[0]
    return dict(typed=usb_setup.phrase(target), no_data_needed=True, recovery=passphrase,
                repeat=passphrase, **extra)


def boot_unlock(store, mount):
    """What the service does after a reboot, using only the stored automatic key."""
    opened = secure.EncryptedStorage(store=store)
    root, _, _ = opened.ensure_mounted(mount)
    assert Path(root, "drives.db").is_file() and opened.healthy(mount)
    opened.release(mount)


def refused(action):
    try:
        action()
    except (MigrationError, enroll.SecureStorageError) as exc:
        return str(exc)
    raise AssertionError("Expected refusal")


def scenario(drives, current, mount, store):
    stages = []
    usb_setup.quick_initialize(request(FIRST, thorough=True), stages.append)
    assert stages == ["checking", "overwriting", "encrypting", "formatting", "verifying"], stages
    first = store.load()
    assert first.state == "active"
    boot_unlock(store, mount)
    key = subprocess.run(["cryptsetup", "open", "--test-passphrase", "--key-file", "-", drives[0].part],
                         input=FIRST.encode(), timeout=120)
    assert key.returncode == 0, "recovery passphrase does not open the drive"
    assert "already encrypted" in refused(usb_setup.candidate)
    print("PASS new drive: both keys, boot unlock, encrypted drive refused", flush=True)

    # Switching drives, interrupted after the new encryption exists, then cancelled.
    current[0] = drives[1]
    failure = patch.object(worker, "_open_for_filesystem", side_effect=MigrationError("injected"))
    with failure:
        refused(lambda: usb_setup.quick_initialize(request(SECOND, replace_enrolled=True), stages.append))
    assert store.load().state == "pending" and store.quick_pending()
    refused(lambda: secure.EncryptedStorage(store=store).ensure_mounted(mount))
    store.cancel_quick()
    assert store.load() == first
    current[0] = drives[0]
    boot_unlock(store, mount)
    print("PASS interrupted switch: storage blocked, cancel restores the first drive", flush=True)

    current[0] = drives[1]
    # The interrupted attempt left this spare encrypted, which setup refuses by design.
    assert "already encrypted" in refused(usb_setup.candidate)
    run("wipefs", "--all", drives[1].part)
    run("mkfs.vfat", drives[1].part)
    run("udevadm", "trigger", "--settle", drives[1].part)     # drop the cached LUKS signature
    usb_setup.quick_initialize(request(SECOND, replace_enrolled=True), stages.append)
    assert store.load().luks_uuid != first.luks_uuid
    boot_unlock(store, mount)
    print("PASS switched to the second drive", flush=True)
    restore_scenario(drives, current, mount, store, stages)


def restore_scenario(drives, current, mount, store, stages):
    """Real age backup of a drive, restored onto a freshly formatted one."""
    from easyscreen_pi import backup_jobs
    from easyscreen_pi.backup_encrypt import create_encrypted_backup
    from easyscreen_pi.backup_prepare import backup_inventory, snapshot_database

    archives = Path(mount).parent / "backups"
    archives.mkdir(mode=0o700)
    source = Path(mount).parent / "source"
    source.mkdir()
    run("mount", "-t", "tmpfs", "tmpfs", str(source))     # the inventory wants a real volume
    (source / "easyscreen").mkdir()
    with contextlib.closing(sqlite3.connect(source / "easyscreen" / "drives.db")) as db:
        db.executescript("CREATE TABLE events(x); CREATE TABLE learn(x); INSERT INTO events VALUES (7);")
    name = "easyscreen-20261221T000000Z-0123456789abcdef.tar.age"
    passphrase = "disposable backup passphrase 63"
    inventory = backup_inventory(source)
    snapshot = snapshot_database(source / "easyscreen" / "drives.db", archives / "snapshot.db")
    create_encrypted_backup(source, inventory, snapshot, archives / name, passphrase, passphrase)
    (archives / "snapshot.db").unlink()
    run("umount", str(source))

    @contextlib.contextmanager
    def volume(**kw):
        yield archives, None, None, "0:0", "backup-volume", True

    current[0] = drives[0]
    run("wipefs", "--all", drives[0].part)
    run("mkfs.vfat", drives[0].part)
    run("udevadm", "trigger", "--settle", drives[0].part)
    with patch.object(backup_jobs, "_backup_volume", volume), \
         patch.object(usb_setup, "backup_mounted", lambda: True), \
         patch("easyscreen_pi.migration_identity._sysfs_number",
               lambda device, name: 1 if device == "0:0" else _sysfs_number(device, name)):
        details = request(FIRST, replace_enrolled=True, name=name, backup=passphrase)
        from easyscreen_pi import backup_restore
        try:
            with patch.object(backup_restore, "require_service_stopped", lambda: None):
                usb_setup.restore(details, stages.append)
        except Exception as exc:
            traceback.print_exception(exc.__context__ or exc)   # disposable data only
            raise
    boot_unlock(store, mount)
    opened = secure.EncryptedStorage(store=store)
    root, _, _ = opened.ensure_mounted(mount)
    with contextlib.closing(sqlite3.connect(Path(root, "drives.db"))) as db:
        assert db.execute("SELECT x FROM events").fetchall() == [(7,)]
    opened.release(mount)
    print("PASS backup restored onto a new drive", flush=True)


if __name__ == "__main__":
    main()
