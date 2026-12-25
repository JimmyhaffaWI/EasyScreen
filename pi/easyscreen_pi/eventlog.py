"""The drive log (SQLite on the USB flash drive) and what the Pi learns from your marks.

events: everything worth putting on the map, with time and (with a GPS puck) place:
    det    a radar / laser alert from your detector (via the display)
    hit    a hit the Pi showed on the display (Spotter, SDR, learned)
    combo  a "police vehicle" combination
    mark   your mark: police / not police
    unk    a strong device that matched no rule (for learning)
learn: features of devices (maker, Bluetooth company + name pattern, Wi-Fi name pattern, a device's own address) with how
often they were around when you marked police (pos) or not police (neg). The phone page's Learn tab shows suggestions:
    police gear   pos >= 2, neg == 0  -> you approve: status "rule"
An approved pattern alerts (70). A name pattern also alerts without approval after two separate sightings (marks you
didn't call a guess), at least one with the signal peaking near the tap. "Not police" weighs more: it drops either
back to a hint (65) until the police sightings reach 2 plus 4 for each "not police" (a guessed one counts half).
Learning marks cover 30 s each side of the tap.
    ignore        a single device marked "not police" twice is hidden until its police sightings reach
                  2 plus 1.5 per "not police" (5 after two). Only an "Ignore" you choose on the Learn tab is permanent.
"""
import csv, io, json, logging, math, os, re, sqlite3, threading, time, tempfile

from .learning import Evidence, Capture
from . import replay

log = logging.getLogger("learning")

MARK_BEFORE_S = 120          # a mark covers what was around in the two minutes before it...
ENCOUNTER_GAP_S = 60       # a new encounter after this long with no alert (docs/ALERT_OUTCOMES.md)
SHOW_PERCENT_FROM = 30     # right-or-wrong encounters needed before a percentage is shown
MARK_AFTER_S = 15            # ...and just after
# The windows above pair marks with alerts in the Accuracy page. What a mark teaches uses a tighter one:
LEARN_S = 30                 # this long before and after the tap
PEAK_NEAR_S = 10             # strongest this close to the tap...
PEAK_DB = 6                  # ...and this much stronger than its weakest: rose and fell with what you saw
SIGHTING_GAP_S = 15          # marks closer together than this are one sighting (accidental double taps)
SAME_DEVICE_S = 60           # ...and the same car only counts again after this long
AROUND_GAP_S = 60            # a device not heard for this long starts over as far as riding with you goes
RIDING_S = 600               # heard without a break this long: it travels with you, a police mark skips it
AUTO_SIGHTINGS = 2
NOT_WEIGHT = 4               # one "not police" takes this many further police sightings to outweigh
HIDDEN_WEIGHT = 1.5          # ...but a hidden device comes back sooner: 5 sightings after two "not police"
COMMON_CIDS = {"004c", "0006", "00e0", "0075", "0087", "0157", "038f", "02e5"}   # Apple, Microsoft, Google, Samsung, ...


def norm(name):
    """A name pattern: serial-number-looking parts become '#'."""
    return re.sub(r"[0-9A-Fa-f]{4,}|\d+", "#", (name or "").strip())[:24]


def csv_text(v):
    """Text for the CSV export. Labels include names strangers give their Bluetooth devices, so a cell that a
    spreadsheet would run as a formula (=, +, -, @, tab, CR) gets a leading ' and stays plain text. Numbers are untouched."""
    if v is None or isinstance(v, (int, float)):
        return v
    s = str(v)
    return "'" + s if s[:1] in ("=", "+", "-", "@", "\t", "\r") else s


def features(proto, addr, pub, cid, u16, name):
    """[(key, description)] for one device (U line, or a hit)."""
    out = [("id:" + addr.lower(), "this device (%s)" % addr.lower())]
    if proto == "w":
        out.append(("woui:" + addr[:8].lower(), "Wi-Fi maker %s" % addr[:8].upper()))
        if name:
            out.append(("ssid:" + norm(name), "Wi-Fi named like \"%s\"" % norm(name)))
        return out
    if pub:
        out.append(("oui:" + addr[:8].lower(), "Bluetooth maker %s" % addr[:8].upper()))
    if cid and cid != "-" and cid.lower() not in COMMON_CIDS:
        k = "cid:" + cid.lower() + (":" + norm(name) if name else "")
        out.append((k, "Bluetooth company 0x%s%s" % (cid.lower(), " named like \"%s\"" % norm(name) if name else "")))
    if name:
        out.append(("bname:" + norm(name), "Bluetooth named like \"%s\"" % norm(name)))
    if u16 and u16 != "-":
        out.append(("u16:" + u16.lower(), "Bluetooth services %s" % u16.lower()))
    return out


def auto_key(k):
    """Whether a pattern may alert by itself: names only. A maker, a service or a radio band is far too broad."""
    kind, _, rest = k.partition(":")
    if kind == "cid":
        rest = rest.partition(":")[2]
    elif kind not in ("ssid", "bname"):
        return False
    return len(re.findall(r"[A-Za-z]", rest)) >= 3


def km(lat1, lon1, lat2, lon2):
    r = math.pi / 180
    a = math.sin((lat2 - lat1) * r / 2) ** 2 + math.cos(lat1 * r) * math.cos(lat2 * r) * math.sin((lon2 - lon1) * r / 2) ** 2
    return 12742 * math.asin(math.sqrt(min(1.0, a)))


GUESS_WEIGHT = 0.5      # a mark tapped without seeing the source counts half as much as a sighting


def guessed(mark):
    """Tapped without seeing the source. Older marks and display taps have no basis and are not guesses."""
    return mark["info"].get("basis") == "believed"


class EventLog:
    def __init__(self, path, clock=time.time, auto_enabled=True, auto_threshold=5, auto_tolerance=5):
        self.path, self.clock = path, clock
        self.lock = threading.Lock()
        self.db = sqlite3.connect(path, check_same_thread=False, timeout=10)
        self.db.execute("PRAGMA journal_mode=WAL")
        self.db.execute("PRAGMA synchronous=FULL")
        try:
            integrity = self.db.execute("PRAGMA quick_check").fetchall()
            if integrity != [("ok",)]:
                raise sqlite3.DatabaseError("Drive database failed integrity check")
        except sqlite3.Error:
            self.db.close()
            raise
        self.db.executescript("""
            CREATE TABLE IF NOT EXISTS events (id INTEGER PRIMARY KEY, t REAL, lat REAL, lon REAL, src TEXT, kind TEXT,
                key TEXT, label TEXT, score INTEGER, rssi INTEGER, info TEXT);
            CREATE INDEX IF NOT EXISTS ev_t ON events(t);
            CREATE TABLE IF NOT EXISTS learn (key TEXT PRIMARY KEY, descr TEXT, pos INTEGER DEFAULT 0, neg INTEGER DEFAULT 0,
                status TEXT DEFAULT 'candidate', first REAL, last REAL);
        """)
        have = {c[1] for c in self.db.execute("PRAGMA table_info(learn)")}
        # guesses (counted apart from pos / neg); separate sightings, the last one's time, whether one peaked
        for col in ("gpos", "gneg", "enc", "enct", "peak"):
            if col not in have:
                self.db.execute("ALTER TABLE learn ADD COLUMN %s INTEGER DEFAULT 0" % col)
        self.db.commit()
        self._status = {r[0]: r[1] for r in self.db.execute("SELECT key, status FROM learn WHERE status != 'candidate'")}
        self.recent = []                                      # (t, [feature keys], strength) of the last minutes, for marks
        self.around = {}                                      # first key of a device -> (first, last) heard without a break
        self.pending = []                                     # marks waiting for the seconds after the tap
        self.counted = {}                                     # (key, device) -> when it last made a sighting
        self._alerting, self._hints, self._quiet = set(), set(), set()
        self._refresh()
        self.evidence = Evidence(self.db, self.lock)
        self.capture = Capture(self.evidence, auto_enabled, auto_threshold, auto_tolerance)
        self._auto_error_t = -1e9
        self.storage_error = None
        self._backup_due = time.monotonic() + self._first_backup_s()
        self._closed = False
        self._backup_lock = threading.Lock()

    def _backup_dir(self):
        return os.path.join(os.path.dirname(os.path.abspath(self.path)), 'backups')

    def _first_backup_s(self):
        """Two minutes after the start, unless there is one from the last day: a drive rarely lasts six hours."""
        try:
            newest = max(int(n[7:27]) for n in os.listdir(self._backup_dir()) if re.fullmatch(r'drives-\d{20}\.db', n))
        except (OSError, ValueError):
            return 120
        return 21600 if 0 <= time.time_ns() - newest < 72000 * 10**9 else 120

    def close(self):
        self._closed = True
        with self._backup_lock:
            with self.lock:
                self.db.close()

    # ---- writing
    def add(self, src, kind="", key="", label="", score=0, rssi=0, info=None, pos=None, t=None):
        t = self.clock() if t is None else t
        lat, lon = (pos or (None, None))[:2]
        with self.lock:
            if self.storage_error is not None:
                return False
            try:
                self.db.execute("INSERT INTO events (t, lat, lon, src, kind, key, label, score, rssi, info) VALUES (?,?,?,?,?,?,?,?,?,?)",
                                (t, lat, lon, src, kind, key, label, int(score or 0), int(rssi or 0), json.dumps(info or {})))
                self.db.commit()
            except sqlite3.Error as exc:
                self._storage_failed(exc)
                return False
            return True

    def _storage_failed(self, exc):
        if self.storage_error is None:
            log.error("Drive logging suspended until service restart: %s", exc)
        self.storage_error = str(exc)
        try:
            self.db.rollback()
        except sqlite3.Error:
            pass

    def seen(self, keys, t=None, source=None, value=None, observe=True):
        """Feature keys of a device that's around now (kept a few minutes, for marks)."""
        t = self.clock() if t is None else t
        keys = list(keys)
        self.recent.append((t, keys, value))
        if keys:
            first, last = self.around.get(keys[0], (t, t))
            self.around[keys[0]] = (first if t - last <= AROUND_GAP_S else t, t)
            if len(self.around) > 5000:
                self.around = {k: v for k, v in self.around.items() if t - v[1] <= AROUND_GAP_S}
        cut = t - MARK_BEFORE_S - 60
        while self.recent and self.recent[0][0] < cut:
            self.recent.pop(0)
        if source and observe:
            self.auto_call(self.capture.observe, source, keys, value, t)

    def auto_call(self, fn, *args):
        # An unplugged drive or a learning-write error must not break live alerts.
        if self.storage_error is not None:
            return
        try:
            fn(*args)
        except sqlite3.Error as e:
            with self.lock:
                self._storage_failed(e)
        except Exception as e:
            now = self.clock()
            if now-self._auto_error_t >= 60:
                log.warning("Automatic learning could not save observations: %s", e)
                self._auto_error_t = now

    def auto_frame(self, alerts, t, pos=None):
        self.auto_call(self.capture.frame, alerts, t, pos)

    def auto_inputs(self, state, t):
        self.auto_call(self.capture.inputs, state, t)

    def manual_capture(self, t, pos=None):
        self.auto_call(self.capture.manual, t, pos)

    def auto_health(self, items, t):
        self.auto_call(self.capture.health, items, t)

    def auto_tick(self, t):
        self.auto_call(self.capture.tick, t)
        if not self._closed and self.storage_error is None and self.path != ':memory:' and time.monotonic() >= self._backup_due:
            if self._backup_lock.acquire(blocking=False):
                if self._closed:
                    self._backup_lock.release()
                    return
                self._backup_due = time.monotonic() + 21600
                threading.Thread(target=self._backup_worker, daemon=True).start()

    def _backup_worker(self):
        tmp = None
        try:
            if self._closed:
                return
            folder = self._backup_dir()
            os.makedirs(folder, mode=0o700, exist_ok=True)
            for n in os.listdir(folder):                     # left by a power cut
                if n.startswith('.pending-'):
                    os.unlink(os.path.join(folder, n))
            fd, tmp = tempfile.mkstemp(prefix='.pending-', dir=folder)
            os.close(fd)
            target = sqlite3.connect(tmp)
            # Its own connection, on one fixed picture of the database, a little at a time: alerts are logged meanwhile.
            source = sqlite3.connect(self.path, timeout=10)

            def going(_status, _left, _total):
                if self._closed:
                    raise InterruptedError('closing')
            try:
                source.execute('BEGIN')
                source.execute('SELECT COUNT(*) FROM sqlite_master').fetchone()
                source.backup(target, pages=256, progress=going, sleep=0.01)
                if target.execute('PRAGMA journal_mode=DELETE').fetchone()[0].lower() != 'delete':
                    raise sqlite3.DatabaseError('Backup must be a standalone database')
                if target.execute('PRAGMA integrity_check').fetchall() != [('ok',)]:
                    raise sqlite3.DatabaseError('Backup integrity check failed')
            finally:
                source.close()
                target.close()
            with open(tmp, 'rb') as saved:
                os.fsync(saved.fileno())
            names = sorted(n for n in os.listdir(folder) if re.fullmatch(r'drives-\d{20}\.db', n))
            # after the others even when the Pi's clock is behind (it has none of its own), so it isn't the one pruned
            name = 'drives-%020d.db' % max([time.time_ns()] + [int(n[7:27]) + 1 for n in names[-1:]])
            os.replace(tmp, os.path.join(folder, name))
            tmp = None
            names = sorted(n for n in os.listdir(folder) if re.fullmatch(r'drives-\d{20}\.db', n))
            for old in names[:-7]:
                os.unlink(os.path.join(folder, old))
        except InterruptedError:
            pass
        except Exception as e:
            log.warning('Database backup failed: %s', e)
            self._backup_due = time.monotonic() + 300
        finally:
            if tmp is not None:
                try:
                    os.unlink(tmp)
                except OSError:
                    pass
            self._backup_lock.release()

    def automatic(self):
        report = self.evidence.report()
        report.update(enabled=self.capture.enabled, threshold=self.capture.threshold, tolerance=self.capture.tolerance,
                      active=self.capture.enc is not None,
                      database_bytes=sum(os.path.getsize(p) for p in (self.path,self.path+"-wal") if os.path.exists(p)))
        return report

    def clear_automatic(self):
        self.evidence.clear()
        self.capture = Capture(self.evidence,self.capture.enabled,self.capture.threshold,self.capture.tolerance)


    def _window(self, police, t):
        """{device's first key: [(time, keys, strength)]} within LEARN_S of the tap; a police mark skips what rides along."""
        out = {}
        for ts, ks, v in self.recent:
            if ks and t - LEARN_S <= ts <= t + LEARN_S:
                first, last = self.around.get(ks[0], (ts, ts))
                if police and ks[0].startswith("id:") and last - first >= RIDING_S:
                    continue
                out.setdefault(ks[0], []).append((ts, ks, v))
        return out

    def mark(self, police, pos=None, t=None, descs=None, info=None):
        """Your mark: what was around it counts for (police) or against (not police). Counts what has been heard now;
        mark_tick adds the seconds after the tap. Returns the keys counted so far."""
        t = self.clock() if t is None else t
        keys = {k: (descs or {}).get(k, k) for obs in self._window(police, t).values() for _, ks, _v in obs for k in ks}
        counted = self._count(police, keys, pos, t, info=info)
        with self.lock:
            row = self.db.execute("SELECT MAX(id) FROM events WHERE src = 'mark'").fetchone()[0]
        self.pending.append((t, police, pos, descs, dict(info or {}), set(keys), row))
        return counted

    def mark_tick(self, now):
        while self.pending and now >= self.pending[0][0] + LEARN_S:
            self._finish(*self.pending.pop(0))

    def _finish(self, t, police, pos, descs, info, done, row):
        devices = self._window(police, t)
        late, signals, sighted, cars = {}, [], {}, {}
        for first, obs in devices.items():
            strength = [(ts, v) for ts, _k, v in obs if v is not None]
            peaked = False
            if strength:
                top = max(v for _, v in strength)
                low = min(v for _, v in strength)
                peaked = top - low >= PEAK_DB and any(v == top and abs(ts - t) <= PEAK_NEAR_S for ts, v in strength)
                signals.append([first, low, top, int(peaked)])
            rank = (peaked, max((v for _, v in strength), default=-999))
            for _, ks, _v in obs:
                for k in ks:
                    sighted[k] = sighted.get(k, False) or peaked
                    if k not in cars or rank > cars[k][0]:     # the car you saw: rose and fell, else strongest
                        cars[k] = (rank, first)
                    if k not in done:
                        late[k] = (descs or {}).get(k, k)
        col = ("g" if info.get("basis") == "believed" else "") + ("pos" if police else "neg")
        signals.sort(key=lambda s: (-s[3], -s[2]))
        with self.lock:
            if self.storage_error is not None:
                return
            try:
                for k, d in late.items():
                    self.db.execute("INSERT INTO learn (key, descr, first, last) VALUES (?,?,?,?) ON CONFLICT(key) DO NOTHING", (k, d, t, t))
                    self.db.execute("UPDATE learn SET %s = %s + 1, last = ? WHERE key = ?" % (col, col), (t, k))
                if col == "pos":
                    self.counted = {c: at for c, at in self.counted.items() if t - at < SAME_DEVICE_S}
                    for k, peaked in sighted.items():
                        car = (k, cars[k][1])
                        if car not in self.counted and self.db.execute("UPDATE learn SET enc = enc + 1, enct = ? WHERE key = ? AND (enct IS NULL OR enct = 0 OR ? - enct >= ?)",
                                        (t, k, t, SIGHTING_GAP_S)).rowcount:
                            self.counted[car] = t
                        if peaked:
                            self.db.execute("UPDATE learn SET peak = 1 WHERE key = ?", (k,))
                got = self.db.execute("SELECT info FROM events WHERE id = ?", (row,)).fetchone()
                if got:
                    self.db.execute("UPDATE events SET info = ? WHERE id = ?",
                                    (json.dumps(dict(json.loads(got[0]), keys=len(done) + len(late), signals=signals[:40])), row))
                self.db.commit()
            except sqlite3.Error as exc:
                self._storage_failed(exc)
                return
        self._refresh()

    def _refresh(self):
        """Which learned patterns alert, and which are only hints because something counts against them."""
        with self.lock:
            rows = self.db.execute("SELECT key, status, enc, peak, neg, gneg FROM learn").fetchall()
        alerting, hints, quiet = set(), set(), set()
        for k, st, enc, peak, neg, gneg in rows:
            against = (neg or 0) + (gneg or 0) * GUESS_WEIGHT
            if (st == "candidate" and k.startswith("id:") and against >= 2
                    and (enc or 0) < AUTO_SIGHTINGS + HIDDEN_WEIGHT * against):
                quiet.add(k)
            if st == "rule" or (st == "candidate" and (enc or 0) >= AUTO_SIGHTINGS and peak and auto_key(k)):
                outweighed = against and (enc or 0) < AUTO_SIGHTINGS + NOT_WEIGHT * against
                (hints if outweighed else alerting).add(k)
        self._alerting, self._hints, self._quiet = alerting, hints, quiet

    def alerts(self, key):
        return key in self._alerting

    def mark_keys(self, police, keys, pos=None, t=None, descs=None):
        """A mark on one device (the display's LOCK OUT on a Pi alert): only its own feature keys count."""
        t = self.clock() if t is None else t
        return self._count(police, {k: (descs or {}).get(k, k) for k in keys}, pos, t, info={"scope": "device"})

    def _count(self, police, keys, pos, t, info=None):
        """The counts and the mark's own log entry go in ONE transaction: all of it is saved, or none of it."""
        col = ("g" if (info or {}).get("basis") == "believed" else "") + ("pos" if police else "neg")
        lat, lon = (pos or (None, None))[:2]
        with self.lock:
            try:
                for k, d in keys.items():
                    self.db.execute("INSERT INTO learn (key, descr, first, last) VALUES (?,?,?,?) ON CONFLICT(key) DO NOTHING", (k, d, t, t))
                    self.db.execute("UPDATE learn SET %s = %s + 1, last = ? WHERE key = ?" % (col, col), (t, k))
                self.db.execute("INSERT INTO events (t, lat, lon, src, kind, key, label, score, rssi, info) VALUES (?,?,?,?,?,?,?,?,?,?)",
                                (t, lat, lon, "mark", "police" if police else "not", "", "Police" if police else "Not police",
                                 0, 0, json.dumps(dict(info or {}, keys=len(keys)))))
                self.db.commit()
            except Exception:
                self.db.rollback()
                raise
        self._refresh()
        return sorted(keys)

    def set_status(self, key, status):
        if status not in ("candidate", "rule", "ignore"):
            raise ValueError("status: candidate, rule or ignore")
        if not key or len(key) > 200:
            raise ValueError("no such entry in the Learn table")
        with self.lock:
            # a key that has no row yet (seen, never marked) gets one, so what the cache says is always what is saved
            t = self.clock()
            self.db.execute("INSERT INTO learn (key, descr, first, last) VALUES (?,?,?,?) ON CONFLICT(key) DO NOTHING", (key, key, t, t))
            self.db.execute("UPDATE learn SET status = ? WHERE key = ?", (status, key))
            if status == "candidate" and key in self._quiet:     # Undo on a device hidden by "not police" marks
                self.db.execute("UPDATE learn SET neg = 0, gneg = 0 WHERE key = ?", (key,))
            if status == "candidate":                       # Undo: it has to be seen again to come back
                self.db.execute("UPDATE learn SET enc = 0, enct = 0, peak = 0 WHERE key = ?", (key,))
            self.db.commit()
            if status == "candidate":                       # the cache follows only what is saved
                self._status.pop(key, None)
            else:
                self._status[key] = status
        self._refresh()

    def status_of(self, keys):
        """'ignore' if any key is ignored, else a learned police key (an alerting one first), else None."""
        st = [self._status.get(k) for k in keys]
        if "ignore" in st or any(k in self._quiet for k in keys):
            return "ignore"
        for learned in (self._alerting, self._hints):
            for k in keys:
                if k in learned:
                    return k
        return None

    # ---- reading (phone page)
    def learn_table(self):
        with self.lock:
            rows = self.db.execute("SELECT key, descr, pos + gpos * %s, neg + gneg * %s, status, last FROM learn "
                                   "ORDER BY last DESC LIMIT 400" % (GUESS_WEIGHT, GUESS_WEIGHT)).fetchall()
        out = {"rules": [], "ignored": [], "suggest_police": [], "suggest_ignore": []}
        for k, d, p, n, st, last in rows:
            p, n = (int(x) if x == int(x) else x for x in (p, n))
            r = {"key": k, "desc": d, "pos": p, "neg": n, "last": last}
            if st == "candidate" and (k in self._alerting or k in self._hints):
                out["rules"].append(dict(r, desc=d + (" (automatic)" if k in self._alerting else " (automatic, hint only)")))
            elif st == "rule":
                out["rules"].append(r)
            elif st == "ignore" or k in self._quiet:
                out["ignored"].append(r)
            elif p >= 2 and n == 0 and not k.startswith("id:"):
                out["suggest_police"].append(r)
            elif n >= 2 and p == 0:
                out["suggest_ignore"].append(r)
        return out

    def events(self, t0=0, t1=None, srcs=("det", "hit", "combo", "mark"), limit=5000):
        t1 = self.clock() + 1 if t1 is None else t1
        q = "SELECT t, lat, lon, src, kind, key, label, score, rssi, info FROM events WHERE t >= ? AND t <= ? AND src IN (%s) ORDER BY t DESC, id DESC LIMIT ?" \
            % ",".join("?" * len(srcs))
        with self.lock:
            rows = self.db.execute(q, (t0, t1) + tuple(srcs) + (limit,)).fetchall()[::-1]     # over the limit: keep the newest
        return [{"t": r[0], "lat": r[1], "lon": r[2], "src": r[3], "kind": r[4], "key": r[5], "label": r[6], "score": r[7],
                 "rssi": r[8], "info": json.loads(r[9] or "{}")} for r in rows]

    def drives(self, gap_s=1800):
        """[(start, end, events)] split where nothing happened for gap_s."""
        with self.lock:
            ts = [r[0] for r in self.db.execute("SELECT t FROM events WHERE src != 'unk' ORDER BY t")]
        out = []
        for t in ts:
            if out and t - out[-1][1] <= gap_s:
                out[-1][1] = t
                out[-1][2] += 1
            else:
                out.append([t, t, 1])
        return [tuple(d) for d in out]

    def compare(self, t0=0, t1=None, window_s=30, dist_m=500):
        """Detector alerts against this project's hits: which matched (close in time, and in place when both have one)."""
        ev = self.events(t0, t1)
        det = [e for e in ev if e["src"] == "det"]
        ours = [e for e in ev if e["src"] in ("hit", "combo")]
        mark = [e for e in ev if e["src"] == "mark"]

        def close(a, b):
            if abs(a["t"] - b["t"]) > window_s:
                return False
            if None in (a["lat"], b["lat"]):
                return True
            return km(a["lat"], a["lon"], b["lat"], b["lon"]) * 1000 <= dist_m
        for e in det:
            e["match"] = any(close(e, o) for o in ours)
        for o in ours:
            o["match"] = any(close(o, e) for e in det)
        alerts = [o for o in ours if o["score"] >= 70]
        return {
            "detector_alerts": len(det), "detector_with_ours": sum(e["match"] for e in det),
            "our_alerts": len(alerts), "our_alerts_with_detector": sum(o["match"] for o in alerts),
            "our_hints": len(ours) - len(alerts),
            "marks_police": sum(1 for m in mark if m["kind"] == "police"), "marks_not": sum(1 for m in mark if m["kind"] == "not"),
            "events": det + ours + mark,
        }

    @staticmethod
    def _device_only(lockouts):
        def device_only(m):     # marks saved before 0.3.32 have no scope: the lockout logged with them says so
            return m["info"].get("scope") == "device" or (
                m["kind"] == "not" and "scope" not in m["info"] and any(0 <= t - m["t"] <= 2 for t in lockouts))
        return device_only

    def replay(self, proposed, t0=0, t1=None):
        """Saved encounters run through today's combination rule and a proposed one (replay.py). Changes nothing."""
        ev = self.events(t0, None if t1 is None else t1 + MARK_BEFORE_S, srcs=("mark", "lockout"), limit=200000)
        device_only = self._device_only([e["t"] for e in ev if e["src"] == "lockout"])
        marks = [(e["t"], e["kind"]) for e in ev
                 if e["src"] == "mark" and not device_only(e) and not guessed(e)]
        with self.lock:
            rows = self.db.execute("SELECT id, started, ended FROM auto_encounter WHERE complete=1 AND limited=0 "
                                   "AND started>=? AND started<=?", (t0, self.clock() + 1 if t1 is None else t1)).fetchall()
            left_out = self.db.execute("SELECT COUNT(*) FROM auto_encounter WHERE (complete!=1 OR limited!=0) "
                                       "AND started>=? AND started<=?", (t0, self.clock() + 1 if t1 is None else t1)).fetchone()[0]
            inputs = {}
            for enc, at, state in self.db.execute("SELECT encounter, at, state FROM auto_inputs ORDER BY at"):
                inputs.setdefault(enc, []).append((at, json.loads(state)))
        return dict(replay.run([(s, end, inputs.get(i)) for i, s, end in rows], marks, proposed,
                               MARK_BEFORE_S, MARK_AFTER_S, SHOW_PERCENT_FROM), left_out=left_out)

    def accuracy(self, t0=0, t1=None, rename=None):
        """The Accuracy page, as docs/ALERT_OUTCOMES.md defines it: counted per encounter, not per hit.

        Alerts (score 70+) less than a minute apart are one encounter. It is right if "Police here" covers it, wrong if
        "Not police" does, unknown with no mark or both. NOT POLICE on a Pi alert judges that device only, so it labels
        nothing here. Hints are counted apart. A percentage appears only from SHOW_PERCENT_FROM right-or-wrong."""
        ev = self.events(t0, t1, srcs=("det", "hit", "combo", "mark", "lockout"), limit=200000)
        device_only = self._device_only([e["t"] for e in ev if e["src"] == "lockout"])
        labels = [e for e in ev if e["src"] == "mark" and not device_only(e)]
        marks = [e for e in labels if not guessed(e)]     # a guess labels nothing (docs/ALERT_OUTCOMES.md)

        def version(e):
            return e["info"].get("v") or "before 0.3.3"

        def rule(e):
            if e["src"] == "combo":
                return "Combination: " + (e["info"].get("parts") or "?")
            name = e["label"] or e["kind"] or "?"
            return rename(name) if rename else name

        def blank():
            return {"encounters": 0, "right": 0, "wrong": 0, "unknown": 0, "hints": 0, "guess_right": 0, "guess_wrong": 0}
        encounters, rules, versions, total = [], {}, {}, blank()
        for e in ev:
            if e["src"] not in ("hit", "combo"):
                continue
            if (e["score"] or 0) < 70:
                rules.setdefault((rule(e), version(e)), blank())["hints"] += 1
                versions.setdefault(version(e), blank())["hints"] += 1
                total["hints"] += 1
            elif encounters and e["t"] - encounters[-1][-1]["t"] < ENCOUNTER_GAP_S:
                encounters[-1].append(e)
            else:
                encounters.append([e])
        guesses = [m for m in labels if guessed(m)]
        for alerts in encounters:
            def covering(ms):
                return {m["kind"] for m in ms
                        if any(m["t"] - MARK_BEFORE_S <= e["t"] <= m["t"] + MARK_AFTER_S for e in alerts)}
            kinds = covering(marks)
            outcome = "right" if kinds == {"police"} else "wrong" if kinds == {"not"} else "unknown"
            hunch = covering(guesses) if not kinds else set()      # a sighting always decides over a guess
            guess = "guess_right" if hunch == {"police"} else "guess_wrong" if hunch == {"not"} else None
            rows = [total]
            rows += [rules.setdefault(k, blank()) for k in {(rule(e), version(e)) for e in alerts}]
            rows += [versions.setdefault(v, blank()) for v in {version(e) for e in alerts}]
            for x in rows:
                x["encounters"] += 1
                x[outcome] += 1
                if guess:
                    x[guess] += 1

        def share(x):
            n = x["right"] + x["wrong"]
            x["percent"] = round(100.0 * x["right"] / n) if n >= SHOW_PERCENT_FROM else None
            right = x["right"] + GUESS_WEIGHT * x["guess_right"]
            total = n + GUESS_WEIGHT * (x["guess_right"] + x["guess_wrong"])
            x["guess_right_of"] = [right, total]
            x["guess_percent"] = round(100.0 * right / total) if total >= SHOW_PERCENT_FROM else None
            return x
        police_marks = [m for m in marks if m["kind"] == "police"]

        def missed(srcs, min_score=0):
            return [not any(e["src"] in srcs and (e["score"] or 0) >= min_score
                            and m["t"] - MARK_BEFORE_S <= e["t"] <= m["t"] + MARK_AFTER_S for e in ev) for m in police_marks]
        no_pi, no_detector = missed(("hit", "combo"), 70), missed(("det",))
        return {
            "total": total,  # no percentage: it would mix rules and versions
            "rules": sorted(({"name": n, "version": v, **share(x)} for (n, v), x in rules.items()),
                            key=lambda r: (-(r["right"] + r["wrong"]), r["name"], r["version"])),
            "versions": sorted(({"name": k, **share(x)} for k, x in versions.items()), key=lambda r: r["name"]),
            "police_marks": len(police_marks), "not_marks": sum(1 for m in marks if m["kind"] == "not"),
            "device_marks": sum(1 for e in ev if e["src"] == "mark" and device_only(e)),
            "guessed_marks": len(labels) - len(marks),
            "seen_marks": sum(1 for m in marks if m["info"].get("basis") == "seen"),
            "no_pi_alert": sum(no_pi), "no_detector_alert": sum(no_detector),
            "percent_from": SHOW_PERCENT_FROM,
        }

    def hit_accuracy(self, t0=0, t1=None):
        """Per-hit counts, kept unchanged for the "Share what it learned" file (format 1). How right the Pi has been, from your marks. A hit or combination counts for the mark that covers it (the
        mark's 2 minutes before / 15 s after; the nearest one if two do): "police", "not police", or unmarked.
        Per rule and kind of combination, per program version, and how many police marks the Pi and your detector
        had alerted on."""
        ev = self.events(t0, t1, srcs=("det", "hit", "combo", "mark"), limit=200000)
        marks = [e for e in ev if e["src"] == "mark" and not guessed(e)]     # guesses travel only in encounter_accuracy

        def mark_for(e):
            best = None
            for m in marks:
                if m["t"] - MARK_BEFORE_S <= e["t"] <= m["t"] + MARK_AFTER_S:
                    if best is None or abs(m["t"] - e["t"]) < abs(best["t"] - e["t"]):
                        best = m
            return best["kind"] if best else ""

        def blank():
            return {"alerts": 0, "hints": 0, "police": 0, "not": 0, "unmarked": 0}
        rules, versions = {}, {}
        for e in ev:
            if e["src"] not in ("hit", "combo"):
                continue
            name = ("Combination: " + (e["info"].get("parts") or "?")) if e["src"] == "combo" else (e["label"] or e["kind"] or "?")
            r = rules.setdefault(name, blank())
            v = versions.setdefault(e["info"].get("v") or "before 0.3.3", blank())
            alert = (e["score"] or 0) >= 70
            m = mark_for(e)
            for x in (r, v):
                x["alerts" if alert else "hints"] += 1
                x["police" if m == "police" else "not" if m == "not" else "unmarked"] += 1

        def prec(x):
            n = x["police"] + x["not"]
            x["right"] = round(100.0 * x["police"] / n) if n else None      # of the marked ones, % that were police
            return x
        police_marks = [m for m in marks if m["kind"] == "police"]

        def covered(m, srcs, min_score=0):
            return any(e["src"] in srcs and (e["score"] or 0) >= min_score and m["t"] - MARK_BEFORE_S <= e["t"] <= m["t"] + MARK_AFTER_S
                       for e in ev)
        pi_caught = [covered(m, ("hit", "combo"), 70) for m in police_marks]
        det_caught = [covered(m, ("det",)) for m in police_marks]
        return {
            "rules": sorted(({"name": k, **prec(x)} for k, x in rules.items()), key=lambda r: (-(r["police"] + r["not"]), r["name"])),
            "versions": sorted(({"name": k, **prec(x)} for k, x in versions.items()), key=lambda r: r["name"]),
            "police_marks": len(police_marks), "not_marks": sum(1 for m in marks if m["kind"] == "not"),
            "pi_caught": sum(pi_caught), "detector_caught": sum(det_caught),
            "both_missed": sum(1 for p, d in zip(pi_caught, det_caught) if not p and not d),
            "pi_only": sum(1 for p, d in zip(pi_caught, det_caught) if p and not d),
        }

    def share_patterns(self):
        """The Learn table without anything that points at a person or a place, for "Share what it learned":
        - no single devices (id: keys: addresses), no times, no positions;
        - a name pattern (Bluetooth / Wi-Fi name) only when it was seen at 2+ marks and doesn't look like someone's own
          device name ("Jim's iPhone");
        - only patterns that a mark or your own Learn-tab choice actually said something about."""
        with self.lock:
            rows = self.db.execute("SELECT key, descr, pos + gpos / 2, neg + gneg / 2, status FROM learn").fetchall()
        out = []
        for k, d, p, n, st in rows:
            if k.startswith("id:") or not (p or n or st in ("rule", "ignore")):
                continue
            named = k.startswith(("bname:", "ssid:")) or (k.startswith("cid:") and k.count(":") >= 2)
            if named:
                # Arbitrary advertised names may still identify a household or person even after digit normalization.
                # Export only a reviewed, generic family-name pattern; other names remain available locally.
                if k != "bname:AXON-#":
                    continue
                if p + n < 2 and st not in ("rule", "ignore"):
                    continue
                if re.search(r"['\u2019]s\b|\bmy\b", k, re.I):            # "Jim's iPhone", "My Galaxy"
                    continue
            out.append({"key": k, "desc": d, "pos": p, "neg": n, "status": st})
        out.sort(key=lambda r: (-(r["pos"] + r["neg"]), r["key"]))
        return out

    def export_csv(self, t0=0, t1=None):
        f = io.StringIO()
        w = csv.writer(f)
        w.writerow(["time", "lat", "lon", "source", "kind", "label", "score", "rssi", "key"])
        for e in self.events(t0, t1, srcs=("det", "hit", "combo", "mark", "unk"), limit=200000):
            w.writerow([time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(e["t"])), e["lat"], e["lon"], e["src"], csv_text(e["kind"]),
                        csv_text(e["label"]), e["score"], e["rssi"], csv_text(e["key"])])
        return f.getvalue()

    def export_gpx(self, t0=0, t1=None):
        from xml.sax.saxutils import escape
        out = ['<?xml version="1.0" encoding="UTF-8"?>',
               '<gpx version="1.1" creator="EasyScreen Pi box" xmlns="http://www.topografix.com/GPX/1/1">']
        for e in self.events(t0, t1, limit=200000):
            if e["lat"] is None:
                continue
            out.append('<wpt lat="%.6f" lon="%.6f"><time>%s</time><name>%s</name><type>%s</type></wpt>' % (
                e["lat"], e["lon"], time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(e["t"])),
                escape("%s %s" % (e["label"], e["kind"])), escape(e["src"])))
        out.append("</gpx>")
        return "\n".join(out) + "\n"
