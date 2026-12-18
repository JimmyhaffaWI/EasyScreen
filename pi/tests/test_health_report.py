import unittest
from datetime import datetime, timezone
from easyscreen_pi.health_report import snapshot


class HealthReportTests(unittest.TestCase):
    def test_allowlisted_snapshot(self):
        result = snapshot({"uptime_s": 42, "temperature_c": 45,
                           "serial": "private", "gps": [1, 2]},
                          [{"state": "ok", "why": "private path"},
                           {"state": "down"}, {"state": "off"}],
                          datetime(2026, 12, 17, tzinfo=timezone.utc))
        self.assertEqual(result["day"], "2026-12-17")
        self.assertEqual(result["uptime_s"], 42)
        self.assertEqual(result["equipment_states"],
                         {"ok": 1, "down": 1, "off": 1, "wait": 0})
        self.assertNotIn("private", repr(result))
        self.assertNotIn("gps", result)

    def test_missing_and_invalid_measurements(self):
        result = snapshot({"uptime_s": -1, "temperature_c": float("nan"),
                           "memory": {"MemTotal": True}}, [])
        for key in ("uptime_s", "temperature_c", "memory_total_mb", "usb_free_mb"):
            self.assertIsNone(result[key])
