"""The Pi box's decisions, and what it tells the display. The display only shows what comes from here.

In: the Spotter's lines (USB), the SDR's band events, the display's notifications ("V" speed, "A" your detector's
alerts), the GPS, your marks (phone page).
Out: protocol lines for the display (hello, hits, gone, status, network); every decision also goes to the drive log
(eventlog.py) for the map.

Decisions:
  - Rides along: a hit heard without a break for RIDE_M of driving, at an in-car signal, is in our own car. It's never
    shown again (remembered across drives). Alerts never ride.
  - Learned: a device matching a feature you approved as police gear (Learn tab) becomes a hit (score 65, counts as
    police gear); one you (or two "not police" marks) set to ignore is never shown and never counts.
  - Police stations (OpenStreetMap, with a GPS fix): a hit first heard within 200 m of one is shown but never alerts
    and doesn't count in combinations (squads parked at the station).
  - Combinations: different kinds of evidence first heard within the rule's window (rules.py) of each other become one "police
    vehicle" hit: a fleet router, police Bluetooth / Wi-Fi gear, a Band 14 burst, a public-safety radio keying up, and
    your detector's own alerts (Ka or laser counts like police gear; K is weaker). Two kinds with police gear, a
    police radio or a Ka / laser alert among them: an alert (75). Three or more: 85. +5 while getting stronger fast
    (approaching).
  - Only hits scoring SHOW_MIN or more go to the display (weaker ones still count towards combinations).
"""
import json, logging, math, os, time
from collections import deque

from . import SHORT, VERSION, protocol
from .eventlog import features
from .rules import combine

log = logging.getLogger("hub")
SPOTTER_STALE_S = 75
HIT_STALE_S = 90
RIDE_M = 3000.0
RIDE_GAP_S = 30
RIDE_RSSI = -62
RIDE_RSSI_SDR = -75
RIDE_MAX = 16
COMBO_ACTIVE_S = 20
SHOW_MIN = 50
LEARNED_SCORE = 65
STATION_M = 200
APPROACH_DB = 6               # stronger by this much within APPROACH_S: approaching
APPROACH_S = 20
COMBO_KEY = ("r", "combo")
KIND_LABEL = {"router": "router", "gear": "gear", "lte": "B14", "radio": "radio", "psradio": "PS radio",   # display: 24 chars
              "radarS": "Ka/laser", "radarW": "K"}
# A combination's tag on the display ("Radio + gear", "Router + Ka"): its two most telling parts, in this order
TAG_ORDER = ["radio", "gear", "router", "psradio", "lte", "radarS", "radarW"]
TAG_FIRST = {"radio": "Radio", "gear": "Gear", "router": "Router", "psradio": "PS radio", "lte": "B14", "radarS": "Ka", "radarW": "K"}
TAG_NEXT = {"radio": "radio", "gear": "gear", "router": "router", "psradio": "PS", "lte": "B14", "radarS": "Ka", "radarW": "K"}


def combo_tag(kinds):
    ks = [k for k in TAG_ORDER if k in kinds][:2]
    if not ks:
        return "Police"
    return TAG_FIRST[ks[0]] + (" + " + TAG_NEXT[ks[1]] if len(ks) > 1 else "")


class Hit:
    __slots__ = ("proto", "id", "cat", "score", "best", "rssi", "rule", "name", "first", "last", "run_odo", "rssi_avg",
                 "ride", "shown", "sent", "sent_rssi", "ignored", "station", "hist", "logged", "tag", "keys", "locked")

    def __init__(self, proto, ident, now, odo):
        self.proto, self.id = proto, ident
        self.cat, self.score, self.best, self.rssi, self.rule, self.name = "-", 0, 0, -127, "", ""
        self.first = self.last = now
        self.run_odo, self.rssi_avg = odo, None
        self.ride = self.shown = self.ignored = self.logged = False
        self.station = None
        self.sent, self.sent_rssi = 0.0, -127
        self.hist = deque(maxlen=40)                   # (time, rssi, odometer)
        self.tag = ""                                  # the display's short name (protocol.tag_for / combo_tag)
        self.keys = []                                 # its learning feature keys (eventlog.features), for a lock-out
        self.locked = False                            # locked out on the display: not shown again this drive

    def line(self):
        best = min(self.best, protocol.ALERT_BEST - 1) if self.station else self.best    # at a police station: no alert
        tag = self.tag or protocol.tag_for(self.cat, self.rule, self.name)
        return protocol.hit(self.proto, self.id, self.cat, self.score, best, self.rssi, self.rule, self.name, tag)

    def kind(self):
        """What this hit is evidence of, for combinations (None: doesn't count)."""
        if self.ignored or self.station:
            return None
        if self.proto in ("b", "w"):
            return {"F": "router", "P": "gear"}.get(self.cat)
        if self.proto == "r" and self.id != COMBO_KEY[1]:
            return {"L": "lte", "P": "radio", "E": "psradio"}.get(self.cat)
        return None

    def approaching(self, now):
        old = [r for t, r, _o in self.hist if now - APPROACH_S <= t <= now - 3]
        return bool(old) and self.rssi - min(old) >= APPROACH_DB

    def passed(self, odo):
        """Heard over 250 m of our driving, strongest somewhere in the middle and well down since: we drove past it
        (often a parked car)."""
        if len(self.hist) < 3 or odo - self.hist[0][2] < 250:
            return False
        peak = max(self.hist, key=lambda h: h[1])
        return peak[1] - self.rssi >= 8 and peak[2] > self.hist[0][2] + 50


class DetPart:
    """One of your detector's alerts, as a part of a combination."""
    __slots__ = ("band", "ghz", "strength", "dir", "first", "last", "ride")

    def __init__(self, band, ghz, strength, d, now):
        self.band, self.ghz, self.strength, self.dir, self.first, self.last, self.ride = band, ghz, strength, d, now, now, False

    @property
    def rssi(self):
        return -95 + 5 * self.strength

    def kind(self):
        b = self.band.upper()
        if b.startswith("KA") or b == "LASER":
            return "radarS"
        if b.startswith("K") or b == "X":
            return "radarW"
        return None                                    # MRCD / MRCT / RT: fixed photo radar, not a car

    def approaching(self, now):
        return False


class Hub:
    def __init__(self, label="", send=None, clock=time.time, ride_path=None):
        self.label = label
        self.send = send or (lambda line: None)
        self.clock = clock
        self.t0 = clock()
        self.sp = {"fw": "", "label": "Spotter", "pos": "roof", "schema": "0"}
        self.sp5, self.sp5_last, self.keys5 = "", 0.0, set()     # the optional 5 GHz Spotter
        self.sp_last = 0.0
        self.sp_rates = (0, 0, 0)
        self.hits = {}                                 # (proto, id) -> Hit
        self.locked_keys = set()                       # devices locked out on the display
        self.det = {}                                  # (band, GHz) -> DetPart: your detector's alerts right now
        self.odo = 0.0
        self.speed_t = None
        self.gps_speed_t = -1e9
        self.ride_path = ride_path
        self.persist = None
        self.ride_ids = self._ride_load()
        self.status_t = clock()
        self.net = ("", "")
        self.update_line = ""                          # the power-up update offer / progress (autoupdate.py)
        self.on_update = lambda answer: None
        self.events = None                             # EventLog (drive log + learning), when there's a USB drive
        self.position = lambda: None                   # () -> (lat, lon) with a GPS fix, else None
        self.noted, self.fresh = {}, True              # unmatched devices: last logged, and whether to log this one
        self.places = []                               # police stations / plate readers (maps.fetch_places)
        self.descs = {}                                # feature key -> description, for marks
        self.manual_last = -1e9
        self.manual_id = ""
        self.manual_result = "ERR"
        self.display_mph = None
        self.display_heading = None
        self.combo_score_logged = 0
        self.health_down = []                          # inputs that are down (health.py), sent to the display as a W line
        self.community = {}                            # feature key -> description: police gear learned by many boxes

    # ---- hello / status / snapshot
    def hello_line(self):
        fw = "pi%s/%s" % (SHORT, self.sp["fw"]) if self.sp["fw"] else "pi%s" % SHORT
        return protocol.hello(fw, self.label or self.sp["label"], self.sp["pos"], self.sp["schema"])

    def status_line(self):
        fresh = self.clock() - self.sp_last < SPOTTER_STALE_S
        ble, wifi, _ = self.sp_rates if fresh else (0, 0, 0)
        return protocol.status(int(self.clock() - self.t0), ble, wifi, sum(1 for h in self.hits.values() if h.shown))

    def snapshot(self):
        return ([self.hello_line(), "Z|snapshot"] + [h.line() for h in self.hits.values() if h.shown] + [self.status_line()] +
                ([protocol.net(*self.net)] if any(self.net) else []) + [protocol.health(self.health_down)] +
                ([self.update_line] if self.update_line else []))

    def record_health(self, items):
        """Kept with automatic encounters, so a silent input isn't later read as "nothing there"."""
        if self.events:
            self.events.auto_health(items, self.clock())

    def set_health(self, down):
        """The names of the inputs that are down (health.check); the display hears about each change."""
        down = list(down)
        if down != self.health_down:
            if down:
                log.warning("not working: %s", ", ".join(down))
            elif self.health_down:
                log.info("every input is working again")
            self.health_down = down
            self.send(protocol.health(down))

    def set_update(self, state, text):
        line = protocol.update(state, text)
        if line == self.update_line:
            return
        self.update_line = line if state else ""
        self.send(line)

    def set_net(self, ip, ssid):
        if (ip, ssid) != self.net:
            self.net = (ip, ssid)
            self.send(protocol.net(ip, ssid))

    def _log(self, *a, **kw):
        if self.events:
            try:
                self.events.add(*a, pos=self.position(), **kw)
            except Exception as e:
                log.debug("log: %s", e)

    # ---- motion
    def speed(self, mps, source="display"):
        now = self.clock()
        if source == "gps":
            self.gps_speed_t = now
        elif now - self.gps_speed_t < 3:
            return
        if self.speed_t is not None and mps is not None and mps >= 0:
            self.odo += mps * min(2.0, max(0.0, now - self.speed_t))
        self.speed_t = now if mps is not None and mps >= 0 else None

    def display_notify(self, text):
        """The display's lines: "V|<mph>|<heading>" and "A|<n>|<band>,<GHz>,<strength>,<dir>;...", once a second."""
        for line in text.splitlines():
            f = line.strip().split("|")
            if len(f) >= 2 and f[0] == "V":
                try:
                    mph = int(f[1])
                except ValueError:
                    continue
                self.display_mph = mph if 0 <= mph < 300 else None
                self.display_heading = f[2] if len(f)>2 and f[2] in ("N","NE","E","SE","S","SW","W","NW") else None
                self.speed(mph * 0.44704 if mph >= 0 else None)
            elif len(f) >= 2 and f[0] == "A":
                self._det_alerts(f[2] if len(f) > 2 else "")
            elif len(f) >= 4 and f[0] == "M" and f[1] == "N":
                self.lockout(f[2], f[3])
            elif len(f) == 3 and f[0] == "M" and f[1] == "U" and f[2] in ("now", "later"):
                self.on_update(f[2])
            elif len(f)==3 and f[0]=="M" and f[1]=="P":
                self.manual_observation(f[2])

    def manual_observation(self, ident):
        if len(ident)!=8 or any(c not in "0123456789abcdef" for c in ident):
            return
        now = self.clock()
        if ident==self.manual_id and now-self.manual_last<30:
            self.send("Q|%s|%s" % (ident,self.manual_result))
            return
        if now-self.manual_last<10:
            self.send("Q|%s|ERR" % ident)
            return
        self.manual_last, self.manual_id, self.manual_result = now, ident, "ERR"
        if self.events:
            try:
                pos = self.position()
                self.events.mark(True,pos,t=now,descs=self.descs,info={
                    "origin":"display", "speed_mph":self.display_mph, "heading":self.display_heading,
                    "radar":[{"band":a.band,"ghz":a.ghz,"strength":a.strength,"direction":a.dir}
                             for a in self.det.values() if now-a.last<=3]})
                self.events.manual_capture(now,pos)
                self.manual_result="OK"
            except Exception:
                log.exception("Display observation could not be saved")
        self.send("Q|%s|%s" % (ident,self.manual_result))

    def lockout(self, proto, ident):
        """LOCK OUT on a Pi alert on the display: hide it for this drive and count it as "not police" (its own
        features only; an id: key auto-ignores after two such marks, see eventlog)."""
        h = self.hits.get((proto, ident))
        if h is None:
            return 0
        h.locked = True
        if (proto, ident) != COMBO_KEY:
            self.locked_keys.add((proto, ident))     # still locked when it times out and is heard again
        self._publish(h)
        n = 0
        if self.events and h.keys:
            try:
                n = len(self.events.mark_keys(False, h.keys, self.position(), descs=self.descs))
            except Exception as e:                   # hidden all the same; the rest of the display's lines still count
                log.warning("lock-out not saved: %s", e)
        self._log("lockout", h.cat, key="%s %s" % (proto, ident), label=h.rule, score=h.best, rssi=h.rssi, info={"keys": n})
        log.info("locked out on the display: %s %s (%s), %d features marked not police", proto, ident, h.rule, n)
        return n

    # ---- your detector's alerts
    def _det_alerts(self, body):
        now = self.clock()
        seen = set()
        current_alerts = []
        for part in filter(None, body.split(";")):
            p = part.split(",")
            if len(p) < 4:
                continue
            try:
                band, ghz, strength, d = p[0].replace("_", " "), float(p[1]), int(p[2]), p[3][:1]
            except ValueError:
                continue
            if not math.isfinite(ghz) or not 0 <= ghz <= 100 or not 0 <= strength <= 8:
                continue
            current_alerts.append((band, ghz, strength, d))
            key = (band, round(ghz, 2))
            seen.add(key)
            a = self.det.get(key)
            if a is None:
                a = self.det[key] = DetPart(band, ghz, strength, d, now)
                self._log("det", band, key="%s %.3f" % (band, ghz), label="%s %s" % (band, ("%.3f GHz" % ghz) if ghz else ""),
                          score=strength, info={"dir": d})
            a.strength, a.dir, a.last = max(a.strength, strength), d, now
        if self.events:
            self.events.auto_frame(current_alerts, now, self.position())
        for key in [k for k in self.det if k not in seen and now - self.det[k].last > 3]:
            del self.det[key]
        self._combo()

    # ---- the ride-along memory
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

    # ---- your marks (phone page)
    def mark(self, police, basis=None):
        """basis: "seen", "believed" (tapped without seeing), or None when not said."""
        if not self.events:
            raise ValueError("marks need the USB drive (the drive log lives there)")
        info = {"basis": basis} if basis in ("seen", "believed") else None
        keys = self.events.mark(police, self.position(), descs=self.descs, info=info)
        return len(keys)

    # ---- a hit came in (Spotter or SDR): update, decide, tell the display
    def _update(self, proto, ident, cat, score, best, rssi, rule, name, ignored=False, keys=None):
        now = self.clock()
        key = (proto, ident)
        h = self.hits.get(key)
        if h is None:
            h = self.hits[key] = Hit(proto, ident, now, self.odo)
            h.ride = ident in self.ride_ids
            h.locked = key in self.locked_keys
            pos = self.position()
            if pos and self.places:
                from .maps import near_police
                st = near_police(self.places, pos[0], pos[1], STATION_M)
                h.station = st["name"] if st else None
        elif now - h.last > RIDE_GAP_S:
            h.run_odo, h.rssi_avg, h.logged = self.odo, None, False      # a new run
            h.hist.clear()
        h.cat, h.score, h.best, h.rssi, h.rule, h.name, h.last = cat, score, best, rssi, rule, name, now
        h.ignored = ignored
        if keys:
            h.keys = list(keys)
        h.hist.append((now, rssi, self.odo))
        h.rssi_avg = rssi if h.rssi_avg is None else (3 * h.rssi_avg + rssi) / 4
        if h.best >= protocol.ALERT_BEST and not h.ignored:
            h.ride = False
        elif not h.ride and self.odo - h.run_odo >= RIDE_M and h.rssi_avg >= (RIDE_RSSI_SDR if proto == "r" else RIDE_RSSI):
            h.ride = True
            self._ride_add(ident)
            log.info("rides along with us, hidden from now on: %s %s (%s)", proto, ident, rule)
        self._publish(h)
        self._combo()

    def _publish(self, h, force=False):
        now = self.clock()
        show = not h.ride and not h.ignored and not h.locked and h.score >= SHOW_MIN
        if show:
            if not h.shown or force or now - h.sent >= 10 or h.rssi - h.sent_rssi >= 6:
                h.shown, h.sent, h.sent_rssi = True, now, h.rssi
                self.send(h.line())
            if not h.logged and h.id != COMBO_KEY[1]:
                h.logged = True
                self._log("hit", h.cat, key="%s %s" % (h.proto, h.id), label=h.rule, score=h.best, rssi=h.rssi,
                          info={"name": h.name, "station": h.station, "v": VERSION})
        elif h.shown:
            h.shown = False
            self.send(protocol.gone(h.proto, h.id))

    def _drop(self, key):
        self.keys5.discard(key)
        h = self.hits.pop(key, None)
        if h and h.shown:
            self.send(protocol.gone(h.proto, h.id))
        if key != COMBO_KEY:
            self._combo()

    # ---- combinations
    def _combo(self):
        now = self.clock()
        parts = [h for h in self.hits.values() if not h.ride and h.kind() and now - h.last <= COMBO_ACTIVE_S]
        parts += [a for a in self.det.values() if a.kind() and now - a.last <= COMBO_ACTIVE_S]
        sightings = [(p.first, p.kind(), p.approaching(now), p) for p in parts]
        best_score, best_set = combine(sightings)
        if self.events:
            cur = self.hits.get(COMBO_KEY)
            self.events.auto_inputs({
                "parts": sorted([round(f, 1), k, int(a)] for f, k, a, _ in sightings),
                # a single device that alerts by itself: replay keeps it whatever the combination rule says
                "direct": int(any(k != COMBO_KEY and h.shown and not h.station and h.best >= protocol.ALERT_BEST
                                  for k, h in self.hits.items())),
                "muted": int(bool(cur and cur.locked))}, now)
        cur = self.hits.get(COMBO_KEY)
        if not best_score:
            if cur:
                log.info("combination gone")
                self._drop(COMBO_KEY)
                self.combo_score_logged = 0
            return
        appr = any(b.approaching(now) for b in best_set)
        kinds = sorted({b.kind() for b in best_set})
        name = "+".join(KIND_LABEL[k] for k in kinds)
        rule = ("Likely police vehicle" if best_score >= protocol.ALERT_BEST else "Possible police vehicle") + (" approaching" if appr else "")
        if cur is None:
            cur = self.hits[COMBO_KEY] = Hit(*COMBO_KEY, now=now, odo=self.odo)
            log.info("combination: %s (%d) %s", rule, best_score, name)
        changed = (cur.score, cur.name) != (best_score, name)
        cur.cat, cur.score, cur.best, cur.rule, cur.name, cur.last = "P", best_score, best_score, rule, name, now
        cur.tag = combo_tag(kinds)
        cur.keys = sorted({k for b in best_set for k in getattr(b, "keys", ())})
        cur.rssi = max(b.rssi for b in best_set)
        self._publish(cur, force=changed)
        if best_score > self.combo_score_logged:
            self.combo_score_logged = best_score
            self._log("combo", "P", key="combo", label=rule, score=best_score, rssi=cur.rssi, info={"parts": name, "v": VERSION})

    # ---- from the Spotter (on the event loop)
    def load_community(self, path):
        """The community list (pi/community/learned.json, from tools/merge_learned.py): patterns that several boxes'
        owners marked as police gear. They count like gear you approved yourself, unless you ignore them (Learn tab)."""
        try:
            with open(path) as f:
                d = json.load(f)
            self.community = {r["key"]: r.get("desc", r["key"]) for r in d.get("rules", [])
                              if isinstance(r, dict) and isinstance(r.get("key"), str) and not r["key"].startswith("id:")}
        except (OSError, ValueError, TypeError, KeyError, AttributeError):
            self.community = {}
        if self.community:
            log.info("community list: %d police gear patterns", len(self.community))
        return len(self.community)

    def _minute(self, proto, addr, rule):
        """True unless this unmatched device was already noted in the last minute (Spotter 0.3.4 repeats every 5 s)."""
        if rule is not None:
            return True
        now = self.clock()
        if now - self.noted.get((proto, addr), -1e9) < 55:
            self.fresh = False
            return False
        if len(self.noted) > 2000:
            self.noted = {k: t for k, t in self.noted.items() if now - t < 55}
        self.noted[(proto, addr)] = now
        self.fresh = True
        return True

    def _features(self, proto, addr, pub, cid, u16, name, rule=None, rssi=None):
        fs = features(proto, addr, pub, cid, u16, name) + ([("rule:" + rule, "rule \"%s\"" % rule)] if rule else [])
        for k, d in fs:
            self.descs[k] = d
        if len(self.descs) > 5000:
            self.descs = dict(list(self.descs.items())[-2000:])
        keys = [k for k, _ in fs]
        st = None
        if self.events:
            # strength is kept for every report (for marks); the automatic capture and the log take one a minute
            self.events.seen(keys, self.clock(), source=proto, value=rssi, observe=self._minute(proto, addr, rule))
            st = self.events.status_of(keys)
        if st is None and self.community:              # your own choices first; then the community list
            for k in keys:
                if k in self.community:
                    self.descs.setdefault(k, self.community[k])
                    st = "community:" + k
                    break
        return fs, st

    def spotter_line(self, line, five=False):
        """five: from the second Spotter (5 GHz). It adds hits; the hello, rates and liveness stay the main one's."""
        kind, f = protocol.parse(line)
        if kind is None:
            return
        if five:
            if kind == "I":
                if f[1] != self.sp5:
                    self.sp5 = f[1]
                    log.info("5 GHz Spotter %s (%s, %s)", f[1], f[2], f[3])
                return
            if kind == "S":
                self.sp5_last = self.clock()
                return
        else:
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
                score, best, rssi = int(f[4]), int(f[5]), int(f[6])
            except ValueError:
                return
            fs, st = self._features(f[1], f[2], f[1] == "w", "-", "-", f[8], rule=f[7], rssi=rssi)
            cat, rule = f[3], f[7]
            if st and st != "ignore" and self.events and self.events.alerts(st):   # a listed device matching what you learned
                cat, rule = "P", ("Learned: " + dict(fs).get(st, st))[:40]
                score, best = max(score, protocol.ALERT_BEST), max(best, protocol.ALERT_BEST)
            self._update(f[1], f[2], cat, score, best, rssi, rule, f[8], ignored=st == "ignore", keys=[k for k, _ in fs])
        elif kind == "U":
            try:
                rssi = int(f[3])
            except ValueError:
                return
            fs, st = self._features(f[1], f[2], f[4] == "1", f[5], f[6], f[7], rssi=rssi)
            if st and st != "ignore":                  # a feature you approved as police gear, or the community list's
                community = st.startswith("community:")
                key = st.split(":", 1)[1] if community else st
                desc = dict(fs).get(key, key)
                score = protocol.ALERT_BEST if not community and self.events.alerts(key) else LEARNED_SCORE
                self._update(f[1], f[2], "P", score, score, rssi, (("Community: " if community else "Learned: ") + desc)[:40],
                             f[7], keys=[k for k, _ in fs])
            elif self.events and self.fresh:
                self.events.add("unk", f[1], key=f[2], label=f[7], rssi=rssi, info={"cid": f[5], "u16": f[6], "pub": f[4]},
                                pos=self.position())
        elif kind == "G":
            self._drop((f[1], f[2]))
        elif kind == "S":
            try:
                self.sp_rates = (int(f[2]), int(f[3]), int(f[4]))
            except ValueError:
                return
            self.send(self.status_line())
        if five and kind in ("H", "U") and (f[1], f[2]) in self.hits:
            self.keys5.add((f[1], f[2]))               # goes when the 5 GHz Spotter does

    def spotter_gone(self, five=False):
        if five:
            self.sp5_last = 0.0
        else:
            self.sp_last = 0.0
        for key in [k for k in self.hits if k[0] in ("b", "w") and (k in self.keys5) == five]:
            self._drop(key)

    # ---- from the SDR
    def sdr_event(self, det, what):
        key = ("r", det.ident())
        if what in ("new", "update"):
            if what == "new":
                log.info("SDR: %s +%d dB", det.b.rule, round(det.peak))
            k, f = protocol.parse(det.line())
            if self.events:
                self.events.seen(["sdr:" + det.b.name], self.clock(), source="r", value=det.peak)
                self.descs["sdr:" + det.b.name] = det.b.rule
            self._update("r", f[2], f[3], int(f[4]), int(f[5]), int(f[6]), f[7], f[8], keys=["sdr:" + det.b.name])
        elif what == "gone" and key in self.hits:
            log.info("SDR: %s gone", det.b.rule)
            self._drop(key)

    def tick(self):
        now = self.clock()
        if self.events:
            self.events.auto_tick(now)
            try:
                self.events.mark_tick(now)
            except Exception:
                log.exception("Mark follow-up could not be saved")
        for key in [k for k, h in self.hits.items() if k != COMBO_KEY and now - h.last > HIT_STALE_S]:
            self._drop(key)
        for key in [k for k, a in self.det.items() if now - a.last > 5]:
            del self.det[key]
        self._combo()
        if now - self.sp_last >= 30 and now - self.status_t >= 30:
            self.status_t = now
            self.send(self.status_line())
