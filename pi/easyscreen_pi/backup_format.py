"""Version 1 portable backup contract.

Outer format: age v1 passphrase-encrypted file (.tar.age), using the
upstream age implementation and its scrypt recipient. No custom crypto,
plaintext archive fallback, or reuse of the automatic LUKS unlock key.
The archive is an uncompressed POSIX tar stream inside age; the manifest
and all source names, identifiers and hashes are encrypted with the data.
This module defines the contract only, not an encryption implementation.
"""
import re
from pathlib import PurePosixPath

FORMAT = "easyscreen-usb-backup"
VERSION = 1
EXTENSION = ".tar.age"
ENCRYPTION = "age-v1-scrypt"
MANIFEST = "manifest.json"
PAYLOAD_PREFIX = "data/"
MIN_PASSPHRASE_LENGTH = 16


def validate_passphrase(passphrase):
    """Minimum input policy; length alone does not guarantee entropy."""
    if not isinstance(passphrase, str) or len(passphrase) < MIN_PASSPHRASE_LENGTH:
        raise ValueError("Use an independent recovery passphrase of at least 16 characters")
    if any(c in passphrase for c in ("\x00", "\r", "\n")):
        raise ValueError("Passphrase contains unsupported control characters")
    return passphrase


def payload_name(relative):
    """Canonical archive member name; never allow traversal or absolute paths."""
    if not isinstance(relative, str) or not relative or "\\" in relative:
        raise ValueError("Invalid backup member path")
    parts = relative.split("/")
    if any(p in ("", ".", "..") for p in parts):
        raise ValueError("Invalid backup member path")
    if any(ord(c) < 32 or ord(c) == 127 for c in relative):
        raise ValueError("Invalid backup member path")
    if re.match(r"^[A-Za-z]:", relative) or PurePosixPath(relative).is_absolute():
        raise ValueError("Absolute backup member path")
    return PAYLOAD_PREFIX + relative


def make_manifest(entries):
    """Build the encrypted manifest from finalized payload hashes and sizes.

    Every payload member must appear exactly once. Directory entries have
    no content hash. The caller must hash actual archived bytes, including
    the SQLite snapshot rather than the live database or its sidecars.
    """
    members = []
    seen = set()
    for entry in entries:
        name = payload_name(entry["path"])
        if name in seen:
            raise ValueError("Duplicate backup member")
        seen.add(name)
        kind = entry["kind"]
        if kind not in ("file", "directory", "sqlite_snapshot"):
            raise ValueError("Unsupported backup member kind")
        member = {"name": name, "kind": kind}
        if kind != "directory":
            size = entry["size_bytes"]
            digest = entry["sha256"]
            if type(size) is not int or size < 0:
                raise ValueError("Invalid backup member size")
            if not isinstance(digest, str) or not re.fullmatch(r"[0-9a-f]{64}", digest):
                raise ValueError("Invalid backup member hash")
            member.update(size_bytes=size, sha256=digest)
        members.append(member)
    if sum(m["kind"] == "sqlite_snapshot" for m in members) != 1:
        raise ValueError("Exactly one intelligence database snapshot required")
    return {"format": FORMAT, "version": VERSION, "encryption": ENCRYPTION,
            "members": sorted(members, key=lambda m: m["name"])}
