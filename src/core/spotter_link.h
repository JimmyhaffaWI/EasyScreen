// spotter_link.h - what the Spotter (a separate ESP32 that listens for police, road-camera and fleet radios; firmware in
// src/spotter/) tells the display, and what the display remembers of it. Part of the core translation unit (see
// core.h). The Spotter pairs with the display like a phone (Menu > Pair phone) and writes text lines to the spotter
// characteristic of the relay (relay.h); docs/SPOTTER.md has the protocol. One line per write, or several separated by
// '\n'; a line may also arrive split over writes.
//   I|<firmware>|<label>|<position>|<signature schema>      hello, on every connect
//   H|<b|w|r>|<address>|<P|R|F|C|L|E>|<score>|<best>|<rssi>|<rule>|<name>[|<tag>]   a match, new or still heard (every 10 s);
//                                                           tag: the Pi's short name for an alert ("Body cam", "Router + Ka")
// These come from the Pi box (pi/), which relays the Spotter over USB and adds its SDR and combination hits; it decides
// what to show and what alerts (best >= 70). The display gets "V|<speed>|<heading>" notifications back (relay.h), and
// "M|N|<proto>|<address>" when you lock out one of its alerts ("not police": hidden for the drive, counted in learning).
//   G|<b|w>|<address>                                       not heard for 60 s
//   O|<?|R|D|E|->|<text>                                    Pi update offer, progress, done, failed, none
//                                                           (answered with "M|U|now" or "M|U|later")
//   S|<uptime s>|<ble adv/s>|<wifi frames/s>|<tracked>      status, every 30 s
//   W|<n>|<names>                                           how many of the Pi's inputs are down (Spotter, SDR, USB drive...)
#pragma once

#include <new>
static const char* SPOT_SVC_UUID = "e5c0a000-7d3b-4c6e-9e1d-53706f747472";
static const char* SPOT_CHR_UUID = "e5c0a001-7d3b-4c6e-9e1d-53706f747472";

struct SpotHit {
  char id[18] = "";          // Bluetooth or Wi-Fi address
  char proto = 'b';          // b Bluetooth, w Wi-Fi
  char cat = '-';            // P police, R road camera / plate reader, F fleet router, C security camera
  uint8_t score = 0, best = 0;   // best >= 70: one signal that identifies the device on its own (an alert)
  int8_t rssi = 0;
  char rule[41] = "";        // what it matched ("Axon body cam (BWCDEVICE)")
  char name[25] = "";        // what it calls itself, if anything
  char tag[15] = "";         // the Pi's short name for it (shown like a laser gun's name)
  uint32_t firstMs = 0, lastMs = 0;
};
struct SpotState {
  static const int MAX = 12;
  SpotHit hits[MAX];
  int n = 0;
  char fw[12] = "", label[16] = "", pos[10] = "";
  uint32_t helloMs = 0, lastMs = 0;   // last hello / last line of any kind
  uint32_t lines = 0, bad = 0;
  uint16_t bleRate = 0, wifiRate = 0, tracked = 0;
  char ip[16] = "", ssid[33] = "";    // the Pi box's network: its phone page is http://<ip>
  char upd = 0; char updText[41] = "";   // the Pi box's update offer / progress (O line)
  uint8_t down = 0; char downNames[40] = "";   // the Pi's inputs that aren't working (W line): "+PI ?"
};
// On the heap, made when a Spotter first talks (1.3 KB of static RAM the CYD doesn't have to spare); under gLock (Guard)
static SpotState* gSpotP = nullptr;
static uint32_t gManualId=0, gManualAt=0, gManualResultAt=0;
static uint8_t gManualState=0; // 0 idle, 1 queued, 2 sent, 3 saved, 4 failed (under gLock)
static const uint32_t SPOT_STALE_MS = 90000;   // a hit with no update for this long is dropped (the Spotter sends G at 60 s)

static bool spotSeen() { Guard gd; return gSpotP && gSpotP->lastMs && millis() - gSpotP->lastMs < 75000; }   // a Spotter is talking to us

// Splits s on '|' into at most n fields (in place). Returns the number of fields.
static int spotSplit(char* s, char** f, int n) {
  int k = 0;
  f[k++] = s;
  for (char* p = s; *p && k < n; p++) if (*p == '|') { *p = 0; f[k++] = p + 1; }
  return k;
}
static void spotLine(const char* line) {
  char buf[200];
  strlcpy(buf, line, sizeof buf);
  char* f[10];
  const int k = spotSplit(buf, f, 10);
  const uint32_t now = millis();
  Guard gd;
  if (!gSpotP) gSpotP = new (std::nothrow) SpotState();
  if (!gSpotP) return;
  SpotState& gSpot = *gSpotP;
  gSpot.lastMs = now; gSpot.lines++;
  if (f[0][0] == 'I' && !f[0][1] && k >= 4) {
    strlcpy(gSpot.fw, f[1], sizeof gSpot.fw); strlcpy(gSpot.label, f[2], sizeof gSpot.label); strlcpy(gSpot.pos, f[3], sizeof gSpot.pos);
    gSpot.helloMs = now;
    return;
  }
  if (!strcmp(f[0],"Q") && k==3) {
    char expected[9]; snprintf(expected,sizeof expected,"%08lx",(unsigned long)gManualId);
    if (gManualState==2 && !strcmp(f[1],expected) && (!strcmp(f[2],"OK") || !strcmp(f[2],"ERR"))) {
      gManualState=!strcmp(f[2],"OK")?3:4; gManualResultAt=now;
    }
    return;
  }
  if (f[0][0] == 'Z' && !f[0][1] && k >= 2 && !strcmp(f[1], "snapshot")) { gSpot.n = 0; gSpot.upd = 0; return; }
  if (f[0][0] == 'O' && !f[0][1] && k >= 2) {
    gSpot.upd = f[1][0] == '-' ? 0 : f[1][0];
    strlcpy(gSpot.updText, k >= 3 ? f[2] : "", sizeof gSpot.updText);
    return;
  }
  if (f[0][0] == 'W' && !f[0][1] && k >= 2) {
    const int n = atoi(f[1]); gSpot.down = (uint8_t)(n < 0 ? 0 : n > 9 ? 9 : n);
    strlcpy(gSpot.downNames, k >= 3 ? f[2] : "", sizeof gSpot.downNames);
    return;
  }
  if (f[0][0] == 'N' && !f[0][1] && k >= 3) { strlcpy(gSpot.ip, f[1], sizeof gSpot.ip); strlcpy(gSpot.ssid, f[2], sizeof gSpot.ssid); return; }
  if (f[0][0] == 'S' && !f[0][1] && k >= 5) { gSpot.bleRate = (uint16_t)atoi(f[2]); gSpot.wifiRate = (uint16_t)atoi(f[3]); gSpot.tracked = (uint16_t)atoi(f[4]); return; }
  if (f[0][0] == 'G' && !f[0][1] && k >= 3) {
    for (int i = 0; i < gSpot.n; i++) if (!strcmp(gSpot.hits[i].id, f[2])) { gSpot.hits[i] = gSpot.hits[--gSpot.n]; break; }
    return;
  }
  if (f[0][0] == 'H' && !f[0][1] && k >= 9) {
    char* tag = (char*)"";                       // the 10th field; spotSplit stops at 10, so a name with '|' can't happen (Pi cleans it)
    if (k >= 10) tag = f[9];
    int i = 0;
    while (i < gSpot.n && strcmp(gSpot.hits[i].id, f[2])) i++;
    if (i == gSpot.n) {
      if (gSpot.n < SpotState::MAX) gSpot.n++;
      else {                                         // full: replace the weakest, oldest hit
        int w = 0;
        for (int j = 1; j < gSpot.n; j++) if (gSpot.hits[j].best < gSpot.hits[w].best || (gSpot.hits[j].best == gSpot.hits[w].best && gSpot.hits[j].lastMs < gSpot.hits[w].lastMs)) w = j;
        i = w;
      }
      gSpot.hits[i] = SpotHit();
      gSpot.hits[i].firstMs = now;
    }
    SpotHit& h = gSpot.hits[i];
    strlcpy(h.id, f[2], sizeof h.id);
    h.proto = f[1][0]; h.cat = f[3][0];
    h.score = (uint8_t)atoi(f[4]); h.best = (uint8_t)atoi(f[5]); h.rssi = (int8_t)atoi(f[6]);
    strlcpy(h.rule, f[7], sizeof h.rule); strlcpy(h.name, f[8], sizeof h.name); strlcpy(h.tag, tag, sizeof h.tag);
    h.lastMs = now;
    return;
  }
  gSpot.bad++;
}
// Bytes written by one Spotter link (conn = its connection handle): split into lines, a partial line kept for the next write.
static void spotFeed(uint16_t conn, const uint8_t* d, size_t n) {
  static uint16_t bufConn[2] = {0xFFFF, 0xFFFF};
  static char buf[2][200];
  static size_t len[2];
  int s = bufConn[0] == conn ? 0 : bufConn[1] == conn ? 1 : -1;
  if (s < 0) { s = bufConn[0] == 0xFFFF ? 0 : 1; bufConn[s] = conn; len[s] = 0; }
  for (size_t i = 0; i < n; i++) {
    const char c = (char)d[i];
    if (c == '\n' || c == '\r') { if (len[s]) { buf[s][len[s]] = 0; spotLine(buf[s]); len[s] = 0; } continue; }
    if (len[s] < sizeof buf[s] - 1) buf[s][len[s]++] = c;
  }
}
// A copy for the UI, with hits not updated for SPOT_STALE_MS dropped, strongest first.
static void spotSnapshot(SpotState& out) {
  Guard gd;
  if (!gSpotP) { out = SpotState(); return; }
  SpotState& gSpot = *gSpotP;
  const uint32_t now = millis();
  for (int i = 0; i < gSpot.n;) { if (now - gSpot.hits[i].lastMs > SPOT_STALE_MS) gSpot.hits[i] = gSpot.hits[--gSpot.n]; else i++; }
  out = gSpot;
  for (int i = 1; i < out.n; i++) for (int j = i; j > 0 && (out.hits[j].best > out.hits[j - 1].best || (out.hits[j].best == out.hits[j - 1].best && out.hits[j].rssi > out.hits[j - 1].rssi)); j--) std::swap(out.hits[j], out.hits[j - 1]);
}
static const char* spotCatName(char c) {
  return c == 'P' ? "Police" : c == 'R' ? "Road cam" : c == 'F' ? "Fleet" : c == 'C' ? "Camera" : c == 'L' ? "Band 14" : c == 'E' ? "Pub safety" : "Device";
}
// A Pi box (pi/) relays the Spotter and its own radio: its hello says "pi..." as the firmware.
static bool spotIsPi(const SpotState& s) { return s.fw[0] == 'p' && s.fw[1] == 'i'; }

// ------------------------------------------------------------------ Pi box alerts on the main screen
// Only a Pi box decides alerts (best >= 70); a bare Spotter's hits stay on the diagnostics page. Your detector always
// wins: the looks show a Pi alert full screen only when the detector is quiet, else as a second row or a status mark.
struct PiView {
  uint8_t link = 0;          // 0 no Pi box, 1 linked, 2 was linked this session and went quiet (shown red)
  #if CYD_STRATA || THEME_STRATA
  char hint[15] = "";       // top existing low-confidence hit, no additional BLE message
#endif
  uint8_t hints = 0;         // hits scoring 50-69: not alerts, counted on the +PI mark
  uint8_t down = 0;          // the Pi's inputs that aren't working (Spotter, an SDR dongle, the USB drive): "+PI ?"
  bool on = false;           // an alert to show
  char kind = 'P';           // 'P' POLICE (gear, likely police vehicle), 'C' CAMERA (plate readers, Flock, cameras)
  char tag[15] = "";         // "Body cam", "Router + Ka" ...
  uint8_t str = 0;           // 1..8, from the signal strength
  bool appr = false;         // getting stronger fast ("approaching" in the Pi's rule text)
  char proto = 'b'; char id[18] = "";
  uint8_t best = 0;
};
static char gPiQuiet[6][18];               // muted (MUTE) or locked out (NOT POLICE) alerts: quiet until they go away
static uint8_t gPiQuietN = 0;
static char gPiMark[48] = "";              // a lock-out for the Pi, sent with the next speed notify (relay.h); under gLock
static bool gPiEver = false;
static char gPiUpdAnswer = 0;              // 'n' NOW / 'l' LATER, sent with the next speed notify (relay.h); under gLock
static uint32_t gPiUpdNowMs = 0;           // when NOW was tapped
static char gPiUpdHidden = 0;              // the state closed on the screen (LATER or OK)
static bool piQuiet(const char* id) { for (int i = 0; i < gPiQuietN; i++) if (!strcmp(gPiQuiet[i], id)) return true; return false; }
static void piQuietAdd(const char* id) {
  if (piQuiet(id)) return;
  if (gPiQuietN < 6) strlcpy(gPiQuiet[gPiQuietN++], id, 18);
  else { memmove(gPiQuiet[0], gPiQuiet[1], 5 * 18); strlcpy(gPiQuiet[5], id, 18); }
}
static const char* piKindWord(char k) { return k == 'C' ? "CAMERA" : "POLICE"; }
static PiView piView() {
  PiView pv;
  SpotState sp; spotSnapshot(sp);
  const bool talking = sp.lastMs && millis() - sp.lastMs < 75000;
  if (!spotIsPi(sp)) return pv;
  if (talking) { pv.link = 1; gPiEver = true; } else { pv.link = gPiEver ? 2 : 0; return pv; }
  pv.down = sp.down;
  for (int q = 0; q < gPiQuietN;) {                        // a quiet alert the Pi no longer sends: forget it
    bool here = false;
    for (int i = 0; i < sp.n; i++) if (!strcmp(sp.hits[i].id, gPiQuiet[q])) here = true;
    if (here) q++; else { memmove(gPiQuiet[q], gPiQuiet[q + 1], (gPiQuietN - q - 1) * 18); gPiQuietN--; }
  }
  for (int i = 0; i < sp.n; i++) {                         // strongest first (spotSnapshot)
    const SpotHit& h = sp.hits[i];
    if (h.best >= 50 && h.best < 70) {
#if CYD_STRATA || THEME_STRATA
      if (!pv.hints) strlcpy(pv.hint, h.tag[0]?h.tag:spotCatName(h.cat), sizeof pv.hint);
#endif
      pv.hints++; continue;
    }
    if (h.best < 70 || pv.on || piQuiet(h.id)) continue;
    pv.on = true;
    pv.kind = (h.cat == 'R' || h.cat == 'C') ? 'C' : 'P';
    if (h.tag[0]) strlcpy(pv.tag, h.tag, sizeof pv.tag);
    else strlcpy(pv.tag, h.cat == 'P' ? "Police gear" : spotCatName(h.cat), sizeof pv.tag);
    int st = ((int)h.rssi + 100) / 5;
    pv.str = (uint8_t)(st < 1 ? 1 : st > 8 ? 8 : st);
    pv.appr = strstr(h.rule, "approach") != nullptr;
    pv.proto = h.proto; strlcpy(pv.id, h.id, sizeof pv.id); pv.best = h.best;
  }
  return pv;
}
// The update screen: what to show (state 0: nothing), and the taps on it.
struct PiUpdateView { char state = 0; char text[41] = ""; bool starting = false; };
static PiUpdateView piUpdateView() {
  PiUpdateView u;
  Guard gd;
  if (!gSpotP || !gSpotP->upd || gSpotP->upd == gPiUpdHidden) return u;
  u.state = gSpotP->upd;
  strlcpy(u.text, gSpotP->updText, sizeof u.text);
  u.starting = u.state == '?' && gPiUpdNowMs && millis() - gPiUpdNowMs < 8000;   // no answer in 8 s: offer again
  return u;
}
static void piUpdateNow() { Guard gd; gPiUpdAnswer = 'n'; const uint32_t t = millis(); gPiUpdNowMs = t ? t : 1; }
static void piUpdateLater() { Guard gd; gPiUpdAnswer = 'l'; gPiUpdHidden = '?'; }
static void piUpdateClose(char state) { Guard gd; gPiUpdHidden = state; }
static void piManualMark(const PiView& pv) {
  if (pv.link!=1) return;
  Guard gd;
  uint32_t now=millis();
  if (gManualId && now-gManualAt<10000) return;
  gManualId=now?now:1; gManualAt=now; gManualState=1;
}
static void piManualStatus(char* buf,size_t n,unsigned& color) {
  Guard gd;
  uint32_t now=millis();
  if ((gManualState==1 || gManualState==2) && now-gManualAt>=5000) {
    gManualState=4; gManualResultAt=now;
  }
  if (gManualState==1 || gManualState==2) { snprintf(buf,n,"Logging"); color=0xFFB000; }
  else if (gManualState>=3 && now-gManualResultAt<2500) {
    snprintf(buf,n,gManualState==3?"Logged":"Not saved");
    color=gManualState==3?0x55E080:0xFF3B30;
  }
}
// The POLICE button on a Pi alert shows what became of the tap: LOGGING, LOGGED or NOT SAVED, then POLICE again.
static const char* piPoliceLabel() {
  static char out[12]; unsigned color = 0; out[0] = 0;
  piManualStatus(out, sizeof out, color);
  if (!out[0]) return "POLICE";
  for (char* p = out; *p; p++) if (*p >= 'a' && *p <= 'z') *p -= 32;
  return out;
}
static void piMute(const PiView& pv) { if (pv.on) piQuietAdd(pv.id); }
static void piLockOut(const PiView& pv) {                 // NOT POLICE: quiet here, and the Pi counts it against the device
  if (!pv.on) return;
  piQuietAdd(pv.id);
  Guard gd;
  snprintf(gPiMark, sizeof gPiMark, "M|N|%c|%s\n", pv.proto, pv.id);
}
// The small mark after "Phone": "+PI" linked, "+PI 2" with two hints, "+PI ?" when one of the Pi's inputs isn't
// working (its phone page says which), "+PI !" when the Pi box went quiet. "" no Pi box.
// alertWord: a look that has no other place for a Pi alert under a radar alert shows "+POLICE" / "+CAMERA" here instead.
static const char* piMarkText(const PiView& pv, char* buf, size_t n, bool alertWord = false) {
  if (pv.link == 0) { buf[0] = 0; return buf; }
  if (alertWord && pv.on) snprintf(buf, n, "+%s", piKindWord(pv.kind));
  else if (pv.link == 2) snprintf(buf, n, "+PI !");
  else if (pv.down) snprintf(buf, n, "+PI ?");
  else if (pv.hints) snprintf(buf, n, "+PI %u", (unsigned)pv.hints);
  else snprintf(buf, n, "+PI");
  return buf;
}
