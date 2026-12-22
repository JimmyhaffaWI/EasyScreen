"""S6 migration safety regressions. Fixtures only; no real block-device writes."""
import contextlib
import dataclasses
import io
import tempfile
import time
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import Mock, patch

from easyscreen_pi import migration_identity as identity
from easyscreen_pi import migration_plan as plan
from easyscreen_pi import migration_proof as proof
from easyscreen_pi.backup_encrypt import _HEADER
from easyscreen_pi.storage import BACKUP_MOUNT, BACKUP_COPY_MOUNT, MOUNT, Storage
from easyscreen_pi.web import Handler

_TARGET = identity.TargetIdentity("/dev/sda", "8:0", "/dev/sda1", "8:1", "serial", "",
                                  100, "partition-id", "filesystem-id", "exfat", 10 << 30)
_NAME = "easyscreen-20261220T123456Z-0123456789abcdef.tar.age"


def inventory():
    return [{"path": _TARGET.disk_path, "major_minor": _TARGET.disk_device,
             "serial": _TARGET.serial, "wwn": None, "system_disk": False,
             "partitions": [{"path": _TARGET.partition_path, "major_minor": _TARGET.partition_device,
                             "partuuid": _TARGET.partuuid, "uuid": _TARGET.filesystem_uuid,
                             "filesystem": {"type": _TARGET.filesystem},
                             "capacity_bytes": _TARGET.capacity_bytes}]}]


def mount(*, device="8:1", target=MOUNT, root="/", options=("ro",), super_options=("ro",)):
    return {"id": "1", "device": device, "target": target, "root": root,
            "options": options, "super": super_options}


def copy_receipt(location, disk, uuid):
    return proof.CopyProof(location, disk, 200, uuid, _NAME, (1, 2, 3, 4, 5), "a"*64, "b"*64)


def receipt():
    return proof.MigrationProof(_TARGET, copy_receipt(BACKUP_MOUNT, "8:16", "primary"),
                                copy_receipt(BACKUP_COPY_MOUNT, "8:32", "secondary"),
                                time.monotonic(), 1024, 65 << 20)


class TargetTests(unittest.TestCase):
    def identify(self, data):
        with patch.object(identity, "_sysfs_number", return_value=100), patch.object(
                identity, "_assert_topology"):
            return identity.identify_target("8:1", inventory=data)

    def test_exact_partition_identity(self):
        self.assertEqual(self.identify(inventory()), _TARGET)

    def test_system_disk_excluded(self):
        data = inventory()
        data[0]["system_disk"] = True
        with self.assertRaises(identity.MigrationError):
            self.identify(data)

    def test_multiple_partitions_rejected(self):
        data = inventory()
        data[0]["partitions"].append(dict(data[0]["partitions"][0], major_minor="8:2"))
        with self.assertRaises(identity.MigrationError):
            self.identify(data)

    def test_missing_stable_disk_id(self):
        data = inventory()
        data[0]["serial"] = None
        with self.assertRaises(identity.MigrationError):
            self.identify(data)

    def test_missing_partition_uuid(self):
        data = inventory()
        data[0]["partitions"][0]["partuuid"] = None
        with self.assertRaises(identity.MigrationError):
            self.identify(data)

    def test_already_encrypted_rejected(self):
        data = inventory()
        data[0]["partitions"][0]["filesystem"]["type"] = "crypto_luks"
        with self.assertRaises(identity.MigrationError):
            self.identify(data)

    def test_whole_disk_path_rejected(self):
        data = inventory()
        data[0]["partitions"][0]["path"] = "/dev/sda"
        with self.assertRaises(identity.MigrationError):
            self.identify(data)

    def test_disk_reincarnation_rejected(self):
        with patch.object(identity, "identify_target", return_value=dataclasses.replace(
                _TARGET, disk_sequence=101)):
            with self.assertRaises(identity.MigrationError):
                identity.revalidate_target(_TARGET, "unmounted")

    def test_readonly_in_every_namespace(self):
        identity.assert_mount_state(_TARGET, "frozen", namespaces=[[mount()], [mount()]])
        with self.assertRaises(identity.MigrationError):
            identity.assert_mount_state(_TARGET, "frozen",
                                        namespaces=[[mount()], [mount(super_options=("rw",))]])

    def test_readonly_bind_is_not_frozen_filesystem(self):
        with self.assertRaises(identity.MigrationError):
            identity.assert_mount_state(_TARGET, "frozen",
                                        namespaces=[[mount(options=("ro",), super_options=("rw",))]])

    def test_unexpected_mount_rejected(self):
        with self.assertRaises(identity.MigrationError):
            identity.assert_mount_state(_TARGET, "active",
                                        namespaces=[[mount(), mount(target="/other")]])

    def test_nested_mount_rejected(self):
        with self.assertRaises(identity.MigrationError):
            identity.assert_mount_state(_TARGET, "frozen",
                                        namespaces=[[mount(), mount(device="8:17", target=MOUNT+"/other")]])

    def test_unmounted_state_checks_all_namespaces(self):
        identity.assert_mount_state(_TARGET, "unmounted", namespaces=[[], []])
        with self.assertRaises(identity.MigrationError):
            identity.assert_mount_state(_TARGET, "unmounted", namespaces=[[], [mount()]])

    def test_exclusive_claim_busy_fails_closed(self):
        with patch.object(identity, "revalidate_target"), patch.object(
                identity.os, "open", side_effect=OSError("busy")) as opening:
            with self.assertRaises(identity.MigrationError):
                with identity.exclusive_readonly_target(_TARGET):
                    self.fail("Busy block target accepted")
        self.assertTrue(opening.call_args.args[1] & identity.os.O_EXCL)

    def test_service_must_be_inactive(self):
        inactive = SimpleNamespace(stdout="LoadState=loaded\nActiveState=inactive\nSubState=dead\nMainPID=0\n")
        identity.require_service_stopped(run=Mock(return_value=inactive))
        active = SimpleNamespace(stdout="LoadState=loaded\nActiveState=active\nSubState=running\nMainPID=100\n")
        with self.assertRaises(identity.MigrationError):
            identity.require_service_stopped(run=Mock(return_value=active))


class EvidenceTests(unittest.TestCase):
    def test_distinct_physical_disks_required(self):
        first = (None, None, None, "8:16", "first", False)
        second = (None, None, None, "8:32", "second", False)
        proof._independent(_TARGET, first, second)
        with self.assertRaises(identity.MigrationError):
            proof._independent(_TARGET, first, first)
        with self.assertRaises(identity.MigrationError):
            proof._independent(_TARGET, (None, None, None, "8:0", "other", False), second)

    def test_stale_receipt_rejected_before_storage_access(self):
        old = dataclasses.replace(receipt(), created_monotonic=time.monotonic() - 10000)
        with patch.object(proof, "_backup_volume") as volume:
            with self.assertRaises(identity.MigrationError):
                with proof.recheck_migration_evidence(old):
                    self.fail("Stale receipt accepted")
        volume.assert_not_called()

    def test_copy_is_exact_and_never_overwrites(self):
        with tempfile.TemporaryDirectory() as directory:
            primary = Path(directory) / "first"
            secondary = Path(directory) / "second"
            primary.mkdir(mode=0o700)
            secondary.mkdir(mode=0o700)
            data = _HEADER + b"synthetic test only"
            (primary / _NAME).write_bytes(data)
            proof._copy_ciphertext(primary, secondary, _NAME, deadline=time.monotonic()+5)
            self.assertEqual((secondary/_NAME).read_bytes(), data)
            with self.assertRaises(FileExistsError):
                proof._copy_ciphertext(primary, secondary, _NAME, deadline=time.monotonic()+5)
            self.assertEqual((secondary/_NAME).read_bytes(), data)
            self.assertEqual(list(secondary.glob("*.partial")), [])

    def test_capacity_accounts_for_metadata_and_encryption(self):
        self.assertGreater(proof.estimate_restore_bytes(1000, 10, 1<<30), 1000)
        with self.assertRaises(identity.MigrationError):
            proof.estimate_restore_bytes(-1, 0, 1<<30)

    def test_tampered_copy_fails_final_recheck(self):
        with tempfile.TemporaryDirectory() as directory:
            first = Path(directory) / "first"
            second = Path(directory) / "second"
            first.mkdir()
            second.mkdir()
            for location in (first, second):
                (location/_NAME).write_bytes(_HEADER + b"synthetic")
            import hashlib
            from easyscreen_pi.backup_jobs import _file_identity
            good_hash = hashlib.sha256((first/_NAME).read_bytes()).hexdigest()
            r = receipt()
            r = dataclasses.replace(r,
                primary=dataclasses.replace(r.primary, identity=_file_identity((first/_NAME).stat()),
                                            ciphertext_sha256=good_hash),
                secondary=dataclasses.replace(r.secondary, identity=_file_identity((second/_NAME).stat()),
                                              ciphertext_sha256="0"*64))
            @contextlib.contextmanager
            def volume(*, mount_path):
                if mount_path == BACKUP_MOUNT:
                    yield first, 1, "mount1", "8:16", "primary", False
                else:
                    yield second, 2, "mount2", "8:32", "secondary", False
            with patch.object(proof, "_backup_volume", volume), patch.object(
                    proof, "_sysfs_number", return_value=200), patch.object(
                    proof, "_mount_identity", side_effect=lambda path, fd: "mount"+str(fd)), patch.object(
                    proof, "require_service_stopped"), patch.object(proof, "revalidate_target"):
                with self.assertRaises(identity.MigrationError):
                    with proof.recheck_migration_evidence(r):
                        self.fail("Tampered copy accepted")


class ConversionPlanTests(unittest.TestCase):
    def setUp(self):
        self.deps = {"cryptsetup": "/usr/sbin/cryptsetup", "mkfs_ext4": "/usr/sbin/mkfs.ext4",
                     "e2fsck": "/usr/sbin/e2fsck"}

    def test_plan_is_inert_and_targets_only_original_partition(self):
        p = plan.plan_conversion(_TARGET, receipt(), self.deps)
        self.assertFalse(p["format_authorized"])
        self.assertFalse(p["execution_enabled"])
        self.assertEqual(p["overwrite_bytes"], _TARGET.capacity_bytes)
        self.assertIn("luks2", p["commands"]["luks2"])
        self.assertIn("<verified-luks-mapper-fd>", p["commands"]["ext4"])
        self.assertNotIn(_TARGET.partition_path, p["commands"]["ext4"])
        self.assertIn("has_journal", p["commands"]["ext4"])
        self.assertNotIn("-F", p["commands"]["ext4"])

    def test_proof_for_another_target_rejected(self):
        with self.assertRaises(identity.MigrationError):
            plan.plan_conversion(dataclasses.replace(_TARGET, disk_sequence=999), receipt(), self.deps)

    def test_mismatched_backup_hash_rejected(self):
        r = receipt()
        r = dataclasses.replace(r, secondary=dataclasses.replace(r.secondary, ciphertext_sha256="c"*64))
        with self.assertRaises(identity.MigrationError):
            plan.plan_conversion(_TARGET, r, self.deps)

    def test_no_capacity_rejected(self):
        with self.assertRaises(identity.MigrationError):
            plan.plan_conversion(_TARGET, dataclasses.replace(receipt(),
                                 restore_bytes_required=_TARGET.capacity_bytes+1), self.deps)

    def test_exact_typed_confirmation_required(self):
        self.assertTrue(plan.validate_confirmation(_TARGET, "CONVERT partition-id"))
        with self.assertRaises(identity.MigrationError):
            plan.validate_confirmation(_TARGET, "CONVERT /dev/sda1")

    def test_stage_order_rejects_skipping_backups(self):
        state = plan.ConversionState()
        with self.assertRaises(identity.MigrationError):
            state.begin("logical_overwrite")

    def test_interrupted_overwrite_requires_recovery_and_no_retry(self):
        state = plan.ConversionState()
        for step in plan.STEPS[:4]:
            state.begin(step.name)
            state.complete(step.name)
        state.begin("logical_overwrite")
        self.assertTrue(state.recovery_required)
        state.fail()
        with self.assertRaises(identity.MigrationError):
            state.begin("luks2")

    def test_only_successful_restore_clears_recovery_required(self):
        state = plan.ConversionState()
        for step in plan.STEPS:
            state.begin(step.name)
            if step.name == "restore":
                self.assertTrue(state.recovery_required)
            state.complete(step.name)
        self.assertFalse(state.recovery_required)

    def test_readiness_never_authorizes_format(self):
        with patch.object(plan, "active_target", return_value=_TARGET), patch.object(
                plan, "check_conversion_dependencies", return_value={"versions": {}}):
            result = plan.migration_readiness()
        self.assertFalse(result["format_authorized"])
        self.assertFalse(result["execution_enabled"])
        self.assertEqual(result["target"]["path"], "/dev/sda1")

    def test_secondary_backup_mount_not_selected(self):
        with tempfile.TemporaryDirectory() as directory:
            storage = Storage(run=Mock(), partitions=lambda: ["/dev/sdb1", "/dev/sda1"],
                              mounted=lambda dev: BACKUP_COPY_MOUNT if dev == "/dev/sdb1" else directory,
                              identity=lambda dev: dev)
            self.assertEqual(storage.find(), str(Path(directory)/"easyscreen"))
            self.assertEqual(storage.dev, "/dev/sda1")

    def test_unmounted_backup_drive_is_never_adopted(self):
        with tempfile.TemporaryDirectory() as directory:
            (Path(directory)/"easyscreen-backups").mkdir()
            run = Mock(return_value=Mock(returncode=0))
            storage = Storage(run=run, partitions=lambda: ["/dev/sdb1"], mounted=lambda dev: None,
                              mount_dir=directory, fallback=str(Path(directory)/"ram"), identity=lambda dev: dev)
            self.assertEqual(storage.find(), str(Path(directory)/"ram"))
            self.assertIsNone(storage.dev)
            self.assertEqual(run.call_args.args[0], ["umount", directory])
            self.assertFalse((Path(directory)/"easyscreen").exists())

    def test_cached_backup_volume_is_not_active(self):
        with tempfile.TemporaryDirectory() as directory:
            storage = Storage(run=Mock(), partitions=lambda: ["/dev/sdb1", "/dev/sda1"],
                              mounted=lambda dev: BACKUP_COPY_MOUNT if dev == "/dev/sdb1" else directory,
                              identity=lambda dev: dev)
            storage.root, storage.dev, storage.volume_id = directory, "/dev/sdb1", "/dev/sdb1"
            self.assertFalse(storage.usb())

    def test_readiness_endpoint_rejects_remote_connection(self):
        h = object.__new__(Handler)
        h.path = "/api/migration-readiness"
        h._session = lambda: True
        h._backup_local = lambda: False
        h._send = Mock()
        h._get()
        self.assertEqual(h._send.call_args.args[0], 403)


if __name__ == "__main__":
    unittest.main()
