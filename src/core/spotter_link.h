// spotter_link.h - what the Spotter (a separate ESP32 that listens for police, road-camera and fleet radios; firmware in
// src/spotter/) tells the display, and what the display remembers of it. Part of the core translation unit (see
// core.h). The Spotter pairs with the display like a phone (Menu > Pair phone) and writes text lines to the spotter
// characteristic of the relay (relay.h); docs/SPOTTER.md has the protocol. One line per write, or several separated by
// '\n'; a line may also arrive split over writes.
//   I|<firmware>|<label>|<position>|<signature schema>      hello, on every connect
//   H|<b|w>|<address>|<P|R|F|C>|<score>|<best>|<rssi>|<rule>|<name>   a match, new or still heard (every 10 s)
//   G|<b|w>|<address>                                       not heard for 60 s
//   S|<uptime s>|<ble adv/s>|<wifi frames/s>|<tracked>      status, every 30 s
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
  uint32_t firstMs = 0, lastMs = 0;
  uint32_t odoFirst = 0;     // the odometer (m) when this run of sightings began
  int8_t rssiAvg = 0;        // smoothed signal over the run
  bool ride = false;         // rides along with us (our own phone, the car's Wi-Fi): kept, but never listed or alerted
};
struct SpotState {
  static const int MAX = 12;
  SpotHit hits[MAX];
  int n = 0;
  char fw[12] = "", label[16] = "", pos[10] = "";
  uint32_t helloMs = 0, lastMs = 0;   // last hello / last line of any kind
  uint32_t lines = 0, bad = 0;
  uint16_t bleRate = 0, wifiRate = 0, tracked = 0;
  float odoM = 0;            // metres driven since power-up, from the detector's speed (spotOdoTick)
  uint32_t odoMs = 0;
};
// On the heap, made when a Spotter first talks (1.3 KB of static RAM the CYD doesn't have to spare); under gLock (Guard)
static SpotState* gSpotP = nullptr;
static const uint32_t SPOT_STALE_MS = 90000;   // a hit with no update for this long is dropped (the Spotter sends G at 60 s)

// "Rides along": a hit heard without a break for SPOT_RIDE_M of driving, at a strong, in-car signal, is in our own car
// (a phone, the car's Wi-Fi, an AT&T phone on Band 14). It stays out of the list from then on, and its address is
// remembered (Preferences "spotride") so it's quiet from the start of the next drive too. An alert (best >= 70) is
// never treated this way: a squad car following us stays visible.
static const float SPOT_RIDE_M = 3000;                 // ~1.9 miles
static const uint32_t SPOT_RIDE_GAP_MS = 30000;        // a longer silence starts a new run
static const int SPOT_RIDE_RSSI = -62;                 // Bluetooth / Wi-Fi: about what a device inside the car gives
static const int SPOT_RIDE_RSSI_SDR = -75;             // a Pi box's SDR reports -100 + dB above usual: +25 dB
static const int SPOT_RIDE_MAX = 8;
static char gRide[SPOT_RIDE_MAX][18];                  // remembered ride-along addresses, newest last; under gLock
static int gRideN = 0;
static bool gRideLoaded = false, gRideDirty = false;
static bool spotRideKnown(const char* id) { for (int i = 0; i < gRideN; i++) if (!strcmp(gRide[i], id)) return true; return false; }
static void spotRideAdd(const char* id) {
  if (spotRideKnown(id)) return;
  if (gRideN == SPOT_RIDE_MAX) { memmove(gRide[0], gRide[1], sizeof gRide[0] * (SPOT_RIDE_MAX - 1)); gRideN--; }
  strlcpy(gRide[gRideN++], id, sizeof gRide[0]);
  gRideDirty = true;
}
// From loop() (relayPoll): the odometer, and saving the ride-along list (flash writes stay out of the Bluetooth task).
static void spotOdoTick() {
  if (!gRideLoaded) {
    Preferences p;
    char buf[SPOT_RIDE_MAX * 18 + 1] = "";
    if (p.begin("spotride", true)) { p.getString("ids", buf, sizeof buf); p.end(); }
    Guard gd;
    gRideN = 0;
    for (char* t = strtok(buf, ","); t && gRideN < SPOT_RIDE_MAX; t = strtok(nullptr, ",")) strlcpy(gRide[gRideN++], t, sizeof gRide[0]);
    gRideLoaded = true;
  }
  char save[SPOT_RIDE_MAX * 18 + 1] = "";
  bool dirty = false;
  {
    Guard gd;
    if (gSpotP) {
      const uint32_t now = millis();
      uint32_t dt = gSpotP->odoMs ? now - gSpotP->odoMs : 0;
      if (dt > 2000) dt = 2000;                          // a stall: don't count a long gap at the last speed
      gSpotP->odoMs = now;
      if (g.connected && g.tel.hasSpeed && g.tel.speed > 0 && g.tel.speed < 200)
        gSpotP->odoM += g.tel.speed * 0.44704f * dt / 1000.0f;   // mph (see r8::Telemetry) -> m/s
    }
    if (gRideDirty) {
      gRideDirty = false; dirty = true;
      for (int i = 0; i < gRideN; i++) { if (i) strlcat(save, ",", sizeof save); strlcat(save, gRide[i], sizeof save); }
    }
  }
  if (dirty) { Preferences p; if (p.begin("spotride", false)) { p.putString("ids", save); p.end(); } }
}
static void spotRideClear() {
  { Guard gd; gRideN = 0; gRideDirty = true; if (gSpotP) for (int i = 0; i < gSpotP->n; i++) gSpotP->hits[i].ride = false; }
}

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
  if (f[0][0] == 'S' && !f[0][1] && k >= 5) { gSpot.bleRate = (uint16_t)atoi(f[2]); gSpot.wifiRate = (uint16_t)atoi(f[3]); gSpot.tracked = (uint16_t)atoi(f[4]); return; }
  if (f[0][0] == 'G' && !f[0][1] && k >= 3) {
    for (int i = 0; i < gSpot.n; i++) if (!strcmp(gSpot.hits[i].id, f[2])) { gSpot.hits[i] = gSpot.hits[--gSpot.n]; break; }
    return;
  }
  if (f[0][0] == 'H' && !f[0][1] && k >= 9) {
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
      gSpot.hits[i].lastMs = 0;                       // a new run below
      gSpot.hits[i].ride = spotRideKnown(f[2]);
    }
    SpotHit& h = gSpot.hits[i];
    const int8_t rssi = (int8_t)atoi(f[6]);
    if (!h.lastMs || now - h.lastMs > SPOT_RIDE_GAP_MS) { h.odoFirst = (uint32_t)gSpot.odoM; h.rssiAvg = rssi; }   // a new run
    else h.rssiAvg = (int8_t)((3 * h.rssiAvg + rssi) / 4);
    strlcpy(h.id, f[2], sizeof h.id);
    h.proto = f[1][0]; h.cat = f[3][0];
    h.score = (uint8_t)atoi(f[4]); h.best = (uint8_t)atoi(f[5]); h.rssi = (int8_t)atoi(f[6]);
    strlcpy(h.rule, f[7], sizeof h.rule); strlcpy(h.name, f[8], sizeof h.name);
    h.lastMs = now;
    if (h.best >= 70) h.ride = false;                 // an alert is never hidden
    else if (!h.ride && gSpot.odoM - h.odoFirst >= SPOT_RIDE_M && h.rssiAvg >= (h.proto == 'r' ? SPOT_RIDE_RSSI_SDR : SPOT_RIDE_RSSI)) {
      h.ride = true;
      spotRideAdd(h.id);
    }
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
  // Ride-alongs last, then strongest first.
  auto before = [](const SpotHit& a, const SpotHit& b) {
    if (a.ride != b.ride) return !a.ride;
    return a.best > b.best || (a.best == b.best && a.rssi > b.rssi);
  };
  for (int i = 1; i < out.n; i++) for (int j = i; j > 0 && before(out.hits[j], out.hits[j - 1]); j--) std::swap(out.hits[j], out.hits[j - 1]);
}
// Hits that count (not riding along with us).
static int spotShown(const SpotState& s) { int n = 0; for (int i = 0; i < s.n; i++) n += !s.hits[i].ride; return n; }
static const char* spotCatName(char c) {
  return c == 'P' ? "Police" : c == 'R' ? "Road cam" : c == 'F' ? "Fleet" : c == 'C' ? "Camera" : c == 'L' ? "Band 14" : "Device";
}
// A Pi box (pi/) relays the Spotter and its own radio: its hello says "pi..." as the firmware.
static bool spotIsPi(const SpotState& s) { return s.fw[0] == 'p' && s.fw[1] == 'i'; }
