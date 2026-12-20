"""Installer backup routing and safety regressions; simulated devices only."""
import io
import json
import tempfile
import threading
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import Mock, patch

from easyscreen_pi import backup_jobs as jobs
from easyscreen_pi.storage import Storage, BACKUP_MOUNT
from easyscreen_pi.web import Handler


class BackupTransportTests(unittest.TestCase):
    def handler(self, peer="127.0.0.1", host="127.0.0.1:8080",
                origin="http://127.0.0.1:8080"):
        handler = object.__new__(Handler)
        handler.client_address = (peer, 1234)
        handler.headers = {"Host": host, "Origin": origin,
                           "Content-Type": "application/json"}
        handler.app = SimpleNamespace(backups=Mock())
        handler._send = Mock()
        return handler

    def test_local_forwarded_browser(self):
        self.assertTrue(self.handler()._backup_local(post=True))

    def test_lan_cannot_spoof_local_host(self):
        self.assertFalse(self.handler(peer="192.168.1.40")._backup_local(post=True))

    def test_host_and_origin_must_match(self):
        self.assertFalse(self.handler(host="easyscreen-pi.local")._backup_local(post=True))
        self.assertFalse(self.handler(origin="https://other.example")._backup_local(post=True))

    def test_forwarded_headers_not_trusted(self):
        handler = self.handler()
        handler.headers["X-Forwarded-Proto"] = "https"
        self.assertFalse(handler._backup_local(post=True))

    def test_cross_site_request_rejected(self):
        handler = self.handler()
        handler.headers["Sec-Fetch-Site"] = "cross-site"
        self.assertFalse(handler._backup_local(post=True))

    def test_remote_passphrase_request_not_read(self):
        handler = self.handler(peer="192.168.1.40")
        handler.rfile = Mock()
        handler._backup_post("/api/backups/create")
        handler.rfile.read.assert_not_called()
        handler.app.backups.start.assert_not_called()
        self.assertEqual(handler._send.call_args.args[0], 403)

    def test_local_creation_dispatch(self):
        handler = self.handler()
        form = {"passphrase": "synthetic password here", "confirmation": "synthetic password here"}
        data = json.dumps(form).encode()
        handler.headers["Content-Length"] = str(len(data))
        handler.rfile = io.BytesIO(data)
        handler._backup_post("/api/backups/create")
        handler.app.backups.start.assert_called_once_with("create", form)
        self.assertEqual(handler._send.call_args.args[0], 202)

    def test_unauthenticated_backup_endpoint(self):
        handler = self.handler()
        handler.path = "/api/backups"
        handler._session = lambda: False
        handler._get()
        handler.app.backups.status.assert_not_called()
        self.assertEqual(handler._send.call_args.args[0], 401)

    def test_remote_download_rejected(self):
        handler = self.handler(peer="192.168.1.40")
        handler._backup_download("anything")
        handler.app.backups.download.assert_not_called()
        self.assertEqual(handler._send.call_args.args[0], 403)

    def test_oversize_passphrase_request(self):
        handler = self.handler()
        handler.headers["Content-Length"] = "9000"
        handler.rfile = Mock()
        handler._backup_post("/api/backups/create")
        handler.rfile.read.assert_not_called()
        handler.app.backups.start.assert_not_called()


class JobSafetyTests(unittest.TestCase):
    def setUp(self):
        self.app = SimpleNamespace(op_lock=threading.RLock(), _not_busy=Mock(),
                                   maintenance_pending=False)
        self.manager = jobs.BackupManager(self.app)

    def test_remote_status_does_not_inspect_storage(self):
        with patch.object(jobs, "_backup_volume") as volume:
            result = self.manager.status(secure=False)
        volume.assert_not_called()
        self.assertFalse(result["ready"])
        self.assertEqual(result["backups"], [])
        self.assertFalse(result["format_authorized"])

    def test_job_conflict(self):
        self.app._not_busy.side_effect = ValueError("maintenance running")
        with patch.object(jobs.threading, "Thread") as thread:
            with self.assertRaises(ValueError):
                self.manager.start("create", {"passphrase": "synthetic passphrase here",
                                              "confirmation": "synthetic passphrase here"})
        thread.assert_not_called()

    def test_pending_restart_rejected(self):
        self.app.maintenance_pending = True
        with patch.object(jobs.threading, "Thread") as thread:
            with self.assertRaises(jobs.BackupJobError):
                self.manager.start("create", {"passphrase": "synthetic passphrase here",
                                              "confirmation": "synthetic passphrase here"})
        thread.assert_not_called()

    def test_mismatched_passphrases(self):
        with patch.object(jobs.threading, "Thread") as thread:
            with self.assertRaises(ValueError):
                self.manager.start("create", {"passphrase": "synthetic passphrase here",
                                              "confirmation": "different passphrase here"})
        thread.assert_not_called()

    def test_filename_validation(self):
        good = "easyscreen-20261220T123456Z-0123456789abcdef.tar.age"
        self.assertEqual(jobs._name(good), good)
        for name in ("../" + good, "/tmp/" + good, "other.tar.age", good + ".partial"):
            with self.assertRaises(jobs.BackupJobError):
                jobs._name(name)

    def test_source_inventory_ignores_only_sqlite_changes(self):
        first = {"source_device": 1, "source_inode": 2, "entries": [
            {"path": "db", "kind": "sqlite_snapshot", "size_bytes": 1},
            {"path": "db-wal", "kind": "sqlite_sidecar", "size_bytes": 1},
            {"path": "map", "kind": "file", "size_bytes": 100}]}
        second = dict(first, entries=[dict(e) for e in first["entries"]])
        second["entries"][0]["size_bytes"] = 2
        self.assertEqual(jobs._stable_inventory(first), jobs._stable_inventory(second))
        second["entries"][2]["size_bytes"] = 101
        self.assertNotEqual(jobs._stable_inventory(first), jobs._stable_inventory(second))

    def test_system_destination_rejected(self):
        device = {"major_minor": "8:0", "uuid": "test", "system_disk": True,
                  "filesystem": {"type": "ext4"}, "partitions": []}
        with self.assertRaises(jobs.BackupJobError):
            jobs._find_usb([device], "8:0")

    def test_encrypted_mapping_identity(self):
        device = {"major_minor": "8:0", "uuid": "luks-uuid", "system_disk": False,
                  "filesystem": {"type": "crypto_luks", "encryption": {"mappings": [
                      {"major_minor": "253:0", "filesystem_type": "ext4"}]}}, "partitions": []}
        self.assertEqual(jobs._find_usb([device], "253:0"), ("8:0", "luks-uuid", "ext4", True))

    def test_dedicated_backup_mount_not_selected_as_data(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            called = Mock()
            storage = Storage(run=called, partitions=lambda: ["/dev/sda1", "/dev/sdb1"],
                              mounted=lambda dev: BACKUP_MOUNT if dev == "/dev/sda1" else str(root),
                              mount_dir=str(root), identity=lambda dev: dev)
            self.assertEqual(storage.find(), str(root / "easyscreen"))
            self.assertEqual(storage.dev, "/dev/sdb1")
            called.assert_not_called()


if __name__ == "__main__":
    unittest.main()
