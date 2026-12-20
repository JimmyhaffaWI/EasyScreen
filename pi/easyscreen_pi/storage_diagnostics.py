"""Read-only block-device inventory. Never mounts or modifies storage.

Inventory is informational, not authorization to format a device.
"""
import json
import subprocess


class StorageDiagnosticError(RuntimeError):
    """The block-device inventory could not be obtained safely."""


LSBLK_COMMAND = (
    "lsblk", "--json", "--bytes", "--tree", "--output",
    "NAME,PATH,TYPE,TRAN,MODEL,SERIAL,WWN,PKNAME,UUID,PARTUUID,MAJ:MIN",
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
                })
            inventory.append({
                "path": disk["path"],
                "major_minor": disk["maj:min"],
                "model": disk.get("model"),
                "serial": disk.get("serial"),
                "wwn": disk.get("wwn"),
                "uuid": disk.get("uuid"),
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
                               "filesystem": fs[0], "source": fs[1]})
        roots = [m for m in mounts if m["target"] == "/"]
        if not roots:
            raise ValueError("Root mount not found")
        if any(m["filesystem"] in ("overlay", "overlayfs") for m in roots):
            if not any(m["target"] == "/media/root-ro" for m in mounts):
                raise ValueError("Overlay backing mount not found")
        return mounts
    except (OSError, ValueError, IndexError) as exc:
        raise StorageDiagnosticError("Unable to identify critical mounts") from exc
