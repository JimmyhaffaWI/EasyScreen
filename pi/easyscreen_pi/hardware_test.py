"""Opt-in hardware validation using an isolated USB disk image.

Never formats a physical disk, enrolls a production key, or enables migration.
The normal Pi update includes the synthetic fixture; authenticated local
confirmation is required for every test. Raw conversion stays disabled.
"""
import os
import re
import secrets
import shutil
import stat
import subprocess
import sys
import tempfile
import threading
from pathlib import Path

from .migration_identity import _dev_id, _read_mountinfo, identify_target
from .migration_plan import CONVERSION_ENABLED
from .storage import MOUNT
from .storage_diagnostics import usb_system_exclusion

FIXTURE = Path(__file__).with_name("hardware_test_fixture.py")
MIN_FREE = 512 * 1024 * 1024
TOOLS = ("age", "cryptsetup", "mkfs.ext4", "e2fsck", "dumpe2fs", "blkid",
         "losetup", "unshare", "mount", "umount", "udevadm")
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


class HardwareTestManager:
    def __init__(self, app):
        self.app = app
        self.lock = threading.RLock()
        self.job = {"running": False, "status": "idle", "steps": []}

    @property
    def running(self):
        with self.lock:
            return self.job["running"]

    def status(self, local=False):
        if not enabled():
            return {"enabled": False}
        with self.lock:
            result = {"enabled": True, "ready": False, "job": dict(self.job)}
            if not local:
                result["reason"] = "Open the installer via the SSH tunnel."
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
            if self.app.maintenance_pending or self.running:
                raise ValueError("Maintenance is already running.")
            fd = open_target()
            try:
                target = inspect_target(fd)
                if form["confirmation"] != confirmation(target):
                    raise ValueError("The exact spare USB confirmation is required.")
                self.job = {"running": True, "status": "running", "steps": []}
                worker = threading.Thread(target=self._work, args=(fd, confirmation(target)),
                                          name="usb-image-test", daemon=True)
                worker.start()
            except BaseException:
                os.close(fd)
                self.job = {"running": False, "status": "rejected", "steps": []}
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
                    if line.startswith("PASS:") and len(line) < 180:
                        with self.lock:
                            self.job["steps"] = (self.job["steps"] + [line.strip()[6:]])[-10:]
                ok = child.wait() == 0
            with self.lock:
                self.job["status"] = "passed" if ok else "failed"
        except Exception:
            with self.lock:
                self.job["status"] = "failed"
        finally:
            os.close(fd)
            with self.lock:
                self.job["running"] = False


def child(fd, expected):
    if os.geteuid() != 0 or not enabled():
        raise RuntimeError("Trusted Pi hardware test package required")
    if os.stat("/proc/self/ns/mnt").st_ino == os.stat("/proc/1/ns/mnt").st_ino:
        raise RuntimeError("Private mount namespace required")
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
    if inspect_target(fd, check_space=False) != target:
        raise RuntimeError("USB identity changed after test")
    image.unlink()
    os.fsync(fd)


if __name__ == "__main__":
    if len(sys.argv) != 4 or sys.argv[1] != "--child" or not re.fullmatch(r"[0-9]+", sys.argv[2]):
        raise SystemExit("Hardware-test child is internal to the development installer.")
    child(int(sys.argv[2]), sys.argv[3])
