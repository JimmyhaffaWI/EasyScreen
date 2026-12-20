"""R1 synthetic reporting tests; never open a Pi storage device."""
import copy
import time
import unittest
from unittest.mock import Mock, patch
from easyscreen_pi import hardware_test as hw


class ReportTests(unittest.TestCase):
    def manager(self, record=None):
        store = Mock()
        store.load.return_value = copy.deepcopy(record)
        manager = hw.HardwareTestManager(None, store)
        return manager, store

    def test_service_restart_keeps_finished_report(self):
        record = {"version": 1, "running": False, "status": "passed", "steps": list(hw.PASSES),
                  "events": []}
        manager, _ = self.manager(record)
        self.assertEqual(manager.job, record)

    def test_interrupted_report_is_not_a_pass(self):
        record = {"version": 1, "running": True, "status": "running", "steps": [hw.PASSES[0]],
                  "events": []}
        manager, store = self.manager(record)
        self.assertEqual(manager.job["status"], "interrupted")
        self.assertFalse(manager.running)
        self.assertEqual(manager.job["steps"], record["steps"])
        store.save.assert_called_once()

    def test_allowlisted_events_and_stage_timing(self):
        manager, store = self.manager()
        manager._started = time.monotonic()
        manager._event("START: " + hw.STAGES[0])
        manager._event("PASS: " + hw.PASSES[0])
        manager._event("FAIL: cryptsetup exit 2")
        manager._event("FAIL: private passphrase text")
        manager._event("PASS: raw confidential output")
        self.assertEqual(len(manager.job["events"]), 3)
        self.assertEqual(manager.job["error"], "cryptsetup exit 2")
        self.assertIn("stage_elapsed_s", manager.job["events"][1])
        self.assertEqual(manager.job["steps"], [hw.PASSES[0]])
        self.assertEqual(store.save.call_count, 3)

    def test_report_failure_blocks_ready(self):
        manager, store = self.manager()
        store.save.side_effect = OSError("private message")
        self.assertFalse(manager._save())
        with patch.object(hw, "enabled", return_value=True), patch.object(hw, "open_target") as target:
            self.assertFalse(manager.status(local=True)["ready"])
            target.assert_not_called()

    def test_no_report_details_for_remote(self):
        manager, _ = self.manager()
        with patch.object(hw, "enabled", return_value=True):
            self.assertNotIn("job", manager.status(local=False))


if __name__ == "__main__":
    unittest.main()
