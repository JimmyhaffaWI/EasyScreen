"""What the phone page (web.py) can see and do in the running service. Called from the web server's threads; anything
that touches the service's state runs on its event loop (call)."""
import asyncio, json, logging, os, re, subprocess, threading, time

from .rules import Rules
from . import VERSION, diagnostics, health, maps, netinfo, provision, web
from .updater import Updater, flash_spotter
from .report_envelope import archive_export_json
from .privacy import CONSENT_VERSION, safe_rows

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
        self.op_lock = threading.RLock()
        self.maintenance_pending = False
        self.storage, self.static_dir = storage, static_dir
        self.setup = provision.Setup(cfg, persist)
        self.job = {"kind": "", "running": False, "lines": [], "result": None, "error": "", "note": ""}
        from .backup_jobs import BackupManager
        self.backups = BackupManager(self)
        from .computer_migration import ComputerManager
        self.computer_migration = ComputerManager(self)
        from .hardware_test import HardwareTestManager
        self.hardware_test = HardwareTestManager(self)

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
        self.maintenance_pending = True
        def go():
            time.sleep(secs)
            subprocess.run(cmd, check=False)
        threading.Thread(target=go, daemon=True).start()

    # ---- Status
    def _status(self):
        h, now = self.hub, time.time()
        st = self.cfg.load_state()
        shown = sorted((x for x in h.hits.values() if x.shown), key=lambda x: -x.score)
        sp_diag = self.reader.diagnostics() if hasattr(self.reader, 'diagnostics') else {}
        sp_up = sp_diag.get('up', bool(self.reader.path) and now - h.sp_last < 75)
        five = getattr(self.reader, "five", None)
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
            "display": {"up": self.link.up, "address": self.cfg.display_address or st.get("display", ""),
                        **(self.link.diagnostics() if hasattr(self.link, "diagnostics") else {})},
            "spotter": {"up": sp_up, "fw": h.sp["fw"], "port": self.reader.path or "", "ble": h.sp_rates[0], "wifi": h.sp_rates[1], **sp_diag},
            "spotter5": {"fw": h.sp5, "port": five.path or "", **five.diagnostics()} if five else None,
            "sdr": [{"name": n, "bands": [b.b.name for b in dets.values()],
                     **(self.sdrs.diagnostics(n) if hasattr(self.sdrs, "diagnostics") else {})}
                    for n, (_t, _k, dets) in self.sdrs.tasks.items()],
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
        s["storage"] = {"usb": bool(self.storage and self.storage.usb()), "free_mb": self.storage.free_mb() if self.storage else 0,
                        "encryption": self.storage.encryption_status() if self.storage and hasattr(self.storage, "encryption_status") else "not_enrolled"}
        return s

    # ---- Map, drives, comparison, marks, learning
    def data_dir(self):
        return self.storage.find() if self.storage else None

    def usb_root(self):
        d = self.data_dir()
        return d if self.storage and self.storage.usb() else None

    def map_file(self, state=None):
        d, st = self.usb_root(), state or self.cfg.area_state
        return os.path.join(d, "%s.pmtiles" % st) if d and st in maps.STATE_NAMES else ""

    def places_file(self, state=None):
        d, st = self.usb_root(), state or self.cfg.area_state
        return os.path.join(d, "places-%s.json" % st) if d and st in maps.STATE_NAMES else ""

    def map_info(self, state=None):
        state = state or self.cfg.area_state
        mf, pf = self.map_file(state), self.places_file(state)
        info = {"state": state, "usb": bool(self.storage and self.storage.usb()), "map": False, "places": []}
        info["installed"] = [r["state"] for r in self.setup.inventory(self.usb_root()) if r["map"]]
        if mf and maps.valid_map(mf):
            st = os.stat(mf)
            info.update(map=True, map_mb=st.st_size >> 20, map_date=time.strftime("%Y-%m-%d", time.localtime(st.st_mtime)))
            with open(mf, "rb") as f:
                header = maps.deserialize_header(f.read(127))
            info["center"] = [header["center_lat_e7"] / 1e7, header["center_lon_e7"] / 1e7]
        try:
            with open(pf) as f:
                pl = json.load(f)
            info.update(places=pl["places"], places_n=len(pl["places"]), places_date=pl.get("date", "?"))
        except (OSError, ValueError, KeyError):
            pass
        pos = self.hub.position() if hasattr(self.hub, "position") else None
        if pos and not info["map"]:
            info["center"] = [pos[0], pos[1]]
        return info

    def _events(self):
        ev = getattr(self.hub, "events", None)
        if not ev:
            raise ValueError("the drive log needs the USB drive")
        return ev

    def drives(self):
        if not getattr(self.hub, "events", None):
            return []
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

    def replay(self, window="60", strong="1", plain="0", approach="0", drive="all"):
        rules = Rules(max(5, min(120, int(window))), strong == "1", plain == "1", approach == "1")
        return self._events().replay(rules, *self._range(drive))

    # ---- Share what it learned (no addresses, places or times: see EventLog.share_patterns)
    def share(self):
        ev = self._events()
        acc = ev.hit_accuracy(0, None)
        merged = {}                                         # your own learned gear is named after what it saw: one row
        for r in acc["rules"]:
            name = "Learned gear (your own)" if r["name"].startswith("Learned:") else r["name"]
            m = merged.setdefault(name, dict(r, name=name, alerts=0, hints=0, police=0, unmarked=0, **{"not": 0}))
            for f in ("alerts", "hints", "police", "not", "unmarked"):
                m[f] += r[f]
        for m in merged.values():
            n = m["police"] + m["not"]
            m["right"] = round(100.0 * m["police"] / n) if n else None
        acc["rules"] = safe_rows(merged.values())
        acc["versions"] = safe_rows(acc["versions"])
        enc = ev.accuracy(0, None, rename=lambda n: "Learned gear (your own)" if n.startswith("Learned:") else n)
        counts = ("encounters", "right", "wrong", "unknown", "hints", "guess_right", "guess_wrong")
        by_encounter = {
            "rules": safe_rows({k: r[k] for k in ("name", "version") + counts} for r in enc["rules"]),
            "versions": safe_rows({k: r[k] for k in ("name",) + counts} for r in enc["versions"]),
            **{k: enc[k] for k in ("police_marks", "not_marks", "guessed_marks", "seen_marks", "no_pi_alert",
                                   "no_detector_alert")},
        }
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
                "kind": "easyscreen-learned", "format": 1, "consent": CONSENT_VERSION, "box": box, "month": time.strftime("%Y-%m"),
                "pi": VERSION, "spotter": self.hub.sp.get("fw", ""), "state": self.cfg.area_state,
                "patterns": safe_rows(ev.share_patterns()),
                "accuracy": {k: acc[k] for k in ("rules", "versions", "police_marks", "not_marks", "pi_caught",
                                                  "detector_caught", "both_missed", "pi_only")},
                "encounter_accuracy": by_encounter,
            },
            "email": self.cfg.share_email,
        }

    def export(self, fmt, drive="all"):
        t0, t1 = self._range(drive)
        return self._events().export_csv(t0, t1) if fmt == "csv" else self._events().export_gpx(t0, t1)

    def mark(self, police, basis=None):
        n = self.call(self.hub.mark, police, basis)
        return {"message": "Saved as %s (%d things around counted). Thanks: that's how it learns." % (
            "police" if police else "not police", n)}

    def automatic(self):
        if not getattr(self.hub, "events", None):
            return {"available":False,"message":"Automatic learning needs USB storage"}
        return dict(self._events().automatic(), available=True)

    def automatic_share(self):
        # Separate from the older share payload, which includes month, state and box label.
        report = self._events().evidence.report(public=True)
        report["patterns"] = safe_rows(report["patterns"])
        report["consent"] = CONSENT_VERSION
        report["pi_version"] = VERSION
        fw = self.hub.sp.get("fw","")
        report["spotter_version"] = fw if re.fullmatch(r"\d+\.\d+\.\d+",fw) else "unknown"
        return {"data":report, "email":self.cfg.share_email,
                "archive_json":archive_export_json(report)}

    def automatic_review(self, source, signature, status):
        self._events().evidence.review(source,signature,status)
        return {"ok":True}

    def clear_automatic(self):
        self.call(lambda: self._events().clear_automatic())
        return {"ok":True}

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
                if (sec, key) == ("spotter", "port") and f["value"] not in f["choices"]:
                    f["choices"].append(f["value"])
            elif kind == "state":
                f["choices"] = [""] + list(web.STATES)
            fields.append(f)
        return {"fields": fields}

    def save_settings(self, form):
        self._not_busy()
        form = dict(form)
        if form.get("spotter.port") == self.cfg.spotter_port and form.get("spotter.port") not in ("auto", "off"):
            form.pop("spotter.port")  # preserve an existing explicitly configured serial port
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
        if do in ("restart", "reboot", "repair", "protect-on", "protect-off", "forget-rides"):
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

    # ---- Encrypted storage setup (runs outside this service; see setup_worker)
    def usb_setup_status(self):
        from . import setup_worker, usb_setup
        result = usb_setup.status()
        result["migration"] = usb_setup.migration_facts()
        job = setup_worker.settle(setup_worker.read_status())
        result["job"] = job
        result["backup_mounted"] = usb_setup.backup_mounted()
        if getattr(self, "setup_pending", False) and job and not job["running"]:
            self.maintenance_pending = self.setup_pending = False
        return result

    def usb_setup_action(self, form):
        from . import recovery, setup_worker, usb_setup
        action = form.get("action")
        with self.op_lock:
            self._not_busy()
            if self.maintenance_pending:
                raise ValueError("A restart or storage job is already pending")
            if getattr(self, "backups", None) and self.backups.running:
                raise ValueError("Wait for the backup to finish")
            if action == "mount-backup":
                usb_setup.mount_backup()
                return {"done": True}
            if action == "release-backup":
                usb_setup.release_backup()
                return {"done": True}
            if action == "mount-original":
                usb_setup.mount_original()
                return {"done": True}
            if action == "release-original":
                usb_setup.release_original()
                return {"done": True}
            if action not in setup_worker.ACTIONS:
                raise ValueError("Unknown storage action")
            if action == "new":
                usb_setup.check_request(form)          # reject mistakes before anything stops
            elif action == "restore":
                usb_setup.check_restore_request(form)
            elif action == "reconnect":
                recovery.check_reconnect_request(form)
            elif action == "import":
                recovery.check_import_request(form)
            self.maintenance_pending = self.setup_pending = True
            try:
                setup_worker.launch(form, self.conf_path)
            except BaseException:
                self.maintenance_pending = self.setup_pending = False
                raise
        return {"started": True}

    # ---- Update (one job at a time, in a thread; the page polls /api/job)
    def _not_busy(self):
        """Do not change or restart the service while a storage job is active."""
        if getattr(self, "hardware_test", None) and self.hardware_test.running:
            raise ValueError("Wait for the spare USB hardware test to finish")
        if getattr(self, "computer_migration", None) and self.computer_migration.running:
            raise ValueError("Wait for the computer backup operation to finish")
        if self.backups.running:
            raise ValueError("A USB backup is running; wait until it finishes")
        if self.job["running"]:
            raise ValueError("an update is running; try again when it's done")

    def start_job(self, kind, parts=()):
        with self.op_lock:                                  # two taps on Install: only one job
            self._not_busy()
            self.job = {"kind": kind, "running": True, "lines": [], "result": None, "error": "", "note": ""}
        threading.Thread(target=self._job, args=(kind, list(parts)), daemon=True).start()
        return {"started": kind}

    def setup_info(self):
        root = self.usb_root()
        inventory = self.setup.inventory(root)
        return {"setup": self.setup.data, "states": maps.STATE_NAMES,
                "inventory": inventory, "missing": self.setup.missing(root, inventory),
                "usb": bool(root), "home": self.cfg.area_state, "job": self.job,
                "protected": bool(self.persist.active)}

    def system_health(self):
        s = self.status()
        s["hardware"] = diagnostics.hardware(self.storage)
        s["setup"] = self.setup_info()
        s["logging"] = bool(getattr(self.hub, "events", None))
        return s

    def diagnostic_report(self):
        # Deliberately omit network names, addresses, paths, location, and raw log messages.
        s = self.system_health()
        return {"version": s["version"], "protected": s["protected"], "hardware": s["hardware"],
                "health": [{"name": h["name"], "state": h["state"]} for h in s["health"]],
                "logging": s["logging"], "data": s["setup"]["inventory"],
                "tasks": {k: v["status"] for k, v in self.setup.data["tasks"].items()}}

    def prepare_data(self, form):
        a, b = provision.states(form.get("maps", [])), provision.states(form.get("channels", []))
        refresh = form.get("refresh", [])
        allowed = ["map:" + st for st in a] + ["places:" + st for st in a] + ["channels:" + st for st in b]
        if not isinstance(refresh, list) or any(k not in allowed for k in refresh):
            raise ValueError("Invalid refresh selection")
        with self.op_lock:
            self._not_busy()
            self.setup.select(a, b)
            self.job = {"kind": "prepare", "running": True, "lines": [], "result": None, "error": "", "note": ""}
            threading.Thread(target=self._prepare_job, args=(a, b, refresh), daemon=True).start()
        return {"started": "prepare"}

    def _prepare_job(self, a, b, refresh):
        try:
            self._prepare(a, b, refresh)
        except Exception as e:
            self.job["error"] = str(e)
            self._say("Preparation failed: " + str(e))
        finally:
            self.job["running"] = False

    def _prepare(self, a, b, refresh):
        failed = []

        def stage(key, fn):
            self.setup.task(key, "running")
            self.job["progress"] = {"task": key, "percent": None}
            try:
                fn()
            except Exception as e:
                failed.append(key)
                self.setup.task(key, "failed", str(e))
                self._say("%s failed: %s" % (key, e))
            else:
                self.setup.task(key, "done")

        # Keep validated maps, including after a failed location request.
        for st in a:
            for kind, valid, fn in (
                ("map", maps.valid_map(self.map_file(st)), self._build_map),
                ("places", provision.valid_places(self.places_file(st)), self._build_places),
            ):
                key = kind + ":" + st
                if valid and key not in refresh:
                    self.setup.task(key, "done")
                else:
                    stage(key, lambda fn=fn, st=st: fn(st))
        pending = [st for st in b if not provision.valid_freq(self.cfg.freqs_dir, st) or "channels:" + st in refresh]
        for st in b:
            self.setup.task("channels:" + st, "running" if st in pending else "done")
        if pending:
            self.job["progress"] = {"task": "FCC: " + ", ".join(pending), "percent": None}
            try:
                root = self.usb_root()
                if not root:
                    raise IOError("Connect USB storage to hold the temporary FCC archive")
                built = provision.download_channels(self.cfg, self.persist, pending, root, self._say)
                self.call(lambda: self.sdrs.apply(self.area.manual()))
            except Exception as e:
                for st in pending:
                    self.setup.task("channels:" + st, "failed", str(e))
                    failed.append("channels:" + st)
                self._say("FCC download failed: " + str(e))
            else:
                for st in pending:
                    if st in built:
                        self.setup.task("channels:" + st, "done")
                    else:
                        failed.append("channels:" + st)
                        self.setup.task("channels:" + st, "failed", "FCC source contained no valid data for this state")
        self.job["progress"] = None
        if failed:
            self.job["error"] = "Retry failed stages: " + ", ".join(failed)
        else:
            self.job["note"] = "All selected data is ready."

    def finish_setup(self, protect):
        self._not_busy()
        if not self.cfg.web_password:
            raise ValueError("Set the web password first")
        checked = self.setup.data.get("update_check", {})
        if checked.get("version") != VERSION or checked.get("branch") != self.cfg.branch or checked.get("pi_pending"):
            raise ValueError("Check software updates (and install any Pi program update) before finishing setup.")
        missing = self.setup.missing(self.usb_root())
        if missing:
            raise ValueError("Prepare selected data first: " + ", ".join(missing))
        down = health.down(self.call(lambda: health.check(self.hub, self.link, self.reader, self.sdrs,
                                                           self.gps, self.storage, self.cfg)))
        if down:
            raise ValueError("Resolve equipment warnings first: " + ", ".join(down))
        self.setup.data["protect"] = bool(protect)
        if protect and not self.persist.active:
            # Persist pending finalization before changing overlay mode. After reboot,
            # verify the same readiness checks before marking complete.
            self.setup.data["complete"] = False
            self.setup.save()
            return self.action("protect-on")
        self.setup.data["complete"] = True
        self.setup.save()
        return {"message": "Setup complete. Your selected data and equipment passed the readiness checks."}

    def _build_map(self, st):
        d = self.usb_root()
        if not st or not d:
            raise IOError("needs your state (Settings) and the USB drive")
        self._say("Finding %s's outline..." % maps.STATE_NAMES.get(st, st))
        bbox = maps.state_bbox(st)
        self._say("  %.3f, %.3f to %.3f, %.3f" % bbox)
        url = maps.latest_build()
        self._say("Cutting %s out of %s (to zoom %d)..." % (st, url.rsplit("/", 1)[1], maps.MAXZOOM))
        last = [0]

        def prog(done, total):
            pct = int(done * 100 / max(1, total))
            self.job["progress"] = {"task": "Map: " + st, "percent": pct}
            if pct >= last[0] + 5 or done == total:
                last[0] = pct
                self._say("  %d%% (%d of %d map tiles)" % (pct, done, total))
        out = os.path.join(d, "%s.pmtiles" % st)
        try:
            maps.extract(maps.http_range(url), bbox, out, progress=prog)
        except Exception:
            if self.usb_root() == d:
                try:
                    os.unlink(out + ".part")
                except OSError:
                    pass
            raise
        self._say("Map for %s saved." % st)

    def _build_places(self, st):
        path = self.places_file(st)
        if not path:
            raise IOError("USB drive is required")
        self._say("Location data for %s from OpenStreetMap..." % st)
        pl = maps.fetch_places(st, say=self._say)
        if self.places_file(st) != path:
            raise IOError("USB drive disconnected")
        provision.atomic_json(path, {"date": time.strftime("%Y-%m-%d"), "places": pl})
        self._say("  %d police stations, %d plate readers." % (sum(p["k"] == "police" for p in pl), sum(p["k"] == "alpr" for p in pl)))
        self.job["note"] = "Data saved: open the Map or System Health tab."

    def _say(self, line):
        self.job["lines"] = (self.job["lines"] + [line])[-60:]
        log.info("update: %s", line)

    def _flash_spotter_job(self, name, chip):
        self._say("%s firmware: downloading..." % name)
        img = self.updater.spotter_image(chip)
        paused = False
        try:
            port = self.reader.pause(five=chip == "esp32c5")     # raises if the port isn't confirmed closed
            paused = True
            if not port:
                raise IOError("no Spotter on USB")
            self._say("Flashing the %s on %s (erases it first, about a minute)..." % (name, port))
            flash_spotter(port, img, lambda l: self._say("  " + l) if ("%" in l or "Hash" in l or "Erasing" in l or "Hard" in l) else None,
                          chip=chip)
            self._say("  %s flashed." % name)
        finally:
            if paused:
                self.reader.resume()
            os.remove(img)

    def _job(self, kind, parts):
        try:
            if kind == "check":
                self._say("Checking GitHub (%s, branch %s)..." % (self.cfg.repo, self.cfg.branch))
                five = self.reader.five
                self.job["result"] = self.updater.check(self.hub.sp["fw"],
                                                        self.hub.sp5 if five and five.path else None)
                self.setup.data["update_check"] = {"version": VERSION, "branch": self.cfg.branch,
                    "pi_pending": self.job["result"]["pi"]["update"], "at": int(time.time())}
                self.setup.save()
                self._say("Done.")
            else:
                restart, failed = False, []
                def channels():
                    self._say("Radio channels...")
                    n = self.updater.install_channels()
                    self._say("  %d file(s) saved." % n)
                    c = self.call(self.hub.load_community, self.cfg.community_path)
                    if c:
                        self._say("  Community list: %d police gear patterns." % c)
                    self.call(lambda: self.sdrs.apply(self.area.manual()))
                def program():
                    nonlocal restart
                    self._say("Pi program...")
                    n = self.updater.install_pi()
                    self._say("  %d file(s) installed; the previous version is kept in case this one fails." % n)
                    notice = self.updater.storage_dependency_notice() if hasattr(self.updater, "storage_dependency_notice") else ""
                    if notice:
                        self._say(notice)
                    restart = True
                # Each item on its own: one that fails (a dead Spotter) doesn't stop the others. The Pi program goes last,
                # because installing it ends with a restart.
                steps = [("channels", "Radio channels", channels),
                         ("spotter", "Spotter", lambda: self._flash_spotter_job("Spotter", "esp32")),
                         ("spotter5", "5 GHz Spotter", lambda: self._flash_spotter_job("5 GHz Spotter", "esp32c5")),
                         # legacy Update button: the same independent tasks
                         ("map", "Map", lambda: self._prepare([self.cfg.area_state], [], [])),
                         ("places", "Location data",
                          lambda: self._prepare([self.cfg.area_state], [], ["places:" + self.cfg.area_state])),
                         ("pi", "Pi program", program)]
                for key, label, step in steps:
                    if key not in parts:
                        continue
                    try:
                        step()
                    except Exception as e:
                        log.warning("update: %s failed: %s", label, e)
                        self._say("Failed: %s: %s" % (label, e))
                        failed.append("%s: %s" % (label, e))
                if failed:
                    self.job["error"] = "Not installed: " + "; ".join(failed)
                if restart:
                    if self.persist.active:
                        self.job["note"] = "The Pi reboots to activate the update with SD protection still enabled. Reopen this page in about a minute."
                        self.later(3, ["systemctl", "reboot"])
                    else:
                        self.job["note"] = "The Pi box restarts in a few seconds with the new version; reload this page in about 15 s."
                        self.later(3, ["systemctl", "restart", "easyscreen-pi"])
        except Exception as e:
            self.job["error"] = str(e)
            self._say("Failed: %s" % e)
        finally:
            self.job["running"] = False
