"""Exact-commit firmware evidence for trusted main CI runs.

This is not a general build cache: reuse is restricted by the release workflow
to its successful same-repository main-push CI event. An independent Git
checkout provides the expected identity; absent or invalid evidence rebuilds.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

from firmware_fingerprint import manifest, verify

SCHEMA = 1
REPO = "JimmyhaffaWI/EasyScreen"
TARGET = re.compile(r"[A-Za-z0-9_]+")
SHA = re.compile(r"[0-9a-f]{40}")
VERSION = re.compile(r'(?m)^#define FW_VERSION "([0-9]+\.[0-9]+\.[0-9]+)"')


def git(*args):
    return subprocess.check_output(["git", *args], text=True).strip()


def identity(target, sha, run_id, attempt, repository):
    if not TARGET.fullmatch(target) or not SHA.fullmatch(sha):
        raise ValueError("Invalid target or source commit")
    if repository != REPO or not run_id.isdigit() or not attempt.isdigit():
        raise ValueError("Invalid repository/run identity")
    if sha != git("rev-parse", "HEAD"):
        raise ValueError("Checkout does not match expected commit")
    if subprocess.run(["git", "diff", "--quiet", "HEAD", "--"]).returncode:
        raise ValueError("Tracked build inputs modified")
    version = VERSION.search(Path("src/core/fw_version.h").read_text(encoding="utf-8"))
    if not version:
        raise ValueError("Firmware version not found")
    return {"schema": SCHEMA, "repository": repository, "source": sha,
            "tree": git("rev-parse", "HEAD^{tree}"), "firmware_version": version[1],
            "target": target, "ota_branch": "main", "run_id": run_id,
            "run_attempt": attempt}


def digest(value):
    return hashlib.sha256(json.dumps(value, sort_keys=True, separators=(",", ":"),
                                     ensure_ascii=True).encode("ascii")).hexdigest()


def toolchain_valid(toolchain):
    return (isinstance(toolchain, dict)
            and set(toolchain) == {"platformio", "packages"}
            and toolchain["platformio"] == "PlatformIO Core, version 6.2.0"
            and isinstance(toolchain["packages"], str)
            and 0 < len(toolchain["packages"].strip()) <= 100000)


def record(images, context, toolchain):
    if not toolchain_valid(toolchain):
        raise ValueError("Missing resolved build identity")
    fp = digest({"context": context, "toolchain": toolchain})
    return {"context": context, "toolchain": toolchain,
            "manifest": manifest(images, target=context["target"], build_fingerprint=fp)}


def validate(images, evidence, expected):
    try:
        if set(evidence) != {"context", "toolchain", "manifest"}:
            return False
        if evidence["context"] != expected or not toolchain_valid(evidence["toolchain"]):
            return False
        fp = digest({"context": expected, "toolchain": evidence["toolchain"]})
        return verify(images, evidence["manifest"], target=expected["target"],
                      expected_fingerprint=fp)
    except (ValueError, TypeError, KeyError, OSError):
        return False


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("mode", choices=("record", "restore"))
    parser.add_argument("--target", required=True)
    parser.add_argument("--source", required=True)
    parser.add_argument("--run-id", required=True)
    parser.add_argument("--attempt", required=True)
    parser.add_argument("--repository", required=True)
    parser.add_argument("--images", type=Path, required=True)
    parser.add_argument("--destination", type=Path)
    args = parser.parse_args()
    ctx = identity(args.target, args.source, args.run_id, args.attempt, args.repository)
    evidence_path = args.images / "ci-reuse.json"
    if args.mode == "record":
        if os.environ.get("EASYSCREEN_UPDATE_BRANCH", "main") != "main":
            raise ValueError("Not a production OTA build")
        toolchain = {
            "platformio": subprocess.check_output(["pio", "--version"], text=True).strip(),
            "packages": subprocess.check_output(["pio", "pkg", "list", "-e", args.target],
                                                text=True).strip(),
        }
        evidence = record(args.images, ctx, toolchain)
        evidence_path.write_text(json.dumps(evidence, sort_keys=True), encoding="utf-8")
        if not validate(args.images, evidence, ctx):
            raise ValueError("Recorded evidence did not verify")
    else:
        if args.destination is None or args.destination.exists():
            raise ValueError("Restore requires a fresh destination")
        if not evidence_path.is_file() or evidence_path.is_symlink() or evidence_path.stat().st_size > 200000:
            raise ValueError("Missing or invalid evidence file")
        evidence = json.loads(evidence_path.read_text(encoding="utf-8"))
        if not validate(args.images, evidence, ctx):
            raise ValueError("Firmware evidence mismatch")
        args.destination.mkdir(parents=True)
        for suffix in ("-full-0x0.bin", "-update.bin"):
            name = args.target + suffix
            shutil.copyfile(args.images / name, args.destination / name)
        if not validate(args.destination, evidence, ctx):
            raise ValueError("Copied images failed verification")
        print("Verified exact-commit CI firmware:", args.target)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, TypeError, subprocess.CalledProcessError) as exc:
        print("Firmware reuse unavailable:", exc, file=sys.stderr)
        sys.exit(1)
