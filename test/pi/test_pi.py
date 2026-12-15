"""Host tests for the Pi box (pi/easyscreen_pi): run  test/pi/run.sh"""
import asyncio, json, os, random, stat, sys, tempfile, threading, time, types, unittest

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
        self.assertIn("police radio+router", self.combo_line())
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

    def test_manager_restarts_only_on_range_change(self):
        from easyscreen_pi import radio
        started = []

        async def fake_run(cfg, on_sweep, lo=None, hi=None, bin_hz=None, device=None, name="SDR"):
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
                self.assertEqual(len(started), 3)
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
