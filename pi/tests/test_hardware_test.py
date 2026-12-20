"""Development test controls: no physical device is accessed."""
import unittest
from types import SimpleNamespace
from unittest.mock import patch
from easyscreen_pi import hardware_test as hw
from easyscreen_pi.web import Handler

class HardwareModeTests(unittest.TestCase):
    def test_missing_fixture_disabled(self):
        with patch.object(hw, "FIXTURE", hw.Path("/nonexistent-test-build")):
            manager = hw.HardwareTestManager(None)
            self.assertEqual(manager.status(local=True), {"enabled": False})
            with self.assertRaises(ValueError):
                manager.start({"confirmation": "TEST IMAGE"})
    def test_remote_ready_never_exposes_device_or_confirmation(self):
        with patch.object(hw, "enabled", return_value=True), patch.object(hw, "open_target") as target:
            manager = hw.HardwareTestManager(None)
            status = manager.status(local=False)
            self.assertFalse(status["ready"])
            self.assertNotIn("device", status)
            target.assert_not_called()
    def test_confirmation_binds_partition_and_incarnation(self):
        target = SimpleNamespace(partuuid="sample-partuuid", disk_sequence=123)
        self.assertEqual(hw.confirmation(target), "TEST IMAGE sample-partuuid 123")
        target.disk_sequence = 124
        self.assertNotEqual(hw.confirmation(target), "TEST IMAGE sample-partuuid 123")
    def test_production_conversion_gate_prevents_test_build_enable(self):
        with patch.object(hw, "CONVERSION_ENABLED", True):
            self.assertFalse(hw.enabled())

    def test_missing_tool_stops_before_device_inspection(self):
        manager = hw.HardwareTestManager(None)
        with patch.object(hw, "enabled", return_value=True), patch.object(hw, "missing_tools", return_value=["age"]), patch.object(hw, "open_target") as target:
            result = manager.status(local=True)
            self.assertFalse(result["ready"])
            self.assertEqual(result["missing_tools"], ["age"])
            with self.assertRaises(ValueError):
                manager.start({"confirmation": "TEST IMAGE"})
            target.assert_not_called()

if __name__ == "__main__":
    unittest.main()
