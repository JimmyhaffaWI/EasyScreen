"""A copy of this SD card's settings on the USB drive, so a new card can get them back.

Saved by the running service whenever something changes. Wi-Fi passwords are
included only when the drive is encrypted. The web password, the update branch
and the display pairing stay with the card: the installer and pairing set them.
"""
import configparser
import json
import os
import subprocess

from .web import ini_set

NAME = "settings-backup.json"
PREVIOUS = "settings-backup.previous.json"
_SKIP = {("web", "password"), ("update", "branch")}
_MAX = 256 * 1024


def _text(path):
    try:
        with open(path, encoding="utf-8") as stream:
            return stream.read(_MAX)
    except (OSError, UnicodeError):
        return ""


def _card():
    return _text("/etc/machine-id").strip()


def _parse(text):
    cp = configparser.ConfigParser(interpolation=None)
    try:
        cp.read_string(text)
    except configparser.Error:
        return {}
    return {s: {k: v for k, v in cp.items(s) if (s, k) not in _SKIP} for s in cp.sections()}


def _wifi(run):
    """Saved Wi-Fi networks as [{ssid, password}]. None when they cannot be read."""
    def ask(args):
        result = run(["nmcli", "-s", "-g"] + args, capture_output=True, text=True, timeout=15)
        if result.returncode:
            raise OSError("nmcli failed")
        return result.stdout.strip("\n").replace("\\:", ":").replace("\\\\", "\\")
    try:
        found = []
        for line in ask(["TYPE,UUID", "connection", "show"]).splitlines():
            kind, _, ident = line.partition(":")
            if "wireless" not in kind:
                continue
            ssid = ask(["802-11-wireless.ssid", "connection", "show", ident])
            password = ask(["802-11-wireless-security.psk", "connection", "show", ident])
            if ssid:
                found.append({"ssid": ssid, "password": password})
        return sorted(found, key=lambda n: n["ssid"])
    except (OSError, subprocess.SubprocessError):
        return None


def _rides(cfg):
    folder = cfg.data_dir()
    return os.path.join(folder, "rides.json") if folder else None


def collect(cfg, conf_path, root, *, encrypted, run=subprocess.run):
    state = cfg.load_state()
    state.pop("display", None)                    # a pairing cannot be copied: pair again
    rides = _rides(cfg)
    data = {"version": 1, "card": _card(), "conf": _parse(_text(conf_path)), "state": state,
            "rides": _text(rides) if rides else "",
            "maps": sorted(n[:-8] for n in os.listdir(root) if n.endswith(".pmtiles"))}
    if encrypted:
        networks = _wifi(run)
        if networks is not None:
            data["wifi"] = networks
    return data


def load(root):
    try:
        with open(os.path.join(root, NAME), encoding="utf-8") as stream:
            data = json.loads(stream.read(_MAX))
        return data if isinstance(data, dict) and data.get("version") == 1 else None
    except (OSError, ValueError):
        return None


def _replace(path, data):
    with open(path + ".new", "w", encoding="utf-8") as stream:
        json.dump(data, stream, sort_keys=True)
        stream.flush()
        os.fsync(stream.fileno())
    os.replace(path + ".new", path)


def save(cfg, conf_path, root, *, encrypted, run=subprocess.run):
    """Write only on change. A copy made by another card is kept aside first."""
    old = load(root)
    new = collect(cfg, conf_path, root, encrypted=encrypted, run=run)
    if not new["conf"]:
        return False                              # never replace a good copy with an unreadable config
    if encrypted and "wifi" not in new and old and "wifi" in old:
        new["wifi"] = old["wifi"]
    if old == new:
        return False
    if old and old.get("card") != new["card"]:
        _replace(os.path.join(root, PREVIOUS), old)
    _replace(os.path.join(root, NAME), new)
    return True


def restore(cfg, conf_path, root, persist, *, run=subprocess.run):
    """Apply the copy to this card. Returns what was restored; None if there is no copy."""
    data = load(root)
    if data is None:
        return None
    done = []
    text = _text(conf_path)
    for section, values in (data.get("conf") or {}).items():
        for key, value in values.items():
            if (section, key) not in _SKIP and "\n" not in value and "\r" not in value:
                text = ini_set(text, section, key, value)
    persist.write(conf_path, text)
    done.append("settings")
    state = dict(data.get("state") or {})
    state.pop("display", None)
    if state:
        cfg.save_state(dict(cfg.load_state(), **state))
    if data.get("rides") and _rides(cfg):
        persist.write(_rides(cfg), data["rides"])
        done.append("ride-along list")
    have = {n["ssid"] for n in (_wifi(run) or [])}
    added = 0
    for network in data.get("wifi") or []:
        ssid, password = network.get("ssid", ""), network.get("password", "")
        if not ssid or ssid in have:
            continue
        command = ["nmcli", "connection", "add", "type", "wifi", "con-name", ssid, "ifname", "wlan0",
                   "ssid", ssid, "connection.autoconnect", "yes"]
        if password:
            command += ["wifi-sec.key-mgmt", "wpa-psk", "wifi-sec.psk", password]
        if run(command, capture_output=True, text=True, timeout=30).returncode == 0:
            added += 1
    if added:
        _keep_networks(persist)
        done.append("%d Wi-Fi network(s)" % added)
    return done


def _keep_networks(persist, folder="/etc/NetworkManager/system-connections"):
    """NetworkManager writes to the RAM layer when the card is protected: keep the files."""
    for name in os.listdir(folder) if os.path.isdir(folder) else []:
        path = os.path.join(folder, name)
        try:
            with open(path, "rb") as stream:
                persist.write(path, stream.read(), 0o600)
        except OSError:
            continue
