import hashlib
import json
import unittest

from easyscreen_pi.report_envelope import archive_export_json


class ReportEnvelopeTests(unittest.TestCase):
    def test_serialized_data_and_digest(self):
        original = {"kind": "easyscreen-radar-learning", "format": 1,
                    "patterns": [{"mean_phase_peaks": [1.0, 1e-7, None]}],
                    "completed_encounters": 2}
        envelope = json.loads(archive_export_json(original))
        self.assertEqual(envelope["data"], original)
        encoded = json.dumps(original, sort_keys=True, separators=(",", ":"), allow_nan=False)
        self.assertEqual(envelope["provenance"]["payload_sha256"], hashlib.sha256(encoded.encode()).hexdigest())
        self.assertFalse(envelope["provenance"]["at_pattern_limit"])
        self.assertEqual(envelope["kind"], "easyscreen-archive-export")
        self.assertEqual(set(envelope["provenance"]), {"payload_sha256", "exported_at_utc", "scope",
                                                      "pattern_limit", "at_pattern_limit"})

    def test_export_limit(self):
        envelope = json.loads(archive_export_json({"patterns": [{}] * 1000}))
        self.assertTrue(envelope["provenance"]["at_pattern_limit"])
