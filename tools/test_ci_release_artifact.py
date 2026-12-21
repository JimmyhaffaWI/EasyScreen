import copy
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from ci_release_artifact import identity, record, validate


class ReuseTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.images = Path(tmp.name)
        self.ctx = {"schema": 1, "repository": "JimmyhaffaWI/EasyScreen",
                    "source": "a"*40, "tree": "b"*40, "firmware_version": "1.5.13",
                    "target": "cyd_strata", "ota_branch": "main",
                    "run_id": "100", "run_attempt": "1"}
        self.tc = {"platformio": "PlatformIO Core, version 6.2.0",
                   "packages": "esp32 framework 6.9.0"}
        for suffix in ("-full-0x0.bin", "-update.bin"):
            (self.images / (self.ctx["target"] + suffix)).write_bytes(b"test-image")
        self.evidence = record(self.images, self.ctx, self.tc)

    def test_valid(self):
        self.assertTrue(validate(self.images, self.evidence, self.ctx))

    def test_context_mismatch(self):
        for key, bad in (("source", "c"*40), ("tree", "c"*40),
                         ("target", "cyd_strata_demo"), ("firmware_version", "1.5.14"),
                         ("ota_branch", "test-branch"), ("repository", "fork/EasyScreen"),
                         ("run_id", "101"), ("run_attempt", "2")):
            with self.subTest(key=key):
                self.assertFalse(validate(self.images, self.evidence, self.ctx | {key: bad}))

    def test_missing_tampered_or_empty_image(self):
        path = self.images / "cyd_strata-update.bin"
        for data in (b"tampered", b""):
            path.write_bytes(data)
            self.assertFalse(validate(self.images, self.evidence, self.ctx))
        path.unlink()
        self.assertFalse(validate(self.images, self.evidence, self.ctx))

    def test_toolchain_tamper_or_missing(self):
        for bad in (None, {}, {"platformio": "other", "packages": "x"},
                    self.tc | {"packages": "changed"}):
            evidence = copy.deepcopy(self.evidence)
            evidence["toolchain"] = bad
            self.assertFalse(validate(self.images, evidence, self.ctx))

    def test_untrusted_repository(self):
        with self.assertRaises(ValueError):
            identity("cyd", "a"*40, "100", "1", "fork/EasyScreen")

    def test_checkout_mismatch(self):
        with patch("ci_release_artifact.git", return_value="c"*40):
            with self.assertRaises(ValueError):
                identity("cyd", "a"*40, "100", "1", "JimmyhaffaWI/EasyScreen")

    def test_bad_manifest(self):
        for bad in (None, {}, {"context": self.ctx}):
            self.assertFalse(validate(self.images, bad, self.ctx))


if __name__ == "__main__":
    unittest.main()
