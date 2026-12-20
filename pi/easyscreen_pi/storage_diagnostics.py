"""Read-only block-device inventory. Never mounts or modifies storage.

Inventory is informational, not authorization to format a device.
"""
import json
import os
import re
import stat
import subprocess


class StorageDiagnosticError(RuntimeError):
    """The block-device inventory could not be obtained safely."""


LSBLK_COMMAND = (
    "lsblk", "--json", "--bytes", "--tree", "--output",
    "NAME,PATH,TYPE,TRAN,MODEL,SERIAL,WWN,PKNAME,UUID,PARTUUID,MAJ:MIN,FSTYPE,FSVER,SIZE,FSSIZE,FSUSED,FSAVAIL",
)


def usb_inventory(run=subprocess.run):
    """Return USB disks and their direct partitions, with identity metadata.

    Only disks explicitly identified as USB by lsblk are included.
    System-drive exclusion is a separate mandatory migration safeguard.
    """
    try:
        result = run(list(LSBLK_COMMAND), capture_output=True, text=True,
                     timeout=15, check=True)
        data = json.loads(result.stdout)
        devices = data["blockdevices"]
        if not isinstance(devices, list):
            raise ValueError("Invalid block-device list")
        inventory = []
        for disk in devices:
            if disk.get("type") != "disk" or disk.get("tran") != "usb":
                continue
            if not disk.get("path") or not disk.get("maj:min"):
                raise ValueError("USB disk identity is incomplete")
            partitions = []
            for part in disk.get("children") or []:
                if part.get("type") != "part":
                    continue
                if not part.get("path") or not part.get("maj:min"):
                    raise ValueError("USB partition identity is incomplete")
                partitions.append({
                    "path": part["path"],
                    "major_minor": part["maj:min"],
                    "uuid": part.get("uuid"),
                    "partuuid": part.get("partuuid"),
                    "filesystem": filesystem_info(part),
                    "capacity_bytes": capacity_bytes(part),
                    "filesystem_space": filesystem_space(part),
                })
            inventory.append({
                "path": disk["path"],
                "major_minor": disk["maj:min"],
                "model": disk.get("model"),
                "serial": disk.get("serial"),
                "wwn": disk.get("wwn"),
                "uuid": disk.get("uuid"),
                "filesystem": filesystem_info(disk),
                "capacity_bytes": capacity_bytes(disk),
                "filesystem_space": filesystem_space(disk),
                "partitions": partitions,
            })
        return inventory
    except (OSError, subprocess.SubprocessError, ValueError, KeyError,
            TypeError, AttributeError) as exc:
        raise StorageDiagnosticError("Unable to inspect USB devices") from exc


def system_mounts(mountinfo="/proc/self/mountinfo"):
    """Read critical mount identities without mounting or writing anything.

    Returns all matching entries (including stacked mounts). Physical disk
    ancestry and swap protection must be resolved separately before migration.
    """
    critical = {"/", "/boot", "/boot/firmware", "/media/root-ro",
                "/usr", "/var", "/etc", "/home", "/opt"}
    mounts = []
    try:
        with open(mountinfo, encoding="utf-8") as stream:
            for line in stream:
                left, right = line.rstrip("\n").split(" - ", 1)
                fields, fs = left.split(), right.split()
                if len(fields) < 6 or len(fs) < 3:
                    raise ValueError("Incomplete mountinfo entry")
                target = fields[4]
                if target not in critical:
                    continue
                major, minor = fields[2].split(":")
                if not major.isdigit() or not minor.isdigit():
                    raise ValueError("Invalid mount device identity")
                mounts.append({"target": target, "major_minor": fields[2],
                               "filesystem": fs[0], "source": fs[1],
                               "mount_options": fields[5],
                               "super_options": fs[2]})
        roots = [m for m in mounts if m["target"] == "/"]
        if not roots:
            raise ValueError("Root mount not found")
        for root in roots:
            if root["filesystem"] not in ("overlay", "overlayfs"):
                continue
            backing = [m for m in mounts if m["target"] == "/media/root-ro"]
            if len(backing) != 1:
                raise ValueError("Missing or ambiguous overlay backing mount")
            lower = backing[0]
            if (lower["filesystem"] in ("overlay", "overlayfs") or
                    lower["major_minor"].split(":")[0] == "0"):
                raise ValueError("Overlay backing mount is not a block filesystem")
            options = root["super_options"].split(",")
            lowerdirs = [o.split("=", 1)[1] for o in options
                         if o.startswith("lowerdir=")]
            # Support the Raspberry Pi OS layout only. Other overlay layouts
            # must fail closed until their backing devices can be resolved.
            if lowerdirs != ["/media/root-ro"]:
                raise ValueError("Unsupported or ambiguous overlay lowerdir")
            if "ro" not in lower["mount_options"].split(","):
                raise ValueError("Overlay backing mount is not read-only")
        return mounts
    except (OSError, ValueError, IndexError) as exc:
        raise StorageDiagnosticError("Unable to identify critical mounts") from exc


def physical_disks(device_id, run=subprocess.run):
    """Resolve a block device major:minor to every physical disk ancestor.

    lsblk can repeat a mapped device under multiple backing devices; collect
    every parent edge rather than trusting a single PKNAME. Unknown ancestry
    raises an error. Results are diagnostic, not permission to format.
    """
    try:
        result = run(list(LSBLK_COMMAND), capture_output=True, text=True,
                     timeout=15, check=True)
        roots = json.loads(result.stdout)["blockdevices"]
        if not isinstance(roots, list):
            raise ValueError("Invalid block-device tree")
        nodes, parents = {}, {}

        def visit(node, parent=None):
            ident = node["maj:min"]
            major, minor = ident.split(":")
            if not major.isdigit() or not minor.isdigit():
                raise ValueError("Invalid block identity")
            kind, path = node["type"], node["path"]
            if not kind or not path:
                raise ValueError("Incomplete block identity")
            if ident in nodes and nodes[ident] != (kind, path):
                raise ValueError("Conflicting block identity")
            nodes[ident] = (kind, path)
            if parent is not None:
                parents.setdefault(ident, set()).add(parent)
            for child in node.get("children") or []:
                visit(child, ident)

        for root in roots:
            visit(root)

        def resolve(ident, trail):
            if ident in trail or ident not in nodes:
                raise ValueError("Unknown or cyclic block ancestry")
            kind, path = nodes[ident]
            upstream = parents.get(ident, set())
            if kind == "disk" and not upstream:
                return {(ident, path)}
            if not upstream:
                raise ValueError("No physical disk ancestor")
            disks = set()
            for parent in upstream:
                disks.update(resolve(parent, trail | {ident}))
            return disks

        return [{"major_minor": ident, "path": path}
                for ident, path in sorted(resolve(device_id, set()))]
    except (OSError, subprocess.SubprocessError, ValueError, KeyError,
            TypeError, AttributeError, RecursionError) as exc:
        raise StorageDiagnosticError("Unable to resolve physical disk ancestry") from exc


def usb_system_exclusion(run=subprocess.run, mountinfo="/proc/self/mountinfo",
                         swaps="/proc/swaps", stat_path=os.stat):
    """Return USB inventory annotated with critical-system-disk exclusion.

    A single lsblk snapshot is shared across all ancestry lookups. Failure
    to resolve any critical block mount aborts the entire diagnostic.
    This is not formatting authorization: other mounts, overlay
    layout coverage and fresh identity checks are still required.
    """
    mounts = system_mounts(mountinfo)
    try:
        snapshot = run(list(LSBLK_COMMAND), capture_output=True, text=True,
                       timeout=15, check=True)
    except (OSError, subprocess.SubprocessError) as exc:
        raise StorageDiagnosticError("Unable to inspect system disks") from exc

    def cached_run(*args, **kwargs):
        return snapshot

    protected = set()
    for mount in mounts:
        if (mount["target"] == "/" and
                mount["filesystem"] in ("overlay", "overlayfs")):
            # system_mounts verifies the supported read-only lowerdir;
            # its block device is resolved by the following mount entries.
            continue
        for disk in physical_disks(mount["major_minor"], run=cached_run):
            protected.add(disk["major_minor"])
    if not protected:
        raise StorageDiagnosticError("No physical system disk identified")

    for ident in active_swap_devices(swaps, stat_path):
        for disk in physical_disks(ident, run=cached_run):
            protected.add(disk["major_minor"])

    inventory = usb_inventory(run=cached_run)
    validate_usb_identities(inventory)
    for disk in inventory:
        disk["system_disk"] = disk["major_minor"] in protected
        disk["format_authorized"] = False
    return inventory


def active_swap_devices(swaps="/proc/swaps", stat_path=os.stat):
    """Resolve active swap partitions and swapfiles to block identities.

    Unsupported virtual or overlay-backed swap fails closed during ancestry
    resolution. Never disables swap or changes its backing storage.
    """
    try:
        identities = set()
        with open(swaps, encoding="utf-8") as stream:
            if stream.readline().split() != [
                    "Filename", "Type", "Size", "Used", "Priority"]:
                raise ValueError("Invalid swap inventory header")
            for line in stream:
                fields = line.split()
                if len(fields) != 5:
                    raise ValueError("Invalid swap entry")
                path, kind = fields[:2]
                path = re.sub(r"\\([0-7]{3})",
                              lambda m: chr(int(m.group(1), 8)), path)
                info = stat_path(path)
                if kind == "partition" and stat.S_ISBLK(info.st_mode):
                    dev = info.st_rdev
                elif kind == "file" and stat.S_ISREG(info.st_mode):
                    dev = info.st_dev
                else:
                    raise ValueError("Unrecognized swap backing device")
                identities.add(f"{os.major(dev)}:{os.minor(dev)}")
        return identities
    except (OSError, ValueError, TypeError, AttributeError) as exc:
        raise StorageDiagnosticError("Unable to identify active swap") from exc


def validate_usb_identities(inventory):
    """Reject duplicate candidate paths, block identities and stable IDs."""
    seen = {key: set() for key in
            ("path", "major_minor", "uuid", "partuuid", "wwn", "serial")}
    for disk in inventory:
        for device in [disk] + disk["partitions"]:
            for key, values in seen.items():
                value = device.get(key)
                if not value:
                    if key in ("path", "major_minor"):
                        raise StorageDiagnosticError("Incomplete USB identity")
                    continue
                if value in values:
                    raise StorageDiagnosticError("Ambiguous USB " + key)
                values.add(value)


def filesystem_info(device):
    """Describe the signature reported by lsblk, without probing or mounting.

    Missing signatures are unknown, not proof that a device is empty.
    """
    raw = device.get("fstype")
    version = device.get("fsver")
    kind = raw.strip().lower() if isinstance(raw, str) else ""
    if kind == "vfat":
        category = "fat"
    elif kind in ("exfat", "ext4"):
        category = kind
    elif kind == "crypto_luks":
        category = "encrypted"
    else:
        category = "unsupported" if kind else "unknown"
    encryption = None
    if kind == "crypto_luks":
        reported = str(version).strip() if version is not None else ""
        luks_version = {"1": 1, "2": 2}.get(reported)
        encryption = {
            "format": "LUKS",
            "version": luks_version,
            "classification": {1: "luks1", 2: "luks2"}.get(
                luks_version, "unknown"),
            "version_source": "lsblk" if luks_version is not None else None,
        }
        children = device.get("children") or []
        mappings = []
        for child in children:
            if child.get("type") != "crypt":
                continue
            if not child.get("path") or not child.get("maj:min"):
                raise StorageDiagnosticError("Incomplete encrypted mapping identity")
            inner_type = child.get("fstype")
            mappings.append({
                "path": child["path"],
                "major_minor": child["maj:min"],
                "filesystem_type": inner_type or None,
                "uuid": child.get("uuid"),
                "capacity_bytes": capacity_bytes(child),
                "filesystem_space": filesystem_space(child),
                "filesystem_version": child.get("fsver") or None,
            })
        encryption["state"] = (
            "unlocked" if mappings else "unknown" if children else "locked"
        )
        encryption["state_source"] = "lsblk"
        encryption["mappings"] = mappings
    return {"type": kind or None, "version": version or None,
            "category": category, "encryption": encryption}


def capacity_bytes(device):
    """Return reported block capacity in bytes, not usable filesystem space.

    Missing or malformed values remain unknown rather than becoming zero.
    lsblk --bytes supplies integer sizes; accept decimal strings as well.
    """
    size = device.get("size")
    if type(size) is int:
        return size if size >= 0 else None
    if isinstance(size, str) and size.isascii() and size.isdecimal():
        try:
            return int(size)
        except ValueError:
            return None
    return None


def filesystem_space(device):
    """Report lsblk filesystem statistics in bytes, when available.

    Unmounted or inaccessible filesystems normally have no statistics.
    Available space excludes filesystem reservations; do not derive it
    from block capacity or assume total equals used plus available.
    """
    total = capacity_bytes({"size": device.get("fssize")})
    used = capacity_bytes({"size": device.get("fsused")})
    available = capacity_bytes({"size": device.get("fsavail")})
    if (total is None or total == 0 or used is None or available is None
            or used > total or available > total or used + available > total):
        return {"total_bytes": None, "used_bytes": None,
                "available_bytes": None, "status": "unknown"}
    return {"total_bytes": total, "used_bytes": used,
            "available_bytes": available, "status": "reported"}
