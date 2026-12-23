"""Two Spotters: hub keeps them apart, and the pair picks the 2.4 GHz board as the main one."""
import os, sys, unittest
sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "..", "pi"))
from easyscreen_pi import spotter
from easyscreen_pi.hub import Hub

H24 = "H|w|AA:BB:CC:00:00:01|P|80|80|-60|Test rule|one"
H5 = "H|w|AA:BB:CC:00:00:02|P|80|80|-60|Test rule|two"


class Dual(unittest.TestCase):
    def test_five_ghz_adds_hits_but_not_main_state(self):
        h = Hub("t")
        h.spotter_line("I|0.3.3|Spotter 5G|roof|1|5", True)
        h.spotter_line("S|10|0|40|0", True)
        self.assertEqual((h.sp["fw"], h.sp_last, h.sp5), ("", 0.0, "0.3.3"))
        h.spotter_line(H24)
        h.spotter_line(H5, True)
        self.assertEqual(len(h.hits), 2)
        h.spotter_gone(True)
        self.assertEqual([k[1][-2:] for k in h.hits], ["01"])
        h.spotter_line(H5, True)
        h.spotter_gone()
        self.assertEqual([k[1][-2:] for k in h.hits], ["02"])

    def test_main_is_the_board_without_the_5ghz_hello(self):
        p = spotter.SpotterPair("auto", 0, on_line=lambda l, five: None)
        a, b = p.readers
        a.band5, a.path, b.path = True, "/dev/a", "/dev/b"
        self.assertIs(p.main, b)
        self.assertIs(p.five, a)
        self.assertEqual(p.path, "/dev/b")
        b.path = None
        self.assertIsNone(p.path)                     # never hand the C5's port to the ESP32 flasher
        with self.assertRaises(IOError):
            p.pause()

    def test_off_and_single(self):
        self.assertEqual(len(spotter.SpotterPair("off", 0, on_line=None).readers), 1)
        self.assertEqual(len(spotter.SpotterPair("auto", 0, on_line=None, second="off").readers), 1)


if __name__ == "__main__":
    unittest.main()
