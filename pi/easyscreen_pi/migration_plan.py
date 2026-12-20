"""Inert LUKS2/EXT4 conversion plan and migration readiness.

The offline executor is present but deliberately disabled in this development stage.
No web request, verified backup, or confirmation string can enable it.
S7 key/recovery provisioning, S8 restore, and S9 validation are mandatory.
"""
import hashlib
import os
import re
import stat
import subprocess
from dataclasses import dataclass

from .migration_identity import MigrationError, TargetIdentity, active_target
from .migration_proof import MigrationProof, estimate_restore_bytes

# Do not make this an environment flag, configuration option or web field.
CONVERSION_ENABLED = False


@dataclass(frozen=True)
class ConversionStep:
    name: str
    description: str
    destructive: bool = False
    recovery_required_on_failure: bool = False


STEPS = (
    ConversionStep("offline_interlock", "Stop and inhibit the Pi service; ensure reliable external power"),
    ConversionStep("final_backups", "Freeze the source read-only and authenticate two separate final recovery copies"),
    ConversionStep("explicit_confirmation", "Confirm the exact partition identity and irreversible overwrite"),
    ConversionStep("unmount_and_claim", "Unmount source, recheck all mount namespaces, and exclusively claim the exact partition"),
    ConversionStep("logical_overwrite", "Overwrite the complete old plaintext partition and sync", True, True),
    ConversionStep("luks2", "Create LUKS2 on the original partition with the independent drive recovery passphrase", True, True),
    ConversionStep("unlock_key", "Add a separately generated automatic unlock key and test both keyslots", True, True),
    ConversionStep("open_mapping", "Open the new encrypted mapping and verify its physical ancestry", False, True),
    ConversionStep("ext4", "Create journaled EXT4 only inside the verified LUKS2 mapping", True, True),
    ConversionStep("filesystem_check", "Check LUKS version, inner filesystem, journal and filesystem integrity", False, True),
    ConversionStep("restore", "Restore and verify all archived data before enabling normal operation", False, True),
)


def _trusted_tool(candidates):
    for candidate in candidates:
        if not os.path.exists(candidate):
            continue
        resolved = os.path.realpath(candidate)
        info = os.stat(resolved)
        if (not stat.S_ISREG(info.st_mode) or info.st_uid != 0 or info.st_mode & 0o022 or
                not os.access(resolved, os.X_OK)):
            raise MigrationError("Migration dependency is not trusted")
        parent = os.path.dirname(resolved)
        while True:
            directory = os.stat(parent)
            if directory.st_uid != 0 or directory.st_mode & 0o022:
                raise MigrationError("Migration dependency directory is not trusted")
            if parent == "/":
                return candidate
            parent = os.path.dirname(parent)
    raise MigrationError("Required cryptsetup or e2fsprogs utility is unavailable")


def check_conversion_dependencies(*, run=subprocess.run):
    """Read-only tool availability and version checks. Do not install packages."""
    try:
        cryptsetup = _trusted_tool(("/usr/sbin/cryptsetup", "/sbin/cryptsetup",
                                    "/usr/bin/cryptsetup"))
        mkfs = _trusted_tool(("/usr/sbin/mkfs.ext4", "/sbin/mkfs.ext4"))
        fsck = _trusted_tool(("/usr/sbin/e2fsck", "/sbin/e2fsck"))
        env = {"PATH": "/usr/sbin:/usr/bin:/sbin:/bin", "LC_ALL": "C"}
        versions = {}
        for label, executable, argument, pattern in (
                ("cryptsetup", cryptsetup, "--version", r"cryptsetup\s+2\.\d+"),
                ("mkfs_ext4", mkfs, "-V", r"mke2fs\s+1\.\d+"),
                ("e2fsck", fsck, "-V", r"e2fsck\s+1\.\d+")):
            result = run([executable, argument], capture_output=True, text=True,
                         check=True, timeout=5, stdin=subprocess.DEVNULL, env=env)
            match = re.search(pattern, result.stdout + "\n" + result.stderr)
            if not match:
                raise MigrationError("Unsupported migration utility version")
            versions[label] = match.group(0)
        return {"cryptsetup": cryptsetup, "mkfs_ext4": mkfs,
                "e2fsck": fsck, "versions": versions}
    except MigrationError:
        raise
    except (OSError, ValueError, subprocess.SubprocessError):
        raise MigrationError("Migration dependency inspection failed") from None


def confirmation_phrase(target):
    """Future local-only typed confirmation, never an authorization token."""
    if not isinstance(target, TargetIdentity) or not re.fullmatch(r"[A-Za-z0-9-]{1,64}", target.partuuid):
        raise MigrationError("Invalid stable partition identity")
    return "CONVERT " + target.partuuid


def validate_confirmation(target, text):
    if not isinstance(text, str) or text != confirmation_phrase(target):
        raise MigrationError("Exact partition conversion confirmation required")
    return True


def plan_conversion(target, proof, dependencies):
    """Return an internal, inert command specification.

    Strings are not shell scripts and must never be directly executed by the
    installer. Future worker must use safe argument vectors, open block FD
    identity verification and secure credential pipes, not these path strings
    as authority. No plaintext passphrase or key is accepted here.
    """
    if not isinstance(target, TargetIdentity) or not isinstance(proof, MigrationProof) or proof.target != target:
        raise MigrationError("Final frozen-source backup proof for this exact target is required")
    if (proof.primary.ciphertext_sha256 != proof.secondary.ciphertext_sha256 or
            proof.primary.manifest_sha256 != proof.secondary.manifest_sha256 or
            len({target.disk_device, proof.primary.disk_device, proof.secondary.disk_device}) != 3):
        raise MigrationError("Independent matching recovery copies required")
    if proof.restore_bytes_required > target.capacity_bytes:
        raise MigrationError("Encrypted EXT4 capacity estimate is insufficient")
    if not re.fullmatch(r"/dev/sd[a-z]+[1-9][0-9]*", target.partition_path):
        raise MigrationError("Invalid target partition")
    mapper = "easyscreen-" + hashlib.sha256(target.partuuid.encode("utf-8")).hexdigest()[:16]
    # Symbolic block handle, new key FD and verified mapping are deliberately
    # not usable device paths. The future worker supplies pinned handles and
    # verifies every transition; do not replace placeholders in the web app.
    raw = "<exclusive-target-fd>"
    mapped = "<verified-luks-mapper-fd>"
    new_key = "<private-new-key-fd>"
    crypt = dependencies["cryptsetup"]
    mkfs = dependencies["mkfs_ext4"]
    fsck = dependencies["e2fsck"]
    return {
        "target": target.partition_path,
        "mapping_name": mapper,
        "overwrite_bytes": target.capacity_bytes,
        "confirmation_phrase": confirmation_phrase(target),
        "format_authorized": False,
        "execution_enabled": CONVERSION_ENABLED,
        "steps": STEPS,
        "commands": {
            "luks2": (crypt, "luksFormat", "--type", "luks2", "--uuid", "<planned-luks-uuid>", "--batch-mode",
                      "--key-file", "-", raw),
            "unlock_key": (crypt, "luksAddKey", "--key-file", "-", raw, new_key),
            "test_recovery_key": (crypt, "open", "--test-passphrase", "--key-file", "-", raw),
            "test_automatic_key": (crypt, "open", "--test-passphrase", "--key-file", "-", raw),
            "open_mapping": (crypt, "open", "--type", "luks2", "--key-file", "-", raw, mapper),
            "ext4": (mkfs, "-L", "EASYSCREEN", "-U", "<planned-filesystem-uuid>", "-O", "has_journal",
                     "-E", "lazy_itable_init=0,lazy_journal_init=0", mapped),
            "filesystem_check": (fsck, "-f", "-n", mapped),
            "close_mapping": (crypt, "close", mapper),
        },
    }


class ConversionState:
    """Strict ordered transition model for an offline worker, not an executor."""

    def __init__(self):
        self.completed = []
        self.started = None
        self.failed = False
        self.recovery_required = False

    def begin(self, name):
        if self.failed or self.started is not None or len(self.completed) == len(STEPS):
            raise MigrationError("Conversion cannot advance or retry automatically")
        step = STEPS[len(self.completed)]
        if step.name != name:
            raise MigrationError("Invalid migration stage order")
        self.started = step
        # Mark before the first destructive I/O: even an interrupted first
        # write may leave an unrecoverable plaintext filesystem.
        if step.destructive:
            self.recovery_required = True

    def complete(self, name):
        if self.failed or self.started is None or self.started.name != name:
            raise MigrationError("Invalid migration stage completion")
        self.completed.append(name)
        self.started = None
        if name == "restore":
            self.recovery_required = False

    def fail(self):
        self.failed = True
        # No auto retry, rollback, or further writes after a failure.
        self.started = None


def migration_readiness():
    """Read-only installer report; never returns a positive format permission."""
    report = {"format_authorized": False, "execution_enabled": False,
              "target": None, "dependencies": None, "blockers": [
                  "Offline final backup preparation and independent recovery copies required.",
                  "Physical conversion stays disabled pending a complete Pi hardware test, verified cleanup, stable USB/power, persistent SD enrollment validation and real power-cut recovery."
              ]}
    try:
        target = active_target()
        report["target"] = {"path": target.partition_path, "filesystem": target.filesystem,
                            "capacity_bytes": target.capacity_bytes,
                            "partition_preserved": True}
    except MigrationError as exc:
        report["blockers"].insert(0, str(exc))
    try:
        report["dependencies"] = check_conversion_dependencies()["versions"]
    except MigrationError as exc:
        report["blockers"].append(str(exc))
    return report

