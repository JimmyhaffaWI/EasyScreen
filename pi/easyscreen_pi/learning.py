"""Local radar-triggered evidence capture, deliberately separate from live alert rules.

Collect the scanner observations actually reported by the Spotter and SDR. A
qualifying radar alert is an encounter, not a positive police label. No export
of individual sightings, routes, timestamps, coordinates, IDs or arbitrary names.
"""
import json
import math
import re
import uuid
from collections import deque

WINDOW = 30
STALE = 5
MAX_RECENT = 8192
MAX_FEATURES = 512
CHECKPOINT = 15
MAX_TIMELINE = 6000      # timed readings per encounter; more marks the encounter limited
HEALTH_STALE = 45        # health is checked every 15 s: anything older says nothing about "now"
MAX_INPUTS = 2000        # changes to what the combination rule saw, per encounter
TRIGGERS = ("Ka", "Laser", "K24.125", "K24.150")
PUBLIC_SDR = {"band14_ul", "ps700", "ps800",
              "local_700_p", "local_700_e", "local_800_p", "local_800_e",
              "local_vhf_p", "local_vhf_e", "local_uhf_p", "local_uhf_e"}


def radar_class(band, ghz, tolerance=5):
    band = band.upper().strip()
    if band.startswith("KA"):
        return "Ka"
    if band == "LASER":
        return "Laser"
    if band == "K" and math.isfinite(ghz):
        mhz = round(ghz * 1000)
        for center, label in ((24125, "K24.125"), (24150, "K24.150")):
            if abs(mhz - center) <= tolerance:
                return label
    return None


def local_keys(keys):
    """Exclude explicit device-ID keys; name patterns remain local only."""
    result = set()
    for key in keys:
        if not isinstance(key, str) or len(key) > 200 or key.startswith("id:"):
            continue
        if key.startswith(("oui:", "woui:", "cid:", "u16:", "bname:", "ssid:", "rule:", "sdr:")):
            result.add(key)
            # A company identifier can recur across different advertised names.
            m = re.fullmatch(r"cid:([0-9a-f]{4})(?::.*)?", key)
            if m:
                result.add("cid:" + m[1])
    return result


def shareable(key):
    """Fail closed. Only technical family IDs and reviewed generic patterns leave the Pi."""
    oui = re.fullmatch(r"(?:oui|woui):([0-9a-f]{2})(?::[0-9a-f]{2}){2}", key)
    # Locally administered/randomized prefixes need not identify a maker.
    return bool((oui and int(oui[1],16)&3==0) or
                re.fullmatch(r"cid:[0-9a-f]{4}", key) or
                re.fullmatch(r"u16:[0-9a-f]{4}(?:,[0-9a-f]{4}){0,3}", key) or
                key == "bname:AXON-#" or
                (key.startswith("sdr:") and key[4:] in PUBLIC_SDR))


SCHEMA = """
CREATE TABLE IF NOT EXISTS auto_encounter (
    id TEXT PRIMARY KEY, started REAL, ended REAL, lat REAL, lon REAL,
    triggers TEXT, complete INTEGER, limited INTEGER,
    ka INTEGER, laser INTEGER, k125 INTEGER, k150 INTEGER
);
CREATE TABLE IF NOT EXISTS auto_feature (
    encounter TEXT, source TEXT, key TEXT, pre REAL, during REAL, after REAL,
    PRIMARY KEY(encounter, source, key)
);
CREATE INDEX IF NOT EXISTS auto_feature_key ON auto_feature(source,key);
CREATE TABLE IF NOT EXISTS auto_timeline (
    encounter TEXT, second INTEGER, source TEXT, key TEXT, value REAL,
    PRIMARY KEY(encounter, second, source, key)
);
CREATE TABLE IF NOT EXISTS auto_health (
    encounter TEXT, second INTEGER, name TEXT, state TEXT,
    PRIMARY KEY(encounter, second, name)
);
CREATE TABLE IF NOT EXISTS auto_inputs (
    encounter TEXT, at REAL, state TEXT, PRIMARY KEY(encounter, at)
);
CREATE TABLE IF NOT EXISTS auto_background (
    source TEXT, key TEXT, windows INTEGER, last_window INTEGER,
    PRIMARY KEY(source,key)
);
CREATE TABLE IF NOT EXISTS auto_review (
    source TEXT, key TEXT, status TEXT, PRIMARY KEY(source,key)
);
"""


class Evidence:
    def __init__(self, db, lock):
        self.db, self.lock = db, lock
        with lock:
            db.executescript(SCHEMA)
            db.commit()

    def save(self, encounter, complete):
        e = encounter
        pos = e["pos"] or (None, None)
        with self.lock, self.db:
            self.db.execute(
                """INSERT INTO auto_encounter VALUES (?,?,?,?,?,?,?,?,?,?,?,?)
                   ON CONFLICT(id) DO UPDATE SET ended=excluded.ended,triggers=excluded.triggers,
                   complete=excluded.complete,limited=excluded.limited,ka=excluded.ka,laser=excluded.laser,
                   k125=excluded.k125,k150=excluded.k150""",
                (e["id"], e["start"], e["last"], *pos, json.dumps(e["triggers"]), int(complete),
                 int(e["limited"]), *(int(k in e["triggers"]) for k in TRIGGERS)))
            self.db.executemany(
                """INSERT INTO auto_feature VALUES (?,?,?,?,?,?)
                   ON CONFLICT(encounter,source,key) DO UPDATE SET pre=excluded.pre,during=excluded.during,after=excluded.after""",
                [(e["id"], source, key, *peaks) for (source, key), peaks in e["features"].items()])
            # Only what changed since the last checkpoint. These two tables stay on the drive: no report reads them.
            self.db.executemany("INSERT OR REPLACE INTO auto_timeline VALUES (?,?,?,?,?)",
                                [(e["id"], *k, e["timeline"][k]) for k in e["dirty"]])
            self.db.executemany("INSERT OR REPLACE INTO auto_health VALUES (?,?,?,?)",
                                [(e["id"], *k, state) for k, state in e["health"].items()])
            self.db.executemany("INSERT OR REPLACE INTO auto_inputs VALUES (?,?,?)",
                                [(e["id"], at, state) for at, state in e["inputs"]])
        e["dirty"].clear()
        e["inputs"].clear()

    def background(self, groups):
        if not groups:
            return
        with self.lock, self.db:
            self.db.executemany(
                """INSERT INTO auto_background VALUES (?,?,1,?)
                   ON CONFLICT(source,key) DO UPDATE SET windows=windows+1,last_window=excluded.last_window
                   WHERE excluded.last_window>auto_background.last_window""",
                sorted(groups, key=lambda x: x[2]))

    def review(self, source, key, status):
        if status not in ("candidate", "approved", "rejected") or source not in ("b", "w", "r"):
            raise ValueError("Invalid review")
        with self.lock, self.db:
            if not self.db.execute("SELECT 1 FROM auto_feature WHERE source=? AND key=? LIMIT 1", (source,key)).fetchone():
                raise ValueError("Unknown signature")
            self.db.execute("INSERT INTO auto_review VALUES (?,?,?) ON CONFLICT(source,key) DO UPDATE SET status=excluded.status",
                            (source,key,status))

    def clear(self):
        with self.lock, self.db:
            for table in ("auto_inputs","auto_timeline","auto_health","auto_feature","auto_encounter","auto_background","auto_review"):
                self.db.execute("DELETE FROM "+table)

    def report(self, public=False):
        # Public counts include completed encounters only; never select/serialize encounter rows for export.
        with self.lock:
            counts = self.db.execute("SELECT COUNT(*),COALESCE(SUM(complete),0) FROM auto_encounter").fetchone()
            rows = self.db.execute("""
                SELECT f.source,f.key,COUNT(*),SUM(e.ka),SUM(e.laser),SUM(e.k125),SUM(e.k150),
                    SUM(instr(e.triggers, '"Manual"') > 0),
                    MAX(f.pre),MAX(f.during),MAX(f.after),AVG(f.pre),AVG(f.during),AVG(f.after),COALESCE(b.windows,0),COALESCE(l.pos+l.gpos/2,0),
                    COALESCE(l.neg+l.gneg/2,0),COALESCE(r.status,'candidate')
                FROM auto_feature f JOIN auto_encounter e ON e.id=f.encounter
                LEFT JOIN auto_background b ON b.source=f.source AND b.key=f.key
                LEFT JOIN learn l ON l.key=f.key
                LEFT JOIN auto_review r ON r.source=f.source AND r.key=f.key
                WHERE e.complete=1
                GROUP BY f.source,f.key ORDER BY COUNT(*) DESC,f.source,f.key
            """).fetchall()
            recent = [] if public else self.db.execute(
                "SELECT started,ended,triggers,complete,limited,"
                "(SELECT COUNT(*) FROM auto_timeline t WHERE t.encounter=auto_encounter.id) "
                "FROM auto_encounter ORDER BY started DESC LIMIT 30").fetchall()
        result = []
        for source,key,n,ka,laser,k125,k150,manual,pre,during,after,avgpre,avgduring,avgafter,bg,pos,neg,status in rows:
            if public and (not shareable(key) or n < 2):
                continue
            row = {"source":source,"signature":key,"encounters":n,"ka":ka,"laser":laser,
                   "k125":k125,"k150":k150,"manual_encounters":manual,"background_windows":bg,"manual_positive":pos,"manual_negative":neg,
                   "review":status}
            if not public:
                row.update(pre=pre,during=during,after=after)
            else:
                row["mean_phase_peaks"] = [round(x,1) if x is not None else None for x in (avgpre,avgduring,avgafter)]
            result.append(row)
            if len(result) >= (1000 if public else 300):
                break
        if public:
            return {"kind":"easyscreen-radar-learning","format":1,"completed_encounters":counts[1],"patterns":result}
        return {"completed_encounters":counts[1],"partial_encounters":counts[0]-counts[1],"patterns":result,
                "recent":[{"started":t,"ended":end,"triggers":json.loads(tr),"complete":bool(c),"limited":bool(l),"readings":n}
                          for t,end,tr,c,l,n in recent]}


class Capture:
    def __init__(self, evidence, enabled=True, threshold=5, tolerance=5):
        self.evidence, self.enabled = evidence, enabled
        self.threshold, self.tolerance = threshold, tolerance
        self.recent = deque(maxlen=MAX_RECENT)
        self.enc = None
        self.active = False
        self.last_frame = None
        self.last_save = 0
        self.background_pending = set()
        self.radar_recent = deque()       # (time, class, strength) for the pre-window
        self.health_recent = deque()      # (time, {input: state}) from the periodic input check
        self.inputs_recent = deque()      # (time, JSON) each time the combination rule's inputs changed

    def _timed(self, t, source, key, value):
        """One reading per signal per second (the strongest), at its offset from the encounter's start."""
        k = (math.floor(t - self.enc["start"]), source, key)
        line = self.enc["timeline"]
        if k not in line and len(line) >= MAX_TIMELINE:
            self.enc["limited"] = True
            return
        if k not in line or value > line[k]:
            line[k] = value
            self.enc["dirty"].add(k)

    def _timed_health(self, t, states):
        second = math.floor(t - self.enc["start"])
        for name, state in states.items():
            self.enc["health"][(second, name)] = state

    def _timed_input(self, at, state):
        if self.enc["input_count"] >= MAX_INPUTS:
            self.enc["limited"] = True
            return
        self.enc["input_count"] += 1
        self.enc["inputs"].append((at, state))

    def inputs(self, state, now):
        """What the combination rule was looking at, kept only when it changes. Stays on the drive."""
        if not self.enabled:
            return
        state = json.dumps(state, separators=(",", ":"), sort_keys=True)
        if self.inputs_recent and self.inputs_recent[-1][1] == state:
            return
        self.inputs_recent.append((now, state))
        # keep one entry older than the pre-window: it is what was true when the window began
        while len(self.inputs_recent) > 1 and self.inputs_recent[1][0] <= now-WINDOW or len(self.inputs_recent) > MAX_INPUTS:
            self.inputs_recent.popleft()
        if self.enc is not None:
            self._timed_input(now, state)

    def health(self, items, now):
        """health.check()'s list, plus whether radar detector frames are arriving. No reading means unknown."""
        if not self.enabled:
            return
        states = {i["name"]: i["state"] for i in items}
        states["Detector feed"] = "ok" if self.last_frame is not None and now-self.last_frame <= STALE else "down"
        self.health_recent.append((now, states))
        while self.health_recent[0][0] < now-WINDOW-HEALTH_STALE:
            self.health_recent.popleft()
        if self.enc is not None:
            self._timed_health(now, states)

    def _begin(self, now, pos):
        self.enc = {"id":uuid.uuid4().hex,"start":now,"last":now,"pos":pos,"triggers":{},
                    "features":{},"limited":len(self.recent)==MAX_RECENT,
                    "timeline":{},"dirty":set(),"health":{},
                    "inputs":[],"input_count":0}
        self.last_save = now-CHECKPOINT
        for item in self.recent:
            self._add(item[1],item[2],item[3],0)
            self._timed(item[0],item[1],item[2],item[3])
            item[4] = True
        for t,label,strength in self.radar_recent:
            if now-t <= WINDOW:
                self._timed(t,"d",label,strength)
        for i, (t, state) in enumerate(self.inputs_recent):
            if t >= now-WINDOW or i+1 == len(self.inputs_recent) or self.inputs_recent[i+1][0] > now-WINDOW:
                self._timed_input(t, state)
        # The last reading before the start, so a short encounter still says what was working.
        before = [h for h in self.health_recent if now-h[0] <= HEALTH_STALE]
        if before:
            self._timed_health(*before[-1])

    def _age(self, now):
        # Delay background classification until the observation can no longer be in an encounter's pre-window.
        while self.recent and self.recent[0][0] < now-WINDOW:
            t,source,key,value,captured,eligible = self.recent.popleft()
            if eligible and not captured:
                self.background_pending.add((source,key,int(t//WINDOW)))

    def _add(self, source, key, value, phase):
        features = self.enc["features"]
        k = (source,key)
        if k not in features:
            if len(features)>=MAX_FEATURES:
                self.enc["limited"] = True
                return
            features[k] = [None,None,None]
        old = features[k][phase]
        features[k][phase] = value if old is None else max(old,value)

    def observe(self, source, keys, value, now):
        if not self.enabled or source not in ("b","w","r"):
            return
        self._advance(now)
        self._age(now)
        eligible = self.last_frame is not None and now-self.last_frame<=STALE and self.enc is None
        try:
            value = float(value)
            if not math.isfinite(value):
                return
        except (TypeError,ValueError):
            return
        for key in local_keys(keys):
            if self.enc is not None:
                self._add(source,key,value,1 if self.active else 2)
                self._timed(now,source,key,value)
                if len(self.recent)==MAX_RECENT:
                    self.enc["limited"]=True
            self.recent.append([now,source,key,value,self.enc is not None,eligible])

    def manual(self, now, pos=None):
        """Confirmed observation: capture real sensor data, never invent a radar alert."""
        if not self.enabled:
            return
        self._advance(now)
        self._age(now)
        if self.enc is None:
            self._begin(now,pos)
        self.enc["triggers"]["Manual"] = {"confirmed": True}
        self.enc["last"] = now
        self.evidence.save(self.enc, False)

    def frame(self, alerts, now, pos=None):
        if not self.enabled:
            return
        self._advance(now)
        self._age(now)
        self.last_frame = now
        classified = [(radar_class(b,f,self.tolerance),f,s,d) for b,f,s,d in alerts]
        strong = [(k,f,s,d) for k,f,s,d in classified if k and s>=self.threshold]
        if self.enc is None and strong:
            self._begin(now,pos)
        while self.radar_recent and self.radar_recent[0][0] < now-WINDOW:
            self.radar_recent.popleft()
        for k,f,strength,d in classified:
            if k:
                if len(self.radar_recent) < MAX_RECENT:
                    self.radar_recent.append((now,k,strength))
                if self.enc is not None:
                    self._timed(now,"d",k,strength)
        if self.enc is None:
            return
        for k,f,s,d in strong:
            old = self.enc["triggers"].get(k)
            if old is None or s>old["peak"]:
                self.enc["triggers"][k] = {"peak":s,"mhz":round(f*1000) if f>0 else None,"direction":d}
        # Once qualified, continue through the weakening alert until that radar class clears.
        self.active = any(k in self.enc["triggers"] for k,_,_,_ in classified if k)
        if self.active:
            self.enc["last"] = now

    def _advance(self, now):
        if self.enc is not None:
            if self.last_frame is not None and now-self.last_frame>STALE:
                self.active = False
            if not self.active and now-self.enc["last"]>WINDOW:
                self.evidence.save(self.enc, True)
                self.enc = None

    def tick(self, now):
        if not self.enabled:
            return
        self._advance(now)
        self._age(now)
        if self.enc is not None and now-self.last_save>=CHECKPOINT:
            self.evidence.save(self.enc, False)
            self.last_save = now
        if self.background_pending:
            self.evidence.background(self.background_pending)
            self.background_pending.clear()
