"""Host tests for the Pi box (pi/easyscreen_pi): run  test/pi/run.sh"""
import asyncio, os, random, stat, sys, tempfile, threading, time, types, unittest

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
        self.assertEqual(snap[0][:2], "I|"); self.assertEqual(len(snap), 3)
        h.spotter_line("G|b|aa:bb:cc:dd:ee:01")
        self.assertEqual(out[-1], "G|b|aa:bb:cc:dd:ee:01"); self.assertEqual(len(h.snapshot()), 2)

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


class DisplayLinkFake(unittest.TestCase):
    """DisplayLink against a stand-in bleak: connects, sends the snapshot, then queued lines, in pieces <= MTU."""

    def test_link(self):
        written = []

        class Chr: pass

        class Services:
            def get_characteristic(self, u): return Chr() if u == protocol.CHAR_UUID else None

        class FakeClient:
            def __init__(self, dev, timeout=0, disconnected_callback=None):
                self.is_connected, self.services, self.mtu_size = True, Services(), 64
            async def __aenter__(self): return self
            async def __aexit__(self, *a): return False
            async def write_gatt_char(self, u, data, response=True): written.append(bytes(data))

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
            t.cancel()
        asyncio.run(go())
        self.assertTrue(all(len(w) <= 61 for w in written))
        text = b"".join(written).decode()
        self.assertTrue(text.startswith("I|pi%s/0.1.2|Spotter|roof|25\nH|b|aa:bb:cc:dd:ee:01|" % SHORT), text)
        self.assertTrue(text.endswith("G|b|aa:bb:cc:dd:ee:01\n"), text)
        del sys.modules["bleak"]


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
        tmp = tempfile.mkdtemp()
        cfg = Config(CONF); cfg.state_path = os.path.join(tmp, "state.json"); cfg.auto_protect = False
        h = hubmod.Hub("", None); link = display.DisplayLink(cfg, h.snapshot); h.send = link.send

        async def go():
            t = asyncio.create_task(link.run())
            for _ in range(100):
                await asyncio.sleep(0.02)
                if link.up: break
            t.cancel()
        asyncio.run(go())
        self.assertEqual(paired, [True]); self.assertTrue(link.up)
        self.assertEqual(cfg.load_state()["display"], "7C:D5:44:3C:C1:5E")
        self.assertTrue(b"".join(written).startswith(b"I|pi"))
        del sys.modules["bleak"]

    def test_defaults(self):
        cfg = Config(None)
        self.assertTrue(cfg.auto_pair); self.assertFalse(cfg.auto_protect)


if __name__ == "__main__":
    unittest.main(verbosity=2)
