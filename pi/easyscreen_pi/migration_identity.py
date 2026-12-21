"""Read-only migration target checks. No unmounting or destructive commands.

Only a directly attached USB disk with one existing plaintext partition is
eligible. All ambiguity, mounted siblings, unsupported topology, missing
disk sequence or system/swap ancestry must fail closed.
"""
import contextlib
import os
import re
import stat
import subprocess
from dataclasses import dataclass

from .storage import MOUNT
from .storage_diagnostics import usb_system_exclusion


class MigrationError(RuntimeError):
    pass


@dataclass(frozen=True)
class TargetIdentity:
    disk_path: str
    disk_device: str
    partition_path: str
    partition_device: str
    serial: str
    wwn: str
    disk_sequence: int
    partuuid: str
    filesystem_uuid: str
    filesystem: str
    capacity_bytes: int


def _dev_id(number):
    return f"{os.major(number)}:{os.minor(number)}"


def _block(path, expected):
    info = os.stat(path, follow_symlinks=False)
    if not stat.S_ISBLK(info.st_mode) or _dev_id(info.st_rdev) != expected:
        raise MigrationError("Block device identity changed")


def _sysfs_number(device, attribute):
    with open(f"/sys/dev/block/{device}/{attribute}", encoding="ascii") as stream:
        value = stream.read().strip()
    if not value.isascii() or not value.isdecimal():
        raise MigrationError("Missing or invalid kernel device identity")
    return int(value)


def _assert_topology(target):
    _block(target.disk_path, target.disk_device)
    _block(target.partition_path, target.partition_device)
    disk_dir = f"/sys/dev/block/{target.disk_device}"
    part_dir = f"/sys/dev/block/{target.partition_device}"
    if _sysfs_number(target.disk_device, "diskseq") != target.disk_sequence:
        raise MigrationError("USB disk was removed or reattached")
    # The sysfs disk directory must expose only this one partition. lsblk
    # output alone can omit active/unsupported child types.
    partitions = []
    for name in os.listdir(disk_dir):
        child = os.path.join(disk_dir, name)
        if os.path.isfile(os.path.join(child, "partition")):
            with open(os.path.join(child, "dev"), encoding="ascii") as stream:
                partitions.append(stream.read().strip())
    if partitions != [target.partition_device]:
        raise MigrationError("Migration requires exactly one existing partition")
    for directory in (disk_dir, part_dir):
        if os.listdir(os.path.join(directory, "holders")):
            raise MigrationError("The target is in use by another block device")
    if _sysfs_number(target.partition_device, "size") * 512 != target.capacity_bytes:
        raise MigrationError("USB partition capacity changed")


def identify_target(partition_device, *, inventory=None):
    """Derive identity from trusted inspection, never a web-supplied /dev path."""
    try:
        devices = usb_system_exclusion() if inventory is None else inventory
        matches = [(disk, part) for disk in devices for part in disk["partitions"]
                   if part["major_minor"] == partition_device]
        if len(matches) != 1:
            raise MigrationError("Active partition is not an unambiguous USB data device")
        disk, part = matches[0]
        fs = part["filesystem"]["type"]
        if (disk["system_disk"] is not False or len(disk["partitions"]) != 1 or
                fs not in ("exfat", "vfat", "ext4") or
                not part.get("uuid") or not part.get("partuuid") or
                not (disk.get("serial") or disk.get("wwn"))):
            raise MigrationError("Target must be a unique, non-system plaintext USB partition")
        if not re.fullmatch(r"/dev/sd[a-z]+", disk["path"]) or not re.fullmatch(
                re.escape(disk["path"]) + r"[1-9][0-9]*", part["path"]):
            raise MigrationError("Unsupported USB device topology")
        size = part.get("capacity_bytes")
        if type(size) is not int or size < 256 * 1024 * 1024:
            raise MigrationError("USB partition capacity is missing or too small")
        sequence = _sysfs_number(disk["major_minor"], "diskseq")
        if sequence <= 0:
            raise MigrationError("Kernel disk incarnation could not be identified")
        target = TargetIdentity(disk["path"], disk["major_minor"], part["path"],
                                part["major_minor"], disk.get("serial") or "",
                                disk.get("wwn") or "", sequence, part["partuuid"],
                                part["uuid"], fs, size)
        _assert_topology(target)
        return target
    except MigrationError:
        raise
    except (OSError, KeyError, TypeError, ValueError, RuntimeError):
        raise MigrationError("USB target identity could not be verified safely") from None


def _decode(value):
    return re.sub(r"\\([0-7]{3})", lambda match: chr(int(match.group(1), 8)), value)


def _read_mountinfo(path):
    entries = []
    with open(path, encoding="utf-8") as stream:
        for line in stream:
            left, right = line.rstrip("\n").split(" - ", 1)
            fields, fs = left.split(), right.split()
            if len(fields) < 6 or len(fs) < 3 or not re.fullmatch(r"\d+:\d+", fields[2]):
                raise MigrationError("Incomplete mount identity")
            entries.append({"id": fields[0], "device": fields[2], "root": _decode(fields[3]),
                            "target": _decode(fields[4]), "filesystem": fs[0], "options": fields[5].split(","),
                            "super": fs[2].split(",")})
    return entries


def _mount_namespaces():
    """Inspect each visible mount namespace, including the host namespace.

    A vanished process may be ignored, but inaccessible live namespaces must
    block migration. The destructive engine must additionally acquire kernel
    exclusion because new namespaces or mounts can appear after inspection.
    """
    seen = set()
    namespaces = []
    for pid in ["self", "1"] + [p for p in os.listdir("/proc") if p.isdecimal() and p != "1"]:
        root = "/proc/" + pid
        try:
            before = os.stat(root + "/ns/mnt")
            key = (before.st_dev, before.st_ino)
            if key in seen:
                continue
            entries = _read_mountinfo(root + "/mountinfo")
            after = os.stat(root + "/ns/mnt")
            if (after.st_dev, after.st_ino) != key:
                raise MigrationError("Mount namespace changed during inspection")
        except FileNotFoundError:
            if pid in ("self", "1") or os.path.exists(root):
                raise MigrationError("Unable to inspect live mount namespace") from None
            continue
        seen.add(key)
        namespaces.append(entries)
    if not namespaces:
        raise MigrationError("No mount namespaces inspected")
    return namespaces


def assert_mount_state(target, state, *, namespaces=None, mount_dir=MOUNT):
    """Require one of active, frozen (globally read-only), or unmounted."""
    if state not in ("active", "frozen", "unmounted"):
        raise MigrationError("Unknown migration mount state")
    try:
        namespaces = _mount_namespaces() if namespaces is None else namespaces
        if not namespaces:
            raise MigrationError("No mount namespaces inspected")
        observed = False
        for entries in namespaces:
            relevant = [m for m in entries if m["device"] in
                        (target.disk_device, target.partition_device)]
            if state == "unmounted":
                if relevant:
                    raise MigrationError("Target is mounted or bind-mounted")
                continue
            for mount in relevant:
                if (mount["device"] != target.partition_device or mount["target"] != mount_dir or
                        mount["root"] != "/"):
                    raise MigrationError("Target has an unexpected mount or bind mount")
                if state == "frozen" and ("ro" not in mount["options"] or "ro" not in mount["super"]):
                    raise MigrationError("Target must be mounted read-only in all namespaces")
            if len(relevant) > 1:
                raise MigrationError("Target has stacked or ambiguous mounts")
            if relevant:
                observed = True
                if any(m["target"].startswith(mount_dir + "/") for m in entries):
                    raise MigrationError("Nested mounts are not supported during migration")
        if state != "unmounted" and not observed:
            raise MigrationError("Expected data volume is not mounted")
        if state != "unmounted":
            own = _read_mountinfo("/proc/self/mountinfo") if namespaces is None else namespaces[0]
            mounted = [m for m in own if m["target"] == mount_dir]
            if len(mounted) != 1 or mounted[0]["device"] != target.partition_device:
                raise MigrationError("Active mount identity is ambiguous")
    except MigrationError:
        raise
    except (OSError, KeyError, ValueError, TypeError):
        raise MigrationError("Mount state could not be verified safely") from None


def revalidate_target(target, state, *, mount_dir=MOUNT):
    fresh = identify_target(target.partition_device)
    if fresh != target:
        raise MigrationError("Migration target changed since inspection")
    assert_mount_state(fresh, state, mount_dir=mount_dir)
    return fresh


def active_target():
    """Identify only the actual EasyScreen mounted data volume."""
    try:
        info = os.stat(MOUNT, follow_symlinks=False)
        if not stat.S_ISDIR(info.st_mode):
            raise MigrationError("Active data volume is not a directory")
        target = identify_target(_dev_id(info.st_dev))
        assert_mount_state(target, "active")
        return target
    except OSError:
        raise MigrationError("Active USB volume is unavailable") from None


def require_service_stopped(*, run=subprocess.run):
    """Offline proof building cannot execute while the normal Pi service runs."""
    try:
        result = run(["/usr/bin/systemctl", "show", "easyscreen-pi.service",
                      "--property=ActiveState,SubState,MainPID,LoadState"],
                     capture_output=True, text=True, check=True, timeout=10,
                     stdin=subprocess.DEVNULL, env={"PATH": "/usr/bin:/bin", "LC_ALL": "C"})
        values = dict(line.split("=", 1) for line in result.stdout.splitlines())
        if (values.get("LoadState") != "loaded" or values.get("ActiveState") != "inactive" or
                values.get("SubState") != "dead" or values.get("MainPID") != "0"):
            raise MigrationError("Stop the EasyScreen service before final migration preparation")
    except (OSError, ValueError, subprocess.SubprocessError):
        raise MigrationError("Unable to verify the service is stopped") from None


@contextlib.contextmanager
def exclusive_readonly_target(target):
    """Use Linux block-device exclusion to probe an unmounted target.

    Hold a read-only FD across the final evidence check. It is not a write
    claim: the future formatter must perform its own guarded exclusive
    acquisition/transition. No ordinary open by path is a substitute.
    """
    fd = None
    try:
        revalidate_target(target, "unmounted")
        fd = os.open(target.partition_path, os.O_RDONLY | os.O_EXCL |
                     os.O_NOFOLLOW | os.O_NONBLOCK | os.O_CLOEXEC)
        info = os.fstat(fd)
        if not stat.S_ISBLK(info.st_mode) or _dev_id(info.st_rdev) != target.partition_device:
            raise MigrationError("Exclusive device handle does not match the target")
        revalidate_target(target, "unmounted")
        yield fd
    except OSError:
        raise MigrationError("Unable to acquire exclusive read-only block device handle") from None
    finally:
        if fd is not None:
            os.close(fd)

