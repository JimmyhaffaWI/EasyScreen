"""Manual updates from GitHub (the phone page's Update tab). Only the check runs by itself (autoupdate.py); installing needs a tap.

Check: resolve the branch to a commit, then list that commit's files and git hashes; the Pi compares
  - its program (pi/easyscreen_pi/*.py): the VERSION in the branch's __init__.py against its own
  - the channel file for its state (pi/freqs/<ST>.json.gz, index.json): the git hash against the file it has
  - each Spotter's firmware (spotter/dist/spotter_<chip>-full-0x0.bin: esp32, and esp32c5 for the 5 GHz one):
    SPOTTER_FW in src/spotter/spotter_main.cpp against what that Spotter said in its hello
Install: each file is downloaded from raw.githubusercontent.com and checked against its git hash, then saved through the
read-only SD card (persist.py). The program folder is swapped whole and the old one kept (easyscreen_pi.prev); if the
new one keeps failing to start, guard.sh puts the old one back. The Spotter is flashed over its USB cable with esptool
(the whole chip is erased first, like the installer page does).
"""
import hashlib, json, logging, os, re, shutil, subprocess, sys, tempfile, urllib.request, urllib.parse

from . import VERSION

log = logging.getLogger("update")
APP_DIR = "/opt/easyscreen-pi"
SPOTTER_BIN = "spotter/dist/spotter_esp32-full-0x0.bin"
SPOTTER5_BIN = "spotter/dist/spotter_esp32c5-full-0x0.bin"     # the 5 GHz one: another chip, its own image
SPOTTERS = {"esp32": SPOTTER_BIN, "esp32c5": SPOTTER5_BIN}
SPOTTER_SRC = "src/spotter/spotter_main.cpp"
COMMUNITY = "pi/community/learned.json"   # police gear learned by many boxes (tools/merge_learned.py), with the channels
EXTRA = {"pi/guard.sh": (APP_DIR + "/guard.sh", 0o755)}


def git_sha(data):
    return hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest()


def _vtuple(v):
    return tuple(int(x) for x in re.findall(r"\d+", v or "")[:3]) or (0,)


class Updater:
    def __init__(self, cfg, persist, app_dir=APP_DIR, api="https://api.github.com", raw="https://raw.githubusercontent.com",
                 fetch=None):
        self.cfg, self.persist, self.app_dir = cfg, persist, app_dir
        self.api, self.raw = api.rstrip("/"), raw.rstrip("/")
        self.fetch = fetch or self._fetch
        self.last = None                    # the last check's result

    @staticmethod
    def _fetch(url, timeout=60):
        req = urllib.request.Request(url, headers={"User-Agent": "easyscreen-pi/" + VERSION, "Accept": "*/*"})
        with urllib.request.urlopen(req, timeout=timeout) as r:
            return r.read()

    def _revision(self):
        ref = urllib.parse.quote(self.cfg.branch, safe="")
        c = json.loads(self.fetch("%s/repos/%s/commits/%s" % (self.api, self.cfg.repo, ref)))
        revision = c.get("sha", "")
        if not re.fullmatch(r"[0-9a-f]{40}", revision):
            raise IOError("GitHub did not return a valid commit SHA")
        return revision

    def _raw(self, path, revision):
        return self.fetch("%s/%s/%s/%s" % (self.raw, self.cfg.repo, revision, path))

    def _tree(self, revision):
        t = json.loads(self.fetch("%s/repos/%s/git/trees/%s?recursive=1" % (self.api, self.cfg.repo, revision)))
        if t.get("truncated"):
            raise IOError("GitHub returned an incomplete file list")
        return {e["path"]: e["sha"] for e in t.get("tree", []) if e.get("type") == "blob"}

    @staticmethod
    def _local_sha(path):
        try:
            with open(path, "rb") as f:
                return git_sha(f.read())
        except OSError:
            return None

    def check(self, spotter_fw="", spotter5_fw=None):
        self.last = None
        revision = self._revision()
        tree = self._tree(revision)
        out = {"branch": self.cfg.branch, "_revision": revision}
        new_v = "?"
        m = re.search(rb'VERSION\s*=\s*"([^"]+)"', self._get("pi/easyscreen_pi/__init__.py", tree, revision))
        if m:
            new_v = m.group(1).decode()
        files = sorted(p for p in tree if p.startswith("pi/easyscreen_pi/") and p.endswith(".py"))
        changed = [p for p in files if self._local_sha(os.path.join(self.app_dir, "easyscreen_pi", os.path.basename(p))) != tree[p]]
        out["pi"] = {"have": VERSION, "new": new_v, "files": len(changed), "update": bool(changed)}
        st = self.cfg.area_state
        # Existing locally built states and selected setup states must survive a GitHub refresh.
        selected = {st} if st else set()
        try:
            from .freqs import STATES
            with open(os.path.join(os.path.dirname(self.cfg.state_path), "setup.json")) as f:
                selected.update(x for x in json.load(f).get("channels", []) if x in STATES)
        except (OSError, ValueError, TypeError):
            pass
        if os.path.isdir(self.cfg.freqs_dir):
            selected.update(n[:-8] for n in os.listdir(self.cfg.freqs_dir) if n.endswith(".json.gz"))
        ch = []
        for p in ["pi/freqs/%s.json.gz" % state for state in sorted(selected)] + [COMMUNITY]:
            if p in tree and self._local_sha(os.path.join(self.cfg.freqs_dir, os.path.basename(p))) != tree[p]:
                ch.append(p)
        index = "pi/freqs/index.json"
        if index in tree and (any(p.endswith(".json.gz") for p in ch) or
                              (selected and not os.path.exists(os.path.join(self.cfg.freqs_dir, "index.json")))):
            ch.append(index)
        out["channels"] = {"state": st, "update": bool(ch), "files": ch,
                           "available": bool(st and "pi/freqs/%s.json.gz" % st in tree)}
        sp_new = "?"
        m = re.search(rb'#define SPOTTER_FW "([^"]+)"', self._get(SPOTTER_SRC, tree, revision))
        if m:
            sp_new = m.group(1).decode()
        def spotter(have, image):
            return {"have": have or "?", "new": sp_new,
                    "update": bool(have) and image in tree and _vtuple(sp_new) > _vtuple(have)}
        out["spotter"] = spotter(spotter_fw, SPOTTER_BIN)
        if spotter5_fw is not None:         # only when there is a 5 GHz Spotter
            out["spotter5"] = spotter(spotter5_fw, SPOTTER5_BIN)
        out["_tree"] = {p: tree[p] for p in files + ch + [p for p in SPOTTERS.values() if p in tree] +
                        [p for p in EXTRA if p in tree]}
        self.last = out
        return {k: v for k, v in out.items() if not k.startswith("_")}

    def _get(self, path, tree, revision):
        if path not in tree:
            raise IOError("%s missing from update revision" % path)
        data = self._raw(path, revision)
        if git_sha(data) != tree[path]:
            raise IOError("%s didn't download correctly (hash mismatch)" % path)
        return data

    def storage_dependency_notice(self):
        from .hardware_test import missing_tools
        missing = missing_tools()
        if not missing:
            return ""
        names = ", ".join(missing)
        if self.persist.active:
            return ("Storage test dependencies missing: " + names +
                    ". SD overlay is active; install persistently with protection disabled, then re-enable it.")
        # Only install on the actual writable EXT4 root; an overlay, RAM root,
        # inaccessible mount inventory or non-root process must never install.
        from .storage_diagnostics import system_mounts
        try:
            roots = [row for row in system_mounts() if row["target"] == "/"]
            persistent = (len(roots) == 1 and roots[0]["filesystem"] == "ext4"
                          and "rw" in roots[0]["mount_options"].split(",")
                          and os.geteuid() == 0)
        except (OSError, ValueError, RuntimeError):
            persistent = False
        if persistent:
            env = {"PATH": "/usr/sbin:/usr/bin:/sbin:/bin", "LC_ALL": "C",
                   "DEBIAN_FRONTEND": "noninteractive"}
            try:
                for command in (["/usr/bin/apt-get", "update"],
                                ["/usr/bin/apt-get", "install", "-y", "age", "cryptsetup",
                                 "e2fsprogs", "util-linux", "udev"]):
                    subprocess.run(command, env=env, stdin=subprocess.DEVNULL, capture_output=True,
                                   timeout=300, check=True)
                if not missing_tools():
                    return "Storage test dependencies installed persistently."
            except (OSError, subprocess.SubprocessError):
                log.warning("Persistent storage dependency installation failed; manual setup required")
        return ("Storage test dependencies missing: " + names +
                ". Install the packages listed in the Backups tab before testing.")

    def install_pi(self):
        """The program and its guard script. Returns how many files changed (0: already current)."""
        if self.last is None:
            self.check()
        snapshot = self.last
        tree, revision = snapshot["_tree"], snapshot["_revision"]
        files = [p for p in tree if p.startswith("pi/easyscreen_pi/")]
        if not files:
            raise IOError("no program files found on branch %s" % self.cfg.branch)
        stage = tempfile.mkdtemp(prefix="es-update-")
        try:
            pkg = os.path.join(stage, "easyscreen_pi")
            os.makedirs(pkg)
            for p in files:
                with open(os.path.join(pkg, os.path.basename(p)), "wb") as f:
                    f.write(self._get(p, tree, revision))
            # The program must at least load before it replaces the running one.
            r = subprocess.run([sys.executable, "-c", "import easyscreen_pi.__main__"], cwd=stage, capture_output=True,
                               text=True, timeout=60)
            if r.returncode:
                raise IOError("the new version doesn't load: " + (r.stderr.strip().splitlines() or ["?"])[-1])
            for p, (dst, mode) in EXTRA.items():
                if p in tree:
                    self.persist.write(dst, self._get(p, tree, revision), mode)
            # The backup and durable transaction marker are created together on the real filesystem.
            self.persist.replace_dir(pkg, os.path.join(self.app_dir, "easyscreen_pi"),
                                     marker=os.path.join(self.app_dir, ".updated"))
        finally:
            shutil.rmtree(stage, ignore_errors=True)
        log.info("program updated from %s (%d files)", self.cfg.branch, len(files))
        return len(files)

    def install_channels(self):
        if self.last is None:
            self.check()
        snapshot = self.last
        tree, revision = snapshot["_tree"], snapshot["_revision"]
        n = 0
        for p in [p for p in tree if p.startswith("pi/freqs/") or p == COMMUNITY]:
            dst = os.path.join(self.cfg.freqs_dir, os.path.basename(p))
            data = self._get(p, tree, revision)
            if p == "pi/freqs/index.json" and os.path.exists(dst):
                new = json.loads(data)
                try:
                    with open(dst) as f:
                        old = json.load(f)
                except (OSError, ValueError):
                    old = None                          # damaged: take the new one
                if isinstance(old, dict) and isinstance(old.get("states"), dict) and isinstance(new.get("states"), dict):
                    # Update bounds only for channel files received this time. Keep other local state bounds.
                    updated = {os.path.basename(q)[:-8] for q in tree if q.startswith("pi/freqs/") and q.endswith(".json.gz")}
                    old["states"].update({k: v for k, v in new["states"].items() if k in updated})
                    old["built"] = new.get("built", old.get("built", ""))
                    data = json.dumps(old, separators=(",", ":")).encode()
            self.persist.write(dst, data)
            n += 1
        log.info("channel files updated (%d)", n)
        return n

    def spotter_image(self, chip="esp32"):
        if self.last is None:
            self.check()
        snapshot = self.last
        tree, revision = snapshot["_tree"], snapshot["_revision"]
        image = SPOTTERS[chip]
        if image not in tree:
            raise IOError("no %s Spotter firmware on branch %s" % (chip, self.cfg.branch))
        data = self._get(image, tree, revision)
        fd, path = tempfile.mkstemp(suffix=".bin", prefix="spotter-")
        with os.fdopen(fd, "wb") as f:
            f.write(data)
        return path


def flash_spotter(port, image, log_line=lambda s: None, chip="esp32"):
    """Erase the chip and write the image at 0x0 (esptool, installed in the Pi's venv). esptool refuses, before erasing,
    a board whose chip isn't `chip`."""
    # The C5 stays at the ROM's 115200: after switching to 460800 esptool can lose its packets ("Invalid head of packet").
    baud = "115200" if chip == "esp32c5" else "460800"
    cmd = [sys.executable, "-m", "esptool", "--chip", chip, "--port", port, "--baud", baud,
           "write_flash", "--erase-all", "0x0", image]
    p = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    tail = []
    for line in p.stdout:
        line = line.strip()
        if line:
            tail = (tail + [line])[-8:]
            log_line(line)
    if p.wait():
        raise IOError("esptool failed: " + (" | ".join(tail) or "?"))   # the last lines show which step failed
