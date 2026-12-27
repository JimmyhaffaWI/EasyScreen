"""Host tests for the Pi box (pi/easyscreen_pi): run  test/pi/run.sh"""
import asyncio, io, json, os, random, sqlite3, stat, sys, tempfile, threading, time, types, unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "pi"))

from easyscreen_pi import protocol, sdr, hub as hubmod, spotter as spmod, SHORT
from easyscreen_pi.config import Config

CONF = os.path.join(ROOT, "pi", "easyscreen-pi.conf")


class Protocol(unittest.TestCase):
    def test_roundtrip(self):
        l = protocol.hit("r", "sdr-band14_ul", "L", 50, 50, -86, "Band 14 uplink | x", "+14 dB")
        k, f = protocol.parse(l)
        self.assertEqual(k, "H"); self.assertEqual(f[3], "L"); self.assertEqual(f[7], "Band 14 uplink   x"); self.assertEqual(f[8], "+14 dB")
        self.assertEqual(protocol.parse("H|b|aa|P|80|80|-60|rule|na|me")[1][8], "na|me")
        self.assertEqual(protocol.parse("# hello")[0], "#")
        self.assertEqual(protocol.parse("X|1"), (None, None))
        self.assertEqual(protocol.parse("H|b|short"), (None, None))
        self.assertEqual(len(protocol.hello("pi0.1/0.1.2-extra", "a" * 30, "roof", 25).split("|")[1]), 11)


def sweep_lines(lo, hi, step, levels):
    """rtl_power-like CSV lines, 2.4 MHz hops, levels(f) -> dB."""
    out, f0 = [], lo
    while f0 < hi:
        n = int(min(2.4e6, hi - f0) // step)
        vals = ["%.2f" % levels(f0 + i * step) for i in range(n)]
        out.append("2026-12-15, 12:00:00, %d, %d, %.2f, 100, %s" % (f0, f0 + n * step, step, ", ".join(vals)))
        f0 += n * step
    return out


class Sweeps(unittest.TestCase):
    def test_assembler(self):
        a = sdr.SweepAssembler()
        lines = sweep_lines(776e6, 806e6, 50e3, lambda f: -40.0)
        got = [a.feed(l) for l in lines + lines[:1]]
        self.assertTrue(all(g is None for g in got[:-1]))
        freqs, dbs = got[-1]
        self.assertEqual(len(freqs), 600); self.assertEqual(freqs[0], 776e6)
        self.assertIsNone(sdr.parse_rtl_power("garbage"))


class Detector(unittest.TestCase):
    def setUp(self):
        self.cfg = Config(CONF)
        self.band = [b for b in self.cfg.bands if b.name == "band14_ul"][0]
        self.d = sdr.BandDetector(self.band, self.cfg.threshold_db, self.cfg.min_width_hz, self.cfg.hold_s)
        self.rng = random.Random(1)
        self.freqs = [776e6 + i * 50e3 for i in range(600)]
        self.t = 1000.0

    def feed(self, extra=lambda f: 0.0, n=1, floor=0.0):
        evs = []
        for _ in range(n):
            self.t += 1
            dbs = [-40 + self.rng.gauss(0, 1.0) + floor + extra(f) for f in self.freqs]
            evs.append(self.d.sweep(self.freqs, dbs, now=self.t))
        return [e for e in evs if e]

    def test_quiet(self):
        self.assertEqual(self.feed(n=80), [])

    def test_burst_new_then_gone(self):
        self.feed(n=30)
        burst = lambda f: 16.0 if 792.0e6 <= f <= 792.4e6 else 0.0
        evs = self.feed(burst, n=5)
        self.assertEqual(evs[0], "new"); self.assertTrue(self.d.active); self.assertGreater(self.d.peak, 10)
        k, f = protocol.parse(self.d.line())
        self.assertEqual((f[1], f[2], f[3], f[4]), ("r", "sdr-band14_ul", "L", "50"))
        evs = self.feed(n=25)
        self.assertIn("gone", evs); self.assertFalse(self.d.active)

    def test_narrow_spike_ignored(self):
        self.feed(n=30)
        self.assertEqual(self.feed(lambda f: 25.0 if abs(f - 793e6) < 1 else 0.0, n=5), [])

    def test_neighbour_hotter_ignored(self):           # your own Verizon phone on Band 13 bleeding over
        self.feed(n=30)
        own = lambda f: 30.0 if 780e6 <= f <= 787e6 else (12.0 if 788e6 <= f <= 789e6 else 0.0)
        self.assertEqual(self.feed(own, n=5), [])

    def test_whole_floor_rise_ignored(self):
        self.feed(n=30)
        self.assertEqual(self.feed(floor=15.0, n=5), [])

    def test_single_sweep_blip_ignored(self):           # 2 of 3 sweeps needed
        self.feed(n=30)
        self.assertEqual(self.feed(lambda f: 16.0 if 792e6 <= f <= 792.4e6 else 0.0, n=1), [])
        self.assertEqual(self.feed(n=3), [])

    def test_warmup(self):
        self.assertEqual(self.feed(lambda f: 20.0 if 792e6 <= f <= 793e6 else 0.0, n=5), [])

    def test_p25_narrowband(self):                      # one 12.5 kHz radio, keyed for 2 s: ps700 sees it, Band 14 doesn't
        cfg = self.cfg
        dets = {b.name: sdr.BandDetector(b, cfg.threshold_db, cfg.min_width_hz, cfg.hold_s) for b in cfg.bands}
        freqs = [776e6 + i * 50e3 for i in range(780)]
        evs, t = [], 0.0
        for k in range(40):
            t += 1
            key = 30 <= k < 32
            dbs = [-40 + self.rng.gauss(0, 1.0) + (18 if key and abs(f - 801.5e6) < 1 else 0) for f in freqs]
            for n, d in dets.items():
                e = d.sweep(freqs, dbs, now=t)
                if e:
                    evs.append((n, e))
        self.assertIn(("ps700", "new"), evs)
        self.assertNotIn("band14_ul", [n for n, _ in evs]); self.assertNotIn("ps800", [n for n, _ in evs])

    def test_channel_list(self):                        # dane800: a Madison channel counts, a utility channel between doesn't
        from easyscreen_pi.config import Band
        b = Band("dane800", Config(CONF).cp["band:dane800"])
        self.assertEqual(len(b.channels), 28)
        self.assertAlmostEqual(b.lo, 809.1625e6, delta=1); self.assertAlmostEqual(b.hi, 815.0125e6, delta=1)
        freqs = [776e6 + i * 50e3 for i in range(980)]

        def run(tx):
            d = sdr.BandDetector(b, 10, 25e3, 20); evs = []
            for k in range(40):
                dbs = [-40 + self.rng.gauss(0, 1.0) + (18 if 30 <= k < 32 and abs(f - tx) < 25e3 else 0) for f in freqs]
                e = d.sweep(freqs, dbs, now=float(k))
                if e: evs.append(e)
            return evs
        self.assertIn("new", run(812.2125e6))         # Madison channel (857.2125 output)
        self.assertEqual(run(810.5e6), [])            # nothing of theirs at 810.5

    def test_rtl_power_cmd(self):
        cmd = sdr.rtl_power_cmd(self.cfg)
        self.assertEqual(cmd[:3], ["rtl_power", "-f", "776000k:825000k:50k"]); self.assertIn("-g", cmd); self.assertEqual(cmd[-1], "-")


class HubTest(unittest.TestCase):
    def setUp(self):
        self.now = [100.0]
        self.out = []
        self.h = hubmod.Hub("", self.out.append, clock=lambda: self.now[0])

    def test_forwarding(self):
        h, out = self.h, self.out
        h.spotter_line("# EasyScreen Spotter 0.1.2, 136 signatures")
        h.spotter_line("I|0.1.2|Spotter|roof|25")
        self.assertEqual(out, ["I|pi%s/0.1.2|Spotter|roof|25" % SHORT])
        h.spotter_line("H|b|aa:bb:cc:dd:ee:01|P|80|80|-62|Axon body cam (BWCDEVICE)|BWCDEVICE")
        h.spotter_line("S|30|81|12|1")
        self.assertEqual(out[1].split("|")[2], "aa:bb:cc:dd:ee:01")
        self.assertTrue(out[2].startswith("S|0|81|12|1"))
        snap = h.snapshot()
        self.assertEqual(snap[0][:2], "I|"); self.assertEqual(len(snap), 5); self.assertEqual(snap[1], "Z|snapshot"); self.assertEqual(snap[-1], "W|0|")
        h.spotter_line("G|b|aa:bb:cc:dd:ee:01")
        self.assertEqual(out[-1], "G|b|aa:bb:cc:dd:ee:01"); self.assertEqual(len(h.snapshot()), 4)

    def test_label_and_gone(self):
        h = hubmod.Hub("Durango", self.out.append, clock=lambda: self.now[0])
        h.spotter_line("I|0.1.2|Spotter|roof|25")
        self.assertIn("|Durango|", self.out[-1])
        h.spotter_line("H|w|00:30:44:12:34:56|F|60|60|-80|Cradlepoint (OUI)|IBR900")
        h.spotter_gone()
        self.assertEqual(self.out[-1], "G|w|00:30:44:12:34:56"); self.assertEqual(h.hits, {})

    def test_sdr_events_and_repeat(self):
        cfg = Config(CONF)
        d = sdr.BandDetector(cfg.bands[0], 10, 150e3, 20); d.peak = 14
        self.h.sdr_event(d, "new"); self.assertTrue(self.out[-1].startswith("H|r|sdr-band14_ul|L|50|50|-86|"))
        n = len(self.out)
        self.now[0] += 2; self.h.sdr_event(d, "update"); self.assertEqual(len(self.out), n)       # nothing new
        d.peak = 21; self.h.sdr_event(d, "update"); self.assertEqual(len(self.out), n + 1)      # 6 dB closer
        self.now[0] += 11; self.h.sdr_event(d, "update"); self.assertEqual(len(self.out), n + 2)  # 10 s repeat
        self.h.sdr_event(d, "gone"); self.assertEqual(self.out[-1], "G|r|sdr-band14_ul")

    def test_status_without_spotter(self):
        self.now[0] += 40; self.h.tick()
        self.assertEqual(self.out[-1], "S|40|0|0|0")


class DisplayManualObservation(unittest.TestCase):
    def test_manual_only_and_duplicate(self):
        from easyscreen_pi.eventlog import EventLog
        now = [1000.0]
        sent = []
        hub = hubmod.Hub(send=sent.append, clock=lambda: now[0])
        hub.position = lambda: (43.0, -89.0)
        with tempfile.TemporaryDirectory() as d:
            ev = hub.events = EventLog(os.path.join(d, "drives.db"), clock=lambda: now[0])
            try:
                ev.seen(["cid:1234"], t=990, source="b", value=-60)
                hub.display_notify("V|45|NW\nA|0|\nM|P|00000001\n")
                self.assertIn("Q|00000001|OK", sent)
                hub.display_notify("M|P|00000001\nM|P|00000002\n")
                self.assertIn("Q|00000002|ERR", sent)
                self.assertEqual(ev.db.execute("SELECT count(*) FROM events WHERE src='mark'").fetchone()[0], 1)
                info = json.loads(ev.db.execute("SELECT info FROM events WHERE src='mark'").fetchone()[0])
                self.assertEqual((info["origin"], info["speed_mph"], info["heading"]), ("display", 45, "NW"))
                self.assertEqual(info["radar"], [])
                now[0] += 31
                ev.auto_tick(now[0])
                self.assertEqual(ev.automatic()["completed_encounters"], 1)
                row = ev.automatic()["patterns"][0]
                self.assertEqual((row["manual_encounters"], row["ka"]), (1, 0))
            finally:
                ev.close()

    def test_missing_storage(self):
        sent = []
        hub = hubmod.Hub(send=sent.append)
        hub.display_notify("M|P|00000003\n")
        self.assertEqual(sent[-1], "Q|00000003|ERR")


class SpotterPty(unittest.TestCase):
    """A fake Spotter on a pseudo-terminal: the reader gets its lines and sends it "hub"."""

    def test_reader(self):
        m, s = os.openpty()
        got, ev = [], threading.Event()
        r = spmod.SpotterReader(os.ttyname(s), 0.2, on_line=lambda l: (got.append(l), ev.set()))
        r.start()
        time.sleep(0.6)
        os.write(m, b"I|0.1.2|Spotter|roof|25\r\nH|b|aa|P|80|80|-6")
        os.write(m, b"0|rule|name\n")
        deadline = time.time() + 3
        while len(got) < 2 and time.time() < deadline:
            time.sleep(0.05)
        r.stop.set()
        self.assertEqual(got[:2], ["I|0.1.2|Spotter|roof|25", "H|b|aa|P|80|80|-60|rule|name"])
        heard = os.read(m, 200).decode()
        self.assertIn("hub\n", heard)

    def test_silent_port_retries_then_rescans_and_recovers(self):
        from unittest.mock import patch
        clock = [0.0]
        paths, writes, states = [], [], []
        r = spmod.SpotterReader("auto", 0, on_line=lambda l: None, on_state=states.append)

        class Serial:
            def __init__(self, number):
                self.number, self.reads, self.closed = number, 0, False
            def write(self, data):
                writes.append((self.number, data))
            def read(self, size):
                clock[0] += 1
                self.reads += 1
                if self.number == 1:
                    return b"# boot noise\nS|bad|0|0|0\n"
                if self.reads == 1:
                    return b"I|0.3.0|Spotter|roof|25\n"
                if self.number == 3:
                    self.assert_ready()
                    r.stop.set()
                return b""
            def assert_ready(self):
                self_test.assertTrue(r.diagnostics()["up"])
            def close(self):
                self.closed = True

        self_test = self
        ports = []
        def scan(setting, *_a, **_kw):
            return "/dev/ttyUSB%d" % len(paths)
        def open_port(path):
            paths.append(path)
            port = Serial(len(paths))
            ports.append(port)
            return port
        with patch.object(spmod, "find_port", side_effect=scan), patch.object(r, "_open", side_effect=open_port), \
             patch.object(spmod.time, "monotonic", side_effect=lambda: clock[0]), patch.object(r.paused, "wait"):
            r._run()
        self.assertEqual(paths, ["/dev/ttyUSB0", "/dev/ttyUSB1", "/dev/ttyUSB2"])
        self.assertEqual(states, [True, False, True, False, True, False])
        self.assertEqual(r.recovery_attempts, 2)
        self.assertGreaterEqual(writes.count((1, b"hello\n")), 5)
        self.assertGreaterEqual(writes.count((2, b"hello\n")), 2)
        self.assertTrue(all(port.closed for port in ports))
        self.assertFalse(r.diagnostics()["up"])

    def test_delayed_handshake_recovers_without_reopening(self):
        from unittest.mock import patch
        clock = [0.0]
        sent = []
        r = spmod.SpotterReader("/dev/fake", 0, on_line=lambda l: None)
        class Serial:
            def write(self, data):
                sent.append(data)
            def read(self, size):
                clock[0] += 1
                if len(sent) == 2 and not r.connection_ready:
                    return b"S|8|0|0|0\n"
                if r.connection_ready:
                    self_test.assertTrue(r.diagnostics()["up"])
                    r.stop.set()
                return b""
            def close(self):
                pass
        self_test = self
        with patch.object(r, "_open", return_value=Serial()) as opened, \
             patch.object(spmod.time, "monotonic", side_effect=lambda: clock[0]), patch.object(r.paused, "wait"):
            r._run()
        self.assertEqual(opened.call_count, 1)
        self.assertEqual(sent, [b"hello\n", b"hello\n"])
        self.assertEqual(r.recovery_attempts, 0)

    def test_radio_diagnostics_and_legacy_compatibility(self):
        from unittest.mock import patch
        from easyscreen_pi import health
        r = spmod.SpotterReader("auto", 0, on_line=lambda l: None)
        cfg = types.SimpleNamespace(spotter_port="auto", sdr_enabled="off", gps_port="off", usb_expected=False)
        r.path = "/dev/fake"
        r.connection_ready = True
        r.last_valid = 100
        with patch.object(spmod.time, "monotonic", return_value=105):
            self.assertTrue(r.diagnostics()["up"])  # older firmware has no D line
            self.assertNotIn("reset_reason", r.diagnostics())
            for bad in ("D|9|1|0|0|0|2|1", "D|9|1|0|0|0|1", "D|9|-1|0|0|0|1|1",
                        "D|9|4294967296|0|0|0|1|1", "D|9|1|0|0|0|1|1|extra"):
                self.assertIsNone(r._radio_diagnostics(bad))
            r.radio_diag = (100, r._radio_diagnostics("D|9|30000|4|1|2|0|1"))
            d = r.diagnostics()
            self.assertEqual(d["reset_reason"], "Brownout")
            self.assertEqual(d["free_heap"], 30000)
            self.assertEqual(d["dropped_sightings"], 4)
            self.assertFalse(d["up"])
            items = health.check(None, None, r, None, None, None, cfg)
            self.assertIn("Bluetooth scanner recovering", next(i["why"] for i in items if i["name"] == "Spotter"))
            r.radio_diag = (100, r._radio_diagnostics("D|1|30000|4|1|2|1|1"))
            self.assertTrue(r.diagnostics()["up"])
            r.radio_diag = (80, r.radio_diag[1])
            self.assertFalse(r.diagnostics()["up"])
            r.connection_ready = False
            self.assertNotIn("reset_reason", r.diagnostics())

    def test_find_port(self):
        self.assertEqual(spmod.find_port("/dev/ttyUSB7"), "/dev/ttyUSB7")


class RtlPowerProcess(unittest.TestCase):
    """sdr.run with a stand-in rtl_power script: sweeps arrive, and a burst becomes a hit."""

    def test_run(self):
        tmp = tempfile.mkdtemp()
        script = os.path.join(tmp, "rtl_power")
        lines = []
        for k in range(40):
            hot = k >= 30
            lines += sweep_lines(776e6, 806e6, 50e3, lambda f, k=k, hot=hot: -40 + ((k * 7 + int(f / 5e4)) % 5) * 0.3 + (16 if hot and 792e6 <= f <= 792.5e6 else 0))
        data = os.path.join(tmp, "out.csv")
        with open(data, "w") as fh: fh.write("\n".join(lines) + "\n")
        with open(script, "w") as fh: fh.write("#!/bin/sh\ncat %s\n" % data)
        os.chmod(script, os.stat(script).st_mode | stat.S_IEXEC)
        os.environ["PATH"] = tmp + os.pathsep + os.environ["PATH"]
        cfg = Config(CONF)
        dets = [sdr.BandDetector(b, cfg.threshold_db, cfg.min_width_hz, cfg.hold_s) for b in cfg.bands]
        evs = []

        def on_sweep(freqs, dbs):
            for d in dets:
                e = d.sweep(freqs, dbs)
                if e:
                    evs.append((d.b.name, e))

        async def go():
            t = asyncio.create_task(sdr.run(cfg, on_sweep))
            await asyncio.sleep(2.5)
            t.cancel()
        asyncio.run(go())
        self.assertIn(("band14_ul", "new"), evs)
        self.assertNotIn("ps700", [n for n, _ in evs]); self.assertNotIn("ps800", [n for n, _ in evs])


    def test_watchdog_restarts_on_incomplete_sweeps(self):
        from unittest.mock import patch
        with tempfile.TemporaryDirectory() as tmp:
            script, count = os.path.join(tmp, "rtl_power"), os.path.join(tmp, "count")
            # First subprocess emits only malformed lines / one partial hop,
            # then hangs. Its replacement emits two completed sweeps.
            with open(script, "w") as f:
                f.write("#!" + sys.executable + "\n")
                f.write("import os,time\np=" + repr(count) + "\n")
                f.write("if not os.path.exists(p):\n open(p,'w').close()\n print('2026-01-01, 00:00:00, 788000000, 788100000, 50000, 1, -40, -40',flush=True)\n while True:\n  print('malformed',flush=True); time.sleep(.02)\n")
                f.write("else:\n while True:\n  print('2026-01-01, 00:00:00, 788000000, 788100000, 50000, 1, -40, -40',flush=True); time.sleep(.02)\n")
            os.chmod(script, 0o755)
            reasons, status, got = [], [], []
            cfg = Config(CONF)
            async def go():
                task = asyncio.create_task(sdr.run(cfg, lambda *a: got.append(a), on_why=status.append, on_restart=reasons.append))
                try:
                    for _ in range(100):
                        if got:
                            break
                        await asyncio.sleep(.02)
                    self.assertTrue(got, "replacement never produced a sweep")
                finally:
                    task.cancel()
                    with self.assertRaises(asyncio.CancelledError):
                        await task
            with patch.dict(os.environ, {"PATH": tmp + os.pathsep + os.environ["PATH"]}), \
                 patch.object(sdr, "SWEEP_TIMEOUT_S", .2), patch.object(sdr, "RESTART_DELAY_S", .02):
                asyncio.run(go())
            self.assertEqual(len(reasons), 1)
            self.assertIn("no completed sweeps", reasons[0])
            self.assertIn("restarting", status[0])
            self.assertEqual(got[0][0], [788000000.0, 788050000.0])


class DisplayLinkFake(unittest.TestCase):
    """DisplayLink against a stand-in bleak: connects, sends the snapshot, then queued lines, in pieces <= MTU."""

    def test_link(self):
        written = []
        clients = []

        class Chr: pass

        class Services:
            def get_characteristic(self, u): return Chr() if u == protocol.CHAR_UUID else None

        class FakeClient:
            def __init__(self, dev, timeout=0, disconnected_callback=None):
                self.is_connected, self.services, self.mtu_size = True, Services(), 64
                self.on_disconnect = disconnected_callback
                clients.append(self)
            async def __aenter__(self): return self
            async def __aexit__(self, *a): return False
            async def write_gatt_char(self, u, data, response=True): written.append(bytes(data))
            async def start_notify(self, u, cb):       # something new while the link is still being set up
                h.spotter_line("H|b|aa:bb:cc:dd:ee:02|P|80|80|-62|Axon body cam (BWCDEVICE)|BWCDEVICE")

        class FakeScanner:
            @staticmethod
            async def find_device_by_address(a, timeout=0): return types.SimpleNamespace(address=a, name="R8W@Display")

        fake = types.ModuleType("bleak"); fake.BleakClient, fake.BleakScanner = FakeClient, FakeScanner
        sys.modules["bleak"] = fake
        from easyscreen_pi import display
        cfg = Config(CONF); cfg.display_address = "7C:D5:44:3C:C1:5E"
        h = hubmod.Hub("", None)
        h.spotter_line("I|0.1.2|Spotter|roof|25")
        h.spotter_line("H|b|aa:bb:cc:dd:ee:01|P|80|80|-62|Axon body cam (BWCDEVICE)|BWCDEVICE")
        link = display.DisplayLink(cfg, h.snapshot); h.send = link.send

        async def go():
            t = asyncio.create_task(link.run())
            for _ in range(50):
                await asyncio.sleep(0.02)
                if link.up: break
            h.spotter_line("G|b|aa:bb:cc:dd:ee:01")
            await asyncio.sleep(0.1)
            self.assertEqual(link.diagnostics()["connections"], 1)
            clients[0].is_connected = False
            clients[0].on_disconnect(clients[0])
            self.assertFalse(link.up)
            for _ in range(125):
                await asyncio.sleep(0.02)
                if link.disconnects: break
            self.assertEqual(link.diagnostics()["disconnects"], 1)
            self.assertIn("no Bluetooth reason", link.diagnostics()["last_error"])
            t.cancel()
        asyncio.run(go())
        self.assertTrue(all(len(w) <= 20 for w in written))
        text = b"".join(written).decode()
        self.assertTrue(text.startswith("I|pi%s/0.1.2|Spotter|roof|25\nZ|snapshot\nH|b|aa:bb:cc:dd:ee:01|" % SHORT), text)
        self.assertIn("H|b|aa:bb:cc:dd:ee:02|", text)
        self.assertTrue(text.endswith("G|b|aa:bb:cc:dd:ee:01\n"), text)
        del sys.modules["bleak"]


class HubDecisions(unittest.TestCase):
    """Rides along and combinations, on the Pi (the display only shows what the hub sends)."""

    def setUp(self):
        self.now = [1000.0]
        self.out = []
        self.tmp = tempfile.mkdtemp()
        self.h = hubmod.Hub("", self.out.append, clock=lambda: self.now[0], ride_path=os.path.join(self.tmp, "rides.json"))

    def drive(self, mph, secs, line=None, every=10):
        for t in range(secs):
            self.now[0] += 1
            self.h.display_notify("V|%d|NE" % mph)
            if line and t % every == 0:
                self.h.spotter_line(line)
            if t % 5 == 0:
                self.h.tick()

    def test_ride_along(self):
        car = "H|w|02:11:22:33:44:55|F|60|60|-45|Cradlepoint (OUI)|IBR200-car"
        self.drive(45, 100, car)
        self.assertTrue(self.h.hits[("w", "02:11:22:33:44:55")].shown)
        self.drive(45, 70, car)                                    # > 3 km heard without a break: ours
        self.assertFalse(self.h.hits[("w", "02:11:22:33:44:55")].shown)
        self.assertIn("G|w|02:11:22:33:44:55", self.out)
        self.assertEqual(json.load(open(os.path.join(self.tmp, "rides.json"))), ["02:11:22:33:44:55"])
        h2 = hubmod.Hub("", self.out.append, clock=lambda: self.now[0], ride_path=os.path.join(self.tmp, "rides.json"))
        n = len(self.out); h2.spotter_line(car)                    # next drive: quiet from the first line
        self.assertEqual(len(self.out), n)

    def test_alert_weak_and_parked_never_ride(self):
        cam = "H|b|00:25:df:01:02:03|P|80|80|-40|Axon body cam (BWCDEVICE)|BWCDEVICE"
        weak = "H|w|00:30:44:aa:bb:cc|F|60|60|-80|Cradlepoint (OUI)|IBR900"
        self.drive(45, 200, cam); self.assertTrue(self.h.hits[("b", "00:25:df:01:02:03")].shown)
        self.drive(45, 200, weak); self.assertTrue(self.h.hits[("w", "00:30:44:aa:bb:cc")].shown)
        park = "H|w|00:30:44:dd:ee:ff|F|60|60|-40|Cradlepoint (OUI)|IBR900"
        self.drive(0, 600, park); self.assertTrue(self.h.hits[("w", "00:30:44:dd:ee:ff")].shown)

    def test_gps_speed_wins(self):
        self.h.speed(20.0, "gps"); self.now[0] += 1; self.h.speed(20.0, "gps")
        self.h.display_notify("V|0|N")                             # ignored while the GPS has a fix
        self.now[0] += 1; self.h.speed(20.0, "gps")
        self.assertAlmostEqual(self.h.odo, 40.0)

    def combo_line(self):
        c = [l for l in self.out if l.startswith("H|r|combo|")]
        return c[-1] if c else None

    def radio(self, cat="P", name="local_800_p", rule="Local police radio TX (800)"):
        cfg = Config(None)
        from easyscreen_pi.config import Band
        b = Band(name, {"cat": cat, "score": "60" if cat == "P" else "45", "rule": rule, "channels": "811.4625"})
        d = sdr.BandDetector(b, 10, 25e3, 20); d.peak = 15
        return d

    def test_combination(self):
        self.h.spotter_line("H|w|00:30:44:aa:bb:cc|F|60|60|-70|Sierra Wireless (OUI)|MP70")
        self.assertIsNone(self.combo_line())
        self.now[0] += 20
        self.h.sdr_event(self.radio(), "new")                      # a police radio keys up 20 s later: likely police
        self.assertTrue(self.combo_line().startswith("H|r|combo|P|75|75|"), self.combo_line())
        self.assertIn("radio+router", self.combo_line())
        b14 = sdr.BandDetector(Config(CONF).bands[0], 10, 150e3, 20); b14.peak = 18
        self.h.spotter_line("H|w|00:30:44:aa:bb:cc|F|60|60|-68|Sierra Wireless (OUI)|MP70")   # its 10 s refresh
        self.now[0] += 5; self.h.sdr_event(b14, "new")
        self.assertTrue(self.combo_line().startswith("H|r|combo|P|85|85|"))
        self.now[0] += 40; self.h.tick()                           # parts not heard for 20 s+: it dissolves
        self.assertEqual(self.out[-1] if self.out[-1].startswith("G|r|combo") else [l for l in self.out if l.startswith("G|r|combo")][-1], "G|r|combo")

    def test_combination_needs_arriving_together(self):
        self.h.spotter_line("H|w|00:30:44:aa:bb:cc|F|60|60|-70|Sierra Wireless (OUI)|MP70")
        for _ in range(30):                                        # the router's been there 5 minutes (a business)
            self.now[0] += 10; self.h.spotter_line("H|w|00:30:44:aa:bb:cc|F|60|60|-70|Sierra Wireless (OUI)|MP70")
        self.h.sdr_event(self.radio(), "new")
        self.assertIsNone(self.combo_line())

    def test_weak_parts_count_but_dont_show(self):
        ps = self.radio("E", "local_vhf_e", "Local public-safety radio TX (VHF)")
        ps.b.score = 45
        self.h.sdr_event(ps, "new")
        self.assertFalse(any(l.startswith("H|r|sdr-local_vhf_e") for l in self.out))   # 45: under SHOW_MIN
        self.h.spotter_line("H|w|00:30:44:aa:bb:cc|F|60|60|-70|Cradlepoint (OUI)|R1900")
        self.assertTrue(self.combo_line().startswith("H|r|combo|P|60|60|"))           # router + PS radio: possible



class AuditFixes(unittest.TestCase):
    """Regression tests for the source-code audit of 0719925 (one per finding fixed)."""

    def test_f01_logout_ends_session_and_sessions_are_pruned(self):
        import http.client
        from easyscreen_pi import web

        class FakeApp:
            sessions = {}
            op_lock = threading.RLock()
            cfg = types.SimpleNamespace(web_password=web.hash_password("hunter22", iters=1000))
            def login_note(self): return ""
            def status(self): return {"version": "x"}
        app = FakeApp()
        srv = web.serve(app, 0); port = srv.server_address[1]
        try:
            def req(method, path, body=None, headers=None):
                c = http.client.HTTPConnection("127.0.0.1", port, timeout=5)
                c.request(method, path, body, headers or {}); r = c.getresponse(); d = r.read(); c.close()
                return r, d
            r, _ = req("POST", "/login", "password=hunter22", {"Content-Type": "application/x-www-form-urlencoded"})
            cookie = r.getheader("Set-Cookie").split(";")[0]
            self.assertEqual(req("GET", "/api/status", headers={"Cookie": cookie})[0].status, 200)
            r, _ = req("POST", "/logout", "{}", {"Cookie": cookie, "X-ES": "1", "Content-Type": "application/json"})
            self.assertEqual(r.status, 200)
            self.assertEqual(req("GET", "/api/status", headers={"Cookie": cookie})[0].status, 401)   # gone on the Pi too
        finally:
            srv.shutdown()
        s = {"old": 5.0, "live": 1e12}
        web.prune_sessions(s, now=10.0); self.assertEqual(list(s), ["live"])
        s = {"t%d" % i: 100.0 + i for i in range(30)}
        web.prune_sessions(s, now=0.0); self.assertEqual(len(s), web.MAX_SESSIONS - 1); self.assertNotIn("t0", s)

    def test_f02_failed_swap_puts_old_version_back(self):
        from easyscreen_pi import persist as pm
        root = tempfile.mkdtemp(); app = os.path.join(root, "app")
        os.makedirs(app); open(os.path.join(app, "v"), "w").write("old")
        new = tempfile.mkdtemp(); open(os.path.join(new, "v"), "w").write("new")
        p = pm.Persist(lower="/nonexistent", active=False)
        real = os.rename

        def flaky(a, b):
            if a.endswith(".stage"):
                raise OSError("disk full")
            return real(a, b)
        os.rename = flaky
        try:
            self.assertRaises(OSError, p.replace_dir, new, app)
        finally:
            os.rename = real
        self.assertEqual(open(os.path.join(app, "v")).read(), "old")             # still a program to start

    def test_f02_guard_restores_missing_program_at_once(self):
        import subprocess
        d = tempfile.mkdtemp(); starts = os.path.join(d, "starts")
        os.makedirs(os.path.join(d, "easyscreen_pi.prev")); open(os.path.join(d, "easyscreen_pi.prev", "v"), "w").write("old")
        mountinfo = os.path.join(d, "mountinfo")
        with open(mountinfo, "w") as f:
            f.write("30 1 179:2 / / rw - ext4 /dev/mmcblk0p2 rw\n")
        env = dict(os.environ, ES_DIR=d, ES_STARTS=starts, ES_MOUNTINFO=mountinfo)
        subprocess.run(["sh", os.path.join(ROOT, "pi", "guard.sh")], env=env, check=True, capture_output=True)
        self.assertEqual(open(os.path.join(d, "easyscreen_pi", "v")).read(), "old")   # first start, no marker needed

    def test_f02_marker_written_before_swap(self):
        from easyscreen_pi.persist import Persist
        from unittest.mock import patch
        with tempfile.TemporaryDirectory() as root:
            app, new, marker = (os.path.join(root, n) for n in ("app", "new", ".updated"))
            os.mkdir(app); os.mkdir(new)
            real = os.rename
            def rename(a, b):
                if a.endswith(".stage"):
                    self.assertTrue(os.path.isfile(marker))
                    self.assertTrue(os.path.isdir(app + ".prev"))
                return real(a, b)
            with patch("os.rename", side_effect=rename):
                Persist(active=False).replace_dir(new, app, marker=marker)
            self.assertTrue(os.path.isfile(marker))

    def test_f03_f04_gps_rejects_impossible_fixes(self):
        from easyscreen_pi import gps

        def rmc(lat, ns, lon, ew, kn="010.0"):
            body = "GPRMC,123519,A,%s,%s,%s,%s,%s,084.4,230394,003.1,W" % (lat, ns, lon, ew, kn)
            c = 0
            for ch in body:
                c ^= ord(ch)
            return "$%s*%02X" % (body, c)
        self.assertIsNotNone(gps.parse_rmc(rmc("4304.500", "N", "08924.000", "W")))
        for bad in (rmc("9900.000", "N", "19900.000", "E"), rmc("nan", "N", "08924.000", "W"), rmc("4364.000", "N", "08924.000", "W"),
                    rmc("4304.500", "E", "08924.000", "W"), rmc("4304.500", "N", "inf", "W")):
            self.assertIsNone(gps.parse_rmc(bad), bad)
        self.assertIsNone(gps.parse_rmc(rmc("4304.500", "N", "08924.000", "W", kn="nan"))[2])
        src = open(os.path.join(ROOT, "pi", "easyscreen_pi", "gps.py")).read()   # a sentence that blows up is counted, not fatal
        self.assertIn("self.bad += 1", src)
        self.assertEqual(gps.Gps(setting="off").bad, 0)

    def test_f05_csv_formulas_neutralised(self):
        from easyscreen_pi import eventlog
        log = eventlog.EventLog(os.path.join(tempfile.mkdtemp(), "d.db"), clock=lambda: 1000.0)
        for lab in ("=1+1", "+cmd", "-2", "@SUM(A1)", "plain, with \"quotes\"\nand a newline"):
            log.add("hit", "P", key="b aa", label=lab, score=80, rssi=-60)
        import csv as _csv
        rows = list(_csv.reader(io.StringIO(log.export_csv())))[1:]
        labels = [r[5] for r in rows]
        self.assertEqual(labels[:4], ["'=1+1", "'+cmd", "'-2", "'@SUM(A1)"])
        self.assertEqual(labels[4], 'plain, with "quotes"\nand a newline')
        self.assertEqual(rows[0][6], "80"); self.assertEqual(rows[0][7], "-60")   # numbers stay numbers

    def test_f06_status_saved_matches_cache(self):
        from easyscreen_pi import eventlog
        path = os.path.join(tempfile.mkdtemp(), "d.db")
        log = eventlog.EventLog(path, clock=lambda: 1000.0)
        log.set_status("id:new", "ignore")                                        # no row yet: one is made
        self.assertEqual(log.status_of(["id:new"]), "ignore")
        self.assertEqual(log.db.execute("SELECT status FROM learn WHERE key = 'id:new'").fetchone(), ("ignore",))
        self.assertEqual(eventlog.EventLog(path, clock=lambda: 1.0).status_of(["id:new"]), "ignore")   # same after a restart
        self.assertRaises(ValueError, log.set_status, "", "ignore")

    def test_f07_wrong_shaped_state_file(self):
        d = tempfile.mkdtemp(); cfg = Config(CONF); cfg.state_path = os.path.join(d, "state.json")
        for text, want in (('[1, 2]', {}), ('"x"', {}), ('{"display": ["a"]}', {}), ('{"display": "AA:BB"}', {"display": "AA:BB"}),
                           ("{broken", {})):
            open(cfg.state_path, "w").write(text)
            self.assertEqual(cfg.load_state(), want, text)

    def test_f08_pause_refuses_without_close(self):
        r = spmod.SpotterReader("/dev/fake", 0, on_line=lambda l: None)
        r.thread = types.SimpleNamespace(is_alive=lambda: True)                  # a reader that never lets go
        self.assertRaises(IOError, r.pause, 0.2)
        self.assertFalse(r.paused.is_set())                                      # and it isn't left paused
        threading.Timer(0.05, r.closed.set).start()                              # one that does let go
        r.thread = types.SimpleNamespace(is_alive=lambda: True)
        self.assertEqual(r.pause(2.0), "/dev/fake")

    def test_f12_mark_is_one_transaction(self):
        from easyscreen_pi import eventlog
        log = eventlog.EventLog(os.path.join(tempfile.mkdtemp(), "d.db"), clock=lambda: 1000.0)
        real = log.db

        class Boom:                                                               # the mark's own log line fails
            def __init__(self, db): self.db = db
            def execute(self, sql, *a):
                if sql.startswith("INSERT INTO events"):
                    raise sqlite3.OperationalError("disk I/O error")
                return self.db.execute(sql, *a)
            def __getattr__(self, n): return getattr(self.db, n)
        log.db = Boom(real)
        self.assertRaises(sqlite3.OperationalError, log.mark_keys, False, ["id:aa"])
        log.db = real
        self.assertEqual(real.execute("SELECT COUNT(*) FROM learn").fetchone(), (0,))   # no half-saved counts

    def test_f13_saves_wait_for_update_and_one_job(self):
        from easyscreen_pi import control
        app = control.App.__new__(control.App)
        app.job = {"running": True}; app.op_lock = threading.RLock()
        app.backups = types.SimpleNamespace(running=False)
        app.hardware_test = types.SimpleNamespace(running=False)
        self.assertRaises(ValueError, app.save_settings, {})
        self.assertRaises(ValueError, app.action, "restart")
        self.assertRaises(ValueError, app.start_job, "pi")

    def test_f13_persist_one_at_a_time(self):
        from easyscreen_pi.persist import Persist
        lower = tempfile.mkdtemp(); root = tempfile.mkdtemp()
        state = {"rw": 0, "bad": 0}

        def remount(l, rw):
            state["rw"] += 1 if rw else -1
            if state["rw"] > 1:
                state["bad"] += 1                                                 # two saves overlapping
            time.sleep(0.01)
        p = Persist(lower=lower, active=True, remount=remount)
        ts = [threading.Thread(target=p.write, args=(os.path.join(root, "f%d" % i), "x")) for i in range(8)]
        [t.start() for t in ts]; [t.join() for t in ts]
        self.assertEqual(state["bad"], 0)
        self.assertEqual(sorted(os.listdir(root)), ["f%d" % i for i in range(8)])    # no stray temp files

    def test_f16_rtl_power_messages_are_drained(self):
        src = open(os.path.join(ROOT, "pi", "easyscreen_pi", "sdr.py")).read()
        self.assertIn("proc.stderr.readline()", src)
        self.assertNotIn("proc.stderr.read()", src)



class HealthAndAccuracy(unittest.TestCase):
    def test_health_check(self):
        from easyscreen_pi import health
        now = 10000.0
        hub = types.SimpleNamespace(sp_last=now - 5)
        cfg = types.SimpleNamespace(spotter_port="auto", sdr_enabled="on", gps_port="auto")
        sdrs = types.SimpleNamespace(health=lambda n: {"SDR1": {"state": "ok", "why": ""}, "SDR2": {"state": "down", "why": "no RTL-SDR plugged in"}})
        gps = types.SimpleNamespace(port=None, lat=None, t=0)
        items = health.check(hub, types.SimpleNamespace(up=True), types.SimpleNamespace(path="/dev/ttyUSB0"), sdrs, gps,
                             types.SimpleNamespace(usb=lambda: False), cfg, now)
        st = {i["name"]: i["state"] for i in items}
        self.assertEqual(st, {"Display": "ok", "Spotter": "ok", "SDR1": "ok", "SDR2": "down", "GPS": "off", "USB drive": "down"})
        self.assertEqual(health.down(items), ["SDR2", "USB drive"])
        hub.sp_last = now - 200                                                   # a Spotter gone quiet
        self.assertEqual({i["name"]: i["state"] for i in health.check(hub, None, types.SimpleNamespace(path="/dev/ttyUSB0"), None, gps,
                          None, cfg, now)}["Spotter"], "down")

    def test_spotter_recovery_stays_visible_as_fault(self):
        from easyscreen_pi import health
        cfg = types.SimpleNamespace(spotter_port="auto", sdr_enabled="off", gps_port="off", usb_expected=False)
        hub = types.SimpleNamespace(sp_last=time.time())  # even recent debug output cannot mask a fault
        r = spmod.SpotterReader("auto", 0, on_line=lambda l: None)
        r.path = "/dev/fake"
        r.recovery_attempts = 1
        items = health.check(hub, None, r, None, None, None, cfg)
        self.assertIn("Spotter", health.down(items))
        self.assertIn("attempting recovery", next(i["why"] for i in items if i["name"] == "Spotter"))
        r.last_valid = time.monotonic()
        r.connection_ready = True
        self.assertNotIn("Spotter", health.down(health.check(hub, None, r, None, None, None, cfg)))
        r.paused.set()
        self.assertIn("Spotter", health.down(health.check(hub, None, r, None, None, None, cfg)))

    def test_sdr_health(self):
        from easyscreen_pi.radio import SdrManager
        m = SdrManager(Config(CONF), lambda d, e: None)
        m.tasks = {"SDR1": None, "SDR2": None}
        m.last = {"SDR1": 1000.0, "SDR2": 0.0}; m.why = {"SDR1": "", "SDR2": "no RTL-SDR plugged in"}; m.started = {"SDR1": 0, "SDR2": 0}
        h = m.health(1010.0)
        self.assertEqual(h["SDR1"]["state"], "ok"); self.assertEqual(h["SDR2"], {"state": "down", "why": "no RTL-SDR plugged in"})
        self.assertEqual(m.health(1100.0)["SDR1"]["state"], "down")                # no sweeps for 30 s+
        m.why["SDR2"] = "starting"; m.started["SDR2"] = 1090.0
        self.assertEqual(m.health(1100.0)["SDR2"]["state"], "wait")

    def test_sdr_recovery_metrics_and_health(self):
        from easyscreen_pi import radio
        from unittest.mock import patch
        cfg = Config(CONF)
        manager = radio.SdrManager(cfg, lambda *a: None)
        clock = [100.0]
        async def fake_run(cfg, on_sweep, *args, on_why=None, on_restart=None):
            on_sweep([788000000], [-40])
            clock[0] += 2
            on_sweep([788000000], [-40])
            on_restart("USB error")
            on_why("USB error; restarting")
            name = next(iter(manager.tasks))
            self.assertEqual(manager.health()[name]["state"], "down")
            clock[0] += 60
            on_sweep([788000000], [-40])
            clock[0] += 4
            on_sweep([788000000], [-40])
            d = manager.diagnostics(name)
            self.assertEqual(d["restarts"], 1)
            self.assertEqual(d["last_error"], "USB error")
            self.assertEqual(d["interval_s"], 4)
            self.assertEqual(d["avg_interval_s"], 3)
            self.assertEqual(d["max_interval_s"], 4)
            self.assertEqual(manager.health()[name]["state"], "ok")
        async def go():
            manager.apply({})
            await asyncio.gather(*(task for task, _, _ in manager.tasks.values()))
        # Only the module's performance clock, not the asyncio event loop clock.
        fake_time = types.SimpleNamespace(monotonic=lambda: clock[0], time=time.time)
        with patch.object(radio, "time", fake_time), patch.object(radio.sdrmod, "run", fake_run):
            asyncio.run(go())

    def test_w_line_to_display(self):
        out = []
        h = hubmod.Hub("", out.append, clock=lambda: 1000.0)
        h.set_health(["SDR2", "USB drive"]); h.set_health(["SDR2", "USB drive"])
        self.assertEqual([l for l in out if l.startswith("W|")], ["W|2|SDR2,USB drive"])    # once per change
        self.assertIn("W|2|SDR2,USB drive", h.snapshot())                                    # and on every reconnect
        h.set_health([]); self.assertEqual(out[-1], "W|0|")

    def test_accuracy_counts_encounters(self):
        from easyscreen_pi import eventlog
        now = [0.]
        log = eventlog.EventLog(os.path.join(tempfile.mkdtemp(), "d.db"), clock=lambda: now[0])
        hit = lambda t, score=90, label="Body cam": log.add("hit", "P", label=label, score=score, info={"v": "0.3.32"}, t=t)
        for t in (1000, 1020, 1070):                      # one police car, many hits: one encounter
            hit(t)
        hit(1080, 60)                                     # a hint never counts as right
        log._count(True, {}, None, 1075)
        hit(2000); log._count(False, {}, None, 2010)      # wrong
        hit(3000); log._count(True, {}, None, 3005); log._count(False, {}, None, 3010)    # both kinds: unknown
        hit(4000); now[0] = 4005; log.mark_keys(False, ["oui:00:11:22"])                  # that device only
        hit(5000); log._count(False, {}, None, 5005); log.add("lockout", "P", t=5005.5)   # the same, saved before 0.3.32
        log._count(True, {}, None, 9000)                  # police nobody alerted on
        now[0] = 10000
        a = log.accuracy()
        self.assertEqual(a["total"], {"encounters": 5, "right": 1, "wrong": 1, "unknown": 3, "hints": 1,
                                      "guess_right": 0, "guess_wrong": 0})
        self.assertEqual((a["police_marks"], a["not_marks"], a["device_marks"], a["no_pi_alert"], a["no_detector_alert"]), (3, 2, 2, 1, 3))
        self.assertIsNone(a["rules"][0]["percent"])

    def test_guessed_marks_label_nothing(self):
        from easyscreen_pi import eventlog
        log = eventlog.EventLog(os.path.join(tempfile.mkdtemp(), "d.db"), clock=lambda: 2000.0)
        log.add("hit", "P", label="Body cam", score=90, info={"v": "0.3.35"}, t=1000)
        log.mark(True, t=1005, info={"basis": "believed"})
        a = log.accuracy()
        self.assertEqual((a["total"]["right"], a["total"]["unknown"], a["police_marks"], a["guessed_marks"]), (0, 1, 0, 1))
        self.assertEqual((a["total"]["guess_right"], a["versions"][0]["guess_right_of"]), (1, [0.5, 0.5]))
        log.mark(True, t=1006, info={"basis": "seen"})
        a = log.accuracy()
        self.assertEqual((a["total"]["right"], a["police_marks"], a["seen_marks"]), (1, 1, 1))

    def test_guess_counts_half_when_learning(self):
        from easyscreen_pi import eventlog
        log = eventlog.EventLog(os.path.join(tempfile.mkdtemp(), "d.db"), clock=lambda: 2000.0)
        log.seen(["oui:00:11:22"], t=1000)
        for _ in range(3):
            log.mark(True, t=1001, info={"basis": "believed"})
        self.assertEqual(log.learn_table()["suggest_police"], [])                  # 1.5: not yet two sightings' worth
        log.mark(True, t=1001, info={"basis": "believed"})
        self.assertEqual(log.learn_table()["suggest_police"][0]["pos"], 2)
        self.assertEqual(log.share_patterns()[0]["pos"], 2)

    def test_share_counts_encounters(self):
        from easyscreen_pi import control, eventlog
        d = tempfile.mkdtemp()
        log = eventlog.EventLog(os.path.join(d, "d.db"), clock=lambda: 5000.0)
        for at, name in ((1000, "Learned: a"), (1010, "Learned: b"), (2000, "Body cam")):
            log.add("hit", "P", label=name, score=90, info={"v": "0.3.37"}, t=at)
        log.mark(True, t=1015, info={"basis": "seen"})
        log.mark(True, t=2005, info={"basis": "believed"})
        app = control.App.__new__(control.App)
        state = {}
        app.cfg = types.SimpleNamespace(area_state="WI", share_email="", load_state=lambda: state, save_state=state.update)
        app.hub = types.SimpleNamespace(sp={})
        app._events = lambda: log
        data = app.share()["data"]
        rows = {r["name"]: r for r in data["encounter_accuracy"]["rules"]}
        self.assertEqual((rows["Learned gear (your own)"]["encounters"], rows["Learned gear (your own)"]["right"]), (1, 1))
        self.assertEqual((rows["Body cam"]["unknown"], rows["Body cam"]["guess_right"]), (1, 1))
        old = {r["name"]: r for r in data["accuracy"]["rules"]}
        self.assertEqual((old["Body cam"]["police"], old["Body cam"]["unmarked"]), (0, 1))

    def test_private_looking_rows_are_left_out(self):
        from easyscreen_pi.privacy import safe_rows
        keep = [{"key": "oui:00:30:44"}, {"key": "svc:0000fe6b-0000-1000-8000-00805f9b34fb"}, {"name": "Pi 0.3.35"}]
        drop = [{"desc": "a@b.com"}, {"desc": "AA:BB:CC:DD:EE:FF"}, {"desc": "192.168.1.4"}, {"x": ["43.07312"]}]
        self.assertEqual(safe_rows(keep + drop), keep)

    def test_accuracy_percentage_needs_thirty(self):
        from easyscreen_pi import eventlog
        log = eventlog.EventLog(os.path.join(tempfile.mkdtemp(), "d.db"), clock=lambda: 1e9)
        for i in range(30):
            if i == 29:
                self.assertIsNone(log.accuracy()["versions"][0]["percent"])
            log.add("hit", "P", label="Body cam", score=90, info={"v": "0.3.32"}, t=1000 * i)
            log._count(i % 3 != 0, {}, None, 1000 * i + 5)
        self.assertEqual(log.accuracy()["rules"][0]["percent"], 67)

    def test_hit_accuracy_for_sharing(self):
        from easyscreen_pi import eventlog
        log = eventlog.EventLog(os.path.join(tempfile.mkdtemp(), "d.db"), clock=lambda: 1e9)
        t = 10000.0
        # drive: a body cam alert 30 s before a police mark; a router hint before a not-police mark; an unmarked alert
        log.add("hit", "P", key="b aa", label="Axon body cam", score=90, info={"v": "0.3.3"}, t=t)
        log.add("det", "KA", key="KA 34.7", label="KA 34.700 GHz", score=6, t=t + 10)
        log._count(True, {}, None, t + 30)
        log.add("hit", "F", key="w bb", label="Cradlepoint (OUI)", score=60, info={"v": "0.3.3"}, t=t + 1000)
        log._count(False, {}, None, t + 1020)
        log.add("hit", "P", key="b cc", label="Axon body cam", score=90, info={"v": "0.3.3"}, t=t + 5000)
        log.add("combo", "P", key="combo", label="Likely police vehicle", score=85, info={"parts": "gear+radio"}, t=t + 8000)
        log._count(True, {}, None, t + 8010)
        log._count(True, {}, None, t + 9000)                                     # police nobody caught
        a = log.hit_accuracy()
        r = {x["name"]: x for x in a["rules"]}
        self.assertEqual((r["Axon body cam"]["alerts"], r["Axon body cam"]["police"], r["Axon body cam"]["unmarked"], r["Axon body cam"]["right"]), (2, 1, 1, 100))
        self.assertEqual((r["Cradlepoint (OUI)"]["hints"], r["Cradlepoint (OUI)"]["not"], r["Cradlepoint (OUI)"]["right"]), (1, 1, 0))
        self.assertEqual(r["Combination: gear+radio"]["police"], 1)
        self.assertEqual((a["police_marks"], a["not_marks"], a["pi_caught"], a["detector_caught"], a["both_missed"], a["pi_only"]), (3, 1, 2, 1, 1, 1))
        v = {x["name"]: x for x in a["versions"]}
        self.assertEqual(v["0.3.3"]["alerts"], 2); self.assertEqual(v["before 0.3.3"]["alerts"], 1)



class ShareLearned(unittest.TestCase):
    """Share what it learned: nothing that points at a person or place leaves; the merge needs several boxes."""

    def _log(self):
        from easyscreen_pi import eventlog
        log = eventlog.EventLog(os.path.join(tempfile.mkdtemp(), "d.db"), clock=lambda: 1e9)
        for police in (True, True):
            log._count(police, {"id:aa:bb:cc:dd:ee:ff": "this device", "oui:00:30:44": "Bluetooth maker 00:30:44",
                                "bname:AXON-#": 'Bluetooth named like "AXON-#"', "bname:Jim's iPhone": "Bluetooth named like Jim's iPhone"},
                        (43.07, -89.4), 1000.0)
        log._count(False, {"ssid:CityBus-#": 'Wi-Fi named like "CityBus-#"'}, (43.0, -89.0), 2000.0)
        log.set_status("u16:fe6c", "rule")
        return log

    def test_share_has_no_addresses_places_or_times(self):
        log = self._log()
        for _ in range(2):
            log.mark_keys(True, ["ssid:PRIVATE-HOME"], descs={"ssid:PRIVATE-HOME": "Private synthetic network"})
        keys = [r["key"] for r in log.share_patterns()]
        self.assertNotIn("ssid:PRIVATE-HOME", keys)
        self.assertIn("oui:00:30:44", keys); self.assertIn("bname:AXON-#", keys); self.assertIn("u16:fe6c", keys)
        self.assertNotIn("id:aa:bb:cc:dd:ee:ff", keys)                            # no single devices
        self.assertNotIn("bname:Jim's iPhone", keys)                              # no one's own device name
        self.assertNotIn("ssid:CityBus-#", keys)                                  # a name seen at one mark only
        text = json.dumps(log.share_patterns())
        for bad in ("43.07", "-89.4", "1000", "aa:bb:cc"):
            self.assertNotIn(bad, text)

    def test_app_share_file(self):
        from easyscreen_pi import control
        app = control.App.__new__(control.App)
        d = tempfile.mkdtemp()
        app.cfg = types.SimpleNamespace(area_state="WI", share_email="jim@example.com", state_path=os.path.join(d, "s.json"))
        app.cfg.load_state = lambda: json.load(open(app.cfg.state_path)) if os.path.exists(app.cfg.state_path) else {}
        app.cfg.save_state = lambda st: json.dump(st, open(app.cfg.state_path, "w"))
        app.hub = types.SimpleNamespace(sp={"fw": "0.3.0"})
        log = self._log()
        app._events = lambda: log
        a = app.share(); b = app.share()
        self.assertEqual(a["email"], "jim@example.com")
        self.assertEqual(a["data"]["box"], b["data"]["box"])                     # the same random name every time
        self.assertEqual(set(a["data"]), {"kind", "format", "box", "month", "pi", "spotter", "state", "patterns", "accuracy", "encounter_accuracy", "consent"})
        self.assertRegex(a["data"]["month"], r"^\d{4}-\d{2}$")

    def test_merge_needs_several_boxes(self):
        sys.path.insert(0, os.path.join(ROOT, "tools"))
        import merge_learned as ml
        inbox = tempfile.mkdtemp()
        def box(name, pats, month="2026-12"):
            return {"kind": "easyscreen-learned", "format": 1, "box": name, "month": month, "patterns": pats,
                    "accuracy": {"rules": [{"name": "Axon body cam", "alerts": 2, "hints": 0, "police": 2, "not": 0, "unmarked": 0}], "versions": []}}
        gear = {"key": "oui:00:30:44", "desc": "Bluetooth maker 00:30:44", "pos": 3, "neg": 0, "status": "candidate"}
        bus = {"key": "ssid:CityBus-#", "desc": "Wi-Fi named like CityBus-#", "pos": 2, "neg": 0, "status": "candidate"}
        json.dump(box("a", [gear, bus, {"key": "id:aa", "desc": "x", "pos": 9, "neg": 0, "status": "rule"}]), open(os.path.join(inbox, "a.json"), "w"))
        json.dump(box("a", [gear, bus], "2026-11"), open(os.path.join(inbox, "a-old.json"), "w"))     # the same box again
        json.dump(box("b", [gear]), open(os.path.join(inbox, "b.json"), "w"))
        open(os.path.join(inbox, "c.txt"), "w").write("EasyScreen learned data. Please send it as it is:\n\n" + json.dumps(box("c", [gear])))
        import email.message
        m = email.message.EmailMessage(); m["Subject"] = "EasyScreen learned data"; m.set_content("attached")
        m.add_attachment(json.dumps(box("d", [dict(bus, pos=0, neg=3)])).encode(), maintype="application", subtype="json", filename="x.json")
        open(os.path.join(inbox, "d.eml"), "wb").write(bytes(m))
        out, boxes = ml.merge(ml.read_inbox(inbox), min_boxes=3)
        self.assertEqual(len(boxes), 4)
        self.assertEqual([r["key"] for r in out["rules"]], ["oui:00:30:44"])     # 3 boxes; the bus only 1 (and 1 against)
        self.assertEqual(out["rules"][0]["boxes"], 3)
        rp = os.path.join(inbox, "r.csv"); ml.report(boxes, rp)
        self.assertIn("Axon body cam,4,8", open(rp).read())

    def test_community_list_in_the_hub(self):
        from easyscreen_pi import eventlog
        d = tempfile.mkdtemp(); p = os.path.join(d, "learned.json")
        json.dump({"rules": [{"key": "bname:GTX-#", "desc": 'Bluetooth named like "GTX-#"', "boxes": 4}, {"key": "id:aa", "desc": "x"}]}, open(p, "w"))
        out = []
        h = hubmod.Hub("", out.append, clock=lambda: 5000.0)
        self.assertEqual(h.load_community(p), 1)                                 # no single devices, even if one is there
        h.spotter_line("U|b|11:22:33:44:55:77|-60|0|0a12|-|GTX-4410")
        hl = [l for l in out if l.startswith("H|b|11:22:33:44:55:77|P|65|65|")]
        self.assertTrue(hl and "Community: Bluetooth named like" in hl[0] and hl[0].endswith("|Community"), out)
        h.events = eventlog.EventLog(os.path.join(d, "e.db"), clock=lambda: 5000.0)   # your own "ignore" wins
        h.events.set_status("bname:GTX-#", "ignore")
        out.clear(); h.spotter_line("U|b|11:22:33:44:55:88|-60|0|0a12|-|GTX-5510")
        self.assertFalse([l for l in out if l.startswith("H|b|11:22:33:44:55:88")])

    def test_share_email_setting(self):
        from easyscreen_pi import web
        self.assertEqual(web.validate({"share.email": "jim@example.com"}), {("share", "email"): "jim@example.com"})
        self.assertEqual(web.validate({"share.email": ""}), {("share", "email"): ""})
        self.assertRaises(ValueError, web.validate, {"share.email": "not an address"})


def _uls_zip(path):
    """A tiny l_LMpriv.zip in the FCC's layout (pipe-delimited, one .dat per record type)."""
    def rec(*f):
        return "|".join(str(x) for x in f) + "\r\n"
    def pad(fields, n):
        return fields + [""] * (n - len(fields))
    hd = en = lo = fr = ""
    lic = [  # usi, call, status, svc, name, county, state, lat dms, lon dms, freqs [(mhz, class)]
        (1, "KA1", "A", "PW", "DANE, COUNTY OF", "Dane", "WI", (43, 4, 30, "N"), (89, 24, 0, "W"), [(155.43, "FB2"), (159.1, "MO")]),
        (2, "WQ2", "A", "YE", "CITY OF MADISON POLICE DEPT", "Dane", "WI", (43, 4, 0, "N"), (89, 23, 0, "W"), [(856.4625, "FB2"), (856.7375, "FB8")]),
        (3, "WQ3", "E", "PW", "EXPIRED VILLAGE", "Dane", "WI", (43, 0, 0, "N"), (89, 0, 0, "W"), [(154.0, "MO")]),
        (4, "WQ4", "A", "IG", "ACME TRUCKING", "Dane", "WI", (43, 0, 0, "N"), (89, 0, 0, "W"), [(151.0, "MO")]),
        (5, "WQ5", "A", "SG", "STATE OF WISCONSIN", "Rock", "WI", (42, 40, 0, "N"), (89, 1, 0, "W"), [(772.25, "FB2"), (453.1, "MO")]),
        (6, "WQ6", "A", "PW", "COOK COUNTY SHERIFF", "Cook", "IL", (41, 50, 0, "N"), (87, 40, 0, "W"), [(460.1, "MO")]),
    ]
    for usi, call, st_, svc, name, county, state, la, lo_, fs in lic:
        hd += rec(*pad(["HD", usi, "", "", call, st_, svc], 10))
        en += rec(*pad(["EN", usi, "", "", call, "L", "", name], 10))
        lo += rec(*pad(["LO", usi, "", "", call, "", "", "", "1", "", "", "", "", county, state, "", "", "", "",
                        la[0], la[1], la[2], la[3], lo_[0], lo_[1], lo_[2], lo_[3]], 30))
        for mhz, cls in fs:
            fr += rec(*pad(["FR", usi, "", "", call, "", "1" if cls != "MO" else "2", "1", cls, "", "%.5f" % mhz], 15))
    import zipfile
    with zipfile.ZipFile(path, "w") as z:
        for n, t in (("HD.dat", hd), ("EN.dat", en), ("LO.dat", lo), ("FR.dat", fr)):
            z.writestr(n, t)


class Freqs(unittest.TestCase):
    def setUp(self):
        from easyscreen_pi import freqs as fq
        self.fq = fq
        self.tmp = tempfile.mkdtemp()
        z = os.path.join(self.tmp, "l_LMpriv.zip"); _uls_zip(z)
        self.out = os.path.join(self.tmp, "freqs")
        fq.build(z, self.out, log=lambda *a: None)

    def test_build(self):
        d = self.fq.load(self.out, "WI")
        rows = {(r[0], d["names"][r[4]]): r for r in d["rows"]}
        self.assertIn((159.1, "DANE, COUNTY OF"), rows)                     # mobile: as is
        self.assertNotIn((155.43, "DANE, COUNTY OF"), rows)                 # VHF base: not a radio's TX
        self.assertIn((811.4625, "CITY OF MADISON POLICE DEPT"), rows)     # 800 base -> -45
        self.assertIn((802.25, "STATE OF WISCONSIN"), rows)                # 700 base -> +30
        self.assertEqual(rows[(811.4625, "CITY OF MADISON POLICE DEPT")][6], 1)
        self.assertEqual(rows[(159.1, "DANE, COUNTY OF")][6], 0)
        self.assertFalse(any("EXPIRED" in n or "ACME" in n for n in d["names"]))
        self.assertAlmostEqual(rows[(159.1, "DANE, COUNTY OF")][1], 43.075, places=3)   # the mobile took the license's site
        self.assertTrue(os.path.exists(os.path.join(self.out, "IL.json.gz")))
        self.assertEqual(self.fq.states_near(self.out, 43.07, -89.4, 40), ["WI"])
        self.assertEqual(self.fq.states_near(self.out, 41.9, -87.7, 40), ["IL"])

    def test_incomplete_coordinates(self):
        # A missing longitude must not abort the build or poison the fallback.
        import zipfile
        source = os.path.join(self.tmp, "l_LMpriv.zip")
        malformed = os.path.join(self.tmp, "incomplete.zip")
        with zipfile.ZipFile(source) as src, zipfile.ZipFile(malformed, "w") as dst:
            for entry in src.namelist():
                data = src.read(entry)
                if entry == "LO.dat":
                    rows = [line.split("|") for line in data.decode("latin-1").splitlines()]
                    incomplete = rows[0].copy()
                    incomplete[8] = "2"
                    incomplete[23:27] = ["", "", "", ""]
                    # This invalid site precedes the valid site for the same license.
                    # Mobile location 2 must fall back to the valid site.
                    rows.insert(0, incomplete)
                    # License 2 has no valid fallback in this fixture.
                    for row in rows:
                        if row[1] == "2":
                            row[23:27] = ["", "", "", ""]
                    data = ("\n".join("|".join(row) for row in rows) + "\n").encode("latin-1")
                elif entry == "FR.dat":
                    rows = [line.split("|") for line in data.decode("latin-1").splitlines()]
                    bad = rows[1].copy()
                    bad[10] = "nan"
                    rows.append(bad)
                    data = ("\n".join("|".join(row) for row in rows) + "\n").encode("latin-1")
                dst.writestr(entry, data)
        self.fq.build(malformed, self.out, log=lambda *a: None)
        data = self.fq.load(self.out, "WI")
        rows = {row[0]: row for row in data["rows"]}
        self.assertEqual(set(rows), {159.1, 802.25, 453.1})
        self.assertAlmostEqual(rows[159.1][1], 43.075, places=3)
        self.assertAlmostEqual(rows[159.1][2], -89.4, places=3)
        self.assertTrue(self.fq.load(self.out, "IL")["rows"])

    def test_select_and_bands(self):
        d = self.fq.load(self.out, "WI")
        dane = self.fq.select(d, ["Dane County"])
        self.assertEqual(dane, {159.1: 0, 811.4625: 1, 811.7375: 1})
        self.assertEqual(self.fq.select(d, ["Dane"], police_only=True), {811.4625: 1, 811.7375: 1})
        near = self.fq.select(d, center=(42.7, -89.0), radius_km=20)      # around Rock County's site
        self.assertEqual(set(near), {802.25, 453.1})
        from easyscreen_pi.config import Band
        bands = {b.name: b for b in self.fq.local_bands(dane, Band)}
        self.assertEqual(set(bands), {"local_vhf_e", "local_800_p"})
        self.assertEqual(bands["local_800_p"].cat, "P"); self.assertEqual(bands["local_vhf_e"].score, 45)
        self.assertEqual(len(bands["local_800_p"].channels), 2); self.assertEqual(bands["local_800_p"].confirm, 1)

    def test_plan_and_area(self):
        from easyscreen_pi import radio
        cfg = Config(CONF); cfg.freqs_dir = self.out; cfg.area_state = "WI"; cfg.area_counties = ["Dane"]
        a = radio.Area(cfg)
        chans = a.manual()
        p = radio.plan(cfg, chans)
        self.assertEqual(len(p), 1)                                          # one dongle: VHF left out
        names = [b.name for b in p[0][5]]
        self.assertIn("local_800_p", names); self.assertNotIn("ps800", names); self.assertIn("band14_ul", names)
        cfg.dongles = 2
        p = radio.plan(cfg, chans)
        self.assertEqual([x[0] for x in p], ["SDR 1 (700/800 MHz)", "SDR 2 (VHF)"])
        self.assertEqual(p[1][1], "1"); self.assertAlmostEqual(p[1][4], 12.5e3)
        self.assertTrue(p[1][2] < 159.1e6 < p[1][3])
        self.assertTrue(a.at(42.7, -89.0))                                   # GPS: Rock County now
        self.assertEqual(set(a.chans), {802.25, 453.1})
        self.assertFalse(a.at(42.72, -89.01))                                # moved 2 km: keep

    def test_region_follows_gps(self):
        from easyscreen_pi import radio
        cfg = Config(CONF); cfg.freqs_dir = self.out; cfg.dongles = 2
        a = radio.Area(cfg)
        self.assertTrue(a.at(43.0731, -89.4012))                             # Madison
        p = radio.plan(cfg, a.chans)
        self.assertLess(p[0][3], 820e6)                                      # 700/800 sweep stops above 815
        self.assertTrue(155.8e6 < p[1][2] and p[1][3] < 160e6)               # VHF: just the hand-picked window
        self.assertTrue(a.at(42.7, -89.0))                                   # Rock County: back to the files
        self.assertEqual(set(a.chans), {802.25, 453.1})
        self.assertEqual(radio.plan(cfg, a.chans)[1][0], "SDR 2 (UHF)")     # no VHF there
        self.assertEqual(radio.plan(cfg, {159.1: 0, 453.1: 1})[-1][0], "SDR 2 (VHF)")   # VHF wins over police UHF
        self.assertTrue(a.at(43.0731, -89.4012))
        self.assertTrue(a.at(20.0, -100.0))                                  # no channel file there: region dropped
        self.assertNotIn(159.21, a.chans)
        cfg.freqs_dir = os.path.join(self.tmp, "none")                       # no files at all: region still works
        b = radio.Area(cfg)
        self.assertTrue(b.at(43.0731, -89.4012))
        self.assertIn(159.21, b.chans)

    def test_car_inputs(self):
        site = (43.0, -89.0, "Dane", "WI")
        recs = {"DANE, COUNTY OF": [(154.0925, "FB8", site), (154.0925, "MO8", site), (158.775, "MO8", site),
                                    (158.82, "FX1", site), (158.86, "MO", site), (154.07, "MO", site)],
                "ANYTOWN FIRE DEPT": [(155.0, "MO8", site)]}
        self.assertEqual({r[0] for r in self.fq.car_inputs(recs)}, {158.775, 158.82, 158.86})
        data = {"inputs": [[158.775, 43.0, -89.0, "Dane"], [159.0, 45.0, -92.0, "Polk"]]}
        self.assertEqual(self.fq.select_inputs(data, ["Dane County"]), {158.775})
        self.assertEqual(self.fq.select_inputs(data, center=(45.0, -92.0), radius_km=10), {159.0})

    def test_manager_restarts_only_on_range_change(self):
        from easyscreen_pi import radio
        started = []

        async def fake_run(cfg, on_sweep, lo=None, hi=None, bin_hz=None, device=None, name="SDR", **kw):
            started.append((name, lo, hi)); await asyncio.sleep(3600)
        real = radio.sdrmod.run; radio.sdrmod.run = fake_run
        try:
            cfg = Config(CONF); cfg.freqs_dir = self.out; cfg.dongles = 2
            d = self.fq.load(self.out, "WI")

            async def go():
                m = radio.SdrManager(cfg, lambda d, e: None)
                m.apply(self.fq.select(d, ["Dane"])); await asyncio.sleep(0)
                m.apply(self.fq.select(d, ["Dane"])); await asyncio.sleep(0)      # same: nothing restarts
                self.assertEqual(len(started), 2)
                m.apply(self.fq.select(d, ["Rock"])); await asyncio.sleep(0)      # UHF now on SDR 2, 802 on SDR 1
                self.assertEqual(len(started), 4)                     # both ranges moved
                self.assertTrue(any(n == "SDR 2 (UHF)" for n, _, _ in started))
                for t, _, _ in list(m.tasks.values()):
                    t.cancel()
            asyncio.run(go())
        finally:
            radio.sdrmod.run = real


class GpsTest(unittest.TestCase):
    def test_rmc(self):
        from easyscreen_pi import gps
        def nmea(body):
            c = 0
            for ch in body:
                c ^= ord(ch)
            return "$%s*%02X" % (body, c)
        r = gps.parse_rmc(nmea("GNRMC,123519,A,4304.500,N,08924.000,W,038.9,084.4,151226,,,A"))
        self.assertAlmostEqual(r[0], 43.075); self.assertAlmostEqual(r[1], -89.4); self.assertAlmostEqual(r[2], 20.01, places=1)
        self.assertIsNone(gps.parse_rmc(nmea("GPRMC,123519,V,,,,,,,151226,,,N")))
        self.assertIsNone(gps.parse_rmc("$GNRMC,123519,A,4304.500,N,08924.000,W,038.9,084.4,151226,,,A*00"))
        got = []
        g = gps.Gps(lambda *a: got.append(a)); g.feed(nmea("GPRMC,1,A,4304.500,N,08924.000,W,0,0,151226,,,A"))
        self.assertEqual(len(got), 1)


class PersistTest(unittest.TestCase):
    """Writes land in the running system and, with the overlay on, in the read-only lower layer too."""

    def test_overlay_detects_actual_mount_without_boot_flag(self):
        from easyscreen_pi.persist import overlay_on, Persist
        from unittest.mock import patch
        with tempfile.TemporaryDirectory() as root:
            cmdline, mounts = root + "/cmdline", root + "/mountinfo"
            with open(cmdline, "w") as f:
                f.write("root=/dev/mmcblk0p2")
            with open(mounts, "w") as f:
                f.write("30 1 0:28 / / rw - overlay overlay rw\n")
            self.assertTrue(overlay_on(cmdline, mounts))
            self.assertFalse(overlay_on(cmdline, root + "/missing"))
            with open(cmdline, "w") as f:
                f.write("boot=overlay")
            with open(mounts, "w") as f:
                f.write("30 1 179:2 / / rw - ext4 /dev/mmcblk0p2 rw\n")
            self.assertFalse(overlay_on(cmdline, mounts))
            self.assertTrue(overlay_on(cmdline, root + "/missing"))
            # A missing real lower mount must never be remounted by guesswork.
            with patch("easyscreen_pi.persist._mount_type", return_value=None), patch("subprocess.run") as run:
                self.assertRaisesRegex(IOError, "real SD mount", Persist._remount_real, "/media/root-ro", True)
                run.assert_not_called()

    def test_readonly_remount_failure_is_reported(self):
        from easyscreen_pi.persist import Persist
        from unittest.mock import patch
        calls = []
        def remount(lower, rw):
            calls.append(rw)
            if not rw:
                raise OSError("remount failed")
        p = Persist(active=True, remount=remount)
        with patch("os.sync"):
            with self.assertRaisesRegex(IOError, "safely reboot"):
                with p._rw():
                    pass
        self.assertEqual(calls, [True, False])

    def test_write_replace_restore(self):
        from easyscreen_pi.persist import Persist
        root = tempfile.mkdtemp(); lower = tempfile.mkdtemp()
        calls = []
        p = Persist(lower=lower, active=True, remount=lambda l, rw: calls.append(rw))
        f = os.path.join(root, "etc", "x.conf")
        p.write(f, "a = 1\n")
        self.assertEqual(open(f).read(), "a = 1\n"); self.assertEqual(open(lower + f).read(), "a = 1\n")
        self.assertEqual(calls, [True, False])                                   # rw only for the moment of the write
        app = os.path.join(root, "opt", "app")
        os.makedirs(app); open(os.path.join(app, "v"), "w").write("1")
        os.makedirs(lower + app); open(os.path.join(lower + app, "v"), "w").write("1")
        new = tempfile.mkdtemp(); open(os.path.join(new, "v"), "w").write("2")
        from unittest.mock import patch
        import errno
        real = os.rename
        def overlay_rename(a, b):
            if not a.startswith(lower):
                raise OSError(errno.EXDEV, "Invalid cross-device link")
            return real(a, b)
        marker = os.path.join(root, "opt", ".updated")
        with patch("os.rename", side_effect=overlay_rename):
            p.replace_dir(new, app, marker=marker)
            self.assertEqual(open(os.path.join(app, "v")).read(), "1") # live view waits for reboot
            self.assertEqual(open(os.path.join(lower + app, "v")).read(), "2")
            self.assertEqual(open(os.path.join(lower + app + ".prev", "v")).read(), "1")
            self.assertTrue(p.restore_prev(app))
        self.assertEqual(open(os.path.join(lower + app, "v")).read(), "1")
        self.assertTrue(p.pending_update(marker))
        token = p.pending_update(marker)
        p.confirm_update(marker, b"old-token")
        self.assertEqual(p.pending_update(marker), token)
        p.confirm_update(marker, token)
        self.assertIsNone(p.pending_update(marker))
        p.remove(f); self.assertFalse(os.path.exists(f) or os.path.exists(lower + f))
        off = Persist(lower=lower, active=False, remount=lambda l, rw: calls.append("never"))
        off.write(f, "b"); self.assertNotIn("never", calls)

    def test_protected_guard_reboots_after_lower_rollback(self):
        import subprocess
        with tempfile.TemporaryDirectory() as root:
            live, lower = root + "/app", root + "/lower"
            os.makedirs(live + "/easyscreen_pi")
            os.makedirs(lower + live + "/easyscreen_pi.prev")
            with open(lower + live + "/easyscreen_pi.prev/v", "w") as f:
                f.write("old")
            cmdline = root + "/cmdline"
            with open(cmdline, "w") as f:
                f.write("root=/dev/mmcblk0p2")
            mountinfo = root + "/mountinfo"
            with open(mountinfo, "w") as f:
                f.write("30 1 0:28 / / rw - overlay overlay rw\n")
                f.write("31 30 179:2 / %s ro - ext4 /dev/mmcblk0p2 ro\n" % lower)
            log = root + "/commands"
            for n in ("mount", "systemctl", "sync"):
                path = root + "/" + n
                with open(path, "w") as f:
                    f.write('#!/bin/sh\necho "' + n + ' $*" >> "$ES_COMMANDS"\n')
                os.chmod(path, 0o755)
            env = dict(os.environ, ES_DIR=live, ES_LOWER=lower, ES_STARTS=root+"/starts",
                       ES_CMDLINE=cmdline, ES_MOUNTINFO=mountinfo, ES_COMMANDS=log, PATH=root+":"+os.environ["PATH"])
            # Do not fall back to the merged tree if the lower mount is unavailable.
            with open(mountinfo, "w") as f:
                f.write("30 1 0:28 / / rw - overlay overlay rw\n")
            result = subprocess.run(["sh", os.path.join(ROOT, "pi", "guard.sh")],
                                    env=env, capture_output=True)
            self.assertEqual(result.returncode, 1)
            self.assertIn(b"real SD mount unavailable", result.stdout)
            self.assertFalse(os.path.exists(log))
            self.assertTrue(os.path.isdir(lower + live + "/easyscreen_pi.prev"))
            with open(mountinfo, "a") as f:
                f.write("31 30 179:2 / %s ro - ext4 /dev/mmcblk0p2 ro\n" % lower)
            result = subprocess.run(["sh", os.path.join(ROOT, "pi", "guard.sh")],
                                    env=env, capture_output=True)
            self.assertEqual(result.returncode, 1) # do not start under old overlay
            self.assertEqual(open(lower + live + "/easyscreen_pi/v").read(), "old")
            self.assertFalse(os.path.exists(live + "/easyscreen_pi/v"))
            self.assertIn("mount -o remount,ro", open(log).read())
            self.assertIn("systemctl --no-block reboot", open(log).read())

    def test_guard_rolls_back(self):
        import subprocess
        d = tempfile.mkdtemp(); starts = os.path.join(d, "starts")
        os.makedirs(os.path.join(d, "easyscreen_pi")); open(os.path.join(d, "easyscreen_pi", "v"), "w").write("new")
        os.makedirs(os.path.join(d, "easyscreen_pi.prev")); open(os.path.join(d, "easyscreen_pi.prev", "v"), "w").write("old")
        open(os.path.join(d, ".updated"), "w").write("1")
        mountinfo = os.path.join(d, "mountinfo")
        with open(mountinfo, "w") as f:
            f.write("30 1 179:2 / / rw - ext4 /dev/mmcblk0p2 rw\n")
        env = dict(os.environ, ES_DIR=d, ES_STARTS=starts, ES_MOUNTINFO=mountinfo)
        for _ in range(3):
            subprocess.run(["sh", os.path.join(ROOT, "pi", "guard.sh")], env=env, check=True)
        self.assertEqual(open(os.path.join(d, "easyscreen_pi", "v")).read(), "new")     # 3 starts: still waiting
        subprocess.run(["sh", os.path.join(ROOT, "pi", "guard.sh")], env=env, check=True, capture_output=True)
        self.assertEqual(open(os.path.join(d, "easyscreen_pi", "v")).read(), "old")     # 4th: the old one back
        self.assertFalse(os.path.exists(os.path.join(d, ".updated")))


class WebTest(unittest.TestCase):
    def test_dashboard_navigation_and_health_groups(self):
        from html.parser import HTMLParser
        from easyscreen_pi import web

        class Dashboard(HTMLParser):
            def __init__(self):
                super().__init__()
                self.ids = []
                self.tabs = []
                self.sections = []
                self.active = []
            def handle_starttag(self, tag, attrs):
                a = dict(attrs)
                if "id" in a:
                    self.ids.append(a["id"])
                if tag == "button" and "data-t" in a:
                    self.tabs.append((a["data-t"], a.get("aria-controls")))
                    if a.get("aria-current") == "page":
                        self.active.append(a["data-t"])
                if tag == "section":
                    self.sections.append(a.get("id"))

        page = Dashboard()
        page.feed(web.PAGE)
        self.assertEqual(len(page.ids), len(set(page.ids)))
        self.assertEqual({target for _, target in page.tabs}, set(page.sections))
        self.assertEqual(len(page.tabs), 11)
        self.assertIn(("backups", "t-backups"), page.tabs)
        self.assertEqual(page.active, ["status"])
        for key in ("healthrows", "networkrows", "spotrows", "sdrows", "displayrows",
                    "hwrows", "healthmetrics", "overviewmetrics", "set", "navtoggle", "mapexpand"):
            self.assertIn(key, page.ids)
        for group in ("Hardware", "Area & GPS", "Radio receivers", "Learning & sharing", "Software updates"):
            self.assertIn(group, web.PAGE)

    def test_bundled_logo(self):
        import base64
        import xml.etree.ElementTree as ET
        from easyscreen_pi import web, branding
        # the detector drawing from the documented logo, without its wordmark (the pages set the name as text)
        art = base64.b64decode(branding.LOGO_URI.split(",", 1)[1]).decode()
        full = open(os.path.join(ROOT, "docs/images/easyscreen-logo-dark.svg"), encoding="utf-8").read()
        ET.fromstring(art)
        self.assertNotIn("<text", art)
        self.assertIn(art[art.index("<defs"):art.index("</defs>")], full)
        self.assertIn(branding.LOGO_URI, web.PAGE)
        self.assertIn(branding.LOGO_URI, web.LOGIN)

    def test_password_and_ini(self):
        from easyscreen_pi import web
        h = web.hash_password("hunter22", iters=1000)
        self.assertTrue(web.check_password("hunter22", h)); self.assertFalse(web.check_password("nope", h))
        self.assertFalse(web.check_password("x", "garbage"))
        t = "# top\n[box]\n# a note\nlabel = \n\n[sdr]\ngain = 40\n"
        t = web.ini_set(t, "box", "label", "Durango")
        t = web.ini_set(t, "sdr", "dongles", "2")
        t = web.ini_set(t, "area", "state", "WI")
        self.assertIn("# a note\nlabel = Durango", t); self.assertIn("gain = 40\ndongles = 2", t); self.assertIn("[area]\nstate = WI", t)
        self.assertEqual(web.validate({"area.state": "wi", "sdr.dongles": "2", "box.label": "Dur|ango"}),
                         {("area", "state"): "WI", ("sdr", "dongles"): "2", ("box", "label"): "Durango"})
        for bad in ({"area.state": "XX"}, {"sdr.dongles": "3"}, {"sdr.threshold_db": "99"}, {"sdr.gain": "lots"}):
            self.assertRaises(ValueError, web.validate, bad)

    def test_server(self):
        """The real HTTP server with a stand-in App: login, status, settings, a POST without the X-ES header."""
        import http.client, http.cookies
        from easyscreen_pi import web

        class FakeApp:
            sessions = {}
            op_lock = threading.RLock()
            cfg = types.SimpleNamespace(web_password=web.hash_password("hunter22", iters=1000))
            job = {"kind": "", "running": False, "lines": []}
            saved = []
            def login_note(self): return ""
            def status(self): return {"version": "x", "hits": []}
            def settings(self): return {"fields": []}
            def save_settings(self, f): self.saved.append(f); return {"message": "ok"}
            def journal(self): return "log"
            def wifi_list(self): return []
            def action(self, do): return {"message": do}
        app = FakeApp()
        srv = web.serve(app, 0)
        port = srv.server_address[1]
        try:
            def req(method, path, body=None, headers=None):
                c = http.client.HTTPConnection("127.0.0.1", port, timeout=5)
                c.request(method, path, body, headers or {})
                r = c.getresponse(); data = r.read(); c.close()
                return r, data
            r, d = req("GET", "/"); self.assertIn(b"Pi password", d)
            r, d = req("GET", "/api/status"); self.assertEqual(r.status, 401)
            r, d = req("POST", "/login", "password=wrong", {"Content-Type": "application/x-www-form-urlencoded"})
            self.assertIn(b"Wrong password", d)
            r, d = req("POST", "/login", "password=hunter22", {"Content-Type": "application/x-www-form-urlencoded"})
            self.assertEqual(r.status, 303)
            ck = r.getheader("Set-Cookie"); self.assertIn("HttpOnly", ck); self.assertIn("SameSite=Strict", ck)
            cookie = ck.split(";")[0]
            r, d = req("GET", "/api/status", headers={"Cookie": cookie}); self.assertEqual(json.loads(d)["version"], "x")
            r, d = req("GET", "/", headers={"Cookie": cookie}); self.assertIn(b"Check for updates", d)
            r, d = req("POST", "/api/settings", json.dumps({"box.label": "A"}), {"Cookie": cookie, "Content-Type": "application/json"})
            self.assertEqual(r.status, 401)                                      # no X-ES: not from the page
            r, d = req("POST", "/api/settings", json.dumps({"box.label": "A"}),
                       {"Cookie": cookie, "Content-Type": "application/json", "X-ES": "1"})
            self.assertEqual(r.status, 200); self.assertEqual(app.saved, [{"box.label": "A"}])
        finally:
            srv.shutdown()


class UpdaterTest(unittest.TestCase):
    """Check and install against a stand-in GitHub (tree + raw files)."""

    def setUp(self):
        from easyscreen_pi import updater
        self.up = updater
        self.files = {
            "pi/easyscreen_pi/__init__.py": open(os.path.join(ROOT, "pi/easyscreen_pi/__init__.py"), "rb").read().replace(b'VERSION = "', b'VERSION = "9.'),
            "src/spotter/spotter_main.cpp": b'#define SPOTTER_FW "0.3.0"\n',
            "spotter/dist/spotter_esp32-full-0x0.bin": b"\xe9" + b"\x00" * 100,
            "spotter/dist/spotter_esp32c5-full-0x0.bin": b"\xe9\x05" + b"\x00" * 100,
            "pi/freqs/WI.json.gz": b"gzdata", "pi/freqs/index.json": b"{}", "pi/guard.sh": b"#!/bin/sh\nexit 0\n",
            "README.md": b"x",
        }
        for f in os.listdir(os.path.join(ROOT, "pi/easyscreen_pi")):            # the rest of the program, as is
            if f.endswith(".py") and f != "__init__.py":
                self.files["pi/easyscreen_pi/" + f] = open(os.path.join(ROOT, "pi/easyscreen_pi", f), "rb").read()
        files = self.files

        self.revision = "a" * 40
        self.urls = []
        def fetch(url, timeout=60):
            self.urls.append(url)
            if "/commits/" in url:
                return json.dumps({"sha": self.revision}).encode()
            if "/git/trees/" in url:
                self.assertIn("/" + self.revision + "?", url)
                return json.dumps({"tree": [{"path": p, "type": "blob", "sha": updater.git_sha(d)} for p, d in files.items()]}).encode()
            path = url.split("/" + "a" * 40 + "/", 1)[1]
            return files[path]
        self.tmp = tempfile.mkdtemp()
        self.cfg = Config(CONF); self.cfg.branch = "test-branch"; self.cfg.area_state = "WI"
        self.cfg.freqs_dir = os.path.join(self.tmp, "freqs")
        from easyscreen_pi.persist import Persist
        self.app_dir = os.path.join(self.tmp, "app")
        self.u = updater.Updater(self.cfg, Persist(active=False), app_dir=self.app_dir, fetch=fetch)

    def test_check_and_install(self):
        r = self.u.check("0.2.0")
        self.assertTrue(r["pi"]["update"]); self.assertTrue(r["pi"]["new"].startswith("9."))
        self.assertTrue(r["channels"]["update"]); self.assertTrue(r["spotter"]["update"]); self.assertEqual(r["spotter"]["new"], "0.3.0")
        self.assertFalse(self.u.check("0.3.0")["spotter"]["update"])
        self.up.EXTRA = {"pi/guard.sh": (os.path.join(self.app_dir, "guard.sh"), 0o755)}
        n = self.u.install_pi()
        self.assertGreater(n, 5)
        self.assertIn(b'VERSION = "9.', open(os.path.join(self.app_dir, "easyscreen_pi", "__init__.py"), "rb").read())
        self.assertTrue(os.path.exists(os.path.join(self.app_dir, ".updated")))
        self.assertTrue(os.access(os.path.join(self.app_dir, "guard.sh"), os.X_OK))
        self.assertEqual(self.u.install_channels(), 2)
        self.assertEqual(open(os.path.join(self.cfg.freqs_dir, "WI.json.gz"), "rb").read(), b"gzdata")
        self.assertFalse(self.u.check("0.3.0")["channels"]["update"])                 # now current
        img = self.u.spotter_image(); self.assertEqual(open(img, "rb").read()[:1], b"\xe9"); os.remove(img)
        self.assertNotIn("spotter5", self.u.check("0.3.0"))                              # no 5 GHz Spotter
        self.assertTrue(self.u.check("0.3.0", "0.2.0")["spotter5"]["update"])
        self.assertFalse(self.u.check("0.3.0", "0.3.0")["spotter5"]["update"])
        img = self.u.spotter_image("esp32c5"); self.assertEqual(open(img, "rb").read()[:2], b"\xe9\x05"); os.remove(img)

    def test_install_uses_checked_revision_after_branch_moves(self):
        self.u.check("0.2.0")
        self.revision = "b" * 40
        self.urls.clear()
        self.assertEqual(self.u.install_channels(), 2)
        self.assertTrue(all("/" + "a" * 40 + "/" in url for url in self.urls))
        self.assertEqual(self.u.last["_revision"], "a" * 40)

    def test_bad_download_and_broken_program(self):
        self.u.check("0.2.0")
        self.files["pi/freqs/WI.json.gz"] = b"tampered"
        self.assertRaises(IOError, self.u.install_channels)
        self.files["pi/easyscreen_pi/hub.py"] = b"this is not python("
        self.u.check("0.2.0")
        self.assertRaises(IOError, self.u.install_pi)                                 # never replaces a version that won't load
        self.assertFalse(os.path.exists(os.path.join(self.app_dir, "easyscreen_pi")))


class ControlTest(unittest.TestCase):
    """App (control.py): status from the running service, settings saved, Wi-Fi added, an update job with a Spotter flash."""

    def test_app(self):
        from easyscreen_pi import control
        from easyscreen_pi.persist import Persist
        tmp = tempfile.mkdtemp()
        conf = os.path.join(tmp, "easyscreen-pi.conf"); open(conf, "w").write(open(CONF).read())
        cfg = Config(conf); cfg.state_path = os.path.join(tmp, "state.json")
        ran, later = [], []

        def run(cmd, **kw):
            ran.append(cmd)
            if cmd[:2] == ["nmcli", "-t"]:
                return types.SimpleNamespace(returncode=0, stdout="Home:802-11-wireless:wlan0\nJimmy\\:s iPhone:802-11-wireless:\nlo:loopback:lo\n", stderr="")
            return types.SimpleNamespace(returncode=0, stdout="ok", stderr="")
        reader = types.SimpleNamespace(path="/dev/ttyUSB0", five=types.SimpleNamespace(path="/dev/ttyUSB1", diagnostics=lambda: {"up": True, "state": "working"}),
                                       pause=lambda five=False: "/dev/ttyUSB1" if five else "/dev/ttyUSB0", resume=lambda: None)
        flashed = []

        class FakeUp:
            def check(self, fw, fw5=None): return {"pi": {"update": False}, "fw": fw}
            def spotter_image(self, chip="esp32"):
                f = os.path.join(tmp, "img.bin"); open(f, "wb").write(b"x"); return f
            def install_pi(self): return 0
            def install_channels(self): return 0

        async def go():
            loop = asyncio.get_running_loop()
            hub = hubmod.Hub("", lambda l: None)
            hub.spotter_line("I|0.2.0|Spotter|roof|25")
            hub.spotter_line("H|b|00:25:df:01:02:03|P|80|80|-40|Axon body cam (BWCDEVICE)|BWCDEVICE")
            link = types.SimpleNamespace(up=True)
            sdrs = types.SimpleNamespace(tasks={}, apply=lambda c: None)
            area = types.SimpleNamespace(where="Dane WI", manual=lambda: {})
            app = control.App(cfg, conf, loop, hub, area, sdrs, link, reader, None, Persist(active=False), FakeUp(), run)
            app.later = lambda secs, cmd: later.append(cmd)
            control.flash_spotter = lambda port, img, say, chip="esp32": flashed.append((port, chip))
            st = await loop.run_in_executor(None, app.status)
            self.assertTrue(st["spotter"]["up"]); self.assertEqual(st["hits"][0]["rule"], "Axon body cam (BWCDEVICE)")
            self.assertEqual(st["gps"], "no GPS puck"); self.assertTrue(st["display"]["up"])
            r = await loop.run_in_executor(None, app.save_settings, {"area.state": "WI", "area.counties": "Dane", "sdr.dongles": "2"})
            text = open(conf).read()
            self.assertIn("state = WI", text); self.assertIn("counties = Dane", text); self.assertIn("dongles = 2", text)
            self.assertIn("# Local police and public-safety radio channels", text)               # comments kept
            self.assertEqual(later[-1], ["systemctl", "restart", "easyscreen-pi"])
            # A protected software update needs a full reboot, not just a service restart.
            app.persist.active = True
            app.start_job("install", ["pi"])
            for _ in range(50):
                await asyncio.sleep(0.02)
                if not app.job["running"]: break
            self.assertEqual(app.job["error"], "")
            self.assertEqual(later[-1], ["systemctl", "reboot"])
            app.persist.active = False
            nets = await loop.run_in_executor(None, app.wifi_list)
            self.assertEqual(nets, [{"name": "Home", "active": True}, {"name": "Jimmy:s iPhone", "active": False}])
            self.assertRaises(ValueError, app.wifi_add, "x", "short")
            app.start_job("install", ["spotter", "spotter5"])
            for _ in range(50):
                await asyncio.sleep(0.02)
                if not app.job["running"]: break
            self.assertEqual(flashed, [("/dev/ttyUSB0", "esp32"), ("/dev/ttyUSB1", "esp32c5")]); self.assertEqual(app.job["error"], "")
            # a Spotter that won't flash doesn't stop the Pi's own update
            def dead(port, img, say, chip="esp32"): raise IOError("esptool failed: dead board")
            control.flash_spotter = dead
            restarts = len(later)
            app.start_job("install", ["spotter5", "pi"])
            for _ in range(50):
                await asyncio.sleep(0.02)
                if not app.job["running"]: break
            self.assertIn("5 GHz Spotter: esptool failed", app.job["error"])
            self.assertTrue(any("Pi program" in l for l in app.job["lines"]))
            self.assertEqual(later[restarts:], [["systemctl", "restart", "easyscreen-pi"]])
            self.assertRaises(ValueError, app.action, "nonsense")
            self.assertIn("Pair phone", app.action("repair")["message"])
        asyncio.run(go())


class DriveLog(unittest.TestCase):
    """eventlog.py: marks teach features, suggestions, ignore, the detector comparison, exports."""

    def setUp(self):
        from easyscreen_pi import eventlog
        self.el = eventlog
        self.now = [10000.0]
        self.log = eventlog.EventLog(os.path.join(tempfile.mkdtemp(), "drives.db"), clock=lambda: self.now[0])

    def test_learning(self):
        fs = self.el.features("b", "00:11:22:aa:bb:cc", True, "0a12", "fe6c", "GTX-1234")
        keys = [k for k, _ in fs]
        self.assertIn("oui:00:11:22", keys); self.assertIn("cid:0a12:GTX-#", keys); self.assertIn("bname:GTX-#", keys)
        self.assertFalse(any(k.startswith("cid:004c") for k, _ in self.el.features("b", "aa:bb:cc:dd:ee:ff", False, "004c", "-", "")))
        for i in range(2):                                   # two police cars with the same kind of gear
            self.now[0] += 600
            self.log.seen(["id:aa:%02d" % i, "bname:GTX-#", "oui:00:11:22"])
            self.log.mark(True, pos=(43.07, -89.4), descs={"bname:GTX-#": "Bluetooth named like \"GTX-#\""})
        lt = self.log.learn_table()
        self.assertEqual({r["key"] for r in lt["suggest_police"]}, {"bname:GTX-#", "oui:00:11:22"})
        self.assertFalse(any(r["key"].startswith("id:") for r in lt["suggest_police"]))     # one device: never a rule
        self.log.set_status("bname:GTX-#", "rule")
        self.assertEqual(self.log.status_of(["id:zz", "bname:GTX-#"]), "bname:GTX-#")
        for i in range(2):                                   # the same bus twice, marked not police
            self.now[0] += 600
            self.log.seen(["id:bus", "ssid:MetroBus-#"])
            self.log.mark(False)
        self.assertEqual(self.log.status_of(["id:bus"]), "ignore")                   # a single device: ignored by itself
        self.assertIsNone(self.log.status_of(["ssid:MetroBus-#"]))                   # a pattern: only suggested
        self.assertIn("ssid:MetroBus-#", [r["key"] for r in self.log.learn_table()["suggest_ignore"]])
        self.now[0] += 600; self.log.seen(["bname:GTX-#"]); self.log.mark(False)       # one "not": off the police list
        self.assertNotIn("bname:GTX-#", [r["key"] for r in self.log.learn_table()["suggest_police"]])

    def test_compare_and_export(self):
        L = self.log
        L.add("det", "KA", label="KA 34.700 GHz", score=5, pos=(43.07, -89.40), t=1000)
        L.add("combo", "P", label="Likely police vehicle", score=75, pos=(43.0705, -89.4005), t=1012)
        L.add("det", "K", label="K 24.150 GHz", score=3, pos=(43.20, -89.10), t=2000)          # a door opener
        L.add("hit", "F", label="Cradlepoint (OUI)", score=60, pos=(43.30, -89.00), t=3000)
        L.add("combo", "P", label="Likely police vehicle", score=75, t=3010)                   # no GPS: time only
        L.add("det", "KA", label="KA", score=4, t=3020)
        c = L.compare()
        self.assertEqual((c["detector_alerts"], c["detector_with_ours"], c["our_alerts"], c["our_alerts_with_detector"], c["our_hints"]),
                         (3, 2, 2, 2, 1))
        self.assertEqual(L.drives(gap_s=500), [(1000, 1012, 2), (2000, 2000, 1), (3000, 3020, 3)])
        csv_ = L.export_csv(); self.assertIn("Likely police vehicle", csv_); self.assertEqual(csv_.count("\n"), 7)
        gpx = L.export_gpx(); self.assertEqual(gpx.count("<wpt"), 4); self.assertIn('lat="43.070000"', gpx)


class HubEvidence(unittest.TestCase):
    """Detector alerts in combinations, learned gear, ignored devices, police stations, approaching."""

    def setUp(self):
        from easyscreen_pi import eventlog
        self.now = [5000.0]
        self.out = []
        self.h = hubmod.Hub("", self.out.append, clock=lambda: self.now[0])
        self.h.events = eventlog.EventLog(os.path.join(tempfile.mkdtemp(), "d.db"), clock=lambda: self.now[0])
        self.pos = [None]
        self.h.position = lambda: self.pos[0]

    def combo(self):
        c = [l for l in self.out if l.startswith("H|r|combo|")]
        return c[-1] if c else ""

    def test_detector_alert_counts(self):
        self.h.spotter_line("H|w|00:30:44:aa:bb:cc|F|60|60|-70|Sierra Wireless (OUI)|MP70")
        self.now[0] += 5
        self.h.display_notify("V|40|N\nA|1|KA,34.700,5,F\n")
        self.assertTrue(self.combo().startswith("H|r|combo|P|75|75|"), self.combo())          # router + Ka: alert
        self.assertIn("Ka/laser+router", self.combo())
        ev = self.h.events.events()
        self.assertEqual([e["src"] for e in ev if e["src"] in ("det", "combo")], ["det", "combo"])
        self.now[0] += 10; self.h.display_notify("A|0|\n"); self.now[0] += 30; self.h.tick()
        self.assertEqual(self.h.det, {})

    def test_tags(self):
        self.assertEqual(protocol.tag_for("P", "Axon body cam (BWCDEVICE)"), "Body cam")
        self.assertEqual(protocol.tag_for("P", "Axon (TASER company ID)"), "Taser")
        self.assertEqual(protocol.tag_for("R", "Flock Safety MAC"), "Flock cam")
        self.assertEqual(protocol.tag_for("R", "ELSAG (plate reader)"), "Plate cam")
        self.assertEqual(protocol.tag_for("F", "Sierra Wireless (OUI)", "MP70"), "Router")
        self.assertEqual(protocol.tag_for("E", "Local public-safety radio TX (VHF)"), "PS radio")
        self.assertEqual(protocol.tag_for("P", "Learned: Bluetooth named like GTX-#"), "Learned")
        self.assertEqual(hubmod.combo_tag({"router", "radarS"}), "Router + Ka")
        self.assertEqual(hubmod.combo_tag({"radio", "gear", "lte"}), "Radio + gear")
        for t in [hubmod.combo_tag({a, b}) for a in hubmod.TAG_ORDER for b in hubmod.TAG_ORDER] + [t for _, t in protocol.TAG_WORDS]:
            self.assertLessEqual(len(t), 14, t)
        self.h.spotter_line("H|b|aa:bb:cc:dd:ee:ff|P|90|90|-60|Axon body cam (BWCDEVICE)|")
        self.assertTrue(self.out[-1].endswith("|Body cam"), self.out[-1])
        self.assertEqual(protocol.parse(self.out[-1])[1][8], "|Body cam")       # old parsers: the tag rides in the name field

    def test_lockout_from_display(self):
        self.h.spotter_line("H|b|aa:bb:cc:dd:ee:ff|P|90|90|-60|Axon body cam (BWCDEVICE)|")
        self.h.display_notify("V|40|N\nM|N|b|aa:bb:cc:dd:ee:ff\n")
        self.assertEqual(self.out[-1], "G|b|aa:bb:cc:dd:ee:ff")
        neg = self.h.events.db.execute("SELECT neg FROM learn WHERE key = 'id:aa:bb:cc:dd:ee:ff'").fetchone()
        self.assertEqual(neg, (1,))
        self.now[0] += 10; self.h.spotter_line("H|b|aa:bb:cc:dd:ee:ff|P|90|90|-55|Axon body cam (BWCDEVICE)|")
        self.assertEqual(self.out[-1], "G|b|aa:bb:cc:dd:ee:ff")                    # stays hidden this drive
        self.assertFalse(any(l.startswith("H|b|aa:bb") for l in self.out[-1:]))

    def test_k_alone_with_router_is_only_possible(self):
        self.h.spotter_line("H|w|00:30:44:aa:bb:cc|F|60|60|-70|Sierra Wireless (OUI)|MP70")
        self.h.display_notify("A|1|K,24.150,3,F")
        self.assertTrue(self.combo().startswith("H|r|combo|P|60|60|"))
        self.h.display_notify("A|1|MRCD,0.000,6,F")                                           # photo radar: not a car
        self.assertTrue(self.combo().startswith("H|r|combo|P|60|60|"))

    def test_learned_and_ignored(self):
        self.h.spotter_line("U|b|11:22:33:44:55:66|-60|0|0a12|-|GTX-9981")
        self.assertFalse(any(l.startswith("H|") for l in self.out))                            # unknown: not shown
        self.h.events.set_status("bname:GTX-#", "rule")
        self.now[0] += 70; self.h.spotter_line("U|b|11:22:33:44:55:77|-60|0|0a12|-|GTX-4410")
        hl = [l for l in self.out if l.startswith("H|b|11:22:33:44:55:77|P|70|70|")]
        self.assertTrue(hl and "Learned: Bluetooth named like" in hl[0], self.out)
        self.h.events.set_status("id:00:30:44:aa:bb:cc", "ignore")
        n = len(self.out)
        self.h.spotter_line("H|w|00:30:44:aa:bb:cc|F|60|60|-70|Cradlepoint (OUI)|IBR900")
        self.assertEqual(len(self.out), n)                                                     # ignored: nothing shown

    def _sighting(self, strengths=(-70, -55, -70), police=True):
        car = "U|w|02:11:22:33:44:55|%d|1|-|-|SquadNet-1234"
        for v in strengths[:2]:
            self.now[0] += 5; self.h.spotter_line(car % v)
        self.h.mark(police)
        self.now[0] += 10; self.h.spotter_line(car % strengths[2])
        self.now[0] += 25; self.h.tick()

    def _squad_again(self):
        self.now[0] += 700; del self.out[:]
        self.seq = getattr(self, "seq", 0) + 1                          # a new device each time (a locked out one stays hidden)
        mac = "02:aa:bb:cc:dd:%02x" % self.seq
        self.h.spotter_line("H|w|%s|F|60|60|-70|Cradlepoint Router|SquadNet-9876" % mac)
        return [l.split("|") for l in self.out if l.startswith("H|w|" + mac)][-1]

    def test_pattern_alerts_after_two_sightings_and_not_police_demotes_it(self):
        self._sighting()
        self.assertEqual(self._squad_again()[5], "60")                  # one sighting: still a router
        self.now[0] += 700; self._sighting()
        got = self._squad_again()
        self.assertEqual((got[3], got[5]), ("P", "70"))
        self.assertIn("Learned", got[7])
        self.h.lockout("w", got[2])
        self.now[0] += 700; del self.out[:]
        self.h.spotter_line("H|w|02:aa:bb:cc:dd:ff|F|60|60|-70|Cradlepoint Router|SquadNet-5555")
        self.assertEqual([l for l in self.out if l.startswith("H|w")][-1].split("|")[5], "60")
        self.now[0] += 700; self._sighting()                            # 3 sightings against one "not": still a hint
        self.assertEqual(self._squad_again()[5], "60")
        self.now[0] += 700; self._sighting()                            # the 4th outweighs it
        self.assertEqual(self._squad_again()[5], "70")

    def test_marks_under_15s_apart_are_one_sighting(self):
        car = "U|w|02:11:22:33:44:55|%d|1|-|-|SquadNet-1234"
        self.now[0] += 5; self.h.spotter_line(car % -70)
        self.now[0] += 5; self.h.spotter_line(car % -55); self.h.mark(True)
        self.now[0] += 10; self.h.spotter_line(car % -70); self.h.mark(True)
        self.now[0] += 35; self.h.tick()
        self.assertFalse(self.h.events.alerts("ssid:SquadNet-#"))

    def _tap(self, mac, gap, police=True):
        car = "U|w|" + mac + "|%d|1|-|-|SquadNet-1234"
        self.now[0] += gap; self.h.spotter_line(car % -70)
        self.now[0] += 5; self.h.spotter_line(car % -55); self.h.mark(police)
        self.now[0] += 35; self.h.tick()

    def test_same_car_counts_after_a_minute_and_another_car_sooner(self):
        key = "ssid:SquadNet-#"
        self._tap("02:11:22:33:44:01", 5); self._tap("02:11:22:33:44:01", 0)     # same car, 40 s later
        self.assertFalse(self.h.events.alerts(key))
        self._tap("02:11:22:33:44:02", 0)                                        # another car
        self.assertTrue(self.h.events.alerts(key))

    def test_not_police_device_can_be_earned_back(self):
        mac = "02:11:22:33:44:03"
        for _ in range(2):
            self._tap(mac, 700, police=False)
        keys = ["id:" + mac]
        self.assertEqual(self.h.events.status_of(keys), "ignore")
        for _ in range(4):
            self._tap(mac, 700)
        self.assertEqual(self.h.events.status_of(keys), "ignore")
        self._tap(mac, 700)
        self.assertNotEqual(self.h.events.status_of(keys), "ignore")

    def test_flat_signal_alone_never_promotes(self):
        for _ in range(3):
            self.now[0] += 700; self._sighting((-60, -60, -60))
        self.assertEqual(self._squad_again()[5], "60")

    def test_maker_is_never_promoted_and_mark_window_is_30s(self):
        self.h.spotter_line("U|b|11:22:33:44:55:66|-60|1|0a12|-|OLDTHING")
        self.now[0] += 45
        for _ in range(2):
            self.now[0] += 700; self._sighting()
        self.assertFalse(self.h.events.alerts("woui:02:11:22"))
        self.assertTrue(self.h.events.alerts("ssid:SquadNet-#"))
        rows = {r["key"] for r in self.h.events.learn_table()["suggest_police"]}
        self.assertNotIn("bname:OLDTHING", rows)

    def test_police_station(self):
        self.h.places = [{"k": "police", "lat": 43.0731, "lon": -89.3838, "name": "Madison Police North"}]
        self.pos[0] = (43.0735, -89.3840)                                                      # ~50 m away
        self.h.spotter_line("H|b|00:25:df:01:02:03|P|80|80|-50|Axon body cam (BWCDEVICE)|BWCDEVICE")
        line = [l for l in self.out if l.startswith("H|b|00:25:df")][-1]
        self.assertEqual(line.split("|")[5], "69")                                             # shown, never an alert
        self.assertIsNone(self.h.hits[("b", "00:25:df:01:02:03")].kind())

    def test_approaching_bonus(self):
        self.h.spotter_line("H|w|00:30:44:aa:bb:cc|F|60|60|-82|Sierra Wireless (OUI)|MP70")
        self.now[0] += 5; self.h.display_notify("A|1|KA,34.700,3,F")
        self.now[0] += 5; self.h.spotter_line("H|w|00:30:44:aa:bb:cc|F|60|60|-70|Sierra Wireless (OUI)|MP70")
        self.assertTrue(self.combo().startswith("H|r|combo|P|80|80|"), self.combo())
        self.assertIn("approaching", self.combo())

    def test_mark_counts_whats_around(self):
        self.h.spotter_line("U|b|11:22:33:44:55:66|-60|1|0a12|-|GTX-9981")
        self.h.spotter_line("H|w|00:30:44:aa:bb:cc|F|60|60|-70|Sierra Wireless (OUI)|MP70")
        n = self.h.mark(True)
        self.assertGreaterEqual(n, 5)
        keys = {r["key"] for r in self.h.events.learn_table()["suggest_police"]}
        self.assertEqual(keys, set())                                                          # one mark: not enough yet


class StorageTest(unittest.TestCase):
    def test_find(self):
        from easyscreen_pi.storage import Storage
        mnt = tempfile.mkdtemp(); fb = tempfile.mkdtemp(); ran = []
        mounted = {}
        st = Storage(run=lambda cmd: (ran.append(cmd), mounted.update({cmd[-2]: cmd[-1]}), types.SimpleNamespace(returncode=0, stderr=""))[2],
                     partitions=lambda: ["/dev/sda1"], mounted=lambda d: mounted.get(d), mount_dir=mnt, fallback=fb)
        d = st.find()
        self.assertEqual(d, os.path.join(mnt, "easyscreen")); self.assertTrue(st.usb())
        self.assertEqual(ran[0][:3], ["mount", "-o", "noatime,flush"])
        self.assertEqual(st.find(), d); self.assertEqual(len(ran), 1)                       # already mounted: kept
        none = Storage(partitions=lambda: [], mount_dir=mnt, fallback=fb)
        self.assertEqual(none.find(), fb); self.assertFalse(none.usb())

    def test_partitions(self):
        from easyscreen_pi import storage
        f = tempfile.NamedTemporaryFile("w", delete=False)
        f.write("major minor  #blocks  name\n\n 179 0 31166976 mmcblk0\n 179 1 524288 mmcblk0p1\n 8 0 15633408 sda\n 8 1 15632384 sda1\n 8 16 7 sdb\n")
        f.close()
        self.assertEqual(storage._partitions(f.name), ["/dev/sda1", "/dev/sdb"])


class MapServing(unittest.TestCase):
    """The offline map cut (from a made-up world map) and the web server's range requests on it."""

    def test_extract_and_range(self):
        from pmtiles.writer import Writer
        from pmtiles.reader import Reader, MmapSource
        from pmtiles.tile import zxy_to_tileid, TileType, Compression
        from easyscreen_pi import maps, web
        tmp = tempfile.mkdtemp(); src = os.path.join(tmp, "planet.pmtiles")
        with open(src, "wb") as f:
            w = Writer(f)
            ids = sorted((zxy_to_tileid(z, x, y), z, x, y) for z in range(7) for x in range(1 << z) for y in range(1 << z))
            for tid, z, x, y in ids:
                w.write_tile(tid, ("%d/%d/%d" % (z, x, y)).encode())
            w.finalize({"tile_type": TileType.MVT, "tile_compression": Compression.GZIP, "min_zoom": 0, "max_zoom": 6,
                        "min_lon_e7": -1800000000, "min_lat_e7": -850000000, "max_lon_e7": 1800000000, "max_lat_e7": 850000000,
                        "center_zoom": 0, "center_lon_e7": 0, "center_lat_e7": 0}, {"attribution": "test"})
        data = open(src, "rb").read()
        out = os.path.join(tmp, "WI.pmtiles")
        n = maps.extract(lambda o, l: data[o:o + l], (-92.9, 42.49, -86.8, 47.1), out, maxzoom=5)
        self.assertGreater(n, 5)
        with open(out, "rb") as f:
            r = Reader(MmapSource(f))
            x, y = maps.lonlat_tile(5, -89.4, 43.07)
            self.assertEqual(r.get(5, x, y), ("5/%d/%d" % (x, y)).encode()); self.assertIsNone(r.get(5, 0, 0))
        self.assertTrue(maps.near_police([{"k": "police", "lat": 43.0731, "lon": -89.3838, "name": "x"}], 43.0735, -89.384))
        self.assertFalse(maps.near_police([{"k": "police", "lat": 43.0731, "lon": -89.3838, "name": "x"}], 43.09, -89.384))

        class FakeApp:
            sessions = {"tok": time.time() + 100}
            cfg = types.SimpleNamespace(web_password="x")
            static_dir = tmp
            def map_file(self, state=None): return out
            def login_note(self): return ""
        srv = web.serve(FakeApp(), 0)
        import http.client
        try:
            c = http.client.HTTPConnection("127.0.0.1", srv.server_address[1], timeout=5)
            c.request("GET", "/tiles/WI.pmtiles", headers={"Cookie": "es_session=tok", "Range": "bytes=0-6"})
            r = c.getresponse(); body = r.read()
            self.assertEqual((r.status, body, r.getheader("Content-Range").split("/")[1]), (206, b"PMTiles", str(os.path.getsize(out))))
            c.request("GET", "/tiles/WI.pmtiles", headers={"Range": "bytes=0-6"}); r = c.getresponse(); r.read()
            self.assertEqual(r.status, 401)                                                     # not logged in
        finally:
            srv.shutdown()


class AutoPair(unittest.TestCase):
    """No display saved: the service finds one, pairs (only works in its pairing mode), saves it, then links."""

    def test_auto_pair(self):
        paired, written = [], []

        class Services:
            def get_characteristic(self, u): return object() if u == protocol.CHAR_UUID else None

        class FakeClient:
            def __init__(self, dev, timeout=0, disconnected_callback=None):
                self.is_connected, self.services, self.mtu_size = True, Services(), 185
            async def __aenter__(self): return self
            async def __aexit__(self, *a): return False
            async def pair(self): paired.append(True)
            async def write_gatt_char(self, u, data, response=True): written.append(bytes(data))

        dev = types.SimpleNamespace(address="7C:D5:44:3C:C1:5E", name="R8W@Display")

        class FakeScanner:
            @staticmethod
            async def find_device_by_filter(fn, timeout=0): return dev if fn(dev, types.SimpleNamespace(local_name=dev.name)) else None
            @staticmethod
            async def find_device_by_address(a, timeout=0): return dev

        fake = types.ModuleType("bleak"); fake.BleakClient, fake.BleakScanner = FakeClient, FakeScanner
        sys.modules["bleak"] = fake
        from easyscreen_pi import display
        from contextlib import asynccontextmanager
        from unittest.mock import patch
        @asynccontextmanager
        async def fake_agent(address):
            yield
        tmp = tempfile.mkdtemp()
        cfg = Config(CONF); cfg.state_path = os.path.join(tmp, "state.json"); cfg.auto_protect = False
        h = hubmod.Hub("", None); link = display.DisplayLink(cfg, h.snapshot); h.send = link.send

        async def go():
            t = asyncio.create_task(link.run())
            for _ in range(100):
                await asyncio.sleep(0.02)
                if link.up: break
            self.assertTrue(link.up)
            t.cancel()
        with patch.object(display, "pairing_agent", fake_agent):
            asyncio.run(go())
        self.assertEqual(paired, [True]); self.assertEqual(link.connections, 1)
        self.assertEqual(cfg.load_state()["display"], "7C:D5:44:3C:C1:5E")
        self.assertTrue(b"".join(written).startswith(b"I|pi"))
        del sys.modules["bleak"]

    def test_defaults(self):
        cfg = Config(None)
        self.assertTrue(cfg.auto_pair); self.assertFalse(cfg.auto_protect)


class SetupRecovery(unittest.TestCase):
    def setUp(self):
        from easyscreen_pi import control, provision
        from easyscreen_pi.persist import Persist
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        d = self.tmp.name
        cfg = Config(None)
        cfg.state_path = os.path.join(d, "state.json")
        cfg.freqs_dir = os.path.join(d, "freqs")
        cfg.area_state = "WI"
        cfg.web_password = "configured"
        app = control.App.__new__(control.App)
        app.cfg, app.persist = cfg, Persist(active=False)
        app.setup = provision.Setup(cfg, app.persist)
        app.setup.select(["WI", "MN"], [])
        app.storage = types.SimpleNamespace(find=lambda: d, usb=lambda: True, root=d)
        app.job = {"running": False, "lines": [], "error": "", "note": ""}
        app.op_lock = threading.RLock()
        app.backups = types.SimpleNamespace(running=False)
        app.hardware_test = types.SimpleNamespace(running=False)
        app.hub = types.SimpleNamespace(events=None)
        app.call = lambda fn: fn()
        self.app = app

    def test_location_failure_keeps_maps_and_resumes(self):
        from unittest.mock import patch
        from easyscreen_pi import maps, provision
        app = self.app
        builds, places = [], []
        def build_map(st):
            builds.append(st)
            with open(app.map_file(st), "wb") as f:
                f.write(b"fixture")
        def build_places(st):
            places.append(st)
            if st == "WI" and places.count(st) == 1:
                raise IOError("Network is unreachable")
            provision.atomic_json(app.places_file(st), {"date": "2026-12-17", "places": []})
        app._build_map, app._build_places = build_map, build_places
        with patch.object(maps, "valid_map", os.path.isfile):
            app._prepare(["WI", "MN"], [], [])
            self.assertEqual(builds, ["WI", "MN"])
            self.assertIn("places:WI", app.job["error"])
            self.assertEqual(app.setup.data["tasks"]["places:MN"]["status"], "done")
            # Simulate restarting the Pi, not just reloading the page.
            app.setup = provision.Setup(app.cfg, app.persist)
            self.assertEqual(app.setup.missing(app.usb_root()), ["places:WI"])
            app.job = {"lines": [], "running": False, "error": "", "note": ""}
            app._prepare(["WI", "MN"], [], [])
            self.assertEqual(builds, ["WI", "MN"])
            self.assertEqual(places, ["WI", "MN", "WI"])
            self.assertEqual(app.setup.missing(app.usb_root()), [])
            self.assertEqual(app.job["error"], "")

    def test_interrupted_task_and_state_validation(self):
        from easyscreen_pi import provision
        app = self.app
        app.setup.task("map:WI", "running")
        self.assertEqual(provision.Setup(app.cfg, app.persist).data["tasks"]["map:WI"]["status"], "pending")
        self.assertRaises(ValueError, app.setup.select, ["../../etc"], [])
        self.assertFalse(app.setup.data["complete"])

    def test_finalization_requires_data_and_health_and_update_check(self):
        from unittest.mock import patch
        from easyscreen_pi import VERSION, health
        app = self.app
        self.assertRaisesRegex(ValueError, "Check software", app.finish_setup, True)
        app.setup.data["update_check"] = {"version": VERSION, "branch": app.cfg.branch, "pi_pending": False}
        self.assertRaisesRegex(ValueError, "Prepare selected data", app.finish_setup, True)
        app.setup.select([], [])
        app.link = app.reader = app.sdrs = app.gps = None
        app.action = lambda cmd: {"message": cmd}
        with patch.object(health, "check", return_value=[{"name": "Display", "state": "down"}]):
            self.assertRaisesRegex(ValueError, "Resolve equipment", app.finish_setup, True)
        with patch.object(health, "check", return_value=[]):
            self.assertEqual(app.finish_setup(True), {"message": "protect-on"})
            self.assertFalse(app.setup.data["complete"])
            app.persist.active = True
            app.persist.active = False  # no real overlay on host; unprotected completion is also allowed
            app.finish_setup(False)
            self.assertTrue(app.setup.data["complete"])

    def test_overpass_fallback_and_partial_response(self):
        from easyscreen_pi import maps
        calls = []
        def get(url, body):
            calls.append(url)
            if len(calls) == 1:
                raise OSError("Network is unreachable")
            return 200, b'{"elements":[]}'
        self.assertEqual(maps.fetch_places("WI", get=get, sleep=lambda _: None), [])
        self.assertEqual(calls, list(maps.OVERPASS_ENDPOINTS))
        calls.clear()
        with self.assertRaisesRegex(IOError, "Retry locations only"):
            maps.fetch_places("WI", get=lambda url, body: (200, b'{"elements":[],"remark":"timeout"}'), sleep=lambda _: None)

    def test_fcc_batch_uses_one_archive_and_preserves_existing_index(self):
        import gzip
        from unittest.mock import patch
        from easyscreen_pi import provision
        cfg = self.app.cfg
        os.makedirs(cfg.freqs_dir)
        with open(os.path.join(cfg.freqs_dir, "index.json"), "w") as f:
            json.dump({"states": {"IL": [1,2,3,4]}}, f)
        class Response(io.BytesIO):
            headers = {"Content-Length": "3"}
        def build(archive, out, states, log):
            self.assertEqual(states, {"WI", "MN"})
            self.assertEqual(open(archive, "rb").read(), b"abc")
            os.makedirs(out)
            for st in states:
                with gzip.open(os.path.join(out, st + ".json.gz"), "wt") as f:
                    json.dump({"state": st, "names": ["County"], "rows": [[1]]}, f)
            with open(os.path.join(out, "index.json"), "w") as f:
                json.dump({"states": {st:[1,2,3,4] for st in states}, "built":"test"}, f)
        with patch.object(provision.urllib.request, "urlopen", return_value=Response(b"abc")) as download, patch.object(provision.freqs, "build", build):
            self.assertEqual(set(provision.download_channels(cfg, self.app.persist, ["WI", "MN"], self.tmp.name)), {"WI", "MN"})
            self.assertEqual(download.call_count, 1)
        self.assertTrue(provision.valid_freq(cfg.freqs_dir, "WI"))
        self.assertTrue(provision.valid_freq(cfg.freqs_dir, "MN"))
        with open(os.path.join(cfg.freqs_dir, "index.json")) as f:
            self.assertEqual(set(json.load(f)["states"]), {"IL", "WI", "MN"})

    def test_pair_agent_is_scoped_and_unregistered(self):
        from unittest.mock import patch
        from dbus_fast import DBusError
        from easyscreen_pi import pairing
        class FakeBus:
            def __init__(self, **kwargs): self.actions = []
            async def connect(self): return self
            async def introspect(self, *args): return None
            def get_proxy_object(self, *args): return self
            def get_interface(self, *args): return self
            def export(self, path, agent): self.agent = agent
            async def call_register_agent(self, *args): self.actions.append("registered")
            async def call_request_default_agent(self, *args): self.actions.append("default")
            async def call_unregister_agent(self, *args): self.actions.append("unregistered")
            def disconnect(self): self.actions.append("disconnected")
        bus = FakeBus()
        async def go():
            async with pairing.agent("7C:D5:44:3C:C1:5E"):
                bus.agent.check("/org/bluez/hci0/dev_7C_D5_44_3C_C1_5E")
                with self.assertRaises(DBusError):
                    bus.agent.check("/org/bluez/hci0/dev_00_00_00_00_00_00")
        with patch("dbus_fast.aio.MessageBus", return_value=bus):
            asyncio.run(go())
        self.assertEqual(bus.actions, ["registered", "default", "unregistered", "disconnected"])

    def test_safe_ble_chunk_without_mtu_property(self):
        from easyscreen_pi import display
        class Client:
            chunks = []
            @property
            def mtu_size(self):
                raise AssertionError("must not read unnegotiated MTU")
            async def write_gatt_char(self, uuid, data, response=True):
                self.chunks.append(data)
        c = Client()
        asyncio.run(display.write_lines(c, ["x" * 53]))
        self.assertTrue(all(len(chunk) <= 20 for chunk in c.chunks))
        self.assertEqual(b"".join(c.chunks), b"x"*53+b"\n")


class RadarLearning(unittest.TestCase):
    def setUp(self):
        from easyscreen_pi.eventlog import EventLog
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.now = 1000.
        self.path = os.path.join(self.tmp.name,"drives.db")
        self.ev = EventLog(self.path, clock=lambda:self.now)
        self.addCleanup(self.ev.close)

    def test_k_tolerance_and_strength(self):
        from easyscreen_pi.learning import radar_class
        for freq in (24.120,24.125,24.130):
            self.assertEqual(radar_class("K",freq),"K24.125")
        for freq in (24.145,24.150,24.155):
            self.assertEqual(radar_class("K",freq),"K24.150")
        for freq in (24.119,24.131,24.144,24.156,24.100,0,float("nan")):
            self.assertIsNone(radar_class("K",freq))
        self.assertIsNone(radar_class("MRCD",24.125))
        self.assertEqual(radar_class("KA",34.7),"Ka")
        self.assertEqual(radar_class("LASER",0),"Laser")
        self.ev.auto_frame([("Ka",34.7,4,"F"),("K",24.100,8,"F")],1000)
        self.assertIsNone(self.ev.capture.enc)
        self.ev.auto_frame([("K",24.150,5,"F")],1001)
        self.assertIsNotNone(self.ev.capture.enc)

    def test_encounter_timeline_and_sensor_health(self):
        health = lambda sdr: [{"name":"SDR 1","state":sdr,"why":""}]
        self.ev.auto_health(health("ok"), 990.)
        self.ev.seen(["oui:00:11:22"], 995., source="b", value=-80)
        self.ev.auto_frame([("Ka",34.7,3,"F")], 998.)
        self.ev.auto_frame([("Ka",34.7,6,"F")], 1000.)
        self.ev.seen(["oui:00:11:22"], 1002.2, source="b", value=-70)
        self.ev.seen(["oui:00:11:22"], 1002.8, source="b", value=-60)
        self.ev.auto_health(health("down"), 1003.)
        self.ev.auto_frame([], 1004.)
        self.ev.auto_tick(1040.)
        rows = self.ev.db.execute("SELECT second,source,key,value FROM auto_timeline ORDER BY second,source").fetchall()
        self.assertEqual(rows, [(-5,"b","oui:00:11:22",-80), (-2,"d","Ka",3), (0,"d","Ka",6), (2,"b","oui:00:11:22",-60)])
        states = self.ev.db.execute("SELECT second,state FROM auto_health WHERE name='SDR 1' ORDER BY second").fetchall()
        self.assertEqual(states, [(-10,"ok"), (3,"down")])
        self.assertEqual(self.ev.automatic()["recent"][0]["readings"], 4)
        public = json.dumps(self.ev.evidence.report(public=True))
        self.assertNotIn("timeline", public)
        self.assertNotIn("SDR 1", public)
        self.ev.clear_automatic()
        for table in ("auto_timeline","auto_health"):
            self.assertEqual(self.ev.db.execute("SELECT COUNT(*) FROM "+table).fetchone()[0], 0)

    def test_stale_health_is_left_unknown(self):
        self.ev.auto_health([{"name":"GPS","state":"ok","why":""}], 900.)
        self.ev.auto_frame([("Ka",34.7,6,"F")], 1000.)
        self.ev.auto_tick(1001.)
        self.assertEqual(self.ev.db.execute("SELECT COUNT(*) FROM auto_health").fetchone()[0], 0)

    def test_encounter_phases_release_and_privacy(self):
        from easyscreen_pi.learning import shareable
        h = hubmod.Hub(clock=lambda:self.now)
        h.events=self.ev
        h.position=lambda:(43.123456,-89.234567)
        # One clear background window, far enough from subsequent alert.
        h.display_notify("A|0")
        self.ev.seen(["oui:00:11:22"],self.now,source="b",value=-91)
        self.now+=31; h.tick()
        self.now=1100.
        h.display_notify("A|0")
        # The exact same feature inside the 30-second pre-window must not count against it.
        self.ev.seen(["oui:00:11:22"],self.now,source="b",value=-72)
        self.now=1129.
        h.display_notify("A|1|Ka,34.700,5,F")
        self.assertIsNotNone(self.ev.capture.enc)
        h.spotter_line("U|b|00:11:22:33:44:55|-50|1|abcd|180f|SecretPersonalName")
        h.spotter_line("U|w|02:aa:bb:cc:dd:ee|-45|1|-|-|PrivateHomeSSID")
        self.ev.seen(["sdr:band14_ul"],self.now,source="r",value=18)
        self.now=1133.
        h.display_notify("A|1|Ka,34.700,2,R") # keep capture alive below threshold until clear
        self.assertTrue(self.ev.capture.active)
        self.now=1134.; h.display_notify("A|0")
        self.now=1150.; self.ev.seen(["oui:00:11:22"],self.now,source="b",value=-67)
        self.now=1164.; h.tick()
        report=self.ev.automatic()
        self.assertEqual(report["completed_encounters"],1)
        oui=next(r for r in report["patterns"] if r["signature"]=="oui:00:11:22")
        self.assertEqual((oui["pre"],oui["during"],oui["after"]),(-72,-50,-67))
        self.assertEqual(oui["background_windows"],1)
        self.assertEqual(self.ev.evidence.report(public=True)["patterns"],[]) # single encounter is never shared
        self.now=1200.;h.display_notify("A|1|K,24.125,6,F")
        h.spotter_line("U|b|00:11:22:33:44:55|-44|1|abcd|180f|SecretPersonalName")
        h.spotter_line("U|w|02:aa:bb:cc:dd:ee|-45|1|-|-|PrivateHomeSSID")
        self.now=1201.;h.display_notify("A|0")
        self.now=1231.;h.tick()
        pub=self.ev.evidence.report(public=True)
        self.assertEqual(pub["completed_encounters"],2)
        oui=next(r for r in pub["patterns"] if r["signature"]=="oui:00:11:22")
        self.assertEqual((oui["encounters"],oui["ka"],oui["k125"]),(2,1,1))
        self.assertTrue(all(shareable(r["signature"]) for r in pub["patterns"]))
        raw=json.dumps(pub)
        for secret in ("43.123456","89.234567","00:11:22:33:44:55","02:aa:bb","SecretPersonalName","PrivateHomeSSID","started","ended","lat","lon","ssid:","id:00"):
            self.assertNotIn(secret,raw)
        self.ev.evidence.review("b","oui:00:11:22","approved")
        self.assertIsNone(self.ev.status_of(["oui:00:11:22"])) # review never activates a live rule
        self.assertEqual(self.ev.evidence.report(public=True)["patterns"][0]["encounters"],2)

    def test_checkpoint_disable_and_clear_preserve_manual_data(self):
        self.ev.capture.enabled=False
        self.ev.auto_frame([("Ka",34.7,8,"F")],1000)
        self.assertIsNone(self.ev.capture.enc)
        self.ev.capture.enabled=True
        self.ev.auto_frame([("Laser",0,8,"F")],1010)
        self.ev.seen(["cid:1234"],1010,source="b",value=-55)
        self.ev.auto_tick(1010)
        self.assertEqual(self.ev.automatic()["partial_encounters"],1)
        self.assertEqual(self.ev.evidence.report(public=True)["completed_encounters"],0)
        self.ev.mark_keys(True,["bname:TEST-#"])
        self.ev.add("det","Ka",score=8)
        self.ev.clear_automatic()
        self.assertEqual(self.ev.automatic()["partial_encounters"],0)
        self.assertEqual(len(self.ev.events()),2)
        self.assertEqual(self.ev.db.execute("SELECT pos FROM learn WHERE key='bname:TEST-#'").fetchone()[0],1)

    def test_maintainer_summary_deduplicates_and_filters(self):
        import runpy
        summarize=runpy.run_path(os.path.join(ROOT,"tools","summarize_radar_learning.py"))["summarize"]
        row={"source":"b","signature":"cid:abcd","encounters":2,"ka":2,"laser":0,"k125":0,"k150":0,
             "background_windows":1,"manual_positive":0,"manual_negative":0}
        report={"kind":"easyscreen-radar-learning","format":1,"patterns":[row,dict(row,signature="ssid:Private")]}
        result=summarize([report,report])
        self.assertEqual(result["distinct_reports"],1)
        self.assertEqual(len(result["patterns"]),1)
        self.assertEqual(result["patterns"][0]["encounters"],2)
        self.assertNotIn("Private",json.dumps(result))

    def test_ota_build_branches(self):
        import runpy
        from unittest.mock import patch
        class Env:
            def __init__(self): self.defines=[]
            def Append(self,**kw): self.defines+=kw["CPPDEFINES"]
        for branch,expected in (("main",[]),("merge-test",["EASYSCREEN_MERGE_TEST"]),("test-branch",["EASYSCREEN_TEST_BRANCH"])):
            env=Env()
            with patch.dict(os.environ,{"EASYSCREEN_UPDATE_BRANCH":branch}):
                runpy.run_path(os.path.join(ROOT,"tools","update_branch.py"),init_globals={"env":env,"Import":lambda _:None})
            self.assertEqual(env.defines,expected)


class RecoveryRegression(unittest.TestCase):
    def test_database_reconnect_fault_injection(self):
        # Execute the actual service's storage callback with simulated USB state.
        import ast, logging
        from easyscreen_pi.eventlog import EventLog
        with open(os.path.join(ROOT, "pi/easyscreen_pi/__main__.py")) as source:
            tree = ast.parse(source.read())
        callbacks = {n.name: n for n in ast.walk(tree) if isinstance(n, ast.FunctionDef)
                     and n.name in ("open_storage", "_open_storage")}
        wrapper = ast.parse("def factory():\n    recovering = False\n    stopping = False\n"
                            "    storage_work = threading.Lock()\n"
                            "    def stop():\n        nonlocal stopping\n        stopping = True\n"
                            "    return open_storage, stop")
        wrapper.body[0].body[-1:-1] = [callbacks["open_storage"], callbacks["_open_storage"]]
        with tempfile.TemporaryDirectory() as d:
            state = types.SimpleNamespace(connected=True)
            storage = types.SimpleNamespace(usb=lambda: state.connected, find=lambda: d)
            hub = types.SimpleNamespace(events=None, places=[])
            cfg = types.SimpleNamespace(auto_learning=False, auto_strength=5, auto_k_tol=5)
            ns = dict(storage=storage, hub=hub, cfg=cfg, EventLog=EventLog, os=os, json=json, logging=logging,
                      threading=threading)
            exec(compile(ast.fix_missing_locations(wrapper), "<storage recovery>", "exec"), ns)
            reopen, stop = ns["factory"]()
            reopen()
            self.assertIsNotNone(hub.events)
            self.assertTrue(hub.events.add("test"))
            from easyscreen_pi.radio import SdrManager
            from easyscreen_pi.health import power_status
            manager = SdrManager(types.SimpleNamespace(sdr_enabled="on"), lambda *a: None)
            dead = types.SimpleNamespace(done=lambda: True, cancelled=lambda: False, exception=lambda: RuntimeError("simulated USB loss"))
            live = types.SimpleNamespace(done=lambda: False)
            manager.tasks["test"] = (dead, (), {})
            manager._start = lambda *args: live
            state.connected = False
            self.assertEqual(power_status(lambda *a, **k: types.SimpleNamespace(
                returncode=0, stdout="throttled=0x50005")), 0x50005)
            reopen()
            self.assertIsNone(hub.events)
            manager.recover()
            self.assertIs(manager.tasks["test"][0], live)
            db = os.path.join(d, "drives.db")
            os.rename(db, db + ".saved")
            state.connected = True
            reopen()
            self.assertIsNone(hub.events)
            self.assertFalse(os.path.exists(db))
            with open(db, "wb") as damaged:
                damaged.write(b"not a database")
            reopen()
            self.assertIsNone(hub.events)
            os.replace(db + ".saved", db)
            reopen()
            self.assertIsNotNone(hub.events)
            self.assertTrue(hub.events.add("test"))
            self.assertEqual(hub.events.db.execute("SELECT count(*) FROM events").fetchone()[0], 2)
            manager.recover()
            self.assertIs(manager.tasks["test"][0], live)
            self.assertEqual(power_status(lambda *a, **k: types.SimpleNamespace(
                returncode=0, stdout="throttled=0x50000")), 0x50000)
            self.assertEqual(hub.events.db.execute("PRAGMA integrity_check").fetchone()[0], "ok")
            stop()
            existing = hub.events
            state.connected = False
            reopen()
            self.assertIs(hub.events, existing)  # shutdown prevents a new storage operation
            existing.close()

    def test_abrupt_process_exit_preserves_committed_database(self):
        import subprocess
        from easyscreen_pi.eventlog import EventLog
        with tempfile.TemporaryDirectory() as d:
            db = os.path.join(d, "drives.db")
            script = ("import os,sys; sys.path.insert(0,sys.argv[1]); "
                      "from easyscreen_pi.eventlog import EventLog; "
                      "e=EventLog(sys.argv[2]); assert e.add('test'); os._exit(0)")
            subprocess.run([sys.executable, "-c", script, os.path.join(ROOT, "pi"), db], check=True)
            e = EventLog(db)
            try:
                self.assertEqual(e.db.execute("PRAGMA integrity_check").fetchone()[0], "ok")
                self.assertEqual(e.db.execute("SELECT count(*) FROM events").fetchone()[0], 1)
            finally:
                e.close()


    def test_usb_uuid_reconnect(self):
        from easyscreen_pi.storage import Storage
        with tempfile.TemporaryDirectory() as d:
            mp = os.path.join(d, "usb")
            os.mkdir(mp)
            devices = ["/dev/sda1"]
            ids = {"/dev/sda1": "original", "/dev/sdb1": "other", "/dev/sdc1": "original"}
            mounts = {"/dev/sda1": mp}
            def run(cmd):
                if cmd[0] == "umount":
                    mounts.clear()
                else:
                    mounts[cmd[-2]] = cmd[-1]
                return types.SimpleNamespace(returncode=0, stderr="")
            storage = Storage(run=run, partitions=lambda: devices, mounted=mounts.get,
                              mount_dir=mp, fallback=os.path.join(d, "ram"), identity=ids.get)
            root = storage.find()
            self.assertTrue(storage.usb())
            devices[:] = ["/dev/sdb1"]
            self.assertFalse(storage.usb())
            self.assertEqual(storage.find(), storage.fallback)
            self.assertFalse(storage.usb())
            devices.append("/dev/sdc1")
            self.assertEqual(storage.find(), root)
            self.assertTrue(storage.usb())
            self.assertEqual(storage.dev, "/dev/sdc1")

    def test_power_flags(self):
        from easyscreen_pi.health import power_status
        for flags in (0, 0x50005, 0x50000):
            self.assertEqual(power_status(lambda *a, **k: types.SimpleNamespace(
                returncode=0, stdout="throttled=0x%x" % flags)), flags)
        self.assertIsNone(power_status(lambda *a, **k: types.SimpleNamespace(
            returncode=0, stdout="invalid")))

    def test_sdr_supervisor_retry(self):
        from easyscreen_pi.radio import SdrManager
        manager = SdrManager(types.SimpleNamespace(sdr_enabled="on"), lambda *a: None)
        dead = types.SimpleNamespace(done=lambda: True, cancelled=lambda: False, exception=lambda: None)
        live = types.SimpleNamespace(done=lambda: False)
        manager.tasks["test"] = (dead, (), {})
        starts = []
        def start(*args):
            starts.append(args)
            return live
        manager._start = start
        manager.recover()
        manager.recover()
        self.assertEqual(len(starts), 1)
        self.assertIs(manager.tasks["test"][0], live)
        manager.tasks["test"] = (dead, (), {})
        manager.recover()
        self.assertEqual(len(starts), 1)


class DatabaseIsolation(unittest.TestCase):
    def test_closed_database_suspends_live_writes(self):
        from easyscreen_pi.eventlog import EventLog
        db = EventLog(":memory:")
        db.close()
        self.assertFalse(db.add("test"))
        self.assertIsNotNone(db.storage_error)
        self.assertFalse(db.add("test"))
        db.auto_call(lambda: self.fail("automatic write attempted after failure"))
        self.assertFalse(db.lock.locked())


class DatabaseBackup(unittest.TestCase):
    def test_verified_backup_and_retention(self):
        from easyscreen_pi.eventlog import EventLog
        with tempfile.TemporaryDirectory() as folder:
            db = EventLog(os.path.join(folder, "drives.db"))
            try:
                db.add("test", label="committed")
                for _ in range(9):
                    self.assertTrue(db._backup_lock.acquire(False))
                    db._backup_worker()
                backups = os.path.join(folder, "backups")
                names = sorted(os.listdir(backups))
                self.assertEqual(len(names), 7)
                for name in names:
                    with sqlite3.connect(os.path.join(backups, name)) as copy:
                        self.assertEqual(copy.execute("PRAGMA integrity_check").fetchall(), [("ok",)])
                        self.assertEqual(copy.execute("SELECT label FROM events").fetchall(), [("committed",)])
                db.close()
                self.assertTrue(db._backup_lock.acquire(False))
                db._backup_worker()
                self.assertEqual(sorted(os.listdir(backups)), names)
                self.assertFalse(db._backup_lock.locked())
            finally:
                db.close()


if __name__ == "__main__":
    unittest.main(verbosity=2)
