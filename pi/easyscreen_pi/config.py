"""Settings: /etc/easyscreen-pi.conf (see pi/easyscreen-pi.conf for every option). Missing ones use these defaults."""
import configparser, json, logging, os

log = logging.getLogger("config")

DEFAULT_SHARE_EMAIL = "easyscreenpi@outlook.com"

DEFAULTS = {
    "box": {
        "label": "",                 # shown on the display; empty: the Spotter's own name ("Spotter")
        "state": "/var/lib/easyscreen-pi/state.json",
        # Default choice in the first-run wizard. Never protect/reboot merely because a display was paired.
        "auto_protect": "no",
        "usb_expected": "yes",      # no: storage features intentionally not configured
        # Where things that must survive the read-only SD card go (the ride-along list). auto: the boot partition
        # (/boot/firmware/easyscreen) when it's writable, else /var/lib/easyscreen-pi.
        "data_dir": "auto",
    },
    # The local public-safety radio channels (pi/freqs/<state>.json.gz, from the FCC's license database).
    "area": {
        "state": "",                 # two letters, e.g. WI; empty: no local channels (or GPS only)
        "counties": "",              # e.g. Dane  or  Dane, Rock; empty: the whole state
        "gps": "auto",               # auto: with a GPS fix, the channels within radius_km of you (follows you); off
        "gps_port": "auto",          # auto: a u-blox / GPS USB puck (ttyACM); or a path like /dev/ttyACM0; off
        "radius_km": "40",
        "police_only": "no",         # yes: skip channels licensed to non-police names (county / state shared systems!)
        "freqs_dir": "/opt/easyscreen-pi/freqs",
    },
    "spotter": {
        "port": "auto",              # auto: the first CP210x / CH340 USB serial port; or e.g. /dev/ttyUSB0; "off": no Spotter
        "port2": "auto",             # a second Spotter for 5 GHz (ESP32-C5), if one is plugged in; "off": never
        "heartbeat_s": "0",          # 0: none (Spotter 0.2.0+ talks only to the Pi anyway)
    },
    "sdr": {
        "enabled": "auto",           # auto: use an RTL-SDR if one is plugged in; "off": never
        "gain": "40",                # dB; "auto" for the tuner's automatic gain (makes the baseline drift: not recommended)
        "ppm": "0",
        "bin_khz": "50",
        "threshold_db": "10",        # how far above its usual level a band must rise to count
        "min_width_khz": "150",      # default burst width for a band without its own min_width_khz
        "hold_s": "20",              # a hit stays this long after the last sweep that saw it
        "bands": "band14_ul, ps700, ps800",
        # A second RTL-SDR (device 1) watches the local VHF or UHF channels (whichever has more police channels, or
        # set second_band). Device numbers or serials (rtl_eeprom -s) as rtl_power -d takes them.
        "dongles": "1",
        "device0": "0",
        "device1": "1",
        "second_band": "auto",       # auto, vhf or uhf
        "bin_khz_second": "12.5",
    },
    # A band: lo/hi in MHz, cat and score as in the protocol (best >= 70 alerts on its own; none of these do), the rule
    # text the display shows, and an optional neighbour band: when the neighbour is hotter, the energy is put down to
    # it (your own phone on Band 13 right next to Band 14, for example) and not counted.
    # min_width_khz / confirm: per band (LTE bursts are wide; a P25 radio is one 12.5 kHz channel and may key up for
    # only a couple of seconds, so radio bands take one bin and one sweep).
    "band:band14_ul": {"lo": "788", "hi": "798", "cat": "L", "score": "50", "rule": "Band 14 uplink (FirstNet / AT&T)",
                       "neighbour": "777-787", "min_width_khz": "150", "confirm": "2"},
    "band:ps700": {"lo": "799", "hi": "805", "cat": "P", "score": "60", "rule": "700 MHz public-safety radio TX",
                   "neighbour": "790-798", "min_width_khz": "25", "confirm": "1"},
    "band:ps800": {"lo": "806", "hi": "813.5", "cat": "P", "score": "60", "rule": "800 MHz public-safety radio TX",
                   "neighbour": "817-824", "min_width_khz": "25", "confirm": "1"},
    # The phone page (web.py): http://easyscreen-pi.local . password: a PBKDF2 hash (the installer page makes it from
    # the Pi password; `sudo easyscreen-pi web-password` sets a new one). Empty: the page can't be logged into.
    "web": {
        "port": "80",
        "password": "",
    },
    # Updates from the phone page (never by themselves): the GitHub repository and branch.
    # Share what it learned (Learn tab): the anonymous file goes by email to whoever keeps the community list.
    "learning": {"enabled": "yes", "min_strength": "5", "k_tolerance_mhz": "5"},
    "share": {
        "email": "",                 # where the Email button sends it; empty: DEFAULT_SHARE_EMAIL
    },
    "update": {
        "repo": "JimmyhaffaWI/EasyScreen",
        "branch": "main",
    },
    "display": {
        "address": "",               # the display's Bluetooth address; empty: the saved one, else the first "...Display"
        "name_suffix": "Display",    # what the display's Bluetooth name ends with ("R8W@Display", "Uniden Display")
        # yes: while no display is paired, the service pairs with the first one it finds in pairing mode
        # (Menu > Pair phone), so no `easyscreen-pi pair` is needed.
        "auto_pair": "yes",
    },
}


class Band:
    def __init__(self, name, sec, min_width_hz=150e3, confirm=2):
        self.name = name
        # channels: exact transmit frequencies (MHz) of a known radio system. Only those count; lo/hi default to them.
        ch = [x.strip() for x in sec.get("channels", "").replace("\n", ",").split(",") if x.strip()]
        self.channels = sorted(float(x) * 1e6 for x in ch)
        lo = sec.get("lo", "").strip() or (str(self.channels[0] / 1e6 - 0.05) if self.channels else "0")
        hi = sec.get("hi", "").strip() or (str(self.channels[-1] / 1e6 + 0.05) if self.channels else "0")
        self.lo, self.hi = float(lo) * 1e6, float(hi) * 1e6
        self.cat, self.score, self.rule = sec.get("cat", "L"), int(sec.get("score", "50")), sec.get("rule", name)
        nb = sec.get("neighbour", "").strip()
        self.neighbour = tuple(float(x) * 1e6 for x in nb.split("-")) if nb else None
        self.min_width_hz = float(sec["min_width_khz"]) * 1e3 if sec.get("min_width_khz", "").strip() else min_width_hz
        self.confirm = max(1, min(3, int(sec.get("confirm", "").strip() or confirm)))


class Config:
    def __init__(self, path=None):
        cp = configparser.ConfigParser(interpolation=None)
        cp.read_dict(DEFAULTS)
        if path and os.path.exists(path):
            cp.read(path)
        self.cp = cp
        g = lambda s, k: cp.get(s, k).strip()
        self.label = g("box", "label")
        self.state_path = g("box", "state")
        self.spotter_port = g("spotter", "port")
        self.spotter_port2 = g("spotter", "port2")
        self.heartbeat_s = float(g("spotter", "heartbeat_s"))
        self.sdr_enabled = g("sdr", "enabled").lower()
        self.gain = g("sdr", "gain")
        self.ppm = int(g("sdr", "ppm"))
        self.bin_hz = float(g("sdr", "bin_khz")) * 1e3
        self.threshold_db = float(g("sdr", "threshold_db"))
        self.min_width_hz = float(g("sdr", "min_width_khz")) * 1e3
        self.hold_s = float(g("sdr", "hold_s"))
        self.bands = []
        for n in [x.strip() for x in g("sdr", "bands").split(",") if x.strip()]:
            if cp.has_section("band:" + n):
                self.bands.append(Band(n, cp["band:" + n], self.min_width_hz))
        self.dongles = int(g("sdr", "dongles") or "1")
        self.devices = [g("sdr", "device0"), g("sdr", "device1")]
        self.second_band = g("sdr", "second_band").lower()
        self.bin2_hz = float(g("sdr", "bin_khz_second")) * 1e3
        self.data_dir_setting = g("box", "data_dir")
        self.area_state = g("area", "state").upper()
        self.area_counties = [c.strip() for c in g("area", "counties").split(",") if c.strip()]
        self.area_gps = g("area", "gps").lower()
        self.gps_port = "off" if self.area_gps == "off" else g("area", "gps_port")
        self.radius_km = float(g("area", "radius_km"))
        self.police_only = g("area", "police_only").lower() in ("yes", "true", "1", "on")
        self.freqs_dir = g("area", "freqs_dir")
        self.web_port = int(g("web", "port") or "80")
        self.web_password = g("web", "password")
        self.repo = g("update", "repo")
        self.branch = g("update", "branch")
        self.persist = None                  # set by the service: saves that survive the read-only SD card
        self.display_address = g("display", "address")
        self.auto_pair = g("display", "auto_pair").lower() in ("yes", "true", "1", "on")
        self.usb_expected = g("box", "usb_expected").lower() in ("yes", "true", "1", "on")
        self.auto_protect = g("box", "auto_protect").lower() in ("yes", "true", "1", "on")
        self.name_suffix = g("display", "name_suffix")
        # Empty counts as unset, so boxes with an older conf file get the default too. Nothing is sent by itself.
        self.share_email = g("share", "email") or DEFAULT_SHARE_EMAIL
        self.auto_learning = g("learning", "enabled").lower() in ("yes","true","1","on")
        self.auto_strength = max(1,min(8,int(g("learning", "min_strength"))))
        self.auto_k_tol = max(0,min(10,int(g("learning", "k_tolerance_mhz"))))
        self.community_path = os.path.join(self.freqs_dir, "learned.json")   # pi/community/learned.json, with the channels

    def data_dir(self):
        """A folder that survives the read-only (overlay) SD card if possible."""
        cands = [self.data_dir_setting] if self.data_dir_setting not in ("", "auto") else \
            ["/boot/firmware/easyscreen", os.path.dirname(self.state_path)]
        for d in cands:
            try:
                os.makedirs(d, exist_ok=True)
                t = os.path.join(d, ".w")
                with open(t, "w") as f:
                    f.write("1")
                os.remove(t)
                return d
            except OSError:
                continue
        return None

    def sweep_range(self, bands=None):
        """(lo, hi) in Hz covering the bands (default: every [sdr] band) and their neighbours, with a little room."""
        edges = []
        for b in (self.bands if bands is None else bands):
            edges += [b.lo, b.hi] + (list(b.neighbour) if b.neighbour else [])
        return (min(edges) - 1e6, max(edges) + 1e6) if edges else (None, None)

    # The display address found by `easyscreen-pi pair`, kept between runs.
    def load_state(self):
        """The saved state, always a dict of known keys with the right types ({} if the file is missing or damaged)."""
        try:
            with open(self.state_path) as f:
                st = json.load(f)
        except (OSError, ValueError):
            return {}
        if not isinstance(st, dict):
            log.warning("%s is not a settings object; ignoring it", self.state_path)
            return {}
        out = {k: v for k, v in st.items() if isinstance(k, str) and isinstance(v, (str, int, float, bool, list, dict))}
        if not isinstance(out.get("display", ""), str):           # the paired display's address: text or nothing
            out.pop("display")
        return out

    def save_state(self, st):
        if self.persist:
            self.persist.write(self.state_path, json.dumps(st))
            return
        os.makedirs(os.path.dirname(self.state_path), exist_ok=True)
        tmp = self.state_path + ".tmp"
        with open(tmp, "w") as f:
            json.dump(st, f)
        os.replace(tmp, self.state_path)
