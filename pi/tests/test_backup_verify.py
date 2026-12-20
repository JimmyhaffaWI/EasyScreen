"""S4 regression cases. Real-age round trip is skipped if age is absent.

No real USB, mount, partition, or formatting operation is involved.
"""
import hashlib
import io
import json
import os
import shutil
import sqlite3
import tarfile
import tempfile
import time
import unittest
from pathlib import Path
from unittest.mock import patch

from easyscreen_pi import backup_verify as verification
from easyscreen_pi.backup_archive import stream_archive
from easyscreen_pi.backup_encrypt import _encrypt_to_fd
from easyscreen_pi.backup_format import make_manifest
from easyscreen_pi.backup_restore import _StageSink, _verify_tree
from easyscreen_pi.backup_verify_archive import BackupVerificationError, verify_archive

_SECRET = "synthetic recovery passphrase only"
_HEADER = b"age-encryption.org/v1\n-> scrypt "
_DB = "easyscreen/drives.db"
_PAYLOAD = b"synthetic map bytes"


def member(archive, name, data=None, kind=None):
    info = tarfile.TarInfo(name)
    if kind is not None:
        info.type = kind
    if data is None:
        archive.addfile(info)
    else:
        info.size = len(data)
        archive.addfile(info, io.BytesIO(data))


def record(path, kind, data=None):
    result = {"path": path, "kind": kind}
    if data is not None:
        result.update(size_bytes=len(data), sha256=hashlib.sha256(data).hexdigest())
    return result


def fixture_archive(database, *, change=None, extras=(), manifest_override=None):
    long_path = "easyscreen/" + "map-" + "é" * 110
    entries = [record("easyscreen", "directory"),
               record(_DB, "sqlite_snapshot", database),
               record(long_path, "file", _PAYLOAD)]
    manifest = make_manifest(entries)
    stream = io.BytesIO()
    with tarfile.open(fileobj=stream, mode="w", format=tarfile.PAX_FORMAT) as archive:
        member(archive, "data/easyscreen", kind=tarfile.DIRTYPE)
        member(archive, "data/" + _DB, database)
        member(archive, "data/" + long_path, _PAYLOAD if change is None else change)
        for name, data, kind in extras:
            member(archive, name, data, kind)
        member(archive, "manifest.json", json.dumps(
            manifest if manifest_override is None else manifest_override).encode())
    return stream.getvalue(), manifest


class ArchiveVerificationTests(unittest.TestCase):
    def verify(self, data, expected=None):
        output = io.BytesIO()
        result = verify_archive(io.BytesIO(data), output, max_bytes=len(data),
                                expected_manifest=expected)
        return result, output.getvalue()

    def test_complete_manifest_with_unicode_pax_path(self):
        data, manifest = fixture_archive(b"database fixture")
        result, snapshot = self.verify(data, manifest)
        self.assertEqual(snapshot, b"database fixture")
        self.assertEqual(result["file_count"], 2)
        self.assertTrue(result["source_manifest_matched"])

    def test_changed_payload(self):
        data, _ = fixture_archive(b"database", change=b"tampered")
        with self.assertRaises(BackupVerificationError):
            self.verify(data)

    def test_truncated_archive(self):
        data, _ = fixture_archive(b"database")
        with self.assertRaises(BackupVerificationError):
            self.verify(data[:-1])

    def test_trailing_data(self):
        data, _ = fixture_archive(b"database")
        with self.assertRaises(BackupVerificationError):
            self.verify(data + b"unexpected")

    def test_duplicate_member(self):
        data, _ = fixture_archive(b"database", extras=(("data/" + _DB, b"other", None),))
        with self.assertRaises(BackupVerificationError):
            self.verify(data)

    def test_path_traversal(self):
        data, _ = fixture_archive(b"database", extras=(("data/../escape", b"x", None),))
        with self.assertRaises(BackupVerificationError):
            self.verify(data)

    def test_symlink_rejected(self):
        data, _ = fixture_archive(b"database", extras=(("data/link", None, tarfile.SYMTYPE),))
        with self.assertRaises(BackupVerificationError):
            self.verify(data)

    def test_live_database_sidecar_rejected(self):
        data, _ = fixture_archive(b"database", extras=(("data/" + _DB + "-wal", b"x", None),))
        with self.assertRaises(BackupVerificationError):
            self.verify(data)

    def test_invalid_manifest(self):
        data, _ = fixture_archive(b"database", manifest_override={"version": 2})
        with self.assertRaises(BackupVerificationError):
            self.verify(data)

    def test_original_manifest_mismatch(self):
        data, _ = fixture_archive(b"database")
        _, other = fixture_archive(b"other")
        with self.assertRaises(BackupVerificationError):
            self.verify(data, other)


class PortableVerificationTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.stage = self.root / "stage"
        self.stage.mkdir(mode=0o700)
        self.db = self.root / "fixture.db"
        with sqlite3.connect(self.db) as db:
            db.executescript("CREATE TABLE events (id INTEGER); INSERT INTO events VALUES (1);"
                             "CREATE TABLE learn (id INTEGER);")
        self.archive, self.manifest = fixture_archive(self.db.read_bytes())
        self.backup = self.root / "fixture.tar.age"
        # The fake transport uses clear synthetic tar bytes, NEVER real data.
        # It exercises the PTY and EOF/error handling but is not cryptography.
        self.backup.write_bytes(_HEADER + self.archive)
        self.cli = self.root / "fake-age"
        self.install_cli()
        dependency = patch.object(verification, "check_age",
                                  return_value={"executable": str(self.cli)})
        dependency.start()
        self.addCleanup(dependency.stop)

    def install_cli(self, exit_code=0):
        self.cli.write_text(
            "#!/usr/bin/python3\n"
            "import os, sys, termios\n"
            "assert sys.argv[1:] == ['--decrypt']\n"
            "with open('/dev/tty', 'r+b', buffering=0) as tty:\n"
            "    assert not termios.tcgetattr(tty.fileno())[3] & termios.ECHO\n"
            "    tty.write(b'Enter passphrase: ')\n"
            "    if tty.readline().rstrip(b'\\n') != " + repr(_SECRET.encode()) + ":\n"
            "        sys.exit(1)\n"
            "data = sys.stdin.buffer.read()\n"
            "sys.stdout.buffer.write(data[" + str(len(_HEADER)) + ":])\n"
            "sys.exit(" + str(exit_code) + ")\n")
        self.cli.chmod(0o700)

    def verify(self, passphrase=_SECRET, expected=None):
        return verification.verify_encrypted_backup(
            self.backup, passphrase, staging_directory=self.stage,
            expected_manifest=expected, timeout=10, prompt_timeout=3)

    def tearDown(self):
        self.assertEqual(list(self.stage.iterdir()), [])

    def test_verified_snapshot_and_digest(self):
        result = self.verify(expected=self.manifest)
        self.assertTrue(result["recovery_verified"])
        self.assertTrue(result["sqlite_integrity_ok"])
        self.assertTrue(result["source_manifest_matched"])
        self.assertFalse(result["format_authorized"])
        self.assertFalse(result["restore_performed"])
        self.assertEqual(result["ciphertext_sha256"],
                         hashlib.sha256(self.backup.read_bytes()).hexdigest())

    def test_restore_stream_authenticates_and_rehashes_complete_tree(self):
        with tempfile.TemporaryDirectory(dir=self.stage) as folder:
            target = os.open(folder, os.O_RDONLY | os.O_DIRECTORY)
            source = os.open(self.backup, os.O_RDONLY)
            try:
                deadline = time.monotonic() + 10
                sink = _StageSink(target, os.fstat(target).st_dev, deadline)
                result = verification._decrypt_archive(
                    source, None, bytearray(_SECRET, "utf-8"), deadline=deadline,
                    prompt_timeout=3, max_bytes=self.backup.stat().st_size,
                    database_relative=_DB, expected_manifest=self.manifest,
                    payload_sink=sink, include_manifest=True)
                sink.finish()
                _verify_tree(target, result["manifest"], deadline=deadline)
                verification._check_sqlite(Path(folder) / _DB, deadline, ("events", "learn"))
                self.assertEqual((Path(folder) / _DB).read_bytes(), self.db.read_bytes())
                self.assertEqual(len(list((Path(folder) / "easyscreen").iterdir())), 2)
            finally:
                os.close(source)
                os.close(target)

    def test_restore_stream_rejects_late_authentication_failure(self):
        self.install_cli(exit_code=1)
        with tempfile.TemporaryDirectory(dir=self.stage) as folder:
            target = os.open(folder, os.O_RDONLY | os.O_DIRECTORY)
            source = os.open(self.backup, os.O_RDONLY)
            try:
                deadline = time.monotonic() + 10
                sink = _StageSink(target, os.fstat(target).st_dev, deadline)
                with self.assertRaises(BackupVerificationError):
                    verification._decrypt_archive(
                        source, None, bytearray(_SECRET, "utf-8"), deadline=deadline,
                        prompt_timeout=3, max_bytes=self.backup.stat().st_size,
                        database_relative=_DB, expected_manifest=self.manifest,
                        payload_sink=sink, include_manifest=True)
            finally:
                os.close(source)
                os.close(target)

    def test_wrong_passphrase(self):
        with self.assertRaises(BackupVerificationError):
            self.verify(passphrase="wrong synthetic passphrase")

    def test_nonzero_exit_after_full_archive(self):
        self.install_cli(exit_code=1)
        with patch.object(verification, "_check_sqlite") as check:
            with self.assertRaises(BackupVerificationError):
                self.verify()
            check.assert_not_called()

    def test_invalid_sqlite_even_with_matching_hash(self):
        archive, manifest = fixture_archive(b"not a SQLite database")
        self.backup.write_bytes(_HEADER + archive)
        with self.assertRaises(BackupVerificationError):
            self.verify(expected=manifest)

    def test_valid_sqlite_without_required_schema(self):
        other = self.root / "other.db"
        with sqlite3.connect(other) as db:
            db.execute("CREATE TABLE unrelated (id INTEGER)")
        archive, manifest = fixture_archive(other.read_bytes())
        self.backup.write_bytes(_HEADER + archive)
        with self.assertRaises(BackupVerificationError):
            self.verify(expected=manifest)

    def test_source_filesystem_staging_rejected(self):
        with self.assertRaises(BackupVerificationError):
            verification.verify_encrypted_backup(
                self.backup, _SECRET, staging_directory=self.stage,
                source_device=self.stage.stat().st_dev, timeout=2)

    def test_symlink_backup_rejected(self):
        link = self.root / "link.tar.age"
        link.symlink_to(self.backup)
        with self.assertRaises(BackupVerificationError):
            verification.verify_encrypted_backup(
                link, _SECRET, staging_directory=self.stage, timeout=2)


@unittest.skipUnless(shutil.which("age"), "real age CLI is not installed")
class RealAgeRoundTripTests(unittest.TestCase):
    def test_actual_writer_to_actual_decryption(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "source"
            source.mkdir()
            (source / "easyscreen").mkdir()
            db = source / _DB
            with sqlite3.connect(db) as connection:
                connection.executescript("CREATE TABLE events (id INTEGER);"
                                         "CREATE TABLE learn (id INTEGER);")
            db_copy = root / "snapshot.db"
            shutil.copyfile(db, db_copy)
            map_file = source / "easyscreen" / "map.pmtiles"
            map_file.write_bytes(_PAYLOAD)
            entries = []
            for path, kind in ((source / "easyscreen", "directory"),
                               (db, "sqlite_snapshot"), (map_file, "file")):
                info = path.stat()
                entries.append({"path": path.relative_to(source).as_posix(),
                                "kind": kind, "size_bytes": info.st_size,
                                "mtime_ns": info.st_mtime_ns, "inode": info.st_ino,
                                "mode": info.st_mode & 0o777})
            inventory = {"entries": entries, "source_device": source.stat().st_dev,
                         "source_inode": source.stat().st_ino}
            backup = root / "real.tar.age"
            stage = root / "stage"
            stage.mkdir(mode=0o700)
            # Test only: use the low-level encryption primitive on fixture
            # files, bypassing physical source/destination independence.
            with backup.open("w+b") as output:
                manifest = _encrypt_to_fd(source, inventory, db_copy, output.fileno(),
                                          bytearray(_SECRET, "utf-8"),
                                          deadline=time.monotonic() + 120, prompt_timeout=15)
            result = verification.verify_encrypted_backup(
                backup, _SECRET, staging_directory=stage, expected_manifest=manifest,
                timeout=120, prompt_timeout=15)
            self.assertTrue(result["recovery_verified"])
            self.assertTrue(result["source_manifest_matched"])
            self.assertNotIn(_PAYLOAD, backup.read_bytes())
            self.assertEqual(list(stage.iterdir()), [])
            # Also exercise actual age decryption through the S8 full-tree sink.
            with tempfile.TemporaryDirectory(dir=stage) as folder:
                target = os.open(folder, os.O_RDONLY | os.O_DIRECTORY)
                ciphertext = os.open(backup, os.O_RDONLY)
                try:
                    deadline = time.monotonic() + 120
                    sink = _StageSink(target, os.fstat(target).st_dev, deadline)
                    restored = verification._decrypt_archive(
                        ciphertext, None, bytearray(_SECRET, "utf-8"),
                        deadline=deadline, prompt_timeout=15, max_bytes=backup.stat().st_size,
                        database_relative=_DB, expected_manifest=manifest,
                        payload_sink=sink, include_manifest=True)
                    sink.finish()
                    _verify_tree(target, restored["manifest"], deadline=deadline)
                    verification._check_sqlite(Path(folder) / _DB, deadline, ("events", "learn"))
                    self.assertEqual((Path(folder) / _DB).read_bytes(), db_copy.read_bytes())
                    self.assertEqual((Path(folder) / "easyscreen/map.pmtiles").read_bytes(), _PAYLOAD)
                finally:
                    os.close(ciphertext)
                    os.close(target)
            with self.assertRaises(BackupVerificationError):
                verification.verify_encrypted_backup(
                    backup, "wrong synthetic recovery passphrase", staging_directory=stage,
                    timeout=120, prompt_timeout=15)
            # Flip the final ciphertext byte: complete tar alone cannot
            # substitute for age's final authentication check.
            with backup.open("r+b") as stream:
                stream.seek(-1, os.SEEK_END)
                last = stream.read(1)
                stream.seek(-1, os.SEEK_END)
                stream.write(bytes([last[0] ^ 1]))
            with self.assertRaises(BackupVerificationError):
                verification.verify_encrypted_backup(
                    backup, _SECRET, staging_directory=stage, timeout=120, prompt_timeout=15)
            self.assertEqual(list(stage.iterdir()), [])


if __name__ == "__main__":
    unittest.main()

