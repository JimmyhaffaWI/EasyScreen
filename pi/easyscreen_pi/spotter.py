"""The Spotter on USB: read its lines, and send it "hub" every few seconds so it leaves the display to the Pi box
(Spotter 0.1.2 and later; an older one keeps its own display link and the display only hears one of the two)."""
import glob, logging, threading, time

log = logging.getLogger("spotter")

# USB-serial chips used on ESP32 dev boards: CP210x (Silicon Labs), CH340/CH9102 (QinHeng / WCH), FTDI.
_HINTS = ("cp210", "silicon_labs", "ch340", "ch341", "ch9102", "1a86", "qinheng", "wch", "ftdi", "usb-serial", "uart")


def find_port(setting):
    if setting not in ("", "auto"):
        return setting
    for p in sorted(glob.glob("/dev/serial/by-id/*")):
        if any(h in p.lower() for h in _HINTS):
            return p
    for p in sorted(glob.glob("/dev/ttyUSB*")) + sorted(glob.glob("/dev/ttyACM*")):
        return p
    return None


class SpotterReader:
    """Reads lines in a thread and hands them to on_line(line) (called from that thread). Reopens the port when the
    Spotter is unplugged and comes back."""

    def __init__(self, port_setting, heartbeat_s, on_line, on_state=None):
        self.setting, self.hb, self.on_line, self.on_state = port_setting, heartbeat_s, on_line, on_state or (lambda up: None)
        self.ser = None
        self.lock = threading.Lock()
        self.stop = threading.Event()

    def start(self):
        if self.setting == "off":
            log.info("Spotter off")
            return
        threading.Thread(target=self._run, name="spotter", daemon=True).start()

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
        # Keep the auto-reset lines released: DTR/RTS held low would keep the ESP32 in reset or in its bootloader.
        s.dtr = False
        s.rts = False
        s.open()
        return s

    def _run(self):
        said_missing = False
        while not self.stop.is_set():
            path = find_port(self.setting)
            if not path:
                if not said_missing:
                    log.info("no Spotter on USB (looking every 5 s)")
                    said_missing = True
                time.sleep(5)
                continue
            try:
                ser = self._open(path)
            except Exception as e:
                if not said_missing:
                    log.warning("can't open %s: %s (retrying every 5 s)", path, e)
                    said_missing = True
                time.sleep(5)
                continue
            said_missing = False
            log.info("Spotter on %s", path)
            with self.lock:
                self.ser = ser
            self.on_state(True)
            buf, next_hb = b"", 0.0
            try:
                while not self.stop.is_set():
                    if self.hb > 0 and time.monotonic() >= next_hb:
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
                            self.on_line(line)
                    if len(buf) > 4096:
                        buf = b""
            except Exception as e:
                log.warning("Spotter link lost: %s", e)
            with self.lock:
                self.ser = None
            try:
                ser.close()
            except Exception:
                pass
            self.on_state(False)
            time.sleep(2)
