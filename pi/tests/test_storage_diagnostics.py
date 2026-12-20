import json
import os
import stat
import subprocess
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace

from easyscreen_pi import storage_diagnostics as d


def node(path, ident, kind, **kw):
    return dict(path=path, type=kind, **{"maj:min": ident}, **kw)


def runner(*devices):
    def run(cmd, **kwargs):
        assert cmd == list(d.LSBLK_COMMAND)
        return SimpleNamespace(stdout=json.dumps({"blockdevices": devices}))
    return run


class StorageDiagnosticsTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.mounts = Path(self.tmp.name) / "mountinfo"
        self.swaps = Path(self.tmp.name) / "swaps"
        self.mounts.write_text("1 0 8:1 / / rw - ext4 /dev/sda1 rw\n")
        self.swaps.write_text("Filename Type Size Used Priority\n")
        self.system = node("/dev/sda", "8:0", "disk", tran="usb",
                           children=[node("/dev/sda1", "8:1", "part")])
        self.data = node("/dev/sdb", "8:16", "disk", tran="usb",
                         children=[node("/dev/sdb1", "8:17", "part")])

    def inventory(self, *devices, **kw):
        return d.usb_system_exclusion(runner(*devices), self.mounts,
                                      self.swaps, **kw)

    def test_usb_boot(self):
        result = self.inventory(self.system, self.data)
        self.assertTrue(result[0]["system_disk"])
        self.assertFalse(result[1]["system_disk"])
        self.assertTrue(all(not x["format_authorized"] for x in result))

    def test_overlay(self):
        self.mounts.write_text(
            "1 0 0:42 / / rw - overlay overlay rw,lowerdir=/media/root-ro\n"
            "2 1 8:1 / /media/root-ro ro - ext4 /dev/sda1 ro\n")
        self.assertTrue(self.inventory(self.system, self.data)[0]["system_disk"])

    def test_wrong_overlay(self):
        self.mounts.write_text(
            "1 0 0:42 / / rw - overlay overlay rw,lowerdir=/other\n"
            "2 1 8:1 / /media/root-ro ro - ext4 /dev/sda1 ro\n")
        with self.assertRaises(d.StorageDiagnosticError):
            self.inventory(self.system)

    def test_missing_root(self):
        self.mounts.write_text("")
        with self.assertRaises(d.StorageDiagnosticError):
            self.inventory(self.system)

    def test_unknown_ancestry(self):
        with self.assertRaises(d.StorageDiagnosticError):
            self.inventory(self.data)

    def test_multiple_parents(self):
        mapped = node("/dev/dm-0", "253:0", "crypt")
        self.system["children"][0]["children"] = [mapped]
        self.data["children"][0]["children"] = [mapped]
        disks = d.physical_disks("253:0", runner(self.system, self.data))
        self.assertEqual({x["major_minor"] for x in disks}, {"8:0", "8:16"})

    def test_swap_partition(self):
        self.swaps.write_text("Filename Type Size Used Priority\n"
                              "/dev/sdb1 partition 100 0 -2\n")
        result = self.inventory(self.system, self.data, stat_path=lambda p:
            SimpleNamespace(st_mode=stat.S_IFBLK, st_rdev=os.makedev(8, 17)))
        self.assertTrue(result[1]["system_disk"])

    def test_swap_file(self):
        self.swaps.write_text("Filename Type Size Used Priority\n"
                              "/swapfile file 100 0 -2\n")
        result = self.inventory(self.system, self.data, stat_path=lambda p:
            SimpleNamespace(st_mode=stat.S_IFREG, st_dev=os.makedev(8, 17)))
        self.assertTrue(result[1]["system_disk"])

    def test_duplicate_uuid(self):
        self.system["children"][0]["uuid"] = "duplicate"
        self.data["children"][0]["uuid"] = "duplicate"
        with self.assertRaises(d.StorageDiagnosticError):
            self.inventory(self.system, self.data)

    def test_filesystem_types(self):
        for raw, category in [("vfat", "fat"), ("exfat", "exfat"),
                              ("ext4", "ext4"), ("ntfs", "unsupported"),
                              (None, "unknown")]:
            self.assertEqual(d.filesystem_info({"fstype": raw})["category"],
                             category)

    def test_encryption_versions(self):
        for version, expected in [("1", 1), ("2", 2), (None, None)]:
            info = d.filesystem_info(dict(fstype="crypto_LUKS", fsver=version))
            self.assertEqual(info["encryption"]["version"], expected)
            self.assertEqual(info["encryption"]["state"], "locked")

    def test_unlocked_capacity(self):
        part = self.data["children"][0]
        part.update(fstype="crypto_LUKS", fsver="2", size=1100,
                    children=[node("/dev/dm-0", "253:0", "crypt",
                                   fstype="ext4", size=1000, fssize=900,
                                   fsused=300, fsavail=550)])
        result = self.inventory(self.system, self.data)
        entry = result[1]["partitions"][0]
        self.assertEqual(entry["capacity_bytes"], 1100)
        encryption = entry["filesystem"]["encryption"]
        self.assertEqual(encryption["state"], "unlocked")
        mapping = encryption["mappings"][0]
        self.assertEqual(mapping["filesystem_type"], "ext4")
        self.assertEqual(mapping["capacity_bytes"], 1000)
        self.assertEqual(mapping["filesystem_space"]["available_bytes"], 550)

    def test_invalid_capacity(self):
        for size in (None, -1, True, "invalid"):
            self.assertIsNone(d.capacity_bytes({"size": size}))
        self.assertEqual(d.capacity_bytes({"size": "100"}), 100)

    def test_invalid_usage(self):
        self.assertEqual(d.filesystem_space({})["status"], "unknown")
        self.assertEqual(d.filesystem_space(
            dict(fssize=100, fsused=90, fsavail=20))["status"], "unknown")

    def test_command_failure(self):
        def fail(*args, **kwargs):
            raise subprocess.CalledProcessError(1, "lsblk")
        with self.assertRaises(d.StorageDiagnosticError):
            d.usb_inventory(fail)


if __name__ == "__main__":
    unittest.main()
