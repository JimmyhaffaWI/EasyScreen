"""The Spotter line protocol (docs/SPOTTER.md), as the display reads it (src/core/spotter_link.h).

  I|fw|label|pos|schema                          hello: who is talking
  H|proto|id|cat|score|best|rssi|rule|name       a hit (new, refreshed every 10 s, or closer by 6 dB)
  G|proto|id                                     a hit is gone
  S|uptime|ble/s|wifi/s|tracked                  status, every 30 s
  N|ip|wifi name                                 the Pi box's network (its phone page address), on change
  U|proto|addr|rssi|pub|company|uuid16s|name     a strong device that matched no rule (Spotter -> Pi only, for learning)
  O|state|text                                   Pi update: ? offer, R installing, D done, E failed, - none
  # text                                         a note (never sent to the display)

proto: b Bluetooth, w Wi-Fi, r radio (the Pi box's SDR). cat: P police, R road camera, F fleet router, C camera,
L Band 14 (LTE). best >= 70 is an alert on its own. The display keeps at most 11 characters of fw, 15 of label,
9 of pos, 17 of id, 40 of rule and 24 of name.
"""

SERVICE_UUID = "e5c0a000-7d3b-4c6e-9e1d-53706f747472"
CHAR_UUID = "e5c0a001-7d3b-4c6e-9e1d-53706f747472"
ALERT_BEST = 70


def clean(s, n):
    """A field value: no '|' or control characters, at most n characters."""
    s = "".join(" " if c == "|" or ord(c) < 0x20 or ord(c) > 0x7E else c for c in str(s))
    return s[:n]


def hello(fw, label, pos, schema):
    return "I|%s|%s|%s|%s" % (clean(fw, 11), clean(label, 15), clean(pos, 9), clean(schema, 4))


def hit(proto, ident, cat, score, best, rssi, rule, name="", tag=""):
    """tag: what the display shows for an alert, like a laser gun's name ("Body cam", "Router + Ka"); at most 14 chars."""
    rssi = max(-127, min(0, int(rssi)))
    line = "H|%s|%s|%s|%d|%d|%d|%s|%s" % (proto, clean(ident, 17), cat, int(score), int(best), rssi, clean(rule, 40), clean(name, 24))
    return line + "|" + clean(tag, 14) if tag else line


# The display's short name for a hit (tag_for): the first rule-text match wins.
TAG_WORDS = [
    (("learned",), "Learned"),
    (("community:",), "Community"),
    (("body cam", "body 2", "body 3", "body 4", "bwc", "bodyworn", "vievu", "wolfcom", "reveal media", "firstvu"), "Body cam"),
    (("taser",), "Taser"),
    (("signal trigger",), "Axon Signal"),
    (("flock",), "Flock cam"),
    (("plate", "alpr", "elsag", "genetec", "perceptics", "neology"), "Plate cam"),
    (("traffic enforcement", "gatso", "redflex", "jenoptik", "sensys"), "Traffic cam"),
    (("radar",), "Police radar"),
    (("watchguard", "mobile-vision", "digital ally", "pro-vision"), "In-car cam"),
    (("lightbar", "siren"), "Lightbar"),
    (("dock",), "Car dock"),
    (("router", "hotspot"), "Router"),
    (("band 14", "firstnet"), "Band 14"),
    (("radio",), "Radio"),
    (("axon",), "Axon gear"),
    (("camera",), "Camera"),
]
CAT_TAG = {"P": "Police gear", "R": "Plate cam", "F": "Router", "C": "Camera", "L": "Band 14", "E": "PS radio"}


def tag_for(cat, rule, name=""):
    low = ("%s %s" % (rule, name)).lower()
    if cat == "E":
        return "PS radio"
    for words, tag in TAG_WORDS:
        if any(w in low for w in words):
            return tag
    return CAT_TAG.get(cat, "Device")


def gone(proto, ident):
    return "G|%s|%s" % (proto, clean(ident, 17))


def status(uptime, ble, wifi, tracked):
    return "S|%d|%d|%d|%d" % (uptime, ble, wifi, tracked)


def health(down_names):
    """W|<how many inputs are down>|<their names, comma separated>: the display marks "+PI ?" while any is down."""
    names = ",".join(clean(n, 16).replace(",", " ") for n in down_names)
    return "W|%d|%s" % (len(down_names), clean(names, 60))


def update(state, text):
    return "O|%s|%s" % (state or "-", clean(text, 40))


def net(ip, ssid):
    return "N|%s|%s" % (clean(ip, 15), clean(ssid, 32))


def parse(line):
    """(kind, fields) for a protocol line, or (None, None). kind is "I", "H", "G", "S" or "#"."""
    line = line.strip()
    if not line:
        return None, None
    if line[0] == "#":
        return "#", [line[1:].strip()]
    f = line.split("|")
    need = {"I": 4, "H": 9, "G": 3, "S": 5, "U": 8}.get(f[0])
    if need is None or len(f) < need:
        return None, None
    if f[0] == "H" and len(f) > 9:                     # a name with '|' in it: keep it whole
        f = f[:8] + ["|".join(f[8:])]
    if f[0] == "U" and len(f) > 8:
        f = f[:7] + ["|".join(f[7:])]
    return f[0], f
