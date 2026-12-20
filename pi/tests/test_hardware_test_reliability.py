"""R2–R7 regression cases. No physical storage or privileged commands."""
import copy
import os
import threading
import time
import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
from unittest.mock import MagicMock, Mock, patch

from easyscreen_pi import hardware_test as hw
from easyscreen_pi import hardware_test_health as health
from easyscreen_pi import migration_plan


def target():
    return SimpleNamespace(partuuid="test-01", serial="test", wwn="", filesystem_uuid="EXFAT",
                           capacity_bytes=1024**3, disk_sequence=3, partition_path="/dev/sda1",
                           filesystem="exfat")


def manager():
    store = Mock()
    store.load.return_value = None
    app = SimpleNamespace(op_lock=threading.RLock(), _not_busy=Mock(), maintenance_pending=False)
    return hw.HardwareTestManager(app, store), store


def journal(text):
    return Mock(side_effect=[SimpleNamespace(returncode=0, stdout="kernel startup"),
                            SimpleNamespace(returncode=0, stdout=text)])


class HealthTests(unittest.TestCase):
    def test_recent_bus_errors_block(self):
        run = journal("usb 1-1.4: device descriptor read/64, error -71\nBuffer I/O error on dev sda1")
        result = health.health_checks(run=run, power=lambda: 0)
        self.assertTrue(health.blocked(result))
        self.assertEqual([r["state"] for r in result], ["ok", "blocked", "blocked"])
        self.assertNotIn("sda1", str(result))

    def test_power_flags_and_quiet_bus(self):
        self.assertTrue(health.blocked(health.health_checks(run=journal(""), power=lambda: 1)))
        result = health.health_checks(run=journal(""), power=lambda: 0x50000)
        self.assertFalse(health.blocked(result))
        self.assertEqual(result[0]["state"], "warning")

    def test_unavailable_diagnostics_block(self):
        run = Mock(return_value=SimpleNamespace(returncode=1, stdout=""))
        self.assertTrue(health.blocked(health.health_checks(run=run, power=lambda: None)))

    def test_recovery_requires_same_spare_and_new_boot(self):
        t = target()
        job = {"status": "failed", "recovery_required": True, "boot_id": "before",
               "target_digest": health.target_digest(t)}
        self.assertFalse(health.recovery_allowed(job, t, "before"))
        self.assertTrue(health.recovery_allowed(job, t, "after"))
        t.serial = "different"
        self.assertFalse(health.recovery_allowed(job, t, "after"))

    def test_previous_image_detection_is_readonly(self):
        with TemporaryDirectory() as directory:
            image = Path(directory) / (health.IMAGE_PREFIX + "old.img")
            image.write_bytes(b"fixture")
            fd = os.open(directory, os.O_RDONLY | os.O_DIRECTORY)
            try:
                self.assertFalse(health.clean_artifacts(fd))
                self.assertEqual(image.read_bytes(), b"fixture")
            finally:
                os.close(fd)


class ManagerTests(unittest.TestCase):
    def test_status_does_not_wait_on_usb_probe(self):
        m, _ = manager()
        entered, release, done = threading.Event(), threading.Event(), threading.Event()
        def inspect():
            entered.set()
            release.wait(3)
            done.set()
        with patch.object(hw, "enabled", return_value=True), patch.object(hw, "missing_tools", return_value=[]), patch.object(m, "_inspect", side_effect=inspect) as probe:
            try:
                self.assertTrue(m.status(local=True)["inspecting"])
                self.assertTrue(entered.wait(1))
                self.assertTrue(m.status(local=True, refresh=True)["inspecting"])
                self.assertEqual(probe.call_count, 1)
            finally:
                release.set()
                self.assertTrue(done.wait(1))

    def test_status_does_not_wait_on_report_write(self):
        m, store = manager()
        m._started = time.monotonic()
        m._active = True
        entered, release = threading.Event(), threading.Event()
        def save(_):
            entered.set()
            release.wait(3)
        store.save.side_effect = save
        worker = threading.Thread(target=m._event, args=("START: " + hw.STAGES[0],))
        worker.start()
        try:
            self.assertTrue(entered.wait(1))
            with patch.object(hw, "enabled", return_value=True):
                self.assertTrue(m.status(local=True)["job"]["running"])
        finally:
            release.set()
            worker.join(1)

    def test_stalled_job_stays_running(self):
        m, _ = manager()
        m._active = True
        m._started = m._stage_started = time.monotonic() - 999
        with patch.object(hw, "enabled", return_value=True), patch.object(hw, "open_target") as opener:
            result = m.status(local=True)
        self.assertTrue(result["job"]["stalled"])
        self.assertTrue(result["job"]["running"])
        self.assertFalse(result["ready"])
        opener.assert_not_called()

    def test_start_reserves_one_worker(self):
        m, _ = manager()
        t = target()
        m._probe = {"ready": True, "confirmation": hw.confirmation(t),
                    "target_digest": health.target_digest(t), "boot_id": "before"}
        m._probe_finished = time.monotonic()
        with patch.object(hw, "enabled", return_value=True), patch.object(hw, "missing_tools", return_value=[]), patch.object(hw.threading, "Thread") as thread:
            self.assertTrue(m.start({"confirmation": hw.confirmation(t)})["started"])
            with self.assertRaises(ValueError):
                m.start({"confirmation": hw.confirmation(t)})
            thread.assert_called_once()

    def work(self, *, complete=True, clean=True, exit_code=0, final_health=None):
        m, store = manager()
        t = target()
        m._started = m._stage_started = time.monotonic()
        m._active = True
        m.job.update(version=1, running=True, status="running", started_at=time.time(),
                     target_digest=health.target_digest(t), boot_id="before")
        process = MagicMock()
        child = process.__enter__.return_value
        child.pid = 1234
        child.stdout = ["PASS: " + label for label in (hw.PASSES if complete else hw.PASSES[:-1])]
        child.wait.return_value = exit_code
        with patch.object(hw, "open_target", return_value=42), patch.object(hw, "inspect_target", return_value=t), patch.object(hw, "boot_id", return_value="before"), patch.object(hw, "health_checks", side_effect=[[], final_health or []]), patch.object(hw, "clean_artifacts", side_effect=[True, clean]), patch.object(hw.subprocess, "Popen", return_value=process), patch.object(hw.os, "close"), patch.object(hw.threading, "Thread"):
            m._work(hw.confirmation(t))
        return m, store

    def test_complete_evidence_required(self):
        m, store = self.work()
        self.assertEqual(m.job["status"], "passed")
        self.assertTrue(m.job["cleanup_verified"])
        self.assertFalse(m.recovery_required)
        self.assertEqual(m.validation_blockers(), [])
        self.assertFalse(m.running)

    def test_incomplete_or_unclean_evidence_blocks_retry(self):
        for options in ({"complete": False}, {"clean": False}, {"exit_code": 1},
                        {"final_health": [{"state": "blocked"}]}):
            with self.subTest(options=options):
                m, _ = self.work(**options)
                self.assertEqual(m.job["status"], "failed")
                self.assertTrue(m.recovery_required)
                self.assertTrue(m.validation_blockers())
                self.assertFalse(m.running)

    def test_production_gate_is_unchanged(self):
        self.assertIs(migration_plan.CONVERSION_ENABLED, False)


if __name__ == "__main__":
    unittest.main()
