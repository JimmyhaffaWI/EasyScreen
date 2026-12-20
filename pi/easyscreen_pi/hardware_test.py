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
from .hardware_test_health import boot_id, target_digest, health_checks, clean_artifacts, blocked, recovery_allowed, fixture_image_names
from .migration_identity import _dev_id, _read_mountinfo, identify_target
from .migration_plan import CONVERSION_ENABLED
from .storage import MOUNT
from .storage_diagnostics import usb_system_exclusion

FIXTURE = Path(__file__).with_name("hardware_test_fixture.py")
MIN_FREE = 512 * 1024 * 1024
IMAGE_SIZE = 320 * 1024 * 1024
IMAGE_NAME = re.compile(r"\.easyscreen-hardware-test-[0-9a-f]{32}\.img")
TOOLS = ("age", "cryptsetup", "mkfs.ext4", "e2fsck", "dumpe2fs", "blkid",
         "losetup", "unshare", "mount", "umount", "udevadm")
log = logging.getLogger("hardware_test")
TOOL_PATH = "/usr/sbin:/usr/bin:/sbin:/bin"
PROBE_TTL = 45
PROBE_SLOW = 20
STAGE_LIMITS = {
    "create encrypted fixture backups": 480,
    "overwrite and read back loop": 600,
    "format LUKS2 and verify keyslots": 900,
    "restore and verify fixture data": 900,
    "reopen with drive recovery passphrase": 300,
    "reopen with automatic key": 300,
}
DEFAULT_STAGE_LIMIT = 180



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
    "restore and verify fixture data", "close restored volume for recovery unlock",
    "reopen with drive recovery passphrase", "close restored volume for automatic unlock",
    "reopen with automatic key", "close fixture mount and mapping",
    "scan locked image for plaintext", "remove disposable image",
)
PASSES = (
    "real age archive + two matching fixture copies",
    "production target selector rejects the disposable loop",
    "exclusive disposable loop overwrite and full readback",
    "pinned LUKS2 format, independent keyslots and wrong-key rejection",
    "pinned journaled EXT4 mkfs/fsck and protected mount",
    "interrupted-stage protection and real restoration",
    "drive recovery passphrase reopened restored data",
    "automatic key reopened restored data",
    "no plaintext marker found in locked disposable image",
    "disposable image removed and USB directory synced",
)
FAILURE = re.compile(r"(?:fixture error|I/O error|operation timed out|identity or validation error|"
                     r"(?:age|cryptsetup|mkfs\.ext4|e2fsck|dumpe2fs|blkid|losetup|mount|umount|udevadm) "
                     r"(?:exit -?[0-9]{1,3}|timed out)|cryptsetup exit -?[0-9]{1,3} "
                     r"\((?:key rejected|device busy|device unavailable|permission denied|memory unavailable|other cryptsetup failure)\))")


def failure_code(exc):
    if isinstance(exc, subprocess.TimeoutExpired):
        return "operation timed out"
    if isinstance(exc, OSError):
        return "I/O error"
    if isinstance(exc, (ValueError, RuntimeError)):
        return "identity or validation error"
    return "fixture error"


def process_waiting_on_io(pid):
    """Check the owned subprocess tree via procfs; PID races are harmless."""
    pending = [pid]
    seen = set()
    while pending and len(seen) < 128:
        current = pending.pop()
        if current in seen:
            continue
        seen.add(current)
        try:
            root = Path("/proc") / str(current)
            info = (root / "stat").read_text().rsplit(")", 1)[1].split()
            if info[0] == "D":
                return True
            pending.extend(int(p) for p in
                           (root / "task" / str(current) / "children").read_text().split())
        except (OSError, ValueError, IndexError):
            continue
    return False


class HardwareTestManager:
    def __init__(self, app, report_store=None):
        self.app = app
        self.lock = threading.RLock()
        self.job = {"running": False, "status": "idle", "steps": [], "events": []}
        self.report_store = report_store or TestReportStore(getattr(app, "persist", None))
        self.report_error = False
        self._started = self._stage_started = None
        self._active = False
        self._recovering_image = False
        self._probe = None
        self._unresolved_artifacts = False
        self._probe_started = None
        self._probe_finished = 0
        self._child_pid = None
        self._blocked_since = None
        # Unit-test constructors without an App need not inspect real system storage.
        if app is not None or report_store is not None:
            try:
                saved = self.report_store.load()
                if saved is not None:
                    self.job = saved
                    if saved["running"]:
                        self.job.update(running=False, status="interrupted", recovery_required=True, finished_at=time.time())
                        self._save()
            except Exception:
                self.report_error = True
                log.error("Hardware test report unavailable; test start blocked")

    def _save(self):
        try:
            with self.lock:
                snapshot = copy.deepcopy(self.job)
            self.report_store.save(snapshot)
        except Exception:
            with self.lock:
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
        # No SD remount or fsync while holding the HTTP status lock.
        self._save()

    @property
    def running(self):
        with self.lock:
            return self._active or self.job["running"]

    @property
    def recovery_required(self):
        with self.lock:
            return (self.report_error or self.job.get("recovery_required", False)
                    or (self.job["status"] in ("failed", "interrupted")
                        and not self.job.get("recovery_verified"))
                    or self._unresolved_artifacts)

    def validation_blockers(self):
        # Diagnostic evidence is not an authorization token. The production
        # conversion gate remains independently disabled.
        with self.lock:
            reasons = []
            if self.running or self.recovery_required:
                reasons.append("Hardware test or recovery is unfinished.")
            if (self.job["status"] != "passed" or not self.job.get("cleanup_verified")
                    or self.job["steps"] != list(PASSES) or self.report_error):
                reasons.append("Complete isolated hardware test with verified cleanup required.")
            return reasons

    def _inspect(self):
        result = {"ready": False}
        fd = None
        try:
            checks = health_checks()
            result["checks"] = checks
            if blocked(checks):
                result["reason"] = "Hardware stability checks blocked the test."
                return
            fd = open_target()
            target = inspect_target(fd)
            current_boot = boot_id()
            with self.lock:
                previous = copy.deepcopy(self.job)
            if not clean_artifacts(fd):
                with self.lock:
                    self._unresolved_artifacts = True
                result["reason"] = "Recovery required: previous test artifacts remain. Do not delete or detach blindly."
                result["recovery_required"] = True
                result["leftover_images"] = fixture_image_names(fd)
                name = previous.get("image_name")
                if (name and IMAGE_NAME.fullmatch(name) and result["leftover_images"] == [name]
                        and previous.get("status") in ("failed", "interrupted")
                        and previous.get("boot_id") != current_boot
                        and recovery_allowed(previous, target, current_boot)
                        and clean_artifacts(fd, ignore_image=name)):
                    info = os.stat(name, dir_fd=fd, follow_symlinks=False)
                    if (stat.S_ISREG(info.st_mode) and info.st_size == IMAGE_SIZE and info.st_nlink == 1
                            and info.st_dev == os.fstat(fd).st_dev):
                        result.update(recovery_confirmation="REMOVE TEST IMAGE " + name,
                                      target_digest=target_digest(target), boot_id=current_boot,
                                      image_identity=(info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns))
                return
            if not recovery_allowed(previous, target, current_boot):
                result["reason"] = "Recovery required: safely reboot, reconnect the same spare and verify cleanup."
                result["recovery_required"] = True
                return
            with self.lock:
                self._unresolved_artifacts = False
                recovering = self.recovery_required
                if recovering:
                    self.job.update(recovery_required=False, recovery_verified=True)
            if recovering and not self._save():
                result["reason"] = "Recovery evidence could not be saved."
                return
            result.update(ready=True, device=target.partition_path, filesystem=target.filesystem,
                          capacity_bytes=target.capacity_bytes, confirmation=confirmation(target),
                          target_digest=target_digest(target), boot_id=current_boot)
        except Exception:
            result["reason"] = "Spare USB identity, capacity or cleanup could not be verified."
        finally:
            if fd is not None:
                try:
                    os.close(fd)
                except OSError:
                    result = {"ready": False, "reason": "USB inspection handle could not be closed."}
            with self.lock:
                self._probe = result
                self._probe_started = None
                self._probe_finished = time.monotonic()

    def status(self, local=False, refresh=False):
        if not enabled():
            return {"enabled": False}
        with self.lock:
            result = {"enabled": True, "ready": False}
            if not local:
                result["reason"] = "Open http://127.0.0.1:8080 using an active SSH tunnel; the ordinary Pi LAN address cannot run this test."
                result["local_required"] = True
                return result
            result["job"] = copy.deepcopy(self.job)
            result["job"]["running"] = self.running
            result["recovering_image"] = self._recovering_image
            result["report_error"] = self.report_error
            result["recovery_required"] = self.recovery_required
            now = time.monotonic()
            if self.running:
                if self._started is not None:
                    result["job"]["elapsed_s"] = round(now - self._started, 1)
                age = now - (self._stage_started or self._started or now)
                result["job"]["stage_elapsed_s"] = round(age, 1)
                result["job"]["stalled"] = (age > STAGE_LIMITS.get(self.job.get("stage"), DEFAULT_STAGE_LIMIT)
                                            or self._blocked_since is not None and now - self._blocked_since > 15)
                result["job"]["blocked_io"] = self._blocked_since is not None and now - self._blocked_since > 15
                return result
            if self.report_error:
                result["reason"] = "Test report unavailable; check system storage before another test."
                return result
            missing = missing_tools()
            if missing:
                result["missing_tools"] = missing
                result["reason"] = "Required test utilities are missing. Install them before testing."
                return result
            if self._probe_started is None and (refresh or self._probe is None or now - self._probe_finished > PROBE_TTL):
                self._probe_started = now
                self._probe = None
                try:
                    threading.Thread(target=self._inspect, name="usb-image-inspect", daemon=True).start()
                except Exception:
                    self._probe_started = None
                    result["reason"] = "Could not start inspection."
                    return result
            if self._probe_started is not None:
                result["inspecting"] = True
                result["reason"] = ("USB inspection is stalled; keep power connected, do not rerun."
                                    if now - self._probe_started > PROBE_SLOW else "Checking spare USB and hardware health…")
                return result
            if self._probe:
                result.update({k: v for k, v in self._probe.items() if k not in ("target_digest", "boot_id", "image_identity")})
                result["inspection_age_s"] = round(now - self._probe_finished, 1)
                result["recovery_required"] = self.recovery_required or self._probe.get("recovery_required", False)
            return result

    def start(self, form):
        if not enabled() or missing_tools() or not isinstance(form, dict) or set(form) != {"confirmation"}:
            raise ValueError("Hardware image test is unavailable.")
        with self.app.op_lock, self.lock:
            self.app._not_busy()
            if self.app.maintenance_pending or self.running or self.recovery_required:
                raise ValueError("Maintenance or recovery is already required.")
            probe = self._probe
            if (self._probe_started is not None or not probe or not probe["ready"]
                    or time.monotonic() - self._probe_finished > PROBE_TTL
                    or form["confirmation"] != probe["confirmation"]):
                raise ValueError("Inspect the spare USB and confirm again.")
            self._started = self._stage_started = time.monotonic()
            self._blocked_since = None
            self._active = True
            previous = self.job
            self.job = {"version": 1, "running": True, "status": "running",
                        "steps": [], "events": [], "started_at": time.time(),
                        "stage": "verify spare USB and hardware health",
                        "boot_id": probe["boot_id"], "target_digest": probe["target_digest"],
                        "recovery_required": False,
                        "image_name": ".easyscreen-hardware-test-" + secrets.token_hex(16) + ".img"}
            self._probe = None
            try:
                threading.Thread(target=self._work, args=(form["confirmation"],),
                                 name="usb-image-test", daemon=True).start()
            except BaseException:
                self._active = False
                self.job = previous
                raise
        return {"started": True}

    def recover(self, form):
        """Only a durable report-bound synthetic image, never legacy/unknown files."""
        if not enabled() or not isinstance(form, dict) or set(form) != {"confirmation"}:
            raise ValueError("Recovery unavailable")
        with self.app.op_lock, self.lock:
            self.app._not_busy()
            probe = self._probe
            if (self.app.maintenance_pending or self.running or self.report_error
                    or self._probe_started is not None or not probe
                    or time.monotonic() - self._probe_finished > PROBE_TTL
                    or not probe.get("recovery_confirmation")
                    or form["confirmation"] != probe["recovery_confirmation"]):
                raise ValueError("Inspect and confirm recovery again")
            self._active = True
            self._recovering_image = True
            self._started = self._stage_started = time.monotonic()
            self._probe = None
            try:
                threading.Thread(target=self._recover_image, args=(copy.deepcopy(probe),),
                                 name="usb-image-recovery", daemon=True).start()
            except BaseException:
                self._active = self._recovering_image = False
                raise
        return {"started": True}

    def _recover_image(self, probe):
        fd = None
        try:
            fd = open_target()
            target = inspect_target(fd, check_space=False)
            current_boot = boot_id()
            name = self.job.get("image_name", "")
            if (not IMAGE_NAME.fullmatch(name) or
                    probe["recovery_confirmation"] != "REMOVE TEST IMAGE " + name
                    or probe["boot_id"] != current_boot or probe["target_digest"] != target_digest(target)
                    or self.job.get("status") not in ("failed", "interrupted")
                    or self.job.get("boot_id") == current_boot
                    or not recovery_allowed(self.job, target, current_boot)
                    or blocked(health_checks()) or not clean_artifacts(fd, ignore_image=name)):
                raise ValueError("Recovery identity changed")
            info = os.stat(name, dir_fd=fd, follow_symlinks=False)
            if (not stat.S_ISREG(info.st_mode) or info.st_nlink != 1 or info.st_size != IMAGE_SIZE
                    or info.st_dev != os.fstat(fd).st_dev
                    or (info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns) != probe["image_identity"]
                    or inspect_target(fd, check_space=False) != target):
                raise ValueError("Recovery file identity changed")
            os.unlink(name, dir_fd=fd)
            os.fsync(fd)
            if not clean_artifacts(fd):
                raise ValueError("Recovery cleanup not verified")
            with self.lock:
                self._unresolved_artifacts = False
                self.job.update(recovery_required=False, recovery_verified=True)
            self._save()
        except Exception:
            log.warning("Hardware test image recovery did not verify; inspect again")
        finally:
            try:
                if fd is not None:
                    os.close(fd)
            finally:
                with self.lock:
                    self._active = self._recovering_image = False
                    self._probe = None

    def _watch(self, stop):
        """Advisory watchdog. Never kill a process or detach a device on timeout."""
        warned = False
        while not stop.wait(2):
            with self.lock:
                pid = self._child_pid
                age = time.monotonic() - (self._stage_started or self._started)
                limit = STAGE_LIMITS.get(self.job.get("stage"), DEFAULT_STAGE_LIMIT)
            waiting = process_waiting_on_io(pid) if pid else False
            with self.lock:
                if waiting:
                    self._blocked_since = self._blocked_since or time.monotonic()
                else:
                    self._blocked_since = None
                stalled = age > limit or (self._blocked_since is not None and
                                           time.monotonic() - self._blocked_since > 15)
                if stalled and not warned:
                    self.job["stall_observed"] = True
                    log.warning("Hardware test has delayed progress; no forced cleanup will be attempted")
                warned = stalled

    def _work(self, expected):
        fd = None
        launched = False
        code = None
        outcome = "rejected"
        error = None
        cleanup = False
        stop = threading.Event()
        try:
            threading.Thread(target=self._watch, args=(stop,), name="usb-image-watch", daemon=True).start()
            if not self._save():
                raise ValueError("Reporting unavailable")
            fd = open_target()
            target = inspect_target(fd)
            if (expected != confirmation(target) or target_digest(target) != self.job["target_digest"]
                    or boot_id() != self.job["boot_id"]):
                raise ValueError("Spare identity changed")
            if not clean_artifacts(fd):
                with self.lock:
                    self._unresolved_artifacts = True
                raise ValueError("Previous test artifacts remain")
            checks = health_checks()
            with self.lock:
                self.job["preflight"] = checks
            if blocked(checks):
                error = "Hardware stability checks blocked the test"
                return
            # Durable recovery marker before the child can touch the image.
            with self.lock:
                self.job["recovery_required"] = True
                self.job.setdefault("image_name", ".easyscreen-hardware-test-" + secrets.token_hex(16) + ".img")
            if not self._save():
                raise ValueError("Reporting unavailable")
            base = Path(__file__).resolve().parent.parent
            cmd = ["/usr/bin/unshare", "--mount", "--propagation", "private",
                   sys.executable, "-m", "easyscreen_pi.hardware_test",
                   "--child", str(fd), expected, self.job["image_name"]]
            launched = True
            outcome = "failed"
            with subprocess.Popen(cmd, cwd=base, pass_fds=(fd,), stdin=subprocess.DEVNULL,
                                  stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                                  text=True, env={"PATH": TOOL_PATH, "LC_ALL": "C",
                                                  "PYTHONUNBUFFERED": "1"}) as child:
                with self.lock:
                    self._child_pid = child.pid
                for line in child.stdout:
                    self._event(line)
                code = child.wait()
            with self.lock:
                self._child_pid = None
                self.job["stage"] = "verify final cleanup and hardware stability"
                self._stage_started = time.monotonic()
            cleanup = (inspect_target(fd, check_space=False) == target and clean_artifacts(fd))
            final_checks = health_checks(since=self.job["started_at"])
            with self.lock:
                self.job["final_checks"] = final_checks
                if (code == 0 and self.job["steps"] == list(PASSES)
                        and not self.job.get("error") and cleanup and not blocked(final_checks)
                        and not self.report_error):
                    outcome = "passed"
                else:
                    error = ("Cleanup could not be verified" if not cleanup else
                             "Hardware stability changed during the test" if blocked(final_checks) else
                             "Child exited without complete test evidence")
        except Exception as exc:
            error = failure_code(exc)
        finally:
            stop.set()
            if fd is not None:
                try:
                    os.close(fd)
                except OSError:
                    if launched:
                        outcome, cleanup = "failed", False
                    error = "I/O error"
            with self.lock:
                self._child_pid = None
                self.job.update(running=False, status=outcome, exit_code=code,
                                cleanup_verified=cleanup, recovery_required=launched and outcome != "passed",
                                finished_at=time.time(), elapsed_s=round(time.monotonic() - self._started, 2))
                if error:
                    self.job.setdefault("error", error)
            if not self._save():
                with self.lock:
                    self.job.update(status="failed", recovery_required=True, error="Test report persistence failed")
            with self.lock:
                self._active = False
                self._blocked_since = None
                log.info("Hardware test finished: %s (exit %s)", self.job["status"], code)


def child(fd, expected, name):
    if os.geteuid() != 0 or not enabled() or not IMAGE_NAME.fullmatch(name):
        raise RuntimeError("Trusted Pi hardware test package required")
    if os.stat("/proc/self/ns/mnt").st_ino == os.stat("/proc/1/ns/mnt").st_ino:
        raise RuntimeError("Private mount namespace required")
    print("START: inspect spare USB", flush=True)
    target = inspect_target(fd)
    if expected != confirmation(target):
        raise RuntimeError("USB identity changed")
    # The image lives on the opened USB mount, not a pathname which might
    # silently fall back to SD if the spare USB is removed.
    image = Path("/proc/self/fd") / str(fd) / name
    from .hardware_test_fixture import run_lifecycle
    root = Path(tempfile.mkdtemp(prefix="easyscreen-hardware-test-", dir="/run"))
    image_identity = run_lifecycle(root, image=image)
    # Successful loop cleanup has already verified the image/mapping. Remove
    # only this exclusive, random test file on the same still-mounted USB.
    print("START: remove disposable image", flush=True)
    if inspect_target(fd, check_space=False) != target:
        raise RuntimeError("USB identity changed after test")
    info = image.stat(follow_symlinks=False)
    if not stat.S_ISREG(info.st_mode) or (info.st_dev, info.st_ino) != image_identity:
        raise RuntimeError("Disposable image identity changed")
    image.unlink()
    os.fsync(fd)
    if os.path.lexists(image):
        raise RuntimeError("Disposable image removal not verified")
    print("PASS: disposable image removed and USB directory synced", flush=True)


if __name__ == "__main__":
    if len(sys.argv) != 5 or sys.argv[1] != "--child" or not re.fullmatch(r"[0-9]+", sys.argv[2]):
        raise SystemExit("Hardware-test child is internal to the development installer.")
    try:
        child(int(sys.argv[2]), sys.argv[3], sys.argv[4])
    except Exception as exc:
        print("FAIL: " + failure_code(exc), flush=True)
        raise SystemExit(1) from None
