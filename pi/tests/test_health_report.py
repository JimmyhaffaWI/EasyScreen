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

    def test_malformed_snapshot_inputs_are_not_reported_as_measurements(self):
        result = snapshot({"uptime_s": 10**1000, "temperature_c": float("inf"),
                           "memory": [1, 2], "usb_disk": "unavailable"},
                          [None, {"state": []}, {"state": "ok"}, {"state": "other"}])
        for key in ("uptime_s", "temperature_c", "memory_total_mb", "usb_free_mb"):
            self.assertIsNone(result[key])
        self.assertEqual(result["equipment_states"], {"ok": 1, "down": 0, "off": 0, "wait": 0})
        self.assertIsNone(snapshot(None, None)["memory_total_mb"])


class PowerStatusTests(unittest.TestCase):
    def test_all_active_and_historical_bits(self):
        from easyscreen_pi.health import power_health
        for bit, name in enumerate(("undervoltage", "frequency capped", "throttled", "thermal limit")):
            with self.subTest(bit=bit):
                state, reason = power_health(1 << bit)
                self.assertEqual(state, "down")
                self.assertIn(name, reason)
                state, reason = power_health(1 << (bit + 16))
                self.assertEqual(state, "wait")
                self.assertIn(name, reason)

    def test_precedence_and_unknown(self):
        from easyscreen_pi.health import power_health
        self.assertEqual(power_health(0)[0], "ok")
        self.assertEqual(power_health(0x50005)[0], "down")
        self.assertEqual(power_health(0x50000)[0], "wait")
        for flags in (-1, True, "invalid", 1 << 40, 1 << 8):
            self.assertEqual(power_health(flags)[0], "wait")

    def test_normal_equipment_status_uses_active_thermal_flag(self):
        from types import SimpleNamespace
        from unittest.mock import patch
        from easyscreen_pi import health
        cfg = SimpleNamespace(spotter_port="off", sdr_enabled="off", gps_port="off", usb_expected=False)
        hub = SimpleNamespace(events=None)
        with patch.object(health, "power_status", return_value=8):
            items = health.check(hub, None, None, None, None, None, cfg)
        self.assertIn("Power", health.down(items))
        self.assertIn("thermal limit", next(i["why"] for i in items if i["name"] == "Power"))
