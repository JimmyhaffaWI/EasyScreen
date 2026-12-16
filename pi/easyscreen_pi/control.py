"""What the phone page (web.py) can see and do in the running service. Called from the web server's threads; anything
that touches the service's state runs on its event loop (call)."""
import asyncio, json, logging, os, re, subprocess, threading, time

from . import VERSION, health, maps, netinfo, web
from .updater import Updater, flash_spotter

log = logging.getLogger("control")
NM_DIR = "/etc/NetworkManager/system-connections"


class App:
    def __init__(self, cfg, conf_path, loop, hub, area, sdrs, link, reader, gps, persist, updater=None, run=None,
                 storage=None, static_dir="/opt/easyscreen-pi/static"):
        self.cfg, self.conf_path, self.loop = cfg, conf_path, loop
        self.hub, self.area, self.sdrs, self.link, self.reader, self.gps = hub, area, sdrs, link, reader, gps
        self.persist = persist
        self.updater = updater or Updater(cfg, persist)
        self.run = run or (lambda cmd, **kw: subprocess.run(cmd, capture_output=True, text=True, timeout=60, **kw))
        self.sessions = {}
        self.op_lock = threading.Lock()
        self.storage, self.static_dir = storage, static_dir
        self.job = {"kind": "", "running": False, "lines": [], "result": None, "error": "", "note": ""}

    def call(self, fn, *a, timeout=10):
        """Run fn on the event loop and wait for its result."""
        async def wrap():
            return fn(*a)
        return asyncio.run_coroutine_threadsafe(wrap(), self.loop).result(timeout)

    def login_note(self):
        return "" if self.cfg.web_password else \
            "No password set yet: set one on the installer page's Pi setup, or run  sudo easyscreen-pi web-password  on the Pi."

    def later(self, secs, cmd):
        """Run a command a moment from now (after the page got its answer)."""
        def go():
            time.sleep(secs)
            subprocess.run(cmd, check=False)
        threading.Thread(target=go, daemon=True).start()

    # ---- Status
    def _status(self):
        h, now = self.hub, time.time()
        st = self.cfg.load_state()
        shown = sorted((x for x in h.hits.values() if x.shown), key=lambda x: -x.score)
        sp_up = bool(self.reader.path) and now - h.sp_last < 75
        g = self.gps
        if g is None or not getattr(g, "port", None):
            gps = "no GPS puck"
        elif g.lat is not None and now - g.t < 10:
            gps = "fix %.4f, %.4f" % (g.lat, g.lon)
        else:
            gps = "puck on %s, no fix yet" % g.port
        speed = "GPS" if now - h.gps_speed_t < 3 else ("display (detector)" if h.speed_t and now - h.speed_t < 3 else "none yet")
        return {
            "version": VERSION,
            "display": {"up": self.link.up, "address": self.cfg.display_address or st.get("display", "")},
            "spotter": {"up": sp_up, "fw": h.sp["fw"], "port": self.reader.path or "", "ble": h.sp_rates[0], "wifi": h.sp_rates[1]},
            "sdr": [{"name": n, "bands": [b.b.name for b in dets.values()]} for n, (_t, _k, dets) in self.sdrs.tasks.items()],
            "area": self.area.where, "gps": gps, "speed": speed,
            "hits": [{"rule": x.rule, "name": x.name + (" (passed it)" if x.passed(h.odo) else ""), "score": x.score, "rssi": x.rssi,
                      "ago": int(now - x.last)} for x in shown],
            "detector": ["%s %s" % (a.band, ("%.3f" % a.ghz) if a.ghz else "") for a in h.det.values()],
            "health": health.check(h, self.link, self.reader, self.sdrs, self.gps, self.storage, self.cfg, now),
        }

    def status(self):
        s = self.call(self._status)
        s["net"] = netinfo.current()
        s["protected"] = bool(self.persist and self.persist.active)
        s["storage"] = {"usb": bool(self.storage and self.storage.usb()), "free_mb": self.storage.free_mb() if self.storage else 0}
        return s

    # ---- Map, drives, comparison, marks, learning
    def data_dir(self):
        return self.storage.find() if self.storage else None

    def map_file(self):
        d = self.data_dir()
        return os.path.join(d, "%s.pmtiles" % self.cfg.area_state) if d and self.cfg.area_state else ""

    def places_file(self):
        d = self.data_dir()
        return os.path.join(d, "places-%s.json" % self.cfg.area_state) if d and self.cfg.area_state else ""

    def map_info(self):
        mf, pf = self.map_file(), self.places_file()
        info = {"state": self.cfg.area_state, "usb": bool(self.storage and self.storage.usb()), "map": False, "places": []}
        if mf and os.path.exists(mf):
            st = os.stat(mf)
            info.update(map=True, map_mb=st.st_size >> 20, map_date=time.strftime("%Y-%m-%d", time.localtime(st.st_mtime)))
        try:
            with open(pf) as f:
                pl = json.load(f)
            info.update(places=pl["places"], places_n=len(pl["places"]), places_date=pl.get("date", "?"))
        except (OSError, ValueError, KeyError):
            pass
        pos = self.hub.position() if hasattr(self.hub, "position") else None
        if pos:
            info["center"] = [pos[0], pos[1]]
        return info

    def _events(self):
        ev = getattr(self.hub, "events", None)
        if not ev:
            raise ValueError("the drive log needs the USB drive")
        return ev

    def drives(self):
        out = []
        for t0, t1, n in self._events().drives():
            out.append({"t0": t0, "t1": t1, "n": n, "label": "%s, %d min, %d events" % (
                time.strftime("%a %b %d %H:%M", time.localtime(t0)), max(1, int((t1 - t0) / 60)), n)})
        return out

    def _range(self, drive):
        if drive in ("all", "", None):
            return 0, None
        ds = self._events().drives()
        if not ds:
            return 0, None
        i = len(ds) - 1 if drive == "last" else int(drive)
        if not 0 <= i < len(ds):
            raise ValueError("no such drive")
        return ds[i][0] - 60, ds[i][1] + 60

    def compare(self, drive="last"):
        return self._events().compare(*self._range(drive))

    def accuracy(self, drive="all"):
        return self._events().accuracy(*self._range(drive))

    # ---- Share what it learned (no addresses, places or times: see EventLog.share_patterns)
    def share(self):
        ev = self._events()
        acc = ev.accuracy(0, None)
        merged = {}                                         # your own learned gear is named after what it saw: one row
        for r in acc["rules"]:
            name = "Learned gear (your own)" if r["name"].startswith("Learned:") else r["name"]
            m = merged.setdefault(name, dict(r, name=name, alerts=0, hints=0, police=0, unmarked=0, **{"not": 0}))
            for f in ("alerts", "hints", "police", "not", "unmarked"):
                m[f] += r[f]
        for m in merged.values():
            n = m["police"] + m["not"]
            m["right"] = round(100.0 * m["police"] / n) if n else None
        acc["rules"] = list(merged.values())
        st = self.cfg.load_state()
        box = st.get("share_id") if isinstance(st.get("share_id"), str) else ""
        if not box:                                         # a random name for this box, so its files are counted once
            import secrets
            box = secrets.token_hex(6)
            st["share_id"] = box
            try:
                self.cfg.save_state(st)
            except Exception as e:
                log.debug("share id not saved: %s", e)
        return {
            "data": {
                "kind": "easyscreen-learned", "format": 1, "box": box, "month": time.strftime("%Y-%m"),
                "pi": VERSION, "spotter": self.hub.sp.get("fw", ""), "state": self.cfg.area_state,
                "patterns": ev.share_patterns(),
                "accuracy": {k: acc[k] for k in ("rules", "versions", "police_marks", "not_marks", "pi_caught",
                                                  "detector_caught", "both_missed", "pi_only")},
            },
            "email": self.cfg.share_email,
        }

    def export(self, fmt, drive="all"):
        t0, t1 = self._range(drive)
        return self._events().export_csv(t0, t1) if fmt == "csv" else self._events().export_gpx(t0, t1)

    def mark(self, police):
        n = self.call(self.hub.mark, police)
        return {"message": "Saved as %s (%d things around counted). Thanks: that's how it learns." % (
            "police" if police else "not police", n)}

    def learn(self):
        return self._events().learn_table()

    def learn_set(self, key, status):
        self._events().set_status(key, status)
        return {"ok": True}

    # ---- Settings
    def settings(self):
        cp = self.cfg.cp
        fields = []
        for sec, key, kind, arg, label in web.SETTINGS:
            f = {"name": "%s.%s" % (sec, key), "label": label, "value": cp.get(sec, key, fallback="").strip()}
            if kind == "choice":
                f["choices"] = list(arg)
            elif kind == "state":
                f["choices"] = [""] + list(web.STATES)
            fields.append(f)
        return {"fields": fields}

    def save_settings(self, form):
        self._not_busy()
        vals = web.validate(form)
        try:
            text = open(self.conf_path).read()
        except OSError:
            text = ""
        for (sec, key), v in vals.items():
            text = web.ini_set(text, sec, key, v)
        self.persist.write(self.conf_path, text)
        self.later(1.5, ["systemctl", "restart", "easyscreen-pi"])
        return {"message": "Saved. The Pi box restarts in a moment (about 10 s); this page reloads by itself."}

    # ---- Log
    def journal(self):
        r = self.run(["journalctl", "-u", "easyscreen-pi", "-n", "300", "--no-pager", "-o", "short"])
        return (r.stdout or r.stderr or "no log").strip()

    # ---- Wi-Fi
    def wifi_list(self):
        r = self.run(["nmcli", "-t", "-f", "NAME,TYPE,DEVICE", "connection", "show"])
        out = []
        for line in (r.stdout or "").splitlines():
            parts = re.split(r"(?<!\\):", line)
            if len(parts) >= 3 and "wireless" in parts[1]:
                out.append({"name": parts[0].replace("\\:", ":"), "active": bool(parts[2])})
        return out

    def wifi_add(self, ssid, password):
        self._not_busy()
        ssid = (ssid or "").strip()
        if not 1 <= len(ssid.encode()) <= 32:
            raise ValueError("a network name is 1 to 32 characters")
        if password and not 8 <= len(password) <= 63:
            raise ValueError("a Wi-Fi password is 8 to 63 characters")
        cmd = ["nmcli", "connection", "add", "type", "wifi", "con-name", ssid, "ifname", "wlan0", "ssid", ssid,
               "connection.autoconnect", "yes"]
        if password:
            cmd += ["wifi-sec.key-mgmt", "wpa-psk", "wifi-sec.psk", password]
        r = self.run(cmd)
        if r.returncode:
            raise ValueError((r.stderr or r.stdout or "nmcli failed").strip().splitlines()[-1])
        # NetworkManager wrote it to the RAM layer when the card is protected: keep it.
        for f in os.listdir(NM_DIR) if os.path.isdir(NM_DIR) else []:
            p = os.path.join(NM_DIR, f)
            try:
                with open(p, "rb") as fh:
                    data = fh.read()
            except OSError:
                continue
            if ("ssid=%s" % ssid).encode() in data:
                self.persist.write(p, data, 0o600)
        return {"message": "Added %s. The Pi joins it whenever it's in range." % ssid}

    # ---- Tools
    def action(self, do):
        if do in ("restart", "reboot", "repair", "protect-on", "protect-off"):
            self._not_busy()
        if do == "restart":
            self.later(1, ["systemctl", "restart", "easyscreen-pi"])
            return {"message": "Restarting the service (about 10 s)."}
        if do == "reboot":
            self.later(1, ["systemctl", "reboot"])
            return {"message": "Restarting the Pi (about a minute)."}
        if do == "forget-rides":
            self.call(self.hub.ride_clear)
            return {"message": "Forgot the devices learned as riding in your car."}
        if do == "repair":
            st = self.cfg.load_state()
            st.pop("display", None)
            self.cfg.save_state(st)
            self.later(1, ["systemctl", "restart", "easyscreen-pi"])
            return {"message": "Open Menu > Pair phone on the display now: the Pi pairs with it in a minute or so."}
        if do in ("protect-on", "protect-off"):
            r = self.run(["raspi-config", "nonint", "do_overlayfs", "0" if do == "protect-on" else "1"], )
            if r.returncode:
                raise ValueError("raspi-config failed: " + (r.stderr or r.stdout or "?").strip()[-200:])
            self.later(2, ["systemctl", "reboot"])
            return {"message": "Done; the Pi restarts now (about a minute)."}
        raise ValueError("unknown action")

    # ---- Update (one job at a time, in a thread; the page polls /api/job)
    def _not_busy(self):
        """Settings, Wi-Fi and restarts wait until an update job is done (they would restart or save under it)."""
        if self.job["running"]:
            raise ValueError("an update is running; try again when it's done")

    def start_job(self, kind, parts=()):
        with self.op_lock:                                  # two taps on Install: only one job
            if self.job["running"]:
                raise ValueError("an update job is already running")
            self.job = {"kind": kind, "running": True, "lines": [], "result": None, "error": "", "note": ""}
        threading.Thread(target=self._job, args=(kind, list(parts)), daemon=True).start()
        return {"started": kind}

    def _build_map(self):
        st = self.cfg.area_state
        d = self.data_dir()
        if not st or not (self.storage and self.storage.usb()):
            raise IOError("needs your state (Settings) and the USB drive")
        self._say("Finding %s's outline..." % maps.STATE_NAMES.get(st, st))
        bbox = maps.state_bbox(st)
        self._say("  %.3f, %.3f to %.3f, %.3f" % bbox)
        url = maps.latest_build()
        self._say("Cutting %s out of %s (to zoom %d)..." % (st, url.rsplit("/", 1)[1], maps.MAXZOOM))
        last = [0]

        def prog(done, total):
            pct = int(done * 100 / max(1, total))
            if pct >= last[0] + 5 or done == total:
                last[0] = pct
                self._say("  %d%% (%d of %d map tiles)" % (pct, done, total))
        maps.extract(maps.http_range(url), bbox, os.path.join(d, "%s.pmtiles" % st), progress=prog)
        self._say("Police stations and plate readers from OpenStreetMap...")
        pl = maps.fetch_places(st)
        with open(self.places_file() + ".tmp", "w") as f:
            json.dump({"date": time.strftime("%Y-%m-%d"), "places": pl}, f)
        os.replace(self.places_file() + ".tmp", self.places_file())
        self.call(lambda: setattr(self.hub, "places", pl))
        self._say("  %d police stations, %d plate readers." % (sum(p["k"] == "police" for p in pl), sum(p["k"] == "alpr" for p in pl)))
        self.job["note"] = "Offline map ready: open the Map tab."

    def _say(self, line):
        self.job["lines"] = (self.job["lines"] + [line])[-60:]
        log.info("update: %s", line)

    def _job(self, kind, parts):
        try:
            if kind == "check":
                self._say("Checking GitHub (%s, branch %s)..." % (self.cfg.repo, self.cfg.branch))
                self.job["result"] = self.updater.check(self.hub.sp["fw"])
                self._say("Done.")
            else:
                restart = False
                if "channels" in parts:
                    self._say("Radio channels...")
                    n = self.updater.install_channels()
                    self._say("  %d file(s) saved." % n)
                    c = self.call(self.hub.load_community, self.cfg.community_path)
                    if c:
                        self._say("  Community list: %d police gear patterns." % c)
                    self.call(lambda: self.sdrs.apply(self.area.manual()))
                if "spotter" in parts:
                    self._say("Spotter firmware: downloading...")
                    img = self.updater.spotter_image()
                    paused = False
                    try:
                        port = self.reader.pause()          # raises if the port isn't confirmed closed
                        paused = True
                        if not port:
                            raise IOError("no Spotter on USB")
                        self._say("Flashing the Spotter on %s (erases it first, about a minute)..." % port)
                        flash_spotter(port, img, lambda l: self._say("  " + l) if ("%" in l or "Hash" in l or "Erasing" in l or "Hard" in l) else None)
                        self._say("  Spotter flashed.")
                    finally:
                        if paused:
                            self.reader.resume()
                        os.remove(img)
                if "map" in parts:
                    self._build_map()
                if "pi" in parts:
                    self._say("Pi program...")
                    n = self.updater.install_pi()
                    self._say("  %d file(s) installed; the previous version is kept in case this one fails." % n)
                    restart = True
                if restart:
                    self.job["note"] = "The Pi box restarts in a few seconds with the new version; reload this page in about 15 s."
                    self.later(3, ["systemctl", "restart", "easyscreen-pi"])
        except Exception as e:
            self.job["error"] = str(e)
            self._say("Failed: %s" % e)
        finally:
            self.job["running"] = False
