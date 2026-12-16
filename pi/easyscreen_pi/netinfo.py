"""The Pi's Wi-Fi network and address (shown on the phone page and on the display's Diagnostics)."""
import subprocess


def _run(cmd):
    try:
        return subprocess.run(cmd, capture_output=True, text=True, timeout=5).stdout
    except (OSError, subprocess.SubprocessError):
        return ""


def current():
    """{"ssid": ..., "ip": ...} (empty strings when not connected)."""
    ip = (_run(["hostname", "-I"]).split() or [""])[0]
    ssid = ""
    for line in _run(["nmcli", "-t", "-f", "ACTIVE,SSID", "dev", "wifi"]).splitlines():
        if line.startswith("yes:"):
            ssid = line[4:].replace("\\:", ":")
            break
    if not ssid:
        ssid = _run(["iwgetid", "-r"]).strip()
    return {"ssid": ssid, "ip": ip}
