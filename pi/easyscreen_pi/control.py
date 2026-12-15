"""What the phone page (web.py) can see and do in the running service. Called from the web server's threads; anything
that touches the service's state runs on its event loop (call)."""
import asyncio, logging, os, re, subprocess, threading, time

from . import VERSION, netinfo, web
from .updater import Updater, flash_spotter

log = logging.getLogger("control")
NM_DIR = "/etc/NetworkManager/system-connections"


class App:
    def __init__(self, cfg, conf_path, loop, hub, area, sdrs, link, reader, gps, persist, updater=None, run=None):
        self.cfg, self.conf_path, self.loop = cfg, conf_path, loop
        self.hub, self.area, self.sdrs, self.link, self.reader, self.gps = hub, area, sdrs, link, reader, gps
        self.persist = persist
        self.updater = updater or Updater(cfg, persist)
        self.run = run or (lambda cmd, **kw: subprocess.run(cmd, capture_output=True, text=True, timeout=60, **kw))
        self.sessions = {}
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
            "hits": [{"rule": x.rule, "name": x.name, "score": x.score, "rssi": x.rssi, "ago": int(now - x.last)} for x in shown],
        }

    def status(self):
        s = self.call(self._status)
        s["net"] = netinfo.current()
        s["protected"] = bool(self.persist and self.persist.active)
        return s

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
    def start_job(self, kind, parts=()):
        if self.job["running"]:
            raise ValueError("an update job is already running")
        self.job = {"kind": kind, "running": True, "lines": [], "result": None, "error": "", "note": ""}
        threading.Thread(target=self._job, args=(kind, list(parts)), daemon=True).start()
        return {"started": kind}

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
                    self.call(lambda: self.sdrs.apply(self.area.manual()))
                if "spotter" in parts:
                    self._say("Spotter firmware: downloading...")
                    img = self.updater.spotter_image()
                    port = self.reader.pause()
                    try:
                        if not port:
                            raise IOError("no Spotter on USB")
                        self._say("Flashing the Spotter on %s (erases it first, about a minute)..." % port)
                        flash_spotter(port, img, lambda l: self._say("  " + l) if ("%" in l or "Hash" in l or "Erasing" in l or "Hard" in l) else None)
                        self._say("  Spotter flashed.")
                    finally:
                        self.reader.resume()
                        os.remove(img)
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
