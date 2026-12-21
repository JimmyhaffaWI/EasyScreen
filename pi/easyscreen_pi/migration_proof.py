"""Offline final backup preparation and independent-copy migration proof.

This module is deliberately not exposed by the web server. It never unmounts,
formats, overwrites the source, or stores a credential. A proof is in-process
evidence only, not a token authorizing destructive operations.
"""
import contextlib
import datetime
import hashlib
import os
import secrets
import time
from dataclasses import dataclass
from pathlib import Path

from .backup_encrypt import create_encrypted_backup
from .backup_format import confirm_passphrase
from .backup_jobs import (_backup_volume, _file_identity, _open_archive,
                          _scratch, _space, _mount_identity)
from .backup_prepare import backup_inventory, snapshot_frozen_database
from .backup_verify import verify_encrypted_backup
from .migration_identity import (MigrationError, TargetIdentity, _sysfs_number,
                                 exclusive_readonly_target, require_service_stopped, revalidate_target)
from .storage import BACKUP_MOUNT, BACKUP_COPY_MOUNT, MOUNT

_DATABASE = "easyscreen/drives.db"
_MARGIN = 64 * 1024 * 1024
_CHUNK = 1024 * 1024
_MAX_PROOF_AGE = 900


@dataclass(frozen=True)
class CopyProof:
    mount: str
    disk_device: str
    disk_sequence: int
    filesystem_uuid: str
    name: str
    identity: tuple
    ciphertext_sha256: str
    manifest_sha256: str


@dataclass(frozen=True)
class MigrationProof:
    target: TargetIdentity
    primary: CopyProof
    secondary: CopyProof
    created_monotonic: float
    payload_bytes: int
    restore_bytes_required: int

    # Never interpret a backup proof as permission to destroy the source.
    @property
    def format_authorized(self):
        return False


def estimate_restore_bytes(payload_bytes, member_count, capacity_bytes):
    """Conservative allocation/metadata estimate, not a filesystem guarantee."""
    if any(type(n) is not int or n < 0 for n in (payload_bytes, member_count, capacity_bytes)):
        raise MigrationError("Invalid restore capacity estimates")
    return payload_bytes + member_count * 8192 + max(64 * 1024 * 1024, capacity_bytes // 20)


def _hash_stream(stream, *, deadline):
    digest = hashlib.sha256()
    while True:
        if time.monotonic() >= deadline:
            raise MigrationError("Backup copy verification timed out")
        data = stream.read(_CHUNK)
        if not data:
            return digest.hexdigest()
        digest.update(data)


def _copy_ciphertext(primary, secondary, name, *, deadline):
    """Publish an exact ciphertext copy without replacing any existing file."""
    dir_fd = os.open(secondary, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW)
    partial = ".migration-" + secrets.token_hex(16) + ".partial"
    created = False
    try:
        with _open_archive(primary, name) as source:
            old = os.fstat(source.fileno())
            if _space(secondary) < old.st_size + _MARGIN:
                raise MigrationError("Not enough space on the second recovery drive")
            fd = os.open(partial, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW,
                         0o600, dir_fd=dir_fd)
            created = True
            with os.fdopen(fd, "wb") as output:
                while True:
                    if time.monotonic() >= deadline:
                        raise MigrationError("Independent backup copy timed out")
                    data = source.read(_CHUNK)
                    if not data:
                        break
                    if output.write(data) != len(data):
                        raise MigrationError("Incomplete independent backup copy")
                output.flush()
                os.fsync(output.fileno())
                if (os.fstat(output.fileno()).st_size != old.st_size or
                        _file_identity(os.fstat(source.fileno())) != _file_identity(old)):
                    raise MigrationError("Backup changed during independent copy")
            os.link(partial, name, src_dir_fd=dir_fd, dst_dir_fd=dir_fd, follow_symlinks=False)
            os.unlink(partial, dir_fd=dir_fd)
            created = False
            os.fsync(dir_fd)
    finally:
        try:
            if created:
                os.unlink(partial, dir_fd=dir_fd)
        finally:
            os.close(dir_fd)


def _verify_copy(volume, mount_path, name, secret, expected, source_device, *, deadline):
    directory, fd, mount, disk, uuid, encrypted = volume
    sequence = _sysfs_number(disk, "diskseq")
    remaining = deadline - time.monotonic()
    if remaining <= 0:
        raise MigrationError("Final migration verification timed out")
    with _scratch(directory, encrypted, source_device) as stage:
        result = verify_encrypted_backup(directory / name, secret,
                                         staging_directory=stage,
                                         expected_manifest=expected, source_device=source_device,
                                         timeout=remaining)
    if not all(result.get(key) is True for key in
               ("authenticated", "sqlite_integrity_ok", "source_manifest_matched", "recovery_verified")):
        raise MigrationError("Independent copy did not verify against frozen source manifest")
    identity = result["file_identity"]
    file_id = (identity["device"], identity["inode"], result["size_bytes"],
               identity["mtime_ns"], identity["ctime_ns"])
    with _open_archive(directory, name) as stream:
        if _file_identity(os.fstat(stream.fileno())) != file_id:
            raise MigrationError("Verified recovery copy changed")
    if (_mount_identity(mount_path, fd) != mount or
            _sysfs_number(disk, "diskseq") != sequence):
        raise MigrationError("Recovery disk changed during verification")
    proof = CopyProof(mount_path, disk, sequence, uuid, name, file_id,
                      result["ciphertext_sha256"], result["manifest_sha256"])
    return proof, result["payload_bytes"]


def _independent(target, first, second):
    # usb_system_exclusion rejects ambiguous USB stable IDs, and these are
    # physical disk ancestors, not merely two distinct filesystem numbers.
    if len({target.disk_device, first[3], second[3]}) != 3 or len(
            {target.filesystem_uuid, first[4], second[4]}) != 3:
        raise MigrationError("Source and both recovery copies must use separate physical drives")


def prepare_migration_backups(target, passphrase, confirmation, *,
                              unlock_passphrase=None, timeout=21600):
    """Build the final offline backup while the source is frozen read-only.

    The service must already be stopped by the trusted offline orchestrator.
    Both independently mounted EXT4 backup disks must be present. An existing
    online S5 backup is not accepted as evidence of the final source state.
    Future orchestration must hold an offline maintenance interlock; this
    function checks but does not stop or mask the service.
    """
    import math
    if not math.isfinite(timeout) or timeout <= 0:
        raise ValueError("Positive finite migration preparation timeout required")
    secret = confirm_passphrase(passphrase, confirmation, unlock_passphrase=unlock_passphrase)
    del passphrase, confirmation, unlock_passphrase
    deadline = time.monotonic() + timeout
    require_service_stopped()
    revalidate_target(target, "frozen")
    source = Path(MOUNT)
    original = backup_inventory(source)
    info = source.stat()
    if original["source_device"] != info.st_dev:
        raise MigrationError("Frozen source identity changed")
    source_device = info.st_dev
    db_bytes = sum(e.get("size_bytes", 0) for e in original["entries"]
                   if e["kind"] in ("sqlite_snapshot", "sqlite_sidecar"))
    required = original["file_bytes"] + db_bytes + _MARGIN + len(original["entries"]) * 4096
    name = ("easyscreen-" + datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%SZ")
            + "-" + secrets.token_hex(8) + ".tar.age")
    try:
        with _backup_volume(mount_path=BACKUP_MOUNT) as first, _backup_volume(
                mount_path=BACKUP_COPY_MOUNT) as second:
            _independent(target, first, second)
        # Only create directories after physical separation has been checked.
        with _backup_volume(create=True, mount_path=BACKUP_MOUNT) as first, _backup_volume(
                create=True, mount_path=BACKUP_COPY_MOUNT) as second:
            _independent(target, first, second)
            if min(_space(first[0]), _space(second[0])) < required:
                raise MigrationError("Both recovery drives need sufficient independent capacity")
            with _scratch(first[0], first[5], source_device) as stage:
                if _space(stage) < db_bytes + _MARGIN:
                    raise MigrationError("Insufficient safe database staging capacity")
                snapshot = snapshot_frozen_database(source / _DATABASE, stage / "snapshot.db")
                require_service_stopped()
                revalidate_target(target, "frozen")
                created = create_encrypted_backup(source, original, snapshot, first[0] / name,
                                                  secret, secret,
                                                  timeout=max(0.001, deadline-time.monotonic()))
                expected = created["manifest"]
            _copy_ciphertext(first[0], second[0], name, deadline=deadline)
            primary, payload = _verify_copy(first, BACKUP_MOUNT, name, secret, expected, source_device, deadline=deadline)
            secondary, copied_payload = _verify_copy(second, BACKUP_COPY_MOUNT, name, secret,
                                                     expected, source_device, deadline=deadline)
            if (primary.ciphertext_sha256 != secondary.ciphertext_sha256 or
                    primary.manifest_sha256 != secondary.manifest_sha256 or payload != copied_payload):
                raise MigrationError("Independent verified backup copies do not match")
            require_service_stopped()
            revalidate_target(target, "frozen")
            if backup_inventory(source) != original:
                raise MigrationError("Frozen source inventory changed")
        restore_required = estimate_restore_bytes(payload, len(expected["members"]), target.capacity_bytes)
        if restore_required > target.capacity_bytes:
            raise MigrationError("Encrypted EXT4 capacity estimate is insufficient")
        return MigrationProof(target, primary, secondary, time.monotonic(), payload, restore_required)
    except MigrationError:
        raise
    except (OSError, RuntimeError, ValueError):
        # Preserve any completed ciphertext copies for later recovery.
        raise MigrationError("Final migration backup preparation failed; source was not modified") from None
    finally:
        del secret


@contextlib.contextmanager
def _pin_recovery_evidence(proof, *, timeout=21600):
    """Recheck both ciphertext identities and hashes with their FDs pinned.

    For use only before a future destructive engine, after the source has
    been unmounted. No claim of authorization or exclusive block ownership.
    Proofs expire before this final check starts and are not serialized.
    """
    import math
    if not math.isfinite(timeout) or timeout <= 0:
        raise ValueError("Positive finite proof verification timeout required")
    if not isinstance(proof, MigrationProof) or not (
            0 <= time.monotonic() - proof.created_monotonic <= _MAX_PROOF_AGE):
        raise MigrationError("Fresh in-process final backup evidence required")
    require_service_stopped()
    revalidate_target(proof.target, "unmounted")
    deadline = time.monotonic() + timeout
    with _backup_volume(mount_path=BACKUP_MOUNT) as first, _backup_volume(
            mount_path=BACKUP_COPY_MOUNT) as second:
        _independent(proof.target, first, second)
        with contextlib.ExitStack() as stack:
            streams = []
            for volume, copy, location in ((first, proof.primary, BACKUP_MOUNT),
                                           (second, proof.secondary, BACKUP_COPY_MOUNT)):
                directory, fd, mount, disk, uuid, _ = volume
                if (copy.mount != location or copy.disk_device != disk or copy.filesystem_uuid != uuid or
                        _sysfs_number(disk, "diskseq") != copy.disk_sequence):
                    raise MigrationError("Recovery drive identity changed")
                stream = stack.enter_context(_open_archive(directory, copy.name))
                streams.append(stream)
                if (_file_identity(os.fstat(stream.fileno())) != copy.identity or
                        _hash_stream(stream, deadline=deadline) != copy.ciphertext_sha256 or
                        _file_identity(os.fstat(stream.fileno())) != copy.identity or
                        _mount_identity(location, fd) != mount):
                    raise MigrationError("Recovery copy changed after verification")
            if (proof.primary.ciphertext_sha256 != proof.secondary.ciphertext_sha256 or
                    proof.primary.manifest_sha256 != proof.secondary.manifest_sha256):
                raise MigrationError("Recovery proofs do not agree")
            require_service_stopped()
            revalidate_target(proof.target, "unmounted")
            yield tuple(streams)


@contextlib.contextmanager
def recheck_migration_evidence(proof, *, timeout=21600):
    with _pin_recovery_evidence(proof, timeout=timeout):
        with exclusive_readonly_target(proof.target):
            yield proof

