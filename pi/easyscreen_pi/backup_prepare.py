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


def backup_inventory(volume_root, *, database_relative="easyscreen/drives.db"):
    """Inventory the entire mounted data volume, not just known report files.

    The caller must verify the volume identity and quiesce non-SQLite writers
    before copying. This inventory is not proof of a completed backup.
    Live SQLite sidecars are represented by the corresponding online snapshot.
    Unknown files are included; unsupported entries abort rather than disappear.
    """
    root = Path(volume_root)
    database = Path(database_relative)
    if database.is_absolute() or ".." in database.parts or not database.parts:
        raise BackupPreparationError("Invalid database relative path")
    sidecars = {str(database) + suffix for suffix in ("-wal", "-shm", "-journal")}
    entries = []
    try:
        root_info = root.lstat()
        if not stat.S_ISDIR(root_info.st_mode):
            raise BackupPreparationError("Volume root must be a real directory")
        if not os.path.ismount(root):
            raise BackupPreparationError("Verified mounted volume required")

        def visit(directory):
            with os.scandir(directory) as listing:
                children = sorted(listing, key=lambda item: item.name)
            for child in children:
                p = Path(child.path)
                rel = p.relative_to(root).as_posix()
                info = child.stat(follow_symlinks=False)
                if info.st_dev != root_info.st_dev or os.path.ismount(p):
                    raise BackupPreparationError("Nested mount in backup source")
                if stat.S_ISDIR(info.st_mode):
                    entries.append({"path": rel, "kind": "directory",
                                    "mode": stat.S_IMODE(info.st_mode),
                                    "mtime_ns": info.st_mtime_ns})
                    visit(p)
                elif stat.S_ISREG(info.st_mode):
                    kind = ("sqlite_snapshot" if rel == database.as_posix()
                            else "sqlite_sidecar" if rel in sidecars else "file")
                    entries.append({"path": rel, "kind": kind,
                                    "size_bytes": info.st_size,
                                    "mode": stat.S_IMODE(info.st_mode),
                                    "mtime_ns": info.st_mtime_ns,
                                    "inode": info.st_ino})
                else:
                    raise BackupPreparationError("Unsupported entry in backup source: " + rel)

        visit(root)
        if not any(e["kind"] == "sqlite_snapshot" for e in entries):
            raise BackupPreparationError("Expected intelligence database missing")
        final = root.lstat()
        if (final.st_dev, final.st_ino) != (root_info.st_dev, root_info.st_ino):
            raise BackupPreparationError("Backup source changed during inventory")
        return {"entries": entries,
                "source_device": root_info.st_dev,
                "source_inode": root_info.st_ino,
                "file_bytes": sum(e["size_bytes"] for e in entries
                                  if e["kind"] in ("file", "sqlite_snapshot")),
                "complete_backup": False}
    except OSError as exc:
        raise BackupPreparationError("Unable to inventory entire backup source") from exc
