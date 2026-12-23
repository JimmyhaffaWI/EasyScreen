"""Public-safety radio channels for an area, from the FCC's license database (ULS, public domain).

Build (GitHub Actions does this monthly into pi/freqs/; a Pi can do it itself at home on Wi-Fi):
    python3 -m easyscreen_pi.freqs build --zip l_LMpriv.zip --out pi/freqs
The FCC's weekly "Land Mobile - Private" license file (https://data.fcc.gov/download/pub/uls/complete/l_LMpriv.zip) has,
pipe-delimited, one .dat per record type. Fields used (1-based, FCC "Public Access Database Definitions"):
    HD  5 call sign, 6 license status (A = active), 7 radio service code
    EN  6 entity type (L = licensee), 8 entity name
    LO  9 location number, 14 county, 15 state, 20-23 latitude d/m/s/N-S, 24-27 longitude d/m/s/E-W
    FR  7 location number, 9 class station code, 11 frequency assigned (MHz)
Kept: active licenses in the public-safety land-mobile services (SERVICES). What the Pi listens for is where the radios
in cars and hands transmit, so per frequency record:
    class MO... (mobile)                         the frequency as is
    class FB... (base / repeater) 851-869 MHz    minus 45 MHz (800 MHz pairing)
    class FB... (base / repeater) 769-775 MHz    plus 30 MHz (700 MHz narrowband pairing)
    anything else (control stations, fixed)      not used
A mobile record often has no coordinates of its own (an area of operation): it takes the license's first fixed site.

Output per state: <ST>.json.gz = {"built", "source", "names": [...], "rows": [[mhz, lat, lon, county, name_idx, svc,
police], ...]}. "police" is 1 when the licensee name says so (police, sheriff, patrol, ...). Shared county or state
systems (Dane County's DaneCom, WISCOM) are licensed to the county or state, not "police", so they come out as 0 and
show as public safety: the Pi still counts them, at a lower score.
"""
import argparse, gzip, zlib, io, json, math, os, re, sys, time, zipfile

SERVICES = {"PW", "YW", "GE", "GF", "GP", "YE", "YF", "YP", "SG", "SY", "SL", "QM"}
POLICE_RE = re.compile(r"POLICE|SHERIFF|PATROL|LAW ENF|TROOPER|MARSHAL|CONSTABLE|PUBLIC SAFETY|CORRECTIONS|CAPITOL POL",
                       re.I)
STATES = ("AL AK AZ AR CA CO CT DE DC FL GA HI ID IL IN IA KS KY LA ME MD MA MI MN MS MO MT NE NV NH NJ NM NY NC ND OH "
          "OK OR PA RI SC SD TN TX UT VT VA WA WV WI WY PR").split()


def _dms(d, m, s, hemi):
    try:
        v = float(d or 0) + float(m or 0) / 60 + float(s or 0) / 3600
    except ValueError:
        return None
    if not v or not math.isfinite(v):
        return None
    return -v if hemi in ("S", "W") else v


def mobile_tx(mhz, cls):
    """Where a radio transmits, for one frequency record (None: not a radio's transmit frequency)."""
    cls = (cls or "").upper()
    if cls.startswith("MO"):
        return mhz
    if cls.startswith("FB"):
        if 851.0 <= mhz < 869.0:
            return round(mhz - 45.0, 5)
        if 769.0 <= mhz < 776.0:
            return round(mhz + 30.0, 5)
    return None


NOT_POLICE_RE = re.compile(r"\bFIRE\b|\bEMS\b|AMBULANCE|RESCUE|SKI PATROL|SCHOOL|HOSPITAL", re.I)


def car_inputs(vhf):
    """VHF frequencies that look like the car side of a repeater or trunked system: [(mhz, lat, lon, county, state)].

    VHF has no standard tower-to-car offset, so this goes by what a licensee lists: a frequency it uses for trunked
    mobiles (MO8) or control stations (FX1) but never for its own towers (FB), plus its other mobile-only frequencies
    within 100 kHz of one of those. An inference from station classes, not something the license states."""
    for name, recs in vhf.items():
        if NOT_POLICE_RE.search(name):
            continue
        base = {m for m, c, _ in recs if c.startswith("FB")}
        keys = {m for m, c, _ in recs if c in ("MO8", "FX1") and m not in base}
        for mhz, cls, v in recs:
            if v and cls.startswith(("MO", "FX1")) and mhz not in base and any(abs(mhz - k) <= 0.1 for k in keys):
                yield mhz, v[0], v[1], v[2], v[3]


def _lines(z, name):
    for n in z.namelist():
        if n.upper().endswith(name):
            with z.open(n) as f:
                for raw in io.TextIOWrapper(f, encoding="latin-1", newline=""):
                    yield raw.rstrip("\r\n").split("|")
            return


def build(zip_path, out_dir, states=None, log=print):
    z = zipfile.ZipFile(zip_path)
    lic = {}                                        # unique system id -> service code
    for f in _lines(z, "HD.DAT"):
        if len(f) > 6 and f[5] == "A" and f[6] in SERVICES:
            lic[f[1]] = f[6]
    log("active public-safety licenses: %d" % len(lic))
    names = {}
    for f in _lines(z, "EN.DAT"):
        if len(f) > 7 and f[1] in lic and (f[5] in ("L", "") or f[1] not in names):
            names[f[1]] = f[7].strip()
    locs, first = {}, {}                            # (usi, loc no) -> (lat, lon, county, state); usi -> first fixed site
    for f in _lines(z, "LO.DAT"):
        if len(f) > 26 and f[1] in lic:
            lat, lon = _dms(f[19], f[20], f[21], f[22]), _dms(f[23], f[24], f[25], f[26])
            st = f[14].strip().upper()
            if not st:
                continue
            v = (lat, lon, f[13].strip().title(), st)
            locs[(f[1], f[8])] = v
            if lat is not None and lon is not None and f[1] not in first:
                first[f[1]] = v
    out = {}                                        # state -> {(mhz, lat, lon): row}
    vhf = {}                                        # licensee -> [(mhz, class, location or None)]
    for f in _lines(z, "FR.DAT"):
        if len(f) <= 10 or f[1] not in lic:
            continue
        try:
            mhz = float(f[10])
        except ValueError:
            continue
        if not math.isfinite(mhz) or mhz <= 0:
            continue
        v = locs.get((f[1], f[6]))
        if not v or v[0] is None or v[1] is None:
            v = first.get(f[1]) or v
        if v and (v[0] is None or v[1] is None):
            v = None
        if 136.0 <= mhz < 174.0:
            vhf.setdefault(names.get(f[1]) or f[1], []).append((round(mhz, 5), f[8].upper(), v))
        tx = mobile_tx(mhz, f[8])
        if tx is None or not v:
            continue
        lat, lon, county, st = v
        if states and st not in states:
            continue
        name = names.get(f[1], "")
        row = [round(tx, 5), round(lat, 4), round(lon, 4), county, name, lic[f[1]], 1 if POLICE_RE.search(name) else 0]
        out.setdefault(st, {})[(row[0], row[1], row[2])] = row
    inputs = {}                                     # state -> {(mhz, lat, lon, county)}
    for mhz, lat, lon, county, st in car_inputs(vhf):
        if st in out:
            inputs.setdefault(st, set()).add((mhz, round(lat, 4), round(lon, 4), county))
    os.makedirs(out_dir, exist_ok=True)
    built = time.strftime("%Y-%m-%d")
    for st, rows in sorted(out.items()):
        nm = sorted({r[4] for r in rows.values()})
        idx = {n: i for i, n in enumerate(nm)}
        data = {"built": built, "source": "FCC ULS l_LMpriv (public domain)", "state": st, "names": nm,
                "rows": sorted([r[0], r[1], r[2], r[3], idx[r[4]], r[5], r[6]] for r in rows.values()),
                "inputs": sorted(list(i) for i in inputs.get(st, ()))}
        raw = json.dumps(data, separators=(",", ":")).encode()
        with open(os.path.join(out_dir, st + ".json.gz"), "wb") as fh, gzip.GzipFile(fileobj=fh, mode="wb", mtime=0) as g:
            g.write(raw)                                # mtime 0: the same data gives the same file
        log("%s: %d channels from %d licensees" % (st, len(rows), len(nm)))
    # Which state files cover a GPS position: each state's extent (from its transmitter sites).
    index = {st: [min(r[1] for r in rows.values()), min(r[2] for r in rows.values()),
                  max(r[1] for r in rows.values()), max(r[2] for r in rows.values())] for st, rows in out.items()}
    with open(os.path.join(out_dir, "index.json"), "w") as f:
        json.dump({"built": built, "states": index}, f, separators=(",", ":"), sort_keys=True)
    return out


def states_near(freqs_dir, lat, lon, radius_km):
    """State files whose extent, grown by radius_km, holds the position (two or three near a border)."""
    try:
        with open(os.path.join(freqs_dir, "index.json")) as f:
            idx = json.load(f)["states"]
    except (OSError, ValueError, KeyError):
        return []
    dlat = radius_km / 111.0
    dlon = radius_km / max(1.0, 111.0 * math.cos(lat * math.pi / 180))
    return sorted(st for st, (a, b, c, d) in idx.items() if a - dlat <= lat <= c + dlat and b - dlon <= lon <= d + dlon)


# ---------------------------------------------------------------- using it on the Pi
def load(freqs_dir, state):
    p = os.path.join(freqs_dir, state.upper() + ".json.gz")
    try:
        with gzip.open(p, "rt", encoding="utf-8") as g:
            return json.load(g)
    except (OSError, ValueError, EOFError, zlib.error):     # cut short or damaged: same as missing
        return None


def km(lat1, lon1, lat2, lon2):
    r = math.pi / 180
    a = math.sin((lat2 - lat1) * r / 2) ** 2 + math.cos(lat1 * r) * math.cos(lat2 * r) * math.sin((lon2 - lon1) * r / 2) ** 2
    return 12742 * math.asin(math.sqrt(min(1.0, a)))


def select(data, counties=None, center=None, radius_km=40.0, police_only=False):
    """Channels for an area: by county names (manual) or within radius_km of center=(lat, lon) (GPS).
    Returns {mhz: police (0/1)} (police wins when a channel is listed both ways)."""
    if not data:
        return {}
    want = {c.strip().lower().replace(" county", "") for c in (counties or []) if c.strip()}
    got = {}
    for mhz, lat, lon, county, _n, _svc, police in data["rows"]:
        if police_only and not police:
            continue
        if center is not None:
            if km(center[0], center[1], lat, lon) > radius_km:
                continue
        elif want and county.lower().replace(" county", "") not in want:
            continue
        got[mhz] = max(got.get(mhz, 0), police)
    return got


def select_inputs(data, counties=None, center=None, radius_km=40.0):
    """The VHF car-radio frequencies (car_inputs) for an area, as select() picks channels: a set of MHz."""
    want = {c.strip().lower().replace(" county", "") for c in (counties or []) if c.strip()}
    got = set()
    for mhz, lat, lon, county in (data or {}).get("inputs", ()):
        if center is not None:
            if km(center[0], center[1], lat, lon) > radius_km:
                continue
        elif want and county.lower().replace(" county", "") not in want:
            continue
        got.add(mhz)
    return got


GROUPS = (("vhf", 136.0, 174.0), ("uhf", 380.0, 512.0), ("800", 776.0, 825.0))


def local_bands(chans, Band):
    """Band objects (config.Band) for the selected channels: per group (VHF, UHF, 700/800) and police / other."""
    bands = []
    for g, lo, hi in GROUPS:
        for police in (1, 0):
            ch = sorted(f for f, p in chans.items() if lo <= f < hi and p == police)
            if not ch:
                continue
            sec = {"cat": "P" if police else "E", "score": "60" if police else "45",
                   "rule": ("Local police radio TX" if police else "Local public-safety radio TX") + (" (%s)" % g.upper()),
                   "channels": ", ".join("%.5f" % f for f in ch), "min_width_khz": "6", "confirm": "1"}
            bands.append(Band("local_%s_%s" % (g, "p" if police else "e"), sec))
    return bands


def summary(chans):
    out = []
    for g, lo, hi in GROUPS:
        p = sum(1 for f, x in chans.items() if lo <= f < hi and x)
        e = sum(1 for f, x in chans.items() if lo <= f < hi and not x)
        if p or e:
            out.append("%s: %d police, %d other public safety" % (g.upper(), p, e))
    return "; ".join(out) or "no channels"


def main(argv=None):
    ap = argparse.ArgumentParser(prog="easyscreen-pi freqs")
    sub = ap.add_subparsers(dest="cmd", required=True)
    b = sub.add_parser("build", help="build per-state files from the FCC's l_LMpriv.zip")
    b.add_argument("--zip", required=True)
    b.add_argument("--out", required=True)
    b.add_argument("--state", action="append", help="only these states (repeat); default all")
    a = ap.parse_args(argv)
    if a.cmd == "build":
        build(a.zip, a.out, set(s.upper() for s in a.state) if a.state else None)


if __name__ == "__main__":
    main()
