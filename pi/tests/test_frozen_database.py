"""Read-only frozen SQLite snapshot regressions using real SQLite journals."""
import os
import sqlite3
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

from easyscreen_pi import backup_prepare as prep


class FrozenSnapshotTests(unittest.TestCase):
    def setUp(self):
        # Independently mounted tmpfs staging; never claim a directory on the
        # source filesystem is independent.
        self.original = tempfile.TemporaryDirectory(dir=Path(__file__).resolve().parent)
        self.scratch = tempfile.TemporaryDirectory(dir="/dev/shm")
        self.addCleanup(self.original.cleanup)
        self.addCleanup(self.scratch.cleanup)
        self.source = Path(self.original.name) / "drives.db"
        self.destination = Path(self.scratch.name) / "snapshot.db"
        if Path(self.original.name).stat().st_dev == Path(self.scratch.name).stat().st_dev:
            self.skipTest("Independent RAM filesystem unavailable")
        actual = os.statvfs
        def frozen(path):
            data = actual(path)
            if Path(path) == self.source:
                return SimpleNamespace(f_flag=data.f_flag | os.ST_RDONLY)
            return data
        self.frozen = frozen

    def test_committed_wal_recovered_without_original_shm_or_changes(self):
        with sqlite3.connect(self.source) as conn:
            conn.execute("PRAGMA journal_mode=WAL")
            conn.execute("PRAGMA wal_autocheckpoint=0")
            conn.execute("CREATE TABLE drives (id INTEGER PRIMARY KEY, label TEXT)")
            conn.execute("INSERT INTO drives(label) VALUES ('committed')")
            conn.commit()
            # Keep the original WAL present while snapshotting. No writes
            # occur during the copy, like a frozen source after an outage.
            conn.execute("BEGIN")
            conn.execute("INSERT INTO drives(label) VALUES ('uncommitted')")
            wal = Path(str(self.source) + "-wal")
            self.assertGreater(wal.stat().st_size, 0)
            paths = list(Path(self.original.name).iterdir())
            original = {path.name: path.read_bytes() for path in paths}
            with patch.object(prep.os, "statvfs", side_effect=self.frozen):
                prep.snapshot_frozen_database(self.source, self.destination)
            self.assertEqual(original, {path.name: path.read_bytes() for path in paths})
            with sqlite3.connect(self.destination) as snapshot:
                self.assertEqual(snapshot.execute("SELECT label FROM drives").fetchall(), [("committed",)])
                self.assertEqual(snapshot.execute("PRAGMA integrity_check").fetchone(), ("ok",))
            conn.rollback()
        self.assertEqual(list(Path(self.scratch.name).glob("frozen-sqlite-*")), [])

    def test_missing_shared_memory_index_is_rebuilt_on_clone(self):
        conn = sqlite3.connect(self.source)
        try:
            conn.execute("PRAGMA journal_mode=WAL")
            conn.execute("PRAGMA wal_autocheckpoint=0")
            conn.execute("CREATE TABLE observations (id INTEGER)")
            conn.execute("INSERT INTO observations VALUES (42)")
            conn.commit()
            # Copy the DB and WAL to a separate directory and omit SHM, as
            # occurs on a cleanly unmounted/read-only exFAT volume.
            other = Path(self.original.name) / "frozen.db"
            other.write_bytes(self.source.read_bytes())
            Path(str(other) + "-wal").write_bytes(Path(str(self.source) + "-wal").read_bytes())
            self.source = other
            with patch.object(prep.os, "statvfs", side_effect=self.frozen):
                prep.snapshot_frozen_database(self.source, self.destination)
            self.assertFalse(Path(str(other) + "-shm").exists())
            with sqlite3.connect(self.destination) as snapshot:
                self.assertEqual(snapshot.execute("SELECT id FROM observations").fetchall(), [(42,)])
        finally:
            conn.close()

    def test_writable_original_is_rejected(self):
        with sqlite3.connect(self.source) as conn:
            conn.execute("CREATE TABLE test (id INTEGER)")
        with self.assertRaisesRegex(prep.BackupPreparationError, "Frozen read-only"):
            prep.snapshot_frozen_database(self.source, self.destination)
        self.assertFalse(self.destination.exists())

    def test_nonregular_sidecar_rejected(self):
        with sqlite3.connect(self.source) as conn:
            conn.execute("CREATE TABLE test (id INTEGER)")
        Path(str(self.source) + "-wal").symlink_to(self.source)
        with patch.object(prep.os, "statvfs", side_effect=self.frozen):
            with self.assertRaisesRegex(prep.BackupPreparationError, "Nonregular"):
                prep.snapshot_frozen_database(self.source, self.destination)
        self.assertFalse(self.destination.exists())


if __name__ == "__main__":
    unittest.main()
