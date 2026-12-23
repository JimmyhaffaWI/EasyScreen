"""Is every input of the Pi box working? A quiet Pi looks just like "no police around", so a broken or unplugged part
must say so: on the phone page (Status), and on the display ("+PI ?" after Phone, from the W line).

Each input is "ok", "down" (expected but not working) or "off" (not set up / optional and not there). Only "down"
counts on the display. A GPS puck without a fix yet is "wait" (normal indoors, and for a minute after a cold start)."""
import time
import subprocess

SDR_STALE_S = 30          # rtl_power sweeps every few seconds: none for this long = not listening
SPOTTER_STALE_S = 75      # the Spotter sends status every 30 s
GPS_FIX_S = 10


def power_status(run=None):
    run = run or subprocess.run
    try:
        result = run(["vcgencmd", "get_throttled"], capture_output=True, text=True, timeout=2)
        if result.returncode:
            return None
        return int(result.stdout.strip().split("=", 1)[1], 16)
    except (OSError, ValueError, IndexError, subprocess.SubprocessError):
        return None


def power_health(flags):
    """Interpret flags for ordinary equipment status only, not storage authorization."""
    if type(flags) is not int or not 0 <= flags <= 0xffffffff:
        return "wait", "power diagnostic unavailable or invalid"
    active = flags & 0xf
    historical = (flags >> 16) & 0xf
    labels = ("undervoltage", "frequency capped", "throttled", "thermal limit")
    if active:
        return "down", "active: " + ", ".join(label for bit, label in enumerate(labels)
                                              if active & (1 << bit)) + " (0x%x)" % flags
    if historical:
        return "wait", "occurred since boot: " + ", ".join(label for bit, label in enumerate(labels)
                                                          if historical & (1 << bit)) + " (0x%x)" % flags
    if flags:
        return "wait", "unrecognized power flags (0x%x)" % flags
    return "ok", "no power or thermal flags"


def check(hub, link, reader, sdrs, gps, storage, cfg, now=None):
    """[{name, state, why}] for the display link, the Spotter, each SDR dongle, the GPS puck and the USB drive."""
    now = time.time() if now is None else now
    out = []

    def add(name, state, why=""):
        out.append({"name": name, "state": state, "why": why})

    add("Display", "ok" if link and link.up else "down", "" if link and link.up else "not linked (Menu > Pair phone on the display)")
    if cfg.spotter_port == "off":
        add("Spotter", "off", "turned off in the settings")
    elif reader is not None and hasattr(reader, "diagnostics"):
        d = reader.diagnostics()
        if d["up"]:
            add("Spotter", "ok")
        else:
            # Keep the fault visible on the display while automatic recovery runs.
            why = d.get("radio_issue") or {"connecting": "connecting; waiting for valid data",
                   "recovering": "not responding; attempting recovery",
                   "paused": "temporarily paused for update",
                   "not found": "not found on USB; rescanning"}.get(d["state"], d["state"])
            add("Spotter", "down", why)
    elif reader is not None and reader.path and now - hub.sp_last < SPOTTER_STALE_S:
        add("Spotter", "ok")
    elif reader is not None and reader.path:
        add("Spotter", "down", "on %s but %s" % (reader.path, "quiet for %d s" % int(now - hub.sp_last) if hub.sp_last else "no valid data received"))
    else:
        add("Spotter", "down", "not found on USB")
    five = getattr(reader, "five", None)
    if five is not None:                                   # only once a 5 GHz Spotter has been seen
        d = five.diagnostics()
        add("5 GHz Spotter", "ok" if d["up"] else "down", "" if d["up"] else d.get("radio_issue") or d["state"])
    if cfg.sdr_enabled == "off":
        add("SDR", "off", "turned off in the settings")
    else:
        for name, st in sorted((sdrs.health(now) if hasattr(sdrs, "health") else {}).items()):
            add(name, st["state"], st["why"])
    if gps is None or cfg.gps_port == "off":
        add("GPS", "off", "turned off in the settings")
    elif not getattr(gps, "port", None):
        add("GPS", "off" if cfg.gps_port in ("", "auto") else "down", "no puck plugged in" if cfg.gps_port in ("", "auto") else
            "not found on %s" % cfg.gps_port)
    elif gps.lat is not None and now - gps.t < GPS_FIX_S:
        add("GPS", "ok")
    else:
        add("GPS", "wait", "puck on %s, no fix yet" % gps.port)
    usb = bool(storage and storage.usb())
    add("USB drive", "ok" if usb else "down" if getattr(cfg, "usb_expected", True) else "off",
        "" if usb else "not plugged in: nothing is logged (map, marks, learning)")
    if usb and getattr(hub, "events", None) is None:
        add("Drive database", "down", "not open; waiting for recovery")
    elif usb and getattr(hub.events, "storage_error", None):
        add("Drive database", "down", "logging suspended; waiting for recovery")
    elif usb:
        add("Drive database", "ok")
    flags = power_status()
    if flags is not None:
        state, why = power_health(flags)
        add("Power", state, why)
    return out


def down(items):
    return [i["name"] for i in items if i["state"] == "down"]

