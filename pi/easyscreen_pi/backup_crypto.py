"""Dependency checks for portable age-encrypted backups.

No encryption, installation, or plaintext fallback is performed here.
Version and help checks are preliminary; actual interoperability must
be established by the consolidated encryption/recovery tests.
"""
import os
import re
import stat
import subprocess


class BackupEncryptionError(RuntimeError):
    pass


def check_age(*, run=subprocess.run):
    """Locate the system-installed age CLI and check required options.

    Do not search user-controlled PATH or accept an executable from a web
    request. Missing or incompatible dependencies disable backup creation.
    """
    for candidate in ("/usr/bin/age", "/usr/local/bin/age"):
        try:
            executable = os.path.realpath(candidate)
            info = os.stat(executable)
        except FileNotFoundError:
            continue
        except OSError as exc:
            raise BackupEncryptionError("Unable to inspect age dependency") from exc
        if (not stat.S_ISREG(info.st_mode) or info.st_uid != 0
                or info.st_mode & 0o022 or not os.access(executable, os.X_OK)):
            raise BackupEncryptionError("Untrusted age executable")
        parent = os.path.dirname(executable)
        while True:
            try:
                directory = os.stat(parent)
            except OSError as exc:
                raise BackupEncryptionError("Unable to inspect age installation") from exc
            if directory.st_uid != 0 or directory.st_mode & 0o022:
                raise BackupEncryptionError("Untrusted age installation directory")
            if parent == "/":
                break
            parent = os.path.dirname(parent)
        try:
            env = {"PATH": "/usr/bin:/bin", "LC_ALL": "C"}
            version = run([executable, "--version"], capture_output=True,
                          text=True, timeout=5, check=True, env=env,
                          stdin=subprocess.DEVNULL).stdout.strip()
            help_result = run([executable, "--help"], capture_output=True,
                              text=True, timeout=5, check=True, env=env,
                              stdin=subprocess.DEVNULL)
        except (OSError, subprocess.SubprocessError) as exc:
            raise BackupEncryptionError("age dependency check failed") from exc
        match = re.fullmatch(r"v?(\d+)\.(\d+)\.(\d+)", version)
        if not match or int(match.group(1)) != 1:
            raise BackupEncryptionError("Unsupported age version")
        help_text = help_result.stdout + "\n" + help_result.stderr
        if not all(option in help_text for option in
                   ("--passphrase", "--encrypt", "--decrypt", "--output")):
            raise BackupEncryptionError("Required age options unavailable")
        return {"executable": executable, "version": version,
                "format": "age-v1-scrypt", "dependency_ready": True}
    raise BackupEncryptionError("age is not installed; encrypted backup unavailable")
