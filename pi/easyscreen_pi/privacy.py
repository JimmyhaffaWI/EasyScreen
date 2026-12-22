"""Last check on anything about to leave the Pi, after the field filtering that builds each report."""
import re

CONSENT_VERSION = 1     # docs/SHARING_CONSENT.md: raise it whenever the contributor text changes
_PRIVATE = re.compile(
    r"[^@\s]+@[^@\s]+\.[A-Za-z]{2,}"                  # email address
    r"|(?<![0-9A-Fa-f])(?:[0-9A-Fa-f]{2}[:-]){5}[0-9A-Fa-f]{2}(?![0-9A-Fa-f:-])"   # Bluetooth / Wi-Fi address
    r"|\b(?:\d{1,3}\.){3}\d{1,3}\b"                     # IP address
    r"|-?\b\d{1,3}\.\d{4,}\b")                           # coordinate


def _private(value):
    if isinstance(value, str):
        return bool(_PRIVATE.search(value))
    if isinstance(value, dict):
        return any(_private(v) for v in value.values())
    if isinstance(value, (list, tuple)):
        return any(_private(v) for v in value)
    return False


def safe_rows(rows):
    """The rows with nothing that looks like an address, email or coordinate in them; the others are left out."""
    return [r for r in rows if not _private(r)]
