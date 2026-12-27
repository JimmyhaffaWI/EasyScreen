"""The Pi box's page for your phone: http://easyscreen-pi.local (or the address the display shows under Diagnostics).

The Pi joins your phone's hotspot (or your home Wi-Fi); open the page on the phone. Log in with the Pi password from the
installer page (stored as a PBKDF2 hash in [web] password; `sudo easyscreen-pi web-password` sets a new one).
Tabs: Status, Settings, Update, Wi-Fi, Tools. Nothing updates unless you tap Install.

Python's own HTTP server in a thread (no extra packages). Anything that touches the running service is handed to the
event loop (App.call). POSTs need the session cookie (SameSite=Strict) and an X-ES header that only the page's own
script sends.
"""
import base64, hashlib, hmac, html, http.server, json, logging, mimetypes, os, re, secrets, socketserver, subprocess, threading, time
from urllib.parse import parse_qs, urlparse

from . import tls
from . import VERSION
from .branding import LOGO_URI

log = logging.getLogger("web")
SESSION_S = 12 * 3600


# ---------------------------------------------------------------- password (PBKDF2-SHA256, same format the page makes)
def hash_password(pw, iters=200000, salt=None):
    salt = salt or secrets.token_bytes(16)
    dk = hashlib.pbkdf2_hmac("sha256", pw.encode(), salt, iters)
    return "pbkdf2_sha256$%d$%s$%s" % (iters, base64.b64encode(salt).decode(), base64.b64encode(dk).decode())


def check_password(pw, stored):
    try:
        algo, iters, salt, want = stored.split("$")
        if algo != "pbkdf2_sha256":
            return False
        dk = hashlib.pbkdf2_hmac("sha256", pw.encode(), base64.b64decode(salt), int(iters))
        return hmac.compare_digest(dk, base64.b64decode(want))
    except (ValueError, TypeError):
        return False


# ---------------------------------------------------------------- the settings file, edited in place (comments kept)
def ini_set(text, section, key, value):
    lines = text.splitlines()
    sec, start, end = None, None, len(lines)
    for i, l in enumerate(lines):
        m = re.match(r"\s*\[([^\]]+)\]\s*$", l)
        if m:
            if sec == section:
                end = i
                break
            sec = m.group(1).strip()
            if sec == section:
                start = i
    if start is None:
        return "\n".join(lines + ["", "[%s]" % section, "%s = %s" % (key, value)]) + "\n"
    for i in range(start + 1, end):
        if re.match(r"\s*%s\s*=" % re.escape(key), lines[i]):
            lines[i] = "%s = %s" % (key, value)
            return "\n".join(lines) + "\n"
    j = end
    while j > start + 1 and not lines[j - 1].strip():
        j -= 1
    lines.insert(j, "%s = %s" % (key, value))
    return "\n".join(lines) + "\n"


# What the Settings tab can change: (section, key, kind, choices / limits, label)
SETTINGS = [
    ("box", "label", "text", 15, "Box name (shown on the display)"),
    ("area", "state", "state", None, "Home state (local radio channels)"),
    ("box", "usb_expected", "choice", ["yes", "no"], "USB storage expected"),
    ("spotter", "port", "choice", ["auto", "off"], "Spotter USB input"),
    ("area", "counties", "text", 120, "Counties (comma-separated; empty: the whole state)"),
    ("area", "gps", "choice", ["auto", "off"], "Follow a GPS puck when one is plugged in"),
    ("area", "radius_km", "number", (5, 150), "GPS radius (km)"),
    ("sdr", "enabled", "choice", ["auto", "off"], "SDR listening"),
    ("sdr", "dongles", "choice", ["1", "2"], "RTL-SDR dongles"),
    ("sdr", "gain", "text", 6, "SDR gain (dB, or auto)"),
    ("sdr", "threshold_db", "number", (4, 30), "SDR threshold (dB above usual)"),
    ("update", "branch", "choice", ["main", "test-branch", "merge-test"], "Updates from"),
    ("learning", "enabled", "choice", ["yes", "no"], "Automatic radar encounter learning (local only)"),
    ("learning", "min_strength", "choice", [str(i) for i in range(1,9)], "Radar learning minimum strength (out of 8)"),
    ("learning", "k_tolerance_mhz", "choice", [str(i) for i in range(11)], "K 24.125 / 24.150 tolerance (MHz)"),
    ("share", "email", "email", None, "Share email (where emailed reports go; empty: easyscreenpi@outlook.com)"),
]
STATES = ("AL AK AZ AR CA CO CT DE DC FL GA HI ID IL IN IA KS KY LA ME MD MA MI MN MS MO MT NE NV NH NJ NM NY NC ND OH "
          "OK OR PA RI SC SD TN TX UT VT VA WA WV WI WY PR").split()


def validate(form):
    """{(section, key): value} for the posted settings; raises ValueError with a readable reason."""
    out = {}
    for sec, key, kind, arg, label in SETTINGS:
        name = "%s.%s" % (sec, key)
        if name not in form:
            continue
        v = str(form[name]).strip()
        if kind == "text":
            v = re.sub(r"[^A-Za-z0-9 ,.'_-]", "", v)[:arg]
        elif kind == "email":
            if v and not re.fullmatch(r"[A-Za-z0-9._%+-]{1,64}@[A-Za-z0-9.-]{1,190}\.[A-Za-z]{2,24}", v):
                raise ValueError("%s: an email address like name@example.com" % label)
        elif kind == "state":
            v = v.upper()
            if v and v not in STATES:
                raise ValueError("%s: not a state" % label)
        elif kind == "choice":
            if v not in arg:
                raise ValueError("%s: choose %s" % (label, " or ".join(arg)))
        elif kind == "number":
            try:
                x = float(v)
            except ValueError:
                raise ValueError("%s: a number" % label)
            if not arg[0] <= x <= arg[1]:
                raise ValueError("%s: %g to %g" % (label, arg[0], arg[1]))
            v = ("%g" % x)
        out[(sec, key)] = v
    if "sdr.gain" in form and out.get(("sdr", "gain")) not in (None, "auto") and not re.fullmatch(r"\d{1,2}(\.\d)?", out[("sdr", "gain")]):
        raise ValueError("SDR gain: a number of dB, or auto")
    return out


# ---------------------------------------------------------------- the server
class Handler(http.server.BaseHTTPRequestHandler):
    server_version = "EasyScreen-Pi"
    timeout = 60                                   # a silent connection is let go
    app = None                                     # set by serve()

    def log_message(self, fmt, *a):
        log.debug("%s %s", self.address_string(), fmt % a)

    def _token(self):
        name = "es_tls" if self._tls() else "es_session"     # HTTPS never trusts a cookie sent in clear
        m = re.search(name + r"=([A-Za-z0-9_-]+)", self.headers.get("Cookie", ""))
        return m.group(1) if m else None

    def _session(self):
        tok = self._token()
        exp = self.app.sessions.get(tok) if tok else None
        if exp and exp <= time.time():
            self.app.sessions.pop(tok, None)
        return bool(exp and exp > time.time())

    def _send(self, code, body, ctype="application/json", headers=None):
        if not isinstance(body, bytes):
            body = (json.dumps(body) if ctype == "application/json" else body).encode()
        self.send_response(code)
        self.send_header("Content-Type", ctype + "; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Frame-Options", "DENY")
        for k, v in (headers or {}).items():
            self.send_header(k, v)
        self.end_headers()
        self.wfile.write(body)

    def _body(self):
        try:
            n = max(0, min(int(self.headers.get("Content-Length") or 0), 65536))
        except ValueError:
            n = 0
        raw = self.rfile.read(n) if n else b""
        if "json" in (self.headers.get("Content-Type") or ""):
            try:
                data = json.loads(raw or b"{}")
            except ValueError:
                return {}
            return data if isinstance(data, dict) else {}
        return {k: v[0] for k, v in parse_qs(raw.decode(errors="replace")).items()}

    def _file(self, fpath, ctype):
        """A file, with HTTP range support (the offline map is read in pieces by the phone)."""
        try:
            size = os.path.getsize(fpath)
            f = open(fpath, "rb")
        except OSError:
            return self._send(404, {"error": "not found"})
        with f:
            rng = re.match(r"bytes=(\d+)-(\d*)$", self.headers.get("Range", ""))
            start, end = 0, size - 1
            if rng:
                start = int(rng.group(1))
                end = min(int(rng.group(2)) if rng.group(2) else size - 1, size - 1)
                if start > end:
                    self.send_response(416)
                    self.send_header("Content-Range", "bytes */%d" % size)
                    self.end_headers()
                    return
            self.send_response(206 if rng else 200)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(end - start + 1))
            self.send_header("Accept-Ranges", "bytes")
            self.send_header("Cache-Control", "max-age=86400")
            if rng:
                self.send_header("Content-Range", "bytes %d-%d/%d" % (start, end, size))
            self.end_headers()
            f.seek(start)
            left = end - start + 1
            while left > 0:
                chunk = f.read(min(left, 1 << 16))
                if not chunk:
                    break
                self.wfile.write(chunk)
                left -= len(chunk)

    def _backup_local(self, *, post=False):
        # The existing server is HTTP. A recovery passphrase must only cross
        # the local socket (e.g. SSH forwarding), never the ordinary LAN page.
        host = self.headers.get("Host", "")
        if self._tls():
            scheme = "https"
            if not re.fullmatch(r"(?:[A-Za-z0-9.-]+|\[[0-9A-Fa-f:]+\])(?::[0-9]{1,5})?", host):
                return False
        else:
            scheme = "http"
            if self.client_address[0] not in ("127.0.0.1", "::1"):
                return False
            if not re.fullmatch(r"(?:127\.0\.0\.1|localhost|\[::1\])(?::[0-9]{1,5})?", host):
                return False
        if any(self.headers.get(k) for k in ("Forwarded", "X-Forwarded-For", "X-Forwarded-Host", "X-Forwarded-Proto")):
            return False
        if self.headers.get("Sec-Fetch-Site") in ("cross-site", "same-site"):
            return False
        return not post or self.headers.get("Origin") == scheme + "://" + host

    def _tls(self):
        return getattr(getattr(self, "server", None), "secure", False) is True

    def _backup_post(self, path):
        from .backup_jobs import BackupJobError
        if not self._backup_local(post=True):
            return self._send(403, {"error": "Open the secure (https) installer, or use an SSH tunnel."})
        try:
            length = int(self.headers.get("Content-Length", "0"))
            if not 0 < length <= 8192 or self.headers.get("Content-Type", "").split(";")[0] != "application/json":
                return self._send(400, {"error": "Invalid backup request."})
            form = json.loads(self.rfile.read(length))
            if not isinstance(form, dict):
                raise ValueError("Invalid backup request.")
            result = self.app.backups.start(path.rsplit("/", 1)[1], form)
            return self._send(202, result)
        except (ValueError, BackupJobError):
            return self._send(400, {"error": "Backup request rejected. Check passphrase confirmation, storage readiness and active jobs."})
        except Exception:
            return self._send(500, {"error": "Unable to start backup operation."})

    def _transfer_post(self, path):
        """Make a downloadable backup, or receive one to restore."""
        from .backup_jobs import BackupJobError
        if not self._backup_local(post=True) or not self._tls():
            self.close_connection = True
            return self._send(403, {"error": "Open the secure (https) page first."})
        previous = self.connection.gettimeout()
        try:
            length = int(self.headers.get("Content-Length", "0"))
            kind = self.headers.get("Content-Type", "").split(";")[0]
            if self.headers.get("Transfer-Encoding") or length <= 0:
                raise ValueError("Invalid request")
            if path.endswith("/export"):
                if length > 8192 or kind != "application/json":
                    raise ValueError("Invalid request")
                form = json.loads(self.rfile.read(length))
                if not isinstance(form, dict):
                    raise ValueError("Invalid request")
                return self._send(202, self.app.backups.export(form))
            if kind != "application/octet-stream":
                raise ValueError("Choose a backup file")
            self.connection.settimeout(60)
            self.app.backups.receive(self.rfile, length)
            return self._send(200, {"received": True})
        except (ValueError, BackupJobError) as exc:
            self.close_connection = True
            return self._send(400, {"error": str(exc)})
        except Exception:
            self.close_connection = True
            return self._send(500, {"error": "That did not work. Check the drive and free space."})
        finally:
            self.connection.settimeout(previous)

    def _review_package(self):
        """Inspect only: the package is never saved, applied or trusted."""
        from .review_package import MAX_BYTES, PackageError, inspect_package
        try:
            length = int(self.headers.get("Content-Length", "0"))
            if not 0 < length <= MAX_BYTES:
                self.close_connection = True
                raise PackageError("Choose a review package of 64 KB or less")
            return self._send(200, inspect_package(self.rfile.read(length)))
        except PackageError as exc:
            return self._send(400, {"error": str(exc)})
        except (ValueError, TypeError):
            self.close_connection = True
            return self._send(400, {"error": "Not a review package"})

    def _backup_download(self, name, *, computer=False, export=False):
        if not self._backup_local():
            return self._send(403, {"error": "Open the secure (https) installer, or use an SSH tunnel."})
        started = False
        try:
            manager = self.app.computer_migration if computer else self.app.backups
            with (manager.export_download if export else manager.download)(name) as (stream, size):
                self.send_response(200)
                self.send_header("Content-Type", "application/octet-stream")
                self.send_header("Content-Disposition", 'attachment; filename="' + name + '"')
                self.send_header("Content-Length", str(size))
                self.send_header("Cache-Control", "no-store")
                self.send_header("X-Content-Type-Options", "nosniff")
                self.send_header("X-Frame-Options", "DENY")
                self.end_headers()
                started = True
                left = size
                while left:
                    chunk = stream.read(min(left, 1 << 20))
                    if not chunk:
                        self.close_connection = True
                        return
                    self.wfile.write(chunk)
                    left -= len(chunk)
        except Exception:
            if started:
                self.close_connection = True
                return
            return self._send(404, {"error": "Backup unavailable."})

    def do_GET(self):
        try:
            self._get()
        except ValueError as e:
            self._send(400, {"error": str(e)})
        except (BrokenPipeError, ConnectionResetError):
            pass
        except Exception as e:
            log.warning("GET failed: %s", e)
            self._send(500, {"error": "Unable to read that information. Check System Health."})

    def _get(self):
        u = urlparse(self.path)
        path, qs = u.path, {k: v[0] for k, v in parse_qs(u.query).items()}
        if path == "/":
            return self._send(200, PAGE if self._session() else LOGIN.replace("__MSG__", self.app.login_note()), "text/html")
        if not self._session():
            return self._send(401, {"error": "log in"})
        if path == "/api/status":
            return self._send(200, self.app.status())
        if path == "/api/setup":
            return self._send(200, self.app.setup_info())
        if path == "/api/health":
            return self._send(200, self.app.system_health())
        if path == "/api/hardware-test":
            return self._send(200, self.app.hardware_test.status(local=self._backup_local(), refresh=qs.get("refresh") == "1"))
        if path == "/api/usb-setup/progress":
            from .setup_worker import read_status
            return self._send(200, read_status() or {})
        if path == "/api/usb-setup":
            if not self._backup_local():
                return self._send(200, {"secure": False, "https_port": self.app.https_port,
                                        "fingerprint": self.app.https_fingerprint})
            return self._send(200, dict(self.app.usb_setup_status(), secure=True))
        if path == "/api/migration-readiness":
            if not self._backup_local():
                return self._send(403, {"error": "Open the secure (https) installer, or use an SSH tunnel."})
            from .migration_plan import migration_readiness
            report = migration_readiness()
            from .replacement import readiness as replacement_readiness
            report["replacement"] = replacement_readiness()
            manager = getattr(self.app, "hardware_test", None)
            if manager is not None and hasattr(manager, "validation_blockers"):
                report["blockers"].extend(manager.validation_blockers())
            return self._send(200, report)
        if path in ("/api/computer-migration", "/api/computer-migration/download"):
            if not self._backup_local():
                return self._send(403, {"error": "Open the secure (https) installer, or use an SSH tunnel."})
            if path.endswith("/download"):
                return self._backup_download(qs.get("name", ""), computer=True)
            return self._send(200, self.app.computer_migration.status())
        if path == "/api/backups":
            return self._send(200, self.app.backups.status(secure=self._backup_local()))
        if path == "/api/backups/job":
            if not self._backup_local():
                return self._send(403, {"error": "Open the secure (https) installer, or use an SSH tunnel."})
            with self.app.backups.lock:
                return self._send(200, dict(self.app.backups.job))
        if path == "/api/transfer/download":
            return self._backup_download(qs.get("name", ""), export=True)
        if path == "/api/backups/download":
            return self._backup_download(qs.get("name", ""))
        if path == "/api/storage-diagnostics":
            from .storage_diagnostics import StorageDiagnosticError, usb_system_exclusion
            try:
                devices = usb_system_exclusion()
            except StorageDiagnosticError:
                return self._send(503, {"status": "unavailable",
                                        "read_only": True, "format_authorized": False,
                                        "error": "Storage identity could not be verified safely."})
            return self._send(200, {"status": "reported", "read_only": True,
                                    "format_authorized": False, "devices": devices})
        if path == "/api/diagnostic-report":
            return self._send(200, self.app.diagnostic_report(), headers={"Content-Disposition": "attachment; filename=easyscreen-health.json"})
        if path == "/api/connectivity":
            from .diagnostics import connectivity
            return self._send(200, connectivity())
        if path == "/api/settings":
            return self._send(200, self.app.settings())
        if path == "/api/log":
            return self._send(200, {"log": self.app.journal()})
        if path == "/api/wifi":
            return self._send(200, {"networks": self.app.wifi_list()})
        if path == "/api/job":
            return self._send(200, self.app.job)
        if path.startswith("/static/"):               # Leaflet + protomaps-leaflet, installed on the Pi
            name = os.path.basename(path)
            ct = mimetypes.guess_type(name)[0] or "application/octet-stream"
            return self._file(os.path.join(self.app.static_dir, name), ct)
        if path.startswith("/tiles/") and path.endswith(".pmtiles"):
            st = path[len("/tiles/"):-len(".pmtiles")]
            if st not in STATES:
                return self._send(404, {"error": "unknown state"})
            return self._file(self.app.map_file(st), "application/octet-stream")
        if path == "/api/map":
            return self._send(200, self.app.map_info(qs.get("state")))
        if path == "/api/drives":
            return self._send(200, {"drives": self.app.drives()})
        if path == "/api/compare":
            return self._send(200, self.app.compare(qs.get("drive", "last")))
        if path == "/api/learn":
            return self._send(200, self.app.learn())
        if path == "/api/automatic":
            return self._send(200, self.app.automatic())
        if path == "/api/automatic/share":
            return self._send(200, self.app.automatic_share())
        if path == "/api/share":
            return self._send(200, self.app.share())
        if path == "/api/replay":
            args = {k: qs[k] for k in ("window", "strong", "plain", "approach", "drive") if k in qs}
            return self._send(200, self.app.replay(**args))
        if path == "/api/accuracy":
            return self._send(200, self.app.accuracy(qs.get("drive", "all")))
        if path in ("/api/export.csv", "/api/export.gpx"):
            fmt = path.rsplit(".", 1)[1]
            body = self.app.export(fmt, qs.get("drive", "all"))
            return self._send(200, body, "text/csv" if fmt == "csv" else "application/gpx+xml",
                              {"Content-Disposition": "attachment; filename=easyscreen-%s.%s" % (time.strftime("%Y%m%d-%H%M"), fmt)})
        self._send(404, {"error": "not found"})

    def do_POST(self):
        path = urlparse(self.path).path
        if path == "/login":
            f = self._body()
            stored = self.app.cfg.web_password
            if stored and check_password(f.get("password", ""), stored):
                tok = secrets.token_urlsafe(24)
                prune_sessions(self.app.sessions)
                self.app.sessions[tok] = time.time() + SESSION_S
                return self._send(303, b"", "text/html", {"Location": "/",
                                  "Set-Cookie": "%s=%s; HttpOnly; SameSite=Strict; Path=/; Max-Age=%d%s" % (
                                      "es_tls" if self._tls() else "es_session", tok, SESSION_S,
                                      "; Secure" if self._tls() else "")})
            time.sleep(1.5)                             # slows down guessing
            return self._send(200, LOGIN.replace("__MSG__", "Wrong password." if stored else self.app.login_note()), "text/html")
        if not self._session() or self.headers.get("X-ES") != "1":
            return self._send(401, {"error": "log in"})
        if path == "/api/usb-setup":
            if not self._backup_local(post=True):
                return self._send(403, {"error": "Open the secure (https) installer first."})
            try:
                length = int(self.headers.get("Content-Length", "0"))
                if not 0 < length <= 8192 or self.headers.get("Content-Type", "").split(";")[0] != "application/json":
                    raise ValueError("Invalid setup request")
                form = json.loads(self.rfile.read(length))
                if not isinstance(form, dict):
                    raise ValueError("Invalid setup request")
                return self._send(202, self.app.usb_setup_action(form))
            except (ValueError, RuntimeError) as exc:     # written for users; never holds a passphrase
                return self._send(400, {"error": str(exc)})
            except Exception:
                return self._send(500, {"error": "Storage setup could not start. Nothing was erased."})
        if path in ("/api/hardware-test/start", "/api/hardware-test/recover"):
            if not self._backup_local(post=True):
                return self._send(403, {"error": "Open the secure (https) installer, or use an SSH tunnel."})
            try:
                length = int(self.headers.get("Content-Length", "0"))
                if not 0 < length <= 512 or self.headers.get("Content-Type", "").split(";")[0] != "application/json":
                    return self._send(400, {"error": "Invalid test request."})
                form = json.loads(self.rfile.read(length))
                return self._send(202, self.app.hardware_test.recover(form) if path.endswith("/recover") else self.app.hardware_test.start(form))
            except (ValueError, RuntimeError, OSError, KeyError):
                return self._send(400, {"error": "Spare USB test rejected. Inspect storage and confirm again."})
        if path in ("/api/computer-migration/create", "/api/computer-migration/verify-upload"):
            if not self._backup_local(post=True):
                return self._send(403, {"error": "Open the secure (https) installer, or use an SSH tunnel."})
            previous_timeout = self.connection.gettimeout()
            try:
                lengths = self.headers.get_all("Content-Length", [])
                if len(lengths) != 1 or not lengths[0].isascii() or not lengths[0].isdecimal() or self.headers.get("Transfer-Encoding"):
                    raise ValueError("Invalid request length")
                length = int(lengths[0])
                kind = self.headers.get("Content-Type", "").split(";")[0]
                self.connection.settimeout(30)
                if path.endswith("/create"):
                    if not 0 < length <= 8192 or kind != "application/json":
                        raise ValueError("Invalid creation request")
                    form = json.loads(self.rfile.read(length))
                    if not isinstance(form, dict):
                        raise ValueError("Invalid creation request")
                    from .backup_format import confirm_passphrase
                    try:
                        confirm_passphrase(form.get("passphrase"), form.get("confirmation"))
                    except ValueError as exc:
                        return self._send(400, {"error": str(exc)})
                    self.app.computer_migration.start(form)
                    return self._send(202, {"started": True})
                if kind != "application/octet-stream" or not length:
                    raise ValueError("Invalid backup readback")
                self.app.computer_migration.upload(self.rfile, length,
                    self.headers.get("X-ES-Saved-Backup") == "1")
                return self._send(200, {"verified": True})
            except Exception:
                self.close_connection = True
                return self._send(400, {"error": "Computer migration request rejected. Check the saved archive, passphrase, original mount and active jobs."})
            finally:
                self.connection.settimeout(previous_timeout)
        if path in ("/api/transfer/export", "/api/transfer/upload"):
            return self._transfer_post(path)
        if path in ("/api/backups/create", "/api/backups/verify"):
            return self._backup_post(path)
        if path == "/api/review-package":
            return self._review_package()
        f = self._body()
        with self.app.op_lock:
            return self._post_authenticated(path, f)

    def _post_authenticated(self, path, f):
        try:
            if path == "/api/settings":
                return self._send(200, self.app.save_settings(f))
            if path == "/api/setup/prepare":
                return self._send(200, self.app.prepare_data(f))
            if path == "/api/setup/finish":
                return self._send(200, self.app.finish_setup(f.get("protect") is True))
            if path == "/api/update/check":
                return self._send(200, self.app.start_job("check"))
            if path == "/api/update/install":
                return self._send(200, self.app.start_job("install", f.get("parts") or []))
            if path == "/api/wifi/add":
                return self._send(200, self.app.wifi_add(f.get("ssid", ""), f.get("password", "")))
            if path == "/api/mark":
                return self._send(200, self.app.mark(bool(f.get("police")), f.get("basis")))
            if path == "/api/learn":
                return self._send(200, self.app.learn_set(f.get("key", ""), f.get("status", "")))
            if path == "/api/automatic/review":
                return self._send(200, self.app.automatic_review(f.get("source",""),f.get("signature",""),f.get("status","")))
            if path == "/api/automatic/clear":
                self.app._not_busy()
                return self._send(200, self.app.clear_automatic())
            if path == "/api/action":
                return self._send(200, self.app.action(f.get("do", "")))
            if path == "/logout":                       # the session ends on the Pi too, not only in the browser
                self.app.sessions.pop(self._token(), None)
                name = "es_tls" if self._tls() else "es_session"
                return self._send(200, {"ok": True}, headers={"Set-Cookie": name + "=; Path=/; Max-Age=0" +
                                                              ("; Secure" if self._tls() else "")})
        except ValueError as e:
            return self._send(400, {"error": str(e)})
        except Exception as e:                          # shown on the page, so it can be sent along
            log.warning("%s failed: %s", path, e)
            return self._send(500, {"error": str(e)})
        self._send(404, {"error": "not found"})


MAX_SESSIONS = 20


def prune_sessions(sessions, now=None):
    """Drop expired sessions; keep at most MAX_SESSIONS - 1 (the newest), so a new login always fits."""
    now = time.time() if now is None else now
    for k in [k for k, exp in list(sessions.items()) if exp <= now]:
        sessions.pop(k, None)
    while len(sessions) >= MAX_SESSIONS:
        sessions.pop(min(sessions, key=sessions.get), None)


class Server(socketserver.ThreadingMixIn, http.server.HTTPServer):
    daemon_threads = True
    allow_reuse_address = True


def serve(app, port):
    Handler.app = app
    srv = Server(("", port), Handler)
    threading.Thread(target=srv.serve_forever, name="web", daemon=True).start()
    app.https_port, app.https_fingerprint = 0, ""
    context = tls.context(app.persist) if getattr(app, "persist", None) else None
    if context:
        try:
            secure = Server(("", tls.PORT), Handler)
            secure.secure = True
            secure.socket = context.wrap_socket(secure.socket, server_side=True, do_handshake_on_connect=False)
            threading.Thread(target=secure.serve_forever, name="web-tls", daemon=True).start()
            app.https_port, app.https_fingerprint = tls.PORT, tls.fingerprint()
        except OSError as exc:
            log.warning("secure setup page not started: %s", exc)
    log.info("phone page on port %d (http://easyscreen-pi.local%s)", port, "" if port == 80 else ":%d" % port)
    return srv


LOGIN = """<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>EasyScreen Pi box</title><style>
body{font:16px/1.4 system-ui,sans-serif;margin:0;background:#0f1217;color:#e6e9ef;display:flex;min-height:100vh;align-items:center;justify-content:center}
form{background:#181c23;border:1px solid #2a303b;border-radius:14px;padding:22px;width:min(340px,90vw)}
h1{margin:0 0 14px;display:flex;align-items:center;justify-content:center;gap:12px}h1 img{width:56px;height:56px}.name{display:flex;flex-wrap:wrap;column-gap:.3em;min-width:0;line-height:1.15;font-size:25px;color:#f3f4f7}.name b,.name span{white-space:nowrap}.name em{font-style:normal;color:#ff9a00}.name span{font-weight:400}input,button{font:inherit;width:100%;box-sizing:border-box;padding:11px;border-radius:9px;border:1px solid #363d4a;background:#20252e;color:inherit;margin:6px 0}
button{background:linear-gradient(90deg,#ffb000,#ff9a00);color:#1a1100;font-weight:700;border:0}.m{color:#9aa4b4;font-size:14px}
</style></head><body><form method="post" action="/login"><h1><img src="__LOGO__" alt=""><span class="name"><b>Easy<em>Screen</em></b><span>Pi Control Center</span></span></h1>
<input type="password" name="password" placeholder="Pi password" autocomplete="current-password" autofocus>
<button>Log in</button><div class="m">__MSG__</div></form></body></html>""".replace("__LOGO__", LOGO_URI)

PAGE = r"""<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>EasyScreen Pi box</title><style>
:root{color-scheme:dark;--bg:#10151c;--card:#18212c;--line:#303d4c;--tx:#edf1f7;--mu:#a3b1c1;--am:#ffad38;--ok:#55d6a0;--bad:#ff8185;--control:#202c3a}
*{box-sizing:border-box}[hidden]{display:none!important}body{font:15px/1.5 system-ui,sans-serif;margin:0;background:var(--bg);color:var(--tx);display:grid;grid-template-columns:226px minmax(0,1fr);grid-template-rows:auto 1fr;min-height:100vh}
header{grid-column:1/-1;display:flex;align-items:center;gap:16px;min-height:74px;padding:12px 24px;background:#151e29;border-bottom:1px solid var(--line);position:sticky;top:0;z-index:1001}
header h1{margin:0;display:flex;align-items:center;gap:12px;min-width:0;flex:1}header h1 img{display:block;width:56px;height:56px}.name{display:flex;flex-wrap:wrap;column-gap:.3em;min-width:0;line-height:1.15;font-size:25px;color:#f3f4f7}.name b,.name span{white-space:nowrap}.name em{font-style:normal;color:#ff9a00}.name span{font-weight:400}
#navtoggle{display:none}#out{margin-left:auto;white-space:nowrap}
nav{position:sticky;top:74px;align-self:start;height:calc(100dvh - 74px);overflow-y:auto;background:#151e29;border-right:1px solid var(--line);padding:18px 12px;z-index:1000}
.navgroup{margin-bottom:22px}.navlabel{display:block;font-size:11px;text-transform:uppercase;letter-spacing:.105em;color:var(--mu);font-weight:700;padding:0 11px 7px}
nav button{width:100%;text-align:left;display:flex;align-items:center;gap:10px;background:transparent;border:1px solid transparent;border-radius:7px;padding:9px 11px;margin:2px 0;color:var(--mu);font-weight:600}
nav button:hover{background:#243242;color:var(--tx)}nav button.on{background:#332919;color:#ffc26c;border-color:#5e4526}nav button.on:before{background:var(--am)}
nav button:before{content:"";width:5px;height:5px;border-radius:50%;background:#536579;flex:none}
main{width:100%;min-width:0;max-width:1640px;margin:0 auto;padding:26px clamp(16px,3vw,42px) 42px;align-self:start}
.pagehead{margin:0 0 23px}.pagehead h2{font-size:clamp(23px,3vw,31px);line-height:1.2;letter-spacing:-.035em;margin:0 0 4px}.pagehead p{margin:0;color:var(--mu);font-size:14px}
main>section{min-width:0;display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:16px;align-items:start}.wide,.sectionlabel{grid-column:1/-1}.sectionlabel{font-size:17px;margin:10px 0 -5px;font-weight:700;color:#e0e8f3}
.card{min-width:0;background:var(--card);border:1px solid var(--line);border-radius:12px;padding:18px 20px;margin:0;overflow-wrap:anywhere}.card h2{font-size:16px;margin:0 0 13px;letter-spacing:-.02em;color:#f4f7fb}.card p{margin:0 0 12px}
button,select,input{font:inherit;color:inherit;background:var(--control);border:1px solid #435369;border-radius:7px;padding:9px 12px;min-width:0}
button,.btnl,summary{cursor:pointer}button:hover:not(:disabled),.btnl:hover{border-color:#778da6;background:#2a3b4e}button:disabled{opacity:.45;cursor:default}
button:focus-visible,a:focus-visible,input:focus-visible,select:focus-visible,summary:focus-visible{outline:2px solid var(--am);outline-offset:3px}
button.pri{background:var(--am);color:#241500;border-color:var(--am);font-weight:750}button.pri:hover:not(:disabled){background:#ffc16a;color:#241500}
.row{display:flex;justify-content:space-between;align-items:baseline;gap:14px;padding:10px 0;border-bottom:1px solid var(--line)}.row:last-child{border:0}
.row span:first-child{color:var(--mu);flex:1 1 45%;min-width:0;overflow-wrap:anywhere}.row span:last-child{flex:1 1 55%;min-width:0;overflow-wrap:anywhere;text-align:right;font-weight:550}
.ok{color:var(--ok)}.bad{color:var(--bad)}.warn{color:var(--am)}.mu{color:var(--mu);font-size:13px}.btns{display:flex;flex-wrap:wrap;gap:8px;margin-top:14px}
.metricgrid{grid-column:1/-1;display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:12px}.metric{background:var(--card);border:1px solid var(--line);border-top:3px solid #536579;border-radius:10px;padding:13px 15px;min-width:0;overflow-wrap:anywhere}.metric.ok{border-top-color:var(--ok)}.metric.bad{border-top-color:var(--bad)}.metric .metricvalue{font-size:20px;font-weight:750;line-height:1.3;margin-top:5px}.metric .metriclabel{font-size:12px;color:var(--mu);font-weight:650}
label{display:block;margin:10px 0 5px;color:var(--mu);font-size:13px;font-weight:550}input,select{width:100%}input[type=checkbox]{accent-color:var(--am);width:auto}
table{width:100%;border-collapse:collapse}th,td{text-align:left;padding:9px 6px;border-bottom:1px solid var(--line)}td input{width:auto}#statechoices{max-height:42vh;overflow:auto}.tasktext{overflow-wrap:anywhere}.tablewrap,#arules,#avers{max-width:100%;overflow-x:auto}
fieldset{min-width:0;margin:0;border:1px solid var(--line);border-radius:10px;padding:12px 16px 16px;background:#121b25}legend{font-size:15px;font-weight:700;color:var(--tx);padding:0 5px}.settingsgrid{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:16px}
pre{white-space:pre-wrap;overflow-wrap:anywhere;font:12px/1.4 ui-monospace,monospace;background:#0c1118;border:1px solid var(--line);border-radius:8px;padding:12px;max-height:60vh;overflow:auto}
#map{height:min(64vh,680px);border:1px solid var(--line);border-radius:12px;background:#1b2633;z-index:0}.legend span.dot{display:inline-block;width:12px;height:12px;border-radius:50%;margin:0 4px 0 10px;vertical-align:middle}.legend span.sq{display:inline-block;width:10px;height:10px;margin:0 4px 0 10px;vertical-align:middle}
.btnl{display:inline-block;color:inherit;text-decoration:none;background:var(--control);border:1px solid #435369;border-radius:7px;padding:9px 12px}
button.big{flex:1 1 120px;padding:15px;font-size:16px}.lr{display:flex;align-items:center;flex-wrap:wrap;gap:8px;padding:8px 0;border-bottom:1px solid var(--line)}.lr span{flex:1;min-width:0}.lr button{padding:6px 10px}
.hit{padding:9px 0;border-bottom:1px solid var(--line)}.hit b{color:var(--am)}details{margin-top:12px}summary{color:var(--mu);font-weight:600}
@media(max-width:1000px){body{grid-template-columns:190px minmax(0,1fr)}main{padding:20px 18px}.metricgrid{grid-template-columns:repeat(2,minmax(0,1fr))}}
@media(max-width:850px){main>section,.settingsgrid{grid-template-columns:minmax(0,1fr)}}
@media(max-width:670px){body{display:block}header{min-height:62px;padding:10px 12px;gap:8px}header h1{gap:8px}header h1 img{width:42px;height:42px}.name{font-size:18px}#navtoggle{display:block}#out{font-size:13px;padding:8px}nav{display:none;position:fixed;top:62px;left:0;right:0;height:auto;max-height:calc(100dvh - 62px);border-bottom:1px solid var(--line);border-right:0;box-shadow:0 14px 30px #0008;grid-template-columns:repeat(2,minmax(0,1fr));gap:8px;padding:12px}body.nav-open nav{display:grid}.navgroup{margin:0}.navlabel{font-size:10px;padding:0 7px 4px}nav button{font-size:13px;padding:8px 7px}main{padding:18px 12px 28px}.card{padding:15px}.metricgrid{gap:8px}.metric{padding:10px}.metric .metricvalue{font-size:17px}.pagehead{margin-bottom:16px}#map{height:55vh}.row{gap:8px}}
@media(max-width:350px){header h1 img{display:none}header{gap:5px}.metricgrid{grid-template-columns:minmax(0,1fr)}}
.mapcontrols{display:flex;flex-wrap:wrap;align-items:center;gap:8px}.mapcontrols select{flex:1 1 160px;width:auto}.mapcontrols button{flex:none}body.map-expanded{grid-template-columns:minmax(0,1fr)}body.map-expanded nav,body.map-expanded #navtoggle{display:none!important}body.map-expanded main{max-width:none}body.map-expanded #map{height:78vh;height:78dvh;min-height:320px}@media(max-width:670px){body.map-expanded #map{height:68vh;height:68dvh;min-height:260px}.mapcontrols select{flex-basis:115px}}
</style></head><body>
<header><button id="navtoggle" aria-expanded="false" aria-controls="navigation" aria-label="Toggle navigation">Menu</button><h1><img src="__LOGO__" alt=""><span class="name"><b>Easy<em>Screen</em></b><span>Pi Control Center</span></span></h1><button id="out">Log out</button></header>
<nav id="navigation" aria-label="Pi navigation">
<div class="navgroup"><span class="navlabel">Overview</span><button data-t="status" aria-controls="t-status" aria-current="page" class="on">Dashboard</button><button data-t="health" aria-controls="t-health">System health</button></div>
<div class="navgroup"><span class="navlabel">Drive &amp; learning</span><button data-t="map" aria-controls="t-map">Drive map</button><button data-t="learn" aria-controls="t-learn">Learning</button><button data-t="acc" aria-controls="t-acc">Accuracy</button></div>
<div class="navgroup"><span class="navlabel">Configuration</span><button data-t="setup" aria-controls="t-setup">Setup</button><button data-t="settings" aria-controls="t-settings">Settings</button><button data-t="wifi" aria-controls="t-wifi">Wi-Fi networks</button></div>
<div class="navgroup"><span class="navlabel">Maintenance</span><button data-t="backups" aria-controls="t-backups">USB backups</button><button data-t="update" aria-controls="t-update">Software updates</button><button data-t="tools" aria-controls="t-tools">Tools &amp; logs</button></div>
</nav>
<main><div class="pagehead"><h2 id="pagetitle">Dashboard</h2><p id="pagesub">Live equipment, observations and system status.</p></div>
<section id="t-setup" hidden>
<div class="card wide"><h2>New SD card? Choose how to start</h2><p class="mu"><strong>Start fresh</strong> erases a drive and encrypts it. <strong>Reconnect</strong> brings back the drive you already use, without erasing it. <strong>Restore a backup</strong> loads a backup file from your computer onto a prepared encrypted drive.</p><div class="btns"><button data-start="setupcard">Start fresh</button><button data-start="reconnectcard">Reconnect my drive</button><button data-start="transfercard">Restore a backup</button></div></div>
<div class="card"><h2>Set up your Pi</h2><div id="setupready" class="mu"></div><div class="btns"><button id="srefresh">Refresh equipment</button><button id="snetwork">Test internet</button><button id="supdates">Check software updates</button></div><div id="setupnet"></div></div>
<div class="card"><h2>Equipment and home state</h2><div id="setuphw"></div><p class="mu">Select the equipment you intend to use in Settings. An intentionally omitted Spotter, SDR or storage drive will not count as a fault.</p><button id="ssettings">Open equipment settings</button></div>
<div class="card wide"><h2>Prepare state data</h2><div class="mu">Build maps locally on USB storage. A single state can take a long time; several states may take hours. Keep the Pi powered, connected to home Wi-Fi, and leave the USB drive attached. You can close this browser; completed stages are kept if a later stage fails.</div>
<label for="statesearch">Find a state</label><input id="statesearch" placeholder="State name or abbreviation">
<div id="statechoices"><table><thead><tr><th>State</th><th>Map + places</th><th>FCC</th></tr></thead><tbody id="statebody"></tbody></table></div>
<div class="btns"><button id="prepare" class="pri">Prepare / resume selected</button></div><div id="smsg" class="mu"></div><div id="maptasks"></div><div id="setupprogress" hidden><p id="progresstext"></p><progress id="progressbar" max="100" style="width:100%"></progress></div><pre id="setupjob" hidden></pre></div>
<div class="card wide"><h2>Pair display and finalize</h2><p class="mu">On the EasyScreen display (connected to your detector), open Menu &gt; Pair phone. Wait until Display is working in the equipment checklist.</p><button id="spair">Pair again</button><div id="spairmsg" class="mu"></div>
<label><input id="protect" type="checkbox" style="width:auto"> Protect SD card after validation (recommended; reboots once)</label><button id="sfinish" class="pri">Validate and finish setup</button><div id="finishmsg" class="mu"></div></div>
</section>
<section id="t-health" hidden>
<div class="metricgrid" id="healthmetrics"></div>
<div class="card"><h2>Equipment health</h2><div id="healthrows"></div><div class="btns"><button id="hrefresh">Refresh</button><a class="btnl" href="/api/diagnostic-report">Export health report</a></div></div>
<div class="card"><h2>Network &amp; storage</h2><div id="networkrows"></div><div class="btns"><button id="hnet">Test external services</button></div><div id="hnetrows"></div></div>
<h3 class="sectionlabel">Equipment diagnostics</h3>
<div class="card"><h2>Spotter</h2><div id="spotrows"></div></div>
<div class="card"><h2>Radio receivers</h2><div id="sdrows"></div></div>
<div class="card"><h2>Display Bluetooth</h2><div id="displayrows"></div></div>
<div class="card wide"><h2>USB storage diagnostics</h2><p class="mu">Read-only inspection. No drive can be formatted or migrated here. System and swap disks are protected; other disks are not authorized for formatting.</p><div class="btns"><button id="storageinspect">Inspect storage</button></div><div id="storageinspectmsg" class="mu" role="status">Select Inspect storage to check connected drives.</div><div id="storageinspectrows"></div></div>
<div class="card"><h2>Pi system &amp; hardware</h2><div id="hwrows"></div></div>
<h3 class="sectionlabel">System maintenance</h3>
<div class="card"><h2>Installed data</h2><div id="hdata"></div><div class="btns"><button id="hprep">Manage state data / retry</button></div></div>
<div class="card"><h2>Maintenance shortcuts</h2><div class="btns"><button id="hsetup">Review setup</button><button id="htools">Tools and logs</button></div></div></section>
<section id="t-status"><div class="metricgrid" id="overviewmetrics"></div><div class="card"><h2>Was that police?</h2><div class="mu">Tap right after passing something. It saves the spot and what was around, so the Pi learns what police cars near you look like.</div>
<div class="btns"><button class="pri big" data-m="1" data-b="seen">Police here: I saw it</button><button class="big" data-m="0" data-b="seen">Not police: I saw it</button></div>
<div class="btns"><button data-m="1" data-b="believed">Police, guessing</button><button data-m="0" data-b="believed">Not police, guessing</button></div><div class="mu">A guess counts half as much as a sighting.</div><div class="mu" id="mmsg"></div></div>
<div class="card"><h2>Equipment readiness</h2><div id="hl"></div></div><div class="card"><h2>Live system details</h2><div id="st"></div></div><div class="card"><h2>Live observations</h2><div id="hits" class="mu">None.</div></div></section>
<section id="t-map" hidden><div class="card wide"><div class="mapcontrols"><select id="drive" aria-label="Drive"></select><select id="mapstate" aria-label="Offline map state" hidden></select><button id="mapexpand" aria-controls="map" aria-pressed="false">Expand map</button></div><div id="stats" class="mu" style="margin-top:8px"></div></div>
<div id="map" class="wide"></div><div class="card legend mu wide"><span class="dot" style="background:#3b82f6"></span>detector alert <span class="dot" style="background:#ff9a00"></span>Pi alert <span class="dot" style="background:#e5c07b;width:9px;height:9px"></span>Pi hint
<span class="dot" style="background:#3ccf85"></span>police (your mark) <span class="dot" style="background:#9aa4b4"></span>not police <span class="sq" style="background:#1d4ed8"></span>police station <span class="sq" style="background:#a855f7"></span>plate reader
<div style="margin-top:6px">Filled: matched (a detector alert with a Pi hit within 30 s / 500 m, or the other way round). Hollow: only one of them saw it.</div></div>
<div class="card"><h2>Without a place (no GPS fix)</h2><div id="nopos" class="mu">None.</div></div>
<div class="card"><div class="btns"><a id="csv" class="btnl">Download CSV</a><a id="gpx" class="btnl">Download GPX</a></div><div class="mu" id="mapnote"></div></div></section>
<section id="t-learn" hidden>
<h3 class="sectionlabel">Automatic encounter recording</h3>
<div class="card wide"><h2>Automatic learning from radar encounters</h2>
<p class="mu">Records scanner observations near strong Ka, laser and selected K-band alerts. These are unconfirmed associations, not proof of police presence. Review-only; no live alert rules are added automatically.</p>
<div id="autostatus" class="mu"></div><div class="btns"><button id="autorefresh">Refresh</button><button id="autosettings">Recording settings</button><button id="autoclear">Clear automatic evidence</button></div>
<details><summary>Recent encounters (local only)</summary><div id="autorecent"></div></details></div>
<div class="card wide"><h2>Recurring signature candidates</h2><p class="mu">Encounter counts count each signature once per encounter. Background counts are 30-second observation windows outside captures. Manual marks are separate evidence. Approve/reject reviews the candidate only.</p><details><summary>Show the list <span id="autocount"></span></summary><div id="autopatterns" style="max-height:60vh;overflow:auto"></div></details></div>
<div class="card wide"><h2>Share automatic learning — privacy filtered</h2><div class="mu">Only aggregate counts and repeated, allowed technical signatures. No maps, coordinates, times, state, device addresses, arbitrary names, Wi-Fi network names, device identifiers or individual encounters. Reports are cumulative. Nothing is sent automatically.</div>
<div class="mu consent">By sending a report you agree that the EasyScreen owner may keep it and use it, permanently, to research and improve EasyScreen. It cannot be withdrawn once sent. The report and combined database are not published. Only the report is imported, not your email address, though your email stays in the owner's mailbox until deleted.</div>
<div class="btns"><button id="autopreview">Preview report</button><button id="autodownload" hidden>Download report</button><button id="autoarchive" hidden>Download archive report</button><button id="autoemail" hidden>Email report</button></div><div id="autosharemsg" class="mu"></div><pre id="autosharepreview" hidden></pre></div>
<h3 class="sectionlabel">Manual observations &amp; review</h3><div class="card wide"><h2>Learned from your marks</h2><div class="mu">The Pi notes which devices were around when you marked police or not police. Approve what looks right: police gear is then reported (and counts in combinations); ignored things never show.</div></div>
<div class="card"><h2>Looks like police gear</h2><div id="lsp" class="mu">Nothing yet: mark a few police cars.</div></div>
<div class="card"><h2>Looks like not police</h2><div id="lsi" class="mu">Nothing yet.</div></div>
<div class="card"><h2>Reported as police gear (approved)</h2><div id="lru" class="mu">None.</div></div>
<div class="card"><h2>Ignored</h2><div id="lig" class="mu">None.</div></div>
<div class="card wide"><h2>Share what it learned</h2><div class="mu">Helps improve the police-gear list every Pi box gets. It sends the patterns learned from your marks (makers, name patterns) and the Accuracy numbers, with the month, your selected state, software versions and a random ID that links this box's files. Never: device addresses, locations, routes, exact times, your Wi-Fi or box name. Untick any pattern you'd rather keep; the Accuracy numbers are always included.</div>
<div class="mu consent">By sending a report you agree that the EasyScreen owner may keep it and use it, permanently, to research and improve EasyScreen. It cannot be withdrawn once sent. The report and combined database are not published. Only the report is imported, not your email address, though your email stays in the owner's mailbox until deleted.</div>
<div class="btns"><button id="shp">Show what would be shared</button></div><div id="shl"></div>
<details id="shfull" hidden open><summary>Exactly what will be sent</summary><pre id="shjson" style="white-space:pre-wrap;word-break:break-all;max-height:320px;overflow:auto"></pre></details>
<div class="btns" id="shb" hidden><button class="pri" id="shm">Email it</button><button id="shd">Download the file</button></div><div class="mu" id="shmsg"></div></div></section>
<section id="t-acc" hidden><div class="card"><h2>How right has it been?</h2><div class="mu">Pi alerts less than a minute apart count as one encounter. "Police here" makes it right, "Not police" wrong; with no mark, or both, it is unknown. NOT POLICE on a Pi alert judges only that device. A percentage appears once 30 encounters are right or wrong. Guesses count half, and only in the "With guesses" column.</div>
<div class="btns"><select id="adrive" style="flex:1"></select></div></div>
<div class="card"><h2>Replay a rule change</h2><div class="mu">Runs saved encounters through today's combination rule and your change. Live alerts stay as they are.</div>
<label for="rwin">Seconds apart that still count as together (now 60)</label><input id="rwin" type="number" min="5" max="120" value="60">
<label><input type="checkbox" id="rstrong" checked> Two kinds with a strong one alert (now on)</label>
<label><input type="checkbox" id="rplain"> Two ordinary kinds alert (now off)</label>
<label><input type="checkbox" id="rappr"> Combinations alert only when approaching (now off)</label>
<div class="btns"><button id="rrun">Run replay</button></div><div id="rout" class="mu"></div></div>
<div class="card"><h2>Encounters and marks</h2><div id="asum" class="mu"></div></div>
<div class="card wide"><h2>By rule and combination</h2><div id="arules" class="mu">No hits logged yet.</div></div>
<div class="card wide"><h2>By program version</h2><div class="mu">After an update, compare: did the share right go up without more police marks going unalerted?</div><div id="avers" class="mu"></div></div></section>
<section id="t-settings" hidden><div class="card wide"><h2>Configuration</h2><div id="set" class="settingsgrid"></div><div class="btns"><button class="pri" id="save">Save and restart</button></div><div class="mu" id="setmsg"></div></div></section>
<section id="t-backups" hidden>
<div class="card wide"><h2>Encrypted USB backups</h2><p class="mu">Back up all files on the active EasyScreen USB, including maps and a consistent copy of your intelligence database. Keep the Pi parked and powered, with both USB drives connected. Do not run other programs that write to either drive. Creating or verifying a backup never formats a drive. To restore one, use Prepare encrypted storage below.</p>
<div id="backupstatus" role="status" class="mu">Checking backup readiness…</div><div id="backupcapacity"></div>
<details id="backuphelp"><summary>Connection and storage requirements</summary><p class="mu">For privacy, open this installer through an SSH tunnel from your computer, not the normal Wi-Fi address. In a terminal use:</p><pre>ssh -L 127.0.0.1:8080:127.0.0.1:80 &lt;pi-user&gt;@easyscreen-pi.local</pre><p class="mu">Verify the Pi SSH host key against your existing trusted connection. Keep SSH connected, then open <a href="http://127.0.0.1:8080" class="btnl">Local installer</a>. Use the Pi's configured web port instead of 80 if different. The secure (https) page also works. Plug in a separate EXT4 backup USB and press Mount backup drive. Unencrypted backup media also requires safe RAM staging with no active swap. Do not unplug either drive during a job.</p></details>
<div class="btns"><button id="backupmount">Mount backup drive</button><button id="backuprelease">Release backup drive</button><button id="backuprefresh">Refresh</button></div><div id="backupdrivenote" class="mu" role="status"></div></div>
<div class="card"><h2>Create backup</h2><p class="mu">Choose an independent recovery passphrase of at least 16 printable characters. Keep it somewhere safe; it is required even if the original Pi is lost.</p>
<label for="backupsecret">Recovery passphrase</label><input id="backupsecret" type="password" autocomplete="new-password" disabled>
<label for="backupconfirm">Confirm recovery passphrase</label><input id="backupconfirm" type="password" autocomplete="new-password" disabled>
<div class="btns"><button id="backupcreate" class="pri" disabled>Create and verify backup</button></div></div>
<div class="card"><h2>Backup progress</h2><div id="backupjob" role="status" aria-live="polite" class="mu">No backup running.</div><progress id="backupprogress" hidden style="width:100%"></progress><p class="mu">Verification checks the complete archive and the SQLite database. You can close this page; the job continues while the Pi stays powered.</p></div>
<div class="card wide"><h2>Saved backups</h2><p class="mu">Download a verified encrypted backup to your computer and retain a separate copy. Verification status is session-local to the Pi service; after restart, verify again with your recovery passphrase.</p><div id="backuplist" class="mu">No backups listed.</div>
<div id="backupverifyform" hidden><label for="backupverifysecret">Recovery passphrase for selected backup</label><input id="backupverifysecret" type="password" autocomplete="off"><div class="btns"><button id="backupverify" class="pri">Verify selected backup</button><button id="backupcancel">Cancel</button></div></div></div>
<div class="card wide" id="hardwaretestcard" hidden><h2>Spare USB hardware test</h2><p class="mu">Optional testing only. Disconnect your original USB. This test creates an isolated 320 MiB encrypted disk image on the spare USB using synthetic data. It does not format the physical USB or change your production key. Keep the Pi powered during testing. Open this installer via the SSH tunnel described above.</p><div id="hardwaretestconnection" hidden><p class="mu">Keep the SSH session open. Open <a href="http://127.0.0.1:8080">http://127.0.0.1:8080</a> and log in there, not at the Pi's LAN address. See Connection and storage requirements above.</p></div><div id="hardwaretestdeps" hidden><p class="mu">If tools are missing, temporarily disable SD overlay protection and reboot, then use SSH with stable power and Internet access:</p><pre>sudo apt-get update &amp;&amp; sudo apt-get install -y age cryptsetup e2fsprogs util-linux</pre><p class="mu">Re-enable SD protection after installing and rebooting. Refresh this panel.</p></div><div id="hardwareteststatus" role="status" class="mu">Not inspected.</div><div id="hardwaretestdetails"></div><label for="hardwaretestconfirm">Type the displayed test confirmation</label><input id="hardwaretestconfirm" autocomplete="off" disabled><div class="btns"><button id="hardwaretestrefresh">Inspect spare USB</button><button id="hardwareteststart" class="pri" disabled>Run isolated hardware test</button></div><div id="hardwaretestrecovery" hidden><p class="mu">Only the synthetic image recorded by this test can be removed here. Legacy or unverified artifacts are retained for manual review.</p><label for="hardwaretestrecoverconfirm">Type the displayed recovery confirmation</label><input id="hardwaretestrecoverconfirm" autocomplete="off"><button id="hardwaretestrecover" disabled>Remove verified test image</button></div><div id="hardwareteststeps"></div><p class="mu">Physical partition conversion, persistent SD enrollment and true power-cut recovery are not tested by this mode.</p></div>
<div class="card wide" id="reconnectcard"><h2>Reconnect my existing drive</h2><p class="mu">For a new or re-written SD card. Plug in your encrypted EasyScreen drive and enter its drive recovery passphrase. Nothing on it is erased. Pair the display again afterwards.</p>
<label>Drive recovery passphrase<input id="reconnectpass" type="password" autocomplete="off"></label>
<label><input id="reconnectsettings" type="checkbox" checked> Restore the settings, ride-along list and Wi-Fi networks saved on the drive</label>
<label><input id="reconnectswitch" type="checkbox"> Switch this Pi away from the encrypted drive it uses now (only if it has one)</label>
<button id="reconnectstart" class="pri">Reconnect drive</button><div id="reconnectmsg" class="mu" role="status"></div></div>
<div class="card wide" id="transfercard"><h2>Backup file for your computer</h2><p class="mu">One encrypted file with your drive log, marks and learning. No second drive needed. Offline maps are left out and downloaded again after a restore. Use the secure (https) page and keep the Pi powered.</p>
<label>Backup passphrase (16 characters or more; write it down)<input id="exportpass" type="password" autocomplete="new-password"></label>
<label>Repeat passphrase<input id="exportrepeat" type="password" autocomplete="new-password"></label>
<div class="btns"><button id="exportstart" class="pri">Make backup</button><a id="exportlink" class="btnl" hidden>Download backup</a></div><div id="exportmsg" class="mu" role="status"></div>
<h3>Restore from a backup file</h3><p class="mu">Prepare or reconnect an encrypted drive first. The data on it now is set aside on the drive until the next restore.</p>
<label>Backup file<input id="importfile" type="file" accept=".age"></label>
<label>Passphrase of that backup<input id="importpass" type="password" autocomplete="off"></label>
<label><input id="importsettings" type="checkbox" checked> Also restore saved settings and Wi-Fi networks</label>
<button id="importstart" class="pri">Upload and restore</button><div id="importmsg" class="mu" role="status"></div></div>
<div class="card wide" id="setupcard"><h2>Prepare encrypted storage</h2>
<p class="mu">Turns a new or unneeded USB drive into encrypted EasyScreen storage. <strong>Everything on that drive is erased.</strong> Plug in only that drive. It must have one exFAT, FAT32 or EXT4 partition, as most new drives do.</p>
<div id="setupsecure" hidden><p class="mu">Passphrases are only accepted over an encrypted connection. Open the secure page. Your browser warns once because the Pi makes its own certificate; check that its SHA-256 fingerprint matches.</p><p><a id="setuplink" class="btnl">Open secure page</a></p><p class="mu" id="setupprint"></p></div>
<div class="btns"><button id="setupinspect">Check the drive</button></div><div id="setupstatus" class="mu" role="status"></div><div id="setuprows"></div>
<div id="setupform" hidden><label>Type the displayed confirmation<input id="setuptyped" autocomplete="off"></label>
<label>New drive recovery passphrase (write it down; it cannot be reset)<input id="setuppass" type="password" autocomplete="new-password"></label>
<label>Repeat passphrase<input id="setuprepeat" type="password" autocomplete="new-password"></label>
<label>Start the drive with<select id="setuprestore"><option value="">An empty database</option></select></label>
<div id="setuprestorepass" hidden><label>Passphrase of that backup<input id="setupbackup" type="password" autocomplete="off"></label></div>
<label><input id="setupnodata" type="checkbox"> Nothing on this drive is needed.</label>
<label><input id="setupthorough" type="checkbox"> Also overwrite the whole drive first (takes hours; not a guaranteed secure erase on flash).</label>
<label id="setupswitch" hidden><input id="setupreplace" type="checkbox"> Switch this Pi to the new drive. Your current drive's data is not copied unless you restore a backup of it, so keep that drive.</label>
<button id="setupstart" class="pri">Erase and prepare drive</button></div>
<div id="setuprecover" class="mu" hidden><p>A setup was interrupted. Your backups and earlier drive are unchanged. Press Cancel, format the half-prepared drive as exFAT on a computer, then start again.</p></div>
<button id="setupcancel" hidden>Cancel the unfinished setup</button></div>
<div class="card wide"><h2>Move to an encrypted USB using your computer</h2>
<p class="mu">Keep the original USB intact. Keep the R8-tested spare in use, plug in the original and press Mount my original read-only. Use the secure page and stable power. The Pi temporarily makes the system SD writable to save one authenticated encrypted archive (requires at least 1 GiB of free space after the backup); save another on an independent Windows drive and select that saved file for full readback verification. No formatting occurs here.</p>
<div class="btns"><button id="computerinspect">Inspect original and spare</button></div>
<div id="computerstatus" class="mu" role="status"></div><div id="computerrows"></div>
<div id="computercreate" hidden><label>Type the displayed original backup confirmation<input id="computertyped" autocomplete="off"></label>
<label>Independent backup recovery passphrase<input id="computerpass" type="password" autocomplete="new-password"></label>
<label>Repeat passphrase<input id="computerrepeat" type="password" autocomplete="new-password"></label>
<button id="computerstart">Create and verify encrypted backup</button></div>
<div id="computerreadback" hidden><p><a id="computerdownload" class="btnl">Download encrypted backup</a></p>
<label>Choose the saved encrypted archive<input id="computerfile" type="file" accept=".age"></label>
<label><input id="computersaved" type="checkbox"> I saved this file on independent computer storage and will keep it there through migration.</label>
<button id="computerverify">Verify saved Windows backup</button></div>
<div id="computersteps" hidden><p><strong>1. Keep both encrypted copies,</strong> then remove the original and keep it unchanged.</p>
<div class="btns"><button id="computerrelease">Safely release original</button></div>
<p><strong>2. Unplug the original.</strong> Leave the tested spare connected and wait two minutes.</p>
<p><strong>3. Erase the spare and restore.</strong> Only the tested spare is erased. This can take hours; keep power connected.</p>
<label>Type: <code id="computerphrase"></code><input id="computererase" autocomplete="off"></label>
<label>Backup recovery passphrase<input id="computerbackup" type="password" autocomplete="off"></label>
<label>New, different drive recovery passphrase<input id="computerdrive" type="password" autocomplete="new-password"></label>
<label>Repeat drive passphrase<input id="computerdrive2" type="password" autocomplete="new-password"></label>
<button id="computerprovision" class="pri">Erase spare and restore my data</button></div>
<div id="computerresume" hidden><p class="mu">A migration was interrupted. Keep the original and both backups. Resume only works after the file system was created, and never reformats.</p>
<label>Backup recovery passphrase<input id="resumebackup" type="password" autocomplete="off"></label>
<label>Drive recovery passphrase<input id="resumedrive" type="password" autocomplete="off"></label>
<button id="computerresumebtn">Resume restore</button></div>
<div class="btns"><button id="computermount">Mount my original read-only</button></div></div>
<div class="card wide"><h2>Move to encrypted replacement USB</h2><p class="mu">Keep the original drive unchanged. Use only the spare that passed the isolated hardware test. Two independent EXT4 backup USBs and separate backup and drive recovery passphrases are required. The replacement is erased; the original is not.</p><div class="btns"><button id="migrationinspect">Check migration readiness</button></div><div id="migrationstatus" class="mu" role="status">Read-only readiness check.</div><div id="migrationrows"></div>
<details><summary>Offline migration steps (SSH)</summary><p class="mu">Do not start until the tested spare and two independently mounted backup drives have been verified. If a backup disk is not encrypted, private RAM staging requires no active swap. Stable external power is required; the full spare overwrite and readback may take hours. The browser disconnects when the service stops.</p><div><div><strong>1. </strong>Disconnect the tested spare. Connect the original EasyScreen USB, ensure it is mounted at /mnt/easyscreen-usb, and connect the two independent backup drives mounted at /mnt/easyscreen-backups and /mnt/easyscreen-backups-copy. Check the devices first; never use a guessed disk path.</div><div><strong>2. </strong>In SSH, stop the Pi service and freeze the original read-only:<pre>cd /opt/easyscreen-pi
sudo systemctl stop easyscreen-pi
sudo mount -o remount,ro /mnt/easyscreen-usb
sudo venv/bin/python -m easyscreen_pi.replacement prepare</pre>Confirm the identified original and enter your backup passphrase in the terminal. Wait for both copies to verify.</div><div><strong>3. </strong>Unmount the original cleanly:<pre>sudo umount /mnt/easyscreen-usb</pre>Only after successful unmount disconnect and retain the original. Keep the service stopped. Connect the tested spare (unmounted) and leave both backup drives mounted. Wait for two quiet minutes.</div><div><strong>4. </strong>Inspect, then provision only the tested spare:<pre>sudo venv/bin/python -m easyscreen_pi.replacement inspect
sudo venv/bin/python -m easyscreen_pi.replacement provision</pre>Confirm the exact spare and enter independent recovery passphrases. Do not interrupt or automatically retry a failed migration.</div><div><strong>5. </strong>After successful restoration and enrollment, start the service and verify encrypted USB status, history and maps. Reboot normally and check automatic unlock before relying on this drive.<pre>sudo systemctl start easyscreen-pi</pre></div></div><p class="mu">If interrupted, retain the original and both backups. The supervised resume command is only available for verified filesystem/restore stages; it never reformats. Request review before invoking it. In-place formatting remains disabled. A stolen Pi together with its automatic key is not protected by USB-only encryption. Before any provisioning begins, an offline <code>replacement cancel-prepared</code> command permits cancellation while keeping both archives. Once an enrollment exists, recovery requires supervised review.</p></details></div>
</section>
<section id="t-update" hidden><div class="card"><h2>Update from GitHub</h2><div class="mu">Uses the phone's hotspot (or home Wi-Fi). Nothing changes until you tap Install. Best while parked.</div>
<div class="btns"><button class="pri" id="check">Check for updates</button></div><div id="upd"></div><pre id="job" hidden></pre></div>
<div class="card"><h2>Offline map and places</h2><div id="mapst" class="mu"></div><div class="btns"><button id="mapb">Manage state data</button></div>
<div class="mu">Downloads your state's part of the OpenStreetMap world map (Protomaps, a few hundred MB) and its police stations and plate readers onto the USB drive. Use home Wi-Fi for this one, not the hotspot.</div></div></section>
<section id="t-wifi" hidden><div class="card"><h2>Saved Wi-Fi networks</h2><div id="nets" class="mu"></div></div>
<div class="card"><h2>Add a network</h2><label>Name (SSID)</label><input id="wssid" autocomplete="off"><label>Password</label><input id="wpsk" type="password" autocomplete="off">
<div class="btns"><button class="pri" id="wadd">Add</button></div><div class="mu" id="wmsg"></div></div></section>
<section id="t-tools" hidden><div class="card"><h2>Service &amp; display</h2><div class="btns"><button data-a="restart">Restart the service</button><button data-a="repair">Pair with the display again</button><button data-a="forget-rides">Forget devices riding in my car</button></div></div>
<div class="card"><h2>SD card &amp; power</h2><div class="btns"><button data-a="protect-on">Protect the SD card (restarts)</button><button data-a="protect-off">Unprotect the SD card (restarts)</button><button data-a="reboot">Restart the Pi</button></div></div>
<div class="wide mu" id="amsg" role="status"></div>
<div class="card wide"><h2>Check a review package</h2><div class="mu">Open a package exported by Intelligence Manager to view its counts. The Pi saves and changes nothing.</div><input id="reviewfile" type="file" accept=".json,application/json"><div id="reviewrows" role="status"></div></div>
<div class="card wide"><h2>Service log</h2><div class="btns"><button id="logb">Show the log</button><button id="logc">Copy</button></div><pre id="log" hidden></pre></div></section>
</main><script>
const $=id=>document.getElementById(id),esc=s=>String(s??"").replace(/[&<>"]/g,c=>({"&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;"}[c]));
async function api(p,b){const r=await fetch(p,b===undefined?{}:{method:"POST",headers:{"Content-Type":"application/json","X-ES":"1"},body:JSON.stringify(b)});
 if(r.status===401){location.reload();throw new Error("log in")}const j=await r.json();if(!r.ok)throw new Error(j.error||r.status);return j}
const descriptions={status:"Live equipment, observations and system status.",health:"Equipment readiness, connectivity, and individual diagnostic details.",map:"View drive activity and export recorded data.",learn:"Review encounter evidence and manage learned signatures.",acc:"Compare marked observations and system performance.",setup:"Prepare equipment, state data, and initial configuration.",settings:"Hardware, location, radio, learning and update preferences.",wifi:"Manage saved network connections.",update:"Check and install available software and data updates.",tools:"Service maintenance and diagnostics.",backups:"Create, verify and download independent encrypted USB backups."};
function closeNav(){document.body.classList.remove("nav-open");$("navtoggle").setAttribute("aria-expanded","false")}
$("navtoggle").onclick=()=>{const open=document.body.classList.toggle("nav-open");$("navtoggle").setAttribute("aria-expanded",String(open))};
function resizeMap(){requestAnimationFrame(()=>{if(lmap&&!$("t-map").hidden)lmap.invalidateSize({pan:false})})}
function setMapExpanded(on){closeNav();document.body.classList.toggle("map-expanded",on);$("mapexpand").textContent=on?"Restore layout":"Expand map";$("mapexpand").setAttribute("aria-pressed",String(on));resizeMap()}
$("mapexpand").onclick=()=>setMapExpanded(!document.body.classList.contains("map-expanded"));
document.addEventListener("keydown",e=>{if(e.key!=="Escape")return;if(document.body.classList.contains("nav-open")){closeNav();$("navtoggle").focus()}else if(document.body.classList.contains("map-expanded")){setMapExpanded(false);$("mapexpand").focus()}});
document.querySelectorAll("nav button[data-t]").forEach(b=>b.onclick=()=>{const t=b.dataset.t;document.querySelectorAll("nav button[data-t]").forEach(x=>{x.classList.toggle("on",x===b);if(x===b)x.setAttribute("aria-current","page");else x.removeAttribute("aria-current")});
 $("pagetitle").textContent=b.textContent;$("pagesub").textContent=descriptions[t];if(t!=="map"&&document.body.classList.contains("map-expanded"))setMapExpanded(false);closeNav();window.scrollTo(0,0);
 document.querySelectorAll("main>section").forEach(s=>s.hidden=s.id!=="t-"+t);if(t==="status")loadSt();if(t==="settings")loadSet();if(t==="wifi")loadNets();
 if(t==="setup")loadSetup(true);if(t==="backups"){loadUsbSetup();loadBackups();loadHardwareTest();loadComputer()}if(t==="health")loadHealth();if(t==="map")openMap().catch(e=>$("mapnote").textContent=e.message);if(t==="learn"){loadAutomatic();loadLearn().catch(e=>$("lsp").textContent=e.message)};if(t==="acc")loadAcc();if(t==="update"){loadMapSt();api("/api/job").then(showJob).catch(()=>{})}});
const row=(k,v,c)=>`<div class="row"><span>${esc(k)}</span><span class="${c||""}">${esc(v)}</span></div>`;
const nav=t=>document.querySelector('nav button[data-t="'+t+'"]').click();
const HL={ok:["working","ok"],down:["not working","bad"],wait:["waiting",""],off:["not used",""]};
function healthRows(items){return items.map(h=>row(h.name,HL[h.state][0]+(h.why?": "+h.why:""),HL[h.state][1])).join("")}
const metric=(name,val,cls="")=>`<div class="metric ${cls}"><div class="metriclabel">${esc(name)}</div><div class="metricvalue">${esc(val)}</div></div>`;
function readiness(items){const active=items.filter(h=>h.state!=="off"),working=active.filter(h=>h.state==="ok").length,down=active.filter(h=>h.state==="down").length;return {active:active.length,working,down}}
function readMetrics(items){const q=readiness(items);return metric("Equipment ready",q.working+" / "+q.active,q.working===q.active&&q.active?"ok":q.down?"bad":"")+metric("Needs attention",q.down,q.down?"bad":"ok")+metric("Not used",items.filter(h=>h.state==="off").length)+metric("Waiting",items.filter(h=>h.state==="wait").length)}
function dataRows(q,buttons){
 const inv=Object.fromEntries(q.inventory.map(x=>[x.state,x]));
 const all=[...new Set([...q.setup.maps,...q.setup.channels,...q.inventory.map(x=>x.state)])];
 function item(st,k,ok,label){const key=k+":"+st,t=q.setup.tasks[key]||{},chosen=(k==="channels"?q.setup.channels:q.setup.maps).includes(st);
  if(!chosen&&!ok)return "";
  const status=t.status==="running"&&q.job.running?"In progress":t.status==="failed"?"Failed: "+t.error:ok?"Ready":t.status==="pending"?"Interrupted / pending":"Pending";
  return '<div class="tasktext">'+row(st+" "+label,status,status==="Ready"?"ok":t.status==="failed"?"bad":"")+
  (buttons&&ok&&!q.job.running&&chosen?'<button data-refresh="'+key+'">Refresh '+esc(label)+'</button>':"")+'</div>';
 }
 return all.map(st=>{const x=inv[st]||{};return item(st,"map",x.map,"map"+(x.map?" ("+x.map_mb+" MB)":""))+item(st,"places",x.places,"locations")+item(st,"channels",x.channels,"FCC")}).join("")||"No states selected.";
}
let setupSnapshot=null;
function selections(){return {maps:[...document.querySelectorAll('#statebody input[data-kind="maps"]:checked')].map(x=>x.value),channels:[...document.querySelectorAll('#statebody input[data-kind="channels"]:checked')].map(x=>x.value)}}
function selectionSaved(q){const a=selections();return ["maps","channels"].every(k=>[...a[k]].sort().join(",")===[...q.setup[k]].sort().join(","))}
async function loadSetup(initial=false){
 try{const q=await api("/api/setup");setupSnapshot=q;
  if(initial||!$("statebody").children.length){
   $("statebody").innerHTML=Object.entries(q.states).sort((a,b)=>a[1].localeCompare(b[1])).map(([st,name])=>'<tr data-name="'+esc(st+" "+name).toLowerCase()+'"><td>'+esc(name+" ("+st+")")+(st===q.home?" · Home":"")+'</td>'+["maps","channels"].map(k=>'<td><input aria-label="'+esc(name+" "+k)+'" type="checkbox" data-kind="'+k+'" value="'+st+'"'+(q.setup[k].includes(st)?" checked":"")+'></td>').join("")+'</tr>').join("");
   $("protect").checked=q.setup.protect||q.protected;
   $("statebody").onchange=()=>{$("sfinish").disabled=true};
  }
  const check=q.setup.update_check||{};
  $("setupready").textContent=q.setup.complete?"Setup complete. Review or retry any stage here.":q.protected?"SD protection enabled — verify readiness and finish.":"Complete the equipment and data checks before finishing.";
  $("setupready").textContent+=" Software check: "+(check.pi_pending?"Pi update available":check.at?"Checked":"Not yet checked")+".";
  $("maptasks").innerHTML=dataRows(q,true);$("maptasks").querySelectorAll("[data-refresh]").forEach(b=>b.onclick=()=>prepare([b.dataset.refresh]));
  const p=q.job.progress;$("setupprogress").hidden=!q.job.running||!p;
  if(p){$("progresstext").textContent=p.task+(p.percent==null?" — working":" — "+p.percent+"%");if(p.percent==null)$("progressbar").removeAttribute("value");else $("progressbar").value=p.percent}
  $("setupjob").hidden=!q.job.lines.length;$("setupjob").textContent=q.job.lines.join("\n");
  $("prepare").disabled=q.job.running;$("sfinish").disabled=q.job.running||!selectionSaved(q);
  $("smsg").textContent=q.job.error||q.job.note||(!q.usb?"USB storage is not connected. Storage tasks will remain pending.":"USB storage detected.");
  const h=await api("/api/status");$("setuphw").innerHTML=healthRows(h.health)+row("Home state",q.home||"Not selected");
 }catch(e){$("smsg").textContent=e.message}
}
async function prepare(refresh=[]){if(!confirm("Build or retry the selected data? Large map and FCC downloads may take hours. Keep USB storage and home Wi-Fi connected."))return;
 try{const b=selections();b.refresh=refresh;await api("/api/setup/prepare",b);await loadSetup()}catch(e){$("smsg").textContent=e.message}}
$("prepare").onclick=()=>prepare();$("srefresh").onclick=()=>loadSetup();
$("statesearch").oninput=()=>document.querySelectorAll("#statebody tr").forEach(r=>r.hidden=!r.dataset.name.includes($("statesearch").value.toLowerCase()));
$("ssettings").onclick=()=>nav("settings");$("supdates").onclick=()=>{nav("update");$("check").click()};
$("spair").onclick=async()=>{if(!confirm("Put the display in Pair phone mode before continuing."))return;try{$("spairmsg").textContent=(await api("/api/action",{do:"repair"})).message}catch(e){$("spairmsg").textContent=e.message}};
$("sfinish").onclick=async()=>{try{$("finishmsg").textContent=(await api("/api/setup/finish",{protect:$("protect").checked})).message;await loadSetup()}catch(e){$("finishmsg").textContent=e.message}};
async function networkTest(id){$(id).textContent="Checking external services…";try{$(id).innerHTML=(await api("/api/connectivity")).map(x=>row(x.name,x.detail,x.reachable?"ok":"bad")).join("")}catch(e){$(id).textContent=e.message}}
$("snetwork").onclick=()=>networkTest("setupnet");$("hnet").onclick=()=>networkTest("hnetrows");
function storageSize(n){return Number.isFinite(n)&&n>=0?(n/1073741824).toFixed(2)+" GiB":"Unknown"}
function storageSpace(s){return s&&s.status==="reported"?row("Filesystem size",storageSize(s.total_bytes))+row("Used",storageSize(s.used_bytes))+row("Available",storageSize(s.available_bytes)):row("Filesystem space","Unknown / unavailable")}
function storageDetails(d){const f=d.filesystem||{},e=f.encryption;let out=row("Block capacity",storageSize(d.capacity_bytes))+row("Filesystem",f.type||"Unknown")+storageSpace(d.filesystem_space);
 if(e){out+=row("Encryption",e.version?"LUKS"+e.version:"LUKS (version unknown)")+row("Lock state",e.state||"Unknown");for(const m of e.mappings||[]){out+=row("Mapping",m.path)+row("Inner filesystem",m.filesystem_type||"Unknown")+row("Mapping capacity",storageSize(m.capacity_bytes))+storageSpace(m.filesystem_space)}}
 return out}
async function inspectStorage(){const button=$("storageinspect"),msg=$("storageinspectmsg"),rows=$("storageinspectrows");button.disabled=true;rows.innerHTML="";msg.textContent="Inspecting connected USB storage…";
 try{const q=await api("/api/storage-diagnostics");if(q.status!=="reported"||q.read_only!==true||q.format_authorized!==false||!Array.isArray(q.devices))throw new Error("Storage diagnostic response unavailable.");
 msg.textContent=q.devices.length?q.devices.length+" USB disk(s) detected. Formatting remains disabled.":"No USB disks detected.";
 rows.innerHTML=q.devices.map(d=>'<h3>'+esc(d.path)+' — '+esc(d.model||"USB disk")+'</h3>'+row("System protection",d.system_disk===true?"Protected system / swap disk":d.system_disk===false?"Not identified as system disk":"Unknown",d.system_disk===true?"warn":"")+row("Formatting","Not authorized")+storageDetails(d)+(d.partitions||[]).map(p=>'<h4>'+esc(p.path)+'</h4>'+storageDetails(p)).join("")).join("");
 }catch(e){msg.textContent="Inspection unavailable: "+e.message;rows.innerHTML=""}finally{button.disabled=false}}
$("storageinspect").onclick=inspectStorage;
let backupState=null,backupSelected=null,backupTimer=null;
function backupLocal(){return location.protocol==="https:"||["127.0.0.1","localhost","[::1]"].includes(location.hostname)}
function backupButtons(){
 const state=backupState||{},running=!!state.job?.running,ready=backupLocal()&&state.secure_connection===true&&state.ready===true&&!running;
 for(const id of ["backupsecret","backupconfirm","backupcreate"])$(id).disabled=!ready||!state.source_ready;
 $("backupverify").disabled=!ready||!backupSelected;
 $("backupverifysecret").disabled=!ready||!backupSelected;
 $("backupprogress").hidden=!running;
}
function showBackupJob(job){
 if(!backupState)backupState={};backupState.job=job;
 $("backupjob").textContent=job.message||"No backup running.";
 backupButtons();
}
function pollBackup(){
 clearTimeout(backupTimer);
 if(!backupState?.job?.running)return;
 backupTimer=setTimeout(async()=>{try{const job=await api("/api/backups/job");showBackupJob(job);if(job.running)pollBackup();else loadBackups()}catch(e){$("backupjob").textContent="Status unavailable. Refresh to reconnect."}},2500);
}
async function loadBackups(){
 try{const q=await api("/api/backups");backupState=q;
  $("backupstatus").textContent=q.job.running?"Backup operation in progress.":q.reason||(q.ready?"Independent backup storage ready.":"Backup storage unavailable.");
  $("backupcapacity").innerHTML=q.available_bytes==null?"":row("Available backup space",storageSize(q.available_bytes));
  $("backuphelp").open=!q.ready&&!q.job.running;
  $("backuplist").innerHTML=q.backups.length?q.backups.map(b=>'<div class="row"><span>'+esc(b.name)+'<br>'+esc(storageSize(b.size_bytes))+' · '+(b.verified?(b.source_manifest_matched?'Recovery verified · original inventory matched':'Recovery verified · source inventory not rechecked'):'Not verified in this service session')+(b.sha256?'<br>SHA-256: '+esc(b.sha256):'')+'</span><span>'+(q.secure_connection&&backupLocal()?'<a class="btnl" href="/api/backups/download?name='+encodeURIComponent(b.name)+'">Download</a>':'')+' <button data-backup-verify="'+esc(b.name)+'" '+(!q.ready||q.job.running?'disabled':'')+'>Verify</button></span></div>').join(""):"No backups listed.";
  $("backuplist").querySelectorAll("[data-backup-verify]").forEach(b=>b.onclick=()=>{backupSelected=b.dataset.backupVerify;$("backupverifyform").hidden=false;$("backupverifysecret").value="";backupButtons();$("backupverifysecret").focus()});
  showBackupJob(q.job);pollBackup();
 }catch(e){backupState=null;backupButtons();$("backupstatus").textContent="Backup readiness unavailable."}
}
async function startBackup(action){
 if(!backupLocal()||!backupState?.secure_connection||!backupState.ready||backupState.job?.running)return;
 const form=action==="create"?{passphrase:$("backupsecret").value,confirmation:$("backupconfirm").value}:{passphrase:$("backupverifysecret").value,name:backupSelected};
 $("backupsecret").value=$("backupconfirm").value=$("backupverifysecret").value="";
 if(form.passphrase.length<16||(action==="create"&&form.passphrase!==form.confirmation)){$("backupjob").textContent="Enter a matching recovery passphrase of at least 16 characters.";return}
 showBackupJob({running:true,message:"Starting backup operation…"});
 try{await api("/api/backups/"+action,form);$("backupverifyform").hidden=true;backupSelected=null;await loadBackups()}
 catch(e){showBackupJob({running:false,message:e.message})}
 finally{form.passphrase="";form.confirmation=""}
}
let hardwareTestState=null,hardwareTestTimer=null,hardwareTestBusy=false,hardwareTestSubmitting=false,hardwareTestRefreshPending=false;
function hardwareTestButtons(){const q=hardwareTestState||{},ready=q.ready===true&&!q.recovery_required&&!hardwareTestSubmitting&&q.job?.running!==true;
 $("hardwaretestconfirm").disabled=!ready;$("hardwareteststart").disabled=!ready||$("hardwaretestconfirm").value!==q.confirmation;
 const recover=!!q.recovery_confirmation&&!hardwareTestSubmitting&&q.job?.running!==true;
 $("hardwaretestrecovery").hidden=!recover;$("hardwaretestrecover").disabled=!recover||$("hardwaretestrecoverconfirm").value!==q.recovery_confirmation}
function renderHardwareTest(q){
 hardwareTestState=q;$("hardwaretestcard").hidden=q.enabled!==true;if(!q.enabled)return;
 const job=q.job||{};$("hardwaretestrefresh").disabled=q.local_required===true;
 $("hardwaretestconnection").hidden=q.local_required!==true;$("hardwaretestdeps").hidden=!(q.missing_tools||[]).length;
 const elapsed=job.elapsed_s==null?"":" · "+Math.round(job.elapsed_s)+" s";
 $("hardwareteststatus").textContent=q.recovering_image?"Verifying and removing the recorded synthetic image; keep power connected.":job.running?(job.stalled?"Delayed progress — keep power connected; do not unplug or retry.":"Testing isolated USB image…")+elapsed:
  q.report_error?"Test report unavailable; check system storage.":
  q.recovery_required?"Recovery required. "+(q.reason||"Safely reboot and inspect the same spare; retain all test files for review."):
  job.status==="passed"?"Passed: isolated image lifecycle on this Pi."+elapsed:
  job.status==="failed"||job.status==="interrupted"?"Previous test "+job.status+". "+(q.reason||"Inspect the spare before retrying."):
  q.reason||"Spare USB ready.";
 const rows=(q.device?row("Device",q.device)+row("Filesystem",q.filesystem)+row("Capacity",storageSize(q.capacity_bytes))+row("Confirmation",q.confirmation):"");
 $("hardwaretestdetails").innerHTML=rows+(q.checks||job.final_checks||job.preflight||[]).map(x=>row(x.name,x.message,x.state==="ok"?"ok":x.state==="blocked"?"bad":"warn")).join("")+
  (q.inspection_age_s!=null?row("Inspection age",Math.round(q.inspection_age_s)+" s"):"")+
  (q.leftover_images||[]).map(name=>row("Retained test image",name,"warn")).join("")+
  (q.recovery_confirmation?row("Recovery confirmation",q.recovery_confirmation,"warn"):"")+
  (job.stage?row("Last operation",job.stage):"")+(job.stage_elapsed_s!=null?row("Stage elapsed",Math.round(job.stage_elapsed_s)+" s"):"")+
  (job.exit_code!=null?row("Exit code",job.exit_code,job.exit_code===0?"ok":"bad"):"")+
  (job.error?row("Test error",job.error,"bad"):"")+
  (job.cleanup_verified===true?row("Test cleanup","Verified","ok"):"")+
  (job.recovery_verified?row("Recovery inspection","Verified","ok"):"")+
  (job.stalled?row("Safe recovery","Do not unplug or force-stop a running test. Wait for it to exit; request service diagnostics.","warn"):
   q.recovery_required?row("Safe recovery","After the test has stopped, use normal shutdown and reboot with the same spare. Inspect again. Retain any leftover files or mappings for review.","warn"):"");
 $("hardwareteststeps").innerHTML=(job.events||[]).length?job.events.map(e=>row(e.kind==="PASS"?"Passed":e.kind==="FAIL"?"Failed":"Started",e.label+" · "+Math.round(e.elapsed_s)+" s",e.kind==="PASS"?"ok":e.kind==="FAIL"?"bad":"")).join(""):(job.steps||[]).map(s=>row("Passed",s,"ok")).join("");
 hardwareTestButtons();
}
async function loadHardwareTest(refresh=false){
 if(hardwareTestBusy){if(refresh)hardwareTestRefreshPending=true;return}
 clearTimeout(hardwareTestTimer);hardwareTestBusy=true;
 if(refresh){if(hardwareTestState)hardwareTestState={...hardwareTestState,ready:false,recovery_confirmation:null};$("hardwaretestconfirm").value="";hardwareTestButtons();$("hardwareteststatus").textContent="Refreshing spare USB inspection…"}
 const controller=new AbortController(),timeout=setTimeout(()=>controller.abort(),8000);
 try{const r=await fetch("/api/hardware-test"+(refresh?"?refresh=1":""),{signal:controller.signal,cache:"no-store"});
  if(r.status===401){location.reload();return}if(!r.ok)throw new Error("Status request failed");
  renderHardwareTest(await r.json());
 }catch(e){if(hardwareTestState)hardwareTestState={...hardwareTestState,ready:false,recovery_confirmation:null};hardwareTestButtons();
  $("hardwaretestcard").hidden=false;$("hardwareteststatus").textContent="Connection interrupted. Retaining last results; retrying automatically. Do not start another test.";
 }finally{clearTimeout(timeout);hardwareTestBusy=false;
  if(hardwareTestRefreshPending){hardwareTestRefreshPending=false;loadHardwareTest(true)}
  else if(!$("t-backups").hidden)hardwareTestTimer=setTimeout(loadHardwareTest,3000)}
}
$("hardwaretestrefresh").onclick=()=>loadHardwareTest(true);$("hardwaretestconfirm").oninput=hardwareTestButtons;
$("hardwaretestrecoverconfirm").oninput=hardwareTestButtons;
$("hardwaretestrecover").onclick=async()=>{if(hardwareTestSubmitting)return;
 const confirmation=$("hardwaretestrecoverconfirm").value;hardwareTestSubmitting=true;hardwareTestButtons();$("hardwaretestrecoverconfirm").value="";
 try{await api("/api/hardware-test/recover",{confirmation})}
 catch(e){$("hardwareteststatus").textContent="Recovery not confirmed. Checking current status; do not resubmit."}
 finally{hardwareTestSubmitting=false;if(hardwareTestState)hardwareTestState={...hardwareTestState,ready:false,recovery_confirmation:null};hardwareTestButtons();await loadHardwareTest()}};
$("hardwareteststart").onclick=async()=>{if(hardwareTestSubmitting)return;const confirmation=$("hardwaretestconfirm").value;
 hardwareTestSubmitting=true;hardwareTestButtons();$("hardwaretestconfirm").value="";
 try{await api("/api/hardware-test/start",{confirmation})}
 catch(e){$("hardwareteststatus").textContent="Start not confirmed. Checking current test state; do not resubmit."}
 finally{hardwareTestSubmitting=false;if(hardwareTestState)hardwareTestState={...hardwareTestState,ready:false,recovery_confirmation:null};hardwareTestButtons();await loadHardwareTest()}};

let computerTimer=null;
async function loadComputer(){
 clearTimeout(computerTimer);
 if(!backupLocal()){$("computerstatus").textContent="Open the secure page first (see Prepare encrypted storage).";return}
 try{
  const q=await api("/api/computer-migration");
  $("computerstatus").textContent=q.message||q.reason||"Computer migration: "+q.phase;
  $("computerrows").innerHTML=(q.source?row("Original (read-only)",q.source+" · "+storageSize(q.source_capacity),"ok")+row("R8-tested spare",q.spare,"ok")+row("Confirmation",q.confirmation,"warn"):"")+
   (q.name?row("Authenticated backup",q.name+" · "+storageSize(q.size_bytes),"ok")+row("Saved PC readback",q.pc_verified?"Verified":"Required",q.pc_verified?"ok":"warn"):"");
  $("computercreate").hidden=q.running||!q.confirmation;
  $("computerreadback").hidden=q.running||!q.name||q.phase!=="prepared";
  if(q.pc_verified)loadUsbSetup();
  if(q.name)$("computerdownload").href="/api/computer-migration/download?name="+encodeURIComponent(q.name);
  if(q.running)computerTimer=setTimeout(loadComputer,3000);
 }catch(e){$("computerstatus").textContent=e.message}
}
let setupTimer=null;
async function loadUsbSetup(){
 clearTimeout(setupTimer);
 try{const q=await api("/api/usb-setup");
  $("setupsecure").hidden=q.secure;$("setupinspect").hidden=!q.secure;
  if(!q.secure){$("setuplink").hidden=!q.https_port;$("setuplink").href="https://"+location.hostname+":"+q.https_port+"/";
   $("setupprint").textContent=q.https_port?"Fingerprint: "+q.fingerprint:"The secure page could not start. Use the SSH tunnel.";return}
  const job=q.job,busy=!!job?.running,d=q.drive,m=q.migration;
  const mins=job?Math.max(0,Math.round(((busy?Date.now()/1000:job.time)-job.started)/60)):0;
  $("setupstatus").textContent=job?job.label+(job.error?": "+job.error:"")+(job.untouched?". Nothing was erased.":"")+(mins?" ("+mins+" min)":""):(q.reason||(q.enrolled?"This Pi already uses an encrypted drive.":"Ready."));
  $("setuprows").innerHTML=d?row("Drive",d.model+" · "+storageSize(d.capacity_bytes))+row("Current format",d.filesystem)+row("Data on it",d.used_bytes==null?"Unknown: check on a computer":storageSize(d.used_bytes)+" used","warn")+(d.current_data?row("Warning","This drive holds your current drive log and maps. Erasing it deletes them.","warn"):"")+row("Confirmation",d.confirmation,"warn"):(job&&q.reason?row("Drive",q.reason,"warn"):"");
  $("setupform").hidden=busy||!d||q.unfinished;$("setupswitch").hidden=!q.enrolled;$("setupcancel").hidden=busy||!q.cancellable;$("setuprecover").hidden=busy||!q.cancellable;
  $("backupmount").disabled=busy||q.backup_mounted;$("backuprelease").disabled=busy||!q.backup_mounted;
  if(!busy)await loadRestoreChoices(q.backup_mounted);
  $("computersteps").hidden=busy||!(m&&m.phase==="prepared"&&m.pc_verified);$("computerresume").hidden=busy||m?.phase!=="provisioning";
  if(m){$("computerphrase").textContent=m.confirmation||"(connect the tested spare)";$("computerrelease").disabled=!m.original_mounted}
  if(busy)setupTimer=setTimeout(loadUsbSetup,3000);
 }catch(e){$("setupstatus").textContent="Waiting for the Pi…";setupTimer=setTimeout(loadUsbSetup,4000)}
}
async function loadRestoreChoices(mounted){
 const list=$("setuprestore"),chosen=list.value;let names=[];
 if(mounted)try{names=(await api("/api/backups")).backups.map(b=>b.name)}catch(e){}
 list.innerHTML='<option value="">An empty database</option>'+names.map(n=>'<option value="'+esc(n)+'">Backup '+esc(n)+'</option>').join("");
 list.value=names.includes(chosen)?chosen:"";$("setuprestorepass").hidden=!list.value;
}
$("setuprestore").onchange=()=>{$("setuprestorepass").hidden=!$("setuprestore").value};
async function usbAction(body,secrets,button){
 button.disabled=true;
 try{await api("/api/usb-setup",body);await loadUsbSetup()}
 catch(e){$("setupstatus").textContent=e.message;alert(e.message)}
 finally{for(const id of secrets)$(id).value="";button.disabled=false}
}
$("setupinspect").onclick=loadUsbSetup;
for(const b of document.querySelectorAll("[data-start]"))b.onclick=()=>{nav("backups");setTimeout(()=>$(b.dataset.start).scrollIntoView(),200)};
const secureOnly="Open the secure page first: use the link under Prepare encrypted storage.";
$("reconnectstart").onclick=async e=>{
 if(location.protocol!=="https:"){$("reconnectmsg").textContent=secureOnly;return}
 await usbAction({action:"reconnect",recovery:$("reconnectpass").value,restore_settings:$("reconnectsettings").checked,replace_enrolled:$("reconnectswitch").checked},["reconnectpass"],e.target);
 $("reconnectmsg").textContent=$("setupstatus").textContent};
async function exportPoll(){
 const q=await api("/api/backups");$("exportmsg").textContent=q.job.message||"";
 if(q.job.running){setTimeout(exportPoll,3000);return}
 $("exportstart").disabled=false;$("exportlink").hidden=!q.export;
 if(q.export)$("exportlink").href="/api/transfer/download?name="+encodeURIComponent(q.export)}
$("exportstart").onclick=async e=>{
 if(location.protocol!=="https:"){$("exportmsg").textContent=secureOnly;return}
 e.target.disabled=true;$("exportlink").hidden=true;
 try{await api("/api/transfer/export",{passphrase:$("exportpass").value,confirmation:$("exportrepeat").value});await exportPoll()}
 catch(x){$("exportmsg").textContent=x.message;e.target.disabled=false}
 finally{$("exportpass").value=$("exportrepeat").value=""}};
$("importstart").onclick=async e=>{
 if(location.protocol!=="https:"){$("importmsg").textContent=secureOnly;return}
 const file=$("importfile").files[0],secret=$("importpass").value;
 if(!file||secret.length<16){$("importmsg").textContent="Choose the backup file and enter its passphrase.";return}
 if(!confirm("Replace the data on the drive with this backup?"))return;
 e.target.disabled=true;$("importmsg").textContent="Uploading. Keep this page open…";
 try{const r=await fetch("/api/transfer/upload",{method:"POST",headers:{"X-ES":"1","Content-Type":"application/octet-stream"},body:file});
  const q=await r.json();if(!r.ok)throw new Error(q.error||"Upload failed");
  await api("/api/usb-setup",{action:"import",backup:secret,restore_settings:$("importsettings").checked});
  $("importmsg").textContent="Restoring. Progress shows under Prepare encrypted storage.";await loadUsbSetup()}
 catch(x){$("importmsg").textContent=x.message}
 finally{$("importpass").value="";e.target.disabled=false}};
$("setupstart").onclick=e=>{if(!confirm("Erase this drive? This cannot be undone."))return;
 const name=$("setuprestore").value;
 usbAction({action:name?"restore":"new",name,backup:$("setupbackup").value,typed:$("setuptyped").value,recovery:$("setuppass").value,repeat:$("setuprepeat").value,no_data_needed:$("setupnodata").checked,thorough:$("setupthorough").checked,replace_enrolled:$("setupreplace").checked},["setuppass","setuprepeat","setupbackup"],e.target)};
for(const [id,action] of [["backupmount","mount-backup"],["backuprelease","release-backup"]])$(id).onclick=async e=>{
 e.target.disabled=true;
 try{await api("/api/usb-setup",{action});$("backupdrivenote").textContent=""}
 catch(x){$("backupdrivenote").textContent=x.message}
 await loadUsbSetup();loadBackups()};
$("setupcancel").onclick=e=>usbAction({action:"cancel"},[],e.target);
$("computermount").onclick=async e=>{await usbAction({action:"mount-original"},[],e.target);loadComputer()};
$("computerrelease").onclick=e=>usbAction({action:"release-original"},[],e.target);
$("computerprovision").onclick=e=>{if(!confirm("Erase the tested spare and restore your data onto it?"))return;
 usbAction({action:"migrate",typed:$("computererase").value,backup:$("computerbackup").value,recovery:$("computerdrive").value,repeat:$("computerdrive2").value},["computerbackup","computerdrive","computerdrive2"],e.target)};
$("computerresumebtn").onclick=e=>usbAction({action:"resume",backup:$("resumebackup").value,recovery:$("resumedrive").value},["resumebackup","resumedrive"],e.target);
$("computerinspect").onclick=loadComputer;
$("computerstart").onclick=async()=>{
 const button=$("computerstart");button.disabled=true;
 try{await api("/api/computer-migration/create",{source_confirmation:$("computertyped").value,
  passphrase:$("computerpass").value,confirmation:$("computerrepeat").value});await loadComputer()}
 catch(e){$("computerstatus").textContent=e.message}
 finally{$("computerpass").value="";$("computerrepeat").value="";button.disabled=false}
};
$("computerverify").onclick=async()=>{
 const file=$("computerfile").files[0],button=$("computerverify");
 if(!file||!$("computersaved").checked){$("computerstatus").textContent="Select the saved file and confirm independent storage.";return}
 button.disabled=true;$("computerstatus").textContent="Reading every byte of the saved computer file...";
 try{const r=await fetch("/api/computer-migration/verify-upload",{method:"POST",headers:{
  "Content-Type":"application/octet-stream","X-ES":"1","X-ES-Saved-Backup":"1"},body:file});
  const q=await r.json();if(!r.ok||!q.verified)throw Error(q.error||"Readback failed");await loadComputer()}
 catch(e){$("computerstatus").textContent=e.message}
 finally{button.disabled=false}
};
$("migrationinspect").onclick=async()=>{
 const button=$("migrationinspect"),status=$("migrationstatus"),rows=$("migrationrows");
 button.disabled=true;rows.innerHTML="";status.textContent="Checking storage identity and conversion prerequisites…";
 try{const q=await api("/api/migration-readiness");if(q.format_authorized!==false||q.execution_enabled!==false)throw new Error("Invalid readiness response");
  status.textContent="Read-only inspection. Offline replacement workflow; in-place conversion disabled.";
  const t=q.target,r=q.replacement||{};rows.innerHTML=row("R8 hardware validation",r.hardware_verified?"Verified":"Required",r.hardware_verified?"ok":"warn")+
  row("Migration status",({not_prepared:"Original backup required",prepared:"Both original backups verified",provisioning:"Provisioning / recovery pending",complete:"Restored and enrolled",cancelled:"Cancelled; backups retained"})[r.phase]||"Unavailable")+
  (r.payload_bytes!=null?row("Original backup payload",storageSize(r.payload_bytes)):"")+
  (r.backup_drives||[]).map((d,i)=>row("Backup USB "+(i+1),d.mounted?(storageSize(d.available_bytes)+" free · "+(d.encrypted?"encrypted":"EXT4; safe RAM staging required")):"Not verified",d.mounted?"ok":"warn")).join("")+
  (r.backup_drives?row("Independent backup volumes",r.independent_backup_drives?"Verified":"Required",r.independent_backup_drives?"ok":"warn"):"")+
  (r.enrollment?row("SD key enrollment",r.enrollment):"")+
  (r.blocked?row("Replacement evidence","Unavailable; inspect before continuing","warn"):"")+
  (t?row("Currently mounted partition",t.path)+row("Current filesystem",t.filesystem)+row("Partition capacity",storageSize(t.capacity_bytes)):"")+
  (q.dependencies?Object.entries(q.dependencies).map(([k,v])=>row(k,v)).join(""):row("Conversion utilities","Not verified","warn"))+
  (r.phase==="not_prepared"||r.phase==="cancelled"?row("Required","Final offline backup to two independent drives","warn"):"");
 }catch(e){status.textContent=e.message}finally{button.disabled=false}
};
$("reviewfile").onchange=async e=>{const file=e.target.files[0],out=$("reviewrows");if(!file)return;out.innerHTML="";
 try{if(file.size>65536)throw new Error("Choose a review package of 64 KB or less");
  const r=await fetch("/api/review-package",{method:"POST",headers:{"Content-Type":"application/json","X-ES":"1"},body:file}),q=await r.json();
  if(!r.ok)throw new Error(q.error||r.status);const s=q.summary;
  out.innerHTML=row("Not authenticated","Anyone could have made this file","warn")+row("Made by app version",q.producer.version)+row("Stored snapshots",s.stored_snapshots)+row("Valid",s.valid_snapshots)+row("With receipt",s.receipt_linked_snapshots)+row("Metadata consistent",s.metadata_consistent_snapshots)}
 catch(x){out.innerHTML=row("Rejected",x.message,"warn")}
 e.target.value=""};
$("backuprefresh").onclick=loadBackups;$("backupcreate").onclick=()=>startBackup("create");$("backupverify").onclick=()=>startBackup("verify");
$("backupcancel").onclick=()=>{backupSelected=null;$("backupverifysecret").value="";$("backupverifyform").hidden=true;backupButtons()};
async function loadHealth(){try{const s=await api("/api/health"),h=s.hardware;
 $("healthmetrics").innerHTML=readMetrics(s.health);$("healthrows").innerHTML=healthRows(s.health);$("networkrows").innerHTML=row("Drive log",s.logging?"Working":"Not recording",s.logging?"ok":"")+(s.storage.encryption&&s.storage.encryption!=="not_enrolled"?row("Encrypted USB",({unlocked:"Unlocked & mounted",pending_restore:"Pending verified restoration",enrollment_unavailable:"Enrollment unavailable",locked_or_unavailable:"Locked / unavailable"})[s.storage.encryption]||"Unavailable",s.storage.encryption==="unlocked"?"ok":"warn"):"")+row("SD protection",s.protected?"Enabled":"Disabled",s.protected?"ok":"warn")+row("Wi-Fi",s.net.ssid||"Not connected")+row("IP",s.net.ip||"Unavailable");
 $("spotrows").innerHTML="";$("sdrows").innerHTML="";$("displayrows").innerHTML="";
 const sp=s.spotter;
 if(sp.recovery_attempts!==undefined) $("spotrows").innerHTML+=row("Spotter recovery attempts",sp.recovery_attempts,sp.recovery_attempts?"warn":"")+row("Last valid Spotter message",sp.last_valid_s==null?"None yet":sp.last_valid_s+" s ago");
 if(sp.reset_reason!==undefined) $("spotrows").innerHTML+=row("Spotter last reset",sp.reset_reason)+row("Spotter free heap",sp.free_heap+" bytes")+row("Spotter dropped sightings",sp.dropped_sightings)+row("Spotter Bluetooth scanner",sp.diagnostic_age_s>=20?"Status stale":sp.ble_scanning?"Scanning":"Recovering",sp.diagnostic_age_s>=20||!sp.ble_scanning?"warn":"ok")+row("Spotter Wi-Fi scanner",sp.diagnostic_age_s>=20?"Status stale":sp.wifi_scanning?"Scanning":"Recovering",sp.diagnostic_age_s>=20||!sp.wifi_scanning?"warn":"ok")+row("Spotter radio recovery attempts (BT / Wi-Fi)",sp.ble_recoveries+" / "+sp.wifi_recoveries);
 for(const d of s.sdr){if(d.restarts!==undefined){const secs=v=>v==null?"—":v+" s";
   $("sdrows").innerHTML+=row(d.name+" last sweep",secs(d.last_sweep_s))
     +row(d.name+" latest interval",secs(d.interval_s))
     +row("Average sweep interval",secs(d.avg_interval_s))
     +row("Maximum sweep interval",secs(d.max_interval_s))
     +row(d.name+" recovery attempts",d.restarts,d.restarts?"warn":"")+row(d.name+" last issue",d.last_error||"None");}}
 const b=s.display;
 if(b.attempts!==undefined) $("displayrows").innerHTML+=row("BLE attempts / successful",b.attempts+" / "+b.connections)+row("BLE disconnects (since service start)",b.disconnects,b.disconnects?"warn":"")+row("Current link age",b.connected_s==null?"Not linked":b.connected_s+" s")+row("Previous link duration",b.last_duration_s==null?"—":b.last_duration_s+" s")+row("Last Bluetooth issue",b.last_error||"None");
 for(const id of ["spotrows","sdrows","displayrows"])if(!$(id).innerHTML)$(id).textContent="No diagnostics available.";
 $("hwrows").innerHTML=row("Pi",h.model)+row("OS",h.os)+row("Kernel",h.kernel)+row("Pi software",s.version)+row("Uptime",h.uptime_s==null?"Unknown":Math.round(h.uptime_s/60)+" min")+row("CPU temperature",h.temperature_c==null?"Unavailable":h.temperature_c+" °C")+row("System load",h.load.map(n=>n.toFixed(2)).join(" / "))+row("Memory available",h.memory.MemAvailable+" / "+h.memory.MemTotal+" MB")+row("Power / throttling",h.power,h.power==="throttled=0x0"?"ok":"warn")+row("SD storage",h.system_disk.free_mb+" / "+h.system_disk.total_mb+" MB free")+row("USB storage",h.usb_disk.total_mb?h.usb_disk.free_mb+" / "+h.usb_disk.total_mb+" MB free":"Not connected")+row("Spotter",s.spotter.fw||"Not identified")+row("GPS",s.gps)+s.sdr.map(d=>row(d.name,d.bands.join(", "))).join("")+h.usb_devices.map(d=>row(d.id,d.model||"USB device")).join("");
 $("hdata").innerHTML=dataRows(s.setup,false);
 }catch(e){$("healthrows").textContent=e.message}}
$("hrefresh").onclick=loadHealth;$("hprep").onclick=$("hsetup").onclick=()=>nav("setup");$("htools").onclick=()=>nav("tools");
setInterval(()=>{if(!$("t-setup").hidden)loadSetup();else if(!$("t-health").hidden)loadHealth()},5000);
async function loadAcc(){if(!$("adrive").options.length){try{const d=await api("/api/drives");$("adrive").innerHTML=`<option value="all">All drives</option>`+d.drives.map((x,i)=>`<option value="${i}">${esc(x.label)}</option>`).join("");$("adrive").onchange=()=>{$("rout").textContent="";loadAcc()}}catch(e){}}
 let a;try{a=await api("/api/accuracy?drive="+encodeURIComponent($("adrive").value||"all"))}catch(e){$("asum").textContent=e.message;return}
 const t=a.total,marked=t.right+t.wrong;
 $("asum").innerHTML=row("Encounters",t.encounters)+row("Right",t.right)+row("Wrong",t.wrong)+row("Unknown",t.unknown)
  +row("Marked",marked+" of "+t.encounters)+row("Hints (not counted)",t.hints)+row("Police marks",a.police_marks)+row("Not police marks",a.not_marks)+row("NOT POLICE on one device",a.device_marks)+row("Marks confirmed by sight",a.seen_marks)+row("Guess marks",a.guessed_marks)+row("Encounters right / wrong on a guess only",t.guess_right+" / "+t.guess_wrong)
  +row("Police marks with no Pi alert",a.no_pi_alert,a.no_pi_alert?"bad":"")+row("Police marks with no detector alert",a.no_detector_alert);
 const tbl=(rs,h,ver)=>rs.length?`<table style="width:100%;border-collapse:collapse;font-size:13px"><tr class="mu"><th style="text-align:left">${h}</th>${ver?"<th>Version</th>":""}<th>Encounters</th><th>Right</th><th>Wrong</th><th>Unknown</th><th>Hints</th><th>Share right</th><th>With guesses</th></tr>`
  +rs.map(r=>`<tr style="border-top:1px solid #222832"><td>${esc(r.name)}</td>${ver?`<td align=center>${esc(r.version)}</td>`:""}<td align=center>${r.encounters}</td><td align=center>${r.right}</td><td align=center>${r.wrong}</td><td align=center>${r.unknown}</td><td align=center>${r.hints}</td><td align=center>${r.percent===null?(r.right+r.wrong?r.right+" of "+(r.right+r.wrong):"–"):r.percent+"% of "+(r.right+r.wrong)}</td><td align=center>${r.guess_percent===null?(r.guess_right_of[1]?r.guess_right_of[0]+" of "+r.guess_right_of[1]:"–"):r.guess_percent+"% of "+r.guess_right_of[1]}</td></tr>`).join("")+"</table>":"None yet.";
 $("arules").innerHTML=tbl(a.rules,"Rule",true);$("avers").innerHTML=tbl(a.versions,"Version")}
$("rrun").onclick=async()=>{$("rout").textContent="Running…";const b=id=>$(id).checked?1:0;
 try{const r=await api("/api/replay?window="+encodeURIComponent($("rwin").value||60)+"&strong="+b("rstrong")+"&plain="+b("rplain")+"&approach="+b("rappr")+"&drive="+encodeURIComponent($("adrive").value||"all"));
 const c=r.current,p=r.proposed,two=(n,k)=>row(n,c[k]+" → "+p[k]),share=x=>x.percent===null?(x.right+x.wrong?x.right+" of "+(x.right+x.wrong):"–"):x.percent+"%";
 $("rout").innerHTML=row("Encounters replayed",r.replayed)+row("Saved before replay existed",r.not_recorded)+row("Left out (unfinished or over the size limit)",r.left_out)+two("Alerted (now → change)","alerted")+two("Right","right")+two("Wrong","wrong")+two("Unknown","unknown")+row("Share right",share(c)+" → "+share(p))+two("Police marks missed","police_missed")
  +row("New alerts / alerts gone",r.added+" / "+r.removed)+row("Alerted earlier / later",r.earlier+" / "+r.later)}catch(e){$("rout").textContent=e.message}};
async function loadSt(){try{const s=await api("/api/status");
 const ready=readiness(s.health||[]);$("overviewmetrics").innerHTML=metric("Equipment ready",ready.working+" / "+ready.active,ready.down?"bad":ready.working===ready.active&&ready.active?"ok":"")+metric("Display",s.display.up?"Linked":"Not linked",s.display.up?"ok":"bad")+metric("USB storage",s.storage.usb?s.storage.free_mb+" MB free":"Not connected",s.storage.usb?"ok":"")+metric("Pi software",s.version);
 $("hl").innerHTML=(s.health||[]).map(h=>row(h.name,HL[h.state][0]+(h.why?": "+h.why:""),HL[h.state][1])).join("");
 $("st").innerHTML=row("Version",s.version)+row("Display",s.display.up?"linked "+s.display.address:"not linked"+(s.display.address?" ("+s.display.address+")":" (not paired yet)"),s.display.up?"ok":"bad")
 +row("Spotter",s.spotter.up?(s.spotter.fw+" on "+s.spotter.port+", BT "+s.spotter.ble+"/s, Wi-Fi "+s.spotter.wifi+"/s"):(s.spotter.state||"not found"),s.spotter.up?"ok":"bad")
 +(s.spotter5?row("5 GHz Spotter",s.spotter5.up?s.spotter5.fw+" on "+s.spotter5.port:s.spotter5.state,s.spotter5.up?"ok":"bad"):"")
 +s.sdr.map(d=>row(d.name,d.bands.join(", "))).join("")+row("Area",s.area||"(none set)")+row("GPS",s.gps)+row("Speed source",s.speed)
 +row("Network",s.net.ssid?s.net.ssid+" ("+s.net.ip+")":s.net.ip||"?")+row("SD card",s.protected?"protected (read-only)":"writable",s.protected?"ok":"")
 +row("USB drive",s.storage.usb?s.storage.free_mb+" MB free":"none: nothing is logged",s.storage.usb?"ok":"bad")+(s.detector.length?row("Detector",s.detector.join(", ")):"");
 $("hits").innerHTML=s.hits.length?s.hits.map(h=>`<div class="hit"><b>${esc(h.score>=70?"! ":"")}${esc(h.rule)}</b> ${esc(h.name)} <span class="mu">${esc(h.rssi)} · ${esc(h.ago)} s ago</span></div>`).join(""):"None."}catch(e){}}
loadSt();setInterval(()=>{if(!$("t-status").hidden)loadSt()},3000);
async function loadSet(){const s=await api("/api/settings");const groups=[["Hardware",["box","spotter"]],["Area & GPS",["area"]],["Radio receivers",["sdr"]],["Learning & sharing",["learning","share"]],["Software updates",["update"]]];
 const render=f=>{const id="s_"+f.name.replace(".","_");let inp=f.choices?`<select id="${esc(id)}">${f.choices.map(c=>`<option${c===f.value?" selected":""}>${esc(c)}</option>`).join("")}</select>`:`<input id="${esc(id)}" value="${esc(f.value)}">`;return `<label for="${esc(id)}">${esc(f.label)}</label>${inp}`};
 const used=new Set(groups.flatMap(g=>g[1]));const group=(title,fields)=>fields.length?`<fieldset><legend>${esc(title)}</legend>${fields.map(render).join("")}</fieldset>`:"";
 $("set").innerHTML=groups.map(([title,keys])=>group(title,s.fields.filter(f=>keys.includes(f.name.split(".")[0])))).join("")+group("Other",s.fields.filter(f=>!used.has(f.name.split(".")[0])));$("set").dataset.names=JSON.stringify(s.fields.map(f=>f.name))}
$("save").onclick=async()=>{const b={};JSON.parse($("set").dataset.names||"[]").forEach(n=>b[n]=$("s_"+n.replace(".","_")).value);
 try{const r=await api("/api/settings",b);$("setmsg").textContent=r.message;setTimeout(()=>location.reload(),10000)}catch(e){$("setmsg").textContent="Not saved: "+e.message}};
let polling=null;function showJob(j){$("job").hidden=!j.lines.length;$("job").textContent=j.lines.join("\n");
 if(j.result&&j.kind==="check"){const u=j.result;let h="";
  h+=row("Pi program",u.pi.have+(u.pi.update?" → "+u.pi.new+" ("+u.pi.files+" files)":" (current)"),u.pi.update?"":"ok");
  h+=row("Radio channels",u.channels.state?(u.channels.update?"new data for "+u.channels.state:(u.channels.available?"current":"none on GitHub yet")):"no state set",u.channels.update?"":"ok");
  const spRow=(n,s)=>row(n,s.have+(s.update?" → "+s.new:" (current)"),s.update?"":"ok");
  h+=spRow("Spotter firmware",u.spotter)+(u.spotter5?spRow("5 GHz Spotter firmware",u.spotter5):"");
  const parts=["pi","channels","spotter","spotter5"].filter(k=>u[k]&&u[k].update);
  const names={pi:"Pi program",channels:"radio channels",spotter:"Spotter",spotter5:"5 GHz Spotter"};
  h+=parts.length?`<div class="btns">${parts.length>1?`<button class="pri" id="inst">Install all ${parts.length}</button>`:""}${parts.map(k=>`<button id="inst_${k}">Update ${names[k]}</button>`).join("")}</div>`:`<div class="mu">Everything is current (branch ${esc(u.branch)}).</div>`;
  $("upd").innerHTML=h;if(parts.length>1)$("inst").onclick=()=>run("/api/update/install",{parts});parts.forEach(k=>$("inst_"+k).onclick=()=>run("/api/update/install",{parts:[k]}))}}
async function run(p,b){$("check").disabled=true;try{await api(p,b||{})}catch(e){$("upd").textContent=e.message;$("check").disabled=false;return}
 clearInterval(polling);polling=setInterval(async()=>{let j;try{j=await api("/api/job")}catch(e){return}showJob(j);if(!j.running){clearInterval(polling);$("check").disabled=false;
  if(j.error)$("upd").innerHTML+=`<div class="bad">${esc(j.error)}</div>`;if(j.kind==="install"&&!j.error)$("upd").innerHTML=`<div class="ok">Done. ${esc(j.note||"Check for updates again to see what is left.")}</div>`}},1000)}
$("check").onclick=()=>run("/api/update/check");
document.querySelectorAll("[data-m]").forEach(b=>b.onclick=async()=>{try{const r=await api("/api/mark",{police:b.dataset.m==="1",basis:b.dataset.b});$("mmsg").textContent=r.message}catch(e){$("mmsg").textContent=e.message}});
async function loadMapSt(){try{const m=await api("/api/map");$("mapst").innerHTML=row("State",m.state||"(set it in Settings)")+row("Offline map",m.map?m.map_mb+" MB, "+m.map_date:"not built yet",m.map?"ok":"")
 +row("Places",m.places_n?m.places_n+" ("+m.places_date+")":"none yet",m.places_n?"ok":"")+row("USB drive",m.usb?"yes":"no (needed)",m.usb?"ok":"bad");$("mapb").disabled=false}catch(e){}}
$("mapb").onclick=()=>nav("setup");
let lmap=null,layer=null,places=null;
function loadJs(src){return new Promise((ok,bad)=>{const s=document.createElement("script");s.src=src;s.onload=ok;s.onerror=bad;document.head.appendChild(s)})}
async function openMap(){if(!window.L){const c=document.createElement("link");c.rel="stylesheet";c.href="/static/leaflet.css";document.head.appendChild(c);
  try{await loadJs("/static/leaflet.js")}catch(e){$("mapnote").textContent="The map library isn't installed on the Pi (run install.sh again).";return}}
 const chosen=$("mapstate").value;const m=await api("/api/map"+(chosen?"?state="+encodeURIComponent(chosen):""));
 const selected=chosen||m.state;$("mapstate").hidden=!m.installed.length;
 $("mapstate").innerHTML=[...new Set([selected,...m.installed].filter(Boolean))].map(st=>'<option value="'+esc(st)+'">'+esc(st)+'</option>').join("");
 $("mapstate").value=selected;$("mapstate").onchange=()=>{if(lmap){lmap.remove();lmap=null}openMap().catch(e=>$("mapnote").textContent=e.message)};
 if(!lmap){$("mapnote").textContent="";lmap=L.map("map",{zoomControl:true}).setView(m.center||[43.07,-89.4],m.map?9:7);
  if(m.map){try{if(!window.protomapsL)await loadJs("/static/protomaps-leaflet.js");protomapsL.leafletLayer({url:"/tiles/"+m.state+".pmtiles",flavor:"dark",lang:"en",
    attribution:'© <a href="https://openstreetmap.org/copyright">OpenStreetMap</a> contributors · <a href="https://protomaps.com">Protomaps</a>'}).addTo(lmap)}catch(e){}}
  else{L.tileLayer("https://tile.openstreetmap.org/{z}/{x}/{y}.png",{maxZoom:19,attribution:'© <a href="https://openstreetmap.org/copyright">OpenStreetMap</a> contributors'}).addTo(lmap);
   $("mapnote").textContent="Online map (needs the phone's internet). Build the offline map in Setup."}
  places=L.layerGroup().addTo(lmap);(m.places||[]).forEach(p=>L.marker([p.lat,p.lon],{icon:L.divIcon({className:"",html:`<div style="width:10px;height:10px;background:${p.k==="police"?"#1d4ed8":"#a855f7"}"></div>`})}).bindPopup(esc(p.name)).addTo(places));
  layer=L.layerGroup().addTo(lmap)}
 resizeMap();
 const d=await api("/api/drives");$("drive").innerHTML=`<option value="all">All drives</option>`+d.drives.map((x,i)=>`<option value="${i}"${i===d.drives.length-1?" selected":""}>${esc(x.label)}</option>`).join("");
 $("drive").onchange=()=>showDrive().catch(e=>$("mapnote").textContent=e.message);showDrive().catch(e=>$("mapnote").textContent=e.message)}
const COL={det:"#3b82f6",combo:"#ff9a00",mark:"#3ccf85"};
async function showDrive(){const v=$("drive").value;const c=await api("/api/compare?drive="+encodeURIComponent(v));
 $("csv").href="/api/export.csv?drive="+v;$("gpx").href="/api/export.gpx?drive="+v;
 $("stats").innerHTML=`Detector alerts: <b>${c.detector_alerts}</b> (${c.detector_with_ours} with a Pi hit) · Pi alerts: <b>${c.our_alerts}</b> (${c.our_alerts_with_detector} with a detector alert) · Pi hints: ${c.our_hints} · Your marks: ${c.marks_police} police, ${c.marks_not} not`;
 layer.clearLayers();const pts=[],nopos=[];
 c.events.forEach(e=>{const t=new Date(e.t*1000).toLocaleTimeString();const txt=`<b>${esc(e.label)}</b><br>${esc(t)} · ${e.src==="det"?"detector, strength "+e.score:e.src==="mark"?"your mark":"score "+e.score}${e.info&&e.info.parts?"<br>"+esc(e.info.parts):""}${e.info&&e.info.station?"<br>at "+esc(e.info.station):""}`;
  if(e.lat==null){nopos.push(`<div class="hit">${esc(t)} <b>${esc(e.label)}</b></div>`);return}
  let col=COL[e.src]||"#ff9a00",r=8;if(e.src==="hit"){col=e.score>=70?"#ff9a00":"#e5c07b";r=e.score>=70?8:6}if(e.src==="mark"&&e.kind!=="police")col="#9aa4b4";
  L.circleMarker([e.lat,e.lon],{radius:r,color:col,weight:2,fillColor:col,fillOpacity:(e.src==="mark"||e.match)?0.85:0.1}).bindPopup(txt).addTo(layer);pts.push([e.lat,e.lon])});
 $("nopos").innerHTML=nopos.length?nopos.join(""):"None.";if(pts.length)lmap.fitBounds(pts,{padding:[30,30],maxZoom:15});setTimeout(()=>lmap.invalidateSize(),50)}
function lrows(list,btns){return list.length?list.map(r=>`<div class="lr"><span>${esc(r.desc)} <span class="mu">+${r.pos} / −${r.neg}</span></span>${btns.map(b=>`<button data-k="${esc(r.key)}" data-s="${b[0]}">${b[1]}</button>`).join("")}</div>`).join(""):null}
let autoShare=null;
async function loadAutomatic(){
 try{
  const a=await api("/api/automatic");
  if(!a.available){$("autostatus").textContent=a.message;$("autopatterns").textContent="USB drive required.";$("autorecent").textContent="";return}
  $("autostatus").innerHTML=row("Recording",a.enabled?(a.active?"Capturing encounter":"Ready"):"Disabled",a.active?"ok":"")+row("Trigger",a.threshold+"/8 · K ±"+a.tolerance+" MHz")+row("Completed encounters",a.completed_encounters)+row("Partial encounters",a.partial_encounters)+row("Drive database (all logging)",(a.database_bytes/1048576).toFixed(1)+" MB");
  $("autorecent").innerHTML=a.recent.map(e=>row(new Date(e.started*1000).toLocaleString(),Object.entries(e.triggers).map(([k,v])=>k+(v.peak==null?" confirmed":" "+v.peak+"/8")).join(", ")+(e.complete?"":" · partial")+(e.readings?" · "+e.readings+" timed readings":"")+(e.limited?" · observation cap reached":""))).join("")||"No captured encounters.";
  $("autocount").textContent="("+a.patterns.length+")";
  $("autopatterns").innerHTML=a.patterns.map((p,i)=>'<div class="tasktext" style="padding:8px 0;border-bottom:1px solid var(--line)"><strong>'+esc(p.signature)+'</strong> <span class="mu">'+esc({b:"BLE",w:"Wi-Fi",r:"SDR"}[p.source]||p.source)+'</span><div>'+p.encounters+' encounters · '+p.background_windows+' background windows · manual +'+p.manual_positive+' / −'+p.manual_negative+'</div><div class="mu">Ka '+p.ka+' · Laser '+p.laser+' · K24.125 '+p.k125+' · K24.150 '+p.k150+' · Manual '+(p.manual_encounters||0)+' · '+esc(p.review)+'</div><div class="mu">Peak before / during / after: '+[p.pre,p.during,p.after].map(n=>n==null?"—":n).join(" / ")+' '+(p.source==="r"?"dB rise":"dBm")+'</div><div class="btns"><button data-auto-i="'+i+'" data-auto-s="approved">Approve candidate</button><button data-auto-i="'+i+'" data-auto-s="rejected">Reject candidate</button><button data-auto-i="'+i+'" data-auto-s="candidate">Reset review</button></div></div>').join("")||"No completed encounter observations yet.";
  $("autopatterns").querySelectorAll("[data-auto-i]").forEach(b=>b.onclick=async()=>{const p=a.patterns[+b.dataset.autoI];try{await api("/api/automatic/review",{source:p.source,signature:p.signature,status:b.dataset.autoS});loadAutomatic()}catch(e){$("autostatus").textContent=e.message}});
 }catch(e){$("autostatus").textContent=e.message}
}
$("autorefresh").onclick=loadAutomatic;$("autosettings").onclick=()=>nav("settings");
$("autoclear").onclick=async()=>{if(!confirm("Clear only automatic radar-learning evidence? Drive logs, maps and manual marks will be kept."))return;try{await api("/api/automatic/clear",{});autoShare=null;$("autosharepreview").hidden=$("autodownload").hidden=$("autoarchive").hidden=$("autoemail").hidden=true;loadAutomatic()}catch(e){$("autostatus").textContent=e.message}};
$("autopreview").onclick=async()=>{autoShare=null;$("autoarchive").hidden=$("autodownload").hidden=$("autoemail").hidden=true;try{autoShare=await api("/api/automatic/share");$("autosharepreview").textContent=JSON.stringify(autoShare.data,null,2);$("autosharepreview").hidden=false;$("autodownload").hidden=false;$("autoarchive").hidden=typeof autoShare.archive_json!=="string";$("autoemail").hidden=!autoShare.email;$("autosharemsg").textContent=autoShare.data.patterns.length+" repeated shareable patterns. "+(autoShare.email?"Review before sending.":"Set the share email in Settings, or download and attach manually.")}catch(e){$("autosharemsg").textContent=e.message}};
$("autodownload").onclick=()=>{if(!autoShare)return;const a=document.createElement("a");a.href=URL.createObjectURL(new Blob([JSON.stringify(autoShare.data,null,2)],{type:"application/json"}));a.download="easyscreen-radar-learning.json";a.click();setTimeout(()=>URL.revokeObjectURL(a.href),1000)};
$("autoarchive").onclick=()=>{if(!autoShare||typeof autoShare.archive_json!=="string")return;const a=document.createElement("a");a.href=URL.createObjectURL(new Blob([autoShare.archive_json],{type:"application/json"}));a.download="easyscreen-archive-report.json";a.click();setTimeout(()=>URL.revokeObjectURL(a.href),1000)};
$("autoemail").onclick=()=>{if(!autoShare||!autoShare.email)return;$("autodownload").click();location.href="mailto:"+encodeURIComponent(autoShare.email)+"?subject="+encodeURIComponent("EasyScreen automatic learning report")+"&body="+encodeURIComponent("Attach easyscreen-radar-learning.json from Downloads. This is a cumulative privacy-filtered report.")};
async function loadLearn(){const l=await api("/api/learn");
 $("lsp").innerHTML=lrows(l.suggest_police,[["rule","Police gear"],["ignore","Ignore"]])||"Nothing yet: mark a few police cars.";
 $("lsi").innerHTML=lrows(l.suggest_ignore,[["ignore","Ignore"],["rule","Police gear"]])||"Nothing yet.";
 $("lru").innerHTML=lrows(l.rules,[["candidate","Undo"]])||"None.";$("lig").innerHTML=lrows(l.ignored,[["candidate","Undo"]])||"None.";
 document.querySelectorAll("[data-k]").forEach(b=>b.onclick=async()=>{await api("/api/learn",{key:b.dataset.k,status:b.dataset.s});loadLearn()})}
let SH=null;
$("shp").onclick=async()=>{try{SH=await api("/api/share")}catch(e){$("shmsg").textContent=e.message;return}
 const p=SH.data.patterns;
 $("shl").innerHTML=(p.length?p.map((r,i)=>`<label class="lr" style="margin:0;color:inherit;font-size:15px"><input type="checkbox" data-i="${i}" checked style="width:auto"><span>${esc(r.desc)} <span class="mu">+${r.pos} / −${r.neg}${r.status!=="candidate"?" · "+esc(r.status):""}</span></span></label>`).join(""):"<div class='mu'>No patterns yet: mark a few drives first.</div>")
  +`<div class="mu" style="margin-top:6px">Also: accuracy for ${SH.data.accuracy.rules.length} rules, your state (${esc(SH.data.state||"none")}), Pi ${esc(SH.data.pi)}, and a random name for this box (${esc(SH.data.box)}) so its files are counted once.</div>`;
 $("shl").onchange=shShow;shShow();$("shfull").hidden=false;
 $("shb").hidden=false;$("shm").hidden=!SH.email;$("shmsg").textContent=SH.email?"":"No share email set (Settings). Download the file and send it yourself."}
function shData(){const d=JSON.parse(JSON.stringify(SH.data));d.patterns=[...document.querySelectorAll("#shl [data-i]")].filter(c=>c.checked).map(c=>SH.data.patterns[+c.dataset.i]);return d}
function shShow(){$("shjson").textContent=JSON.stringify(shData(),null,1)}
const shFile=()=>"easyscreen-learned-"+SH.data.box+"-"+SH.data.month+".json";
$("shd").onclick=()=>{const a=document.createElement("a");a.href=URL.createObjectURL(new Blob([JSON.stringify(shData(),null,1)],{type:"application/json"}));
 a.download=shFile();document.body.appendChild(a);a.click();a.remove();$("shmsg").textContent="Saved as "+shFile()+"."};
$("shm").onclick=()=>{const t=JSON.stringify(shData()),big=t.length>6000;
 if(big)$("shd").click();
 const body=big?"My EasyScreen learned data is attached ("+shFile()+": it was just downloaded; attach it from Files / Downloads).":"EasyScreen learned data. Please send it as it is:\n\n"+t;
 location.href="mailto:"+SH.email+"?subject="+encodeURIComponent("EasyScreen learned data "+SH.data.month+" "+SH.data.box)+"&body="+encodeURIComponent(body)};
async function loadNets(){const r=await api("/api/wifi");$("nets").innerHTML=r.networks.length?r.networks.map(n=>row(n.name,n.active?"connected":"",n.active?"ok":"")).join(""):"None found."}
$("wadd").onclick=async()=>{try{const r=await api("/api/wifi/add",{ssid:$("wssid").value,password:$("wpsk").value});$("wmsg").textContent=r.message;$("wpsk").value="";loadNets()}catch(e){$("wmsg").textContent="Not added: "+e.message}};
document.querySelectorAll("[data-a]").forEach(b=>b.onclick=async()=>{if(["reboot","protect-on","protect-off"].includes(b.dataset.a)&&!confirm(b.textContent+"?"))return;
 try{const r=await api("/api/action",{do:b.dataset.a});$("amsg").textContent=r.message}catch(e){$("amsg").textContent=e.message}});
$("logb").onclick=async()=>{const r=await api("/api/log");$("log").hidden=false;$("log").textContent=r.log;$("log").scrollTop=1e9};
$("logc").onclick=()=>navigator.clipboard&&navigator.clipboard.writeText($("log").textContent);
$("out").onclick=async()=>{await api("/logout",{});location.reload()};
api("/api/setup").then(q=>{if(!q.setup.complete)nav("setup")}).catch(()=>{});
</script></body></html>""".replace("__LOGO__", LOGO_URI)
