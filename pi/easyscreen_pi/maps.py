"""The offline map and the places on it, kept on the USB flash drive.

Offline map: a state's part of Protomaps' daily OpenStreetMap build (https://build.protomaps.com/<YYYYMMDD>.pmtiles,
vector tiles, OpenStreetMap data under the ODbL), cut out by bounding box down to MAXZOOM and saved as <ST>.pmtiles.
Only the needed parts of the world file are downloaded (HTTP range requests): Wisconsin to zoom 14 is a few hundred MB.
Done once at home on Wi-Fi (phone page, Update tab); the phone draws it with protomaps-leaflet, served by the Pi.

Places: police stations (amenity=police) and mapped plate readers (surveillance:type=ALPR) for the state, from
OpenStreetMap via the Overpass API, saved as places-<ST>.json. The Pi doesn't alert on hits first heard next to a
police station (parked squads), and shows both on the map.
"""
import datetime, json, logging, math, os, tempfile, time, urllib.error, urllib.parse, urllib.request

from pmtiles.tile import deserialize_directory, deserialize_header, find_tile, zxy_to_tileid
from pmtiles.writer import Writer

from . import VERSION

log = logging.getLogger("maps")
BUILDS = "https://build.protomaps.com/%s.pmtiles"
NOMINATIM = "https://nominatim.openstreetmap.org/search"
OVERPASS = "https://overpass-api.de/api/interpreter"
OVERPASS_ENDPOINTS = (OVERPASS, "https://overpass.kumi.systems/api/interpreter")
MAXZOOM = 14
UA = {"User-Agent": "EasyScreen-PiBox/%s (+https://github.com/JimmyhaffaWI/EasyScreen)" % VERSION}
STATE_NAMES = {
    "AL": "Alabama", "AK": "Alaska", "AZ": "Arizona", "AR": "Arkansas", "CA": "California", "CO": "Colorado",
    "CT": "Connecticut", "DE": "Delaware", "DC": "District of Columbia", "FL": "Florida", "GA": "Georgia", "HI": "Hawaii",
    "ID": "Idaho", "IL": "Illinois", "IN": "Indiana", "IA": "Iowa", "KS": "Kansas", "KY": "Kentucky", "LA": "Louisiana",
    "ME": "Maine", "MD": "Maryland", "MA": "Massachusetts", "MI": "Michigan", "MN": "Minnesota", "MS": "Mississippi",
    "MO": "Missouri", "MT": "Montana", "NE": "Nebraska", "NV": "Nevada", "NH": "New Hampshire", "NJ": "New Jersey",
    "NM": "New Mexico", "NY": "New York", "NC": "North Carolina", "ND": "North Dakota", "OH": "Ohio", "OK": "Oklahoma",
    "OR": "Oregon", "PA": "Pennsylvania", "RI": "Rhode Island", "SC": "South Carolina", "SD": "South Dakota",
    "TN": "Tennessee", "TX": "Texas", "UT": "Utah", "VT": "Vermont", "VA": "Virginia", "WA": "Washington",
    "WV": "West Virginia", "WI": "Wisconsin", "WY": "Wyoming", "PR": "Puerto Rico"}


def _get(url, headers=None, timeout=60, method="GET"):
    h = dict(UA)
    h.update(headers or {})
    with urllib.request.urlopen(urllib.request.Request(url, headers=h, method=method), timeout=timeout) as r:
        if "Range" in h:
            # Never accidentally read the entire remote planet archive if Range was ignored.
            if r.status != 206:
                raise IOError("Map server did not honor the range request")
            start, end = map(int, h["Range"].split("=")[1].split("-"))
            return r.status, r.read(end - start + 2)
        return r.status, r.read()


def http_range(url):
    """fetch(offset, length) -> bytes, by HTTP range requests."""
    def fetch(offset, length):
        st, data = _get(url, {"Range": "bytes=%d-%d" % (offset, offset + length - 1)}, timeout=120)
        if st != 206 or len(data) != length:
            raise IOError("the map server doesn't do range requests (HTTP %d)" % st)
        return data
    return fetch


def latest_build(days=10, get=_get):
    """The newest Protomaps daily build URL (they keep the last few days)."""
    today = datetime.date.today()
    for d in range(days):
        url = BUILDS % (today - datetime.timedelta(days=d)).strftime("%Y%m%d")
        try:
            st, _ = get(url, {"Range": "bytes=0-126"}, timeout=30)
            if st == 206:
                return url
        except Exception:
            continue
    raise IOError("no recent Protomaps build found")


def state_bbox(state, get=_get):
    """(west, south, east, north) for a US state, from OpenStreetMap's Nominatim (one request)."""
    q = urllib.parse.urlencode({"state": STATE_NAMES[state], "country": "United States", "format": "json", "limit": 1})
    _st, data = get(NOMINATIM + "?" + q)
    r = json.loads(data)
    if not r:
        raise IOError("couldn't find %s's outline" % state)
    s, n, w, e = (float(x) for x in r[0]["boundingbox"])
    return w, s, e, n


def lonlat_tile(z, lon, lat):
    n = 1 << z
    x = int((lon + 180.0) / 360.0 * n)
    lat = max(-85.0511, min(85.0511, lat))
    y = int((1.0 - math.asinh(math.tan(math.radians(lat))) / math.pi) / 2.0 * n)
    return max(0, min(n - 1, x)), max(0, min(n - 1, y))


def tile_ids(bbox, minz, maxz):
    w, s, e, n = bbox
    for z in range(minz, maxz + 1):
        x0, y0 = lonlat_tile(z, w, n)
        x1, y1 = lonlat_tile(z, e, s)
        for x in range(x0, x1 + 1):
            for y in range(y0, y1 + 1):
                yield zxy_to_tileid(z, x, y)


def extract(fetch, bbox, out_path, maxzoom=MAXZOOM, progress=lambda done, total: None, gap=64 * 1024, chunk=8 << 20):
    """Cut bbox (to maxzoom) out of a remote PMTiles v3 archive (fetch(offset, length)) into out_path."""
    hdr = deserialize_header(fetch(0, 127))
    root = deserialize_directory(fetch(hdr["root_offset"], hdr["root_length"]))
    leaves = {}

    def lookup(tid):
        d = root
        for _ in range(4):
            e = find_tile(d, tid)
            if not e:
                return None
            if e.run_length:
                return e
            key = (e.offset, e.length)
            if key not in leaves:
                leaves[key] = deserialize_directory(fetch(hdr["leaf_directory_offset"] + e.offset, e.length))
            d = leaves[key]
        return None

    maxz = min(maxzoom, hdr["max_zoom"])
    want = sorted(set(tile_ids(bbox, hdr["min_zoom"], maxz)))
    entries = []                                     # (tile id, data offset, length)
    for tid in want:
        e = lookup(tid)
        if e:
            entries.append((tid, hdr["tile_data_offset"] + e.offset, e.length))
    if not entries:
        raise IOError("no map tiles in that area")
    total = len(entries)
    tmp = out_path + ".part"
    buf_start, buf = -1, b""
    with open(tmp, "wb") as f, tempfile.TemporaryFile(dir=os.path.dirname(os.path.abspath(out_path))) as tile_spool:
        wr = Writer(f)  # pinned pmtiles 3.8.2 uses its own TemporaryFile, by default on /tmp (RAM with overlay)
        wr.tile_f.close()
        wr.tile_f = tile_spool                          # keep the large tile spool on the same USB disk
        for i, (tid, off, ln) in enumerate(entries):
            if not (buf_start <= off and off + ln <= buf_start + len(buf)):
                end = off + ln                       # one request for this tile and the ones right after it
                for j in range(i + 1, total):
                    _t, o2, l2 = entries[j]
                    if o2 < off or o2 > end + gap or o2 + l2 - off > chunk:
                        break
                    end = max(end, o2 + l2)
                buf_start, buf = off, fetch(off, end - off)
            wr.write_tile(tid, buf[off - buf_start:off - buf_start + ln])
            if i % 500 == 0:
                progress(i, total)
        meta = {}
        if hdr.get("metadata_length"):
            raw = fetch(hdr["metadata_offset"], hdr["metadata_length"])
            try:
                import gzip
                meta = json.loads(gzip.decompress(raw) if raw[:2] == b"\x1f\x8b" else raw)
            except Exception:
                meta = {}
        meta["easyscreen"] = {"bbox": list(bbox), "maxzoom": maxz}
        w, s, e, n = bbox
        h = dict(hdr)
        h.update(min_zoom=hdr["min_zoom"], max_zoom=maxz, min_lon_e7=int(w * 1e7), min_lat_e7=int(s * 1e7),
                 max_lon_e7=int(e * 1e7), max_lat_e7=int(n * 1e7), center_zoom=min(8, maxz),
                 center_lon_e7=int((w + e) / 2 * 1e7), center_lat_e7=int((s + n) / 2 * 1e7))
        wr.finalize(h, meta)
        f.flush()
        os.fsync(f.fileno())
    if not valid_map(tmp):
        raise IOError("map archive did not pass validation")
    os.replace(tmp, out_path)
    progress(total, total)
    return total


def valid_map(path):
    """Check the archive header and declared data ranges, without loading the map into RAM."""
    try:
        with open(path, "rb") as f:
            h = deserialize_header(f.read(127))
            size = os.fstat(f.fileno()).st_size
        return bool(h["root_length"] and h["tile_data_length"] and
                    all(0 <= h[k + "_offset"] <= size and 0 <= h[k + "_length"] <= size - h[k + "_offset"]
                        for k in ("root", "metadata", "leaf_directory", "tile_data")))
    except (OSError, ValueError, KeyError, TypeError, IndexError):
        return False
    except Exception:  # malformed binary header (struct.error, invalid enums)
        return False


def fetch_places(state, get=None, say=lambda s: None, sleep=time.sleep):
    """Police stations and mapped plate readers in the state, from OpenStreetMap (Overpass API)."""
    get = get or _post
    q = ('[out:json][timeout:180];area["ISO3166-2"="US-%s"]->.a;'
         '(nwr["amenity"="police"](area.a);nwr["surveillance:type"="ALPR"](area.a););out center tags;' % state)
    body = urllib.parse.urlencode({"data": q}).encode()
    errors = []
    for attempt in range(2):
        for url in OVERPASS_ENDPOINTS:
            try:
                status, data = get(url, body)
                result = json.loads(data)
                if status != 200 or not isinstance(result.get("elements"), list) or result.get("remark"):
                    raise IOError("incomplete or invalid Overpass response")
                break
            except (OSError, ValueError, AttributeError) as e:
                errors.append("%s: %s" % (urllib.parse.urlparse(url).hostname, e))
                say("Location service unavailable: " + errors[-1])
        else:
            if attempt == 0:
                sleep(15)  # respect public service limits; one additional attempt, not an unbounded loop
                continue
            raise IOError("Location download failed. Retry locations only. " + "; ".join(errors[-2:]))
        break
    out = []
    for el in result["elements"]:
        lat = el.get("lat", el.get("center", {}).get("lat"))
        lon = el.get("lon", el.get("center", {}).get("lon"))
        if lat is None or lon is None:
            continue
        t = el.get("tags", {})
        kind = "police" if t.get("amenity") == "police" else "alpr"
        name = t.get("name") or t.get("operator") or t.get("manufacturer") or ("Police" if kind == "police" else "Plate reader")
        out.append({"k": kind, "lat": round(lat, 5), "lon": round(lon, 5), "name": name[:60]})
    return out


def _post(url, body):
    req = urllib.request.Request(url, data=body, headers=dict(UA, **{"Content-Type": "application/x-www-form-urlencoded"}))
    with urllib.request.urlopen(req, timeout=240) as r:
        return r.status, r.read()


def near_police(places, lat, lon, within_m=200):
    """The police station within within_m of (lat, lon), or None."""
    if lat is None:
        return None
    dlat = within_m / 111000.0
    for p in places:
        if p["k"] == "police" and abs(p["lat"] - lat) < dlat:
            dy = (p["lat"] - lat) * 111000.0
            dx = (p["lon"] - lon) * 111000.0 * math.cos(math.radians(lat))
            if dx * dx + dy * dy <= within_m * within_m:
                return p
    return None
