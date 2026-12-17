"""Saving through the read-only SD card.

With Raspberry Pi OS's overlay file system on (raspi-config do_overlayfs), every change lands in RAM and is gone at the
next restart; the real files are underneath, mounted read-only at /media/root-ro. To keep a change (settings, an
update), individual files are written to the running system and to the same path under that lower layer, which is made
writable only for the moment of the write. Each file goes to a temporary name first and is then renamed, so a power cut
leaves the old file or the new one, never half of one. Program directories are swapped ONLY on the real filesystem;
with the overlay enabled a reboot activates the new directory.
"""
import contextlib, functools, logging, os, shutil, subprocess, threading, uuid

log = logging.getLogger("persist")
LOWER = "/media/root-ro"


def _mount_type(path, mountinfo="/proc/self/mountinfo"):
    """Read the actual mount table, independent of how the bootloader enabled overlayfs."""
    try:
        with open(mountinfo) as f:
            for line in f:
                before, sep, after = line.partition(" - ")
                fields, fs = before.split(), after.split()
                if sep and len(fields) >= 5 and fs and fields[4] == path:
                    return fs[0]
    except OSError:
        pass
    return None


def overlay_on(cmdline="/proc/cmdline", mountinfo="/proc/self/mountinfo"):
    root = _mount_type("/", mountinfo)
    if root is not None:
        return root in ("overlay", "overlayfs")
    # Compatibility fallback when proc mount information is unavailable.
    try:
        with open(cmdline) as f:
            return "boot=overlay" in f.read().split()
    except OSError:
        return False


def _sync_dir(d, strict=False):
    """Make a rename in folder d stick through a power cut (the folder entry itself)."""
    try:
        fd = os.open(d, os.O_RDONLY)
        try:
            os.fsync(fd)
        finally:
            os.close(fd)
    except OSError:
        if strict:
            raise


def _sync_tree(d):
    for root, _dirs, files in os.walk(d, topdown=False):
        for n in files:
            with open(os.path.join(root, n), "rb") as f:
                os.fsync(f.fileno())
        _sync_dir(root, strict=True)


_LOCK = threading.RLock()        # one save at a time: two at once could make the card read-only under each other


def _one_at_a_time(fn):
    @functools.wraps(fn)
    def wrapped(*a, **kw):
        with _LOCK:
            return fn(*a, **kw)
    return wrapped


class Persist:
    def __init__(self, lower=LOWER, active=None, remount=None):
        self.lower = lower
        self.active = overlay_on() if active is None else active
        self._remount = remount or self._remount_real          # tests swap this out

    @staticmethod
    def _remount_real(lower, rw):
        if _mount_type(lower) in (None, "overlay", "overlayfs"):
            raise IOError("SD protection is active but the real SD mount is missing or unsafe: " + lower)
        subprocess.run(["mount", "-o", "remount,%s" % ("rw" if rw else "ro"), lower], check=True, timeout=30)

    @contextlib.contextmanager
    def _rw(self):
        if not self.active:
            yield None
            return
        self._remount(self.lower, True)
        try:
            yield self.lower
        finally:
            os.sync()
            try:
                self._remount(self.lower, False)
            except Exception as e:
                log.error("couldn't make the SD card read-only again: %s", e)
                raise IOError("SD card read-only remount failed; safely reboot the Pi before driving") from e

    @staticmethod
    def _write(path, data, mode):
        os.makedirs(os.path.dirname(path) or ".", exist_ok=True)
        tmp = "%s.new-%d-%d" % (path, os.getpid(), threading.get_ident())   # never shared by two writers
        with open(tmp, "wb") as f:
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
        os.chmod(tmp, mode)
        os.replace(tmp, path)
        _sync_dir(os.path.dirname(path) or ".")

    @_one_at_a_time
    def write(self, path, data, mode=0o644):
        """Write a file so it survives restarts."""
        if isinstance(data, str):
            data = data.encode()
        self._write(path, data, mode)
        with self._rw() as lower:
            if lower:
                self._write(lower + path, data, mode)

    @_one_at_a_time
    def sync_dir(self, path):
        """Copy a whole folder as it is now onto the read-only card (Bluetooth's pairings in /var/lib/bluetooth)."""
        with self._rw() as lower:
            if lower and os.path.isdir(path):
                shutil.copytree(path, lower + path, dirs_exist_ok=True)

    @_one_at_a_time
    def remove(self, path):
        """Delete a file in both views (no error when it isn't there)."""
        for root in ("",):
            try:
                os.remove(root + path)
            except OSError:
                pass
        with self._rw() as lower:
            if lower:
                try:
                    os.remove(lower + path)
                except OSError:
                    pass

    def pending_update(self, marker):
        """Read the transaction ID at service startup (not at the end of the health check)."""
        try:
            with open((self.lower if self.active else "") + marker, "rb") as f:
                return f.read()
        except FileNotFoundError:
            return None

    @_one_at_a_time
    def confirm_update(self, marker, token):
        """Only acknowledge the update this process actually booted into."""
        if token is not None and self.pending_update(marker) == token:
            self.remove(marker)

    @_one_at_a_time
    def replace_dir(self, new_dir, path, keep_prev=True, marker=None):
        """Stage on the destination filesystem; never rename a merged OverlayFS directory.
        A protected system must reboot after success. The durable rollback marker belongs
        to this exact transaction, not to an older failed attempt."""
        with self._rw() as lower:
            root = lower or ""
            dst = root + path
            prev, stage = dst + ".prev", dst + ".stage"
            parent = os.path.dirname(dst) or "."
            mark = root + marker if marker else None
            shutil.rmtree(stage, ignore_errors=True)
            shutil.copytree(new_dir, stage)
            _sync_tree(stage)
            moved = False
            marked = False
            try:
                # Do not remove the old backup until the complete new copy is on disk.
                if os.path.exists(dst):
                    shutil.rmtree(prev, ignore_errors=True)
                    if keep_prev:
                        os.rename(dst, prev)
                        moved = True
                        _sync_dir(parent)
                    else:
                        shutil.rmtree(dst)
                # A power cut before this point is covered by the guard's missing-directory check.
                if mark:
                    self._write(mark, (uuid.uuid4().hex + "\n").encode(), 0o644)
                    marked = True
                os.rename(stage, dst)
                _sync_dir(parent)
            except OSError:
                if moved and not os.path.exists(dst):
                    os.rename(prev, dst)
                    _sync_dir(parent)
                if marked:
                    os.unlink(mark)
                    _sync_dir(parent)
                raise

    @_one_at_a_time
    def restore_prev(self, path):
        """Restore on the real filesystem only; protected systems must reboot."""
        with self._rw() as lower:
            dst = (lower or "") + path
            prev, bad = dst + ".prev", dst + ".bad"
            if not os.path.isdir(prev):
                return False
            shutil.rmtree(bad, ignore_errors=True)
            if os.path.exists(dst):
                os.rename(dst, bad)
            try:
                os.rename(prev, dst)
            except OSError:
                if os.path.isdir(bad) and not os.path.exists(dst):
                    os.rename(bad, dst)
                raise
            _sync_dir(os.path.dirname(dst) or ".")
            return True
