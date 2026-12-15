"""The Pi box's decisions, and what it tells the display. The display only shows what comes from here.

In: the Spotter's lines (USB), the SDR's band events, speed (from the display's "V" notifications, or a GPS puck).
Out: protocol lines for the display (hello, hits, gone, status).

Decisions:
  - Rides along: a hit heard without a break for RIDE_M of driving, at an in-car signal, is in our own car (a phone,
    the car's Wi-Fi, an AT&T phone on Band 14). It's never shown again (remembered across drives). Alerts never ride.
  - Combinations: several kinds of police-car gear turning up together (a fleet router, police Bluetooth / Wi-Fi gear,
    a Band 14 burst, a public-safety radio keying up), all first heard within COMBO_WINDOW_S of each other, become one
    "police vehicle" hit. Two kinds with police gear or a police radio among them: an alert (75). Three or more: 85.
  - Only hits scoring SHOW_MIN or more go to the display (weaker ones still count towards combinations).
"""
import json, logging, os, time

from . import SHORT, protocol

log = logging.getLogger("hub")
SPOTTER_STALE_S = 75
HIT_STALE_S = 90                 # like the display: a hit not refreshed for this long is gone
RIDE_M = 3000.0                  # ~1.9 miles heard without a break
RIDE_GAP_S = 30                  # a longer silence starts a new run
RIDE_RSSI = -62                  # Bluetooth / Wi-Fi: about what a device inside the car gives
RIDE_RSSI_SDR = -75              # SDR hits carry -100 + dB above usual: +25 dB
RIDE_MAX = 16
COMBO_WINDOW_S = 60
COMBO_ACTIVE_S = 20              # a part must have been heard this recently
SHOW_MIN = 50
COMBO_KEY = ("r", "combo")


class Hit:
    __slots__ = ("proto", "id", "cat", "score", "best", "rssi", "rule", "name", "first", "last", "run_odo", "rssi_avg",
                 "ride", "shown", "sent", "sent_rssi")

    def __init__(self, proto, ident, now, odo):
        self.proto, self.id = proto, ident
        self.cat, self.score, self.best, self.rssi, self.rule, self.name = "-", 0, 0, -127, "", ""
        self.first = self.last = now
        self.run_odo, self.rssi_avg = odo, None
        self.ride = self.shown = False
        self.sent, self.sent_rssi = 0.0, -127

    def line(self):
        return protocol.hit(self.proto, self.id, self.cat, self.score, self.best, self.rssi, self.rule, self.name)

    def kind(self):
        """What this hit is evidence of, for combinations (None: doesn't count)."""
        if self.proto in ("b", "w"):
            return {"F": "router", "P": "gear"}.get(self.cat)
        if self.proto == "r" and self.id != COMBO_KEY[1]:
            return {"L": "lte", "P": "radio", "E": "psradio"}.get(self.cat)
        return None


KIND_LABEL = {"router": "router", "gear": "police gear", "lte": "Band 14", "radio": "police radio", "psradio": "PS radio"}


class Hub:
    def __init__(self, label="", send=None, clock=time.time, ride_path=None):
        self.label = label
        self.send = send or (lambda line: None)
        self.clock = clock
        self.t0 = clock()
        self.sp = {"fw": "", "label": "Spotter", "pos": "roof", "schema": "0"}
        self.sp_last = 0.0
        self.sp_rates = (0, 0, 0)
        self.hits = {}                                 # (proto, id) -> Hit
        self.odo = 0.0                                 # metres driven
        self.speed_t = None                            # last speed sample
        self.gps_speed_t = -1e9
        self.ride_path = ride_path
        self.persist = None                            # set by the service: saves through the read-only SD card
        self.ride_ids = self._ride_load()
        self.status_t = clock()
        self.net = ("", "")                            # the Pi's address and Wi-Fi name, for the display

    # ---- hello / status / snapshot
    def hello_line(self):
        fw = "pi%s/%s" % (SHORT, self.sp["fw"]) if self.sp["fw"] else "pi%s" % SHORT
        return protocol.hello(fw, self.label or self.sp["label"], self.sp["pos"], self.sp["schema"])

    def status_line(self):
        fresh = self.clock() - self.sp_last < SPOTTER_STALE_S
        ble, wifi, _ = self.sp_rates if fresh else (0, 0, 0)
        return protocol.status(int(self.clock() - self.t0), ble, wifi, sum(1 for h in self.hits.values() if h.shown))

    def snapshot(self):
        return ([self.hello_line()] + [h.line() for h in self.hits.values() if h.shown] + [self.status_line()] +
                ([protocol.net(*self.net)] if any(self.net) else []))

    def set_net(self, ip, ssid):
        if (ip, ssid) != self.net:
            self.net = (ip, ssid)
            self.send(protocol.net(ip, ssid))

    # ---- motion: metres driven, from the display's speed or the GPS (GPS wins while it has a fix)
    def speed(self, mps, source="display"):
        now = self.clock()
        if source == "gps":
            self.gps_speed_t = now
        elif now - self.gps_speed_t < 3:
            return
        if self.speed_t is not None and mps is not None and mps >= 0:
            self.odo += mps * min(2.0, max(0.0, now - self.speed_t))     # a gap: don't count it at the last speed
        self.speed_t = now if mps is not None and mps >= 0 else None

    def display_notify(self, text):
        """A "V|<mph>|<heading>" line from the display."""
        for line in text.splitlines():
            f = line.strip().split("|")
            if len(f) >= 2 and f[0] == "V":
                try:
                    mph = int(f[1])
                except ValueError:
                    continue
                self.speed(mph * 0.44704 if mph >= 0 else None)

    # ---- the ride-along memory (kept where it survives the read-only SD card, see Config.data_dir)
    def _ride_load(self):
        try:
            with open(self.ride_path) as f:
                return list(json.load(f))[-RIDE_MAX:]
        except (OSError, ValueError, TypeError):
            return []

    def _ride_add(self, ident):
        if ident in self.ride_ids:
            return
        self.ride_ids = (self.ride_ids + [ident])[-RIDE_MAX:]
        if self.ride_path:
            try:
                if self.persist:
                    self.persist.write(self.ride_path, json.dumps(self.ride_ids))
                    return
                tmp = self.ride_path + ".tmp"
                with open(tmp, "w") as f:
                    json.dump(self.ride_ids, f)
                os.replace(tmp, self.ride_path)
            except Exception as e:
                log.debug("ride list not saved: %s", e)

    def ride_clear(self):
        self.ride_ids = []
        for h in self.hits.values():
            h.ride = False
        if self.ride_path:
            try:
                if self.persist:
                    self.persist.remove(self.ride_path)
                else:
                    os.remove(self.ride_path)
            except Exception:
                pass

    # ---- a hit came in (Spotter or SDR): update, decide, tell the display
    def _update(self, proto, ident, cat, score, best, rssi, rule, name):
        now = self.clock()
        key = (proto, ident)
        h = self.hits.get(key)
        if h is None:
            h = self.hits[key] = Hit(proto, ident, now, self.odo)
            h.ride = ident in self.ride_ids
        elif now - h.last > RIDE_GAP_S:
            h.run_odo, h.rssi_avg = self.odo, None                  # a new run
        h.cat, h.score, h.best, h.rssi, h.rule, h.name, h.last = cat, score, best, rssi, rule, name, now
        h.rssi_avg = rssi if h.rssi_avg is None else (3 * h.rssi_avg + rssi) / 4
        if h.best >= protocol.ALERT_BEST:
            h.ride = False
        elif not h.ride and self.odo - h.run_odo >= RIDE_M and h.rssi_avg >= (RIDE_RSSI_SDR if proto == "r" else RIDE_RSSI):
            h.ride = True
            self._ride_add(ident)
            log.info("rides along with us, hidden from now on: %s %s (%s)", proto, ident, rule)
        self._publish(h)
        self._combo()

    def _publish(self, h, force=False):
        now = self.clock()
        show = not h.ride and h.score >= SHOW_MIN
        if show:
            if not h.shown or force or now - h.sent >= 10 or h.rssi - h.sent_rssi >= 6:
                h.shown, h.sent, h.sent_rssi = True, now, h.rssi
                self.send(h.line())
        elif h.shown:
            h.shown = False
            self.send(protocol.gone(h.proto, h.id))

    def _drop(self, key):
        h = self.hits.pop(key, None)
        if h and h.shown:
            self.send(protocol.gone(h.proto, h.id))
        if key != COMBO_KEY:
            self._combo()

    # ---- combinations
    def _combo(self):
        now = self.clock()
        parts = sorted((h for h in self.hits.values() if not h.ride and h.kind() and now - h.last <= COMBO_ACTIVE_S),
                       key=lambda h: h.first)
        best_set, best_score = [], 0
        for i, a in enumerate(parts):                  # the group first heard within COMBO_WINDOW_S of each other
            grp = [b for b in parts[i:] if b.first - a.first <= COMBO_WINDOW_S]
            kinds = {b.kind() for b in grp}
            strong = bool(kinds & {"gear", "radio"})
            score = 85 if len(kinds) >= 3 else 75 if len(kinds) == 2 and strong else 60 if len(kinds) == 2 else 0
            if score > best_score:
                best_set, best_score = grp, score
        cur = self.hits.get(COMBO_KEY)
        if not best_score:
            if cur:
                log.info("combination gone")
                self._drop(COMBO_KEY)
            return
        kinds = sorted({b.kind() for b in best_set})
        name = "+".join(KIND_LABEL[k] for k in kinds)
        rule = ("Likely police vehicle" if best_score >= protocol.ALERT_BEST else "Possible police vehicle") + " (%d signals)" % len(kinds)
        if cur is None:
            cur = self.hits[COMBO_KEY] = Hit(*COMBO_KEY, now=now, odo=self.odo)
            log.info("combination: %s (%d) %s", rule, best_score, name)
        changed = (cur.score, cur.name) != (best_score, name)
        cur.cat, cur.score, cur.best, cur.rule, cur.name, cur.last = "P", best_score, best_score, rule, name, now
        cur.rssi = max(b.rssi for b in best_set)
        self._publish(cur, force=changed)

    # ---- from the Spotter (on the event loop)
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
            try:
                self._update(f[1], f[2], f[3], int(f[4]), int(f[5]), int(f[6]), f[7], f[8])
            except ValueError:
                return
        elif kind == "G":
            self._drop((f[1], f[2]))
        elif kind == "S":
            try:
                self.sp_rates = (int(f[2]), int(f[3]), int(f[4]))
            except ValueError:
                return
            self.send(self.status_line())

    def spotter_gone(self):
        for key in [k for k in self.hits if k[0] in ("b", "w")]:
            self._drop(key)

    # ---- from the SDR
    def sdr_event(self, det, what):
        key = ("r", det.ident())
        if what in ("new", "update"):
            if what == "new":
                log.info("SDR: %s +%d dB", det.b.rule, round(det.peak))
            k, f = protocol.parse(det.line())
            self._update("r", f[2], f[3], int(f[4]), int(f[5]), int(f[6]), f[7], f[8])
        elif what == "gone" and key in self.hits:
            log.info("SDR: %s gone", det.b.rule)
            self._drop(key)

    def tick(self):
        """Every few seconds: drop stale hits, refresh the combination, and a status line when the Spotter is quiet."""
        now = self.clock()
        for key in [k for k, h in self.hits.items() if k != COMBO_KEY and now - h.last > HIT_STALE_S]:
            self._drop(key)
        self._combo()
        if now - self.sp_last >= 30 and now - self.status_t >= 30:
            self.status_t = now
            self.send(self.status_line())
