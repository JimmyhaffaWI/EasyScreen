"""Read-only hardware information; no device serials, GPS positions, Wi-Fi secrets or drive data."""
import glob
import os
import platform
import subprocess
import urllib.error
import urllib.request


def _text(path):
    try:
        with open(path) as f:
            return f.read().strip().strip("\x00")
    except OSError:
        return ""


def _command(args):
    try:
        return subprocess.run(args, capture_output=True, text=True, timeout=3, check=True).stdout.strip()
    except (OSError, subprocess.SubprocessError):
        return ""


def _capacity(path):
    try:
        st = os.statvfs(path)
        return {"total_mb": st.f_blocks * st.f_frsize // (1 << 20), "free_mb": st.f_bavail * st.f_frsize // (1 << 20)}
    except OSError:
        return {}


def hardware(storage):
    memory = {}
    for line in _text("/proc/meminfo").splitlines():
        if line.startswith(("MemTotal:", "MemAvailable:")):
            k, v, *_ = line.split()
            memory[k.rstrip(":")] = int(v) // 1024
    usb = []
    for dev in sorted(glob.glob("/sys/bus/usb/devices/*")):
        vendor, product = _text(dev + "/idVendor"), _text(dev + "/idProduct")
        if vendor and product:
            usb.append({"id": vendor + ":" + product, "model": " ".join(filter(None, (_text(dev + "/manufacturer"), _text(dev + "/product"))))})
    temp = _text("/sys/class/thermal/thermal_zone0/temp")
    uptime = _text("/proc/uptime").split()
    return {"model": _text("/proc/device-tree/model") or platform.machine(),
            "os": next((l.split("=", 1)[1].strip('"') for l in _text("/etc/os-release").splitlines() if l.startswith("PRETTY_NAME=")), ""),
            "kernel": platform.release(), "uptime_s": int(float(uptime[0])) if uptime else None,
            "temperature_c": round(int(temp) / 1000, 1) if temp.isdigit() else None,
            "load": list(os.getloadavg()), "memory": memory, "power": _command(["vcgencmd", "get_throttled"]) or "unavailable",
            "system_disk": _capacity("/media/root-ro" if os.path.ismount("/media/root-ro") else "/"),
            "usb_disk": _capacity(storage.root) if storage and storage.usb() else {},
            "usb_devices": usb}


def connectivity():
    targets = {"Software updates": "https://github.com/", "Map source": "https://build.protomaps.com/",
               "Location service": "https://overpass-api.de/api/interpreter",
               "Location fallback": "https://overpass.kumi.systems/api/interpreter",
               "FCC source": "https://data.fcc.gov/"}
    out = []
    for name, url in targets.items():
        try:
            with urllib.request.urlopen(urllib.request.Request(url, method="HEAD"), timeout=5) as r:
                status = "HTTP %d" % r.status
            out.append({"name": name, "reachable": True, "detail": status})
        except urllib.error.HTTPError as e:
            out.append({"name": name, "reachable": True, "detail": "HTTP %d (server replied; download not tested)" % e.code})
        except (OSError, ValueError) as e:
            out.append({"name": name, "reachable": False, "detail": str(e)})
    return out
