// ble_link.h - the BLE client side: scan callbacks, the detector picker's list, telemetry and alert handlers.
// Part of the core translation unit (see core.h).
#pragma once
// ------------------------------------------------------------------ BLE client
#if !DEMO_MODE

static NimBLEAddress* gFoundAddr = nullptr;
static volatile bool gCmdReq = false;    // "!cmd <text>": write <text> to the detector's command characteristic
static char gCmdTxt[64];
static volatile bool gSetReq = false;    // "!settings": hex dump of Settings1/2 + 0x2901 names, for diffing menu changes
static volatile bool gScanReq = false;   // "!scan" on USB: one scan while linked, to list nearby detectors
static std::string gDetName, gDetMfg;   // name / manufacturer data of the real detector, copied by the relay
// Radenso DS1 support (-DDETECTOR_DS1=1). The DS1 speaks the Uniden GATT layout with its own packet details (ds1_protocol.h).
// The phone relay is Uniden-only: with a DS1 linked it is not advertised. DS1 detector writes (mute, lock-out, settings)
// are off unless -DDS1_WRITES=1: the Uniden setting numbers are not the DS1's.
#ifndef TEST_HOOKS
#define TEST_HOOKS 0   // USB test commands (!stall, !relayname, !advmfr, !advsr, !pick, !pickgo); tester builds only
#endif
#ifndef DETECTOR_STYLE_ADDR
#define DETECTOR_STYLE_ADDR BOARD_RANDOM_ADDR_SAFE   // 0 on a classic ESP32 (CYD): a RANDOM own address also turns on rotating private addresses there
#endif
#ifndef DETECTOR_DS1
#define DETECTOR_DS1 0
#endif
#ifndef DETECTOR_ADDR_DS1
#define DETECTOR_ADDR_DS1 1   // 1 = DS1-style display address (Nexus and Highway Radar DS1 on Android); 0 = Uniden-style (Highway Radar Uniden on Android)
#endif
#ifndef DS1_WRITES
#define DS1_WRITES 0
#endif
static volatile bool gDs1Probe = false;   // linked detector identified as a DS1 from its firmware string (name was empty)
#if DETECTOR_DS1
static bool ds1Now() { return gDs1Probe || ds1::nameIsDs1(gDetName); }
#else
static bool ds1Now() { return false; }
#endif
// The saved detector (flash, "r8relay" addr/atype; set on the first link or with "!det <addr>"). Once one is saved
// the display stays with it: a scan only matches that address, never another Uniden that happens to be nearby
// (it used to fall back to the R4W, save it and advertise as "R4W@Display" while the R8W was busy).
static std::string gSavedAddr;
// Detectors this display has linked to before (up to 4), each with the identity the relay copies (name, advertised
// manufacturer byte, Device Information strings). With auto-switch on, the display links to whichever of them it finds
// and the relay presents itself as that detector. Kept in flash ("r8relay"/"kd").
struct KnownDet { char addr[18]; uint8_t type; char name[24]; uint8_t mfgLen; uint8_t mfg[8]; char di[4][40]; };
static const int KD_MAX = 4;
static KnownDet gKD[KD_MAX]; static int gKDn = 0; static bool gAutoSw = AUTOSWITCH;
static int kdFind(const std::string& a) { for (int i = 0; i < gKDn; i++) if (!strcasecmp(gKD[i].addr, a.c_str())) return i; return -1; }
static uint8_t gSavedType = 0;
// Detector picker (Menu > Detector): every Uniden seen while the page is open, so the user picks one. No restart.
struct PickDet { char addr[18]; char name[20]; uint8_t type; int rssi; bool pairing; uint32_t seen; };
static PickDet gPick[6]; static int gPickN = 0;
static volatile bool gPickOpen = false;           // UI: the picker page is open (scan now and then while linked)
static volatile bool gPickGo = false;             // UI: switch to gPickAddr
static char gPickAddr[18] = ""; static char gPickName[20] = ""; static uint8_t gPickType = 0;
static volatile int gPickState = 0;               // 0 idle, 1 connecting, 2 connected, 3 refused pairing (not in BT pairing mode)
static uint32_t gPairBackoffMs = 0;             // after a refused pairing (10 s doubling to 60 s; 5 s while picking)

static bool nameMatches(const std::string& n) {
  std::string l;
  for (size_t i = 0; i < n.size(); i++) l.push_back((char)tolower((unsigned char)n[i]));
  if (l.find("display") != std::string::npos) return false;   // another display's relay (or our own), not a detector
#if DETECTOR_V1
  if (v1::nameIsV1(n)) return true;                            // Valentine One Gen2 / V1connection LE
#endif
#if DETECTOR_DS1
  if (ds1::nameIsDs1(n)) return true;                          // Radenso DS1
#endif
  if (l.find("r8") != std::string::npos || l.find("uniden") != std::string::npos) return true;   // R8, R8W
  return l.compare(0, 2, "r4") == 0 || l.compare(0, 2, "r9") == 0;                                // R4, R4W, R9, R9W (name starts with it)
}

class ScanCb : public NimBLEAdvertisedDeviceCallbacks {
  void onResult(NimBLEAdvertisedDevice* d) override {
    std::string addr = d->getAddress().toString();
    std::string name = d->getName();
#if DETECTOR_V1
    if (!v1::nameIsV1(name) && d->isAdvertisingService(NimBLEUUID(v1::UUID_SERVICE))) name = name.empty() ? "V1connection" : "V1 " + name;
#endif
#if DETECTOR_ESCORT
    // Escort/Cobra are matched by their advertised service id (Vortex's method), not just the name. The Escort M2 dash cam
    // advertises the Cobra service id but is not a detector, so exclude it by name.
    bool escSvc = d->isAdvertisingService(NimBLEUUID(esc::uuid::ESCORT_SERVICE));
    bool cobraSvc = d->isAdvertisingService(NimBLEUUID(esc::uuid::COBRA_IRADAR_SERVICE));
    if (name == "M2") escSvc = cobraSvc = false;
    bool escMatch = escSvc || cobraSvc || esc::nameLooksEscort(name) || (esc::nameLooksCobra(name) && name != "M2");
    if (escMatch && name.empty()) name = cobraSvc ? "Cobra" : "Escort";
#else
    const bool escMatch = false;
#endif
    Serial.printf("[scan] %s  \"%s\"  rssi %d\n", addr.c_str(), name.c_str(), d->getRSSI());
    if (nameMatches(name) || escMatch) {     // raw advertisement of every detector-looking device, to find a "pairing mode" marker
      const uint8_t* pl = d->getPayload(); size_t pn = d->getPayloadLength();
      char hx[200]; size_t k = 0;
      for (size_t i = 0; i < pn && k + 3 < sizeof hx; i++) k += snprintf(hx + k, sizeof hx - k, "%02x", pl[i]);
      hx[k] = 0;
      Serial.printf("[adv] %s type=%d advtype=%d conn=%d len=%u %s\n", name.c_str(), d->getAddressType(), d->getAdvType(),
                    d->isConnectable(), (unsigned)pn, hx);
    }
    if (nameMatches(name) || escMatch) {
      bool pm = v1Name(name) || escMatch || (d->haveManufacturerData() && d->getManufacturerData() == std::string("\x01", 1));
      uint8_t atype = d->getAddress().getType();
      if (addr == "00:00:00:00:00:00") {
        // A bonded R8 shows up here with an all-zero address (resolved privately by the stack). Its name ends with
        // its address's last byte ("R8@xx" -> ...:38), so take the matching bonded detector's address.
        size_t at = name.find('@');
        std::string suf = at == std::string::npos ? std::string() : name.substr(at + 1);
        addr.clear();
        for (int b = 0; suf.size() == 2 && b < NimBLEDevice::getNumBonds(); b++) {
          std::string ba = NimBLEDevice::getBondedAddress(b).toString();
          if (ba.size() == 17 && !strcasecmp(ba.c_str() + 15, suf.c_str()) && (ba.compare(0, 12, "e0:00:00:00:") == 0 || (DETECTOR_DS1 && ba.compare(0, 9, "e0:00:01:") == 0))) { addr = ba; atype = 1; }
        }
      }
      if (!addr.empty()) {
      Guard gd;
      int k = -1;
      for (int i = 0; i < gPickN; i++) if (!strcasecmp(gPick[i].addr, addr.c_str())) k = i;
      if (k < 0) {
        if (gPickN < 6) k = gPickN++;
        else { k = 0; for (int i = 1; i < 6; i++) if (gPick[i].seen < gPick[k].seen) k = i; }
        strlcpy(gPick[k].addr, addr.c_str(), sizeof gPick[k].addr);
      }
      strlcpy(gPick[k].name, name.c_str(), sizeof gPick[k].name);
      gPick[k].type = atype; gPick[k].rssi = d->getRSSI(); gPick[k].pairing = pm; gPick[k].seen = millis();
      }
      addr = d->getAddress().toString();
    }
    bool match;
    if (R8_ADDRESS[0]) match = strcasecmp(addr.c_str(), R8_ADDRESS) == 0;                // pinned at build time
    else if (!gSavedAddr.empty()) match = strcasecmp(addr.c_str(), gSavedAddr.c_str()) == 0 || (gAutoSw && kdFind(addr) >= 0);  // the saved one, or (auto-switch) any detector linked before
    // None saved (first setup, or Menu > Detector > Find): only a detector in BT pairing mode. Its advertisement carries
    // manufacturer data 0x01 in pairing mode and 0x00 otherwise (seen on R8, R8W, R4W), so a detector already paired
    // and switched on nearby (e.g. the R8W) is not picked by mistake.
    else match = (nameMatches(name) && (v1Name(name) || (d->haveManufacturerData() && d->getManufacturerData() == std::string("\x01", 1)))) || escMatch;   // a V1 or Escort/Cobra has no pairing mode
    if (match && !gFoundAddr) {
      gFoundAddr = new NimBLEAddress(d->getAddress());
      gDetName = name;
      gDetMfg = d->haveManufacturerData() ? d->getManufacturerData() : std::string();
      NimBLEDevice::getScan()->stop();
    }
  }
};

class ClientCb : public NimBLEClientCallbacks {
  void onConnect(NimBLEClient*) override { dlog("[ble] connected"); }
  void onDisconnect(NimBLEClient*) override { dlog("[ble] detector link lost (phones:%d)", (int)gPhone); }
};

static void handleTelemetry(const std::string& s, bool fromNotify) {
  r8::Telemetry t;
  bool ok = ds1Now() ? ds1::parseTelemetry(s, t) : r8::parseTelemetry(s, t);
  static uint32_t n = 0;
  n++;
  if (n <= 5 || n % 30 == 0) Serial.printf("[tel] #%u %s%s\n", (unsigned)n, ok ? "" : "(UNPARSED) ", s.c_str());
  Guard gd;
  strlcpy(g.lastRaw, s.c_str(), sizeof g.lastRaw);
  if (fromNotify) g.notifyCount++;
  if (ok) { g.tel = t; g.telMs = millis(); g.pktOk++; }
  else { g.pktBad++; dg::C.telBad++; dg::raw('T', s); if (dg::C.telBad <= 5) dlog("[tel] unparsed: %.40s", s.c_str()); }
  if (n <= 3 || n % 200 == 0) dg::raw('T', s);
}

static void handleAlerts(const std::string& s, bool fromNotify) {
  static std::string lastLogged;
  if (s != lastLogged) {
    lastLogged = s;
    dg::raw('A', s);
    Serial.printf("[alert] %s%s\n", fromNotify ? "" : "(read) ", s.c_str());
  }
  r8::AlertSnapshot a;
  if (!(ds1Now() ? ds1::parseAlerts(s, a) : r8::parseAlerts(s, a))) {
    // An unreadable slot is NOT "all clear". Show what we could read plus a generic ALERT for the rest; if
    // nothing in the packet looks active, keep the previous state.
    dg::C.alertBad++; dlog("[alert] unparsed: %.44s", s.c_str());
    if (!r8::hasActiveSlot(s) && a.alerts.empty()) {
      Serial.println("[alert] unreadable packet, keeping previous state");
      return;
    }
    r8::Alert x; x.band = "ALERT"; x.strength = 1; x.dir = 'N';
    a.alerts.push_back(x);
    Serial.println("[alert] unreadable slot: showing generic ALERT");
  }
  Guard gd;
  g.alerts = a;
}

#if RELAY
static void relayPush(int idx, const uint8_t* d, size_t n);
#endif
static void onTelemetry(NimBLERemoteCharacteristic*, uint8_t* data, size_t len, bool) {
  handleTelemetry(std::string((const char*)data, len), true);
#if RELAY
  relayPush(0, data, len);
#endif
}

static void onAlerts(NimBLERemoteCharacteristic*, uint8_t* data, size_t len, bool) {
  handleAlerts(std::string((const char*)data, len), true);
#if RELAY
  relayPush(1, data, len);
#endif
}

static void setLink(bool up) {
  Guard gd;
  g.connected = up;
  if (!up) {
    g.alerts = r8::AlertSnapshot();   // never leave a stale alert on screen after a drop
    g.telMs = 0;
    g.pktOk = g.pktBad = g.notifyCount = 0;
    g.lastRaw[0] = 0;
  }
}

#endif  // !DEMO_MODE
#if DEMO_MODE
static bool ds1Now() { return false; }   // the demo builds never talk to a detector (the UI asks)
#endif
