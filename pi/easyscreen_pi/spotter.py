"""The Spotter on USB: read its lines (it has no other link: Spotter 0.2.0+). Older Spotters (0.1.2) linked to the
display themselves unless told "hub" every few seconds: set [spotter] heartbeat_s = 5 for one of those."""
import glob, logging, threading, time
from . import protocol

log = logging.getLogger("spotter")
HELLO_RETRY_S = 5
STARTUP_TIMEOUT_S = 30
QUIET_PROBE_S = 35      # normal Spotter status interval is 30 seconds
QUIET_TIMEOUT_S = 75

# USB-serial chips used on ESP32 dev boards: CP210x (Silicon Labs), CH340/CH9102 (QinHeng / WCH), FTDI.
_HINTS = ("cp210", "silicon_labs", "ch340", "ch341", "ch9102", "1a86", "qinheng", "wch", "ftdi", "usb-serial", "uart")


_GPS = ("u-blox", "ublox", "gps", "gnss", "1546")     # a GPS puck (gps.py) is never the Spotter


def find_port(setting):
    if setting not in ("", "auto"):
        return setting
    for p in sorted(glob.glob("/dev/serial/by-id/*")):
        low = p.lower()
        if any(h in low for h in _HINTS) and not any(h in low for h in _GPS):
            return p
    for p in sorted(glob.glob("/dev/ttyUSB*")):        # ESP32 boards: CP210x / CH340 -> ttyUSB (ttyACM is the GPS)
        return p
    return None


class SpotterReader:
    """Reads lines in a thread and hands them to on_line(line) (called from that thread). Reopens the port when the
    Spotter is unplugged and comes back."""

    def __init__(self, port_setting, heartbeat_s, on_line, on_state=None):
        self.setting, self.hb, self.on_line, self.on_state = port_setting, heartbeat_s, on_line, on_state or (lambda up: None)
        self.ser = None
        self.path = None                                  # the port in use (the GPS finder stays off it)
        self.lock = threading.Lock()
        self.stop = threading.Event()
        self.paused = threading.Event()                    # set: the port is left alone (the Pi is flashing the Spotter)
        self.closed = threading.Event()
        self.thread = None
        self.last_valid = None
        self.recovery_attempts = 0
        self.connection_ready = False

    def diagnostics(self):
        """USB enumeration is not proof that the ESP32 is communicating."""
        age = None if self.last_valid is None else int(max(0, time.monotonic() - self.last_valid))
        ready = self.connection_ready and bool(self.path) and not self.paused.is_set()
        working = ready and age is not None and age < QUIET_TIMEOUT_S
        if self.setting == "off":
            state = "off"
        elif self.paused.is_set():
            state = "paused"
        elif working:
            state = "working"
        elif self.recovery_attempts:
            state = "recovering"
        elif self.path:
            state = "connecting"
        else:
            state = "not found"
        return {"state": state, "up": working, "recovery_attempts": self.recovery_attempts, "last_valid_s": age}

    @staticmethod
    def _valid(line):
        kind, f = protocol.parse(line)
        # Boot/debug messages are not confirmation that the sensor is alive.
        if kind == "I":
            return bool(f[1])
        try:
            if kind == "S":
                return all(int(x) >= 0 for x in f[1:5])
            if kind == "H":
                score, best, rssi = map(int, f[4:7])
                return f[1] in ("b", "w") and bool(f[2]) and 0 <= score <= 100 and 0 <= best <= 100 and -127 <= rssi <= 0
            if kind == "G":
                return f[1] in ("b", "w") and bool(f[2])
            if kind == "U":
                return f[1] in ("b", "w") and bool(f[2]) and -127 <= int(f[3]) <= 0
        except (ValueError, TypeError):
            pass
        return False

    def start(self):
        if self.setting == "off":
            log.info("Spotter off")
            return
        self.thread = threading.Thread(target=self._run, name="spotter", daemon=True)
        self.thread.start()

    def pause(self, timeout=5.0):
        """Close the port and leave it alone until resume() (for esptool). Returns the port it was using. Raises
        IOError (and stays un-paused) if the reader doesn't confirm the port is closed in time: nothing may flash then."""
        port = self.path or find_port(self.setting)
        self.closed.clear()
        self.paused.set()
        if self.thread is None or not self.thread.is_alive():
            return port                                    # no reader running: nothing holds the port
        if not self.closed.wait(timeout):
            self.paused.clear()
            raise IOError("the Spotter's port didn't close within %d s, so nothing was flashed; try again" % timeout)
        return port

    def resume(self):
        self.paused.clear()

    def send(self, text):
        with self.lock:
            if self.ser:
                try:
                    self.ser.write((text + "\n").encode())
                except Exception as e:
                    log.warning("write failed: %s", e)

    def _open(self, path):
        import serial
        s = serial.Serial()
        s.port, s.baudrate, s.timeout = path, 115200, 0.5
        s.write_timeout = 0.5
        # Keep the auto-reset lines released: DTR/RTS held low would keep the ESP32 in reset or in its bootloader.
        s.dtr = False
        s.rts = False
        s.open()
        return s

    def _run(self):
        said_missing = False
        last_open_error = None
        while not self.stop.is_set():
            if self.paused.is_set():
                self.closed.set()
                time.sleep(0.5)
                continue
            path = find_port(self.setting)
            if not path:
                if not said_missing:
                    log.info("no Spotter on USB (looking every 5 s)")
                    said_missing = True
                self.paused.wait(5)
                continue
            try:
                ser = self._open(path)
            except Exception as e:
                if str(e) != last_open_error:
                    last_open_error = str(e)
                    log.warning("can't open %s: %s (retrying every 5 s)", path, e)
                    said_missing = True
                self.paused.wait(5)
                continue
            said_missing = False
            last_open_error = None
            log.info("Spotter on %s", path)
            self.connection_ready = False
            self.path = path
            with self.lock:
                self.ser = ser
            self.on_state(True)
            buf, next_hb = b"", 0.0
            opened = time.monotonic()
            last = None
            hello_at = opened + 1.5
            first_hello = True
            try:
                while not self.stop.is_set() and not self.paused.is_set():
                    now = time.monotonic()
                    silence = now - (last if last is not None else opened)
                    if silence >= (QUIET_TIMEOUT_S if last is not None else STARTUP_TIMEOUT_S):
                        self.recovery_attempts += 1
                        log.warning("Spotter not responding on %s, reopening (attempt %d)", path, self.recovery_attempts)
                        break
                    if now >= hello_at and (first_hello or last is None or silence >= QUIET_PROBE_S):
                        self.send("hello")
                        first_hello = False
                        hello_at = now + HELLO_RETRY_S
                    if self.hb > 0 and now >= next_hb:
                        self.send("hub")
                        next_hb = time.monotonic() + self.hb
                    chunk = ser.read(256)
                    if not chunk:
                        continue
                    buf += chunk
                    while b"\n" in buf:
                        line, buf = buf.split(b"\n", 1)
                        line = line.decode(errors="replace").strip("\r")
                        if line:
                            if self._valid(line):
                                self.last_valid = last = time.monotonic()
                                self.connection_ready = True
                            self.on_line(line)
                    if len(buf) > 4096:
                        buf = b""
            except Exception as e:
                if not self.paused.is_set() and not self.stop.is_set():
                    self.recovery_attempts += 1
                log.warning("Spotter link lost: %s", e)
            self.connection_ready = False
            with self.lock:
                self.ser = None
            try:
                ser.close()
            except Exception:
                pass
            self.path = None
            self.on_state(False)
            self.paused.wait(2)
