// spotter_main.cpp - EasyScreen Spotter: a separate ESP32 that listens (receive only) for Bluetooth advertisements and
// Wi-Fi beacons from police and public-safety gear (body cams, in-car video, radar, lightbars, radios), plate readers and
// road cameras, fleet routers and security cameras, and reports matches to the EasyScreen display. docs/SPOTTER.md.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Hardware: any ESP32 dev board (the first one is an ESP32-WROOM-32U with an external 2.4 GHz antenna); an ESP32-C5 adds
// 5 GHz later. Power from the car's USB. No screen, no buttons needed.
//
// What it does:
//  - Bluetooth: continuous passive scan (no scan requests, never advertises while scanning for gear).
//  - Wi-Fi: promiscuous receive of beacons and probe responses only, hopping channels 1-13 (1, 6 and 11 most).
//  - Each sighting is scored by spotter_match.h (signatures from SignalSweep, GPL-3.0). A device is reported from a score
//    of 60; an alert needs one identifying signal (>= 70).
//  - Reports, as text lines (docs/SPOTTER.md), on USB serial (115200: a laptop can log a drive) and to the paired
//    display over Bluetooth. The Spotter pairs with the display like a phone: open Menu > Pair phone on the display
//    while the Spotter is powered; it finds "...Display", pairs, and remembers it.
// USB serial commands: "label <text>", "pos <front|roof|rear|...>", "forget" (forget the display), "status", "help".
#include <Arduino.h>
#include <Preferences.h>
#include <NimBLEDevice.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include "spotter_match.h"

#define SPOTTER_FW "0.1.2"
static const char* SPOT_SVC_UUID = "e5c0a000-7d3b-4c6e-9e1d-53706f747472";   // same as src/core/spotter_link.h
static const char* SPOT_CHR_UUID = "e5c0a001-7d3b-4c6e-9e1d-53706f747472";

static Preferences prefs;
static char gLabel[16] = "Spotter", gPos[10] = "roof";

// ------------------------------------------------------------------ sightings (radio callbacks -> loop)
struct Sighting {
  uint8_t proto;            // 'b' or 'w'
  uint8_t addr[6];          // b: little-endian as the controller gives it; w: BSSID in display order
  uint8_t addrType;         // b only
  int8_t rssi;
  uint8_t len;
  uint8_t data[62];         // b: advertisement payload; w: SSID (not terminated)
};
static QueueHandle_t gQ;
static volatile uint32_t gBleN = 0, gWifiN = 0, gDropN = 0;

// ------------------------------------------------------------------ the display link
static NimBLEAddress gDispAddr;          // the paired display (saved), or a candidate seen advertising
static bool gDispSaved = false, gDispSeen = false;
static uint32_t gDispSeenMs = 0, gNextTryMs = 0;
static NimBLEClient* gCli = nullptr;
static NimBLERemoteCharacteristic* gChr = nullptr;
static volatile bool gLinked = false;
// Hub mode: a Pi box reads this Spotter over USB and relays to the display itself. It sends "hub" every few seconds;
// while those keep coming the Spotter doesn't link to the display (the display has one add-on slot). No "hub" for
// HUB_TIMEOUT_MS (Pi off, still booting, unplugged): back to linking directly.
static uint32_t gHubMs = 0;
static const uint32_t HUB_TIMEOUT_MS = 15000;
static bool hubActive() { return gHubMs && millis() - gHubMs < HUB_TIMEOUT_MS; }

static bool isDisplayName(const std::string& n) {
  return n.size() >= 7 && n.compare(n.size() - 7, 7, "Display") == 0;   // "R8W@Display", "Uniden Display", "V1G2 Display"
}

class ScanCb : public NimBLEAdvertisedDeviceCallbacks {
  void onResult(NimBLEAdvertisedDevice* d) override {
    gBleN++;
    const NimBLEAddress a = d->getAddress();
    if (!gLinked) {                                       // look for the display while not linked
      if (gDispSaved) { if (a == gDispAddr) { gDispSeen = true; gDispSeenMs = millis(); } }
      else if (d->haveName() && isDisplayName(d->getName())) { gDispAddr = a; gDispSeen = true; gDispSeenMs = millis(); }
    }
    Sighting s;
    s.proto = 'b';
    memcpy(s.addr, a.getNative(), 6);
    s.addrType = a.getType() == BLE_ADDR_PUBLIC ? 0 : 1;
    s.rssi = (int8_t)d->getRSSI();
    const size_t n = d->getPayloadLength();
    s.len = (uint8_t)(n > sizeof s.data ? sizeof s.data : n);
    memcpy(s.data, d->getPayload(), s.len);
    if (xQueueSend(gQ, &s, 0) != pdTRUE) gDropN++;
  }
};
static ScanCb scanCb;

static void scanStart() {
  NimBLEScan* sc = NimBLEDevice::getScan();
  if (sc->isScanning()) return;
  sc->setAdvertisedDeviceCallbacks(&scanCb, true);       // wantDuplicates: every advert, for RSSI and liveness
  sc->setActiveScan(false);                              // passive: never sends scan requests
  sc->setInterval(160); sc->setWindow(120);              // 100 ms / 75 ms: leaves the radio some time for Wi-Fi
  sc->setMaxResults(0);                                  // don't keep results in memory
  sc->start(0, nullptr, false);
}

// ------------------------------------------------------------------ Wi-Fi beacons
static void wifiRx(void* buf, wifi_promiscuous_pkt_type_t type) {
  if (type != WIFI_PKT_MGMT) return;
  const wifi_promiscuous_pkt_t* p = (const wifi_promiscuous_pkt_t*)buf;
  const uint8_t* f = p->payload;
  const int len = p->rx_ctrl.sig_len;
  if (len < 38) return;
  const uint8_t st = f[0];
  if (st != 0x80 && st != 0x50) return;                  // beacon, probe response
  gWifiN++;
  Sighting s;
  s.proto = 'w';
  memcpy(s.addr, f + 16, 6);                             // BSSID
  s.addrType = 0;
  s.rssi = (int8_t)p->rx_ctrl.rssi;
  s.len = 0;
  int i = 36;                                            // tagged parameters after the 24-byte header and 12 fixed bytes
  while (i + 2 <= len) {
    const uint8_t id = f[i], l = f[i + 1];
    if (i + 2 + l > len) break;
    if (id == 0) { s.len = l > 32 ? 32 : l; memcpy(s.data, f + i + 2, s.len); break; }
    i += 2 + l;
  }
  if (xQueueSend(gQ, &s, 0) != pdTRUE) gDropN++;             // runs in the Wi-Fi task, not an interrupt
}
static const uint8_t HOP[] = {1, 6, 11, 2, 1, 6, 11, 3, 1, 6, 11, 4, 1, 6, 11, 5, 1, 6, 11, 7, 1, 6, 11, 8, 1, 6, 11, 9, 1, 6, 11, 10, 1, 6, 11, 12, 1, 6, 11, 13};
static void wifiStart() {
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  esp_wifi_set_promiscuous(false);
  wifi_promiscuous_filter_t flt = {.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT};
  esp_wifi_set_promiscuous_filter(&flt);
  esp_wifi_set_promiscuous_rx_cb(&wifiRx);
  esp_wifi_set_promiscuous(true);
  esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE);
}

// ------------------------------------------------------------------ tracked devices and reports
struct Tracked {
  bool used = false;
  char proto = 'b';
  char id[18] = "";
  SpotResult r;
  char name[25] = "";
  int8_t rssi = -127, lastSentRssi = -127;
  uint32_t lastMs = 0, sentMs = 0;
};
static Tracked gT[48];
static uint32_t gHits = 0;

static void send(const char* line) {                     // one report: USB serial, and the display when linked
  Serial.println(line);
  if (gLinked && gChr) {
    char b[200];
    const int n = snprintf(b, sizeof b, "%s\n", line);
    if (!gChr->writeValue((const uint8_t*)b, n > (int)sizeof b - 1 ? sizeof b - 1 : n, false)) Serial.println("# display write failed");
  }
}
static void clean(char* s) { for (char* p = s; *p; p++) if (*p == '|' || *p < 0x20 || *p > 0x7E) *p = ' '; }

static void report(Tracked& t) {
  char name[25]; strlcpy(name, t.name, sizeof name); clean(name);
  char rule[41]; strlcpy(rule, t.r.label, sizeof rule); clean(rule);
  char line[160];
  snprintf(line, sizeof line, "H|%c|%s|%c|%d|%d|%d|%s|%s", t.proto, t.id, SPOT_CAT_CODE[t.r.cat], t.r.score, t.r.best, t.rssi, rule, name);
  send(line);
  t.sentMs = millis(); t.lastSentRssi = t.rssi;
}
static void handle(const Sighting& s) {
  SpotResult r;
  char id[18], name[33] = "";
  if (s.proto == 'b') {
    SpotAdv a;
    spotParseAdv(s.data, s.len, s.addr, s.addrType, a);
    r = spotMatchBle(a);
    spotMacStr(a.addr, id);
    strlcpy(name, a.name, sizeof name);
  } else {
    memcpy(name, s.data, s.len); name[s.len] = 0;
    r = spotMatchWifi(s.addr, name);
    spotMacStr(s.addr, id);
  }
  if (!r.listed()) return;
  int slot = -1, free = -1, oldest = 0;
  for (int i = 0; i < (int)(sizeof gT / sizeof gT[0]); i++) {
    if (gT[i].used && gT[i].proto == s.proto && !strcmp(gT[i].id, id)) { slot = i; break; }
    if (!gT[i].used && free < 0) free = i;
    if (gT[i].lastMs < gT[oldest].lastMs) oldest = i;
  }
  const bool isNew = slot < 0;
  if (isNew) { slot = free >= 0 ? free : oldest; gT[slot] = Tracked(); gT[slot].used = true; gT[slot].proto = (char)s.proto; strlcpy(gT[slot].id, id, sizeof gT[slot].id); gHits++; }
  Tracked& t = gT[slot];
  if (r.score > t.r.score || isNew) t.r = r;
  if (name[0]) strlcpy(t.name, name, sizeof t.name);
  t.rssi = s.rssi; t.lastMs = millis();
  // New: report now. Known: every 10 s, or at once when it got 6 dB closer (approaching).
  if (isNew || millis() - t.sentMs > 10000 || t.rssi - t.lastSentRssi >= 6) report(t);
}
static void expire() {
  for (auto& t : gT) if (t.used && millis() - t.lastMs > 60000) {
    char line[40]; snprintf(line, sizeof line, "G|%c|%s", t.proto, t.id);
    send(line);
    t.used = false;
  }
}
static int tracked() { int n = 0; for (auto& t : gT) n += t.used; return n; }
static void hello() {
  char line[80]; snprintf(line, sizeof line, "I|%s|%s|%s|%d", SPOTTER_FW, gLabel, gPos, SPOTTER_SIG_SCHEMA);
  send(line);
}

// ------------------------------------------------------------------ connect / pair with the display
static void linkLost() { gLinked = false; gChr = nullptr; }
class CliCb : public NimBLEClientCallbacks {
  void onDisconnect(NimBLEClient*) override { if (gLinked) Serial.println("# display link lost"); linkLost(); }
};
static CliCb cliCb;
static void tryLink() {
  if (hubActive()) return;
  if (gLinked || !gDispSeen || millis() < gNextTryMs || millis() - gDispSeenMs > 15000) return;
  gNextTryMs = millis() + 20000;                          // whatever happens, not again for 20 s
  NimBLEScan* sc = NimBLEDevice::getScan();
  sc->stop();
  esp_wifi_set_promiscuous(false);                       // the radio to Bluetooth for the connect and pairing
  Serial.printf("# connecting to display %s\n", gDispAddr.toString().c_str());
  if (!gCli) { gCli = NimBLEDevice::createClient(); gCli->setClientCallbacks(&cliCb, false); gCli->setConnectTimeout(6); }
  bool ok = gCli->connect(gDispAddr, false);
  if (ok && !gCli->secureConnection()) { Serial.println("# pairing refused: open Menu > Pair phone on the display"); ok = false; }
  NimBLERemoteCharacteristic* c = nullptr;
  if (ok) {
    NimBLERemoteService* sv = gCli->getService(SPOT_SVC_UUID);
    c = sv ? sv->getCharacteristic(SPOT_CHR_UUID) : nullptr;
    if (!c) { Serial.println("# this display has no Spotter service (update its firmware)"); ok = false; }
  }
  if (ok) {
    gChr = c; gLinked = true;
    Serial.printf("# linked to display %s\n", gDispAddr.toString().c_str());
    if (!gDispSaved) { prefs.putString("disp", gDispAddr.toString().c_str()); prefs.putUChar("dtype", gDispAddr.getType()); gDispSaved = true; }
    hello();
    for (auto& t : gT) if (t.used) report(t);            // what is around right now
  } else if (gCli->isConnected()) gCli->disconnect();
  gDispSeen = false;
  esp_wifi_set_promiscuous(true);
  scanStart();
}

// ------------------------------------------------------------------ USB commands
static void command(char* l) {
  while (*l == ' ') l++;
  if (!strncmp(l, "label ", 6)) { strlcpy(gLabel, l + 6, sizeof gLabel); clean(gLabel); prefs.putString("label", gLabel); hello(); }
  else if (!strncmp(l, "pos ", 4)) { strlcpy(gPos, l + 4, sizeof gPos); clean(gPos); prefs.putString("pos", gPos); hello(); }
  else if (!strcmp(l, "forget")) {
    prefs.remove("disp"); gDispSaved = false;
    if (gCli && gCli->isConnected()) gCli->disconnect();
    NimBLEDevice::deleteAllBonds();
    Serial.println("# display forgotten: open Menu > Pair phone on the display to pair again");
  } else if (!strcmp(l, "hub")) {
    const bool was = hubActive();
    gHubMs = millis();
    if (!was) {
      Serial.println("# hub mode: a Pi box relays to the display");
      if (gCli && gCli->isConnected()) gCli->disconnect();   // free the display's add-on slot for the Pi
      hello();
    }
  } else if (!strcmp(l, "status")) {
    Serial.printf("# %s %s, display %s (%s%s), %d tracked, %u hits, %u dropped sightings, heap %u\n", gLabel, gPos,
                  gDispSaved ? gDispAddr.toString().c_str() : "none", gLinked ? "linked" : "not linked", hubActive() ? ", via Pi box" : "", tracked(),
                  (unsigned)gHits, (unsigned)gDropN, (unsigned)ESP.getFreeHeap());
  } else if (!strcmp(l, "help")) Serial.println("# commands: label <text> | pos <front|roof|rear> | forget | status | hub (Pi box heartbeat)");
  // Anything else is ignored silently: the EasyScreen installer page and serial monitors send their own probe lines.
}

// ------------------------------------------------------------------ setup / loop
void setup() {
  Serial.begin(115200);
  delay(200);
  prefs.begin("spotter", false);
  strlcpy(gLabel, prefs.getString("label", "Spotter").c_str(), sizeof gLabel);
  strlcpy(gPos, prefs.getString("pos", "roof").c_str(), sizeof gPos);
  const String d = prefs.getString("disp", "");
  if (d.length()) { gDispAddr = NimBLEAddress(d.c_str(), prefs.getUChar("dtype", BLE_ADDR_PUBLIC)); gDispSaved = true; }
  Serial.printf("# EasyScreen Spotter %s, %d signatures (SignalSweep schema %d), display %s\n", SPOTTER_FW, SPOT_SIG_N,
                SPOTTER_SIG_SCHEMA, gDispSaved ? d.c_str() : "not paired yet");
  gQ = xQueueCreate(64, sizeof(Sighting));
  NimBLEDevice::init("EasyScreen-Spotter");
  NimBLEDevice::setSecurityAuth(true, false, true);      // bond, no MITM (no screen), secure connections
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
  NimBLEDevice::setMTU(247);
  wifiStart();
  scanStart();
  hello();
}

void loop() {
  static uint32_t hopMs = 0, statMs = 0, expMs = 0, lastBle = 0, lastWifi = 0;
  static uint8_t hop = 0;
  static char cmd[64]; static size_t cl = 0;
  Sighting s;
  const uint32_t until = millis() + 20;
  while (millis() < until && xQueueReceive(gQ, &s, pdMS_TO_TICKS(5)) == pdTRUE) handle(s);
  const uint32_t now = millis();
  if (now - hopMs >= 150) { hopMs = now; hop = (hop + 1) % sizeof HOP; esp_wifi_set_channel(HOP[hop], WIFI_SECOND_CHAN_NONE); }
  if (now - expMs >= 2000) { expMs = now; expire(); }
  if (now - statMs >= 30000) {
    const uint32_t dt = (now - statMs) / 1000 ? (now - statMs) / 1000 : 1;
    char line[64];
    snprintf(line, sizeof line, "S|%lu|%lu|%lu|%d", (unsigned long)(now / 1000), (unsigned long)((gBleN - lastBle) / dt),
             (unsigned long)((gWifiN - lastWifi) / dt), tracked());
    lastBle = gBleN; lastWifi = gWifiN; statMs = now;
    send(line);
  }
  { static bool hubWas = false; const bool h = hubActive();
    if (hubWas && !h) Serial.println("# hub mode ended (no Pi box heartbeat): linking to the display directly");
    hubWas = h; }
  tryLink();
  while (Serial.available()) {
    const char c = (char)Serial.read();
    if (c == '\n' || c == '\r') { if (cl) { cmd[cl] = 0; command(cmd); cl = 0; } }
    else if (cl < sizeof cmd - 1) cmd[cl++] = c;
  }
}
