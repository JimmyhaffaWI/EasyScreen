"""Regression cases for portable backup creation.

The fake CLI exercises the actual private PTY and pipe transport but does
not encrypt anything. A separate real-age recovery test is required before
these primitives may be enabled in the installer.
"""
import os
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from easyscreen_pi import backup_encrypt as encryption
from easyscreen_pi.backup_crypto import BackupEncryptionError

_SECRET = "synthetic-test-only passphrase 123"
_PAYLOAD = b"fixture archive content"
_FAKE_CLI = r'''#!/usr/bin/python3
import os
import sys
import termios
import time

secret = b"synthetic-test-only passphrase 123"
assert sys.argv[1:] == ["--encrypt", "--passphrase"]
assert all(secret not in os.fsencode(value) for value in os.environ.values())
with open("/dev/tty", "r+b", buffering=0) as tty:
    assert not termios.tcgetattr(tty.fileno())[3] & termios.ECHO
    tty.write(b"Enter passphrase (leave empty to autogenerate a secure one): ")
    assert tty.readline().rstrip(b"\n") == secret
    tty.write(b"\nConfirm passphrase: ")
    assert tty.readline().rstrip(b"\n") == secret
    tty.write(b"\n")
assert sys.stdin.buffer.read() == b"fixture archive content"
sys.stdout.buffer.write(b"age-encryption.org/v1\n-> scrypt fixture\n")
'''


class EncryptedBackupTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.destination = self.root / "fixture.tar.age"
        self.cli = self.root / "fake-age"
        self.inventory = {"source_device": self.root.stat().st_dev + 1}
        self.install_cli(_FAKE_CLI)
        dependency = patch.object(encryption, "check_age",
                                  return_value={"executable": str(self.cli)})
        dependency.start()
        self.addCleanup(dependency.stop)
        writer = patch.object(encryption, "stream_archive", side_effect=self.write_archive)
        self.writer = writer.start()
        self.addCleanup(writer.stop)

    def install_cli(self, script):
        self.cli.write_text(script)
        self.cli.chmod(0o700)

    @staticmethod
    def write_archive(root, inventory, snapshot, sink):
        return {"bytes": sink.write(_PAYLOAD)}

    def create(self, **kwargs):
        return encryption.create_encrypted_backup(
            "/unused-source", self.inventory, "/unused-snapshot",
            self.destination, kwargs.pop("passphrase", _SECRET),
            kwargs.pop("confirmation", _SECRET), timeout=5,
            prompt_timeout=kwargs.pop("prompt_timeout", 2), **kwargs)

    def assert_no_output(self):
        self.assertFalse(self.destination.exists())
        self.assertEqual(list(self.root.glob("*.partial")), [])

    def test_private_pty_and_streaming(self):
        result = self.create()
        self.assertTrue(result["encrypted"])
        self.assertFalse(result["recovery_verified"])
        self.assertEqual(result["manifest"], {"bytes": len(_PAYLOAD)})
        self.assertEqual(self.destination.stat().st_mode & 0o777, 0o600)
        self.assertNotIn(_PAYLOAD, self.destination.read_bytes())
        self.assertNotIn(_SECRET.encode(), self.destination.read_bytes())
        self.assertEqual(list(self.root.glob("*.partial")), [])

    def test_wrong_confirmation_no_process(self):
        with self.assertRaises(ValueError):
            self.create(confirmation="different synthetic passphrase")
        self.writer.assert_not_called()
        self.assert_no_output()

    def test_reject_terminal_control_characters(self):
        with self.assertRaises(ValueError):
            self.create(passphrase=_SECRET + "\x03", confirmation=_SECRET + "\x03")
        self.assert_no_output()

    def test_reused_unlock_passphrase(self):
        with self.assertRaises(ValueError):
            self.create(unlock_passphrase=_SECRET)
        self.assert_no_output()

    def test_unexpected_prompt(self):
        self.install_cli(_FAKE_CLI.replace("Enter passphrase (leave empty to autogenerate a secure one):", "Unknown prompt:"))
        with self.assertRaises(BackupEncryptionError):
            self.create()
        self.assert_no_output()

    def test_real_age_confirmation_line_erase(self):
        # age 1.1.1 clears its previous prompt with these exact ANSI bytes.
        self.install_cli(_FAKE_CLI.replace(
            r'tty.write(b"\nConfirm passphrase: ")',
            r'tty.write(b"\r\n\x1b[F\x1b[KConfirm passphrase: ")'))
        self.assertTrue(self.create()["encrypted"])

    def test_fragmented_confirmation_line_erase(self):
        self.install_cli(_FAKE_CLI.replace(
            r'tty.write(b"\nConfirm passphrase: ")',
            'tty.write(b"\\r\\n\\x1b[")\n'
            '    time.sleep(0.03)\n'
            '    tty.write(b"F\\x1b")\n'
            '    time.sleep(0.03)\n'
            '    tty.write(b"[KConfirm passphrase: ")'))
        self.assertTrue(self.create()["encrypted"])

    def test_unknown_confirmation_escape_rejected(self):
        self.install_cli(_FAKE_CLI.replace(
            r'tty.write(b"\nConfirm passphrase: ")',
            r'tty.write(b"\n\x1b[2JConfirm passphrase: ")'))
        with self.assertRaises(BackupEncryptionError):
            self.create()
        self.writer.assert_not_called()
        self.assert_no_output()

    def test_unexpected_decoration_before_first_prompt_rejected(self):
        self.install_cli(_FAKE_CLI.replace(
            'tty.write(b"Enter passphrase',
            r'tty.write(b"\x1b[F\x1b[KEnter passphrase'))
        with self.assertRaises(BackupEncryptionError):
            self.create()
        self.writer.assert_not_called()
        self.assert_no_output()

    def test_prompt_timeout(self):
        self.install_cli("#!/usr/bin/python3\nimport time\ntime.sleep(30)\n")
        with self.assertRaises(BackupEncryptionError):
            self.create(prompt_timeout=0.1)
        self.assert_no_output()

    def test_nonzero_age_exit(self):
        self.install_cli(_FAKE_CLI + "\nsys.exit(1)\n")
        with self.assertRaises(BackupEncryptionError):
            self.create()
        self.assert_no_output()

    def test_bad_header(self):
        self.install_cli(_FAKE_CLI.replace("age-encryption.org/v1", "not-age"))
        with self.assertRaises(BackupEncryptionError):
            self.create()
        self.assert_no_output()

    def test_archive_error_removes_partial(self):
        self.writer.side_effect = RuntimeError("sensitive source path")
        with self.assertRaisesRegex(BackupEncryptionError, "^Encrypted backup creation failed$"):
            self.create()
        self.assert_no_output()

    def test_destination_already_exists(self):
        self.destination.write_bytes(b"existing backup")
        with self.assertRaises(BackupEncryptionError):
            self.create()
        self.assertEqual(self.destination.read_bytes(), b"existing backup")
        self.writer.assert_not_called()

    def test_same_filesystem_rejected(self):
        self.inventory["source_device"] = self.root.stat().st_dev
        with self.assertRaises(BackupEncryptionError):
            self.create()
        self.assert_no_output()
        self.writer.assert_not_called()

    def test_publication_failure_removes_partial(self):
        with patch.object(os, "link", side_effect=OSError("not supported")):
            with self.assertRaises(BackupEncryptionError):
                self.create()
        self.assert_no_output()


if __name__ == "__main__":
    unittest.main()
