// spotter_main.cpp - EasyScreen Spotter: a separate ESP32 that listens (receive only) for Bluetooth advertisements and
// Wi-Fi beacons from police and public-safety gear (body cams, in-car video, radar, lightbars, radios), plate readers and
// road cameras, fleet routers and security cameras, and reports matches to the EasyScreen display. docs/SPOTTER.md.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Hardware: any ESP32 dev board (the first one is an ESP32-WROOM-32U with an external 2.4 GHz antenna). An ESP32-C5 can
// be a second Spotter for 5 GHz Wi-Fi only (env spotter_esp32c5: no Bluetooth). Power from the car's USB. No screen.
//
// It's one half of a kit: the Spotter is plugged into the Pi box (pi/) by USB, and the Pi relays to the display together
// with its own SDR listening and the decisions (rides along, combinations, lockouts). The Spotter itself has no Bluetooth
// link to anything: its radio time goes to listening.
//
// What it does:
//  - Bluetooth: continuous passive scan (no scan requests, never advertises).
//  - Wi-Fi: promiscuous receive of beacons and probe responses only, hopping channels 1-13 (1, 6 and 11 most).
//  - Each sighting is scored by spotter_match.h (signatures from SignalSweep, GPL-3.0). A device is reported from a score
//    of 60; an alert needs one identifying signal (>= 70).
//  - Reports, as text lines (docs/SPOTTER.md), on USB serial at 115200: to the Pi box, or a laptop logging a drive.
// USB serial commands: "label <text>", "pos <front|roof|rear|...>", "hello" (send the I line again), "status", "help".
// "hub" (the Pi box's heartbeat from Spotter 0.1.2) is accepted and ignored.
#include <Arduino.h>
#include <Preferences.h>
#include "soc/soc_caps.h"
#include "sdkconfig.h"
#if CONFIG_IDF_TARGET_ESP32C5
#define SPOTTER_5G 1          // the 5 GHz Spotter: all its radio time goes to 5 GHz Wi-Fi
#else
#define SPOTTER_5G 0
#include <NimBLEDevice.h>
#endif
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_system.h>
#include <atomic>
#include "spotter_match.h"

#define SPOTTER_FW "0.3.4"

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
static std::atomic<uint32_t> gBleN{0}, gWifiN{0}, gDropN{0};
static uint32_t gBleRecoveries = 0, gWifiRecoveries = 0;
static bool gWifiReady = false;
static uint8_t gHopFailures = 0;
static constexpr uint32_t RADIO_CHECK_MS = 5000;

#if !SPOTTER_5G
class ScanCb : public NimBLEAdvertisedDeviceCallbacks {
  void onResult(NimBLEAdvertisedDevice* d) override {
    gBleN++;
    const NimBLEAddress a = d->getAddress();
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

static bool scanStart() {
  NimBLEScan* sc = NimBLEDevice::getScan();
  if (sc->isScanning()) return true;
  sc->setAdvertisedDeviceCallbacks(&scanCb, true);       // wantDuplicates: every advert, for RSSI and liveness
  sc->setActiveScan(false);                              // passive: never sends scan requests
  sc->setInterval(160); sc->setWindow(120);              // 100 ms / 75 ms: leaves the radio some time for Wi-Fi
  sc->setMaxResults(0);                                  // don't keep results in memory
  return sc->start(0, nullptr, false);
}
static bool scanRunning() { return NimBLEDevice::getScan()->isScanning(); }
#else
static bool scanRunning() { return false; }
#endif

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
#if SPOTTER_5G
// US 5 GHz channels, receive only. 36-48 and 149-165 (where most routers sit) come round twice as often as the rest.
static const uint8_t HOP[] = {36, 40, 44, 48, 149, 153, 157, 161, 165, 52, 56, 60, 64,
                              36, 40, 44, 48, 149, 153, 157, 161, 165, 100, 104, 108, 112, 116,
                              36, 40, 44, 48, 149, 153, 157, 161, 165, 120, 124, 128, 132, 136, 140, 144};
static const uint32_t HOP_MS = 120;              // a little over one beacon interval (102 ms)
#else
static const uint32_t HOP_MS = 150;
static const uint8_t HOP[] = {1, 6, 11, 2, 1, 6, 11, 3, 1, 6, 11, 4, 1, 6, 11, 5, 1, 6, 11, 7, 1, 6, 11, 8, 1, 6, 11, 9, 1, 6, 11, 10, 1, 6, 11, 12, 1, 6, 11, 13};
#endif
static bool wifiStart() {
  if (!WiFi.mode(WIFI_STA)) return false;
  WiFi.disconnect();
#if SPOTTER_5G
  if (esp_wifi_set_country_code("US", true) != ESP_OK) return false;
  if (esp_wifi_set_band_mode(WIFI_BAND_MODE_5G_ONLY) != ESP_OK) return false;
#endif
  if (esp_wifi_set_promiscuous(false) != ESP_OK) return false;
  wifi_promiscuous_filter_t flt = {.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT};
  return esp_wifi_set_promiscuous_filter(&flt) == ESP_OK &&
         esp_wifi_set_promiscuous_rx_cb(&wifiRx) == ESP_OK &&
         esp_wifi_set_channel(HOP[0], WIFI_SECOND_CHAN_NONE) == ESP_OK &&
         esp_wifi_set_promiscuous(true) == ESP_OK;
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

static void send(const char* line) { Serial.println(line); }   // one report, to the Pi box (or a laptop) over USB
static void clean(char* s) { for (char* p = s; *p; p++) if (*p == '|' || *p < 0x20 || *p > 0x7E) *p = ' '; }

static void report(Tracked& t) {
  char name[25]; strlcpy(name, t.name, sizeof name); clean(name);
  char rule[41]; strlcpy(rule, t.r.label, sizeof rule); clean(rule);
  char line[160];
  snprintf(line, sizeof line, "H|%c|%s|%c|%d|%d|%d|%s|%s", t.proto, t.id, SPOT_CAT_CODE[t.r.cat], t.r.score, t.r.best, t.rssi, rule, name);
  send(line);
  t.sentMs = millis(); t.lastSentRssi = t.rssi;
}
// Strong devices that match no rule: "U|b|<addr>|<rssi>|<pub 0/1>|<company id hex or ->|<uuid16s, or ->|<name>" and
// "U|w|<bssid>|<rssi>|1|-|-|<ssid>", each at most every 5 seconds (so the signal can be seen to rise and fall). The Pi box learns new police gear from these (devices
// that keep turning up next to cars you marked as police) and drops what turns up next to the ones you marked not.
static const int U_RSSI = -75;
struct Unk { uint8_t key[7]; uint32_t ms; };
static Unk gU[96];
static void reportUnknown(char proto, const uint8_t addr[6], int8_t rssi, bool pub, const SpotAdv* a, const char* name) {
  if (rssi < U_RSSI) return;
  const uint32_t now = millis();
  int slot = 0;
  for (int i = 0; i < (int)(sizeof gU / sizeof gU[0]); i++) {
    if (gU[i].key[0] == (uint8_t)proto && !memcmp(gU[i].key + 1, addr, 6)) {
      if (now - gU[i].ms < 5000) return;
      slot = i; break;
    }
    if (gU[i].ms < gU[slot].ms) slot = i;
  }
  gU[slot].key[0] = (uint8_t)proto; memcpy(gU[slot].key + 1, addr, 6); gU[slot].ms = now ? now : 1;
  char mac[18]; spotMacStr(addr, mac);
  char cid[8] = "-", u16[40] = "-", nm[33];
  if (a && a->mfg && a->mfgLen >= 2) snprintf(cid, sizeof cid, "%04x", a->mfg[0] | (a->mfg[1] << 8));
  if (a && a->n16) { int o = 0; for (int i = 0; i < a->n16 && i < 4; i++) o += snprintf(u16 + o, sizeof u16 - o, "%s%04x", i ? "," : "", a->uuid16[i]); }
  strlcpy(nm, name ? name : "", sizeof nm); clean(nm);
  char line[120];
  snprintf(line, sizeof line, "U|%c|%s|%d|%d|%s|%s|%s", proto, mac, rssi, pub ? 1 : 0, cid, u16, nm);
  send(line);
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
    if (!r.listed()) { reportUnknown('b', a.addr, s.rssi, a.publicAddr, &a, a.name); return; }
  } else {
    memcpy(name, s.data, s.len); name[s.len] = 0;
    r = spotMatchWifi(s.addr, name);
    spotMacStr(s.addr, id);
    if (!r.listed()) { reportUnknown('w', s.addr, s.rssi, true, nullptr, name); return; }
  }
  int slot = -1, free = -1, oldest = 0;
  for (int i = 0; i < (int)(sizeof gT / sizeof gT[0]); i++) {
    if (gT[i].used && gT[i].proto == s.proto && !strcmp(gT[i].id, id)) { slot = i; break; }
    if (!gT[i].used && free < 0) free = i;
    if (gT[i].lastMs < gT[oldest].lastMs) oldest = i;
  }
  const bool isNew = slot < 0;
  if (isNew) { slot = free >= 0 ? free : oldest; gT[slot] = Tracked(); gT[slot].used = true; gT[slot].proto = (char)s.proto; strlcpy(gT[slot].id, id, sizeof gT[slot].id); gHits++; }
  Tracked& t = gT[slot];
  bool stronger = false;
  if (isNew) t.r = r;
  else stronger = spotMerge(t.r, r);
  if (name[0]) strlcpy(t.name, name, sizeof t.name);
  t.rssi = s.rssi; t.lastMs = millis();
  // New: report now. Known: every 10 s, or at once when it got 6 dB closer (approaching).
  if (isNew || stronger || millis() - t.sentMs > 10000 || t.rssi - t.lastSentRssi >= 6) report(t);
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
  // The 5 GHz board adds a sixth field, so the Pi can tell the two apart whatever port each is on.
  char line[80]; snprintf(line, sizeof line, "I|%s|%s|%s|%d%s", SPOTTER_FW, gLabel, gPos, SPOTTER_SIG_SCHEMA, SPOTTER_5G ? "|5" : "");
  send(line);
}

// Optional Pi-only diagnostics. Older readers ignore the unfamiliar line.
static void diagnostics() {
  char line[128];
  snprintf(line, sizeof line, "D|%u|%u|%lu|%lu|%lu|%u|%u",
           (unsigned)esp_reset_reason(), (unsigned)ESP.getFreeHeap(),
           (unsigned long)gDropN.load(), (unsigned long)gBleRecoveries,
           (unsigned long)gWifiRecoveries, (unsigned)scanRunning(),
           (unsigned)gWifiReady);
  send(line);
}

// ------------------------------------------------------------------ USB commands
static void command(char* l) {
  while (*l == ' ') l++;
  if (!strncmp(l, "label ", 6)) { strlcpy(gLabel, l + 6, sizeof gLabel); clean(gLabel); prefs.putString("label", gLabel); hello(); }
  else if (!strncmp(l, "pos ", 4)) { strlcpy(gPos, l + 4, sizeof gPos); clean(gPos); prefs.putString("pos", gPos); hello(); }
  else if (!strcmp(l, "hello")) { hello(); diagnostics(); for (auto& t : gT) if (t.used) report(t); }   // and what's around right now
  else if (!strcmp(l, "hub")) {}                         // Spotter 0.1.2's Pi heartbeat: nothing to do now
  else if (!strcmp(l, "status")) {
    Serial.printf("# %s %s, %d tracked, %u hits, %u dropped sightings, heap %u\n", gLabel, gPos, tracked(),
                  (unsigned)gHits, (unsigned)gDropN.load(), (unsigned)ESP.getFreeHeap());
    diagnostics();
  } else if (!strcmp(l, "help")) Serial.println("# commands: label <text> | pos <front|roof|rear> | hello | status");
  // Anything else is ignored silently: the EasyScreen installer page and serial monitors send their own probe lines.
}

// ------------------------------------------------------------------ setup / loop
void setup() {
  Serial.begin(115200);
  delay(200);
  prefs.begin("spotter", false);
  strlcpy(gLabel, prefs.getString("label", SPOTTER_5G ? "Spotter 5G" : "Spotter").c_str(), sizeof gLabel);
  strlcpy(gPos, prefs.getString("pos", "roof").c_str(), sizeof gPos);
  prefs.remove("disp"); prefs.remove("dtype");          // left by 0.1.x, which linked to the display itself
  Serial.printf("# EasyScreen Spotter %s, %d signatures (SignalSweep schema %d), USB only (Pi box)\n", SPOTTER_FW, SPOT_SIG_N,
                SPOTTER_SIG_SCHEMA);
  gQ = xQueueCreate(64, sizeof(Sighting));
  if (!gQ) {  // Do not start radio callbacks with a null queue.
    Serial.println("# sighting queue allocation failed; restarting");
    delay(5000);
    ESP.restart();
    return;
  }
#if !SPOTTER_5G
  NimBLEDevice::init("EasyScreen-Spotter");
#endif
  gWifiReady = wifiStart();
#if !SPOTTER_5G
  scanStart();
#endif
  hello();
  diagnostics();
}

void loop() {
  static uint32_t hopMs = 0, statMs = 0, expMs = 0, checkMs = 0, lastBle = 0, lastWifi = 0;
  static uint8_t hop = 0;
  static char cmd[64]; static size_t cl = 0;
  Sighting s;
  const uint32_t started = millis();
  while (millis() - started < 20 && xQueueReceive(gQ, &s, pdMS_TO_TICKS(5)) == pdTRUE) handle(s);
  const uint32_t now = millis();
  if (gWifiReady && now - hopMs >= HOP_MS) {
    hopMs = now; hop = (hop + 1) % sizeof HOP;
    if (esp_wifi_set_channel(HOP[hop], WIFI_SECOND_CHAN_NONE) == ESP_OK) gHopFailures = 0;
    else if (++gHopFailures >= 3) gWifiReady = false;
  }
  // Quiet air is normal. Recover only when the radio API confirms a stopped
  // scan or repeated channel failures; bound attempts to once per five seconds.
  if (now - checkMs >= RADIO_CHECK_MS) {
    checkMs = now;
#if !SPOTTER_5G
    if (!scanRunning()) {
      ++gBleRecoveries;
      scanStart();
    }
#endif
    bool promiscuous = false;
    if (!gWifiReady || esp_wifi_get_promiscuous(&promiscuous) != ESP_OK || !promiscuous) {
      ++gWifiRecoveries;
      gWifiReady = wifiStart();
      gHopFailures = 0;
    }
  }
  if (now - expMs >= 2000) { expMs = now; expire(); }
  if (now - statMs >= 5000) {
    const uint32_t dt = now - statMs;
    const uint32_t ble = gBleN.load(), wifi = gWifiN.load();
    char line[64];
    snprintf(line, sizeof line, "S|%lu|%lu|%lu|%d", (unsigned long)(now / 1000), (unsigned long)((uint64_t)(ble - lastBle) * 1000 / dt),
             (unsigned long)((uint64_t)(wifi - lastWifi) * 1000 / dt), tracked());
    lastBle = ble; lastWifi = wifi; statMs = now;
    send(line);
    diagnostics();
  }
  while (Serial.available()) {
    const char c = (char)Serial.read();
    if (c == '\n' || c == '\r') { if (cl) { cmd[cl] = 0; command(cmd); cl = 0; } }
    else if (cl < sizeof cmd - 1) cmd[cl++] = c;
  }
}
