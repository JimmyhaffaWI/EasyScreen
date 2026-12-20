"""Opt-in hardware validation using an isolated USB disk image.

Never formats a physical disk, enrolls a production key, or enables migration.
The normal Pi update includes the synthetic fixture; authenticated local
confirmation is required for every test. Raw conversion stays disabled.
"""
import os
import logging
import time
import copy
import re
import secrets
import shutil
import stat
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

from .hardware_test_report import TestReportStore
from .migration_identity import _dev_id, _read_mountinfo, identify_target
from .migration_plan import CONVERSION_ENABLED
from .storage import MOUNT
from .storage_diagnostics import usb_system_exclusion

FIXTURE = Path(__file__).with_name("hardware_test_fixture.py")
MIN_FREE = 512 * 1024 * 1024
TOOLS = ("age", "cryptsetup", "mkfs.ext4", "e2fsck", "dumpe2fs", "blkid",
         "losetup", "unshare", "mount", "umount", "udevadm")
log = logging.getLogger("hardware_test")
TOOL_PATH = "/usr/sbin:/usr/bin:/sbin:/bin"


def enabled():
    if CONVERSION_ENABLED is not False:
        return False
    try:
        info = FIXTURE.lstat()
        parent = FIXTURE.parent.stat()
        return (stat.S_ISREG(info.st_mode) and info.st_uid == 0 and not info.st_mode & 0o022
                and stat.S_ISDIR(parent.st_mode) and parent.st_uid == 0 and not parent.st_mode & 0o022)
    except OSError:
        return False


def missing_tools():
    return [name for name in TOOLS if not shutil.which(name, path=TOOL_PATH)]


def inspect_target(fd, *, check_space=True):
    """Only one unambiguous, mounted, plaintext USB partition at MOUNT."""
    if not enabled():
        raise ValueError("Hardware image test is not enabled.")
    info = os.fstat(fd)
    if not stat.S_ISDIR(info.st_mode) or not os.path.samestat(info, os.stat(MOUNT)):
        raise ValueError("USB mount identity changed.")
    disks = usb_system_exclusion()
    if len(disks) != 1 or disks[0]["system_disk"] is not False:
        raise ValueError("Connect only the spare USB data disk; system disks are excluded.")
    target = identify_target(_dev_id(info.st_dev), inventory=disks)
    rows = [r for r in _read_mountinfo("/proc/self/mountinfo") if r["target"] == MOUNT]
    if (len(rows) != 1 or rows[0]["device"] != target.partition_device or
            rows[0]["root"] != "/" or rows[0]["filesystem"] != target.filesystem or
            "rw" not in rows[0]["options"]):
        raise ValueError("Spare USB is not directly mounted and writable.")
    space = os.fstatvfs(fd)
    if check_space and space.f_bavail * space.f_frsize < MIN_FREE:
        raise ValueError("Spare USB needs at least 512 MiB free.")
    return target


def confirmation(target):
    return f"TEST IMAGE {target.partuuid} {target.disk_sequence}"


def open_target():
    return os.open(MOUNT, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW | os.O_CLOEXEC)


# Only fixed public fixture labels and constrained utility results cross the
# child boundary. Never forward raw stderr, exception messages or arguments.
STAGES = (
    "inspect spare USB", "create encrypted fixture backups", "attach disposable loop",
    "verify production selector rejects loop", "overwrite and read back loop",
    "format LUKS2 and verify keyslots", "format and mount journaled EXT4",
    "restore data and verify both unlock keys", "close fixture mount and mapping",
    "scan locked image for plaintext", "remove disposable image",
)
PASSES = (
    "real age archive + two matching fixture copies",
    "production target selector rejects the disposable loop",
    "exclusive disposable loop overwrite and full readback",
    "pinned LUKS2 format, independent keyslots and wrong-key rejection",
    "pinned journaled EXT4 mkfs/fsck and protected mount",
    "interrupted-stage protection, real restoration, lock/reopen with both keys",
    "no plaintext marker found in locked disposable image",
    "disposable image removed and USB directory synced",
)
FAILURE = re.compile(r"(?:fixture error|I/O error|operation timed out|identity or validation error|"
                     r"(?:age|cryptsetup|mkfs\.ext4|e2fsck|dumpe2fs|blkid|losetup|mount|umount|udevadm) "
                     r"(?:exit -?[0-9]{1,3}|timed out))")


def failure_code(exc):
    if isinstance(exc, subprocess.TimeoutExpired):
        return "operation timed out"
    if isinstance(exc, OSError):
        return "I/O error"
    if isinstance(exc, (ValueError, RuntimeError)):
        return "identity or validation error"
    return "fixture error"


class HardwareTestManager:
    def __init__(self, app, report_store=None):
        self.app = app
        self.lock = threading.RLock()
        self.job = {"running": False, "status": "idle", "steps": [], "events": []}
        self.report_store = report_store or TestReportStore(getattr(app, "persist", None))
        self.report_error = False
        self._started = self._stage_started = None
        # Unit-test constructors without an App need not inspect real system storage.
        if app is not None or report_store is not None:
            try:
                saved = self.report_store.load()
                if saved is not None:
                    self.job = saved
                    if saved["running"]:
                        self.job.update(running=False, status="interrupted", finished_at=time.time())
                        self._save()
            except Exception:
                self.report_error = True
                log.error("Hardware test report unavailable; test start blocked")

    def _save(self):
        try:
            self.report_store.save(self.job)
        except Exception:
            self.report_error = True
            log.error("Hardware test report could not be persisted; check system storage and SD protection")
            return False
        return True

    def _event(self, line):
        kind, sep, label = line.strip().partition(": ")
        if not sep or not ((kind == "START" and label in STAGES)
                           or (kind == "PASS" and label in PASSES)
                           or (kind == "FAIL" and FAILURE.fullmatch(label))):
            return
        with self.lock:
            now = time.monotonic()
            event = {"kind": kind, "label": label, "at": time.time(),
                     "elapsed_s": round(now - self._started, 2)}
            if self._stage_started is not None:
                event["stage_elapsed_s"] = round(now - self._stage_started, 2)
            if kind == "START":
                self._stage_started = now
                self.job["stage"] = label
            elif kind == "PASS":
                self.job["steps"] = self.job["steps"] + [label]
            else:
                self.job.setdefault("error", label)
            self.job["events"] = self.job["events"] + [event]
            log.info("Hardware test %s: %s (%.2fs)", kind, label, event["elapsed_s"])
            self._save()

    @property
    def running(self):
        with self.lock:
            return self.job["running"]

    def status(self, local=False):
        if not enabled():
            return {"enabled": False}
        with self.lock:
            result = {"enabled": True, "ready": False}
            if not local:
                result["reason"] = "Open the installer via the SSH tunnel."
                return result
            result["job"] = copy.deepcopy(self.job)
            result["report_error"] = self.report_error
            if self.report_error:
                result["reason"] = "Test report unavailable; check system storage before another test."
                return result
            if self.job["status"] == "interrupted":
                result["reason"] = "Previous test was interrupted; verify cleanup before retrying."
                return result
            if self.running:
                return result
        missing = missing_tools()
        if missing:
            result["missing_tools"] = missing
            result["reason"] = "Required test utilities are missing. Install them before testing."
            return result
        fd = None
        try:
            fd = open_target()
            target = inspect_target(fd)
            result.update(ready=True, device=target.partition_path,
                          filesystem=target.filesystem, capacity_bytes=target.capacity_bytes,
                          confirmation=confirmation(target))
        except (OSError, RuntimeError, ValueError, KeyError):
            result["reason"] = "Connect one unambiguous spare USB with a supported filesystem and 512 MiB free."
        finally:
            if fd is not None:
                os.close(fd)
        return result

    def start(self, form):
        if not enabled() or missing_tools() or not isinstance(form, dict) or set(form) != {"confirmation"}:
            raise ValueError("Hardware image test is unavailable.")
        with self.app.op_lock, self.lock:
            self.app._not_busy()
            if (self.app.maintenance_pending or self.running or self.report_error
                    or self.job["status"] == "interrupted"):
                raise ValueError("Maintenance is already running.")
            fd = open_target()
            try:
                target = inspect_target(fd)
                if form["confirmation"] != confirmation(target):
                    raise ValueError("The exact spare USB confirmation is required.")
                self._started = time.monotonic()
                self._stage_started = None
                self.job = {"version": 1, "running": True, "status": "running",
                            "steps": [], "events": [], "started_at": time.time()}
                if not self._save():
                    raise ValueError("Durable test reporting unavailable.")
                worker = threading.Thread(target=self._work, args=(fd, confirmation(target)),
                                          name="usb-image-test", daemon=True)
                worker.start()
            except BaseException:
                os.close(fd)
                if self.job.get("running"):
                    self.job.update(running=False, status="rejected", finished_at=time.time())
                    self._save()
                raise
        return {"started": True}

    def _work(self, fd, expected):
        try:
            base = Path(__file__).resolve().parent.parent
            cmd = ["/usr/bin/unshare", "--mount", "--propagation", "private",
                   sys.executable, "-m", "easyscreen_pi.hardware_test",
                   "--child", str(fd), expected]
            with subprocess.Popen(cmd, cwd=base, pass_fds=(fd,), stdin=subprocess.DEVNULL,
                                  stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                                  text=True, env={"PATH": "/usr/sbin:/usr/bin:/sbin:/bin", "LC_ALL": "C",
                                                  "PYTHONUNBUFFERED": "1"}) as child:
                for line in child.stdout:
                    self._event(line)
                code = child.wait()
            with self.lock:
                self.job["exit_code"] = code
                self.job["status"] = ("passed" if code == 0 and
                                      self.job["steps"] == list(PASSES) and
                                      not self.job.get("error") else "failed")
                if self.job["status"] == "failed" and not self.job.get("error"):
                    self.job["error"] = "Child exited without complete test evidence"
        except Exception as exc:
            with self.lock:
                self.job.update(status="failed", error=failure_code(exc))
        finally:
            try:
                os.close(fd)
            finally:
                with self.lock:
                    self.job.update(running=False, finished_at=time.time(),
                                    elapsed_s=round(time.monotonic() - self._started, 2))
                    if self.report_error and self.job["status"] == "passed":
                        self.job["status"] = "failed"
                        self.job["error"] = "Test report persistence failed"
                    if not self._save() and self.job["status"] == "passed":
                        self.job["status"] = "failed"
                        self.job["error"] = "Test report persistence failed"
                    log.info("Hardware test finished: %s (exit %s)", self.job["status"],
                             self.job.get("exit_code", "unavailable"))


def child(fd, expected):
    if os.geteuid() != 0 or not enabled():
        raise RuntimeError("Trusted Pi hardware test package required")
    if os.stat("/proc/self/ns/mnt").st_ino == os.stat("/proc/1/ns/mnt").st_ino:
        raise RuntimeError("Private mount namespace required")
    print("START: inspect spare USB", flush=True)
    target = inspect_target(fd)
    if expected != confirmation(target):
        raise RuntimeError("USB identity changed")
    # The image lives on the opened USB mount, not a pathname which might
    # silently fall back to SD if the spare USB is removed.
    image = Path("/proc/self/fd") / str(fd) / (".easyscreen-hardware-test-" + secrets.token_hex(16) + ".img")
    from .hardware_test_fixture import run_lifecycle
    root = Path(tempfile.mkdtemp(prefix="easyscreen-hardware-test-", dir="/run"))
    run_lifecycle(root, image=image)
    # Successful loop cleanup has already verified the image/mapping. Remove
    # only this exclusive, random test file on the same still-mounted USB.
    print("START: remove disposable image", flush=True)
    if inspect_target(fd, check_space=False) != target:
        raise RuntimeError("USB identity changed after test")
    image.unlink()
    os.fsync(fd)
    print("PASS: disposable image removed and USB directory synced", flush=True)


if __name__ == "__main__":
    if len(sys.argv) != 4 or sys.argv[1] != "--child" or not re.fullmatch(r"[0-9]+", sys.argv[2]):
        raise SystemExit("Hardware-test child is internal to the development installer.")
    try:
        child(int(sys.argv[2]), sys.argv[3])
    except Exception as exc:
        print("FAIL: " + failure_code(exc), flush=True)
        raise SystemExit(1) from None
