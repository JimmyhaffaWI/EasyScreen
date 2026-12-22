import gzip, os, sys, tempfile, unittest
sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "..", "pi"))
from easyscreen_pi import freqs
from easyscreen_pi.eventlog import EventLog
from easyscreen_pi.hub import Hub


class BugHuntTest(unittest.TestCase):
    def test_lock_out_outlasts_the_hit(self):
        t = [1000.0]
        hub = Hub(clock=lambda: t[0])
        hub._update("b", "c", "P", 80, 80, -60, "x", "")
        hub.lockout("b", "c")
        t[0] += 500
        hub.tick()
        self.assertNotIn(("b", "c"), hub.hits)
        hub._update("b", "c", "P", 80, 80, -60, "x", "")
        self.assertFalse(hub.hits[("b", "c")].shown)

    def test_lock_out_with_a_failing_drive(self):
        hub = Hub()
        hub.events = EventLog(":memory:")
        hub._update("b", "c", "P", 80, 80, -60, "x", "", keys=["oui:00:11:22"])

        def broken(*a, **k):
            raise OSError("drive gone")
        hub.events.mark_keys = broken
        hub.lockout("b", "c")
        self.assertFalse(hub.hits[("b", "c")].shown)

    def test_over_the_limit_keeps_the_newest(self):
        log = EventLog(":memory:")
        for i in range(5):
            log.add("hit", t=100.0 + i)
        self.assertEqual([e["t"] for e in log.events(0, 200, limit=2)], [103.0, 104.0])

    def test_damaged_channel_files_read_as_missing(self):
        good = gzip.compress(b'{"rows": []}' * 50)
        with tempfile.TemporaryDirectory() as d:
            for bad in (good[:20], good[:10] + b"\xff" * 40):
                with open(os.path.join(d, "WI.json.gz"), "wb") as f:
                    f.write(bad)
                self.assertIsNone(freqs.load(d, "WI"))


if __name__ == "__main__":
    unittest.main()
