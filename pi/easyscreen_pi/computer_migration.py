"""Computer-assisted replacement migration. Only offline SSH can erase a spare.

One authenticated ciphertext archive on durable system EXT4, one full byte-for-byte
readback of the independently saved computer file, plus the untouched original.
No credential, plaintext staging or computer path is persisted on the Pi.
"""
import argparse
import contextlib
import datetime
import hashlib
import os
import secrets
import stat
import sys
import threading
import time
from dataclasses import dataclass
from pathlib import Path

from .backup_encrypt import create_encrypted_backup
from .backup_format import confirm_passphrase, validate_passphrase
from .backup_jobs import _file_identity, _open_archive, _scratch, _space
from .backup_prepare import BackupPreparationError, backup_inventory, snapshot_frozen_database
from .backup_verify import verify_encrypted_backup
from .hardware_test_health import target_digest
from .hardware_test_report import TestReportStore
from .migration_identity import (MigrationError, TargetIdentity, _dev_id, _sysfs_number, active_target,
                                 _assert_topology, _read_mountinfo, assert_mount_state,
                                 identify_target, revalidate_target)
from .migration_proof import CopyProof, estimate_restore_bytes, _hash_stream
from .persist import _LOCK
from .replacement import (ReplacementStore, _ARCHIVE, _HASH, _ID, _assert_offline,
                          _digest, _ids_match, _passed_test, _password, _select,
                          _source_ids, phrase, source_phrase, verify_health)
from .secure_enrollment import EnrollmentStore
from .storage import ORIGINAL_MOUNT
from .storage_diagnostics import physical_disks, usb_system_exclusion

_DIRECTORY = "easyscreen-computer-backups"
_MARGIN = 1024 ** 3
_CHUNK = 1024 ** 2


class ComputerStore(TestReportStore):
    filename = "easyscreen-computer-migration.json"

    def load(self):
        r = self._load_raw()
        if r is None:
            return None
        if (not isinstance(r, dict) or set(r) != {"version", "phase", "source_ids",
                "tested_digest", "payload_bytes", "member_count", "size_bytes",
                "name", "uuid", "ciphertext_sha256", "manifest_sha256",
                "pc_verified_sha256", "replacement_partuuid", "replacement_ids"}
                or type(r["version"]) is not int or r["version"] != 1
                or r["phase"] not in ("prepared", "provisioning", "complete", "cancelled")
                or any(type(r[k]) is not int or r[k] <= 0 for k in
                       ("payload_bytes", "member_count", "size_bytes"))
                or any(not isinstance(r[k], str) or not _HASH.fullmatch(r[k]) for k in
                       ("tested_digest", "ciphertext_sha256", "manifest_sha256"))
                or not isinstance(r["name"], str) or not _ARCHIVE.fullmatch(r["name"])
                or not isinstance(r["uuid"], str) or not _ID.fullmatch(r["uuid"])
                or r["pc_verified_sha256"] not in ("", r["ciphertext_sha256"])):
            raise MigrationError("Invalid computer migration evidence")
        for key in ("source_ids", "replacement_ids"):
            ids = r[key]
            if key == "replacement_ids" and r["phase"] in ("prepared", "cancelled") and ids == {}:
                continue
            if (not isinstance(ids, dict) or set(ids) != {"serial", "wwn", "partuuid", "filesystem_uuid"}
                    or any(not isinstance(v, str) or (v and not _HASH.fullmatch(v)) for v in ids.values())
                    or not (ids["serial"] or ids["wwn"]) or not ids["partuuid"] or not ids["filesystem_uuid"]):
                raise MigrationError("Invalid computer migration disk identity")
        if (not isinstance(r["replacement_partuuid"], str) or
                (r["phase"] in ("prepared", "cancelled") and r["replacement_partuuid"] != "") or
                (r["phase"] in ("provisioning", "complete") and
                 (not _ID.fullmatch(r["replacement_partuuid"]) or not r["pc_verified_sha256"]))):
            raise MigrationError("Invalid computer migration phase")
        return r


def plaintext_allowed(persist=None):
    record = ComputerStore(persist).load()
    return record is None or record["phase"] == "cancelled"


def _no_other_workflow():
    other = ReplacementStore().load()
    if ((other and other["phase"] != "cancelled") or EnrollmentStore().load() is not None):
        raise MigrationError("An existing migration or enrollment must not be overwritten")


def _only_disks(*disks):
    inventory = usb_system_exclusion()
    if (any(d["system_disk"] not in (True, False) for d in inventory) or
            {d["major_minor"] for d in inventory if d["system_disk"] is False} != set(disks)):
        raise MigrationError("Unexpected USB storage connected")
    return inventory


def inspect_source():
    _no_other_workflow()
    tested = _passed_test()
    spare = active_target()
    if target_digest(spare) != tested:
        raise MigrationError("The mounted data drive must be the R8-tested spare")
    info = os.stat(ORIGINAL_MOUNT, follow_symlinks=False)
    if not stat.S_ISDIR(info.st_mode):
        raise MigrationError("Mount original separately, read-only")
    source = identify_target(_dev_id(info.st_dev))
    if source.disk_device == spare.disk_device or target_digest(source) == tested:
        raise MigrationError("Original and tested spare must be separate USBs")
    _only_disks(source.disk_device, spare.disk_device)
    revalidate_target(source, "frozen", mount_dir=ORIGINAL_MOUNT)
    return source, spare


def _system_identity(store):
    """Strictly resolve system ancestry while the overlay backing is read-only."""
    identity = EnrollmentStore(store.persist)._durable_root()
    root, device, filesystem = identity
    if filesystem != "ext4":
        raise MigrationError("Durable EXT4 system storage required")
    disks = physical_disks(device)
    if len(disks) != 1:
        raise MigrationError("Ambiguous system disk")
    disk = disks[0]["major_minor"]
    uuids = []
    for p in Path("/dev/disk/by-uuid").iterdir():
        info = p.stat()
        if stat.S_ISBLK(info.st_mode) and _dev_id(info.st_rdev) == device:
            uuids.append(p.name)
    if len(uuids) != 1 or not _ID.fullmatch(uuids[0]):
        raise MigrationError("System filesystem UUID unavailable")
    return identity, disk, uuids[0]


def _system_mount(identity, *, writable=None):
    """Check only the already pinned system mount; never select a new disk.

    Strict system_mounts() must run before/after the controlled write window.
    Within the window, compare the physical mount and expected access mode
    directly rather than weakening global read-only overlay protection.
    """
    root, device, filesystem = identity
    rows = [row for row in _read_mountinfo("/proc/self/mountinfo") if row["target"] == root]
    if (len(rows) != 1 or rows[0]["device"] != device or rows[0]["filesystem"] != filesystem
            or rows[0]["root"] != "/"):
        raise MigrationError("System archive mount changed")
    row = rows[0]
    if writable is not None:
        mode = "rw" if writable else "ro"
        if mode not in row["options"] or mode not in row["super"]:
            raise MigrationError("System archive mount access mode changed")
    return row["id"]


@contextlib.contextmanager
def _archive_directory(parent, identity, *, create):
    root, device, _ = identity
    if create:
        try:
            os.mkdir(_DIRECTORY, 0o700, dir_fd=parent)
            os.fsync(parent)
        except FileExistsError:
            pass
    fd = os.open(_DIRECTORY, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW | os.O_CLOEXEC,
                 dir_fd=parent)
    try:
        path = Path(root) / "etc" / _DIRECTORY
        info = os.fstat(fd)
        if (info.st_uid != 0 or info.st_mode & 0o077 or _dev_id(info.st_dev) != device
                or (path.stat().st_dev, path.stat().st_ino) != (info.st_dev, info.st_ino)):
            raise MigrationError("Unsafe durable archive directory")
        yield path
    finally:
        os.close(fd)


@contextlib.contextmanager
def _system_volume(*, create=False):
    """Pin trusted system storage before temporarily allowing ciphertext writes."""
    store = ComputerStore()
    with (_LOCK if create else contextlib.nullcontext()):
        identity, disk, uuid = _system_identity(store)
        protected = store.persist.active
        mount_id = _system_mount(identity, writable=False if protected else None)
        with store._directory(identity) as parent:
            try:
                with (_writable_system(store) if create else contextlib.nullcontext()):
                    expected = create if protected else None
                    if _system_mount(identity, writable=expected) != mount_id:
                        raise MigrationError("System archive mount identity changed")
                    with _archive_directory(parent, identity, create=create) as path:
                        yield path, disk, uuid
                        if _system_mount(identity, writable=expected) != mount_id:
                            raise MigrationError("System archive mount identity changed")
            finally:
                # This check runs after the write context remounts read-only,
                # including after errors in archive creation.
                if (_system_mount(identity, writable=False if protected else None) != mount_id
                        or _system_identity(store) != (identity, disk, uuid)):
                    raise MigrationError("System archive storage changed or SD protection not restored")


@contextlib.contextmanager
def _writable_system(store=None):
    store = store or ComputerStore()
    with _LOCK:
        if store.persist.active:
            store.persist._remount(store.persist.lower, True)
        try:
            yield
        finally:
            if store.persist.active:
                store.persist._remount(store.persist.lower, False)


def prepare(secret, source_confirmation):
    validate_passphrase(secret)
    store = ComputerStore()
    previous = store.load()
    if previous and previous["phase"] != "cancelled":
        raise MigrationError("A computer migration is already prepared")
    source, spare = inspect_source()
    if source_confirmation != source_phrase(source):
        raise MigrationError("Exact original confirmation required")
    verify_health()
    original = Path(ORIGINAL_MOUNT)
    # Pin the source mount while inventory, snapshot and verification run.
    fd = os.open(original, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW | os.O_CLOEXEC)
    started = time.time()
    try:
        inventory = backup_inventory(original)
        if os.fstat(fd).st_dev != inventory["source_device"]:
            raise MigrationError("Original mount changed")
        name = ("easyscreen-" + datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%SZ")
                + "-" + secrets.token_hex(8) + ".tar.age")
        with _scratch(original, False, inventory["source_device"]) as stage:
            snapshot = snapshot_frozen_database(original / "easyscreen/drives.db", stage / "snapshot.db")
            if inspect_source() != (source, spare):
                raise MigrationError("USB identities changed")
            with _system_volume(create=True) as (directory, disk, uuid):
                if disk in (source.disk_device, spare.disk_device):
                    raise MigrationError("System archive is not independent")
                if _space(directory) < (inventory["file_bytes"] + snapshot.stat().st_size +
                                        len(inventory["entries"]) * 8192 + _MARGIN):
                    raise MigrationError("Insufficient system SD space; retain at least 1 GiB free")
                # Do not rescan critical overlay mounts while the verified SD
                # is temporarily writable. Keep the original globally frozen
                # and both exact block incarnations pinned; perform full USB
                # exclusion again after the read-only remount.
                _assert_topology(source)
                _assert_topology(spare)
                assert_mount_state(source, "frozen", mount_dir=ORIGINAL_MOUNT)
                assert_mount_state(spare, "active")
                created = create_encrypted_backup(original, inventory, snapshot, directory / name, secret, secret)
            with _system_volume() as volume:
                if volume != (directory, disk, uuid):
                    raise MigrationError("Durable archive volume changed")
                result = verify_encrypted_backup(directory / name, secret, staging_directory=stage,
                    expected_manifest=created["manifest"], source_device=inventory["source_device"])
        if (not all(result.get(k) is True for k in ("authenticated", "sqlite_integrity_ok",
                    "source_manifest_matched", "recovery_verified")) or inspect_source() != (source, spare)
                or backup_inventory(original) != inventory):
            raise MigrationError("Frozen original backup did not verify")
        verify_health(since=started)
        if estimate_restore_bytes(result["payload_bytes"], result["member_count"],
                                  spare.capacity_bytes) > spare.capacity_bytes:
            raise MigrationError("Original data cannot fit on the replacement")
        record = {"version": 1, "phase": "prepared", "source_ids": _source_ids(source),
                  "tested_digest": target_digest(spare), "name": name, "uuid": uuid,
                  "pc_verified_sha256": "", "replacement_partuuid": "", "replacement_ids": {}}
        record.update({k: result[k] for k in ("payload_bytes", "member_count", "size_bytes",
                       "ciphertext_sha256", "manifest_sha256")})
        store.save(record)
        if store.load() != record:
            raise MigrationError("Durable backup evidence not verified")
    finally:
        os.close(fd)


@contextlib.contextmanager
def _archive(record, *, deadline=None):
    deadline = time.monotonic() + 21600 if deadline is None else deadline
    with _system_volume() as (directory, disk, uuid):
        if uuid != record["uuid"]:
            raise MigrationError("Wrong system backup filesystem")
        with _open_archive(directory, record["name"]) as stream:
            info = os.fstat(stream.fileno())
            identity = _file_identity(info)
            if (info.st_uid != 0 or info.st_mode & 0o077 or info.st_nlink != 1 or
                    info.st_dev != directory.stat().st_dev or info.st_size != record["size_bytes"] or
                    _hash_stream(stream, deadline=deadline) != record["ciphertext_sha256"] or
                    _file_identity(os.fstat(stream.fileno())) != identity):
                raise MigrationError("System archive changed")
            stream.seek(0)
            copy = CopyProof(str(directory), disk, _sysfs_number(disk, "diskseq"), uuid,
                             record["name"], identity, record["ciphertext_sha256"],
                             record["manifest_sha256"])
            yield stream, copy
            if _file_identity(os.fstat(stream.fileno())) != identity:
                raise MigrationError("System archive changed")


def verify_upload(stream, length, *, saved):
    store = ComputerStore()
    record = store.load()
    if (saved is not True or not record or record["phase"] != "prepared" or
            type(length) is not int or length != record["size_bytes"]):
        raise MigrationError("Select the saved independent encrypted archive")
    deadline = time.monotonic() + 7200
    digest = hashlib.sha256()
    remaining = length
    while remaining:
        if time.monotonic() >= deadline:
            raise MigrationError("Computer readback timed out")
        data = stream.read(min(remaining, _CHUNK))
        if not data:
            raise MigrationError("Incomplete computer backup readback")
        remaining -= len(data)
        digest.update(data)
    if digest.hexdigest() != record["ciphertext_sha256"]:
        raise MigrationError("Computer archive differs from authenticated Pi backup")
    with _archive(record, deadline=deadline):
        if store.load() != record:
            raise MigrationError("Migration evidence changed")
        record["pc_verified_sha256"] = digest.hexdigest()
        store.save(record)
        if store.load() != record:
            raise MigrationError("Computer readback evidence not verified")


@dataclass(frozen=True)
class ComputerProof:
    target: TargetIdentity
    primary: CopyProof
    payload_bytes: int
    restore_bytes_required: int


def _ready():
    _assert_offline()
    _no_other_workflow()
    record = ComputerStore().load()
    if (not record or record["phase"] != "prepared" or
            record["pc_verified_sha256"] != record["ciphertext_sha256"]):
        raise MigrationError("Authenticated Pi archive and complete independent PC readback required")
    target = _select(record)
    if any(_ids_match(record["source_ids"], d) for d in _only_disks(target.disk_device)):
        raise MigrationError("Original USB must remain physically disconnected")
    verify_health()
    if estimate_restore_bytes(record["payload_bytes"], record["member_count"],
                              target.capacity_bytes) > target.capacity_bytes:
        raise MigrationError("Original data cannot fit on the replacement")
    return record, target


def validate_execution(proof, confirmation):
    record, target = _ready()
    if (not isinstance(proof, ComputerProof) or proof.target != target or confirmation != phrase(target)
            or proof.payload_bytes != record["payload_bytes"]
            or proof.restore_bytes_required != estimate_restore_bytes(record["payload_bytes"],
                      record["member_count"], target.capacity_bytes)
            or (proof.primary.name, proof.primary.filesystem_uuid, proof.primary.ciphertext_sha256,
                proof.primary.manifest_sha256) != (record["name"], record["uuid"],
                      record["ciphertext_sha256"], record["manifest_sha256"])
            or proof.primary.disk_device == target.disk_device):
        raise MigrationError("Exact verified computer migration proof required")


@contextlib.contextmanager
def authenticated_archive(record, secret, target_disk, *, deadline):
    with _archive(record, deadline=deadline) as (stream, copy):
        if copy.disk_device == target_disk:
            raise MigrationError("Recovery archive is on the target disk")
        with _scratch(Path(copy.mount), False) as stage:
            result = verify_encrypted_backup(Path(copy.mount) / copy.name, secret,
                        staging_directory=stage, include_manifest=True,
                        timeout=max(0.001, deadline-time.monotonic()))
        info = result["file_identity"]
        if (not all(result.get(k) is True for k in ("authenticated", "sqlite_integrity_ok", "recovery_verified"))
                or any(result[k] != record[k] for k in ("payload_bytes", "member_count", "size_bytes",
                                                       "ciphertext_sha256", "manifest_sha256"))
                or (info["device"], info["inode"], result["size_bytes"], info["mtime_ns"],
                    info["ctime_ns"]) != copy.identity or _file_identity(os.fstat(stream.fileno())) != copy.identity):
            raise MigrationError("Independent recovery passphrase or archive evidence is invalid")
        yield copy, stream, result


def mark_provisioning(proof):
    store = ComputerStore()
    record = store.load()
    validate_execution(proof, phrase(proof.target))
    record.update(phase="provisioning", replacement_partuuid=proof.target.partuuid,
                  replacement_ids=_source_ids(proof.target))
    store.save(record)
    if store.load() != record:
        raise MigrationError("Unable to persist computer migration checkpoint")


def validate_resume(enrollment, checkpoint, raw):
    _assert_offline()
    record = ComputerStore().load()
    if (not record or record["phase"] != "provisioning" or checkpoint["version"] != 2
            or enrollment.partuuid != record["replacement_partuuid"]
            or _digest(enrollment.serial) != record["replacement_ids"]["serial"]
            or _digest(enrollment.wwn) != record["replacement_ids"]["wwn"]
            or any(_ids_match(record["source_ids"], d) for d in _only_disks(raw.disk))
            or (checkpoint["primary_name"], checkpoint["primary_uuid"], checkpoint["ciphertext_sha256"],
                checkpoint["manifest_sha256"], checkpoint["pc_verified_sha256"]) !=
               (record["name"], record["uuid"], record["ciphertext_sha256"], record["manifest_sha256"],
                record["pc_verified_sha256"])):
        raise MigrationError("Pending computer migration evidence changed")
    verify_health()
    return record


def _complete():
    store = ComputerStore()
    record = store.load()
    enrolled = EnrollmentStore().load()
    if (not record or record["phase"] != "provisioning" or enrolled is None or enrolled.state != "active"
            or enrolled.partuuid != record["replacement_partuuid"]
            or _digest(enrolled.serial) != record["replacement_ids"]["serial"]
            or _digest(enrolled.wwn) != record["replacement_ids"]["wwn"]):
        raise MigrationError("Active computer migration enrollment not verified")
    record["phase"] = "complete"
    store.save(record)


def provision(confirmation, backup, recovery, repeat):
    from .migration_worker import _execute_conversion
    record, target = _ready()
    if confirmation != phrase(target):
        raise MigrationError("Exact tested spare confirmation required")
    validate_passphrase(backup)
    confirm_passphrase(recovery, repeat, unlock_passphrase=backup)
    with _archive(record) as (_, copy):
        proof = ComputerProof(target, copy, record["payload_bytes"],
                    estimate_restore_bytes(record["payload_bytes"], record["member_count"], target.capacity_bytes))
    result = _execute_conversion(proof, confirmation, backup_passphrase=backup,
                 drive_passphrase=recovery, drive_confirmation=repeat, replacement=True)
    _complete()
    return result


class ComputerManager:
    """Single background creation task; downloads and readback are local-only."""
    def __init__(self, app):
        self.app = app
        self.running = False
        self.message = ""

    def status(self):
        result = {"running": self.running, "message": self.message, "phase": "not_prepared"}
        if self.running:
            return result
        record = ComputerStore().load()
        if record:
            result.update(phase=record["phase"], name=record["name"], size_bytes=record["size_bytes"],
                sha256=record["ciphertext_sha256"], pc_verified=bool(record["pc_verified_sha256"]))
        if not self.running and result["phase"] in ("not_prepared", "cancelled"):
            try:
                source, spare = inspect_source()
                result.update(source=source.partition_path, source_capacity=source.capacity_bytes,
                              confirmation=source_phrase(source), spare=spare.partition_path)
            except MigrationError as exc:
                result["reason"] = str(exc)
            except Exception:
                result["reason"] = "Connect the tested spare and mount the original separately read-only."
        return result

    def start(self, form):
        secret = confirm_passphrase(form.get("passphrase"), form.get("confirmation"))
        typed = form.get("source_confirmation")
        with self.app.op_lock:
            self.app._not_busy()
            if self.app.maintenance_pending:
                raise MigrationError("Maintenance restart pending")
            self.running = True
            self.message = "Creating and authenticating the original backup"
            try:
                threading.Thread(target=self._work, args=(secret, typed), daemon=True).start()
            except BaseException:
                self.running = False
                raise

    def _work(self, secret, typed):
        try:
            prepare(secret, typed)
            self.message = "Authenticated backup ready for computer download"
        except MigrationError as exc:
            self.message = str(exc)
        except BackupPreparationError:
            self.message = "Frozen database or file inventory preparation failed; original unchanged. Check private RAM space and database health."
        except Exception:
            self.message = "Backup stopped. Original unchanged; inspect mounts, age, SD space and storage health."
        finally:
            self.running = False

    @contextlib.contextmanager
    def download(self, name):
        record = ComputerStore().load()
        if not record or record["name"] != name:
            raise MigrationError("Unknown computer migration archive")
        with _archive(record) as (stream, _):
            yield stream, record["size_bytes"]

    def upload(self, stream, length, saved):
        with self.app.op_lock:
            self.app._not_busy()
            if self.app.maintenance_pending:
                raise MigrationError("Maintenance restart pending")
            self.running = True
        try:
            verify_upload(stream, length, saved=saved)
            self.message = "Full saved computer archive matches authenticated Pi backup"
        finally:
            self.running = False


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("inspect", "provision", "resume", "cancel-prepared"))
    args = parser.parse_args(argv)
    try:
        if args.action in ("inspect", "provision"):
            _, target = _ready()
            print("ERASE ONLY TESTED SPARE:", target.partition_path, "capacity bytes:", target.capacity_bytes)
            print("Confirmation:", phrase(target))
            if args.action == "provision":
                typed = input("Type confirmation: ")
                if typed != phrase(target):
                    raise MigrationError("Exact confirmation required")
                backup = _password("Backup recovery passphrase: ")
                recovery = _password("Separate drive recovery passphrase: ")
                provision(typed, backup, recovery, _password("Repeat drive recovery passphrase: "))
                print("Restored and enrolled. Start the service and verify after reboot.")
        elif args.action == "resume":
            from .migration_worker import resume_pending_restore
            resume_pending_restore(_password("Backup recovery passphrase: "), replacement=True, computer=True,
                                   drive_passphrase=_password("Drive recovery passphrase: "))
            _complete()
            print("Restoration verified and activated. Start the service and verify after reboot.")
        else:
            from .migration_worker import _offline_lock
            _assert_offline()
            with _offline_lock():
                store = ComputerStore()
                record = store.load()
                if (not record or record["phase"] != "prepared" or EnrollmentStore().load() is not None
                        or input("Type CANCEL PREPARED MIGRATION: ") != "CANCEL PREPARED MIGRATION"):
                    raise MigrationError("Only an unprovisioned prepared migration may be cancelled")
                record["phase"] = "cancelled"
                store.save(record)
                print("Cancelled; encrypted archive retained.")
    except (Exception, KeyboardInterrupt) as exc:
        print(str(exc) if isinstance(exc, MigrationError) else
              "Computer migration stopped. Retain the original and both archive copies.", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    # Use canonical module classes when called with python -m.
    from .computer_migration import main as canonical_main
    raise SystemExit(canonical_main())
