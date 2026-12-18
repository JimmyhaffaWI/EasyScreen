"""Regression tests for firmware CI selection."""
import unittest
from select_ci import ALL, select


class SelectionTests(unittest.TestCase):
    def test_pi_only(self):
        self.assertEqual(select(["pi/install.sh", "test/pi/run.sh"]), [])

    def test_documentation(self):
        self.assertEqual(select(["README.md", "docs/BOARDS.md"]), [])

    def test_spotter(self):
        self.assertEqual(select(["src/spotter/main.cpp"]), ["spotter_esp32"])

    def test_cyd_shared_with_crowpanel(self):
        self.assertEqual(select(["src/boards/cyd/cyd_ui.h"]),
                         [e for e in ALL if e.startswith(("cyd", "crowpanel"))])

    def test_t4s3(self):
        self.assertEqual(select(["src/boards/t4s3/board.h"]),
                         [e for e in ALL if e.startswith("t4s3")])

    def test_unknown_and_shared(self):
        for path in ("platformio.ini", "src/core/main.cpp", "tools/release_images.py"):
            self.assertEqual(select(["pi/install.sh", path]), ALL)

    def test_mixed_families(self):
        self.assertEqual(select(["src/spotter/main.cpp", "src/boards/crowpanel/board.h"]),
                         [e for e in ALL if e == "spotter_esp32" or e.startswith("crowpanel")])


if __name__ == "__main__":
    unittest.main()
