// spotter_match.h - the Spotter's matcher: scores one Bluetooth advertisement or one Wi-Fi beacon against the signature
// table (spotter_sigs.h) and the built-in Axon / Flock checks. Pure C++ (no Arduino or ESP headers), so the host test in
// test/spotter/ can run it on recorded payloads.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Scoring follows SignalSweep (https://github.com/B0z0dcl0wn/SignalSweep, GPL-3.0-or-later), whose rules these are:
// every matching rule adds its weight to the device's score, but an ALERT needs one signal that identifies the device
// on its own (best single weight >= 70), never a pile of weak hints. A device is LISTED from a score of 60.
//   OUI (address prefix) 30, Bluetooth company ID 45, advertised name 70, service UUID 70, Wi-Fi network name 80,
//   unless the rule sets its own weight (registered makers whose hardware only police or road agencies buy list at 60
//   or alert at 70). Built-in checks: Axon "BWCDEVICE"/"METROPOLISDEVICE" tag 80, Axon Signal trigger (fe6c service
//   data with a serial) 70, Flock battery ("Penguin") 80, Flock "FS-<hex>" accessory name 60.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>

enum SpotCat : uint8_t { SC_NONE = 0, SC_POLICE, SC_ROAD, SC_FLEET, SC_CAMERA };
static const char SPOT_CAT_CODE[] = {'-', 'P', 'R', 'F', 'C'};   // on the wire: P police, R road camera, F fleet, C camera

struct SpotSig {
  const char* name;      // what to call a match
  uint8_t cat;           // SpotCat
  const char* oui;       // address prefix, lower case ("00:25:df", or longer for IEEE MA-M / MA-S blocks)
  int32_t mfg;           // Bluetooth company ID, -1 = none
  const char* dev;       // advertised name contains this (case-insensitive)
  const char* uuid;      // service UUID, exact ("fe6c" or full 128-bit, lower case)
  uint8_t weight;        // 0 = the default for the kind of match
  const char* ssid;      // Wi-Fi network name prefix (case-sensitive); a rule with one is Wi-Fi only
};
#include "spotter_sigs.h"
#include "axon_checks.h"

#define SPOT_W_OUI 30
#define SPOT_W_MFG 45
#define SPOT_W_NAME 70
#define SPOT_W_UUID 70
#define SPOT_W_SSID 80
#define SPOT_W_AXON_TAG 80
#define SPOT_W_AXON_SIGNAL 70
#define SPOT_W_PENGUIN 80
#define SPOT_W_FLOCK_FS 60
#define SPOT_LIST_MIN 60
#define SPOT_ALERT_MIN 70
// Owner's choice (Dec 2026): fleet routers, Motorola Solutions and PRO-VISION alert on their own, false alarms included,
// so they can be marked POLICE / NOT POLICE on the display and judged on local evidence.

struct SpotResult {
  int score = 0, best = 0;   // sum of matches (capped at 100), strongest single match
  uint8_t cat = SC_NONE;     // category of the strongest match
  char label[48] = "";       // name of the strongest match
  bool listed() const { return score >= SPOT_LIST_MIN; }
  bool alert() const { return best >= SPOT_ALERT_MIN; }
  void add(int w, uint8_t c, const char* l) {
    score += w; if (score > 100) score = 100;
    if (w > best) { best = w; cat = c; snprintf(label, sizeof label, "%s", l); }
  }
};

// A rule's weight, raised to alert strength for the makers named above (here, so regenerating the table keeps it).
static inline int spotWeight(const SpotSig& s, int w) {
  const bool raise = s.cat == SC_FLEET || !strncmp(s.name, "Motorola", 8) || !strncmp(s.name, "PRO-VISION", 10);
  return raise && w < SPOT_ALERT_MIN ? SPOT_ALERT_MIN : w;
}

// A later sighting of the same device: the score only grows, and a stronger identifying signal takes over the label even
// when its total is lower, so weak hints that added up can't hide an alert. True when the strongest signal got stronger.
static inline bool spotMerge(SpotResult& seen, const SpotResult& now) {
  const int score = now.score > seen.score ? now.score : seen.score;
  const bool stronger = now.best > seen.best;
  if (stronger) seen = now;
  seen.score = score;
  return stronger;
}

// ------------------------------------------------------------------ helpers
static inline void spotMacStr(const uint8_t a[6], char out[18]) {   // a in display order
  snprintf(out, 18, "%02x:%02x:%02x:%02x:%02x:%02x", a[0], a[1], a[2], a[3], a[4], a[5]);
}
static inline bool spotPrefix(const char* mac, const char* oui) { return oui[0] && strncmp(mac, oui, strlen(oui)) == 0; }
static inline bool spotContainsCI(const char* hay, const char* needle) {
  if (!needle[0] || !hay[0]) return false;
  const size_t n = strlen(needle);
  for (const char* p = hay; *p; p++) {
    size_t k = 0;
    while (k < n && p[k] && tolower((unsigned char)p[k]) == tolower((unsigned char)needle[k])) k++;
    if (k == n) return true;
  }
  return false;
}

// One Bluetooth advertisement, already split into its parts.
struct SpotAdv {
  uint8_t addr[6];            // display order (as printed)
  bool publicAddr;            // public, or random static (the OUI only means something for these)
  char name[32] = "";
  uint16_t uuid16[8]; int n16 = 0;
  char uuid128[3][37]; int n128 = 0;
  const uint8_t* mfg = nullptr; size_t mfgLen = 0;     // company ID first (little-endian)
  const uint8_t* fe6c = nullptr; size_t fe6cLen = 0;   // service data for 0xFE6C, UUID stripped
  const uint8_t* raw = nullptr; size_t rawLen = 0;     // the whole payload
};
static void spotUuid128Str(const uint8_t* le, char out[37]) {   // on air little-endian -> "xxxxxxxx-xxxx-..."
  static const int ord[16] = {15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0};
  char* o = out;
  for (int i = 0; i < 16; i++) { o += sprintf(o, "%02x", le[ord[i]]); if (i == 3 || i == 5 || i == 7 || i == 9) *o++ = '-'; }
  *o = 0;
}
// Splits a raw advertisement (AD structures) into a SpotAdv. addrLE is the address as the controller gives it
// (little-endian); addrType 0 = public, 1 = random.
static void spotParseAdv(const uint8_t* p, size_t len, const uint8_t addrLE[6], int addrType, SpotAdv& a) {
  for (int i = 0; i < 6; i++) a.addr[i] = addrLE[5 - i];
  a.publicAddr = addrType == 0 || (a.addr[0] & 0xC0) == 0xC0;          // random static: top two bits 11
  a.raw = p; a.rawLen = len;
  size_t i = 0;
  while (i + 1 < len) {
    const uint8_t l = p[i];
    if (!l || i + 1 + l > len) break;
    const uint8_t t = p[i + 1];
    const uint8_t* d = p + i + 2;
    const size_t dl = l - 1;
    if (t == 0x02 || t == 0x03) for (size_t k = 0; k + 2 <= dl && a.n16 < 8; k += 2) a.uuid16[a.n16++] = (uint16_t)(d[k] | (d[k + 1] << 8));
    else if (t == 0x06 || t == 0x07) for (size_t k = 0; k + 16 <= dl && a.n128 < 3; k += 16) spotUuid128Str(d + k, a.uuid128[a.n128++]);
    else if ((t == 0x08 || t == 0x09) && !a.name[0]) { size_t n = dl < sizeof a.name - 1 ? dl : sizeof a.name - 1; memcpy(a.name, d, n); a.name[n] = 0; }
    else if (t == 0x16 && dl >= 2) {                                  // service data, 16-bit UUID
      const uint16_t u = (uint16_t)(d[0] | (d[1] << 8));
      if (a.n16 < 8) a.uuid16[a.n16++] = u;                            // SignalSweep v18: UUID rules match service data too
      if (u == 0xFE6C) { a.fe6c = d + 2; a.fe6cLen = dl - 2; }
    } else if (t == 0x21 && dl >= 16 && a.n128 < 3) spotUuid128Str(d, a.uuid128[a.n128++]);
    else if (t == 0xFF && dl >= 2 && !a.mfg) { a.mfg = d; a.mfgLen = dl; }
    i += 1 + l;
  }
}
static bool spotHasUuid(const SpotAdv& a, const char* u) {
  if (strlen(u) == 4) { const uint16_t v = (uint16_t)strtoul(u, nullptr, 16); for (int i = 0; i < a.n16; i++) if (a.uuid16[i] == v) return true; return false; }
  for (int i = 0; i < a.n128; i++) if (!strcmp(a.uuid128[i], u)) return true;
  return false;
}
static bool spotTag(const uint8_t* p, size_t len, const char* F) {   // ASCII tag in the payload, either byte order
  const size_t n = strlen(F);
  for (size_t i = 0; i + n <= len; i++) {
    bool fw = true, bw = true;
    for (size_t k = 0; k < n && (fw || bw); k++) { if (p[i + k] != (uint8_t)F[k]) fw = false; if (p[i + k] != (uint8_t)F[n - 1 - k]) bw = false; }
    if (fw || bw) return true;
  }
  return false;
}
static bool spotTenDigits(const char* s) { if (strlen(s) != 10) return false; for (int i = 0; i < 10; i++) if (!isdigit((unsigned char)s[i])) return false; return true; }

// ------------------------------------------------------------------ Bluetooth
static SpotResult spotMatchBle(const SpotAdv& a) {
  SpotResult r;
  char mac[18]; spotMacStr(a.addr, mac);
  const int company = a.mfgLen >= 2 ? (a.mfg[0] | (a.mfg[1] << 8)) : -1;
  const bool squatter = company >= 0 && taserIdSquatter(a.mfg, a.mfgLen, a.addr, spotHasUuid(a, "0af0"), a.name);
  for (int i = 0; i < SPOT_SIG_N; i++) {
    const SpotSig& s = SPOT_SIGS[i];
    if (s.ssid[0]) continue;                                            // Wi-Fi only
    int w = 0;
    if (s.mfg >= 0) {                                                   // company ID (with the UUID too, when the rule has one)
      if (company != s.mfg || (s.mfg == TASER_COMPANY_ID && squatter)) continue;
      if (s.uuid[0] && !spotHasUuid(a, s.uuid)) continue;
      w = s.weight ? s.weight : SPOT_W_MFG;
    } else if (s.uuid[0]) {
      if (!spotHasUuid(a, s.uuid)) continue;
      w = s.weight ? s.weight : SPOT_W_UUID;
    } else if (s.dev[0]) {
      if (!spotContainsCI(a.name, s.dev)) continue;
      w = s.weight ? s.weight : SPOT_W_NAME;
    } else if (s.oui[0]) {
      if (!a.publicAddr || !spotPrefix(mac, s.oui)) continue;
      w = s.weight ? s.weight : SPOT_W_OUI;
    } else continue;
    r.add(spotWeight(s, w), s.cat, s.name);
  }
  if (a.raw && spotTag(a.raw, a.rawLen, "BWCDEVICE")) r.add(SPOT_W_AXON_TAG, SC_POLICE, "Axon body cam (BWCDEVICE)");
  if (a.raw && spotTag(a.raw, a.rawLen, "METROPOLISDEVICE")) r.add(SPOT_W_AXON_TAG, SC_POLICE, "Axon device (METROPOLISDEVICE)");
  if (a.fe6c && axonSignalKind(a.fe6c, a.fe6cLen) == AXON_SIG_SERIAL) r.add(SPOT_W_AXON_SIGNAL, SC_POLICE, "Axon Signal trigger");
  // Flock battery ("Penguin"): "Penguin-<10 digits>", or company 0x09C8 with a 10-digit name or "TN<digit>" in the payload.
  bool penguin = !strncasecmp(a.name, "penguin-", 8) && spotTenDigits(a.name + 8);
  if (!penguin && company == 0x09C8) {
    if (spotTenDigits(a.name)) penguin = true;
    for (size_t i = 2; !penguin && i + 2 < a.mfgLen; i++) if (a.mfg[i] == 'T' && a.mfg[i + 1] == 'N' && isdigit(a.mfg[i + 2])) penguin = true;
  }
  if (penguin) r.add(SPOT_W_PENGUIN, SC_ROAD, "Flock battery (Penguin)");
  if (!strncmp(a.name, "FS-", 3) && strlen(a.name) >= 7 && strlen(a.name) <= 15) {
    bool hex = true; for (const char* q = a.name + 3; *q; q++) if (!isxdigit((unsigned char)*q)) hex = false;
    if (hex) r.add(SPOT_W_FLOCK_FS, SC_ROAD, "Flock accessory (FS-)");
  }
  return r;
}

// ------------------------------------------------------------------ Wi-Fi (beacon / probe response)
static SpotResult spotMatchWifi(const uint8_t bssid[6], const char* ssid) {
  SpotResult r;
  char mac[18]; spotMacStr(bssid, mac);
  for (int i = 0; i < SPOT_SIG_N; i++) {
    const SpotSig& s = SPOT_SIGS[i];
    if (s.ssid[0]) { if (ssid[0] && !strncmp(ssid, s.ssid, strlen(s.ssid))) r.add(spotWeight(s, s.weight ? s.weight : SPOT_W_SSID), s.cat, s.name); continue; }
    if (s.oui[0] && s.mfg < 0 && !s.uuid[0] && !s.dev[0] && spotPrefix(mac, s.oui)) r.add(spotWeight(s, s.weight ? s.weight : SPOT_W_OUI), s.cat, s.name);
  }
  return r;
}
