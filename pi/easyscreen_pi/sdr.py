"""The RTL-SDR side: rtl_power sweeps the bands, BandDetector looks for bursts above each band's usual level.

What this can and can't tell you: a burst in Band 14's uplink (788-798 MHz) means an LTE device on Band 14 is
transmitting nearby. FirstNet (police, fire, EMS) uses Band 14, but so do ordinary AT&T phones, so on its own it's a
hint (score 50, never an alert). Mobile radios on the 700 MHz public-safety narrowband channels transmit at 799-805 MHz;
where your area's police radio system uses them, a burst there is a better sign (score 60, still not an alert alone).
The levels are relative (rtl_power's dB aren't calibrated): "+14 dB" means 14 dB above that band's usual level here.
"""
import asyncio, collections, logging, shutil, time
from collections import deque

from . import protocol

log = logging.getLogger("sdr")
SWEEP_TIMEOUT_S = 60
RESTART_DELAY_S = 5
MISSING_RETRY_S = 60


def parse_rtl_power(line):
    """One rtl_power CSV line -> (hz_low, hz_step, [dB...]) or None."""
    p = [x.strip() for x in line.split(",")]
    if len(p) < 7:
        return None
    try:
        lo, step = float(p[2]), float(p[4])
        return lo, step, [float(x) for x in p[6:] if x not in ("nan", "-nan", "")]
    except ValueError:
        return None


class SweepAssembler:
    """rtl_power prints one line per hop; a sweep is complete when the first hop comes round again."""

    def __init__(self):
        self.first = None
        self.hops = {}

    def feed(self, line):
        """Returns (freqs, dbs) for a finished sweep, else None."""
        r = parse_rtl_power(line)
        if not r:
            return None
        lo, step, dbs = r
        done = None
        if self.first is None:
            self.first = lo
        elif lo == self.first and self.hops:
            done = self._flush()
        self.hops[lo] = (step, dbs)
        return done

    def _flush(self):
        freqs, dbs = [], []
        for lo in sorted(self.hops):
            step, d = self.hops[lo]
            for i, v in enumerate(d):
                freqs.append(lo + i * step)
                dbs.append(v)
        self.hops = {}
        return freqs, dbs


def _pct(vals, q):
    s = sorted(vals)
    return s[min(len(s) - 1, int(q * (len(s) - 1)))]


class BandDetector:
    """One band. Each bin's usual level is the 20th percentile of its last 60 sweeps (about a minute). A burst is a run
    of neighbouring bins at least min_width wide, threshold dB above their usual level, after taking off how much the
    whole sweep rose (gain or wide-band noise). It counts when seen in `confirm` of the last 3 sweeps (2 for LTE, 1 for
    a narrowband radio, which may key up for only a couple of seconds)."""

    WARMUP = 12          # sweeps before anything is reported
    HISTORY = 60

    def __init__(self, band, threshold_db, min_width_hz, hold_s):
        self.b = band
        self.thr, self.hold = threshold_db, hold_s
        self.min_w = getattr(band, "min_width_hz", min_width_hz)     # the band's own, else the [sdr] default
        self.confirm = getattr(band, "confirm", 2)
        self.hist = {}               # bin freq -> deque of dB
        self.base = {}               # bin freq -> usual level
        self.n = 0
        self.bin = 50e3
        self.chan_ok = {}            # bin freq -> holds one of the band's channels (bands with a channel list)
        self.recent = deque(maxlen=3)
        self.active = False
        self.last_seen = 0.0
        self.peak = 0.0              # dB above usual, latest burst
        self.last = {"peak": 0.0, "neigh": 0.0, "floor_rise": 0.0}   # for `easyscreen-pi sdr`

    def _excess(self, freqs, dbs, lo, hi, rise):
        """(best excess of a run of neighbouring bins at least min_width wide, best single-bin excess) in lo..hi."""
        best_wide = best_any = 0.0
        start, run_best, prev = None, 0.0, None
        for f, v in zip(freqs, dbs):
            if f < lo or f > hi or f not in self.base:
                continue
            if self.b.channels and lo == self.b.lo and not self._on_channel(f):
                continue                                     # a channel list: only bins holding one of its channels
            e = v - self.base[f] - rise
            best_any = max(best_any, e)
            if e >= self.thr:
                if start is None or prev is None or f - prev > 1.5 * self.bin:
                    start, run_best = f, e
                else:
                    run_best = max(run_best, e)
                if f - start + self.bin >= self.min_w:
                    best_wide = max(best_wide, run_best)
            else:
                start = None
            prev = f
        return best_wide, best_any

    def _on_channel(self, f):
        ok = self.chan_ok.get(f)
        if ok is None:                                       # a 12.5 kHz channel shows in the bin whose middle is nearest
            half = self.bin / 2 + 6.25e3
            ok = self.chan_ok[f] = any(abs(f - c) <= half for c in self.b.channels)
        return ok

    def sweep(self, freqs, dbs, now=None):
        """Feed one sweep. Returns "new", "update", "gone" or None."""
        now = time.time() if now is None else now
        lo = min(self.b.lo, self.b.neighbour[0] if self.b.neighbour else self.b.lo)
        hi = max(self.b.hi, self.b.neighbour[1] if self.b.neighbour else self.b.hi)
        rises = []
        for f, v in zip(freqs, dbs):
            if lo <= f <= hi:
                h = self.hist.setdefault(f, deque(maxlen=self.HISTORY))
                if f in self.base:
                    rises.append(v - self.base[f])
                h.append(v)
        self.n += 1
        if self.n == 1 and len(freqs) > 1:                   # bin width, from the sweep itself
            d = sorted(b - a for a, b in zip(freqs, freqs[1:]) if b > a)
            self.bin = d[len(d) // 2] if d else 50e3
        rise = _pct(rises, 0.5) if rises else 0.0           # the whole stretch moved together: not a burst
        hit = False
        if self.n > self.WARMUP:
            peak, _ = self._excess(freqs, dbs, self.b.lo, self.b.hi, rise)
            neigh = self._excess(freqs, dbs, *self.b.neighbour, rise)[1] if self.b.neighbour else 0.0
            self.last = {"peak": peak, "neigh": neigh, "floor_rise": rise}
            hit = peak >= self.thr and not (self.b.neighbour and neigh > peak)
            if hit:
                self.peak = peak
        # Usual levels from history (every 5 sweeps: cheap enough for a Pi 3). Bins in a burst don't pull it up much,
        # since it's the 20th percentile.
        if self.n <= self.WARMUP or self.n % 5 == 0:
            for f, h in self.hist.items():
                self.base[f] = _pct(h, 0.2)
        self.recent.append(hit)
        if sum(self.recent) >= self.confirm:
            self.last_seen = now
            if not self.active:
                self.active = True
                return "new"
            return "update"
        if self.active and now - self.last_seen > self.hold:
            self.active = False
            return "gone"
        return None

    def ident(self):
        return "sdr-" + self.b.name

    def line(self):
        rssi = -100 + int(round(self.peak))                # relative: higher is stronger, for sorting on the display
        return protocol.hit("r", self.ident(), self.b.cat, self.b.score, self.b.score, rssi, self.b.rule, "+%d dB" % round(self.peak))


def rtl_power_cmd(cfg, lo=None, hi=None, bin_hz=None, device=None):
    if lo is None:
        lo, hi = cfg.sweep_range()
    bin_hz = bin_hz or cfg.bin_hz
    cmd = ["rtl_power", "-f", "%dk:%dk:%gk" % (lo / 1e3, hi / 1e3, bin_hz / 1e3), "-i", "1", "-c", "0.2"]
    if device not in (None, "", "0", 0):
        cmd += ["-d", str(device)]
    if cfg.gain != "auto":
        cmd += ["-g", cfg.gain]
    if cfg.ppm:
        cmd += ["-p", str(cfg.ppm)]
    return cmd + ["-"]


async def run(cfg, on_sweep, lo=None, hi=None, bin_hz=None, device=None, name="SDR", on_why=None, on_restart=None):
    """Supervise one dongle. A live child without completed sweeps is also a fault.
    on_restart(reason): a recovery attempt; on_why(text): current status."""
    on_why = on_why or (lambda why: None)
    on_restart = on_restart or (lambda reason: None)
    if cfg.sdr_enabled == "off" or (lo is None and not cfg.bands):
        log.info("%s off", name)
        on_why("off")
        return
    if not shutil.which("rtl_power"):
        log.warning("rtl_power not found (sudo apt install rtl-sdr): no SDR listening")
        on_why("rtl_power isn't installed")
        return
    quiet = False
    while True:
        cmd = rtl_power_cmd(cfg, lo, hi, bin_hz, device)
        if not quiet:
            log.info("%s starting: %s", name, " ".join(cmd))
        try:
            proc = await asyncio.create_subprocess_exec(*cmd, stdout=asyncio.subprocess.PIPE, stderr=asyncio.subprocess.PIPE)
        except OSError as e:
            reason = "cannot start rtl_power: %s" % e
            on_restart(reason)
            on_why(reason)
            log.warning("%s: %s; retrying", name, reason)
            await asyncio.sleep(MISSING_RETRY_S)
            continue
        asm, sweeps = SweepAssembler(), 0
        deadline = time.monotonic() + SWEEP_TIMEOUT_S
        stalled = False
        read_error = ""
        tail = collections.deque(maxlen=20)

        async def drain():
            while True:
                ln = await proc.stderr.readline()
                if not ln:
                    return
                tail.append(ln.decode(errors="replace").rstrip())
        drainer = asyncio.ensure_future(drain())
        try:
            while True:
                # Use a deadline from the last complete nonempty sweep, not the last
                # line: partial hops or garbage must not keep a stuck scanner alive.
                remaining = deadline - time.monotonic()
                if remaining <= 0:
                    stalled = True
                    break
                try:
                    raw = await asyncio.wait_for(proc.stdout.readline(), remaining)
                except asyncio.TimeoutError:
                    stalled = True
                    break
                except (OSError, ValueError) as e:
                    read_error = "rtl_power read error: %s" % e
                    break
                if not raw:
                    break
                sw = asm.feed(raw.decode(errors="replace"))
                if sw and sw[0] and sw[1]:
                    sweeps += 1
                    deadline = time.monotonic() + SWEEP_TIMEOUT_S
                    on_sweep(*sw)
        finally:
            if proc.returncode is None:
                try:
                    proc.kill()
                except ProcessLookupError:
                    pass
            await proc.wait()
            try:
                await asyncio.wait_for(drainer, 2)
            except (asyncio.TimeoutError, asyncio.CancelledError):
                drainer.cancel()
            err = "\n".join(tail)
        detail = (err.strip().splitlines() or [""])[-1][:240]
        if stalled or read_error:
            reason = "no completed sweeps for %d s" % SWEEP_TIMEOUT_S if stalled else read_error
            if detail:
                reason += " (" + detail + ")"
            delay = RESTART_DELAY_S
        elif sweeps:
            reason = "rtl_power stopped after %d sweeps" % sweeps
            if detail:
                reason += " (" + detail + ")"
            delay = RESTART_DELAY_S
        else:
            reason = "no RTL-SDR plugged in" if "No supported devices" in err else (detail or "rtl_power exited without sweeps")
            delay = MISSING_RETRY_S
        on_restart(reason)
        on_why(reason + "; restarting")
        if not quiet or sweeps or stalled:
            log.warning("%s: %s; retrying in %d s", name, reason, delay)
        quiet = not sweeps and not stalled
        await asyncio.sleep(delay)
