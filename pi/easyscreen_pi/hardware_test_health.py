"""Bounded, read-only hardware preflight and recovery evidence."""
import hashlib
import json
import os
import re
import subprocess
from pathlib import Path

from .health import power_status
from .migration_identity import _read_mountinfo

IMAGE_PREFIX = ".easyscreen-hardware-test-"
SCRATCH_PREFIX = "easyscreen-hardware-test-"
QUIET_SECONDS = 120
# Classify only fixed messages; never expose the journal or device serials.
USB_ERROR = re.compile(r"usb.*(?:disconnect|reset .*speed|error -[0-9]+|not accepting address|power cycle)|"
                       r"dwc_otg.*timed out|usb-storage.*(?:error|timeout)", re.I)
DISK_ERROR = re.compile(r"(?:buffer i/o error|blk_update_request.*error|I/O error.*(?:dev|sector)|"
                        r"exfat.*(?:error|corrupt)|EXT4-fs error|rejecting I/O|device offline)", re.I)


def boot_id():
    value = Path("/proc/sys/kernel/random/boot_id").read_text().strip()
    if not re.fullmatch(r"[0-9a-f-]{36}", value):
        raise ValueError("Boot identity unavailable")
    return value


def target_digest(target):
    # No serials or filesystem UUIDs are returned to the web or persisted raw.
    fields = (target.partuuid, target.serial, target.wwn,
              target.filesystem_uuid, target.capacity_bytes)
    return hashlib.sha256(json.dumps(fields).encode("utf-8")).hexdigest()


def health_checks(*, since=None, run=None, power=None):
    """A quiet recent USB bus is required. Historical throttling is a warning."""
    run = run or subprocess.run
    power = power or power_status
    checks = []
    try:
        flags = power()
    except Exception:
        flags = None
    if flags is None:
        checks.append(("Power", "blocked", "Power diagnostic unavailable"))
    elif flags & 0xF:
        checks.append(("Power", "blocked", "Active undervoltage, frequency cap, throttling or thermal limit"))
    elif flags & 0xF0000:
        checks.append(("Power", "warning", "Past power/thermal warning; no active flag"))
    else:
        checks.append(("Power", "ok", "No throttling flags"))
    try:
        base = ["/usr/bin/journalctl", "-k", "-b", "--no-pager", "-q", "-o", "cat"]
        available = run(base + ["-n", "1"], capture_output=True, text=True, timeout=5)
        if available.returncode or not available.stdout.strip():
            raise OSError("Kernel journal unavailable")
        window = f"@{int(since)}" if since is not None else f"-{QUIET_SECONDS}s"
        recent = run(base + ["--since=" + window], capture_output=True, text=True, timeout=8)
        if recent.returncode:
            raise OSError("Kernel journal unavailable")
        usb = any(USB_ERROR.search(line) for line in recent.stdout.splitlines())
        disk = any(DISK_ERROR.search(line) for line in recent.stdout.splitlines())
        checks.extend([
            ("USB bus", "blocked" if usb else "ok",
             "USB reset/disconnect or protocol error; wait for two quiet minutes" if usb else "No matching USB errors in checked window"),
            ("Storage I/O", "blocked" if disk else "ok",
             "Kernel storage I/O error detected" if disk else "No matching storage errors in checked window"),
        ])
    except (OSError, ValueError, subprocess.SubprocessError):
        checks.append(("Kernel USB/storage journal", "blocked", "Kernel diagnostics unavailable"))
    return [{"name": name, "state": state, "message": message} for name, state, message in checks]


def fixture_image_names(fd):
    """Only the bounded, fixed-format diagnostic image names, never user paths."""
    pattern = re.compile(re.escape(IMAGE_PREFIX) + r"[0-9a-f]{32}\.img")
    return sorted(name for name in os.listdir(fd) if pattern.fullmatch(name))[:16]


def clean_artifacts(fd, *, ignore_image=None):
    """Read-only check. Never detach, remove, or traverse an unrelated mount."""
    if any(name.startswith(IMAGE_PREFIX) and name != ignore_image for name in os.listdir(fd)):
        return False
    if any(p.name.startswith(SCRATCH_PREFIX) for p in Path("/run").iterdir()):
        return False
    for row in _read_mountinfo("/proc/self/mountinfo"):
        if row["target"].startswith("/run/" + SCRATCH_PREFIX):
            return False
    # Listing explicitly raises if sysfs is missing/inaccessible, rather than
    # mistaking an unavailable inventory for an empty inventory.
    for loop in Path("/sys/block").iterdir():
        if not re.fullmatch(r"loop[0-9]+", loop.name):
            continue
        try:
            backing = (loop / "loop/backing_file").read_text()
        except FileNotFoundError:
            continue  # unassociated loop
        if IMAGE_PREFIX in backing or SCRATCH_PREFIX in backing:
            return False
    return True


def blocked(checks):
    return any(row["state"] == "blocked" for row in checks)


def recovery_allowed(job, target, current_boot):
    """If a child may have been interrupted, require reboot and same spare."""
    if not job.get("recovery_required") and (job.get("recovery_verified") or
            job.get("status") not in ("failed", "interrupted")):
        return True
    return bool(job.get("boot_id") and job["boot_id"] != current_boot
                and job.get("target_digest") == target_digest(target))
