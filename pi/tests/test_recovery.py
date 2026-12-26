"""Settings copy, drive reconnect and backup-file paths; simulated devices only."""
import contextlib
import json
import os
import sqlite3
import tempfile
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import patch

from easyscreen_pi import backup_prepare, recovery, settings_copy
from easyscreen_pi.migration_identity import MigrationError
from easyscreen_pi.secure_enrollment import SecureStorageError

import test_usb_setup as fixtures
from test_usb_setup import OLD, TARGET


def result(code=0, out=""):
    return SimpleNamespace(returncode=code, stdout=out, stderr="")


class Cfg:
    def __init__(self, folder, state=None):
        self.folder, self.state, self.saved = folder, state or {}, None

    def load_state(self):
        return dict(self.state)

    def save_state(self, state):
        self.saved = state

    def data_dir(self):
        return str(self.folder)


class Persist:
    def write(self, path, data, mode=0o644):
        Path(path).write_bytes(data.encode() if isinstance(data, str) else data)


class SettingsCopyTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.usb, self.sd = self.root / "usb", self.root / "sd"
        self.usb.mkdir()
        self.sd.mkdir()
        self.conf = self.sd / "pi.conf"
        self.conf.write_text("[area]\nstate = WI\ncounties = Dane\n[web]\npassword = OLDHASH\nport = 80\n")
        (self.sd / "rides.json").write_text('["a"]')
        (self.usb / "WI.pmtiles").write_text("map")
        self.cfg = Cfg(self.sd, {"display": "AA:BB", "kept": 1})
        self.commands = []
        card = patch.object(settings_copy, "_card", return_value="card-1")
        self.card = card.start()
        self.addCleanup(card.stop)

    def nmcli(self, args, **kwargs):
        self.commands.append(args)
        if args[1:4] == ["-s", "-g", "TYPE,UUID"]:
            return result(out="802-11-wireless:u1\nloopback:u2\n")
        if args[3] == "802-11-wireless.ssid":
            return result(out="Phone")
        if args[3] == "802-11-wireless-security.psk":
            return result(out="hotspotpass")
        return result()

    def save(self, encrypted=True):
        return settings_copy.save(self.cfg, str(self.conf), str(self.usb), encrypted=encrypted, run=self.nmcli)

    def test_copy_excludes_password_pairing_and_writes_only_on_change(self):
        self.assertTrue(self.save())
        data = settings_copy.load(str(self.usb))
        self.assertNotIn("OLDHASH", json.dumps(data))
        self.assertNotIn("AA:BB", json.dumps(data))
        self.assertEqual(data["wifi"], [{"ssid": "Phone", "password": "hotspotpass"}])
        self.assertEqual(data["maps"], ["WI"])
        self.assertFalse(self.save())

    def test_unencrypted_drive_gets_no_wifi_password(self):
        self.save(encrypted=False)
        self.assertNotIn("hotspotpass", (self.usb / settings_copy.NAME).read_text())

    def test_another_cards_copy_is_kept_aside(self):
        self.save()
        self.card.return_value = "card-2"
        self.conf.write_text("[area]\nstate = IL\n")
        self.save()
        previous = json.loads((self.usb / settings_copy.PREVIOUS).read_text())
        self.assertEqual(previous["conf"]["area"]["state"], "WI")

    def test_restore_keeps_the_new_cards_password(self):
        self.save()
        self.conf.write_text("[web]\npassword = NEWHASH\n")
        (self.sd / "rides.json").unlink()
        self.commands.clear()

        def empty(args, **kwargs):
            self.commands.append(args)
            return result()
        done = settings_copy.restore(Cfg(self.sd), str(self.conf), str(self.usb), Persist(), run=empty)
        text = self.conf.read_text()
        self.assertIn("NEWHASH", text)
        self.assertIn("counties = Dane", text)
        self.assertEqual((self.sd / "rides.json").read_text(), '["a"]')
        self.assertIn("1 Wi-Fi network(s)", done)


class DriveChoiceTests(unittest.TestCase):
    def disk(self, kind="crypto_luks", system=False):
        return {"system_disk": system, "partitions": [
            {"filesystem": {"type": kind, "encryption": {"version": 2}}}]}

    def test_only_one_encrypted_usb_drive_is_accepted(self):
        self.assertTrue(recovery.encrypted_drive([self.disk(), self.disk("ext4", True)]))
        for inventory in ([], [self.disk("exfat")], [self.disk(), self.disk()], [self.disk(system=None)]):
            with self.assertRaises(MigrationError):
                recovery.encrypted_drive(inventory)


class AdoptTests(unittest.TestCase):
    setUp = fixtures.SwitchTests.setUp
    seed_old = fixtures.SwitchTests.seed_old

    def test_adopt_records_an_active_drive_on_a_fresh_card(self):
        self.store.adopt(OLD)
        self.assertEqual(self.store.load(), OLD)

    def test_adopt_refuses_over_a_pending_setup(self):
        self.seed_old()
        self.store.begin_new(TARGET)
        with self.assertRaises(SecureStorageError):
            self.store.adopt(OLD)


class BackupContentTests(unittest.TestCase):
    def test_download_leaves_out_maps_and_transfer_files(self):
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            for name in ("easyscreen/drives.db", "easyscreen/WI.pmtiles", "easyscreen/places-WI.json",
                         ".easyscreen-transfer/old.tar.age", "easyscreen-before-restore/drives.db"):
                (root / name).parent.mkdir(exist_ok=True)
                (root / name).write_text("x")
            with patch.object(backup_prepare.os.path, "ismount", lambda p: str(p) == str(root)):
                names = {e["path"] for e in backup_prepare.backup_inventory(root, skip_maps=True)["entries"]}
                every = {e["path"] for e in backup_prepare.backup_inventory(root)["entries"]}
        self.assertEqual(names, {"easyscreen", "easyscreen/drives.db"})
        self.assertIn("easyscreen/WI.pmtiles", every)

    def test_wanted_maps_clears_when_downloaded(self):
        with tempfile.TemporaryDirectory() as temp:
            recovery._write_wanted(temp, ["WI"])
            self.assertEqual(recovery.wanted_maps(temp), ["WI"])
            Path(temp, "WI.pmtiles").write_text("map")
            self.assertEqual(recovery.wanted_maps(temp), [])
            self.assertFalse(Path(temp, recovery.WANTED).exists())


if __name__ == "__main__":
    unittest.main()


class RoundTripTests(unittest.TestCase):
    """Real age: build a download-style backup, then restore it over newer data."""

    def test_backup_file_restores_and_keeps_previous_data(self):
        from easyscreen_pi.backup_crypto import check_age
        from easyscreen_pi.backup_encrypt import create_encrypted_backup
        try:
            check_age()
        except Exception:
            self.skipTest("age is not installed")
        secret = "synthetic backup passphrase"
        with tempfile.TemporaryDirectory() as temp:
            root = Path(temp)
            data = root / "easyscreen"
            data.mkdir()

            def database(note):
                with contextlib.closing(sqlite3.connect(data / "drives.db")) as db:
                    db.executescript("CREATE TABLE IF NOT EXISTS events(n TEXT);"
                                     "CREATE TABLE IF NOT EXISTS learn(n TEXT); DELETE FROM events;")
                    db.execute("INSERT INTO events VALUES (?)", (note,))
                    db.commit()

            def note(folder):
                with contextlib.closing(sqlite3.connect(folder / "drives.db")) as db:
                    return db.execute("SELECT n FROM events").fetchone()[0]

            database("backed up")
            directory = recovery.transfer_path(temp)
            with patch.object(backup_prepare.os.path, "ismount", lambda p: str(p) == temp):
                inventory = backup_prepare.backup_inventory(root, skip_maps=True)
            snapshot = directory / "snapshot.db"
            snapshot.write_bytes((data / "drives.db").read_bytes())
            create_encrypted_backup(root, inventory, snapshot, directory / "a.tar.age", secret, secret,
                                    same_device=True)
            snapshot.unlink()
            (directory / "a.tar.age").rename(directory / recovery.UPLOAD)
            database("newer")
            (data / "WI.pmtiles").write_text("map")
            with self.assertRaises(Exception):
                recovery.import_archive(temp, "the wrong backup passphrase")
            self.assertEqual(note(data), "newer")
            recovery.import_archive(temp, secret)
            self.assertEqual(note(data), "backed up")
            self.assertEqual(note(root / recovery.REPLACED), "newer")
            self.assertEqual((data / "WI.pmtiles").read_text(), "map")
            self.assertEqual(os.listdir(directory), [])


class ReconnectTests(unittest.TestCase):
    def run_reconnect(self, unlocks):
        commands, adopted = [], []

        def run(args, **kwargs):
            commands.append(args[1])
            return result(0 if unlocks or args[1] != "open" else 2)

        disk = {"serial": "s1", "wwn": ""}
        part = {"partuuid": "abc-01", "uuid": OLD.luks_uuid, "path": "/dev/sda1", "filesystem": {
            "type": "crypto_luks", "encryption": {"mappings": [{"filesystem_type": "ext4",
                                                                "uuid": OLD.filesystem_uuid}]}}}
        from easyscreen_pi import migration_worker as worker
        from easyscreen_pi import usb_setup
        store = SimpleNamespace(load=lambda: None, adopt=adopted.append)
        with contextlib.ExitStack() as stack:
            for target, name, value in (
                    (worker, "require_service_stopped", lambda: None),
                    (worker, "_offline_lock", contextlib.nullcontext),
                    (worker, "_settle", lambda **k: None), (worker, "_mount_pending", lambda *a, **k: None),
                    (worker, "_close_pending", lambda *a: commands.append("release")),
                    (usb_setup, "unmount_data", lambda: None),
                    (recovery, "EnrollmentStore", lambda: store),
                    (recovery, "encrypted_drive", lambda: (disk, part)),
                    (recovery, "_crypt", lambda: "cryptsetup"),
                    (recovery, "_raw_volume", lambda e: (None, [])),
                    (recovery, "_validated_mapping", lambda *a: "session"),
                    (recovery, "EncryptedStorage", lambda: SimpleNamespace(_check_journal=lambda m: None)),
                    (recovery.os, "lstat", lambda p: SimpleNamespace(st_mode=0o100644)),
                    (recovery.os.path, "lexists", lambda p: False)):
                stack.enter_context(patch.object(target, name, value))
            try:
                recovery.reconnect({"recovery": "synthetic drive passphrase"}, lambda s: None, "conf", run=run)
            except MigrationError as exc:
                return commands, adopted, str(exc)
        return commands, adopted, ""

    def test_reconnect_adds_a_key_and_never_formats(self):
        commands, adopted, error = self.run_reconnect(True)
        self.assertEqual(error, "")
        self.assertEqual(commands, ["open", "luksAddKey", "open", "release"])
        self.assertEqual((adopted[0].state, adopted[0].filesystem_uuid), ("active", OLD.filesystem_uuid))

    def test_wrong_passphrase_changes_nothing(self):
        commands, adopted, error = self.run_reconnect(False)
        self.assertIn("did not unlock", error)
        self.assertEqual((commands, adopted), (["open"], []))


class TransferRouteTests(unittest.TestCase):
    def test_plain_http_is_refused_before_anything_is_read(self):
        from easyscreen_pi.web import Handler
        handler = object.__new__(Handler)
        handler.client_address = ("127.0.0.1", 1)
        handler.headers = {"Host": "127.0.0.1", "Content-Type": "application/json"}
        handler.app = SimpleNamespace()
        sent = []
        handler._send = lambda *a: sent.append(a[0])
        handler.rfile = None
        handler._transfer_post("/api/transfer/upload")
        self.assertEqual(sent, [403])
