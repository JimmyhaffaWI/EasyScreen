"""Privacy-safe equipment health snapshots, independent of observation data."""
from datetime import datetime, timezone
import math


def _number(value, minimum=0):
    if type(value) not in (int, float):
        return None
    try:
        return value if math.isfinite(value) and value >= minimum else None
    except OverflowError:
        return None


def snapshot(hardware, health, now=None):
    """Return a versioned diagnostic snapshot without paths or device identifiers."""
    now = now or datetime.now(timezone.utc)
    hardware = hardware if isinstance(hardware, dict) else {}
    states = {state: 0 for state in ("ok", "down", "off", "wait")}
    for item in health if isinstance(health, (list, tuple)) else ():
        state = item.get("state") if isinstance(item, dict) else None
        if isinstance(state, str) and state in states:
            states[state] += 1
    memory = hardware.get("memory")
    memory = memory if isinstance(memory, dict) else {}
    disk = hardware.get("usb_disk")
    disk = disk if isinstance(disk, dict) else {}
    return {
        "kind": "easyscreen-equipment-health",
        "format": 1,
        "day": now.astimezone(timezone.utc).date().isoformat(),
        "uptime_s": _number(hardware.get("uptime_s")),
        "temperature_c": _number(hardware.get("temperature_c"), -50),
        "memory_total_mb": _number(memory.get("MemTotal")),
        "memory_available_mb": _number(memory.get("MemAvailable")),
        "usb_total_mb": _number(disk.get("total_mb")),
        "usb_free_mb": _number(disk.get("free_mb")),
        "equipment_states": states,
    }
