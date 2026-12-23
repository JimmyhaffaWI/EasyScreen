"""The USB flash drive: where the event log, the offline map and the places live (the SD card stays read-only).

Any USB stick works (FAT32, exFAT or ext4). The Pi uses the first USB disk partition it finds, mounts it at MOUNT if
nothing else has (FAT: with "flush", so writes reach the stick quickly when the car cuts power), and keeps its files in
easyscreen/ on it. Without a stick there is NO drive log: the Map, Learn and the Police here / Not police marks need it
(the phone page says so). The RAM folder (FALLBACK) only holds small working files, never the log."""
import logging, os, re, subprocess, threading, types

log = logging.getLogger("storage")
MOUNT = "/mnt/easyscreen-usb"
BACKUP_MOUNT = "/mnt/easyscreen-backups"
BACKUP_COPY_MOUNT = "/mnt/easyscreen-backups-copy"
ORIGINAL_MOUNT = "/mnt/easyscreen-original"
FALLBACK = "/run/easyscreen-pi"
PROBE_MOUNT = "/run/easyscreen-probe"         # read-only look at a drive before it may be erased (usb_setup)
BACKUP_DIR = "easyscreen-backups"             # on a backup drive: it is never adopted as the data drive


def _reserved_backup_mount(path):
    return bool(path and any(path == reserved or path.startswith(reserved + "/")
                             for reserved in (BACKUP_MOUNT, BACKUP_COPY_MOUNT, ORIGINAL_MOUNT, PROBE_MOUNT)))


def _partitions(proc="/proc/partitions"):
    try:
        names = [l.split()[-1] for l in open(proc).read().splitlines()[2:] if l.strip()]
    except OSError:
        return []
    parts = [n for n in names if re.fullmatch(r"sd[a-z]\d+", n)]
    disks = [n for n in names if re.fullmatch(r"sd[a-z]", n) and not any(p.startswith(n) for p in parts)]
    return ["/dev/" + n for n in parts + disks]               # a stick with no partition table: the whole disk


def _mounted(dev, mounts="/proc/mounts"):
    try:
        for l in open(mounts):
            f = l.split()
            if f[0] == dev:
                return f[1].replace("\\040", " ")
    except OSError:
        pass
    return None


def _identity(dev):
    """Filesystem UUID from udev, independent of the assigned device name."""
    try:
        for name in os.listdir("/dev/disk/by-uuid"):
            if os.path.realpath(os.path.join("/dev/disk/by-uuid", name)) == os.path.realpath(dev):
                return name
    except OSError:
        pass
    return None


def _command(cmd):
    """A command's result. One that hangs (a dying USB stick) or can't start counts as failed."""
    try:
        return subprocess.run(cmd, capture_output=True, text=True, timeout=60)
    except (OSError, subprocess.SubprocessError) as e:
        return types.SimpleNamespace(returncode=1, stdout="", stderr=str(e))


class Storage:
    def __init__(self, run=None, partitions=_partitions, mounted=_mounted, mount_dir=MOUNT, fallback=FALLBACK, identity=_identity, secure=None):
        self.run = run or _command
        self.partitions, self.mounted, self.mount_dir, self.fallback = partitions, mounted, mount_dir, fallback
        self.lock = threading.RLock()
        self.identity = identity
        self.volume_id = None
        self.dev = None
        self.root = None                     # .../easyscreen on the stick, or None
        self.secure = secure
        self.closing = False
        self.last_usb = False

    def find(self):
        """(Re)find the stick. Returns the folder to use (on the stick, or the RAM fallback)."""
        with self.lock:
            return self._find()

    def _find(self):
        if self.closing:
            return self.fallback
        if self.secure is not None:
            try:
                enrolled = self.secure.refresh_enrollment()
                if enrolled is not None:
                    self.root, self.dev, self.volume_id = self.secure.ensure_mounted(self.mount_dir, enrolled)
                    return self.root
            except (OSError, RuntimeError, ValueError):
                # Never search other USB drives after enrollment or on a
                # pending/invalid key record. Nothing is written to a new disk.
                self.dev = self.root = None
                os.makedirs(self.fallback, exist_ok=True)
                return self.fallback
        current_mount = self.mounted(self.dev) if self.dev else None
        if (self.root and os.path.isdir(self.root) and self.dev and self.dev in self.partitions() and
                current_mount and not _reserved_backup_mount(current_mount) and self._same_volume(self.dev)):
            return self.root
        previous = self.dev
        if previous and previous not in self.partitions() and self.mounted(previous) == self.mount_dir:
            r = self.run(['umount', self.mount_dir])
            if r.returncode:
                log.warning('Stale USB mount could not be unmounted; deferring recovery')
                os.makedirs(self.fallback, exist_ok=True)
                return self.fallback
        self.dev = self.root = None
        for dev in self.partitions():
            if not self._same_volume(dev):
                continue
            mp = self.mounted(dev)
            if _reserved_backup_mount(mp):
                continue  # dedicated backup media must never become the active data drive
            ours = not mp
            if not mp:
                os.makedirs(self.mount_dir, exist_ok=True)
                r = self.run(["mount", "-o", "noatime,flush", dev, self.mount_dir])
                if r.returncode:
                    r = self.run(["mount", "-o", "noatime", dev, self.mount_dir])
                if r.returncode:
                    log.warning("USB drive %s couldn't be mounted: %s", dev, (r.stderr or "").strip()[-120:])
                    continue
                mp = self.mount_dir
            if os.path.isdir(os.path.join(mp, BACKUP_DIR)):
                log.warning("USB drive %s holds backups: not used for the drive log", dev)
                if ours:                                  # leave it unused, so "Mount backup drive" can take it
                    self.run(["umount", mp])
                continue
            d = os.path.join(mp, "easyscreen")
            try:
                os.makedirs(d, exist_ok=True)
                t = os.path.join(d, ".w")
                with open(t, "w") as probe:
                    probe.write("1")
                os.remove(t)
            except OSError as e:
                log.warning("USB drive %s isn't writable: %s", dev, e)
                continue
            self.dev, self.root = dev, d
            self.volume_id = self.identity(dev)
            log.info("USB drive %s: saving to %s", dev, d)
            return d
        os.makedirs(self.fallback, exist_ok=True)
        return self.fallback

    def _same_volume(self, dev):
        return self.volume_id is None or self.identity(dev) == self.volume_id

    def usb(self):
        """Is the drive in use and fine? While a mount is under way in another thread: the last answer, so a slow
        stick never holds up the caller (the live alerts)."""
        if not self.lock.acquire(timeout=0.05):
            return self.last_usb and not self.closing
        try:
            self.last_usb = self._usb()
            return self.last_usb
        finally:
            self.lock.release()

    def _usb(self):
        if self.closing:
            return False
        if self.secure is not None and self.secure.mode:
            return bool(self.root and self.secure.healthy(self.mount_dir))
        current_mount = self.mounted(self.dev) if self.dev else None
        return bool(self.root and self.dev and self.dev in self.partitions() and current_mount and
                    not _reserved_backup_mount(current_mount) and os.path.isdir(self.root) and self._same_volume(self.dev))

    def encryption_status(self):
        if self.secure is None:
            return "not_enrolled"
        if self.secure.status == "unlocked" and not self.usb():
            return "locked_or_unavailable"
        return self.secure.status

    def shutdown(self):
        """After database close, release only the enrolled encrypted mount."""
        with self.lock:
            self.closing = True
            if self.secure is not None and self.secure.mounted is not None:
                self.secure.release(self.mount_dir)
            self.root = self.dev = None

    def free_mb(self):
        try:
            st = os.statvfs(self.root or self.fallback)
            return st.f_bavail * st.f_frsize // (1 << 20)
        except OSError:
            return 0

