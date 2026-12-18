"""Firmware build evidence (not an authorization to skip a build).

The caller must supply a complete, verified input inventory and resolved
toolchain/dependency identity. Until that integration exists, keep building.
Fingerprints distinguish each PlatformIO environment and OTA branch.
"""
import hashlib
import json
import re
from pathlib import Path, PurePosixPath

SCHEMA = 1
OTA_BRANCHES = {"main", "merge-test", "test-branch"}
HEX = re.compile(r"[0-9a-f]{64}")
TARGET = re.compile(r"[A-Za-z0-9_]+")


def _canonical(value):
    return json.dumps(value, sort_keys=True, separators=(",", ":"),
                      ensure_ascii=True, allow_nan=False).encode("ascii")


def _digest(path):
    path = Path(path)
    if not path.is_file() or path.is_symlink():
        raise ValueError(f"Not a regular input file: {path}")
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def _relative_file(root, name):
    relative = PurePosixPath(name)
    if (relative.is_absolute() or not relative.parts or
            ".." in relative.parts or relative.as_posix() != name or
            "\\" in name):
        raise ValueError(f"Invalid relative path: {name}")
    root = Path(root).resolve(strict=True)
    path = root.joinpath(*relative.parts)
    if path.resolve(strict=True) != path:
        raise ValueError(f"Symlink in input path: {name}")
    return path


def fingerprint(root, inputs, *, target, ota_branch, toolchain):
    """Hash an explicit inventory of file bytes plus resolved build identity.

    Include source files, configs, generated inputs, scripts and libraries.
    'toolchain' maps non-file build inputs to resolved identity strings, not
    version ranges. The caller is responsible for inventory completeness.
    """
    if not isinstance(target, str) or not TARGET.fullmatch(target):
        raise ValueError("Invalid firmware target")
    if ota_branch not in OTA_BRANCHES:
        raise ValueError("Invalid OTA branch")
    if (not isinstance(toolchain, dict) or not toolchain or
            any(not isinstance(k, str) or not k or
                not isinstance(v, str) or not v for k, v in toolchain.items())):
        raise ValueError("Resolved toolchain identity required")
    paths = sorted(set(inputs))
    if not paths:
        raise ValueError("Empty build input inventory")
    identity = {
        "schema": SCHEMA, "target": target, "ota_branch": ota_branch,
        "toolchain": toolchain,
        "inputs": {p: _digest(_relative_file(root, p)) for p in paths},
    }
    return hashlib.sha256(_canonical(identity)).hexdigest()


def _image_names(target):
    if not isinstance(target, str) or not TARGET.fullmatch(target):
        raise ValueError("Invalid firmware target")
    return (target + "-full-0x0.bin", target + "-update.bin")


def manifest(images, *, target, build_fingerprint):
    """Produce evidence for both actual release payloads; never empty images."""
    if not isinstance(build_fingerprint, str) or not HEX.fullmatch(build_fingerprint):
        raise ValueError("Invalid fingerprint")
    files = {}
    for name in _image_names(target):
        path = _relative_file(images, name)
        digest = _digest(path)
        size = path.stat().st_size
        if size <= 0:
            raise ValueError(f"Empty image: {name}")
        files[name] = {"sha256": digest, "size": size}
    return {"schema": SCHEMA, "target": target,
            "fingerprint": build_fingerprint, "images": files}


def verify(images, record, *, target, expected_fingerprint):
    """Fail closed if either image or independently calculated identity differs.

    The evidence record itself must come from a trusted successful build.
    This checks integrity and identity, not provenance or bootability.
    """
    try:
        return _canonical(record) == _canonical(manifest(
            images, target=target, build_fingerprint=expected_fingerprint))
    except (OSError, ValueError, TypeError, RuntimeError):
        return False


if __name__ == "__main__":
    # Standalone regression suite; no PlatformIO or external dependencies.
    import tempfile
    import unittest

    class FingerprintTests(unittest.TestCase):
        def setUp(self):
            self.tmp = tempfile.TemporaryDirectory()
            self.addCleanup(self.tmp.cleanup)
            self.root = Path(self.tmp.name)
            (self.root / "a.h").write_bytes(b"alpha")
            (self.root / "b.cpp").write_bytes(b"beta")
            self.target = "cyd_strata"
            self.context = dict(target=self.target, ota_branch="main",
                                toolchain={"platformio": "6.2.0", "compiler": "abc"})
            for name in _image_names(self.target):
                (self.root / name).write_bytes(b"firmware")

        def fp(self, paths=("a.h", "b.cpp"), **changes):
            return fingerprint(self.root, paths, **(self.context | changes))

        def evidence(self):
            return manifest(self.root, target=self.target,
                            build_fingerprint=self.fp())

        def valid(self, record):
            return verify(self.root, record, target=self.target,
                          expected_fingerprint=self.fp())

        def test_order_independent(self):
            self.assertEqual(self.fp(), self.fp(("b.cpp", "a.h")))

        def test_input_change(self):
            before = self.fp()
            (self.root / "a.h").write_bytes(b"changed")
            self.assertNotEqual(before, self.fp())

        def test_inventory_change(self):
            self.assertNotEqual(self.fp(), self.fp(("a.h",)))

        def test_target_branch_toolchain(self):
            for context in ({"target": "cyd_strata_demo"},
                            {"ota_branch": "merge-test"},
                            {"ota_branch": "test-branch"},
                            {"toolchain": {"compiler": "xyz"}}):
                self.assertNotEqual(self.fp(), self.fp(**context))

        def test_invalid_input(self):
            for paths in ((), ("missing.h",), ("../outside.h",)):
                with self.assertRaises((ValueError, FileNotFoundError)):
                    self.fp(paths)
            (self.root / "link.h").symlink_to("a.h")
            with self.assertRaises(ValueError):
                self.fp(("link.h",))
            with self.assertRaises(ValueError):
                self.fp(toolchain={})

        def test_valid(self):
            self.assertTrue(self.valid(self.evidence()))

        def test_modified_images(self):
            for name in _image_names(self.target):
                with self.subTest(name=name):
                    record = self.evidence()
                    path = self.root / name
                    path.write_bytes(b"FIRMWARE")
                    self.assertFalse(self.valid(record))
                    path.write_bytes(b"firmware")

        def test_missing_or_empty_image(self):
            record = self.evidence()
            path = self.root / _image_names(self.target)[0]
            path.unlink()
            self.assertFalse(self.valid(record))
            path.touch()
            self.assertFalse(self.valid(record))

        def test_stale_record(self):
            record = self.evidence()
            (self.root / "a.h").write_bytes(b"changed")
            self.assertFalse(self.valid(record))

        def test_bad_record(self):
            for record in (None, {}, {"schema": 999}):
                self.assertFalse(self.valid(record))

    unittest.main()
