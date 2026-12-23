"""An optional USB GPS puck, read directly (NMEA). No gpsd: its auto-detection opens every USB-serial chip it knows,
the Spotter's too, and opening that port resets the Spotter.

The puck: the first /dev/serial/by-id entry naming u-blox / GPS / GNSS, else a /dev/ttyACM* port (most u-blox 7/8
pucks), never the Spotter's. Speed (distance driven) goes to the hub, the position to the area picker."""
import glob, logging, math, os, threading, time

log = logging.getLogger("gps")
_HINTS = ("u-blox", "ublox", "gps", "gnss", "1546")


def find_port(setting="auto", avoid=None):
    if setting not in ("", "auto"):
        return None if setting == "off" else setting
    ports = avoid if isinstance(avoid, (list, tuple)) else [avoid]
    taken = {os.path.realpath(p) for p in ports if p}      # by-id names and /dev/ttyACM* can be the same port
    for p in sorted(glob.glob("/dev/serial/by-id/*")):
        if any(h in p.lower() for h in _HINTS) and os.path.realpath(p) not in taken:
            return p
    for p in sorted(glob.glob("/dev/ttyACM*")):
        if os.path.realpath(p) not in taken:
            return p
    return None


def _deg(v, hemi, max_deg):
    """ddmm.mmmm (or dddmm.mmmm) and N/S/E/W -> signed degrees; None for anything a real fix can't be."""
    if hemi not in (("N", "S") if max_deg == 90 else ("E", "W")):
        return None
    try:
        x = float(v)
    except ValueError:
        return None
    if not math.isfinite(x) or x < 0:
        return None
    d = int(x // 100)
    m = x - d * 100
    if m >= 60:
        return None
    r = d + m / 60
    if r > max_deg:
        return None
    return -r if hemi in ("S", "W") else r


def parse_rmc(line):
    """(lat, lon, m/s) from a $..RMC sentence with a valid fix, else None."""
    line = line.strip()
    if not line.startswith("$") or line[3:6] != "RMC":
        return None
    body = line[1:].split("*")[0]
    if "*" in line:                                   # checksum, when there is one
        try:
            want = int(line.split("*")[1][:2], 16)
        except ValueError:
            return None
        got = 0
        for ch in body:
            got ^= ord(ch)
        if got != want:
            return None
    f = body.split(",")
    if len(f) < 8 or f[2] != "A":
        return None
    lat, lon = _deg(f[3], f[4], 90), _deg(f[5], f[6], 180)
    if lat is None or lon is None:
        return None
    try:
        mps = float(f[7]) * 0.514444 if f[7] else None
    except ValueError:
        mps = None
    if mps is not None and not (math.isfinite(mps) and 0 <= mps < 150):
        mps = None
    return lat, lon, mps


class Gps:
    def __init__(self, on_fix=None, setting="auto", avoid=lambda: None):
        self.on_fix = on_fix or (lambda lat, lon, mps: None)   # called from the GPS thread
        self.setting, self.avoid = setting, avoid
        self.lat = self.lon = None
        self.t = 0.0
        self.bad = 0                         # sentences that could not be used
        self.port = None                     # the puck's port while it's open
        self.stop = threading.Event()

    def feed(self, line):
        r = parse_rmc(line)
        if r:
            self.lat, self.lon, mps = r
            self.t = time.time()
            self.on_fix(self.lat, self.lon, mps)

    def start(self):
        if self.setting == "off":
            return
        threading.Thread(target=self._run, name="gps", daemon=True).start()

    def _run(self):
        import serial
        said = False
        while not self.stop.is_set():
            path = find_port(self.setting, self.avoid())
            if not path:
                if not said:
                    log.info("no GPS puck (optional): plug one in to follow your position")
                    said = True
                time.sleep(10)
                continue
            try:
                s = serial.Serial()
                s.port, s.baudrate, s.timeout = path, 9600, 1.0
                s.dtr = s.rts = False
                s.open()
            except Exception as e:
                if not said:
                    log.info("GPS on %s can't be opened: %s", path, e)
                    said = True
                time.sleep(10)
                continue
            log.info("GPS puck on %s", path)
            self.port = path
            said, buf = False, b""
            try:
                while not self.stop.is_set():
                    chunk = s.read(256)
                    if not chunk:
                        continue
                    buf += chunk
                    while b"\n" in buf:
                        line, buf = buf.split(b"\n", 1)
                        try:
                            self.feed(line.decode(errors="replace"))
                        except Exception as e:           # one bad sentence never drops the puck's port
                            self.bad += 1
                            log.debug("GPS: bad sentence (%s)", e)
                    if len(buf) > 2048:
                        buf = b""
            except Exception as e:
                log.info("GPS link lost: %s", e)
            self.port = None
            try:
                s.close()
            except Exception:
                pass
            time.sleep(3)
