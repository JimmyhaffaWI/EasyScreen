// ds1_protocol.h
// Parser for the Radenso DS1 BLE text protocol. Pure C++ (no Arduino dependencies), unit-tested on a PC.
//
// The DS1 uses the same GATT layout as the Uniden R-series (same service and characteristic UUIDs, same
// "BTreq..." command strings), so its packets are converted into the r8:: structs the UI already uses.
// Seen in our own captures so far: laser alerts and idle telemetry in the Uniden text form. Radar alerts, GPS fields
// and lock-out have not been seen yet, so the parser is lenient about them.
//
//   Alerts (Setting4 6eb675ab...): slots joined by '&', each "0" (empty) or
//       1,<id>,<type>,<strength>,<raw>,<freq>,<dir F/S/R>,<mute: 1 = audible, other = muted>
//       type (expected): X K KA Laser POP MRCD MRCT GT3 GT4
//   Telemetry (Setting5 6c290d2e...): the Uniden form ("13.4&0&W,27,364,C&0&19&C&D"), and a variant with an
//       integer voltage in 0.1 V that is also accepted. Its tokens (Nexus DS1 library, Etc_Data): voltage, POI type,
//       POI distance, POI limit, heading, speed, altitude, GPS (C = fix), warning (OVERSPEED / LOWBATT), scan count.
//       The shortened form drops POI distance and limit.
#pragma once

#include <cstdio>
#include <string>
#include <vector>
#include "r8_protocol.h"

namespace ds1 {

// Name: starts with "DS1" ("DS1@xx"). DS1 addresses start E0:00:01.
inline bool nameIsDs1(const std::string& n) {
  return n.size() >= 3 && toupper((unsigned char)n[0]) == 'D' && toupper((unsigned char)n[1]) == 'S' && n[2] == '1';
}

// Firmware/model string from the Device Information service ("DS1/..."): same model prefix.
inline bool versionIsDs1(const std::string& v) { return nameIsDs1(v); }

// GATT ids the DS1 shares with the Uniden layout, as Radenso's Nexus DS1 library uses them. Nexus subscribes to Response
// first (right after the MTU exchange), then Setting1, and to Alerts only when its alert screen opens.
static const char* const UUID_CMD_SERVICE = "1842467c-7cbc-11e9-8f9e-2a86e4085a59";
static const char* const UUID_COMMAND     = "2c86686a-53dc-25b3-0c4a-f0e10c8dee20";   // write: BTreq... text
static const char* const UUID_RESPONSE    = "5987b4ef-3bfa-76a8-e642-92933c31434f";   // notify: RDrespACK, RDrespNAK, ...
static const char* const UUID_SETTING1    = "2d86686a-53dc-25b3-0c4a-f0e10c8dee20";   // read, notify: 81-byte settings

// Setting1 (81 bytes) in the Nexus layout: BTreqSETC:<n>=<v> writes byte n. The bytes that make a DS1 mute on its own:
// 3 low speed mute, 72 MRCD low speed mute, 79 Ka low speed mute (0 = off, else a speed in the units of byte 59:
// 0 mph, 1 km/h), 61 to 63 auto mute (on, start - 1, volume / 10), 67 K notch (3 = mute all). Raw byte values,
// "-" for a byte the blob doesn't reach.
inline std::string settingsLine(const std::string& v) {
  auto b = [&](size_t i) { return i < v.size() ? std::to_string((uint8_t)v[i]) : std::string("-"); };
  return "lsm=" + b(3) + " mrcd_lsm=" + b(72) + " ka_lsm=" + b(79) + " automute=" + b(61) + "," + b(62) + "," + b(63) +
         " knotch=" + b(67) + " units=" + b(59);
}
// DS1 settings writes (DS1 numbers, never the Uniden ones): low speed mute off (general, MRCD, Ka) and auto mute off.
static const char* const LSM_OFF[] = {"BTreqSETC:3=0", "BTreqSETC:72=0", "BTreqSETC:79=0"};
static const char* const AUTOMUTE_OFF[] = {"BTreqSETC:61=0"};

// Rewrites one DS1 alert slot into the Uniden form r8::parseAlerts understands.
inline std::string normalizeSlot(const std::string& seg) {
  if (seg == "0") return seg;
  std::vector<std::string> f = r8::split(seg, ',');
  if (f.size() < 7 || f[0] != "1") return seg;               // unreadable: let r8 reject it (shown as a generic ALERT)

  std::string band = r8::upper(f[2]);
  float fr = 0;
  if (band == "POP") band = (r8::toFloat(f[5], fr) && fr >= 30.0f) ? "KA POP" : "K POP";
  else if (band == "GT3") band = "RT3";
  else if (band == "GT4") band = "RT4";
  f[2] = band;

  int v;
  if (r8::toInt(f[3], v)) { if (v < 1) v = 1; if (v > 8) v = 8; f[3] = std::to_string(v); }   // strength 1..8

  if (r8::toInt(f[1], v) && v >= 0 && v < 256) {              // id read as decimal (r8 reads hex)
    char h[4]; snprintf(h, sizeof h, "%02x", v); f[1] = h;
  }

  // Mute: 1 = audible, any other value = muted (Nexus DS1 library, RD_Alert). A DS1 has no Uniden lock-out or Quiet
  // Ride values here, so 3..6 are plain muted too.
  if (f.size() > 7 && !(r8::toInt(f[7], v) && v == 1)) f[7] = "2";

  std::string out;
  for (size_t i = 0; i < f.size(); i++) { if (i) out.push_back(','); out += f[i]; }
  return out;
}

inline std::string normalizeAlerts(const std::string& raw) {
  std::vector<std::string> slots = r8::split(r8::cleanup(raw), '&');
  std::string out;
  for (size_t i = 0; i < slots.size(); i++) { if (i) out.push_back('&'); out += normalizeSlot(slots[i]); }
  return out;
}

inline bool parseAlerts(const std::string& raw, r8::AlertSnapshot& out) {
  return r8::parseAlerts(normalizeAlerts(raw), out);
}

inline bool parseTelemetry(const std::string& raw, r8::Telemetry& t) {
  t = r8::Telemetry();
  std::string s = r8::cleanup(raw);
  std::vector<std::string> g = r8::split(s, '&');
  if (g.empty() || g[0].find('.') != std::string::npos) return r8::parseTelemetry(s, t);   // Uniden form

  // Integer-voltage variant: tokens split on '&' and ','
  std::vector<std::string> k;
  { std::string cur;
    for (size_t i = 0; i <= s.size(); i++) {
      if (i == s.size() || s[i] == '&' || s[i] == ',') { if (!cur.empty()) k.push_back(cur); cur.clear(); }
      else cur.push_back(s[i]);
    } }
  size_t base = 0;                                            // index of the heading token
  int dist = -1, lim = -1;
  if (k.size() >= 10) base = 4;                               // poi, distance, limit present
  else if (k.size() >= 8 && k[1] == "0") base = 2;            // shortened form: no poi
  else return r8::parseTelemetry(s, t);                       // unknown shape: whatever the Uniden parser can use

  int dv;
  if (r8::toInt(k[0], dv) && dv > 0 && dv < 400) { t.hasVoltage = true; t.voltage = dv / 10.0f; }

  if (base == 4 && k[1] != "0") {
    t.camActive = true;
    if (r8::isKindName(k[1]) && r8::toInt(k[2], dist) && dist >= 0 && r8::toInt(k[3], lim) && lim >= 0) {
      t.camKind = k[1]; t.camDistFt = dist; t.camLimit = lim;
    }
  }

  t.gpsLocked = (k[base + 3] == "C");
  int sp, al;
  if (t.gpsLocked && r8::isCompass(k[base])) { t.hasHeading = true; t.heading = k[base]; }
  if (t.gpsLocked && r8::toInt(k[base + 1], sp) && sp >= 0 && sp < 300) { t.hasSpeed = true; t.speed = sp; }
  if (t.gpsLocked && r8::toInt(k[base + 2], al) && al > -2000 && al < 30000) { t.hasAltitude = true; t.altitude = al; }
  if (k.size() > base + 4) t.warn = k[base + 4] == "OVERSPEED" ? 1 : k[base + 4] == "LOWBATT" ? 2 : 0;
  int sc;
  if (k.size() > base + 5 && r8::toInt(k[base + 5], sc) && sc >= 0) t.scanCount = sc;
  return true;
}

}  // namespace ds1
