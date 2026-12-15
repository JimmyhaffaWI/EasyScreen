"""Saving through the read-only SD card.

With Raspberry Pi OS's overlay file system on (raspi-config do_overlayfs), every change lands in RAM and is gone at the
next restart; the real files are underneath, mounted read-only at /media/root-ro. To keep a change (settings, an
update), it's written to the running system as usual *and* to the same path under that lower layer, which is made
writable only for the moment of the write. Each file goes to a temporary name first and is then renamed, so a power cut
leaves the old file or the new one, never half of one.
"""
import contextlib, logging, os, shutil, subprocess

log = logging.getLogger("persist")
LOWER = "/media/root-ro"


def overlay_on(cmdline="/proc/cmdline"):
    try:
        return "boot=overlay" in open(cmdline).read()
    except OSError:
        return False


class Persist:
    def __init__(self, lower=LOWER, active=None, remount=None):
        self.lower = lower
        self.active = overlay_on() if active is None else active
        self._remount = remount or self._remount_real          # tests swap this out

    @staticmethod
    def _remount_real(lower, rw):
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
            except Exception as e:                              # it's ro again at the next restart anyway
                log.warning("couldn't make the SD card read-only again: %s", e)

    @staticmethod
    def _write(path, data, mode):
        os.makedirs(os.path.dirname(path) or ".", exist_ok=True)
        tmp = path + ".new"
        with open(tmp, "wb") as f:
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
        os.chmod(tmp, mode)
        os.replace(tmp, path)

    def write(self, path, data, mode=0o644):
        """Write a file so it survives restarts."""
        if isinstance(data, str):
            data = data.encode()
        self._write(path, data, mode)
        with self._rw() as lower:
            if lower:
                self._write(lower + path, data, mode)

    def sync_dir(self, path):
        """Copy a whole folder as it is now onto the read-only card (Bluetooth's pairings in /var/lib/bluetooth)."""
        with self._rw() as lower:
            if lower and os.path.isdir(path):
                shutil.copytree(path, lower + path, dirs_exist_ok=True)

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

    def replace_dir(self, new_dir, path, keep_prev=True):
        """Put the folder new_dir at path (and keep the old one as path + '.prev'), in both views."""
        def swap(root):
            dst = root + path
            prev = dst + ".prev"
            stage = dst + ".stage"
            shutil.rmtree(stage, ignore_errors=True)
            shutil.copytree(new_dir, stage)
            if os.path.exists(dst):
                shutil.rmtree(prev, ignore_errors=True)
                if keep_prev:
                    os.rename(dst, prev)
                else:
                    shutil.rmtree(dst)
            os.rename(stage, dst)
        swap("")
        with self._rw() as lower:
            if lower:
                swap(lower)

    def restore_prev(self, path):
        """Put path + '.prev' back (a failed update)."""
        def back(root):
            dst, prev = root + path, root + path + ".prev"
            if not os.path.isdir(prev):
                return False
            bad = dst + ".bad"
            shutil.rmtree(bad, ignore_errors=True)
            if os.path.exists(dst):
                os.rename(dst, bad)
            os.rename(prev, dst)
            return True
        ok = back("")
        with self._rw() as lower:
            if lower:
                back(lower)
        return ok
