"""S8 restore and disabled migration regression tests (run with S9)."""
import hashlib
import os
import tempfile
import time
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

from easyscreen_pi.backup_format import make_manifest
from easyscreen_pi.backup_restore import (
    RestoreError, _StageSink, _verify_tree, _rename_no_replace,
)
from easyscreen_pi.migration_identity import MigrationError
from easyscreen_pi import migration_worker


class RestoreRegressionTests(unittest.TestCase):
    def test_stage_private_and_verify_all_payload(self):
        with tempfile.TemporaryDirectory() as folder:
            fd = os.open(folder, os.O_DIRECTORY | os.O_RDONLY)
            try:
                deadline = time.monotonic() + 10
                sink = _StageSink(fd, os.fstat(fd).st_dev, deadline)
                info = SimpleNamespace(mtime=1700000000)
                sink.directory("easyscreen", info)
                with sink.file("easyscreen/drives.db", info) as output:
                    output.write(b"database-fixture")
                sink.finish()
                manifest = make_manifest([
                    {"path": "easyscreen", "kind": "directory"},
                    {"path": "easyscreen/drives.db", "kind": "sqlite_snapshot",
                     "size_bytes": 16, "sha256": hashlib.sha256(b"database-fixture").hexdigest()},
                ])
                _verify_tree(fd, manifest, deadline=deadline)
                self.assertEqual(Path(folder, "easyscreen/drives.db").stat().st_mode & 0o777, 0o600)
                Path(folder, "easyscreen/drives.db").write_bytes(b"modified")
                with self.assertRaises(RestoreError):
                    _verify_tree(fd, manifest, deadline=deadline)
            finally:
                os.close(fd)

    def test_sink_rejects_traversal_and_symlink(self):
        with tempfile.TemporaryDirectory() as folder:
            fd = os.open(folder, os.O_DIRECTORY | os.O_RDONLY)
            try:
                sink = _StageSink(fd, os.fstat(fd).st_dev, time.monotonic() + 10)
                info = SimpleNamespace(mtime=1700000000)
                with self.assertRaises(RestoreError):
                    with sink.file("../outside", info):
                        pass
                os.symlink("/tmp", Path(folder, "link"))
                with self.assertRaises(OSError):
                    with sink.file("link/file", info):
                        pass
            finally:
                os.close(fd)

    def test_publish_never_overwrites(self):
        with tempfile.TemporaryDirectory() as source, tempfile.TemporaryDirectory() as destination:
            Path(source, "entry").write_bytes(b"new")
            Path(destination, "entry").write_bytes(b"old")
            a = os.open(source, os.O_DIRECTORY | os.O_RDONLY)
            b = os.open(destination, os.O_DIRECTORY | os.O_RDONLY)
            try:
                with self.assertRaises(RestoreError):
                    _rename_no_replace(a, "entry", b)
                self.assertEqual(Path(destination, "entry").read_bytes(), b"old")
                self.assertEqual(Path(source, "entry").read_bytes(), b"new")
            finally:
                os.close(a)
                os.close(b)

    def test_worker_gate_before_device_or_enrollment_access(self):
        with patch.object(migration_worker, "EnrollmentStore") as store, patch.object(
                migration_worker, "_offline_lock") as lock:
            with self.assertRaises(MigrationError):
                migration_worker.execute_offline_conversion(
                    None, None, backup_passphrase="", drive_passphrase="", drive_confirmation="")
            with self.assertRaises(MigrationError):
                migration_worker.resume_pending_restore("")
            store.assert_not_called()
            lock.assert_not_called()


if __name__ == "__main__":
    unittest.main()
