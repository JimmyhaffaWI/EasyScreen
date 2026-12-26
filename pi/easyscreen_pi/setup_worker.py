"""Runs one storage job while the normal service is stopped, then starts it again.

Started as its own transient systemd unit so that stopping the service does not
stop the job. The request, including passphrases, arrives once on stdin and is
never written anywhere. While it runs, a small status-only page stays reachable.
"""
import contextlib
import http.server
import json
import os
import socketserver
import subprocess
import sys
import threading
import time

from .backup_format import validate_passphrase
from .backup_jobs import BackupJobError
from .backup_restore import RestoreError
from .backup_verify_archive import BackupVerificationError
from .migration_identity import MigrationError

UNIT = "easyscreen-pi-setup"
SERVICE = "easyscreen-pi.service"
STATUS = "/run/easyscreen-usb-setup.json"     # stage names only; cleared on reboot
ACTIONS = ("new", "restore", "migrate", "resume", "cancel", "reconnect", "import")
STAGES = {
    "starting": "Stopping the EasyScreen service",
    "checking": "Checking the drive, power and tools",
    "overwriting": "Overwriting and reading back the whole drive (can take hours)",
    "encrypting": "Creating the encryption",
    "formatting": "Creating the file system",
    "reading": "Checking the whole backup before anything is erased",
    "restoring": "Restoring your data and checking every file",
    "verifying": "Testing both unlock keys",
    "migrating": "Erasing the spare, restoring your data and testing both keys (can take hours)",
    "unlocking": "Unlocking your drive",
    "keying": "Adding this card's unlock key",
    "settings": "Restoring your settings",
    "done": "Finished. Restarting the service",
    "failed": "Stopped",
}


_BEFORE_ERASE = ("starting", "checking", "reading")


def write_status(stage, error="", path=STATUS):
    now = int(time.time())
    previous = None if stage == "starting" else read_status(path)
    data = {"stage": stage, "label": STAGES[stage], "error": error,
            "running": stage not in ("done", "failed"), "time": now,
            "started": previous.get("started", now) if previous else now}
    if stage == "failed" and previous:
        data["at"] = previous.get("stage")
        # "migrating" covers both sides of the erase, so it claims nothing.
        data["untouched"] = data["at"] in _BEFORE_ERASE
    with open(path + ".new", "w") as stream:
        json.dump(data, stream)
    os.replace(path + ".new", path)


def read_status(path=STATUS):
    try:
        with open(path) as stream:
            data = json.load(stream)
        return data if data.get("stage") in STAGES else None
    except (OSError, ValueError, AttributeError):
        return None


def settle(job, *, run=subprocess.run, path=STATUS):
    """A job that died without reporting is shown as interrupted, not as running."""
    if not job or not job.get("running") or time.time() - job["time"] <= 60:
        return job
    if run(["systemctl", "is-active", "--quiet", UNIT + ".service"], timeout=15).returncode == 0:
        return job
    current = read_status(path) or job
    if not current.get("running"):
        return current
    write_status("failed", "The storage job stopped unexpectedly. Keep every drive and backup", path)
    return read_status(path)


def launch(request, config, *, run=subprocess.run, popen=subprocess.Popen):
    """Hand the request to a new unit. A fixed unit name allows only one job."""
    if request.get("action") not in ACTIONS:
        raise MigrationError("Unknown storage action")
    if run(["systemctl", "is-active", "--quiet", UNIT + ".service"], timeout=15).returncode == 0:
        raise MigrationError("A storage job is already running")
    run(["systemctl", "reset-failed", UNIT + ".service"], capture_output=True, timeout=15)
    write_status("starting")
    process = popen(["systemd-run", "--unit=" + UNIT, "--collect", "--quiet", "--pipe",
                     # Bring the service back even if the job is killed.
                     "--property=ExecStopPost=/usr/bin/systemctl start --no-block " + SERVICE,
                     "--working-directory=/opt/easyscreen-pi", sys.executable, "-m",
                     "easyscreen_pi.setup_worker", "--config", config], stdin=subprocess.PIPE)
    try:
        process.stdin.write(json.dumps(request).encode())
        process.stdin.close()
    except OSError:
        write_status("failed", "The setup job could not be started")
        raise MigrationError("The setup job could not be started") from None


def execute(request, stage, config="/etc/easyscreen-pi.conf"):
    action = request["action"]
    from . import usb_setup
    if action == "new":
        usb_setup.quick_initialize(request, stage)
    elif action == "restore":
        usb_setup.restore(request, stage)
    elif action in ("reconnect", "import"):
        from . import recovery
        run = recovery.reconnect if action == "reconnect" else recovery.restore_upload
        run(request, stage, config)
    elif action == "cancel":
        stage("checking")
        from .secure_enrollment import EnrollmentStore
        from .migration_worker import _offline_lock
        with _offline_lock():
            usb_setup.unmount_data()
            EnrollmentStore().cancel_quick()
    elif action == "migrate":
        from . import computer_migration
        stage("checking")
        usb_setup.unmount_data()
        stage("migrating")
        computer_migration.provision(request.get("typed"), request.get("backup"),
                                     request.get("recovery"), request.get("repeat"))
    else:
        from . import computer_migration
        from .migration_worker import resume_pending_restore
        stage("checking")
        usb_setup.unmount_data()
        stage("migrating")
        for key in ("backup", "recovery"):
            validate_passphrase(request.get(key))
        resume_pending_restore(request["backup"], replacement=True, computer=True,
                               drive_passphrase=request["recovery"])
        computer_migration._complete()


class _Status(http.server.BaseHTTPRequestHandler):
    """Read-only progress. No sessions, no actions, nothing sensitive."""

    def do_GET(self):
        if self.path.startswith("/api/usb-setup/progress"):
            body, kind = json.dumps(read_status() or {}).encode(), "application/json"
        else:
            body, kind = PAGE.encode(), "text/html; charset=utf-8"
        self.send_response(200)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass


PAGE = """<!doctype html><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Preparing storage</title><body style="font:16px system-ui;background:#0f1217;color:#e6e9ef;padding:24px">
<h1>Preparing encrypted storage</h1><p>Keep the Pi powered and leave the drive connected.</p><p id="s">Working…</p>
<script>async function p(){try{const q=await(await fetch("/api/usb-setup/progress",{cache:"no-store"})).json();
document.getElementById("s").textContent=(q.label||"Working")+(q.error?": "+q.error:"");
if(q.running===false){setTimeout(()=>location.href="/",8000);return}}catch(e){}setTimeout(p,3000)}p()</script>"""


@contextlib.contextmanager
def status_pages(config):
    """Best effort: progress is a convenience and must never block the job."""
    from .config import Config
    from .persist import Persist
    from . import tls
    servers = []

    class Server(socketserver.ThreadingMixIn, http.server.HTTPServer):
        daemon_threads = allow_reuse_address = True

    try:
        cfg = Config(config)
        context = tls.context(Persist())
        for port, secure in ((cfg.web_port, False), (tls.PORT, True)):
            if not port or (secure and context is None):
                continue
            with contextlib.suppress(OSError):
                server = Server(("", port), _Status)
                if secure:
                    server.socket = context.wrap_socket(server.socket, server_side=True,
                                                        do_handshake_on_connect=False)
                threading.Thread(target=server.serve_forever, daemon=True).start()
                servers.append(server)
    except Exception:
        pass
    try:
        yield
    finally:
        for server in servers:
            server.shutdown()
            server.server_close()


def job(request, config, *, run=subprocess.run, status=write_status, pages=status_pages,
        work=execute, pause=time.sleep):
    pause(2)                                    # let the browser receive "started"
    failed = ""
    try:
        run(["systemctl", "stop", SERVICE], check=True, timeout=180)
        with pages(config):
            try:
                if request.get("action") in ("reconnect", "import"):
                    work(request, status, config)
                else:
                    work(request, status)
                status("done")
            except Exception as exc:
                # MigrationError texts are written for users and hold no secrets.
                failed = str(exc) if isinstance(exc, (MigrationError, BackupJobError,
                                                      BackupVerificationError, RestoreError)) else (
                    "An unexpected storage error. Keep every drive and backup")
                status("failed", failed)
            pause(5)
    except Exception:
        failed = "The service could not be stopped; nothing was changed"
        status("failed", failed)
    finally:
        run(["systemctl", "start", SERVICE], check=False, timeout=180)
    return 1 if failed else 0


def main(argv=None):
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--config", default="/etc/easyscreen-pi.conf")
    args = parser.parse_args(argv)
    if os.geteuid() != 0:
        return 1
    request = json.loads(sys.stdin.buffer.read(16384))
    # The pipes belong to the service this job is about to stop.
    null = os.open(os.devnull, os.O_WRONLY)
    os.dup2(null, 1)
    os.dup2(null, 2)
    if request.get("action") not in ACTIONS:
        return 1
    return job(request, args.config)


if __name__ == "__main__":
    raise SystemExit(main())
