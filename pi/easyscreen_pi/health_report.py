"""Privacy-safe equipment health snapshots, independent of observation data."""
from datetime import datetime, timezone
import math


def _number(value, minimum=0):
    if type(value) in (int, float) and math.isfinite(value) and value >= minimum:
        return value
    return None


def snapshot(hardware, health, now=None):
    """Return a versioned diagnostic snapshot without paths or device identifiers."""
    now = now or datetime.now(timezone.utc)
    states = {state: 0 for state in ("ok", "down", "off", "wait")}
    for item in health:
        state = item.get("state")
        if state in states:
            states[state] += 1
    memory = hardware.get("memory") or {}
    disk = hardware.get("usb_disk") or {}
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
