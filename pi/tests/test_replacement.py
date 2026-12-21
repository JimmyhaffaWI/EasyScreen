"""R9 fail-closed replacement provisioning tests using no block devices."""
import contextlib
import dataclasses
import os
from pathlib import Path
import tempfile
import time
import unittest
from unittest.mock import Mock, patch

from easyscreen_pi import replacement as r, migration_worker as w, migration_plan as plan
from easyscreen_pi.hardware_test import PASSES
from easyscreen_pi.migration_identity import MigrationError, TargetIdentity
from easyscreen_pi.migration_proof import CopyProof, MigrationProof
from easyscreen_pi.secure_storage import EncryptedStorage
from easyscreen_pi.secure_enrollment import SecureStorageError

SECRET = "independent backup passphrase"
DRIVE = "separate drive recovery phrase"
SPARE = TargetIdentity("/dev/sda", "8:0", "/dev/sda1", "8:1", "spare", "", 27,
                       "51063a46-01", "SPARE-FS", "exfat", 60 * 1024**3)
ORIGINAL = dataclasses.replace(SPARE, disk_path="/dev/sdb", disk_device="8:16",
                               partition_path="/dev/sdb1", partition_device="8:17",
                               serial="original", partuuid="original-01", filesystem_uuid="OLD-FS",
                               capacity_bytes=500 * 1024**3)
NAME = "easyscreen-20261220T230000Z-0123456789abcdef.tar.age"


def record():
    return {"version": 1, "phase": "prepared", "source_ids": r._source_ids(ORIGINAL),
            "tested_digest": r.target_digest(SPARE), "payload_bytes": 100 * 1024**2,
            "replacement_partuuid": "", "replacement_ids": {},
            "copies": [{"name": NAME, "uuid": uuid, "ciphertext_sha256": "a"*64,
                        "manifest_sha256": "b"*64} for uuid in ("BACKUP-1", "BACKUP-2")]}


def disk(target):
    return {"major_minor": target.disk_device, "serial": target.serial, "wwn": target.wwn,
            "system_disk": False, "partitions": [{"major_minor": target.partition_device,
                "partuuid": target.partuuid, "uuid": target.filesystem_uuid}]}


def backup_disk(device, uuid):
    return {"major_minor": device, "serial": uuid, "wwn": "", "system_disk": False,
            "partitions": [{"major_minor": device+":part", "partuuid": uuid, "uuid": uuid}]}


def inventory():
    return [disk(SPARE), backup_disk("8:32", "BACKUP-1"), backup_disk("8:48", "BACKUP-2")]


def proof():
    a, b = [CopyProof(loc, dev, 5, expected["uuid"], expected["name"], (1,2,3,4,5),
                      expected["ciphertext_sha256"], expected["manifest_sha256"])
            for loc, dev, expected in zip(r._LOCATIONS, ["8:32", "8:48"], record()["copies"])]
    return MigrationProof(SPARE, a, b, time.monotonic(), record()["payload_bytes"], 1024**3)


def hardware_report():
    return {"status": "passed", "running": False, "steps": list(PASSES),
            "exit_code": 0, "cleanup_verified": True, "recovery_required": False,
            "target_digest": r.target_digest(SPARE),
            "final_checks": [{"state": "ok"}]}


class AuthorizationTests(unittest.TestCase):
    def test_hardware_report_needs_current_complete_evidence(self):
        for changes in ({}, {"cleanup_verified": False}, {"exit_code": 1},
                        {"steps": ["old test"]}, {"recovery_required": True},
                        {"final_checks": [{"state": "blocked"}]}, {"running": True}):
            with self.subTest(changes=changes), patch.object(r, "TestReportStore") as store:
                store.return_value.load.return_value = dict(hardware_report(), **changes)
                if changes:
                    with self.assertRaises(MigrationError):
                        r._passed_test()
                else:
                    self.assertEqual(r._passed_test(), r.target_digest(SPARE))

    def test_original_absence_and_exact_three_disks(self):
        r._assert_disks(inventory(), SPARE.disk_device, ("8:32", "8:48"),
                        source_ids=record()["source_ids"])
        for altered in (inventory() + [disk(ORIGINAL)],
                        [disk(ORIGINAL)] + inventory()[1:],
                        [dict(disk(SPARE), serial=ORIGINAL.serial)] + inventory()[1:],
                        inventory()[:-1], inventory() + [dict(disk(ORIGINAL), system_disk=None)]):
            with self.subTest(altered=altered), self.assertRaises(MigrationError):
                r._assert_disks(altered, SPARE.disk_device, ("8:32", "8:48"),
                                source_ids=record()["source_ids"])

    def test_select_binds_r8_digest_and_disconnection(self):
        x = record()
        with patch.object(r, "_passed_test", return_value=x["tested_digest"]), \
             patch.object(r, "usb_system_exclusion", return_value=inventory()), \
             patch.object(r, "identify_target", side_effect=lambda ident, **kw:
                          SPARE if ident == SPARE.partition_device else ORIGINAL), \
             patch.object(r, "revalidate_target", side_effect=lambda t, mode: t):
            self.assertEqual(r._select(x), SPARE)
            with patch.object(r, "usb_system_exclusion", return_value=inventory()+[disk(ORIGINAL)]):
                with self.assertRaises(MigrationError):
                    r._select(x)
            with patch.object(r, "_passed_test", return_value="c"*64):
                with self.assertRaises(MigrationError):
                    r._select(x)

    def test_wrong_confirmation_or_backup_evidence_rejected(self):
        p = proof()
        with patch.object(r, "_assert_offline"), patch.object(r, "ReplacementStore") as store, \
             patch.object(r, "_select", return_value=SPARE), patch.object(r, "usb_system_exclusion", return_value=inventory()), \
             patch.object(r, "verify_health"):
            store.return_value.load.return_value = record()
            r.validate_execution(p, r.phrase(SPARE))
            for bad_proof, confirm in ((p, "CONVERT original-01"),
                                       (dataclasses.replace(p, primary=dataclasses.replace(p.primary, name="other")),
                                        r.phrase(SPARE)),
                                       (dataclasses.replace(p, restore_bytes_required=SPARE.capacity_bytes+1),
                                        r.phrase(SPARE))):
                with self.subTest(confirm=confirm), self.assertRaises(MigrationError):
                    r.validate_execution(bad_proof, confirm)

    def test_frozen_original_is_not_tested_spare(self):
        with patch.object(r, "_assert_offline"), patch.object(r, "_passed_test", return_value=r.target_digest(SPARE)), \
             patch.object(r, "active_target", return_value=SPARE), patch.object(r, "revalidate_target") as verify:
            with self.assertRaises(MigrationError):
                r.inspect_source()
            verify.assert_not_called()

    def test_wrong_phrase_never_authenticates_or_executes(self):
        with patch.object(r, "inspect_offline", return_value=SPARE), patch.object(r, "_authenticate") as auth, \
             patch.object(w, "_execute_conversion") as execute:
            with self.assertRaises(MigrationError):
                r.provision("CONVERT original-01", SECRET, DRIVE, DRIVE)
            auth.assert_not_called()
            execute.assert_not_called()

    def test_verified_replacement_dispatches_only_after_authentication(self):
        p = proof()
        with patch.object(r, "inspect_offline", return_value=SPARE), \
             patch.object(r, "ReplacementStore") as store, patch.object(r, "_authenticate", return_value=p) as auth, \
             patch.object(w, "_execute_conversion", return_value={"restored": True}) as execute, \
             patch.object(r, "_complete") as complete:
            store.return_value.load.return_value = record()
            self.assertTrue(r.provision(r.phrase(SPARE), SECRET, DRIVE, DRIVE)["restored"])
            auth.assert_called_once_with(record(), SPARE, SECRET)
            execute.assert_called_once_with(p, r.phrase(SPARE), backup_passphrase=SECRET,
                                            drive_passphrase=DRIVE, drive_confirmation=DRIVE, replacement=True)
            complete.assert_called_once()
            execute.reset_mock()
            with self.assertRaises(ValueError):
                r.provision(r.phrase(SPARE), SECRET, SECRET, SECRET)
            execute.assert_not_called()

    def test_legacy_in_place_gate_remains_disabled(self):
        self.assertIs(plan.CONVERSION_ENABLED, False)
        with self.assertRaises(MigrationError):
            w._enabled()


class EvidenceTests(unittest.TestCase):
    def test_record_validation_and_plaintext_block(self):
        store = r.ReplacementStore(Mock())
        for phase, expected in (("prepared", False), ("cancelled", True),
                                ("provisioning", False), ("complete", False)):
            data = dict(record(), phase=phase)
            if phase in ("provisioning", "complete"):
                data.update(replacement_partuuid=SPARE.partuuid, replacement_ids=r._source_ids(SPARE))
            with patch.object(store, "_load_raw", return_value=data), patch.object(r, "ReplacementStore", return_value=store), \
                 patch("easyscreen_pi.computer_migration.plaintext_allowed", return_value=True):
                self.assertEqual(r.plaintext_storage_allowed(), expected)
        with patch.object(store, "_load_raw", return_value=dict(record(), copies=[])):
            with self.assertRaises(MigrationError):
                store.load()

    def test_pending_guard_blocks_plaintext_without_key(self):
        store = Mock()
        store.load.return_value = None
        s = EncryptedStorage(store=store, plaintext_guard=lambda: False)
        with self.assertRaises(SecureStorageError):
            s.refresh_enrollment()
        self.assertTrue(s.mode)

    def test_verify_both_copies_and_capacity(self):
        with tempfile.TemporaryDirectory() as root:
            first, second = Path(root)/"one", Path(root)/"two"
            first.mkdir()
            second.mkdir()
            for f in (first, second):
                (f/NAME).write_bytes(b"age-encryption.org/v1\n-> scrypt synthetic ciphertext")
            @contextlib.contextmanager
            def volume(*, mount_path):
                index = r._LOCATIONS.index(mount_path)
                yield ((first, second)[index], 99, "mount", ("8:32","8:48")[index],
                       ("BACKUP-1","BACKUP-2")[index], True)
            def verify(path, secret, **kwargs):
                info = path.stat()
                return {"authenticated": True, "sqlite_integrity_ok": True, "recovery_verified": True,
                        "ciphertext_sha256": "a"*64, "manifest_sha256": "b"*64, "member_count": 5,
                        "payload_bytes": record()["payload_bytes"], "size_bytes": info.st_size,
                        "file_identity": {"device": info.st_dev, "inode": info.st_ino,
                                          "mtime_ns": info.st_mtime_ns, "ctime_ns": info.st_ctime_ns}}
            with patch.object(r, "_backup_volume", side_effect=volume), \
                 patch.object(r, "_scratch", side_effect=lambda *a: contextlib.nullcontext(first)), \
                 patch.object(r, "usb_system_exclusion", return_value=inventory()), \
                 patch.object(r, "_sysfs_number", return_value=5), \
                 patch.object(r, "_mount_identity", return_value="mount"), \
                 patch.object(r, "verify_encrypted_backup", side_effect=verify) as decrypt:
                p = r._authenticate(record(), SPARE, SECRET)
                self.assertEqual(p.target, SPARE)
                self.assertEqual(decrypt.call_count, 2)
                decrypt.side_effect = lambda path, secret, **kw: dict(verify(path, secret, **kw),
                    manifest_sha256="c"*64 if path.parent == second else "b"*64)
                with self.assertRaises(MigrationError):
                    r._authenticate(record(), SPARE, SECRET)
                decrypt.side_effect = verify
                with self.assertRaises(MigrationError):
                    r._authenticate(record(), dataclasses.replace(SPARE, capacity_bytes=1), SECRET)

    def test_cancel_only_before_enrollment(self):
        with patch.object(r, "_assert_offline"), patch.object(w, "_offline_lock", return_value=contextlib.nullcontext()), \
             patch.object(r, "ReplacementStore") as store, patch.object(r, "EnrollmentStore") as enrollment:
            store.return_value.load.return_value = record()
            enrollment.return_value.load.return_value = None
            r.cancel_prepared("CANCEL PREPARED MIGRATION")
            self.assertEqual(store.return_value.save.call_args.args[0]["phase"], "cancelled")
            store.return_value.save.reset_mock()
            enrollment.return_value.load.return_value = object()
            with self.assertRaises(MigrationError):
                r.cancel_prepared("CANCEL PREPARED MIGRATION")
            store.return_value.save.assert_not_called()


class WorkerTests(unittest.TestCase):
    def test_service_and_offline_worker_lock_conflict(self):
        real_open = os.open
        with tempfile.TemporaryDirectory() as directory:
            lock_path = str(Path(directory)/"lock")
            with patch.object(w.os, "open", side_effect=lambda path, *a, **kw:
                              real_open(lock_path, *a, **kw) if path == "/run/easyscreen-migration.lock" else real_open(path, *a, **kw)), \
                 patch.object(w.os, "fstat", wraps=os.fstat) as fstat:
                # The CI test runs unprivileged; synthesize only the root owner
                # while retaining actual regular-file mode and flock semantics.
                def stat_info(fd):
                    info = original_stat(fd)
                    return Mock(st_mode=info.st_mode, st_uid=0)
                original_stat = fstat._mock_wraps
                fstat.side_effect = stat_info
                with w.normal_service_lock():
                    with self.assertRaises(BlockingIOError):
                        with w._maintenance_lock():
                            pass
                with w._maintenance_lock():
                    with self.assertRaises(BlockingIOError):
                        with w.normal_service_lock():
                            pass

    def test_unverified_replacement_stops_before_format(self):
        with patch.object(r, "validate_execution", side_effect=MigrationError("blocked")), \
             patch.object(w, "EnrollmentStore") as store, patch.object(w, "_overwrite") as wipe:
            with self.assertRaises(MigrationError):
                w._execute_conversion(proof(), r.phrase(SPARE), backup_passphrase=SECRET,
                                      drive_passphrase=DRIVE, drive_confirmation=DRIVE, replacement=True)
            wipe.assert_not_called()
            store.return_value.prepare_pending.assert_not_called()

    def test_reopens_both_credentials_before_return(self):
        session_a, session_b, session_c = [Mock(device=dev, mount_id=mount) for dev, mount in
                                            (("253:0","10"),("253:1","11"),("253:2","12"))]
        @dataclasses.dataclass
        class Receipt:
            mapping_device: str
            mount_id: str
        enrollment = Mock(key=b"automatic")
        with patch.object(w, "_close_pending") as close, patch.object(w, "_settle"), \
             patch.object(w, "_reopen", side_effect=[session_b, session_c]) as reopen, \
             patch("easyscreen_pi.backup_restore.verify_restored_volume", return_value=True) as verify:
            session, receipt = w._verify_reopens(enrollment, session_a, Receipt("253:0","10"),
                                                b"recovery", replacement=True)
            self.assertEqual(session, session_c)
            self.assertEqual(receipt, Receipt("253:2","12"))
            self.assertEqual([c.args[1] for c in reopen.call_args_list], [b"recovery", b"automatic"])
            self.assertEqual(verify.call_count, 2)
            self.assertEqual(close.call_count, 2)


if __name__ == "__main__":
    unittest.main()
