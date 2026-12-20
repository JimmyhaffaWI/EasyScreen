"""Strict, streaming verification of EasyScreen's version 1 tar payload.

Only the subset emitted by backup_archive.stream_archive is accepted. No
archive member is extracted by this parser; a caller-owned sink can stage
validated payloads, or only copy the expected SQLite member. PAX extensions for path, size and
mtime are supported, including non-ASCII filenames and files over 8 GiB.
"""
import contextlib
import hashlib
import json
import re
import tarfile

from .backup_format import MANIFEST, PAYLOAD_PREFIX, make_manifest, payload_name

_BLOCK = 512
_CHUNK = 1024 * 1024
_MAX_PAX = 64 * 1024
_MAX_MANIFEST = 32 * 1024 * 1024
_MAX_MEMBERS = 200000


class BackupVerificationError(RuntimeError):
    pass


class _Reader:
    def __init__(self, source, limit):
        self.source = source
        self.limit = limit
        self.position = 0

    def read(self, size):
        data = self.source.read(size)
        self.position += len(data)
        if self.position > self.limit:
            raise BackupVerificationError("Archive exceeds verification size limit")
        return data

    def exact(self, size):
        parts = bytearray()
        while len(parts) < size:
            part = self.read(size - len(parts))
            if not part:
                raise BackupVerificationError("Truncated backup archive")
            parts.extend(part)
        return bytes(parts)

    def zeros(self, size):
        if any(self.exact(size)):
            raise BackupVerificationError("Nonzero archive padding")

    def padding(self, size):
        self.zeros((-size) % _BLOCK)


def _header(block):
    if block[257:265] != tarfile.POSIX_MAGIC:
        raise BackupVerificationError("Unsupported tar header")
    try:
        info = tarfile.TarInfo.frombuf(block, "utf-8", "strict")
    except (tarfile.HeaderError, UnicodeError, ValueError):
        raise BackupVerificationError("Invalid tar header") from None
    if info.size < 0 or info.linkname or info.mode < 0 or info.mode > 0o777:
        raise BackupVerificationError("Unsupported tar member metadata")
    return info


def _pax(reader, length):
    if not 0 < length <= _MAX_PAX:
        raise BackupVerificationError("Invalid PAX header size")
    data = reader.exact(length)
    reader.padding(length)
    fields = {}
    offset = 0
    while offset < len(data):
        space = data.find(b" ", offset, offset + 12)
        if space < 0 or not re.fullmatch(rb"[1-9][0-9]*", data[offset:space]):
            raise BackupVerificationError("Invalid PAX record length")
        end = offset + int(data[offset:space])
        if not space + 3 < end <= len(data) or data[end - 1] != 10:
            raise BackupVerificationError("Invalid PAX record")
        key, sep, value = data[space + 1:end - 1].partition(b"=")
        if not sep or key in fields or key not in (b"path", b"size", b"mtime", b"hdrcharset"):
            raise BackupVerificationError("Unsupported PAX field")
        fields[key] = value
        offset = end
    if b"hdrcharset" in fields and fields[b"hdrcharset"] != b"BINARY":
        raise BackupVerificationError("Unsupported PAX filename encoding")
    return fields


def _apply_pax(info, fields):
    if b"path" in fields:
        # The writer uses surrogateescape only for filesystem byte names.
        errors = "surrogateescape" if fields.get(b"hdrcharset") == b"BINARY" else "strict"
        info.name = fields[b"path"].decode("utf-8", errors)
        if info.type == tarfile.DIRTYPE and info.name.endswith("/"):
            info.name = info.name[:-1]
    if b"size" in fields:
        if not re.fullmatch(rb"[0-9]{1,20}", fields[b"size"]):
            raise BackupVerificationError("Invalid PAX member size")
        info.size = int(fields[b"size"])
    if b"mtime" in fields:
        if not re.fullmatch(rb"-?[0-9]{1,20}", fields[b"mtime"]):
            raise BackupVerificationError("Invalid PAX timestamp")
        info.mtime = int(fields[b"mtime"])
    return info


def _canonical_json(value):
    return json.dumps(value, sort_keys=True, ensure_ascii=True, allow_nan=False,
                      separators=(",", ":")).encode("ascii")


def _unique_object(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise BackupVerificationError("Duplicate manifest field")
        result[key] = value
    return result


def _read_manifest(reader, size):
    if not 0 < size <= _MAX_MANIFEST:
        raise BackupVerificationError("Invalid manifest size")
    data = reader.exact(size)
    reader.padding(size)
    try:
        return json.loads(data.decode("utf-8"), object_pairs_hook=_unique_object)
    except (ValueError, UnicodeError, RecursionError):
        raise BackupVerificationError("Invalid backup manifest") from None


def _read_payload(reader, size, snapshot_output=None):
    digest = hashlib.sha256()
    remaining = size
    while remaining:
        data = reader.exact(min(_CHUNK, remaining))
        digest.update(data)
        if snapshot_output is not None and snapshot_output.write(data) != len(data):
            raise BackupVerificationError("Incomplete recovery snapshot write")
        remaining -= len(data)
    reader.padding(size)
    return digest.hexdigest()


def verify_archive(source, snapshot_output, *, max_bytes,
                   database_relative="easyscreen/drives.db", expected_manifest=None,
                   payload_sink=None, include_manifest=False):
    """Consume and check all plaintext, including exact end-of-archive padding.

    Caller must still establish successful authenticated age decryption before
    trusting any results or opening the staged SQLite snapshot. A restore
    sink may stage only validated directory/regular-file entries; its data
    remains untrusted until age exits successfully and the manifest matches.
    """
    database_name = payload_name(database_relative)
    reader = _Reader(source, max_bytes)
    entries = {}
    manifest = None
    try:
        while True:
            block = reader.exact(_BLOCK)
            if not any(block):
                reader.zeros(_BLOCK)
                reader.zeros((-reader.position) % tarfile.RECORDSIZE)
                if reader.read(1):
                    raise BackupVerificationError("Trailing data after backup archive")
                break
            if manifest is not None:
                raise BackupVerificationError("Manifest must be the final archive member")
            info = _header(block)
            if info.type == tarfile.XHDTYPE:
                fields = _pax(reader, info.size)
                info = _apply_pax(_header(reader.exact(_BLOCK)), fields)
            if info.type not in (tarfile.REGTYPE, tarfile.DIRTYPE):
                raise BackupVerificationError("Unsupported archive member type")
            if info.size > max_bytes - reader.position:
                raise BackupVerificationError("Archive member exceeds size limit")
            if info.name == MANIFEST:
                if info.type != tarfile.REGTYPE:
                    raise BackupVerificationError("Invalid manifest member")
                manifest = _read_manifest(reader, info.size)
                if manifest is None:
                    raise BackupVerificationError("Invalid backup manifest")
                continue
            if not info.name.startswith(PAYLOAD_PREFIX):
                raise BackupVerificationError("Archive member is outside payload")
            relative = info.name[len(PAYLOAD_PREFIX):]
            if payload_name(relative) != info.name or len(relative.encode("utf-8", "surrogateescape")) > 4096:
                raise BackupVerificationError("Invalid archive member path")
            if info.name in entries or len(entries) >= _MAX_MEMBERS:
                raise BackupVerificationError("Duplicate or excessive archive members")
            if info.name in {database_name + suffix for suffix in ("-wal", "-shm", "-journal")}:
                raise BackupVerificationError("Unexpected live database sidecar")
            if info.type == tarfile.DIRTYPE:
                if info.size or info.name == database_name:
                    raise BackupVerificationError("Invalid archive directory")
                if payload_sink is not None:
                    payload_sink.directory(relative, info)
                entry = {"path": relative, "kind": "directory"}
            else:
                database = info.name == database_name
                output = (payload_sink.file(relative, info) if payload_sink is not None else
                          contextlib.nullcontext(snapshot_output if database else None))
                with output as sink:
                    digest = _read_payload(reader, info.size, sink)
                entry = {"path": relative, "kind": "sqlite_snapshot" if database else "file",
                         "size_bytes": info.size, "sha256": digest}
            entries[info.name] = entry
        if manifest is None or database_name not in entries:
            raise BackupVerificationError("Required manifest or database missing")
        for name in entries:
            parent = name.rpartition("/")[0]
            if parent != PAYLOAD_PREFIX.rstrip("/") and (
                    parent not in entries or entries[parent]["kind"] != "directory"):
                raise BackupVerificationError("Missing or invalid parent directory")
        measured = make_manifest(entries.values())
        if _canonical_json(manifest) != _canonical_json(measured):
            raise BackupVerificationError("Backup manifest does not match archive contents")
        if expected_manifest is not None and _canonical_json(expected_manifest) != _canonical_json(measured):
            raise BackupVerificationError("Backup does not match the original inventory manifest")
        result = {"manifest_sha256": hashlib.sha256(_canonical_json(measured)).hexdigest(),
                "member_count": len(entries),
                "file_count": sum(e["kind"] != "directory" for e in entries.values()),
                "payload_bytes": sum(e.get("size_bytes", 0) for e in entries.values()),
                "database_bytes": entries[database_name]["size_bytes"],
                "source_manifest_matched": expected_manifest is not None}
        if include_manifest:
            result["manifest"] = measured
        return result
    except (ValueError, UnicodeError, RecursionError):
        raise BackupVerificationError("Invalid archive structure or manifest") from None
