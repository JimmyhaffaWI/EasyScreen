"""Internal streaming archive writer; never creates a plaintext tar file.

Caller must quiesce non-SQLite writers, verify source and staging volumes,
and supply the input stream of an authenticated encryption process.
A successful return is not proof of a completed encrypted backup.
"""
import hashlib
import io
import json
import os
import stat
import tarfile
from pathlib import Path

from .backup_format import MANIFEST, make_manifest, payload_name
from .backup_prepare import BackupPreparationError


class _HashReader:
    def __init__(self, stream):
        self.stream = stream
        self.digest = hashlib.sha256()

    def read(self, size):
        data = self.stream.read(size)
        self.digest.update(data)
        return data


def _open_relative(root_fd, relative):
    """Open each path component without following symlinks."""
    parts = relative.split("/")
    fd = os.dup(root_fd)
    try:
        for part in parts[:-1]:
            child = os.open(part, os.O_RDONLY | os.O_DIRECTORY |
                            os.O_NOFOLLOW, dir_fd=fd)
            os.close(fd)
            fd = child
        return os.open(parts[-1], os.O_RDONLY | os.O_NOFOLLOW |
                       os.O_NONBLOCK, dir_fd=fd)
    finally:
        os.close(fd)


def _identity(info):
    return (info.st_dev, info.st_ino, info.st_size,
            info.st_mtime_ns, info.st_ctime_ns)


def stream_archive(volume_root, inventory, snapshot, encrypted_input):
    """Write tar bytes to the encryption input; caller owns that stream."""
    entries = inventory["entries"]
    names = [payload_name(e["path"]) for e in entries]
    if len(set(names)) != len(names):
        raise BackupPreparationError("Duplicate inventory paths")
    databases = [e for e in entries if e["kind"] == "sqlite_snapshot"]
    if len(databases) != 1:
        raise BackupPreparationError("Exactly one database snapshot required")
    allowed_sidecars = {databases[0]["path"] + s
                        for s in ("-wal", "-shm", "-journal")}
    root_fd = os.open(volume_root, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW)
    finalized = []
    try:
        root = os.fstat(root_fd)
        if (root.st_dev, root.st_ino) != (inventory["source_device"],
                                          inventory["source_inode"]):
            raise BackupPreparationError("Source volume identity changed")
        with tarfile.open(fileobj=encrypted_input, mode="w|",
                          format=tarfile.PAX_FORMAT) as archive:
            for entry, name in zip(entries, names):
                kind = entry["kind"]
                if kind == "sqlite_sidecar":
                    if entry["path"] not in allowed_sidecars:
                        raise BackupPreparationError("Unexpected SQLite sidecar")
                    continue
                if kind not in ("directory", "file", "sqlite_snapshot"):
                    raise BackupPreparationError("Unsupported inventory entry")
                member = tarfile.TarInfo(name)
                member.mode = entry["mode"] & 0o777
                member.mtime = entry["mtime_ns"] // 1000000000
                if kind == "sqlite_snapshot":
                    fd = os.open(snapshot, os.O_RDONLY | os.O_NOFOLLOW |
                                 os.O_NONBLOCK)
                else:
                    fd = _open_relative(root_fd, entry["path"])
                with os.fdopen(fd, "rb") if kind != "directory" else _directory_fd(fd) as stream:
                    before = os.fstat(stream.fileno())
                    if kind != "sqlite_snapshot" and before.st_dev != root.st_dev:
                        raise BackupPreparationError("Source filesystem changed")
                    if kind == "directory":
                        if not stat.S_ISDIR(before.st_mode) or before.st_mtime_ns != entry["mtime_ns"]:
                            raise BackupPreparationError("Source directory changed")
                        member.type = tarfile.DIRTYPE
                        archive.addfile(member)
                        finalized.append(dict(entry))
                        continue
                    if not stat.S_ISREG(before.st_mode):
                        raise BackupPreparationError("Backup source is not a regular file")
                    if kind == "file" and (before.st_ino, before.st_size, before.st_mtime_ns) != (
                            entry["inode"], entry["size_bytes"], entry["mtime_ns"]):
                        raise BackupPreparationError("Source file changed")
                    member.size = before.st_size
                    reader = _HashReader(stream)
                    archive.addfile(member, reader)
                    if _identity(before) != _identity(os.fstat(stream.fileno())):
                        raise BackupPreparationError("File changed during archive")
                    finalized.append(dict(entry, size_bytes=member.size,
                                          sha256=reader.digest.hexdigest()))
            manifest = make_manifest(finalized)
            data = json.dumps(manifest, sort_keys=True, ensure_ascii=True).encode("utf-8")
            member = tarfile.TarInfo(MANIFEST)
            member.mode = 0o600
            member.size = len(data)
            archive.addfile(member, io.BytesIO(data))
        return manifest
    finally:
        os.close(root_fd)


class _directory_fd:
    def __init__(self, fd):
        self.fd = fd

    def fileno(self):
        return self.fd

    def __enter__(self):
        return self

    def __exit__(self, *args):
        os.close(self.fd)
