"""S9.2 real-tool integration on a newly allocated disposable loop image.

Only invoked explicitly in the hosted CI runner, inside a private mount
namespace. Never accepts an external path or enables the production worker.
USB identity, SD persistence and real car power loss remain hardware tests.
"""
import contextlib
import hashlib
import os
import re
import secrets
import shutil
import sqlite3
import stat
import subprocess
import tempfile
import time
import uuid
from pathlib import Path
from unittest.mock import patch

from easyscreen_pi import backup_restore as restore, secure_storage as storage
from easyscreen_pi.backup_encrypt import _encrypt_to_fd
from easyscreen_pi.backup_jobs import _file_identity
from easyscreen_pi.backup_prepare import backup_inventory, snapshot_database
from easyscreen_pi.backup_verify import verify_encrypted_backup
from easyscreen_pi.migration_identity import MigrationError, _dev_id, _sysfs_number, identify_target
from easyscreen_pi.migration_plan import CONVERSION_ENABLED
from easyscreen_pi.migration_proof import CopyProof
from easyscreen_pi.secure_enrollment import Enrollment

SIZE = 320 * 1024 * 1024
CHUNK = 4 * 1024 * 1024
MAP_BYTES = b"Synthetic EasyScreen map payload " + secrets.token_bytes(64)
DRIVE_SECRET = "S9 disposable drive " + secrets.token_hex(16)
BACKUP_SECRET = "S9 disposable backup " + secrets.token_hex(16)
ENV = {"PATH": "/usr/sbin:/usr/bin:/sbin:/bin", "LC_ALL": "C"}


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def command(*args, secret=None, fds=(), expected=0, timeout=180):
    try:
        result = subprocess.run(args, input=secret, stdin=subprocess.DEVNULL if secret is None else None,
                                pass_fds=fds, capture_output=True, env=ENV, timeout=timeout)
    except subprocess.TimeoutExpired:
        report(f"FAIL: {args[0]} timed out")
        raise
    if expected == "failure":
        # A missing device or unrelated utility error is not evidence of key rejection.
        require(args[0] == "cryptsetup" and result.returncode == 2
                and b"no key available with this passphrase" in result.stderr.lower(),
                "Wrong-key rejection was not verified")
    elif result.returncode != expected:
        # Synthetic-only fixture; never print credential values or raw utility output.
        if args[0] == "cryptsetup":
            stderr = result.stderr.lower()
            category = ("key rejected" if b"no key available" in stderr else
                        "device busy" if b"busy" in stderr else
                        "device unavailable" if b"does not exist" in stderr or b"no such device" in stderr else
                        "permission denied" if b"permission denied" in stderr else
                        "memory unavailable" if b"not enough memory" in stderr or b"out of memory" in stderr else
                        "other cryptsetup failure")
            report(f"FAIL: cryptsetup exit {result.returncode} ({category})")
        else:
            report(f"FAIL: {args[0]} exit {result.returncode}")
        raise RuntimeError(f"{args[0]} returned {result.returncode}")
    return result.stdout.decode("utf-8", errors="strict").strip()


def report(label):
    print(label, flush=True)


class DisposableLoop:
    def __init__(self, root):
        self.image = root / "disposable.img"
        self.mount = root / "mounted"
        self.device = None
        self.raw = None
        self.image_identity = None
        self.hold_fd = None
        self.enrollment = Enrollment("pending", str(uuid.uuid4()), "ci-loop-fixture", "",
                                     str(uuid.uuid4()), str(uuid.uuid4()), secrets.token_bytes(64))
        self.mapper = storage.mapper_name(self.enrollment)
        self.mapped = Path("/dev/mapper") / self.mapper
        self.mount.mkdir(mode=0o700)

    def attach(self):
        with self.image.open("xb") as image:
            image.truncate(SIZE)
            image.write(MAP_BYTES)
            image.seek(SIZE - len(MAP_BYTES))
            image.write(MAP_BYTES)
            image.flush()
            os.fsync(image.fileno())
            info = os.fstat(image.fileno())
            self.image_identity = (info.st_dev, info.st_ino)
        require(not os.path.lexists(self.mapped), "Mapper name already exists")
        image_path = str(self.image)
        match = re.fullmatch(r"/proc/self/fd/([0-9]+)/[^/]+", image_path)
        inherited = (int(match.group(1)),) if match else ()
        path = command("losetup", "--find", "--show", "--nooverlap", image_path, fds=inherited)
        require(re.fullmatch(r"/dev/loop[0-9]+", path), "Not a loop device")
        self.device = path
        info = os.stat(path, follow_symlinks=False)
        require(stat.S_ISBLK(info.st_mode) and os.major(info.st_rdev) == 7,
                "Not a kernel loop device")
        ident = _dev_id(info.st_rdev)
        self.raw = storage.RawVolume(path, ident, ident, _sysfs_number(ident, "diskseq"))
        self.check_loop()

    def check_loop(self):
        require(self.raw is not None and self.device == self.raw.path, "No owned loop handle")
        storage._check_raw(self.raw)
        image = self.image.stat(follow_symlinks=False)
        require(stat.S_ISREG(image.st_mode) and (image.st_dev, image.st_ino) == self.image_identity,
                "Disposable image identity changed")
        sysfs = Path("/sys/dev/block") / self.raw.device
        require(Path((sysfs / "loop/backing_file").read_text().strip()).resolve() == self.image.resolve(),
                "Loop backing file does not match new image")
        require(_sysfs_number(self.raw.device, "size") * 512 == SIZE, "Loop size changed")

    @contextlib.contextmanager
    def pin(self, write=False):
        self.check_loop()
        flags = os.O_RDWR | os.O_EXCL if write else os.O_RDONLY
        fd = os.open(self.device, flags | os.O_NOFOLLOW | os.O_CLOEXEC | os.O_NONBLOCK)
        try:
            require(_dev_id(os.fstat(fd).st_rdev) == self.raw.device, "Raw handle changed")
            self.check_loop()
            yield fd
        finally:
            os.close(fd)

    def overwrite(self):
        with self.pin(write=True) as fd:
            zeros = bytes(CHUNK)
            for offset in range(0, SIZE, CHUNK):
                require(os.pwrite(fd, zeros, offset) == CHUNK, "Partial overwrite")
            os.fsync(fd)
            for offset in range(0, SIZE, CHUNK):
                require(os.pread(fd, CHUNK, offset) == zeros, "Logical overwrite readback failed")
            self.check_loop()

    def hold_loop(self):
        # Keep the owned loop alive across mapper close/reopen, including kernels
        # where a utility sets autoclear on the loop. Acquire after exclusive wipe.
        require(self.hold_fd is None, "Loop already pinned")
        self.check_loop()
        fd = os.open(self.device, os.O_RDONLY | os.O_NOFOLLOW | os.O_CLOEXEC | os.O_NONBLOCK)
        try:
            require(_dev_id(os.fstat(fd).st_rdev) == self.raw.device, "Lifetime handle changed")
            self.check_loop()
        except BaseException:
            os.close(fd)
            raise
        self.hold_fd = fd

    def release_loop(self):
        if self.hold_fd is not None:
            fd, self.hold_fd = self.hold_fd, None
            os.close(fd)

    def format_luks(self):
        self.hold_loop()
        secret = DRIVE_SECRET.encode()
        with self.pin() as fd:
            command("cryptsetup", "luksFormat", "--type", "luks2", "--uuid",
                    self.enrollment.luks_uuid, "--batch-mode", "--key-file", "-",
                    "--keyfile-size", str(len(secret)), f"/proc/self/fd/{fd}", secret=secret, fds=(fd,))
        require(command("cryptsetup", "luksUUID", self.device) == self.enrollment.luks_uuid,
                "Unexpected LUKS UUID")

    def keyslots(self):
        # Exercise the actual production keyslot primitive. The only simulated
        # boundary is durable enrollment + USB inventory (loop is not USB).
        self.check_loop()
        with self.pin() as fd, patch.object(storage, "EnrollmentStore") as store, \
                patch.object(storage, "require_service_stopped"), \
                patch.object(storage, "_raw_volume", return_value=(self.raw, [])):
            store.return_value.load.return_value = self.enrollment
            require(storage.install_pending_automatic_key(
                self.enrollment, DRIVE_SECRET, DRIVE_SECRET, backup_passphrase=BACKUP_SECRET,
                device_fd=fd), "Automatic keyslot not verified")
            for key in (BACKUP_SECRET.encode(), b"invalid disposable key"):
                command("cryptsetup", "open", "--test-passphrase", "--type", "luks2",
                        "--key-file", "-", "--keyfile-size", str(len(key)), f"/proc/self/fd/{fd}",
                        secret=key, fds=(fd,), expected="failure")
                self.check_loop()

    def open(self, key):
        self.check_loop()
        require(not os.path.lexists(self.mapped), "Mapper occupied")
        with self.pin() as fd:
            command("cryptsetup", "open", "--type", "luks2", "--key-file", "-",
                    "--keyfile-size", str(len(key)), f"/proc/self/fd/{fd}", self.mapper,
                    secret=key, fds=(fd,))
        command("udevadm", "settle", "--timeout=15")
        self.mapping_device()

    def mapping_device(self):
        self.check_loop()
        info = self.mapped.stat()
        require(stat.S_ISBLK(info.st_mode), "Mapper is not a block device")
        ident = _dev_id(info.st_rdev)
        storage._dm_identity(self.enrollment, self.mapper, ident)
        slaves = list((Path("/sys/dev/block") / ident / "slaves").iterdir())
        require(len(slaves) == 1 and (slaves[0] / "dev").read_text().strip() == self.raw.device,
                "Mapped device does not belong exclusively to the loop")
        return ident

    def format_ext4(self):
        ident = self.mapping_device()
        fd = os.open(self.mapped, os.O_RDONLY | os.O_CLOEXEC | os.O_NONBLOCK)
        try:
            require(_dev_id(os.fstat(fd).st_rdev) == ident, "Mapper handle changed")
            command("mkfs.ext4", "-L", "EASYSCREEN", "-U", self.enrollment.filesystem_uuid,
                    "-O", "has_journal", "-E", "lazy_itable_init=0,lazy_journal_init=0",
                    f"/proc/self/fd/{fd}", fds=(fd,))
            command("e2fsck", "-f", "-n", f"/proc/self/fd/{fd}", fds=(fd,))
        finally:
            os.close(fd)
        self.check_ext4()

    def check_ext4(self):
        self.mapping_device()
        require(command("blkid", "-p", "-s", "UUID", "-o", "value", str(self.mapped))
                == self.enrollment.filesystem_uuid, "Wrong inner filesystem UUID")
        require(command("blkid", "-p", "-s", "TYPE", "-o", "value", str(self.mapped))
                == "ext4", "Wrong inner filesystem type")
        storage.EncryptedStorage()._check_journal(str(self.mapped))

    def mount_ext4(self):
        self.check_ext4()
        require(not os.path.ismount(self.mount) and not list(self.mount.iterdir()), "Mountpoint occupied")
        command("mount", "-t", "ext4", "-o", storage._MOUNT_OPTIONS, str(self.mapped), str(self.mount))
        self.target(self.enrollment, str(self.mount))

    def target(self, enrollment, mount_dir):
        # Substitute only the USB enrollment boundary, not mount identity or
        # filesystem checks. Never accept an external path or external mapper.
        require(enrollment == self.enrollment and mount_dir == str(self.mount), "Fixture identity mismatch")
        self.check_ext4()
        ident = self.mapping_device()
        row = storage._mount_record(storage._local_mounts(), mount_dir, ident)
        require(row is not None and "rw" in row["options"] and "rw" in row["super"]
                and {"nodev", "nosuid", "noexec"}.issubset(row["options"])
                and "errors=remount-ro" in row["super"] and "data=writeback" not in row["super"],
                "Encrypted mount protections missing")
        return self.raw, storage.MountedVolume(self.raw, self.mapper, ident, row["id"]), row

    def close(self):
        if os.path.ismount(self.mount):
            self.target(self.enrollment, str(self.mount))
            command("umount", str(self.mount))
        if os.path.lexists(self.mapped):
            self.mapping_device()
            command("cryptsetup", "close", self.mapper)
            command("udevadm", "settle", "--timeout=15")
            require(not os.path.lexists(self.mapped), "Mapper close not verified")

    def cleanup(self):
        if self.raw is None:
            return
        backing = Path("/sys/dev/block") / self.raw.device / "loop/backing_file"
        try:
            self.close()
            require(not os.path.lexists(self.mapped) and not os.path.ismount(self.mount),
                    "Fixture mount or mapping still exists")
            if backing.exists():
                self.check_loop()
                # Request detach while the lifetime handle still pins the owned
                # device; never issue a detach against a potentially reused loop.
                command("losetup", "--detach", self.device)
            else:
                info = self.image.stat(follow_symlinks=False)
                require(stat.S_ISREG(info.st_mode) and (info.st_dev, info.st_ino) == self.image_identity,
                        "Detached image identity changed")
        finally:
            self.release_loop()
        # losetup detach can be deferred by the kernel. Verify the owned
        # backing file is gone, rather than trusting the utility exit code.
        deadline = time.monotonic() + 15
        backing = Path("/sys/dev/block") / self.raw.device / "loop/backing_file"
        while backing.exists() and time.monotonic() < deadline:
            time.sleep(0.2)
        require(not backing.exists(), "Loop detach not verified")
        require(not os.path.lexists(self.mapped), "Encrypted mapping still exists")
        require(not os.path.ismount(self.mount), "Fixture mount still exists")


def fixture_backups(root):
    source = root / "source"
    source.mkdir(mode=0o700)
    # A real isolated RAM filesystem is required by backup_inventory; never
    # mock or relax its mounted-volume check. Only generated data is stored.
    command("mount", "-t", "tmpfs", "-o", "size=32m,mode=0700,nodev,nosuid,noexec",
            "tmpfs", str(source))
    try:
        return fixture_backups_from_mount(root, source)
    finally:
        rows = [row for row in storage._local_mounts() if row["target"] == str(source)]
        require(len(rows) == 1 and rows[0]["filesystem"] == "tmpfs"
                and rows[0]["root"] == "/" and os.path.ismount(source),
                "Fixture source mount identity changed")
        command("umount", str(source))


def fixture_backups_from_mount(root, source):
    data = source / "easyscreen"
    data.mkdir(parents=True)
    db = data / "drives.db"
    with contextlib.closing(sqlite3.connect(db)) as conn:
        conn.executescript("CREATE TABLE events (id INTEGER); INSERT INTO events VALUES (42);"
                           "CREATE TABLE learn (id INTEGER); INSERT INTO learn VALUES (7);")
        conn.commit()
    (data / "WI.pmtiles").write_bytes(MAP_BYTES)
    snapshot_database(db, root / "snapshot.db")
    inventory = backup_inventory(source)
    backup = root / "backup.tar.age"
    with backup.open("xb+") as out:
        manifest = _encrypt_to_fd(source, inventory, root / "snapshot.db", out.fileno(),
                                  bytearray(BACKUP_SECRET, "utf-8"),
                                  deadline=time.monotonic() + 120, prompt_timeout=15)
    second = root / "copy.tar.age"
    shutil.copyfile(backup, second)
    stage = root / "verify"
    stage.mkdir(mode=0o700)
    results = [verify_encrypted_backup(path, BACKUP_SECRET, staging_directory=stage,
                                       expected_manifest=manifest, timeout=120, prompt_timeout=15)
               for path in (backup, second)]
    require(all(r["recovery_verified"] for r in results), "Portable backup validation failed")
    require(results[0]["ciphertext_sha256"] == results[1]["ciphertext_sha256"],
            "Recovery copies differ")
    return backup, second, results[0]


def restore_and_check(loop, backup, second, evidence):
    result = evidence
    copy = CopyProof("fixture-backup", "synthetic-independent-host-fs", 1, "fixture-uuid",
                     backup.name, _file_identity(backup.stat()), result["ciphertext_sha256"],
                     result["manifest_sha256"])
    with patch.object(restore, "_target", side_effect=loop.target):
        # Interrupted, nonempty staging must never be removed or overwritten.
        partial = loop.mount / ".easyscreen-restore-interrupted"
        partial.mkdir()
        marker = partial / "retained"
        marker.write_bytes(b"partial synthetic data")
        with backup.open("rb") as stream:
            try:
                restore.restore_into_pending(loop.enrollment, copy, stream, BACKUP_SECRET,
                                             mount_dir=str(loop.mount), timeout=120)
            except restore.RestoreError:
                require(marker.read_bytes() == b"partial synthetic data", "Partial data lost")
            else:
                raise RuntimeError("Nonempty interrupted target accepted")
        # Test fixture only: simulate explicit supervised removal of the marker.
        marker.unlink()
        partial.rmdir()
        with backup.open("rb") as stream:
            receipt = restore.restore_into_pending(loop.enrollment, copy, stream, BACKUP_SECRET,
                                                   mount_dir=str(loop.mount), timeout=120)
        require(restore.verify_restored_volume(loop.enrollment, receipt, mount_dir=str(loop.mount)),
                "Restored volume did not verify")
        require((loop.mount / "easyscreen/WI.pmtiles").read_bytes() == MAP_BYTES, "Map mismatch")
        with contextlib.closing(sqlite3.connect(
                (loop.mount / "easyscreen/drives.db").as_uri() + "?mode=ro&immutable=1", uri=True)) as db:
            require(db.execute("SELECT id FROM events").fetchall() == [(42,)], "History mismatch")
            require(db.execute("SELECT id FROM learn").fetchall() == [(7,)], "Learning data mismatch")
        require(all(hashlib.sha256(p.read_bytes()).hexdigest() == copy.ciphertext_sha256
                    for p in (backup, second)), "Encrypted backup changed")
        # Simulate a clean reboot: lock, reopen with the separate recovery key,
        # and revalidate the tree using the fresh mapper/mount identity.
        report("PASS: interrupted-stage protection and real restoration")
        report("START: close restored volume for recovery unlock")
        loop.close()
        loop.check_loop()
        report("START: reopen with drive recovery passphrase")
        loop.open(DRIVE_SECRET.encode())
        loop.mount_ext4()
        _, session, row = loop.target(loop.enrollment, str(loop.mount))
        import dataclasses
        fresh = dataclasses.replace(receipt, mapping_device=session.device, mount_id=row["id"])
        require(restore.verify_restored_volume(loop.enrollment, fresh, mount_dir=str(loop.mount)),
                "Reopened restored filesystem did not verify")
        report("PASS: drive recovery passphrase reopened restored data")
        report("START: close restored volume for automatic unlock")
        loop.close()
        loop.check_loop()
        report("START: reopen with automatic key")
        loop.open(loop.enrollment.key)
        loop.mount_ext4()
        _, session, row = loop.target(loop.enrollment, str(loop.mount))
        fresh = dataclasses.replace(receipt, mapping_device=session.device, mount_id=row["id"])
        require(restore.verify_restored_volume(loop.enrollment, fresh, mount_dir=str(loop.mount)),
                "Automatic key did not reopen restored data")
        report("PASS: automatic key reopened restored data")


def main():
    require(os.geteuid() == 0 and os.environ.get("GITHUB_ACTIONS") == "true"
            and os.environ.get("RUNNER_ENVIRONMENT") == "github-hosted",
            "Privileged disposable loop test must run only on hosted GitHub CI")
    require(CONVERSION_ENABLED is False, "Production conversion gate must remain disabled")
    require(os.stat('/proc/self/ns/mnt').st_ino != os.stat('/proc/1/ns/mnt').st_ino,
            "Private mount namespace required")
    root = Path(tempfile.mkdtemp(prefix="easyscreen-s92-"))
    run_lifecycle(root)


def run_lifecycle(root, *, image=None):
    try:
        loop = DisposableLoop(root)
        if image is not None:
            loop.image = image
        try:
            report("START: create encrypted fixture backups")
            backup, second, result = fixture_backups(root)
            report("PASS: real age archive + two matching fixture copies")
            report("START: attach disposable loop")
            loop.attach()
            report("START: verify production selector rejects loop")
            try:
                identify_target(loop.raw.device)
            except MigrationError:
                report("PASS: production target selector rejects the disposable loop")
            else:
                raise RuntimeError("Production selector accepted a non-USB loop")
            report("START: overwrite and read back loop")
            loop.overwrite()
            report("PASS: exclusive disposable loop overwrite and full readback")
            report("START: format LUKS2 and verify keyslots")
            loop.format_luks()
            loop.keyslots()
            report("PASS: pinned LUKS2 format, independent keyslots and wrong-key rejection")
            report("START: format and mount journaled EXT4")
            loop.open(loop.enrollment.key)
            loop.format_ext4()
            loop.mount_ext4()
            report("PASS: pinned journaled EXT4 mkfs/fsck and protected mount")
            report("START: restore and verify fixture data")
            restore_and_check(loop, backup, second, result)
        except Exception:
            report("FAIL: fixture error")
            raise
        finally:
            report("START: close fixture mount and mapping")
            loop.cleanup()
        # No plaintext fixture marker should remain in the locked disk image.
        report("START: scan locked image for plaintext")
        with loop.image.open("rb") as image:
            tail = b""
            while block := image.read(CHUNK):
                require(MAP_BYTES not in tail + block, "Plaintext marker in locked image")
                tail = block[-len(MAP_BYTES):]
        report("PASS: no plaintext marker found in locked disposable image")
    except Exception:
        # Do not recursively remove a directory if device/mount cleanup failed.
        # The disposable hosted runner will be discarded.
        raise
    else:
        # Check all mounts in the private namespace before touching the
        # fixture scratch tree, including a failed backup tmpfs unmount.
        require(not any(row["target"] == str(root) or row["target"].startswith(str(root) + "/")
                        for row in storage._local_mounts()), "Fixture scratch mount remains")
        shutil.rmtree(root)
        require(not root.exists(), "Fixture scratch cleanup not verified")
    report("S9.2 disposable loop lifecycle passed; physical Pi validation still required")
    return loop.image_identity


if __name__ == "__main__":
    main()

