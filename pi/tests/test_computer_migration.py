"""Computer migration evidence and isolation tests; no real storage mutation."""
import contextlib
import dataclasses
import hashlib
import io
import unittest
from unittest.mock import Mock, patch

from easyscreen_pi import computer_migration as c, migration_worker as w
from easyscreen_pi import migration_identity as identity, replacement as r
from easyscreen_pi.migration_proof import CopyProof
from easyscreen_pi.storage import ORIGINAL_MOUNT, _reserved_backup_mount
from test_replacement import SPARE, ORIGINAL, NAME, disk, SECRET, DRIVE
from test_migration_safety import mount

DATA = b"authenticated ciphertext bytes"
DIGEST = hashlib.sha256(DATA).hexdigest()


def record(*, verified=False):
    return {"version": 1, "phase": "prepared", "source_ids": r._source_ids(ORIGINAL),
            "tested_digest": r.target_digest(SPARE), "payload_bytes": 100 * 1024**2,
            "member_count": 20, "size_bytes": len(DATA), "name": NAME, "uuid": "SD-UUID",
            "ciphertext_sha256": DIGEST, "manifest_sha256": "b"*64,
            "pc_verified_sha256": DIGEST if verified else "", "replacement_partuuid": "",
            "replacement_ids": {}}


def proof():
    rec = record(verified=True)
    copy = CopyProof("/media/root-ro/etc/easyscreen-computer-backups", "179:0", 2,
                     rec["uuid"], NAME, (1,2,len(DATA),4,5), DIGEST, "b"*64)
    return c.ComputerProof(SPARE, copy, rec["payload_bytes"],
              c.estimate_restore_bytes(rec["payload_bytes"], rec["member_count"], SPARE.capacity_bytes))


class EvidenceTests(unittest.TestCase):
    def test_durable_schema(self):
        store = c.ComputerStore(Mock())
        for data, valid in ((record(), True), (record(verified=True), True),
             (dict(record(), pc_verified_sha256="x"*64), False),
             (dict(record(), phase="provisioning"), False),
             (dict(record(), name="../private.tar.age"), False),
             (dict(record(), size_bytes=True), False)):
            with self.subTest(data=data), patch.object(store, "_load_raw", return_value=data):
                if valid:
                    self.assertEqual(store.load(), data)
                else:
                    with self.assertRaises(identity.MigrationError):
                        store.load()

    def test_plaintext_gate_keeps_both_workflows(self):
        with patch.object(r, "ReplacementStore") as old, patch.object(c, "ComputerStore") as new:
            old.return_value.load.return_value = None
            new.return_value.load.return_value = record()
            self.assertFalse(r.plaintext_storage_allowed())
            new.return_value.load.return_value = dict(record(), phase="cancelled")
            self.assertTrue(r.plaintext_storage_allowed())
            old.return_value.load.return_value = {"phase": "prepared"}
            self.assertFalse(r.plaintext_storage_allowed())

    def test_exact_full_upload_and_attestation(self):
        with patch.object(c, "ComputerStore") as store, patch.object(c, "_archive",
                return_value=contextlib.nullcontext()):
            instance = store.return_value
            for data, length, saved in ((DATA, len(DATA), False), (DATA[:-1], len(DATA), True),
                    (DATA, len(DATA)-1, True), (b"x"*len(DATA), len(DATA), True)):
                instance.load.return_value = record()
                with self.assertRaises(identity.MigrationError):
                    c.verify_upload(io.BytesIO(data), length, saved=saved)
                instance.save.assert_not_called()
            instance.load.return_value = record()
            c.verify_upload(io.BytesIO(DATA), len(DATA), saved=True)
            self.assertEqual(instance.save.call_args.args[0]["pc_verified_sha256"], DIGEST)

    def test_upload_needs_unchanged_pi_archive(self):
        with patch.object(c, "ComputerStore") as store, patch.object(c, "_archive",
                   side_effect=identity.MigrationError("changed")):
            store.return_value.load.return_value = record()
            with self.assertRaises(identity.MigrationError):
                c.verify_upload(io.BytesIO(DATA), len(DATA), saved=True)
            store.return_value.save.assert_not_called()

    def test_alternate_original_mount_is_reserved_and_globally_readonly(self):
        self.assertTrue(_reserved_backup_mount(ORIGINAL_MOUNT))
        row = mount(device=ORIGINAL.partition_device, target=ORIGINAL_MOUNT)
        identity.assert_mount_state(ORIGINAL, "frozen", namespaces=[[row]], mount_dir=ORIGINAL_MOUNT)
        for invalid in (dict(row, options=["rw"]), dict(row, super=["rw"]),
                        dict(row, target="/mnt/easyscreen-usb")):
            with self.assertRaises(identity.MigrationError):
                identity.assert_mount_state(ORIGINAL, "frozen", namespaces=[[invalid]], mount_dir=ORIGINAL_MOUNT)

    def test_readback_required_and_unexpected_usb_rejected(self):
        with patch.object(c, "_assert_offline"), patch.object(c, "_no_other_workflow"), \
             patch.object(c, "ComputerStore") as store, patch.object(c, "_select", return_value=SPARE) as select, \
             patch.object(c, "usb_system_exclusion", return_value=[disk(SPARE)]), patch.object(c, "verify_health"):
            store.return_value.load.return_value = record()
            with self.assertRaises(identity.MigrationError):
                c._ready()
            select.assert_not_called()
            store.return_value.load.return_value = record(verified=True)
            self.assertEqual(c._ready()[1], SPARE)
            with patch.object(c, "usb_system_exclusion", return_value=[disk(SPARE), disk(ORIGINAL)]):
                with self.assertRaises(identity.MigrationError):
                    c._ready()

    def test_wrong_confirmation_or_archive_proof_fails(self):
        p = proof()
        with patch.object(c, "_ready", return_value=(record(verified=True), SPARE)):
            c.validate_execution(p, r.phrase(SPARE))
            for bad, confirmation in ((p, "ERASE ORIGINAL"), (dataclasses.replace(p, target=ORIGINAL), r.phrase(SPARE)),
                    (dataclasses.replace(p, primary=dataclasses.replace(p.primary, disk_device=SPARE.disk_device)),
                     r.phrase(SPARE)), (dataclasses.replace(p, restore_bytes_required=0), r.phrase(SPARE))):
                with self.assertRaises(identity.MigrationError):
                    c.validate_execution(bad, confirmation)

    def test_worker_never_writes_when_reauthenticated_copy_fails(self):
        p = proof()
        with patch.object(c, "validate_execution"), patch.object(c, "ComputerStore"), \
             patch.object(w.migration_plan, "check_conversion_dependencies"), \
             patch.object(w, "_offline_lock", return_value=contextlib.nullcontext()), \
             patch.object(c, "authenticated_archive", side_effect=identity.MigrationError("bad passphrase")), \
             patch.object(w, "EnrollmentStore") as store, patch.object(w, "_overwrite") as erase:
            with self.assertRaises(identity.MigrationError):
                w._execute_conversion(p, r.phrase(SPARE), backup_passphrase=SECRET,
                                      drive_passphrase=DRIVE, drive_confirmation=DRIVE, replacement=True)
            store.return_value.prepare_pending.assert_not_called()
            erase.assert_not_called()

    def test_no_http_conversion_routes(self):
        from easyscreen_pi.web import Handler
        import inspect
        self.assertNotIn("computer-migration/provision", inspect.getsource(Handler.do_POST))
        self.assertNotIn("computer-migration/resume", inspect.getsource(Handler.do_POST))


class OverlayWriteWindowTests(unittest.TestCase):
    def exercise(self, *, create=True, fail=False, changed=False):
        ident = ("/media/root-ro", "179:2", "ext4")
        state = {"rw": False, "mount": "19"}
        calls = []
        store = Mock()
        store.persist.active = True
        store.persist.lower = ident[0]

        def remount(path, rw):
            self.assertEqual(path, ident[0])
            state["rw"] = rw
            calls.append(("remount", rw))
            if rw and changed:
                state["mount"] = "20"

        def strict_identity(s):
            # Reproduce system_mounts() refusing writable overlay backing.
            self.assertFalse(state["rw"])
            calls.append(("strict", False))
            return ident, "179:0", "SD-UUID"

        def mountinfo(path):
            mode = "rw" if state["rw"] else "ro"
            return [{"target": ident[0], "device": ident[1], "filesystem": ident[2],
                     "root": "/", "id": state["mount"], "options": [mode], "super": [mode]}]

        @contextlib.contextmanager
        def directory(i):
            self.assertEqual(i, ident)
            self.assertFalse(state["rw"])
            yield 55

        @contextlib.contextmanager
        def archive_directory(parent, i, *, create):
            self.assertEqual(parent, 55)
            self.assertEqual(i, ident)
            self.assertEqual(state["rw"], create)
            calls.append(("archive", create))
            yield "/private"

        store.persist._remount.side_effect = remount
        store._directory.side_effect = directory
        with patch.object(c, "ComputerStore", return_value=store), \
             patch.object(c, "_system_identity", side_effect=strict_identity), \
             patch.object(c, "_read_mountinfo", side_effect=mountinfo), \
             patch.object(c, "_archive_directory", side_effect=archive_directory):
            if fail or changed:
                with self.assertRaises(identity.MigrationError):
                    with c._system_volume(create=create):
                        self.assertFalse(changed, "Changed mount must never reach archive creation")
                        raise identity.MigrationError("fixture archive failure")
            else:
                with c._system_volume(create=create) as volume:
                    self.assertEqual(volume, ("/private", "179:0", "SD-UUID"))
        self.assertFalse(state["rw"])
        self.assertEqual(calls[0], ("strict", False))
        if create:
            self.assertIn(("remount", True), calls)
            self.assertIn(("remount", False), calls)
        else:
            self.assertNotIn(("remount", True), calls)
        if changed:
            self.assertNotIn(("archive", True), calls)
        else:
            self.assertEqual(calls[-1], ("strict", False))

    def test_strict_checks_before_and_after_write_window(self):
        self.exercise()

    def test_failure_restores_readonly_backing(self):
        self.exercise(fail=True)

    def test_mount_replacement_blocks_archive_and_restores_readonly(self):
        self.exercise(changed=True)

    def test_read_only_archive_never_remounts(self):
        self.exercise(create=False)



if __name__ == "__main__":
    unittest.main()
