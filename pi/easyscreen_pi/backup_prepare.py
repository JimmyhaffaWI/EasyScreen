"""Backup preparation only; no formatting, mounting or export endpoint.

SQLite online backup includes committed WAL transactions without copying
live WAL/SHM files. The caller must provide a private, encrypted staging
directory on a verified independent volume before invoking this primitive.
"""
import os
import sqlite3
import stat
import time
from pathlib import Path


class BackupPreparationError(RuntimeError):
    pass


def snapshot_database(source, destination, *, timeout=120):
    """Create a consistent SQLite snapshot; never overwrite an existing file.

    The destination must be inside a caller-controlled private directory.
    This function does not verify encryption or volume independence; it
    must not be exposed directly to web requests.
    """
    source = Path(source)
    destination = Path(destination)
    if timeout <= 0:
        raise ValueError("Positive backup timeout required")
    created = False
    src = dst = None
    try:
        if not stat.S_ISREG(source.lstat().st_mode):
            raise BackupPreparationError("Source database is not a regular file")
        if source.resolve() == destination.resolve():
            raise BackupPreparationError("Source and destination must differ")
        parent = destination.parent.stat()
        if not stat.S_ISDIR(parent.st_mode) or parent.st_mode & 0o077:
            raise BackupPreparationError("Private staging directory required")
        if parent.st_uid != os.geteuid():
            raise BackupPreparationError("Staging directory ownership mismatch")
        fd = os.open(destination, os.O_WRONLY | os.O_CREAT | os.O_EXCL |
                     os.O_NOFOLLOW, 0o600)
        created = True
        os.close(fd)
        src = sqlite3.connect(source.resolve().as_uri() + "?mode=ro",
                              uri=True, timeout=min(timeout, 5))
        dst = sqlite3.connect(str(destination), timeout=min(timeout, 5))
        deadline = time.monotonic() + timeout

        def progress(status, remaining, total):
            if time.monotonic() > deadline:
                raise BackupPreparationError("Database backup timed out")

        src.backup(dst, pages=128, progress=progress, sleep=0.05)
        dst.close()
        dst = None
        src.close()
        src = None
        with destination.open("rb") as stream:
            os.fsync(stream.fileno())
        directory = os.open(destination.parent, os.O_RDONLY | os.O_DIRECTORY)
        try:
            os.fsync(directory)
        finally:
            os.close(directory)
        return destination
    except (OSError, sqlite3.Error, BackupPreparationError) as exc:
        if dst is not None:
            dst.close()
        if src is not None:
            src.close()
        if created:
            destination.unlink(missing_ok=True)
        raise BackupPreparationError("Database snapshot preparation failed") from exc
