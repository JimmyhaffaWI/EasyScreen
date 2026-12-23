"""The Spotter on USB: read its lines (it has no other link: Spotter 0.2.0+). Older Spotters (0.1.2) linked to the
display themselves unless told "hub" every few seconds: set [spotter] heartbeat_s = 5 for one of those."""
import glob, logging, os, threading, time
from . import protocol

log = logging.getLogger("spotter")
HELLO_RETRY_S = 5
STARTUP_TIMEOUT_S = 30
QUIET_PROBE_S = 35      # normal Spotter status interval is 30 seconds
QUIET_TIMEOUT_S = 75
RADIO_DIAG_STALE_S = 20
RESET_REASONS = {0: "Unknown", 1: "Power-on", 2: "External reset", 3: "Software reset",
                 4: "Panic", 5: "Interrupt watchdog", 6: "Task watchdog", 7: "Other watchdog",
                 8: "Deep sleep", 9: "Brownout", 10: "SDIO reset"}

# USB-serial chips used on ESP32 dev boards: CP210x (Silicon Labs), CH340/CH9102 (QinHeng / WCH), FTDI.
_HINTS = ("cp210", "silicon_labs", "ch340", "ch341", "ch9102", "1a86", "qinheng", "wch", "ftdi", "usb-serial", "uart")


_GPS = ("u-blox", "ublox", "gps", "gnss", "1546")     # a GPS puck (gps.py) is never the Spotter


# The chip in many older GPS pucks, and in very few ESP32 boards: taken for a Spotter only when nothing else is there
_LAST = ("prolific", "067b", "pl2303")


HELLO_WAIT_S = 10           # an old Spotter that never says hello counts as the main one after this long


def find_port(setting, taken=(), avoid=None):
    """The Spotter's port. Never one in `taken`, nor `avoid`, the port the settings name for the GPS puck."""
    if setting not in ("", "auto"):
        return setting
    # by-id names and /dev/tty* can be the same port
    used = {os.path.realpath(p) for p in list(taken) + ([avoid] if avoid not in ("", "auto", "off") else []) if p}
    last = []
    for p in sorted(glob.glob("/dev/serial/by-id/*")):
        low, real = p.lower(), os.path.realpath(p)
        if any(h in low for h in _GPS):
            used.add(real)
        elif real not in used and any(h in low for h in _LAST):
            last.append(p)
            used.add(real)
        elif real not in used and any(h in low for h in _HINTS):
            return p
    for p in sorted(glob.glob("/dev/ttyUSB*")):        # ESP32 boards: CP210x / CH340 -> ttyUSB (ttyACM is the GPS)
        if os.path.realpath(p) not in used:
            return p
    return last[0] if last else None


class SpotterReader:
    """Reads lines in a thread and hands them to on_line(line) (called from that thread). Reopens the port when the
    Spotter is unplugged and comes back."""

    def __init__(self, port_setting, heartbeat_s, on_line, on_state=None, avoid=None):
        self.avoid = avoid                                 # the GPS puck's port, when the settings name one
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
        self.radio_diag = None
        self.band5 = False                                 # set by its hello: an ESP32-C5 (5 GHz, no Bluetooth)
        self.claimed = None                                # this reader's port, kept while paused for flashing
        self.other = None                                  # the second Spotter's reader (SpotterPair)
        self.claim_lock = threading.Lock()
        self.known = False                                 # it said hello on this connection

    def _find(self):
        with self.claim_lock:
            o = self.other                                 # its port, and the one named for it in the settings
            taken = (o.claimed, o.setting if o.setting not in ("", "auto") else None) if o else ()
            path = find_port(self.setting, taken, avoid=self.avoid)
            if path and path in taken:                     # both settings name one port
                path = None
            self.claimed = path
            return path

    def diagnostics(self):
        """USB enumeration is not proof that the ESP32 is communicating."""
        age = None if self.last_valid is None else int(max(0, time.monotonic() - self.last_valid))
        ready = self.connection_ready and bool(self.path) and not self.paused.is_set()
        working = ready and age is not None and age < QUIET_TIMEOUT_S
        diag = self.radio_diag
        radio = {}
        if ready and diag is not None:
            stamp, values = diag
            radio = dict(values, diagnostic_age_s=int(max(0, time.monotonic() - stamp)))
            if radio["diagnostic_age_s"] >= RADIO_DIAG_STALE_S:
                radio["radio_issue"] = "scanner diagnostics are stale"
            elif not (radio["ble_scanning"] or self.band5) or not radio["wifi_scanning"]:
                names = [name for name, key in (("Bluetooth", "ble_scanning"), ("Wi-Fi", "wifi_scanning"))
                         if not radio[key] and not (self.band5 and key == "ble_scanning")]
                radio["radio_issue"] = " / ".join(names) + " scanner recovering"
        if self.setting == "off":
            state = "off"
        elif self.paused.is_set():
            state = "paused"
        elif working:
            state = "scanner recovery" if radio.get("radio_issue") else "working"
        elif self.recovery_attempts:
            state = "recovering"
        elif self.path:
            state = "connecting"
        else:
            state = "not found"
        return {"state": state, "up": bool(working and not radio.get("radio_issue")),
                "recovery_attempts": self.recovery_attempts, "last_valid_s": age, **radio}

    @staticmethod
    def _radio_diagnostics(line):
        f = line.split("|")
        if len(f) != 8 or f[0] != "D" or not all(x.isascii() and x.isdecimal() and len(x) <= 10 for x in f[1:]):
            return None
        reset, heap, drops, ble_recoveries, wifi_recoveries, ble, wifi = map(int, f[1:])
        if any(x > 0xffffffff for x in (reset, heap, drops, ble_recoveries, wifi_recoveries)) or ble not in (0, 1) or wifi not in (0, 1):
            return None
        return {"reset_reason": RESET_REASONS.get(reset, "Unknown (%d)" % reset), "free_heap": heap,
                "dropped_sightings": drops, "ble_recoveries": ble_recoveries, "wifi_recoveries": wifi_recoveries,
                "ble_scanning": bool(ble), "wifi_scanning": bool(wifi)}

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
        port = self.path or self._find()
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
            path = self._find()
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
            self.radio_diag = None
            self.band5 = self.known = False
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
                            kind, f = protocol.parse(line)
                            if kind == "I":
                                self.band5, self.known = len(f) > 5 and f[5] == "5", True
                            radio = self._radio_diagnostics(line) if line.startswith("D|") else None
                            if radio is not None:
                                self.radio_diag = (time.monotonic(), radio)
                            if radio is not None or self._valid(line):
                                self.last_valid = last = time.monotonic()
                                self.connection_ready = True
                            # With two Spotters, a line counts once its board is known. Nothing is lost: "hello" (sent
                            # at the start) makes a Spotter list everything around it again.
                            if not line.startswith("D|") and (self.known or not self.other or
                                                              time.monotonic() - opened > HELLO_WAIT_S):
                                self.on_line(line)
                    if len(buf) > 4096:
                        buf = b""
            except Exception as e:
                if not self.paused.is_set() and not self.stop.is_set():
                    self.recovery_attempts += 1
                log.warning("Spotter link lost: %s", e)
            self.connection_ready = False
            self.radio_diag = None
            with self.lock:
                self.ser = None
            try:
                ser.close()
            except Exception:
                pass
            self.path = None
            self.on_state(False)
            self.paused.wait(2)


class SpotterPair:
    """The Spotter plus an optional second one (an ESP32-C5 on 5 GHz), each on its own USB port. Which is which comes
    from their hello, not the port order. path and diagnostics mean the main (2.4 GHz + Bluetooth) one. pause(five=...)
    picks the board to be flashed, so neither chip's firmware goes to the other. on_line(line, five) and on_state(up, five)."""

    def __init__(self, port_setting, heartbeat_s, on_line, on_state=None, second="auto", avoid=None):
        state = on_state or (lambda up, five: None)
        self.readers = []
        two = port_setting != "off" and second != "off"
        for setting in ([port_setting, second] if two else [port_setting]):
            i = len(self.readers)
            r = SpotterReader(setting, heartbeat_s if i == 0 else 0, avoid=avoid,
                              on_line=lambda l, i=i: on_line(l, self.readers[i].band5),
                              on_state=lambda up, i=i: state(up, self.readers[i].band5))
            self.readers.append(r)
        if two:
            a, b = self.readers
            a.other, b.other = b, a
            b.claim_lock = a.claim_lock
        self.seen5 = False
        self._paused = None

    @property
    def main(self):
        a = self.readers[0]
        if len(self.readers) == 1:
            return a
        b = self.readers[1]
        if a.band5:
            return b
        if b.band5 or a.path:
            return a
        return b if b.path else a

    @property
    def five(self):
        """The 5 GHz Spotter's reader once one has said hello, else None (it's optional: nothing shows without one)."""
        for r in self.readers:
            if r.band5:
                self.seen5 = r
        return self.seen5 or None

    @property
    def path(self):
        r = self.main
        return None if r.band5 else r.path

    @property
    def paths(self):
        return [r.path for r in self.readers if r.path]

    def diagnostics(self):
        return self.main.diagnostics()

    def start(self):
        for r in self.readers:
            r.start()

    def pause(self, timeout=5.0, five=False):
        if five:                            # only a C5 that has said hello on the port it has now
            r = self.five
            if not (r and r.band5 and r.path):
                raise IOError("the 5 GHz Spotter isn't connected, so nothing was flashed")
            self._paused = r
            return r.pause(timeout)
        self._paused = self.main
        if self._paused.band5 or (not self._paused.path and any(r.band5 for r in self.readers)):
            self._paused = None
            raise IOError("only the 5 GHz Spotter was found; this firmware is for the 2.4 GHz one")
        return self._paused.pause(timeout)

    def resume(self):
        if self._paused:
            self._paused.resume()
            self._paused = None

    def send(self, text):
        for r in self.readers:
            r.send(text)
