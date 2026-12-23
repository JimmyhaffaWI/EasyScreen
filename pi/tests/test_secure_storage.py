"""S7 regression fixtures. No real LUKS, mount, format, or system key writes."""
import base64
import dataclasses
import os
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import Mock, patch

from easyscreen_pi import secure_enrollment as enroll
from easyscreen_pi import secure_storage as secure
from easyscreen_pi.storage import Storage

_KEY = bytes(range(64))  # synthetic only
_ACTIVE = enroll.Enrollment("active", "12345678-01", "fixture-serial", "",
                            "11111111-1111-4111-8111-111111111111",
                            "22222222-2222-4222-8222-222222222222", _KEY)
_RAW = secure.RawVolume("/dev/sda1", "8:1", "8:0", 123)
_MAPPER = secure.mapper_name(_ACTIVE)
_DEVICE = "253:0"
_RECOVERY = "synthetic independent drive recovery"
_BACKUP = "synthetic independent backup recovery"


class EnrollmentTests(unittest.TestCase):
    def test_enrollment_round_trip_and_safe_repr(self):
        encoded = enroll._record(_ACTIVE)
        self.assertEqual(enroll._validate(encoded), _ACTIVE)
        self.assertNotIn(repr(_KEY), repr(_ACTIVE))
        self.assertNotIn(encoded["automatic_key"], repr(_ACTIVE))

    def test_short_key_rejected(self):
        data = enroll._record(_ACTIVE)
        data["automatic_key"] = base64.b64encode(b"short").decode()
        with self.assertRaises(enroll.SecureStorageError):
            enroll._validate(data)

    def test_unrecognized_state_rejected(self):
        data = enroll._record(_ACTIVE)
        data["state"] = "unknown"
        with self.assertRaises(enroll.SecureStorageError):
            enroll._validate(data)

    def test_missing_hardware_identity_rejected(self):
        data = enroll._record(_ACTIVE)
        data["serial"] = data["wwn"] = ""
        with self.assertRaises(enroll.SecureStorageError):
            enroll._validate(data)

    def test_duplicate_record_fields_rejected(self):
        with self.assertRaises(enroll.SecureStorageError):
            enroll._unique([("version", 1), ("version", 2)])


class UnlockTests(unittest.TestCase):
    def controller(self, enrollment=_ACTIVE):
        store = Mock()
        store.load.return_value = enrollment
        return secure.EncryptedStorage(store=store, run=Mock())

    def test_pending_enrollment_blocks_normal_unlock(self):
        c = self.controller(dataclasses.replace(_ACTIVE, state="pending"))
        with self.assertRaises(enroll.SecureStorageError):
            c.refresh_enrollment()
        self.assertTrue(c.mode)
        self.assertEqual(c.status, "pending_restore")
        c.run.assert_not_called()

    def test_missing_previous_enrollment_never_downgrades(self):
        c = self.controller()
        c.refresh_enrollment()
        c.store.load.return_value = None
        with self.assertRaises(enroll.SecureStorageError):
            c.refresh_enrollment()
        self.assertTrue(c.mode)

    def test_invalid_enrollment_never_downgrades(self):
        c = self.controller()
        c.store.load.side_effect = enroll.SecureStorageError("invalid")
        with self.assertRaises(enroll.SecureStorageError):
            c.refresh_enrollment()
        self.assertTrue(c.mode)

    def test_failed_check_does_not_block_a_pi_that_never_enrolled(self):
        c = self.controller(None)
        c.store.seen = False
        c.store.load.side_effect = [None, enroll.SecureStorageError("SD card being saved to"), None]
        self.assertIsNone(c.refresh_enrollment())
        with self.assertRaises(enroll.SecureStorageError):
            c.refresh_enrollment()
        self.assertIsNone(c.refresh_enrollment())
        self.assertFalse(c.mode)
        self.assertEqual(c.status, "not_enrolled")

    def test_check_waits_for_an_sd_save(self):
        import threading
        from easyscreen_pi import persist
        store, done = enroll.EnrollmentStore(Mock()), threading.Event()
        with patch.object(store, "_durable_root", side_effect=RuntimeError):
            def check():
                with self.assertRaises(enroll.SecureStorageError):
                    store.load()
                done.set()
            with persist._LOCK:
                threading.Thread(target=check, daemon=True).start()
                self.assertFalse(done.wait(0.1))
            self.assertTrue(done.wait(5))

    def test_command_key_only_delivered_in_stdin(self):
        c = self.controller()
        c.run.return_value = SimpleNamespace(returncode=0)
        c._command(["/usr/sbin/cryptsetup", "open", "/dev/sda1", _MAPPER], key=_KEY)
        args, kwargs = c.run.call_args
        self.assertEqual(kwargs["input"], _KEY)
        self.assertNotIn(_KEY, args[0])
        self.assertNotIn(base64.b64encode(_KEY).decode(), str(kwargs["env"]))

    def test_unlock_failure_does_not_log_subprocess_output(self):
        c = self.controller()
        c.run.return_value = SimpleNamespace(returncode=1, stderr=b"private diagnostic")
        with self.assertRaisesRegex(enroll.SecureStorageError, "^Encrypted USB operation failed$"):
            c._command(["/usr/sbin/cryptsetup", "open"], key=_KEY)

    def test_unlock_validated_before_mount_adoption(self):
        c = self.controller()
        session = secure.MountedVolume(_RAW, _MAPPER, _DEVICE)
        mapping = {"major_minor": _DEVICE, "filesystem_type": "ext4", "uuid": _ACTIVE.filesystem_uuid}
        row = {"id": "99", "device": _DEVICE, "target": "/mnt/easyscreen-usb",
               "root": "/", "filesystem": "ext4", "options": ["rw"], "super": ["rw"]}
        with patch.object(secure, "_raw_volume", side_effect=[(_RAW, []), (_RAW, [mapping])]), patch.object(
                secure, "_validated_mapping", return_value=session) as validated, patch.object(
                secure, "_local_mounts", side_effect=[[], [row]]), patch.object(
                secure, "_trusted", return_value="/usr/sbin/cryptsetup"), patch.object(
                secure, "_check_raw"), patch.object(secure.os.path, "lexists", return_value=False), patch.object(
                c, "healthy", side_effect=[False, True]), patch.object(c, "_command") as command, patch.object(
                c, "_check_journal"):
            result = c.ensure_mounted("/mnt/easyscreen-usb")
        self.assertEqual(result[1], "/dev/mapper/" + _MAPPER)
        self.assertEqual(result[2], _ACTIVE.filesystem_uuid)
        self.assertEqual(command.call_args.kwargs["key"], _KEY)
        validated.assert_called_once()
        self.assertEqual(c.mounted.mount_id, "99")

    def test_wrong_inner_filesystem_uuid_rejected(self):
        with self.assertRaises(enroll.SecureStorageError):
            secure._validated_mapping(_ACTIVE, _RAW,
                                      [{"major_minor": _DEVICE, "filesystem_type": "ext4", "uuid": "wrong"}])

    def test_wrong_mapping_ancestor_rejected(self):
        with patch.object(secure, "_dm_identity"), patch.object(
                secure, "physical_disks", return_value=[{"major_minor": "8:16"}]):
            with self.assertRaises(enroll.SecureStorageError):
                secure._validated_mapping(_ACTIVE, _RAW, [{"major_minor": _DEVICE,
                                          "filesystem_type": "ext4", "uuid": _ACTIVE.filesystem_uuid}])

    def test_unrelated_mount_rejected(self):
        with self.assertRaises(enroll.SecureStorageError):
            secure._mount_record([{"target": "/mnt/easyscreen-usb", "device": "8:17"}],
                                 "/mnt/easyscreen-usb", _DEVICE)

    def test_nonjournaled_filesystem_rejected(self):
        c = self.controller()
        c.run.return_value = SimpleNamespace(returncode=0, stdout="Filesystem features: extents")
        with patch.object(secure, "_trusted", return_value="/usr/sbin/dumpe2fs"):
            with self.assertRaises(enroll.SecureStorageError):
                c._check_journal("/dev/mapper/" + _MAPPER)

    def test_mount_ownership_mismatch_never_unmounts(self):
        c = self.controller()
        c.refresh_enrollment()
        c.mounted = secure.MountedVolume(_RAW, _MAPPER, _DEVICE, "old")
        row = {"id": "different", "device": _DEVICE, "target": "/mnt/easyscreen-usb",
               "root": "/", "filesystem": "ext4"}
        with patch.object(secure, "_local_mounts", return_value=[row]), patch.object(
                secure, "_dm_identity"), patch.object(secure.os.path, "lexists", return_value=True):
            with self.assertRaises(enroll.SecureStorageError):
                c.release("/mnt/easyscreen-usb")
        c.run.assert_not_called()


class StorageRoutingTests(unittest.TestCase):
    def test_pending_record_never_uses_legacy_usb(self):
        with tempfile.TemporaryDirectory() as directory:
            controller = secure.EncryptedStorage(store=Mock())
            controller.store.load.return_value = dataclasses.replace(_ACTIVE, state="pending")
            run = Mock()
            parts = Mock(return_value=["/dev/sdb1"])
            storage = Storage(run=run, partitions=parts, fallback=directory, secure=controller)
            self.assertEqual(storage.find(), directory)
            self.assertFalse(storage.usb())
            parts.assert_not_called()
            run.assert_not_called()

    def test_no_enrollment_preserves_plaintext_selection(self):
        with tempfile.TemporaryDirectory() as directory:
            controller = secure.EncryptedStorage(store=Mock())
            controller.store.load.return_value = None
            storage = Storage(partitions=lambda: ["/dev/sdb1"], mounted=lambda dev: directory,
                              identity=lambda dev: "plain-uuid", secure=controller)
            self.assertEqual(storage.find(), str(Path(directory)/"easyscreen"))
            self.assertEqual(storage.volume_id, "plain-uuid")
            self.assertTrue(storage.usb())

    def test_shutdown_prevents_new_mounts(self):
        controller = Mock()
        controller.mounted = object()
        with tempfile.TemporaryDirectory() as directory:
            storage = Storage(secure=controller, fallback=directory)
            storage.shutdown()
            controller.release.assert_called_once_with(storage.mount_dir)
            self.assertEqual(storage.find(), directory)
            self.assertFalse(storage.usb())


class KeyslotTests(unittest.TestCase):
    @unittest.skipUnless(hasattr(os, "memfd_create"), "Linux anonymous memory FD required")
    def test_independent_keyslot_uses_pipe_and_anonymous_fd(self):
        pending = dataclasses.replace(_ACTIVE, state="pending")
        calls = []

        def fake_run(args, **kwargs):
            calls.append((args, kwargs))
            if "luksAddKey" in args:
                fd = kwargs["pass_fds"][0]
                self.assertEqual(os.pread(fd, 64, 0), _KEY)
                self.assertEqual(kwargs["input"], _RECOVERY.encode())
            # Initial test of auto key fails; add it, then both tests pass.
            return SimpleNamespace(returncode=1 if len(calls) == 2 else 0)

        with patch.object(secure, "EnrollmentStore") as store, patch.object(
                secure, "require_service_stopped"), patch.object(secure, "_raw_volume", return_value=(_RAW, [])), patch.object(
                secure, "_local_mounts", return_value=[]), patch.object(secure, "_trusted", return_value="/usr/sbin/cryptsetup"), patch.object(
                secure, "_check_raw"):
            store.return_value.load.return_value = pending
            self.assertTrue(secure.install_pending_automatic_key(
                pending, _RECOVERY, _RECOVERY, backup_passphrase=_BACKUP, run=fake_run))
        self.assertEqual(len(calls), 5)
        for args, kwargs in calls:
            self.assertNotIn(_RECOVERY, args)
            self.assertNotIn(_BACKUP, args)
            self.assertNotIn(_KEY, args)
            self.assertNotIn(_RECOVERY, str(kwargs["env"]))

    def test_recovery_and_backup_passphrase_must_differ(self):
        pending = dataclasses.replace(_ACTIVE, state="pending")
        with patch.object(secure, "EnrollmentStore") as store, patch.object(secure, "require_service_stopped"):
            store.return_value.load.return_value = pending
            with self.assertRaises(ValueError):
                secure.install_pending_automatic_key(pending, _RECOVERY, _RECOVERY,
                                                     backup_passphrase=_RECOVERY, run=Mock())


if __name__ == "__main__":
    unittest.main()
