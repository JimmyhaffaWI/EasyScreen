"""Settings: /etc/easyscreen-pi.conf (see pi/easyscreen-pi.conf for every option). Missing ones use these defaults."""
import configparser, json, os

DEFAULTS = {
    "box": {
        "label": "",                 # shown on the display; empty: the Spotter's own name ("Spotter")
        "state": "/var/lib/easyscreen-pi/state.json",
        # yes: right after the first pairing with the display, make the SD card read-only (overlay) and restart, so the
        # car cutting power can't damage it. Set by the installer page's Pi setup; off for a hand install.
        "auto_protect": "no",
    },
    "spotter": {
        "port": "auto",              # auto: the first CP210x / CH340 USB serial port; or e.g. /dev/ttyUSB0; "off": no Spotter
        "heartbeat_s": "5",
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
        self.display_address = g("display", "address")
        self.auto_pair = g("display", "auto_pair").lower() in ("yes", "true", "1", "on")
        self.auto_protect = g("box", "auto_protect").lower() in ("yes", "true", "1", "on")
        self.name_suffix = g("display", "name_suffix")

    def sweep_range(self):
        """(lo, hi) in Hz covering every band and neighbour, with a little room."""
        edges = []
        for b in self.bands:
            edges += [b.lo, b.hi] + (list(b.neighbour) if b.neighbour else [])
        return (min(edges) - 1e6, max(edges) + 1e6) if edges else (None, None)

    # The display address found by `easyscreen-pi pair`, kept between runs.
    def load_state(self):
        try:
            with open(self.state_path) as f:
                return json.load(f)
        except (OSError, ValueError):
            return {}

    def save_state(self, st):
        os.makedirs(os.path.dirname(self.state_path), exist_ok=True)
        tmp = self.state_path + ".tmp"
        with open(tmp, "w") as f:
            json.dump(st, f)
        os.replace(tmp, self.state_path)
