"""R8: synthetic command/recovery cases, no physical devices used."""
import contextlib
import io
import os
import subprocess
import tempfile
import time
import unittest
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import Mock, patch

from easyscreen_pi import hardware_test as hw, hardware_test_fixture as fixture
from easyscreen_pi import hardware_test_health as health, updater
from test_hardware_test_reliability import manager, target


class FixtureTests(unittest.TestCase):
    def test_wrong_key_requires_actual_rejection(self):
        for code, stderr, accepted in ((2, b"No key available with this passphrase.", True),
                                        (2, b"Device not found", False), (1, b"other", False),
                                        (0, b"", False)):
            with self.subTest(code=code, stderr=stderr), patch.object(
                    fixture.subprocess, "run", return_value=subprocess.CompletedProcess([], code, b"", stderr)):
                if accepted:
                    fixture.command("cryptsetup", "open", expected="failure")
                else:
                    with self.assertRaises(RuntimeError):
                        fixture.command("cryptsetup", "open", expected="failure")

    def test_error_is_sanitized(self):
        buf = io.StringIO()
        with patch.object(fixture.subprocess, "run", return_value=subprocess.CompletedProcess(
                [], 2, b"", b"Device busy: PRIVATE-PATH")), contextlib.redirect_stdout(buf):
            with self.assertRaises(RuntimeError):
                fixture.command("cryptsetup", "close", "SECRET")
        self.assertEqual(buf.getvalue(), "FAIL: cryptsetup exit 2 (device busy)\n")
        self.assertTrue(hw.FAILURE.fullmatch(buf.getvalue().strip()[6:]))

    def test_lifetime_fd_released_once(self):
        with tempfile.TemporaryDirectory() as directory:
            loop = fixture.DisposableLoop(Path(directory))
            loop.raw = SimpleNamespace(device="7:0")
            loop.device = "/dev/loop0"
            with patch.object(loop, "check_loop"), patch.object(fixture.os, "open", return_value=42), \
                 patch.object(fixture.os, "fstat", return_value=SimpleNamespace(st_rdev=os.makedev(7, 0))), \
                 patch.object(fixture.os, "close") as close:
                loop.hold_loop()
                self.assertEqual(loop.hold_fd, 42)
                close.assert_not_called()
                loop.release_loop()
                loop.release_loop()
                close.assert_called_once_with(42)


class RecoveryTests(unittest.TestCase):
    def test_only_generated_names_exposed(self):
        with tempfile.TemporaryDirectory() as directory:
            image = health.IMAGE_PREFIX + "a"*32 + ".img"
            for name in (image, health.IMAGE_PREFIX + "private.txt", "user.db"):
                (Path(directory) / name).touch()
            fd = os.open(directory, os.O_RDONLY | os.O_DIRECTORY)
            try:
                self.assertEqual(health.fixture_image_names(fd), [image])
                self.assertFalse(health.clean_artifacts(fd, ignore_image=image))
            finally:
                os.close(fd)

    def test_report_bound_recovery_and_rejections(self):
        for case in ("correct", "legacy", "same_boot", "changed_file", "other_artifacts"):
            with self.subTest(case=case), tempfile.TemporaryDirectory() as directory:
                m, _ = manager()
                t = target()
                name = health.IMAGE_PREFIX + "b"*32 + ".img"
                path = Path(directory) / name
                with path.open("wb") as f:
                    f.truncate(hw.IMAGE_SIZE)
                info = path.stat()
                m.job.update(status="failed", recovery_required=True, boot_id="before",
                             target_digest=health.target_digest(t))
                if case != "legacy":
                    m.job["image_name"] = name
                current_boot = "before" if case == "same_boot" else "after"
                probe = {"recovery_confirmation": "REMOVE TEST IMAGE " + name,
                         "target_digest": health.target_digest(t), "boot_id": current_boot,
                         "image_identity": (info.st_dev, info.st_ino, info.st_size,
                                            info.st_mtime_ns + (1 if case == "changed_file" else 0))}
                fd = os.open(directory, os.O_RDONLY | os.O_DIRECTORY)
                with patch.object(hw, "open_target", return_value=fd), \
                     patch.object(hw, "inspect_target", return_value=t), \
                     patch.object(hw, "boot_id", return_value=current_boot), \
                     patch.object(hw, "health_checks", return_value=[]), \
                     patch.object(hw, "clean_artifacts", return_value=case != "other_artifacts"):
                    m._recover_image(probe)
                self.assertEqual(path.exists(), case != "correct")
                self.assertEqual(m.job.get("recovery_verified", False), case == "correct")


class DependenciesTests(unittest.TestCase):
    def test_overlay_never_invokes_apt(self):
        u = updater.Updater(None, SimpleNamespace(active=True))
        with patch.object(hw, "missing_tools", return_value=["age"]), patch.object(updater.subprocess, "run") as run:
            self.assertIn("overlay", u.storage_dependency_notice())
            run.assert_not_called()

    def test_writable_system_installs_missing_tools(self):
        u = updater.Updater(None, SimpleNamespace(active=False))
        with patch.object(hw, "missing_tools", side_effect=[["age"], []]), \
             patch("easyscreen_pi.storage_diagnostics.system_mounts", return_value=[
                 {"target": "/", "filesystem": "ext4", "mount_options": "rw,relatime"}]), \
             patch.object(updater.os, "geteuid", return_value=0), patch.object(updater.subprocess, "run") as run:
            self.assertIn("installed persistently", u.storage_dependency_notice())
            self.assertEqual(run.call_count, 2)
