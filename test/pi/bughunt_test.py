import asyncio, gzip, os, socket, sqlite3, subprocess, sys, tempfile, threading, time, types, unittest
from unittest import mock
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

    # ---- the USB drive
    def test_hanging_stick_counts_as_failed(self):
        from easyscreen_pi import storage
        with tempfile.TemporaryDirectory() as d, mock.patch.object(
                storage.subprocess, "run", side_effect=subprocess.TimeoutExpired("mount", 60)):
            st = storage.Storage(partitions=lambda: ["/dev/sda1"], mounted=lambda dev: None, mount_dir=d, fallback=d)
            self.assertEqual(st.find(), d)
            self.assertFalse(st.usb())

    def test_slow_mount_does_not_hold_up_the_live_loop(self):
        from easyscreen_pi.storage import Storage
        entered, go = threading.Event(), threading.Event()

        def run(cmd):
            entered.set()
            go.wait(10)
            return types.SimpleNamespace(returncode=1, stderr="")
        with tempfile.TemporaryDirectory() as d:
            st = Storage(run=run, partitions=lambda: ["/dev/sda1"], mounted=lambda dev: None, mount_dir=d, fallback=d)
            t = threading.Thread(target=st.find)
            t.start()
            self.assertTrue(entered.wait(5))
            t0 = time.monotonic()
            self.assertFalse(st.usb())
            self.assertLess(time.monotonic() - t0, 2)
            go.set()
            t.join()

    def test_failing_storage_check_is_tried_again(self):
        from easyscreen_pi.__main__ import keep_storage
        calls = []

        def broken():
            calls.append(1)
            raise subprocess.TimeoutExpired("mount", 60)

        async def go():
            ready = asyncio.Event()
            task = asyncio.create_task(keep_storage(broken, ready=ready, every=0.01))
            await asyncio.wait_for(ready.wait(), 5)
            while len(calls) < 3:
                await asyncio.sleep(0.01)
            self.assertFalse(task.done())
            task.cancel()
        with self.assertLogs(level="WARNING"):
            asyncio.run(asyncio.wait_for(go(), 10))

    # ---- database backups
    def test_first_backup_comes_early_but_not_twice_a_day(self):
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "drives.db")
            log = EventLog(path)
            self.assertLess(log._backup_due - time.monotonic(), 300)
            self.assertTrue(log._backup_lock.acquire(False))
            log._backup_worker()
            log.close()
            log = EventLog(path)
            self.assertGreater(log._backup_due - time.monotonic(), 3600)
            log.close()

    def test_alerts_are_saved_while_a_backup_runs(self):
        with tempfile.TemporaryDirectory() as d:
            log = EventLog(os.path.join(d, "drives.db"))
            log.db.executemany("INSERT INTO events (t, src, label) VALUES (?, 'hit', ?)", ((i, "x" * 900) for i in range(12000)))
            log.db.commit()
            folder = os.path.join(d, "backups")
            os.mkdir(folder)
            open(os.path.join(folder, ".pending-old"), "w").close()     # from a power cut
            future = "drives-%020d.db" % (time.time_ns() + 10**18)      # made while the clock was ahead
            open(os.path.join(folder, future), "w").close()
            log._backup_lock.acquire()
            t = threading.Thread(target=log._backup_worker)
            t.start()
            during = 0
            while t.is_alive():
                self.assertTrue(log.add("hit", label="live"))
                during += 1
            t.join()
            self.assertGreater(during, 3)
            names = sorted(os.listdir(folder))
            self.assertEqual((len(names), names[0]), (2, future))
            with sqlite3.connect(os.path.join(folder, names[1])) as db:
                self.assertGreaterEqual(db.execute("SELECT COUNT(*) FROM events").fetchone()[0], 12000)
            log.close()

    # ---- ports, the display link, the phone page
    def test_gps_puck_is_not_taken_for_the_spotter(self):
        from easyscreen_pi import spotter
        ids = {"/dev/serial/by-id/usb-Prolific_Technology_Inc._USB-Serial_Controller-if00-port0": "/dev/ttyUSB0",
               "/dev/serial/by-id/usb-Silicon_Labs_CP2102_USB_to_UART-if00-port0": "/dev/ttyUSB1"}
        puck, esp = ids

        def find(*names, **kw):
            with mock.patch.object(spotter.glob, "glob", lambda g: list(names) if "by-id" in g else [ids[n] for n in names]), \
                 mock.patch.object(spotter.os.path, "realpath", lambda p: ids.get(p, p)):
                return spotter.find_port("auto", **kw)
        self.assertEqual(find(puck, esp), esp)
        self.assertEqual(find(puck), puck)                              # a rare ESP32 board has this chip
        self.assertIsNone(find(puck, avoid="/dev/ttyUSB0"))             # ... but not when it's set as the GPS port
        self.assertIsNone(find(esp, taken=["/dev/ttyUSB1"]))

    def test_change_during_the_first_picture_is_not_lost(self):
        from easyscreen_pi.display import DisplayLink
        link = DisplayLink(None, lambda: [])

        async def go():
            link.send("before")                                         # not linked: dropped
            link.filling = True
            link.send("H|new")
            self.assertEqual(link.q.get_nowait(), "H|new")
            self.assertTrue(link.q.empty())
        asyncio.run(go())

    def test_bad_length_does_not_hold_a_connection(self):
        from easyscreen_pi import web
        app = types.SimpleNamespace(sessions={}, cfg=types.SimpleNamespace(web_password=""), login_note=lambda: "")
        with mock.patch.object(web.Handler, "app", app), mock.patch.object(web.time, "sleep"):
            srv = web.Server(("127.0.0.1", 0), web.Handler)
            threading.Thread(target=srv.serve_forever, daemon=True).start()
            try:
                for length in (b"-1", b"x"):
                    with socket.create_connection(srv.server_address, timeout=5) as c:
                        c.sendall(b"POST /login HTTP/1.0\r\nContent-Length: " + length + b"\r\n\r\n")
                        self.assertIn(b"200", c.recv(100))
            finally:
                srv.shutdown()
                srv.server_close()


if __name__ == "__main__":
    unittest.main()
