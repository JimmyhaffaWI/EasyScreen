"""Which channels the SDR dongles watch, and running them.

Bands: the fixed [sdr] bands (Band 14, the 700 / 800 MHz public-safety bands) plus the local channels for the area
(freqs.py): picked by state and counties in the settings, or, with a GPS fix, the ones within radius_km of where you are
(redone after every 10 km). Dongle 0 watches everything at 700/800 MHz. A second dongle (dongles = 2) watches the local
VHF or UHF channels. With one dongle those are left out (logged once).
"""
import asyncio, logging, time

from . import freqs as fq, sdr as sdrmod
from .config import Band

log = logging.getLogger("radio")
MOVE_KM = 10.0
GENERIC_RADIO = ("ps700", "ps800", "dane800")


class Area:
    """The local channels: {mhz: police} for the settings' state + counties, or around a GPS position."""

    def __init__(self, cfg):
        self.cfg = cfg
        self.center = None                   # the GPS position the channels were picked for
        self.chans = {}
        self.where = ""

    def manual(self):
        c = self.cfg
        if not c.area_state:
            self.chans, self.where = {}, ""
            return self.chans
        data = fq.load(c.freqs_dir, c.area_state)
        if not data:
            log.warning("no channel file for %s in %s (pi/freqs: built monthly from the FCC's license database)", c.area_state, c.freqs_dir)
            self.chans, self.where = {}, ""
            return self.chans
        self.chans = fq.select(data, c.area_counties, police_only=c.police_only)
        self.where = "%s%s" % (", ".join(c.area_counties) + " " if c.area_counties else "all of ", c.area_state)
        log.info("local channels for %s: %s (FCC data of %s)", self.where, fq.summary(self.chans), data.get("built", "?"))
        return self.chans

    def at(self, lat, lon):
        """With a GPS fix: new channels when we've moved MOVE_KM since the last pick. Returns True when they changed."""
        if self.cfg.area_gps == "off":
            return False
        if self.center and fq.km(self.center[0], self.center[1], lat, lon) < MOVE_KM:
            return False
        sts = fq.states_near(self.cfg.freqs_dir, lat, lon, self.cfg.radius_km)
        chans = {}
        for st in sts:
            for f, p in fq.select(fq.load(self.cfg.freqs_dir, st), center=(lat, lon), radius_km=self.cfg.radius_km,
                                  police_only=self.cfg.police_only).items():
                chans[f] = max(chans.get(f, 0), p)
        self.center = (lat, lon)
        if not sts:
            return False                     # no data for here: keep what we have
        changed = chans != self.chans
        self.chans, self.where = chans, "%.0f km around %.3f, %.3f (%s)" % (self.cfg.radius_km, lat, lon, "+".join(sts))
        if changed:
            log.info("local channels for %s: %s", self.where, fq.summary(chans))
        return changed


def plan(cfg, chans):
    """[(name, device, lo, hi, bin_hz, [Band...]), ...] for the dongles."""
    local = fq.local_bands(chans, Band) if chans else []
    local_high = [b for b in local if b.lo >= 500e6]
    # Known local 700/800 MHz channels replace the whole-band radio watches (one hit per key-up, not two).
    generic = [b for b in cfg.bands if not (local_high and b.name in GENERIC_RADIO)]
    high = generic + local_high
    out = []
    if high:
        lo, hi = cfg.sweep_range(list(cfg.bands) + local_high)    # the same range wherever we are: no restarts
        out.append(("SDR 1 (700/800 MHz)", cfg.devices[0], lo, hi, cfg.bin_hz, high))
    low = [b for b in local if b.lo < 500e6]
    if low:
        if cfg.dongles < 2:
            log.info("local VHF/UHF channels left out: they need a second RTL-SDR ([sdr] dongles = 2)")
        else:
            groups = {"vhf": [b for b in low if b.hi < 175e6], "uhf": [b for b in low if b.lo >= 380e6]}
            pick = cfg.second_band if cfg.second_band in groups else \
                max(groups, key=lambda g: sum(len(b.channels) for b in groups[g] if b.cat == "P") * 1000 +
                    sum(len(b.channels) for b in groups[g]))
            bs = groups[pick]
            if bs:
                lo = min(b.lo for b in bs) - 0.2e6
                hi = max(b.hi for b in bs) + 0.2e6
                out.append(("SDR 2 (%s)" % pick.upper(), cfg.devices[1], lo, hi, cfg.bin2_hz, bs))
    return out


def _sig(b):
    return (b.name, tuple(b.channels), b.lo, b.hi)


class SdrManager:
    """Runs one rtl_power per dongle, and swaps their bands when the area changes (restarting a dongle only when its
    frequency range changes)."""

    def __init__(self, cfg, on_event):
        self.cfg, self.on_event = cfg, on_event
        self.tasks = {}                      # name -> (task, (device, lo, hi, bin), {sig: detector})
        self.last = {}                       # name -> time of its last sweep (health)
        self.why = {}                        # name -> why it isn't listening, "" when it is
        self.retry_after = {}
        self.stats = {}                      # bounded, per-dongle lifetime metrics since service start

    def _dets(self, bands, old):
        c = self.cfg
        return {_sig(b): old.get(_sig(b)) or sdrmod.BandDetector(b, c.threshold_db, c.min_width_hz, c.hold_s) for b in bands}

    def apply(self, chans):
        if self.cfg.sdr_enabled == "off":
            return
        want = {}
        for name, dev, lo, hi, bin_hz, bands in plan(self.cfg, chans):
            want[name] = ((dev, lo, hi, bin_hz), bands)
        for name in list(self.tasks):
            if name not in want:
                self._stop(name)
        for name, (key, bands) in want.items():
            cur = self.tasks.get(name)
            if cur and cur[1] == key:
                dets = self._dets(bands, cur[2])
                for sig, d in cur[2].items():
                    if sig not in dets and d.active:
                        self.on_event(d, "gone")
                cur[2].clear()
                cur[2].update(dets)
                continue
            if cur:
                self._stop(name)
            dets = self._dets(bands, {})
            self.tasks[name] = (self._start(name, key, dets), key, dets)

    def recover(self):
        """Restart a supervisor that unexpectedly exited, without duplicating live tasks."""
        if self.cfg.sdr_enabled == 'off':
            return
        now = time.monotonic()
        for name, (task, key, dets) in list(self.tasks.items()):
            if not task.done() or self.why.get(name) == 'off':
                continue
            if now < self.retry_after.get(name, 0):
                continue
            self.retry_after[name] = now + 60
            if not task.cancelled():
                error = task.exception()
                if error:
                    log.warning('%s supervisor exited: %s', name, error)
            for d in dets.values():
                if d.active:
                    self.on_event(d, 'gone')
                    d.active = False
            self.tasks[name] = (self._start(name, key, dets), key, dets)

    def _stop(self, name):
        self.retry_after.pop(name, None)
        task, _key, dets = self.tasks.pop(name)
        task.cancel()
        for d in dets.values():
            if d.active:
                self.on_event(d, "gone")

    def _start(self, name, key, dets):
        dev, lo, hi, bin_hz = key

        self.last[name] = 0.0
        stats = self.stats.setdefault(name, {"last_mono": None, "interval_s": None, "interval_sum": 0.0,
                                             "interval_count": 0, "max_interval_s": None, "restarts": 0,
                                             "last_error": ""})
        previous = None
        self.why[name] = "starting"
        self.started = getattr(self, "started", {})
        self.started[name] = time.time()

        def on_sweep(freqs, dbs):
            nonlocal previous
            now = time.monotonic()
            if previous is not None:
                interval = max(0.0, now - previous)
                stats["interval_s"] = interval
                stats["interval_sum"] += interval
                stats["interval_count"] += 1
                stats["max_interval_s"] = max(stats["max_interval_s"] or 0.0, interval)
            previous = stats["last_mono"] = now
            self.last[name] = time.time()
            self.why[name] = ""
            for d in list(dets.values()):
                ev = d.sweep(freqs, dbs)
                if ev:
                    self.on_event(d, ev)
        def on_restart(reason):
            nonlocal previous
            previous = None  # do not count recovery downtime as a sweep interval
            stats["restarts"] += 1
            stats["last_error"] = reason
        return asyncio.ensure_future(sdrmod.run(self.cfg, on_sweep, lo, hi, bin_hz, dev, name,
                                                on_why=lambda why: self.why.__setitem__(name, why),
                                                on_restart=on_restart))

    def diagnostics(self, name):
        s = self.stats.get(name, {})
        last = s.get("last_mono")
        count = s.get("interval_count", 0)
        return {"last_sweep_s": None if last is None else round(max(0.0, time.monotonic() - last), 1),
                "interval_s": None if s.get("interval_s") is None else round(s["interval_s"], 2),
                "avg_interval_s": round(s["interval_sum"] / count, 2) if count else None,
                "max_interval_s": None if s.get("max_interval_s") is None else round(s["max_interval_s"], 2),
                "restarts": s.get("restarts", 0), "last_error": s.get("last_error", "")}

    def health(self, now=None):
        """{dongle name: {state, why}}: ok while it sweeps; down when it hasn't for a while (unplugged, stuck)."""
        from .health import SDR_STALE_S
        now = time.time() if now is None else now
        out = {}
        for name in self.tasks:
            why = self.why.get(name, "")
            if why == "off":
                out[name] = {"state": "off", "why": "no bands to watch"}
            elif why and why != "starting":
                out[name] = {"state": "down", "why": why}
            elif now - self.last.get(name, 0) < SDR_STALE_S:
                out[name] = {"state": "ok", "why": ""}
            elif why == "starting" and now - getattr(self, "started", {}).get(name, 0) < SDR_STALE_S:
                out[name] = {"state": "wait", "why": "starting"}
            else:
                out[name] = {"state": "down", "why": why if why and why != "starting" else "no sweeps for %d s" % SDR_STALE_S}
        return out

    def detectors(self):
        return [d for _t, _k, dets in self.tasks.values() for d in dets.values()]
