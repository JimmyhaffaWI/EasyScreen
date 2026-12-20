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
