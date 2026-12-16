// link_text.h - the short link status words the idle screen and the status line show, in one place so every screen and
// both themes say the same thing, plus the small picker helpers that need no Arduino code (test/host_test.cpp checks
// them on a PC).
// Rules: American spelling, contractions, no semicolons, at most about 3 words plus the model.
// The colored dot is not decided here (red not connected, amber connected but no data, green data: the UI does that).
#pragma once
#include <cstdio>
#include <cstring>
#include <cstddef>

namespace lt {

// What the BLE task is doing while the link is down. (gLinkPhase in core.h)
// NOTFOUND: a saved (picked) detector that hasn't connected for NOT_FOUND_S seconds (instead of CONNECTING forever)
// NOTADV: not found, and the scans saw other devices but no advert from the saved detector for NOT_ADV_S seconds.
// Soak 2026-12-13: after a display power cut a Cobra RAD 700i sometimes (1 in 12 to 25) stops advertising for 10+ min
// and only a power cycle of the detector brings it back. Nothing the display sends can fix that, so it says so.
// NEEDAPP: an Escort with the account layout (Redline 360c, Max 360c MKII) that pairs and then never answers our login:
// it only talks after Drive Smarter's account login, which the display doesn't do yet (bench 2026-12-13, 10 power cuts).
enum Phase { SEARCH = 0, CONNECT = 1, REFUSED = 2, FULL = 3, NOTFOUND = 4, NOTADV = 5, NEEDAPP = 6 };   // FULL: the display's pairing memory is full
static const int NOT_FOUND_S = 20;     // searching / connecting this long with no link: NOT FOUND
static const int NOT_ADV_S = 45;       // no advert from the saved detector this long while others are seen: NOT ADVERTISING
static const int NO_ANSWER_S = 10;     // linked this long and nothing ever received: NOT ANSWERING

// The model as a short word: "R8W@xx" -> "R8W". Empty when unknown.
inline void model(char* out, size_t n, const char* name) {
  if (!n) return;
  size_t i = 0;
  for (; name && name[i] && name[i] != '@' && i + 1 < n; i++) out[i] = name[i];
  out[i] = 0;
}
// First word of a long model ("MaxCam 360c" -> "MaxCam"), for tight spots.
inline void firstWord(char* out, size_t n, const char* m) {
  if (!n) return;
  size_t i = 0;
  for (; m && m[i] && m[i] != ' ' && i + 1 < n; i++) out[i] = m[i];
  out[i] = 0;
}

// The status line while the link is down: "Link off", "Searching for V1", "Connecting to R8W", "Pairing refused".
inline void bar(char* out, size_t n, bool linkOn, int phase, const char* m) {
  if (!linkOn) { snprintf(out, n, "Link off"); return; }
  if (phase == REFUSED) { snprintf(out, n, "Pairing refused"); return; }
  if (phase == FULL) { snprintf(out, n, "Memory full"); return; }
  if (phase == NEEDAPP) { snprintf(out, n, "Needs Escort app login"); return; }
  const bool has = m && m[0];
  if (phase == NOTFOUND) { if (has) snprintf(out, n, "%s not found", m); else snprintf(out, n, "Not found"); return; }
  if (phase == NOTADV) { if (has) snprintf(out, n, "%s not advertising", m); else snprintf(out, n, "Not advertising"); return; }
  if (phase == CONNECT) { if (has) snprintf(out, n, "Connecting to %s", m); else snprintf(out, n, "Connecting"); return; }
  if (has) snprintf(out, n, "Searching for %s", m); else snprintf(out, n, "Searching");
}

// The idle screen's big word and the line under it while there is no data to show. big = "" when the link is up and
// sending data. dataAgeS: seconds since the detector last sent anything, -1 = nothing yet since the link came up.
// upAgeS: seconds since the link came up (-1 = unknown). Linked and paired but nothing ever received for NO_ANSWER_S
// (seen: a Redline that links and then sends nothing until it is power cycled) is NOT ANSWERING. A link that had data
// and went quiet keeps "No data for N s".
inline void idle(char* big, size_t bn, char* sub, size_t sn, bool linkOn, bool connected, bool noData, int phase,
                 const char* m, int dataAgeS, int upAgeS = -1) {
  if (bn) big[0] = 0;
  if (sn) sub[0] = 0;
  const bool has = m && m[0];
  if (!linkOn) { snprintf(big, bn, "LINK OFF"); snprintf(sub, sn, "Off in the menu"); return; }
  if (!connected) {
    if (phase == REFUSED) { snprintf(big, bn, "REFUSED"); snprintf(sub, sn, "Pairing refused"); }
    else if (phase == FULL) { snprintf(big, bn, "MEMORY FULL"); snprintf(sub, sn, "Forget a detector"); }
    else if (phase == NOTFOUND) { snprintf(big, bn, "NOT FOUND"); snprintf(sub, sn, "Is it on? Linked to a phone?"); }
    else if (phase == NOTADV) { snprintf(big, bn, "NOT ADVERTISING"); snprintf(sub, sn, "Turn the detector off and on"); }
    else if (phase == NEEDAPP) { snprintf(big, bn, "NOT SUPPORTED"); snprintf(sub, sn, "Needs Escort app login"); }
    else if (phase == CONNECT) { snprintf(big, bn, "CONNECTING"); if (has) snprintf(sub, sn, "Linking to %s", m); else snprintf(sub, sn, "Please wait"); }
    else { snprintf(big, bn, "SEARCHING"); if (has) snprintf(sub, sn, "Looking for %s", m); else snprintf(sub, sn, "Is it on?"); }
    return;
  }
  if (noData) {
    if (dataAgeS < 0 && upAgeS >= NO_ANSWER_S) { snprintf(big, bn, "NOT ANSWERING"); snprintf(sub, sn, "Power cycle it"); return; }
    snprintf(big, bn, "NO DATA");
    if (dataAgeS < 0) snprintf(sub, sn, "Waiting for data");
    else if (dataAgeS < 600) snprintf(sub, sn, "No data for %d s", dataAgeS);
    else snprintf(sub, sn, "No data for %d min", dataAgeS / 60);
  }
}

// The BLE address type to connect to a detector we only know by address (a saved pick). A scan result always carries its
// type (0 public, 1 random: the Uniden / DS1 "e0:00:.." addresses are random static, an Escort's is public) and is used as it
// is. Only an older save without a type (0) and a Uniden / DS1 style address means random.
inline unsigned savedAddrType(const char* addr, unsigned saved) {
  if (saved) return saved;
  return addr && (!strncmp(addr, "e0:00:00:00:", 12) || !strncmp(addr, "E0:00:00:00:", 12) || !strncmp(addr, "e0:00:01:", 9) || !strncmp(addr, "E0:00:01:", 9)) ? 1u : 0u;
}

}  // namespace lt
