"""Optional archival export envelope; legacy format-1 payload stays unchanged."""
from datetime import datetime, timezone
import hashlib
import json


def archive_export_json(report):
    """Serialize exactly once on the Pi; JS must not round/reformat counters.

    Export time is a self-reported system-clock value, not a collection
    interval. The digest checks the payload, not sender authenticity. Do
    not emit device identifiers, locations or source/reset guesses.
    """
    encoded = json.dumps(report, sort_keys=True, separators=(",", ":"), allow_nan=False)
    envelope = {
        "kind": "easyscreen-archive-export", "format": 1, "data": report,
        "provenance": {
            "payload_sha256": hashlib.sha256(encoded.encode("utf-8")).hexdigest(),
            "exported_at_utc": datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
            "scope": "cumulative_privacy_filtered",
            "pattern_limit": 1000,
            "at_pattern_limit": len(report["patterns"]) == 1000,
        },
    }
    return json.dumps(envelope, sort_keys=True, indent=2, allow_nan=False)
