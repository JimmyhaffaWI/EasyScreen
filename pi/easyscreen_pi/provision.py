"""Persistent setup selections and independent data preparation stages.

Maps and the FCC source archive stay on USB. Only small stage records and completed
frequency files are persisted through the overlay. Completed stages are verified
against the actual files on retry; no automatic download or firmware flash.
"""
import functools
import json
import os
import tempfile
import time
import urllib.request

from . import freqs, maps

FCC_URL = "https://data.fcc.gov/download/pub/uls/complete/l_LMpriv.zip"


def states(values):
    if not isinstance(values, list) or any(not isinstance(s, str) or s not in maps.STATE_NAMES for s in values):
        raise ValueError("Choose valid states")
    return list(dict.fromkeys(values))


def valid_freq(path, state):
    try:
        stamp = os.stat(os.path.join(path, state + ".json.gz"))
    except OSError:
        return False
    if not _valid_freq(path, state, stamp.st_mtime_ns, stamp.st_size):
        return False
    try:
        with open(os.path.join(path, "index.json")) as f:
            bounds = json.load(f)["states"][state]
        return isinstance(bounds, list) and len(bounds) == 4 and all(isinstance(x, (int, float)) for x in bounds)
    except (OSError, ValueError, KeyError, TypeError):
        return False


@functools.lru_cache(maxsize=128)
def _valid_freq(path, state, mtime, size):
    try:
        data = freqs.load(path, state)
    except EOFError:
        return False
    return bool(isinstance(data, dict) and data.get("state") == state and
                isinstance(data.get("names"), list) and isinstance(data.get("rows"), list) and data["rows"])


def valid_places(path):
    try:
        with open(path) as f:
            data = json.load(f)
        return isinstance(data.get("places"), list) and bool(data.get("date"))
    except (OSError, ValueError, AttributeError):
        return False


def atomic_json(path, data):
    tmp = path + ".part"
    with open(tmp, "w") as f:
        json.dump(data, f)
        f.flush()
        os.fsync(f.fileno())
    os.replace(tmp, path)


class Setup:
    def __init__(self, cfg, persist):
        self.path = os.path.join(os.path.dirname(cfg.state_path), "setup.json")
        self.cfg, self.persist = cfg, persist
        try:
            with open(self.path) as f:
                self.data = json.load(f)
            if not isinstance(self.data, dict):
                raise ValueError("not an object")
        except (OSError, ValueError):
            home = [cfg.area_state] if cfg.area_state in maps.STATE_NAMES else []
            self.data = {"maps": home, "channels": home, "tasks": {}, "complete": False, "protect": cfg.auto_protect}
        self.data.setdefault("tasks", {})
        if not self.data.get("selections_saved"):
            home = [cfg.area_state] if cfg.area_state in maps.STATE_NAMES else []
            self.data.update(maps=home, channels=home)
        # An interrupted task can be retried without repeating any completed state.
        for task in self.data["tasks"].values():
            if task.get("status") == "running":
                task.update(status="pending", error="Interrupted. Resume to retry this stage.")

    def save(self):
        self.persist.write(self.path, json.dumps(self.data), 0o600)

    def select(self, maps_states, channels_states):
        self.data.update(maps=states(maps_states), channels=states(channels_states), complete=False, selections_saved=True)
        self.save()

    def task(self, key, status, error=""):
        self.data["tasks"][key] = {"status": status, "error": error, "at": int(time.time())}
        self.save()

    def inventory(self, root):
        out = []
        for st in maps.STATE_NAMES:
            mp = os.path.join(root, st + ".pmtiles") if root else ""
            pp = os.path.join(root, "places-" + st + ".json") if root else ""
            has_map = bool(mp and maps.valid_map(mp))
            has_places = bool(pp and valid_places(pp))
            has_freq = valid_freq(self.cfg.freqs_dir, st) if os.path.exists(os.path.join(self.cfg.freqs_dir, st + ".json.gz")) else False
            if st in self.data["maps"] or st in self.data["channels"] or has_map or has_places or has_freq:
                out.append({"state": st, "name": maps.STATE_NAMES[st], "map": has_map,
                            "map_mb": round(os.path.getsize(mp) / (1 << 20), 1) if has_map else 0,
                            "places": has_places, "channels": has_freq})
        return out

    def missing(self, root, inventory=None):
        inv = {r["state"]: r for r in (self.inventory(root) if inventory is None else inventory)}
        return (["map:" + st for st in self.data["maps"] if not inv[st]["map"]] +
                ["places:" + st for st in self.data["maps"] if not inv[st]["places"]] +
                ["channels:" + st for st in self.data["channels"] if not inv[st]["channels"]])


def download_channels(cfg, persist, selected, work_dir, say=print):
    """Download the FCC archive once for the entire batch; merge its index with existing states."""
    selected = states(selected)
    if not selected:
        return []
    with tempfile.TemporaryDirectory(prefix="fcc-", dir=work_dir) as tmp:
        archive = os.path.join(tmp, "licenses.zip")
        say("Downloading the FCC source archive once for " + ", ".join(selected))
        # Do not put a several-hundred-MB archive in the Pi's RAM-backed overlay /tmp.
        with urllib.request.urlopen(FCC_URL, timeout=60) as r, open(archive, "wb") as f:
            total = int(r.headers.get("Content-Length") or 0)
            count, last = 0, 0
            while True:
                chunk = r.read(1 << 20)
                if not chunk:
                    break
                f.write(chunk)
                count += len(chunk)
                if count - last >= 20 << 20:
                    say("FCC archive: %d MB%s" % (count >> 20, (" / %d MB" % (total >> 20)) if total else ""))
                    last = count
            if total and count != total:
                raise IOError("FCC source download was incomplete")
        out = os.path.join(tmp, "built")
        freqs.build(archive, out, set(selected), log=say)
        built = [st for st in selected if valid_freq(out, st)]
        index_path = os.path.join(cfg.freqs_dir, "index.json")
        try:
            with open(index_path) as f:
                index = json.load(f)
        except (OSError, ValueError):
            index = {"states": {}}
        with open(os.path.join(out, "index.json")) as f:
            new_index = json.load(f)
        for st in built:
            with open(os.path.join(out, st + ".json.gz"), "rb") as f:
                persist.write(os.path.join(cfg.freqs_dir, st + ".json.gz"), f.read())
        index.setdefault("states", {}).update({st: new_index["states"][st] for st in built})
        index["built"] = new_index["built"]
        persist.write(index_path, json.dumps(index))
        return built
