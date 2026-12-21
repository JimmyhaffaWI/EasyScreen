"""Portable, inspection-only EasyScreen archive-quality package contract v1.

Identical implementation in Pi and EXE repositories. No filesystem access,
network, executable content, application, staging or automatic trust.
"""
import hashlib
import hmac
import json
import re

KIND = "easyscreen-review-package"
FORMAT = 1
PURPOSE = "offline-archive-review"
MAX_BYTES = 64 * 1024
MAX_COUNT = 2**63 - 1
REPORT_FORMATS = {
    "easyscreen-learned": frozenset({1}),
    "easyscreen-radar-learning": frozenset({1}),
    "easyscreen-archive-export": frozenset({1}),
}
SUMMARY_KIND = "archive-quality-summary"
SUMMARY_FIELDS = ("stored_snapshots", "valid_snapshots", "receipt_linked_snapshots",
                  "metadata_consistent_snapshots")
VERSION_PATTERN = re.compile(r"[0-9]{1,9}\.[0-9]{1,9}\.[0-9]{1,9}(?:-[A-Za-z0-9][A-Za-z0-9.-]{0,31})?")
DIGEST_PATTERN = re.compile(r"[0-9a-f]{64}")


class PackageError(ValueError):
    """Malformed, unsupported or integrity-inconsistent inspection package."""


def _unique(pairs):
    obj = {}
    for key, value in pairs:
        if key in obj:
            raise PackageError("Duplicate JSON field")
        obj[key] = value
    return obj


def _no_constant(_):
    raise PackageError("Non-finite JSON value")


def _canonical(obj):
    try:
        return json.dumps(obj, sort_keys=True, separators=(",", ":"), allow_nan=False,
                          ensure_ascii=True).encode("utf-8")
    except (ValueError, TypeError, OverflowError, RecursionError) as exc:
        raise PackageError("Unserializable package") from exc


def _sha(obj):
    return hashlib.sha256(_canonical(obj)).hexdigest()


def _keys(obj, fields, label):
    if type(obj) is not dict or set(obj) != set(fields):
        raise PackageError("Invalid " + label + " fields")


def _count(value):
    return type(value) is int and 0 <= value <= MAX_COUNT


def _summary(data):
    _keys(data, SUMMARY_FIELDS, "summary")
    if not all(_count(data[k]) for k in SUMMARY_FIELDS):
        raise PackageError("Invalid summary count")
    values = [data[k] for k in SUMMARY_FIELDS]
    if any(a < b for a, b in zip(values, values[1:])):
        raise PackageError("Summary counts do not reconcile")


# Explicit version registries: future payload/report versions are new reviewed
# entries, never silently accepted and never interpreted as existing formats.
PAYLOAD_VALIDATORS = {(SUMMARY_KIND, 1): _summary}


def _report_formats(formats):
    if type(formats) is not list or not 1 <= len(formats) <= 16:
        raise PackageError("Invalid report-format list")
    seen = set()
    for item in formats:
        _keys(item, ("kind", "format"), "report format")
        kind, version = item["kind"], item["format"]
        if type(kind) is not str or type(version) is not int or version not in REPORT_FORMATS.get(kind, ()):
            raise PackageError("Unsupported report format")
        key = (kind, version)
        if key in seen:
            raise PackageError("Duplicate report format")
        seen.add(key)
    return seen


def _validate(package):
    _keys(package, ("kind", "format", "purpose", "producer", "report_formats", "payload",
                    "content_sha256"), "package")
    if package["kind"] != KIND or type(package["format"]) is not int or package["format"] != FORMAT:
        raise PackageError("Unsupported package format")
    if package["purpose"] != PURPOSE:
        raise PackageError("Unsupported package purpose")
    producer = package["producer"]
    _keys(producer, ("product", "version"), "producer")
    if producer["product"] != "easyscreen-intelligence-manager" or type(producer["version"]) is not str or not VERSION_PATTERN.fullmatch(producer["version"]):
        raise PackageError("Invalid producer metadata")
    formats = _report_formats(package["report_formats"])
    payload = package["payload"]
    _keys(payload, ("kind", "format", "data"), "payload")
    if type(payload["kind"]) is not str or type(payload["format"]) is not int:
        raise PackageError("Invalid payload type")
    validator = PAYLOAD_VALIDATORS.get((payload["kind"], payload["format"]))
    if validator is None:
        raise PackageError("Unsupported payload format")
    validator(payload["data"])
    if payload["kind"] == SUMMARY_KIND and payload["format"] == 1:
        # This first payload summarizes automatic archived snapshots only.
        if ("easyscreen-radar-learning", 1) not in formats:
            raise PackageError("Summary report format missing")
        expected = {("easyscreen-radar-learning", 1)}
        if payload["data"]["metadata_consistent_snapshots"]:
            expected.add(("easyscreen-archive-export", 1))
        if formats != expected:
            raise PackageError("Summary report-format metadata inconsistent")
    digest = package["content_sha256"]
    if type(digest) is not str or not DIGEST_PATTERN.fullmatch(digest):
        raise PackageError("Invalid package checksum")
    content = {k: v for k, v in package.items() if k != "content_sha256"}
    if not hmac.compare_digest(_sha(content), digest):
        raise PackageError("Package checksum mismatch")
    return package


def inspect_package(raw):
    """Return validated metadata only. Success never grants install authorization.

    Checks a bounded UTF-8 JSON document, exact supported schemas and a digest
    of every field except the digest itself. The checksum is recomputable by
    anyone: it establishes consistency, not origin, signatures or authenticity.
    """
    if type(raw) is not bytes or not 1 <= len(raw) <= MAX_BYTES:
        raise PackageError("Invalid package size or input type")
    try:
        package = json.loads(raw.decode("utf-8"), object_pairs_hook=_unique, parse_constant=_no_constant)
    except PackageError:
        raise
    except (ValueError, UnicodeError, RecursionError, OverflowError) as exc:
        raise PackageError("Invalid package JSON") from exc
    _validate(package)
    return {
        "kind": package["kind"], "format": package["format"], "purpose": package["purpose"],
        "producer": package["producer"], "report_formats": package["report_formats"],
        "payload_kind": package["payload"]["kind"], "payload_format": package["payload"]["format"],
        "summary": package["payload"]["data"], "content_sha256": package["content_sha256"],
        "integrity_consistent": True, "authenticated": False, "install_authorized": False,
    }


def build_summary_package(summary, producer_version):
    """Create deterministic, bounded review bytes; no report payloads or identifiers."""
    _summary(summary)
    formats = [{"kind": "easyscreen-radar-learning", "format": 1}]
    if summary["metadata_consistent_snapshots"]:
        formats.append({"kind": "easyscreen-archive-export", "format": 1})
    package = {
        "kind": KIND, "format": FORMAT, "purpose": PURPOSE,
        "producer": {"product": "easyscreen-intelligence-manager", "version": producer_version},
        "report_formats": formats,
        "payload": {"kind": SUMMARY_KIND, "format": 1, "data": dict(summary)},
    }
    package["content_sha256"] = _sha(package)
    raw = _canonical(package)
    inspect_package(raw)
    return raw
