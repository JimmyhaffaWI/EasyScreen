"""What the Pi box tells the display: the Spotter's hits as they come, plus the SDR's, under one hello and one status
line. Everything current is kept so a display that (re)connects gets the full picture at once."""
import logging, time

from . import SHORT, protocol

log = logging.getLogger("hub")
SPOTTER_STALE_S = 75


class Hub:
    def __init__(self, label="", send=None, clock=time.time):
        self.label = label
        self.send = send or (lambda line: None)   # to the display (queued by the link; dropped while it's down)
        self.clock = clock
        self.t0 = clock()
        self.sp = {"fw": "", "label": "Spotter", "pos": "roof", "schema": "0"}
        self.sp_last = 0.0                         # last line from the Spotter
        self.sp_rates = (0, 0, 0)                  # ble/s, wifi/s, tracked (from its S line)
        self.hits = {}                             # (proto, id) -> H line, Spotter and SDR alike
        self._sent = {}                            # SDR hit -> (when, peak) it last went to the display

    # ---- the hello and status the display sees
    def hello_line(self):
        fw = "pi%s/%s" % (SHORT, self.sp["fw"]) if self.sp["fw"] else "pi%s" % SHORT
        return protocol.hello(fw, self.label or self.sp["label"], self.sp["pos"], self.sp["schema"])

    def status_line(self):
        fresh = self.clock() - self.sp_last < SPOTTER_STALE_S
        ble, wifi, _ = self.sp_rates if fresh else (0, 0, 0)
        return protocol.status(int(self.clock() - self.t0), ble, wifi, len(self.hits))

    def snapshot(self):
        """Lines for a display that just connected."""
        return [self.hello_line()] + list(self.hits.values()) + [self.status_line()]

    # ---- from the Spotter (any thread is fine: send only queues)
    def spotter_line(self, line):
        kind, f = protocol.parse(line)
        if kind is None:
            return
        self.sp_last = self.clock()
        if kind == "#":
            log.info("spotter: %s", f[0])
        elif kind == "I":
            old = dict(self.sp)
            self.sp.update(fw=f[1], label=f[2], pos=f[3], schema=f[4] if len(f) > 4 else "0")
            if self.sp != old:
                log.info("Spotter %s (%s, %s)", f[1], f[2], f[3])
                self.send(self.hello_line())
        elif kind == "H":
            self.hits[(f[1], f[2])] = line.strip()
            self.send(line.strip())
        elif kind == "G":
            self.hits.pop((f[1], f[2]), None)
            self.send(line.strip())
        elif kind == "S":
            try:
                self.sp_rates = (int(f[2]), int(f[3]), int(f[4]))
            except ValueError:
                return
            self.send(self.status_line())

    def spotter_gone(self):
        """Spotter unplugged: its hits go (the display would drop them after 90 s anyway)."""
        for key in [k for k in self.hits if k[0] in ("b", "w")]:
            self.send(protocol.gone(*key))
            del self.hits[key]

    # ---- from the SDR
    def sdr_event(self, det, what):
        """An SDR band changed (BandDetector.sweep's result). An unchanged hit is repeated every 10 s: the display
        drops a hit it hasn't heard of for 90 s."""
        key, now = ("r", det.ident()), self.clock()
        if what in ("new", "update"):
            line = det.line()
            self.hits[key] = line
            if what == "new":
                log.info("SDR: %s %s", det.b.rule, line.rsplit("|", 1)[-1])
            t, peak = self._sent.get(key, (0, -99))
            if what == "new" or det.peak - peak >= 6 or now - t >= 10:    # like the Spotter: 6 dB closer, or 10 s
                self._sent[key] = (now, det.peak)
                self.send(line)
        elif what == "gone" and key in self.hits:
            del self.hits[key]
            log.info("SDR: %s gone", det.b.rule)
            self.send(protocol.gone(*key))

    def tick(self):
        """Every 30 s: a status line (when the Spotter is quiet or missing, the Pi box's own)."""
        if self.clock() - self.sp_last >= 30:
            self.send(self.status_line())
