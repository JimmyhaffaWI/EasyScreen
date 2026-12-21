"""R9 supervised replacement USB migration (offline SSH only).

The original drive is only read while frozen. The replacement must be the
exact spare that passed R8, and the original must be physically absent.
Never interpret web input, a backup name or a /dev path as format authority.
"""
import argparse
import contextlib
import getpass
import hashlib
import os
import re
import sys
import time
import warnings

from .backup_format import confirm_passphrase, validate_passphrase
from .backup_jobs import _backup_volume, _file_identity, _mount_identity, _open_archive, _scratch
from .backup_verify import verify_encrypted_backup
from .hardware_test import PASSES
from .hardware_test_health import blocked, health_checks, target_digest
from .hardware_test_report import TestReportStore
from .migration_identity import (MigrationError, _sysfs_number, active_target, identify_target,
                                 require_service_stopped, revalidate_target)
from .migration_proof import CopyProof, MigrationProof, estimate_restore_bytes, prepare_migration_backups
from .secure_enrollment import EnrollmentStore
from .storage import BACKUP_MOUNT, BACKUP_COPY_MOUNT
from .storage_diagnostics import usb_system_exclusion

# The replacement path is independent of the permanently disabled in-place
# conversion gate. It has no HTTP execution endpoint.
REPLACEMENT_ENABLED = True
_HASH = re.compile(r"[0-9a-f]{64}")
_ARCHIVE = re.compile(r"easyscreen-[0-9]{8}T[0-9]{6}Z-[0-9a-f]{16}\.tar\.age")
_ID = re.compile(r"[A-Za-z0-9-]{1,64}")
_LOCATIONS = (BACKUP_MOUNT, BACKUP_COPY_MOUNT)


def _digest(value):
    return hashlib.sha256(value.encode("utf-8")).hexdigest() if value else ""


def _source_ids(target):
    return {name: _digest(getattr(target, name)) for name in
            ("serial", "wwn", "partuuid", "filesystem_uuid")}


def _ids_match(ids, disk):
    if any(ids[k] and ids[k] == _digest(disk.get(k) or "") for k in ("serial", "wwn")):
        return True
    return any(ids[k] and ids[k] == _digest(part.get(key) or "")
               for part in disk["partitions"]
               for k, key in (("partuuid", "partuuid"), ("filesystem_uuid", "uuid")))


class ReplacementStore(TestReportStore):
    filename = "easyscreen-replacement.json"

    def load(self):
        record = self._load_raw()
        if record is None:
            return None
        if (not isinstance(record, dict) or set(record) != {
                "version", "phase", "source_ids", "tested_digest", "copies", "payload_bytes",
                "replacement_partuuid", "replacement_ids"}
                or type(record["version"]) is not int or record["version"] != 1
                or record["phase"] not in ("prepared", "provisioning", "complete", "cancelled")
                or not isinstance(record["tested_digest"], str) or not _HASH.fullmatch(record["tested_digest"])
                or type(record["payload_bytes"]) is not int or record["payload_bytes"] <= 0):
            raise MigrationError("Invalid replacement evidence")
        for label in ("source_ids", "replacement_ids"):
            ids = record[label]
            if label == "replacement_ids" and record["phase"] in ("prepared", "cancelled") and ids == {}:
                continue
            if (not isinstance(ids, dict) or set(ids) != {"serial", "wwn", "partuuid", "filesystem_uuid"}
                    or any(not isinstance(v, str) or (v and not _HASH.fullmatch(v)) for v in ids.values())
                    or not (ids["serial"] or ids["wwn"]) or not ids["partuuid"] or not ids["filesystem_uuid"]):
                raise MigrationError("Invalid replacement drive identity")
        if (not isinstance(record["replacement_partuuid"], str) or
                (record["phase"] in ("prepared", "cancelled") and record["replacement_partuuid"] != "") or
                (record["phase"] not in ("prepared", "cancelled") and not _ID.fullmatch(record["replacement_partuuid"]))):
            raise MigrationError("Invalid replacement partition evidence")
        copies = record["copies"]
        if (not isinstance(copies, list) or len(copies) != 2 or
                any(not isinstance(c, dict) or set(c) != {"name", "uuid", "ciphertext_sha256", "manifest_sha256"}
                    or any(not isinstance(v, str) for v in c.values())
                    or not _ARCHIVE.fullmatch(c["name"]) or not c["uuid"]
                    or not _HASH.fullmatch(c["ciphertext_sha256"])
                    or not _HASH.fullmatch(c["manifest_sha256"]) for c in copies)
                or copies[0]["uuid"] == copies[1]["uuid"]
                or any(copies[0][k] != copies[1][k] for k in ("ciphertext_sha256", "manifest_sha256"))):
            raise MigrationError("Invalid independent backup evidence")
        return record


def _passed_test():
    report = TestReportStore().load()
    if (not report or report["status"] != "passed" or report["running"]
            or report["steps"] != list(PASSES) or report.get("exit_code") != 0
            or report.get("cleanup_verified") is not True or report.get("recovery_required")
            or report.get("error") or not report.get("final_checks")
            or blocked(report["final_checks"])
            or not isinstance(report.get("target_digest"), str)
            or not _HASH.fullmatch(report["target_digest"])):
        raise MigrationError("Complete verified R8 hardware test required")
    return report["target_digest"]


def verify_health(*, since=None):
    if blocked(health_checks(since=since)):
        raise MigrationError("Power or USB stability diagnostics blocked provisioning")


def _assert_offline():
    if not REPLACEMENT_ENABLED or os.geteuid() != 0:
        raise MigrationError("Root offline replacement provisioning required")
    require_service_stopped()


def _assert_disks(inventory, target_disk, copies, *, source_ids=None):
    # Reject unexpected USBs rather than guessing which one is expendable.
    # A USB-booted system drive is allowed only as explicitly excluded.
    devices = {d["major_minor"] for d in inventory if d["system_disk"] is False}
    if (any(d["system_disk"] not in (True, False) for d in inventory)
            or len({target_disk, *copies}) != 3 or devices != {target_disk, *copies}):
        raise MigrationError("Connect exactly the selected data USB and two independent backup USBs")
    if source_ids is not None and any(_ids_match(source_ids, disk) for disk in inventory):
        raise MigrationError("Original USB must be physically disconnected")


def source_phrase(target):
    return f"BACK UP ORIGINAL {target.partuuid} {target.disk_sequence}"


def inspect_source():
    _assert_offline()
    tested = _passed_test()
    source = active_target()
    if tested == target_digest(source):
        raise MigrationError("The tested replacement is not the original source")
    revalidate_target(source, "frozen")
    return source


def prepare(passphrase, confirmation, *, source_confirmation):
    """Requires stopped service and original mounted globally read-only."""
    from .migration_worker import _offline_lock
    _assert_offline()
    from .computer_migration import plaintext_allowed
    if not plaintext_allowed():
        raise MigrationError("A computer migration already exists")
    secret = confirm_passphrase(passphrase, confirmation)
    store = ReplacementStore()
    with _offline_lock():
        previous = store.load()
        if not plaintext_allowed():
            raise MigrationError("A computer migration already exists")
        if (previous is not None and previous["phase"] != "cancelled") or EnrollmentStore().load() is not None:
            raise MigrationError("Replacement preparation or enrollment already exists")
        tested = _passed_test()
        source = inspect_source()
        if source_confirmation != source_phrase(source):
            raise MigrationError("Confirm the exact original USB selected for backup")
        verify_health()
        with _backup_volume(mount_path=_LOCATIONS[0]) as a, _backup_volume(mount_path=_LOCATIONS[1]) as b:
            _assert_disks(usb_system_exclusion(), source.disk_device, (a[3], b[3]))
        proof = prepare_migration_backups(source, secret, secret)
        if proof.target != source or proof.payload_bytes <= 0:
            raise MigrationError("Frozen original backup proof invalid")
        revalidate_target(source, "frozen")
        record = {"version": 1, "phase": "prepared", "source_ids": _source_ids(source),
                  "tested_digest": tested, "payload_bytes": proof.payload_bytes,
                  "replacement_partuuid": "", "replacement_ids": {},
                  "copies": [{"name": c.name, "uuid": c.filesystem_uuid,
                              "ciphertext_sha256": c.ciphertext_sha256, "manifest_sha256": c.manifest_sha256}
                             for c in (proof.primary, proof.secondary)]}
        store.save(record)
        if store.load() != record:
            raise MigrationError("Durable source backup evidence failed")
        return {"payload_bytes": proof.payload_bytes, "backup_name": proof.primary.name}


def _select(record):
    if _passed_test() != record["tested_digest"]:
        raise MigrationError("The tested spare evidence changed")
    inventory = usb_system_exclusion()
    if any(_ids_match(record["source_ids"], d) for d in inventory):
        raise MigrationError("Original USB must be physically disconnected")
    matches = []
    for disk in inventory:
        if disk["system_disk"] is not False:
            continue
        for part in disk["partitions"]:
            try:
                target = identify_target(part["major_minor"], inventory=inventory)
            except MigrationError:
                continue
            if target_digest(target) == record["tested_digest"]:
                matches.append(target)
    if len(matches) != 1:
        raise MigrationError("Connect the exact tested replacement USB; identity is ambiguous or changed")
    target = revalidate_target(matches[0], "unmounted")
    return target


def phrase(target):
    return f"PROVISION SPARE {target.partuuid} {target.disk_sequence}"


def inspect_offline():
    _assert_offline()
    record = ReplacementStore().load()
    if not record or record["phase"] != "prepared":
        raise MigrationError("Verified frozen original backups required before provisioning")
    if EnrollmentStore().load() is not None:
        raise MigrationError("Existing enrollment must not be overwritten")
    target = _select(record)
    with _backup_volume(mount_path=_LOCATIONS[0]) as a, _backup_volume(mount_path=_LOCATIONS[1]) as b:
        if [a[4], b[4]] != [c["uuid"] for c in record["copies"]]:
            raise MigrationError("Wrong independent backup drives")
        _assert_disks(usb_system_exclusion(), target.disk_device, (a[3], b[3]), source_ids=record["source_ids"])
    if estimate_restore_bytes(record["payload_bytes"], 0, target.capacity_bytes) > target.capacity_bytes:
        raise MigrationError("Original backup cannot fit on the replacement")
    verify_health()
    return target


def _authenticate(record, target, secret, *, timeout=43200):
    """Reauthenticate both portable archives after the physical drive swap."""
    deadline = time.monotonic() + timeout
    copies = []
    count = None
    with contextlib.ExitStack() as stack:
        volumes = [stack.enter_context(_backup_volume(mount_path=loc)) for loc in _LOCATIONS]
        _assert_disks(usb_system_exclusion(), target.disk_device, [v[3] for v in volumes],
                      source_ids=record["source_ids"])
        for volume, expected, loc in zip(volumes, record["copies"], _LOCATIONS):
            directory, fd, mount, disk, uuid, encrypted = volume
            if uuid != expected["uuid"]:
                raise MigrationError("Wrong backup volume")
            sequence = _sysfs_number(disk, "diskseq")
            with _scratch(directory, encrypted) as stage:
                result = verify_encrypted_backup(directory / expected["name"], secret,
                                                 staging_directory=stage,
                                                 timeout=max(0.001, deadline - time.monotonic()))
            if (not all(result.get(k) is True for k in ("authenticated", "sqlite_integrity_ok", "recovery_verified"))
                    or result["ciphertext_sha256"] != expected["ciphertext_sha256"]
                    or result["manifest_sha256"] != expected["manifest_sha256"]
                    or result["payload_bytes"] != record["payload_bytes"]
                    or _mount_identity(loc, fd) != mount or _sysfs_number(disk, "diskseq") != sequence
                    or (count is not None and result["member_count"] != count)):
                raise MigrationError("Backup authentication does not match frozen original")
            count = result["member_count"]
            f = result["file_identity"]
            identity = (f["device"], f["inode"], result["size_bytes"], f["mtime_ns"], f["ctime_ns"])
            with _open_archive(directory, expected["name"]) as stream:
                if _file_identity(os.fstat(stream.fileno())) != identity:
                    raise MigrationError("Backup archive changed")
            copies.append(CopyProof(loc, disk, sequence, uuid, expected["name"], identity,
                                    result["ciphertext_sha256"], result["manifest_sha256"]))
    required = estimate_restore_bytes(record["payload_bytes"], count, target.capacity_bytes)
    if required > target.capacity_bytes:
        raise MigrationError("Insufficient replacement capacity after encryption/EXT4 overhead")
    return MigrationProof(target, *copies, time.monotonic(), record["payload_bytes"], required)


def validate_execution(proof, confirmation):
    """Called again under the offline lock before any durable enrollment/write."""
    _assert_offline()
    record = ReplacementStore().load()
    if not record or record["phase"] != "prepared" or not isinstance(proof, MigrationProof):
        raise MigrationError("Fresh verified replacement proof required")
    if _select(record) != proof.target or phrase(proof.target) != confirmation:
        raise MigrationError("Exact tested spare confirmation required")
    if proof.payload_bytes != record["payload_bytes"] or proof.restore_bytes_required > proof.target.capacity_bytes:
        raise MigrationError("Replacement capacity proof invalid")
    for copy, expected, loc in zip((proof.primary, proof.secondary), record["copies"], _LOCATIONS):
        if (copy.mount, copy.name, copy.filesystem_uuid, copy.ciphertext_sha256, copy.manifest_sha256) != (
                loc, expected["name"], expected["uuid"], expected["ciphertext_sha256"], expected["manifest_sha256"]):
            raise MigrationError("Backup proof does not match frozen original")
    _assert_disks(usb_system_exclusion(), proof.target.disk_device,
                  (proof.primary.disk_device, proof.secondary.disk_device), source_ids=record["source_ids"])
    verify_health()


def mark_provisioning(proof):
    store = ReplacementStore()
    record = store.load()
    if record is None or record["phase"] != "prepared":
        raise MigrationError("Replacement preparation changed")
    record.update(phase="provisioning", replacement_partuuid=proof.target.partuuid,
                  replacement_ids=_source_ids(proof.target))
    store.save(record)
    if store.load() != record:
        raise MigrationError("Unable to persist replacement write checkpoint")


def validate_resume(enrollment, checkpoint):
    _assert_offline()
    record = ReplacementStore().load()
    if (not record or record["phase"] != "provisioning" or
            enrollment.partuuid != record["replacement_partuuid"] or
            _digest(enrollment.serial) != record["replacement_ids"]["serial"] or
            _digest(enrollment.wwn) != record["replacement_ids"]["wwn"]):
        raise MigrationError("Pending enrollment does not belong to the replacement migration")
    if any(_ids_match(record["source_ids"], d) for d in usb_system_exclusion()):
        raise MigrationError("Original USB must remain disconnected")
    for c, prefix in zip(record["copies"], ("primary", "secondary")):
        if (checkpoint[prefix + "_name"], checkpoint[prefix + "_uuid"],
                checkpoint["ciphertext_sha256"], checkpoint["manifest_sha256"]) != (
                c["name"], c["uuid"], c["ciphertext_sha256"], c["manifest_sha256"]):
            raise MigrationError("Pending recovery backup proof changed")
    verify_health()


def _complete():
    store = ReplacementStore()
    record = store.load()
    enrollment = EnrollmentStore().load()
    if (not record or record["phase"] != "provisioning" or not enrollment or enrollment.state != "active"
            or enrollment.partuuid != record["replacement_partuuid"] or
            _digest(enrollment.serial) != record["replacement_ids"]["serial"] or
            _digest(enrollment.wwn) != record["replacement_ids"]["wwn"]):
        raise MigrationError("Active replacement enrollment could not be verified")
    record["phase"] = "complete"
    store.save(record)


def provision(confirmation, backup_passphrase, drive_passphrase, drive_confirmation):
    from .migration_worker import _execute_conversion
    target = inspect_offline()
    if confirmation != phrase(target):
        raise MigrationError("Exact tested spare confirmation required")
    validate_passphrase(backup_passphrase)
    confirm_passphrase(drive_passphrase, drive_confirmation, unlock_passphrase=backup_passphrase)
    record = ReplacementStore().load()
    proof = _authenticate(record, target, backup_passphrase)
    result = _execute_conversion(proof, confirmation, backup_passphrase=backup_passphrase,
                                 drive_passphrase=drive_passphrase, drive_confirmation=drive_confirmation,
                                 replacement=True)
    _complete()
    return result


def plaintext_storage_allowed(persist=None):
    # A crash between final backup and key enrollment must not silently
    # restart logging to a plaintext spare or stale original.
    record = ReplacementStore(persist).load()
    from .computer_migration import plaintext_allowed
    return (record is None or record["phase"] == "cancelled") and plaintext_allowed(persist)


def cancel_prepared(confirmation):
    """Cancel before any enrollment/overwrite, retaining both archives."""
    from .migration_worker import _offline_lock
    _assert_offline()
    with _offline_lock():
        store = ReplacementStore()
        record = store.load()
        if (confirmation != "CANCEL PREPARED MIGRATION" or not record or
                record["phase"] != "prepared" or EnrollmentStore().load() is not None):
            raise MigrationError("Only a prepared migration without enrollment can be cancelled")
        record["phase"] = "cancelled"
        store.save(record)
        if store.load() != record:
            raise MigrationError("Cancellation evidence not verified")


def readiness():
    """Read-only web status, no authorization, device paths, secrets or raw IDs."""
    result = {"format_authorized": False, "phase": "not_prepared", "hardware_verified": False}
    try:
        tested = _passed_test()
        result["hardware_verified"] = True
        record = ReplacementStore().load()
        if record:
            result.update(phase=record["phase"], payload_bytes=record["payload_bytes"])
        try:
            current = active_target()
            result["mounted_tested_spare"] = target_digest(current) == tested
        except MigrationError:
            pass
        disks = []
        result["backup_drives"] = []
        for loc in _LOCATIONS:
            try:
                with _backup_volume(mount_path=loc) as volume:
                    space = os.fstatvfs(volume[1])
                    disks.append((volume[3], volume[4]))
                    result["backup_drives"].append({"mounted": True,
                        "available_bytes": space.f_bavail * space.f_frsize, "encrypted": volume[5]})
            except Exception:
                result["backup_drives"].append({"mounted": False})
        result["independent_backup_drives"] = (len(disks) == 2 and
            disks[0][0] != disks[1][0] and disks[0][1] != disks[1][1])
        enrollment = EnrollmentStore().load()
        if enrollment:
            result["enrollment"] = enrollment.state
    except Exception:
        result["blocked"] = True
    return result


def _password(label):
    # Never fall back to echoed input, CLI args, env vars, or a temporary file.
    if not sys.stdin.isatty():
        raise MigrationError("An interactive SSH terminal is required")
    with warnings.catch_warnings():
        warnings.simplefilter("error", getpass.GetPassWarning)
        return getpass.getpass(label)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("prepare", "inspect", "provision", "resume", "cancel-prepared"))
    args = parser.parse_args(argv)
    try:
        _assert_offline()
        if args.action == "prepare":
            source = inspect_source()
            print("Frozen original source:", source.partition_path, "capacity bytes:", source.capacity_bytes)
            confirmation = input("Type " + source_phrase(source) + ": ")
            if confirmation != source_phrase(source):
                raise MigrationError("Exact original backup confirmation required")
            result = prepare(_password("Independent backup passphrase: "), _password("Repeat backup passphrase: "),
                             source_confirmation=confirmation)
            print("Both original backups verified:", result["backup_name"], "Payload bytes:", result["payload_bytes"])
            print("Safely unmount and disconnect the original. Connect only the tested spare and both backup drives.")
        elif args.action == "inspect":
            target = inspect_offline()
            print("Tested replacement:", target.partition_path, "capacity bytes:", target.capacity_bytes)
            print("Provisioning confirmation:", phrase(target))
            print("All current contents of this spare will be erased. The original must remain disconnected.")
        elif args.action == "provision":
            target = inspect_offline()
            print("ERASE ONLY TESTED SPARE:", target.partition_path, "capacity bytes:", target.capacity_bytes)
            print("This full overwrite/readback may take hours. Stable external power is required.")
            confirmation = input("Type " + phrase(target) + ": ")
            if confirmation != phrase(target):
                raise MigrationError("Exact tested spare confirmation required")
            backup = _password("Backup recovery passphrase: ")
            recovery = _password("Separate drive recovery passphrase: ")
            result = provision(confirmation, backup, recovery, _password("Repeat drive recovery passphrase: "))
            print("Replacement restored, both unlock keys verified and enrolled. Start the service and verify after reboot.")
        elif args.action == "cancel-prepared":
            cancel_prepared(input("Type CANCEL PREPARED MIGRATION: "))
            print("Prepared migration cancelled. Both archives retained. Reconnect the original before starting the service.")
        else:
            from .migration_worker import resume_pending_restore
            result = resume_pending_restore(_password("Backup recovery passphrase: "), replacement=True,
                                            drive_passphrase=_password("Drive recovery passphrase: "))
            _complete()
            print("Pending restoration verified and activated; start the service and verify after reboot.")
    except (Exception, KeyboardInterrupt) as exc:
        # No unexpected error/utility text or paths containing private data.
        print(str(exc) if isinstance(exc, MigrationError) else
              "Replacement operation stopped. Retain the original and both backups; inspect pending state.", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
