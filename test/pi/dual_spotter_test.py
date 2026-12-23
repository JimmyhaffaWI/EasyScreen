"""Two Spotters: hub keeps them apart, and the pair picks the 2.4 GHz board as the main one."""
import os, pty, sys, time, tty, unittest
from unittest import mock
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

    def test_flashing_the_5ghz_board_needs_its_hello_and_a_port(self):
        p = spotter.SpotterPair("auto", 0, on_line=lambda l, five: None)
        a, b = p.readers
        a.path, b.path = "/dev/a", "/dev/b"
        with self.assertRaises(IOError):              # no 5 GHz board has said hello
            p.pause(five=True)
        b.band5 = True
        self.assertEqual(p.pause(five=True), "/dev/b")
        self.assertTrue(b.paused.is_set())
        self.assertFalse(a.paused.is_set())
        p.resume()
        self.assertFalse(b.paused.is_set())
        b.path = None
        with self.assertRaises(IOError):
            p.pause(five=True)

    def test_5ghz_list_is_only_as_long_as_what_is_around(self):
        h = Hub("t")
        for i in range(500):
            h.spotter_line("U|w|AA:BB:CC:00:%02X:%02X|-60|1|-|-|net" % (i >> 8, i & 255), True)
        self.assertEqual(h.keys5, set())
        h.spotter_line(H5, True)
        self.assertEqual(len(h.keys5), 1)
        h.spotter_line("G|w|AA:BB:CC:00:00:02", True)
        self.assertEqual(h.keys5, set())

    def test_nothing_counts_before_the_board_is_known(self):
        master, slave = pty.openpty()
        tty.setraw(slave)
        got = []
        p = spotter.SpotterPair(os.ttyname(slave), 0, on_line=lambda l, five: got.append((five, l[0])))
        with mock.patch.object(p.readers[1], "_find", return_value=None):
            p.start()
            try:
                def until(ready):
                    end = time.monotonic() + 8
                    while not ready() and time.monotonic() < end:
                        time.sleep(0.02)
                    self.assertTrue(ready())
                until(lambda: p.readers[0].path)
                os.write(master, (H5 + "\n").encode())
                until(lambda: p.readers[0].last_valid)
                self.assertEqual(got, [])
                os.write(master, ("I|0.3.3|Spotter 5G|roof|1|5\n" + H5 + "\n").encode())
                until(lambda: len(got) == 2)
                self.assertEqual(got, [(True, "I"), (True, "H")])
            finally:
                for r in p.readers:
                    r.stop.set()
                for r in p.readers:
                    r.thread.join(8)
                os.close(master)
                os.close(slave)

    def test_off_and_single(self):
        self.assertEqual(len(spotter.SpotterPair("off", 0, on_line=None).readers), 1)
        self.assertEqual(len(spotter.SpotterPair("auto", 0, on_line=None, second="off").readers), 1)


if __name__ == "__main__":
    unittest.main()
