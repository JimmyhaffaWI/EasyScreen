"""Backup preparation only; no formatting, mounting or export endpoint.

SQLite online backup includes committed WAL transactions without copying
live WAL/SHM files. The caller must provide a private, encrypted staging
directory on a verified independent volume before invoking this primitive.
"""
import os
import sqlite3
import stat
import tempfile
import time
from pathlib import Path


class BackupPreparationError(RuntimeError):
    pass


def snapshot_database(source, destination, *, timeout=120):
    """Create a consistent online SQLite snapshot in private staging."""
    return _snapshot_database(source, destination, timeout=timeout)


def _snapshot_database(source, destination, *, timeout=120, staged_recovery=False):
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
        src = sqlite3.connect(source.resolve().as_uri() + ("?mode=rw" if staged_recovery else "?mode=ro"),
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


def snapshot_frozen_database(source, destination, *, timeout=120):
    """Recover committed SQLite transactions on an independent private copy.

    Only for a globally frozen read-only source, already checked and pinned
    by the migration orchestrator. Never let SQLite open the original:
    even mode=ro can need a writable WAL index or rollback recovery.
    Copy the DB and on-disk journals, not the ephemeral shared-memory index.
    Recheck the size/inode/mtime/ctime of every source file across copying.
    The caller provides protected scratch (RAM without swap or encrypted
    storage); no plaintext staging is created on the original.
    """
    source, destination = Path(source), Path(destination)
    deadline = time.monotonic() + timeout
    if timeout <= 0:
        raise ValueError("Positive backup timeout required")
    parent = destination.parent.lstat()
    if (not stat.S_ISDIR(parent.st_mode) or parent.st_uid != os.geteuid()
            or parent.st_mode & 0o077 or not os.statvfs(source).f_flag & os.ST_RDONLY):
        raise BackupPreparationError("Frozen read-only source and private staging required")

    def fingerprint(info):
        return (info.st_dev, info.st_ino, info.st_size, info.st_mtime_ns, info.st_ctime_ns)

    def inventory():
        result = {}
        for suffix in ("", "-wal", "-journal", "-shm"):
            path = Path(str(source) + suffix)
            try:
                info = path.lstat()
            except FileNotFoundError:
                if not suffix:
                    raise BackupPreparationError("Frozen database missing")
                continue
            if not stat.S_ISREG(info.st_mode):
                raise BackupPreparationError("Nonregular frozen SQLite file")
            result[suffix] = fingerprint(info)
        if any(value[0] != result[""][0] for value in result.values()) or parent.st_dev == result[""][0]:
            raise BackupPreparationError("Frozen database staging must be on a separate filesystem")
        return result

    try:
        before = inventory()
        # Allow space for the copied DB and journals, WAL checkpoint growth,
        # resulting snapshot, and a rebuilt index. Fail closed on low RAM.
        data = sum(value[2] for value in before.values())
        space = os.statvfs(destination.parent)
        if space.f_bavail * space.f_frsize < 3 * data + 16 * 1024**2:
            raise BackupPreparationError("Insufficient private frozen database staging space")
        with tempfile.TemporaryDirectory(prefix="frozen-sqlite-", dir=destination.parent) as work:
            clone = Path(work) / "database.db"
            for suffix, expected in before.items():
                if suffix == "-shm":
                    continue
                fd = os.open(str(source) + suffix, os.O_RDONLY | os.O_NOFOLLOW |
                             os.O_NONBLOCK | os.O_CLOEXEC)
                with os.fdopen(fd, "rb") as input_file:
                    if fingerprint(os.fstat(input_file.fileno())) != expected:
                        raise BackupPreparationError("Frozen SQLite source changed")
                    out_fd = os.open(str(clone) + suffix, os.O_WRONLY | os.O_CREAT |
                                     os.O_EXCL | os.O_NOFOLLOW | os.O_CLOEXEC, 0o600)
                    with os.fdopen(out_fd, "wb") as output:
                        remaining = expected[2]
                        while remaining:
                            if time.monotonic() >= deadline:
                                raise BackupPreparationError("Frozen database copy timed out")
                            chunk = input_file.read(min(1024**2, remaining))
                            if not chunk:
                                raise BackupPreparationError("Frozen database copy incomplete")
                            output.write(chunk)
                            remaining -= len(chunk)
                        if input_file.read(1) or fingerprint(os.fstat(input_file.fileno())) != expected:
                            raise BackupPreparationError("Frozen SQLite source changed")
            if inventory() != before or not os.statvfs(source).f_flag & os.ST_RDONLY:
                raise BackupPreparationError("Frozen SQLite source changed")
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                raise BackupPreparationError("Frozen database copy timed out")
            return _snapshot_database(clone, destination, timeout=remaining, staged_recovery=True)
    except (OSError, sqlite3.Error) as exc:
        raise BackupPreparationError("Frozen database staging failed") from exc


def backup_inventory(volume_root, *, database_relative="easyscreen/drives.db", skip_maps=False):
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
                if rel in (".easyscreen-transfer", "easyscreen-before-restore"):
                    continue                              # downloads/uploads and replaced data
                if skip_maps and p.parent == root / "easyscreen" and (
                        child.name.endswith(".pmtiles") or child.name.startswith("places-")):
                    continue                              # downloaded again after a restore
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

