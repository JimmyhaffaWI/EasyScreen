// r8_protocol.h
// Parser for the Uniden R8 / R8W BLE text protocol.
// Pure C++ (no Arduino dependencies) so it can be unit-tested on a PC.
//
// Protocol reference: https://github.com/JeremyWhittaker/unidenr8_bluetooth/blob/main/docs/PROTOCOL.md
//
//   Telemetry (notifies ~1/s):  "12.1&0&W,0,193,C&0&12&D&D"
//       f0 voltage | f1 camera warning ("0" or "SPEEDCAM,<ft>,<limit>"; other kinds shown as sent, see camLabel)
//       f2 "heading,speed,altitude,status" | f3..f6 undecoded
//   Alerts (notifies on change, full snapshot): "1,00,KA,3,33,33.7850,R,1&0&0&0"
//       slots separated by '&'; each slot is "0" (empty) or
//       active,id,band,strength(1-8),rawSignal,freqOrLaserId,direction(F/S/R),mute
#pragma once

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace r8 {

static const char* const UUID_DATA_SERVICE = "18424398-7cbc-11e9-8f9e-2a86e4085a59";
static const char* const UUID_TELEMETRY    = "6c290d2e-1c03-aca1-ab48-a9b908bae79e";
static const char* const UUID_ALERTS       = "6eb675ab-8bd1-1b9a-7444-621e52ec6823";

// ---------------------------------------------------------------- helpers
inline std::vector<std::string> split(const std::string& s, char sep) {
  std::vector<std::string> out;
  std::string cur;
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == sep) { out.push_back(cur); cur.clear(); }
    else cur.push_back(s[i]);
  }
  out.push_back(cur);
  return out;
}

// Strip NULs, CR/LF and surrounding spaces.
inline std::string cleanup(const std::string& in) {
  size_t b = 0, e = in.size();
  while (e > b && (in[e - 1] == '\0' || in[e - 1] == '\r' || in[e - 1] == '\n' || in[e - 1] == ' ')) e--;
  while (b < e && in[b] == ' ') b++;
  return in.substr(b, e - b);
}

inline bool toInt(const std::string& s, int& out) {
  if (s.empty() || s.size() > 9) return false;
  size_t i = (s[0] == '-') ? 1 : 0;
  if (i >= s.size()) return false;
  for (size_t j = i; j < s.size(); j++)
    if (!isdigit((unsigned char)s[j])) return false;
  out = atoi(s.c_str());
  return true;
}

inline bool toFloat(const std::string& s, float& out) {
  if (s.empty() || s.size() > 12) return false;
  bool digit = false;
  for (size_t j = 0; j < s.size(); j++) {
    char c = s[j];
    if (isdigit((unsigned char)c)) digit = true;
    else if (c != '.' && !(c == '-' && j == 0)) return false;   // rejects nan/inf/hex/exponents
  }
  if (!digit) return false;
  char* end = nullptr;
  double d = strtod(s.c_str(), &end);
  if (end == s.c_str() || *end != '\0') return false;
  out = (float)d;
  return true;
}

inline std::string upper(const std::string& s) {
  std::string o = s;
  for (size_t i = 0; i < o.size(); i++) o[i] = (char)toupper((unsigned char)o[i]);
  return o;
}

inline bool isCompass(const std::string& s) {
  static const char* const pts[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
  for (size_t i = 0; i < 8; i++) if (s == pts[i]) return true;
  return false;
}

inline bool isKindName(const std::string& s) {
  if (s.empty() || s.size() > 12) return false;
  if (s[0] < 'A' || s[0] > 'Z') return false;
  for (size_t i = 0; i < s.size(); i++) if (!((s[i] >= 'A' && s[i] <= 'Z') || (s[i] >= '0' && s[i] <= '9') || s[i] == '_')) return false;
  return true;
}

// Camera warning kind (telemetry field 1) as a short label for the screen. Kinds we know get their own words; any other
// kind is shown as the detector sent it, so a new camera type is still readable. Empty (unreadable field): "CAMERA".
inline std::string camLabel(const std::string& kind) {
  if (kind.empty()) return "CAMERA";
  if (kind == "SPEEDCAM") return "SPEED CAM";
  if (kind == "REDLIGHT" || kind == "RLCAM" || kind == "REDLIGHTCAM") return "RED LIGHT";
  if (kind == "REDSPEED" || kind == "RLSPEED" || kind == "RLSPDCAM") return "RED+SPEED";
  return kind;
}

// Raw speed is kept unchanged; convert only when source and target units differ.
inline int convertSpeed(int raw, bool sourceKmh, bool targetKmh) {
  if (sourceKmh == targetKmh) return raw;
  return targetKmh ? (int)lroundf(raw * 1.609344f) : (int)lroundf(raw / 1.609344f);
}
inline int displaySpeed(int raw, bool kmh) { return convertSpeed(raw, false, kmh); }

// The reported R8 (not R8W) metric reading follows the detector's selected unit.
// Match its exact model or advertised R8@xx name, not the other R8-family models.
inline bool nameIsR8(const std::string& n) {
  return n.size() >= 2 && toupper((unsigned char)n[0]) == 'R' && n[1] == '8' &&
         (n.size() == 2 || n[2] == '@');
}

// ---------------------------------------------------------------- telemetry
struct Telemetry {
  bool hasVoltage = false;  float voltage = 0;
  bool camActive = false;   std::string camKind;  int camDistFt = -1;  int camLimit = -1;
  bool hasHeading = false;  std::string heading;                 // N, NE, ... NW
  bool hasSpeed = false;    int speed = 0;                       // raw wire token; units depend on detector and settings
  bool hasAltitude = false; int altitude = 0;                    // feet (only with a GPS fix)
  bool gpsLocked = false;
  int warn = 0;             // DS1 warning token: 0 none, 1 OVERSPEED, 2 LOWBATT (parsed, not shown yet)
  int scanCount = -1;       // DS1 scan count token, -1 absent (parsed, not shown yet)
};

// Returns false if the packet is too short to be telemetry (R8W sends 7 fields; shorter packets from other models are
// accepted and whatever is present is used).
inline bool parseTelemetry(const std::string& raw, Telemetry& t) {
  t = Telemetry();
  std::vector<std::string> f = split(cleanup(raw), '&');
  if (f.size() < 3) return false;

  float v;
  if (toFloat(f[0], v) && v > 0 && v < 40) { t.hasVoltage = true; t.voltage = v; }

  if (!f[1].empty() && f[1] != "0") {
    t.camActive = true;
    std::vector<std::string> p = split(f[1], ',');
    // "SPEEDCAM,<ft>,<limit>". A kind with no distance or no limit (other models, other camera types) still shows the
    // kind; only the parts that read as numbers are used.
    int d, lim;
    if (p.size() >= 1 && p.size() <= 3 && isKindName(p[0])) {
      t.camKind = p[0];
      if (p.size() >= 2 && toInt(p[1], d) && d >= 0 && d < 100000) t.camDistFt = d;
      if (p.size() >= 3 && toInt(p[2], lim) && lim > 0 && lim < 200) t.camLimit = lim;
    }
  }

  std::vector<std::string> g = split(f[2], ',');
  if (g.size() == 4) {
    // Without a fix (status not "C") the R8W sends 0,0,0 placeholders, e.g. "0,0,0,D". Show "---" like the
    // detector does, not a fake 0 mph.
    t.gpsLocked = (g[3] == "C");
    if (t.gpsLocked && isCompass(g[0])) { t.hasHeading = true; t.heading = g[0]; }
    int sp;
    if (t.gpsLocked && toInt(g[1], sp) && sp >= 0 && sp < 300) { t.hasSpeed = true; t.speed = sp; }
    int al;
    if (t.gpsLocked && toInt(g[2], al) && al > -2000 && al < 30000) { t.hasAltitude = true; t.altitude = al; }
  }
  return true;
}

// ---------------------------------------------------------------- alerts
struct Alert {
  std::string band;          // upper-case: X K KA "K POP" "KA POP" LASER MRCD MRCT RT3 RT4
  int strength = 0;          // 1..8
  bool hasFreq = false;  float freqGhz = 0;
  int laserId = -1;
  int laserRate = 0;         // laser gun pulse rate when the detector sends one (Cobra RAD 700i), 0 = none
  bool lockedOut = false;    // Escort family: band byte bit 5 clear on X / K / Ka = locked out on the detector (esc::bandLockedOut)
  std::string freqStr;       // field 5 as sent ("24.1500"), used for the lock-out command
  char dir = 'F';            // F / S / R, or N = none (models without direction, e.g. R4)
  bool muted = false;
  int muteVal = -1;          // mute field from the detector (muted = 2..6), -1 if absent (R9W: its 5 read as 3, see parseAlerts)
  int muteRaw = -1;          // the mute field as sent (field 8), for the log
  int slot = -1;             // slot index in the packet (R9W: 0-3 front group, 4-7 rear group)
  int alertId = 0;          // field 1 (hex). Laser with jammers: 02 = jamming, 01 = not jamming
  bool hasRcv = false;       // field 8, only sent when laser jammers are connected
  int rcv = 0;               // 0 = armed, -1 = receive only (disarmed until re-armed), >0 = seconds left (assumed)
};

struct AlertSnapshot {
  bool ok = false;           // false if any slot could not be read
  std::vector<Alert> alerts;
  int merged = 0;            // R9W: slots folded into another copy of the same signal
};

// Uniden R9W by its advertised name ("R9W", "r9w..."). Not the R9 (non-W), not the R8 series.
inline bool nameIsR9W(const std::string& n) {
  return n.size() >= 3 && toupper((unsigned char)n[0]) == 'R' && n[1] == '9' && toupper((unsigned char)n[2]) == 'W';
}

// R9W duplicate rule for two alerts from the same packet: one signal if same band and
//   laser: same gun id;
//   X / K / Ka: different slot groups (front 0-3, rear 4-7) within 1 MHz, or the same group at exactly the same frequency.
// Door openers a couple of MHz apart in one group stay separate.
inline bool r9wSameSignal(const Alert& x, const Alert& y) {
  if (x.band != y.band) return false;
  if (x.band == "LASER") return x.laserId >= 0 && x.laserId == y.laserId;
  if (!x.hasFreq || !y.hasFreq) return false;
  const float df = fabsf(x.freqGhz - y.freqGhz);
  if ((x.slot / 4) != (y.slot / 4)) return df < 0.00105f;   // 1 MHz, float slack
  return df < 0.00005f;                                       // 4 decimals sent: exactly the same
}
// Rank of a mute state for the merge: locked out (3 / 4) over muted (2 / 6) over not muted.
inline int muteRank(int m) { return (m == 3 || m == 4) ? 2 : (m >= 2 && m <= 6) ? 1 : 0; }

inline bool isKnownBand(const std::string& b) {
  static const char* const bands[] = {"X", "K", "KA", "K POP", "KA POP", "LASER", "MRCD", "MRCT", "RT3", "RT4", "GATSO"};
  for (size_t i = 0; i < sizeof bands / sizeof bands[0]; i++) if (b == bands[i]) return true;
  return false;
}

// A band name we don't know but can still show as sent (a new photo radar type, say): letters, digits and spaces,
// starting with a letter, at most 10 characters. Anything else is treated as an unreadable slot.
inline bool isBandCode(const std::string& b) {
  if (b.empty() || b.size() > 10 || b[0] < 'A' || b[0] > 'Z') return false;
  for (char c : b) if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == ' ')) return false;
  return true;
}

// Photo enforcement radar (speed / red light cameras), every detector's names: Uniden and DS1 (MRCD MRCT RT3 RT4
// GATSO), Escort (MRCD MRCT GATSO ROBOT STRELKA), Valentine One 4.1037+ (MRCT DS3D "DS3D HD" HALO NK7 EKIN RT4, or
// "PHOTO n" for a type number it doesn't name).
inline bool isPhotoBand(const std::string& b) {
  static const char* const t[] = {"MRCD", "MRCT", "RT3", "RT4", "GATSO", "ROBOT", "STRELKA", "DS3D", "DS3D HD", "HALO", "NK7", "EKIN"};
  for (size_t i = 0; i < sizeof t / sizeof t[0]; i++) if (b == t[i]) return true;
  return b.compare(0, 5, "PHOTO") == 0;
}

inline bool isFreqBand(const std::string& b) {
  return b == "X" || b == "K" || b == "KA" || b == "K POP" || b == "KA POP";
}

// R9W only: it sends eight slots (front group 0-3, rear group 4-7) and one signal shows up in both groups, sometimes
// twice in one group, with different mute values. Copies (r9wSameSignal) become one alert: the strongest copy's
// strength and direction (first wins ties), the mute state of the copy ranked highest (muteRank), jamming / receive
// mode if any laser copy has it. A slot only joins a group of copies if every copy already there from its own slot
// group is the same signal, so a rear copy near two door openers can't chain them into one.
inline void r9wMerge(AlertSnapshot& s) {
  std::vector<std::vector<Alert>> sig;
  for (const Alert& y : s.alerts) {
    bool placed = false;
    for (auto& c : sig) {
      bool any = false, clash = false;
      for (const Alert& m : c) {
        const bool same = r9wSameSignal(m, y);
        any = any || same;
        if (!same && m.band == y.band && m.slot / 4 == y.slot / 4) clash = true;
      }
      if (any && !clash) { c.push_back(y); placed = true; s.merged++; break; }
    }
    if (!placed) sig.push_back(std::vector<Alert>(1, y));
  }
  if (!s.merged) return;
  std::vector<Alert> out;
  for (const auto& c : sig) {
    size_t b = 0, mu = 0;
    for (size_t k = 1; k < c.size(); k++) {
      if (c[k].strength > c[b].strength) b = k;
      if (muteRank(c[k].muteVal) > muteRank(c[mu].muteVal)) mu = k;
    }
    if (muteRank(c[b].muteVal) == muteRank(c[mu].muteVal)) mu = b;
    Alert a = c[b];
    a.muteVal = c[mu].muteVal; a.muteRaw = c[mu].muteRaw; a.muted = c[mu].muted;
    if (a.band == "LASER") for (const Alert& m : c) {
      if (m.alertId == 2) a.alertId = 2;
      if (!a.hasRcv && m.hasRcv) { a.hasRcv = true; a.rcv = m.rcv; }
    }
    out.push_back(a);
  }
  s.alerts.swap(out);
}

// Returns true only if every slot was readable. On false, the caller should keep
// showing the previous snapshot rather than treat the failure as "all clear".
// r9w: the detector is an R9W (nameIsR9W): field 8 value 5 is read as Mute Memory (3), copies are merged (r9wMerge).
inline bool parseAlerts(const std::string& raw, AlertSnapshot& out, bool r9w = false) {
  out = AlertSnapshot();
  std::string s = cleanup(raw);
  if (s.empty()) return false;
  bool ok = true;
  std::vector<std::string> slots = split(s, '&');
  for (size_t i = 0; i < slots.size(); i++) {
    const std::string& seg = slots[i];
    if (seg == "0") continue;                       // empty slot
    std::vector<std::string> f = split(seg, ',');
    if (f.size() < 6 || f[0] != "1") { ok = false; continue; }

    Alert a;
    a.band = upper(f[2]);
    if (a.band == "GT3") a.band = "RT3";            // Gatso RT3 / RT4 under their other spelling
    else if (a.band == "GT4") a.band = "RT4";
    else if (a.band == "POP") {                     // POP alone: K or Ka by the frequency
      float pf = 0;
      if (f.size() > 5 && toFloat(f[5], pf) && pf > 1.0f) a.band = pf >= 30.0f ? "KA POP" : "K POP";
    }
    // A band we don't know is shown as sent (the raw code), not dropped: it is most likely a new photo radar type.
    if (!isKnownBand(a.band) && !isBandCode(a.band)) { ok = false; continue; }

    int st, rawSig;
    if (!toInt(f[3], st) || st < 1 || st > 8) { ok = false; continue; }
    if (!toInt(f[4], rawSig)) { ok = false; continue; }
    a.strength = st;

    // Direction F / S / R. Anything else means "no direction": a real R8W laser alert sends "0" here
    // ("1,01,LASER,8,0,1,0,1"), so an unknown value must not make the whole alert unreadable.
    if (f.size() >= 7 && f[6].size() == 1 && (f[6][0] == 'F' || f[6][0] == 'S' || f[6][0] == 'R')) a.dir = f[6][0];
    else a.dir = 'N';                               // no direction reported: show no arrow

    a.freqStr = f[5];
    // Field 5 meaning depends on band; never guess a frequency for other bands.
    if (isFreqBand(a.band)) {
      float fr;
      if (toFloat(f[5], fr) && fr > 1.0f && fr < 100.0f) { a.hasFreq = true; a.freqGhz = fr; }
    } else if (a.band == "LASER") {
      int id;
      if (toInt(f[5], id) && id >= 0 && id < 100) a.laserId = id;
    }

    int m;
    if (f.size() > 7 && toInt(f[7], m)) {
      a.muteRaw = m;
      if (r9w && m == 5) m = 3;                     // R9W: 5 = Mute Memory (its own screen, drive), shown as locked out
      a.muted = (m >= 2 && m <= 6); a.muteVal = m;
    }
    if (f[1].size() == 2 && isxdigit((unsigned char)f[1][0]) && isxdigit((unsigned char)f[1][1]))
      a.alertId = (int)strtol(f[1].c_str(), nullptr, 16);
    // Field 9: laser jammer receive mode. Empty (the R9W ends many slots with a ',') is not jammer data.
    if (f.size() > 8 && toInt(f[8], m) && m >= -1 && m < 100000) { a.hasRcv = true; a.rcv = m; }
    a.slot = (int)i;

    out.alerts.push_back(a);
  }
  if (r9w) r9wMerge(out);
  out.ok = ok;
  return ok;
}

// True if any slot is something other than an empty "0" slot. Used when parsing failed: an alert we can't read
// must still be shown (as a generic ALERT) rather than silently treated as all clear.
inline bool hasActiveSlot(const std::string& raw) {
  std::vector<std::string> slots = split(cleanup(raw), '&');
  for (size_t i = 0; i < slots.size(); i++) if (!slots[i].empty() && slots[i] != "0") return true;
  return false;
}

// ---------------------------------------------------------------- display helpers
inline std::string prettyBand(const std::string& b) {
  if (b == "KA") return "Ka";
  if (b == "KA POP") return "Ka POP";
  if (b == "KU") return "Ku";
  if (b == "LASER") return "LASER";
  return b;
}

// The big band label on the alert screen: Gatso's RT3 / RT4 get the maker in front ("GATSO RT4"); a band already
// called GATSO (Escort, DS1) stays as it is, never "GATSO GATSO".
inline std::string bandLabel(const std::string& b) {
  if (b == "RT3" || b == "RT4") return "GATSO " + b;
  return prettyBand(b);
}
// The alert's band label. shortName: as the alert rows show it (prettyBand), with a laser's pulse rate after the band
// ("LASER 125": a row has no second line); else the big label (bandLabel), whose pulse rate goes on its own line
// (laserRateText).
inline std::string alertLabel(const Alert& a, bool shortName = false) {
  std::string s = shortName ? prettyBand(a.band) : bandLabel(a.band);
  if (shortName && a.band == "LASER" && a.laserRate > 0) s += " " + std::to_string(a.laserRate);
  return s;
}
// The line under a big LASER: the gun's pulse rate ("100 PPS"), empty when there is none (only a Cobra sends it).
inline std::string laserRateText(const Alert& a) {
  if (a.band != "LASER" || a.laserRate <= 0) return std::string();
  return std::to_string(a.laserRate) + " PPS";
}
// Once per laser episode (from the first snapshot with a laser alert to the first without one): the first pulse rate
// seen, for a list of guns by rate ("[laser] pps=100" in the log). feed() returns the rate to log now, else 0.
struct LaserLog {
  bool on = false, logged = false;
  int feed(const AlertSnapshot& s) {
    int rate = 0; bool laser = false;
    for (const Alert& a : s.alerts) if (a.band == "LASER") { laser = true; if (a.laserRate > 0 && !rate) rate = a.laserRate; }
    if (!laser) { on = logged = false; return 0; }
    on = true;
    if (logged || !rate) return 0;
    logged = true; return rate;
  }
};

// Index of the main alert, or -1: the strongest (first wins ties). At equal strength laser comes first, then photo
// radar, so a speed camera is not hidden behind an equally strong K door opener.
inline int primaryAlert(const AlertSnapshot& s) {
  int best = -1, bestKey = 0;
  for (size_t i = 0; i < s.alerts.size(); i++) {
    const Alert& a = s.alerts[i];
    if (a.strength <= 0) continue;
    const int key = a.strength * 4 + (a.band == "LASER" ? 2 : isPhotoBand(a.band) ? 1 : 0);
    if (key > bestKey) { bestKey = key; best = (int)i; }
  }
  return best;
}

}  // namespace r8
