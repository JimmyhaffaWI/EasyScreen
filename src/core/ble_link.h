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
// The phone relay is Uniden-only: with a DS1 linked it is not advertised. DS1 settings writes are off unless
// -DDS1_WRITES=1, and then only "!ds1 lsm off" / "!ds1 automute off" with the DS1's own numbers (ds1_protocol.h): the
// Uniden setting numbers are never sent to a DS1.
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
// Uniden R9W (by name): its alert packets repeat one signal across the front / rear slot groups (r8::r9wMerge).
static bool r9wNow() { return r8::nameIsR9W(gDetName) || r8::nameIsR9W(gModelTxt); }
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
// BLE task: this scan only fills the picker list. It must not pick the detector to connect to: with auto-switch any
// known detector matches, and its name (gDetName) chose the protocol for the saved one (a Cobra driven as a Uniden).
static volatile bool gPickScan = false;
static char gPickAddr[18] = ""; static char gPickName[20] = ""; static uint8_t gPickType = 0;
static volatile int gPickState = 0;               // 0 idle, 1 connecting, 2 connected, 3 refused pairing (not in BT pairing mode),
                                                  // 4 bond store full, 5 needs the Escort app's account login (lk::NeedApp)
static uint32_t gPairBackoffMs = 0;             // after a refused pairing (10 s doubling to 60 s; 5 s while picking)
// Link timings and counters (link_policy.h). A run goes from boot, a pick or a dropped link to the detector's first
// answer and ends with "[link] boot->connected 2.1s ->ready 3.0s", or "[link] boot: no link in 20s, ..." when it takes
// longer. gLkStats (USB !linkstats) lives in RTC memory: it adds up over resets while the display has power.
static lk::Run gRun;                              // BLE task
static lk::AdvWin gAdvWin;                        // what the scans saw while the link is down (Guard; scan callback and BLE task)
static lk::Silence gSilence;                      // the saved detector sending no advert while others are seen (Guard; same)
RTC_NOINIT_ATTR static lk::Stats gLkStats;
static volatile char gStage = 0;               // last BLE step started (watchdog log): P picker scan, S settings read, C/W write, a/A alert read, t tel read, D settings dump, L loop, k connect, p pairing, b back-off wait, y Escort layout look before pairing
static volatile uint32_t gScanT0 = 0;             // when the scan under way started (0 = none): how soon it heard the detector
static volatile int gSavedRssi = 0;               // the saved detector's last advert: signal and when (0 = not seen)
static volatile uint32_t gSavedSeenMs = 0;
// The detector link's signal (read every 2 s, lkParamsTick) and the scans run while linked, for the line logged at a
// link loss (lk::lostText).
static volatile int gLinkRssi = 0; static volatile uint32_t gLinkRssiMs = 0;
static volatile bool gLinkScanOn = false; static volatile uint32_t gLinkScanEndMs = 0;   // 0 = no linked scan on this link
static volatile uint32_t gPickMs = 0;             // when the pick was made (UI or USB)
static char gConnTo[18] = "";                     // the detector a connect or link setup is under way to, "" none (Guard)
static volatile int gConnPendH = -1;              // that link while it is being set up (pairing, discovery), -1 none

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
#if DETECTOR_ESCORT
  if (esc::nameIsEscort(n)) return true;                       // Escort REDLINE 360c / MAXcam 360c
#endif
  if (l.find("r8") != std::string::npos || l.find("uniden") != std::string::npos) return true;   // R8, R8W
  return l.compare(0, 2, "r4") == 0 || l.compare(0, 2, "r9") == 0;                                // R4, R4W, R9, R9W (name starts with it)
}

// A bonded detector the stack reports as 00:00:00:00:00:00 (its private address resolved, identity not kept): its real
// address from what we know, "" if nothing fits (bench 2026-12-14b: R8@xx, Max 4 and MaxCam 360c all showed in !scan
// as 00:00:00:00:00:00, and a pick of that address wedged the host). An R8's name ends with its address's last byte
// ("R8@xx" -> e0:00:00:00:yy:xx, a bonded detector's address). Else a picker tile, a detector linked before, or the
// saved detector with the same name.
static std::string hiddenAddr(const std::string& name, uint8_t& atype) {
  if (name.empty()) return std::string();
  const size_t at = name.find('@');
  const std::string suf = at == std::string::npos ? std::string() : name.substr(at + 1);
  for (int b = 0; suf.size() == 2 && b < NimBLEDevice::getNumBonds(); b++) {
    const std::string ba = NimBLEDevice::getBondedAddress(b).toString();
    if (ba.size() == 17 && !strcasecmp(ba.c_str() + 15, suf.c_str()) && (ba.compare(0, 12, "e0:00:00:00:") == 0 || (DETECTOR_DS1 && ba.compare(0, 9, "e0:00:01:") == 0))) { atype = 1; return ba; }
  }
  Guard gd;
  for (int i = 0; i < gPickN; i++) if (!strcasecmp(gPick[i].name, name.c_str()) && lk::addrUsable(gPick[i].addr)) { atype = gPick[i].type; return gPick[i].addr; }
  for (int i = 0; i < gKDn; i++) if (!strcasecmp(gKD[i].name, name.c_str()) && lk::addrUsable(gKD[i].addr)) { atype = gKD[i].type; return gKD[i].addr; }
  if (!gSavedAddr.empty() && !strcasecmp(name.c_str(), gDetName.c_str()) && lk::addrUsable(gSavedAddr.c_str())) { atype = gSavedType; return gSavedAddr; }
  return std::string();
}

class ScanCb : public NimBLEAdvertisedDeviceCallbacks {
  void onResult(NimBLEAdvertisedDevice* d) override {
    std::string addr = d->getAddress().toString();
    std::string name = d->getName();
#if DETECTOR_V1
    if (!v1::nameIsV1(name) && d->isAdvertisingService(NimBLEUUID(v1::UUID_SERVICE))) name = name.empty() ? "V1connection" : "V1 " + name;
#endif
#if DETECTOR_ESCORT
    // Escort M2 dash cam: advertises "M2", the Cobra service id and the camera service c46b558b, but has no F5 detector
    // protocol. Never listed, never auto-connected (esc::advIsCamera). A MaxCam advertises c46b558b with the Escort service.
    if (esc::advIsCamera(name, d->isAdvertisingService(NimBLEUUID(esc::UUID_SERVICE)), d->isAdvertisingService(NimBLEUUID(esc::UUID_MAXCAM_SERVICE)))) {
      static uint32_t tCam = 0;
      if (!tCam || millis() - tCam > 60000) { tCam = millis() | 1; Serial.printf("[scan] %s \"%s\" is an Escort camera, not a detector: skipped\n", addr.c_str(), name.c_str()); }
      return;
    }
    // Escort: one name per model on the tiles and the status bar ("ESCORT MAXcam 360c" and "MAXcam360" both show as "MaxCam 360c")
    // (An advert without its name, before the scan response, stays unnamed: a generic "Escort" would overwrite the tile.)
    // A named device advertising the Escort or Cobra service under a name we don't know (MAX 4, Passport, another
    // Cobra): listed as "Escort <name>" / "Cobra <name>" so the picker shows it and the Escort session runs.
    if (!name.empty() && !esc::nameIsEscort(name) && name.find("isplay") == std::string::npos) {
      if (d->isAdvertisingService(NimBLEUUID(esc::UUID_COBRA_SERVICE))) name = "Cobra " + name;
      else if (d->isAdvertisingService(NimBLEUUID(esc::UUID_SERVICE))) name = "Escort " + name;
    }
    if (esc::nameIsEscort(name)) name = esc::displayName(name);
#endif
    // A hidden (all-zero) address is shown as the bonded one it stands for, so !scan never offers 00:00:00:00:00:00.
    uint8_t hType = 0; const bool hidden = addr == "00:00:00:00:00:00";
    if (hidden) { const std::string m = hiddenAddr(name, hType); addr = m; }
    if (hidden && addr.empty()) Serial.printf("[scan] (hidden address)  \"%s\"  rssi %d\n", name.c_str(), d->getRSSI());
    else Serial.printf("[scan] %s  \"%s\"  rssi %d%s\n", addr.c_str(), name.c_str(), d->getRSSI(), hidden ? "  (bonded)" : "");
    // The advert window (lk::AdvWin, logged by the BLE task while the link is down): the saved detector by advert
    // type, and its name showing up at another address.
    if (!gSavedAddr.empty()) {
      const bool isSaved = !strcasecmp(addr.c_str(), gSavedAddr.c_str());
      const bool same = !isSaved && !name.empty() && !strcasecmp(name.c_str(), gDetName.c_str());
      const uint32_t s0 = gScanT0;
      if (isSaved) { gSavedRssi = d->getRSSI(); gSavedSeenMs = millis() | 1; }
      Guard gd; gAdvWin.feed(d->getAdvType(), isSaved, same, addr.c_str(), d->getRSSI(), s0 ? millis() - s0 : ~0u);
      gSilence.feed(isSaved || same, millis());
    }
    // A detector already on the picker list that sends an advert without its name (a directed advert, or one whose
    // scan response was missed) is still there: keep its tile fresh instead of "not seen lately".
    if (!nameMatches(name)) {
      Guard gd;
      for (int i = 0; i < gPickN; i++) if (!strcasecmp(gPick[i].addr, addr.c_str())) { gPick[i].rssi = d->getRSSI(); gPick[i].seen = millis(); }
    }
    // A directed advert is addressed to one central only: a bonded detector calling the display back after it lost the
    // link. It reaches us only when it names our address. Logged once a minute at most.
    if (d->getAdvType() == BLE_HCI_ADV_RPT_EVTYPE_DIR_IND) {
      static uint32_t t = 0;
      if (!t || millis() - t > 60000) { t = millis() | 1; dlog("[link] directed advert to us from %s", addr.c_str()); }
    }
    if (nameMatches(name)) {     // raw advertisement of every Uniden-looking device, to find a "pairing mode" marker
      const uint8_t* pl = d->getPayload(); size_t pn = d->getPayloadLength();
      char hx[200]; size_t k = 0;
      for (size_t i = 0; i < pn && k + 3 < sizeof hx; i++) k += snprintf(hx + k, sizeof hx - k, "%02x", pl[i]);
      hx[k] = 0;
      Serial.printf("[adv] %s type=%d advtype=%d conn=%d len=%u %s\n", name.c_str(), d->getAddressType(), d->getAdvType(),
                    d->isConnectable(), (unsigned)pn, hx);
    }
    if (nameMatches(name)) {
      // V1: no pairing mode. Escort: no pairing marker known in its advertisement, so its tile says "tap to connect".
      bool pm = v1Name(name) || escName(name) || (d->haveManufacturerData() && d->getManufacturerData() == std::string("\x01", 1));
      uint8_t atype = hidden ? hType : d->getAddress().getType();   // hidden: the bonded address found above ("" none: no tile)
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
    else match = nameMatches(name) && (v1Name(name) || (d->haveManufacturerData() && d->getManufacturerData() == std::string("\x01", 1)));   // a V1 has no pairing mode
    if (match && !gFoundAddr && !gPickScan) {
      gFoundAddr = new NimBLEAddress(d->getAddress());
      // A nameless advert (directed, or no scan response yet) from the saved detector keeps the name we know: an
      // Escort's session is chosen by its name.
      if (!name.empty() || gDetName.empty()) {
        Guard gd;                                  // other tasks copy it under the lock
        gDetName = name;
        gDetMfg = d->haveManufacturerData() ? d->getManufacturerData() : std::string();
      }
      NimBLEDevice::getScan()->stop();
    }
  }
};

// Link parameters. A detector that loses the display with no disconnect (a power cut) keeps the dead link until its
// supervision timeout runs out and doesn't advertise meanwhile. NimBLE opens every link with 2.56 s. A detector may ask
// for more: up to 4 s is granted as asked, more is cut to about 3 s (lk::supervisionFor). A Valentine One gets what it
// asks for. Every request is logged (a few per link), and so are the parameters in effect (lkParamsTick, ble_task.h).
static volatile bool gConnV1 = false;      // the link being made or held is a Valentine One's (set by the BLE task)
static volatile uint8_t gParamAsks = 0;    // requests logged on this link
static inline unsigned itvlMs(uint16_t u) { return (unsigned)u * 5 / 4; }
// After a detector's parameter request is granted the link changes a moment later. Both DS1 drops on the bench came from
// a read sent then that got no answer in 5 s (2026-12-13 20:08, 20:14: the bounded wait ended the link, the detector's
// supervision would have ended it within 1.25 s otherwise). Inferred: the DS1 drops a request that crosses its
// parameter change. So the Uniden / DS1 link loop starts no read for PARAM_HOLD_MS after a request (gParamHoldUntil).
static const uint32_t PARAM_HOLD_MS = 2000;
static volatile uint32_t gParamHoldUntil = 0;
static bool paramHold() { const uint32_t u = gParamHoldUntil; return u && (int32_t)(u - millis()) > 0; }
#include "NimBLEBoundedWait.h"   // g_nimbleDiscReason
// The detector's Security Request on this connection handle is ignored (vendored ble_sm.c, local change): set from a
// connect that may lead to the Escort look before pairing (0xFFFE: any, the handle not known yet) until our own pairing
// starts or the link is gone, 0xFFFF none (lk::secHoldAtConnect). g_nimbleSecReqHeld counts the ones ignored.
extern "C" volatile uint16_t g_nimbleSecReqHold;
extern "C" volatile uint32_t g_nimbleSecReqHeld;
// Every close of the detector link the display makes says why (detClose), so a "reason 534 closed by display" is
// followed by its cause (lk::closeText). Bench 2026-12-14b 19:38:38: one came with no line at all (a write with no
// reply in 5 s, seen only as waits 0 -> 1 in !linkstats; the line from the UI loop was lost in the scan output).
static const char* volatile gCloseWhy = nullptr;  // set just before a close of ours, cleared at each connect
static volatile uint32_t gWaitsAtUp = 0;          // g_nimbleWaitTimeouts when the link came up
static volatile bool gCloseSent = false;          // a close of ours went out on this link: its reason stays (lk::closeReason)
static void detClose(NimBLEClient* cl, const char* why = nullptr) {
  if (!cl || !cl->isConnected()) return;
  gCloseWhy = lk::closeReason(gCloseWhy, gCloseSent, why);
  gCloseSent = true;
  cl->disconnect();                                // sent again if asked again: the 20 s stuck kick (relayPoll) must still work
}
class ClientCb : public NimBLEClientCallbacks {
  void onConnect(NimBLEClient*) override { gCloseWhy = nullptr; gCloseSent = false; gWaitsAtUp = g_nimbleWaitTimeouts; dlog("[ble] connected"); }
  void onDisconnect(NimBLEClient*) override {
    g_nimbleSecReqHold = 0xFFFF;                    // the held link is gone: nothing stays held
    const int r = g_nimbleDiscReason;
    dlog("[ble] detector link lost (reason %d %s, phones:%d)", r, lk::errName(r), (int)gPhone);
    if (r == 534) { char c[80]; lk::closeText(c, sizeof c, gCloseWhy, g_nimbleWaitTimeouts != gWaitsAtUp, gStage); dlog("%s", c); }
    gCloseWhy = nullptr; gCloseSent = false; gWaitsAtUp = g_nimbleWaitTimeouts;
    const uint32_t now = millis(), se = gLinkScanEndMs, rm = gLinkRssiMs;
    char b[80]; lk::lostText(b, sizeof b, rm ? (int)gLinkRssi : 0, now - rm, gLinkScanOn ? 0 : se ? (now - se) | 1 : ~0u);
    dlog("%s", b);
  }
  bool onConnParamsUpdateRequest(NimBLEClient*, const ble_gap_upd_params* p) override {
    gParamHoldUntil = (millis() + PARAM_HOLD_MS) | 1;
    const uint16_t sup = gConnV1 ? p->supervision_timeout : lk::supervisionFor(p->itvl_max, p->latency, p->supervision_timeout);
    if (gParamAsks < 4) { gParamAsks++;
      dlog("[link] detector asks %u-%ums lat %u sup %ums, given %ums", itvlMs(p->itvl_min), itvlMs(p->itvl_max), p->latency,
           (unsigned)p->supervision_timeout * 10, (unsigned)sup * 10); }
    // An L2CAP request is applied from this very struct after we return (ble_l2cap_sig.c), so the cut takes effect. A
    // link-layer request gets NimBLEClient's own parameters (2.56 s) whatever is set here.
    if (sup != p->supervision_timeout) const_cast<ble_gap_upd_params*>(p)->supervision_timeout = sup;
    return true;
  }
};

static volatile uint32_t gDetRxMs = 0;   // last data from a Uniden / DS1 (read or notified, any content): lk::dataSilent
static void handleTelemetry(const std::string& s, bool fromNotify) {
  gDetRxMs = millis() | 1;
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
  gDetRxMs = millis() | 1;
  static std::string lastLogged;
  bool fresh;                       // locked: a polled read (BLE task) and a notification (host task) can land together
  { Guard gd; fresh = s != lastLogged; if (fresh) lastLogged = s; }
  if (fresh) {
    dg::raw('A', s);
    Serial.printf("[alert] %s%s\n", fromNotify ? "" : "(read) ", s.c_str());
  }
  r8::AlertSnapshot a;
  const bool r9w = !ds1Now() && r9wNow();
  const bool parsed = ds1Now() ? ds1::parseAlerts(s, a) : r8::parseAlerts(s, a, r9w);
  if (r9w && fresh && !a.alerts.empty()) {
    // R9W: what the merge kept, with the raw field 8 (mute) value of each ("m5>3" = Mute Memory, shown locked out)
    char buf[160]; int n = snprintf(buf, sizeof buf, "[alert] r9w %u slots -> %u (merged %d):", (unsigned)(a.alerts.size() + a.merged),
                                    (unsigned)a.alerts.size(), a.merged);
    for (const r8::Alert& x : a.alerts) {
      if (n <= 0 || n >= (int)sizeof buf - 1) break;
      n += snprintf(buf + n, sizeof buf - n, " %s %s s%d %c m%d", x.band.c_str(), x.freqStr.c_str(), x.strength, x.dir, x.muteRaw);
      if (n < (int)sizeof buf - 1 && x.muteRaw != x.muteVal) n += snprintf(buf + n, sizeof buf - n, ">%d", x.muteVal);
    }
    Serial.println(buf);
    if (a.merged || strstr(buf, "m5>")) dlog("%.120s", buf);
  }
  if (!parsed) {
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

#if DETECTOR_DS1
// DS1 extras (logged from the BLE task, not from these callbacks): Response texts, alert notifications, Setting1.
static std::vector<std::string> gDs1RespQ;       // Response notifications not logged yet (Guard)
static volatile uint32_t gDs1AlertNotifies = 0;  // alert notifications on this link
static std::string gDs1Set1; static volatile uint32_t gDs1Set1Seq = 0;   // latest Setting1 value (Guard), bumped on each
static volatile int gDs1Op = 0;                  // USB -> BLE task: 1 "!ds1 lsm off", 2 "!ds1 automute off" (DS1_WRITES only)
static void onDs1Resp(NimBLERemoteCharacteristic*, uint8_t* data, size_t len, bool) {
  Guard gd; if (gDs1RespQ.size() < 8) gDs1RespQ.push_back(std::string((const char*)data, len));
}
static void onDs1Setting1(NimBLERemoteCharacteristic*, uint8_t* data, size_t len, bool) {
  Guard gd; gDs1Set1.assign((const char*)data, len); gDs1Set1Seq++;
}
#endif
static void onAlerts(NimBLERemoteCharacteristic*, uint8_t* data, size_t len, bool) {
#if DETECTOR_DS1
  if (ds1Now()) gDs1AlertNotifies++;
#endif
  handleAlerts(std::string((const char*)data, len), true);
#if RELAY
  relayPush(1, data, len);
#endif
}

static void setLink(bool up, bool unidenNativeSpeed = false) {
  Guard gd;
  g.connected = up;
  if (up) {
    gLinkPhase = lt::SEARCH; g.upMs = millis() | 1;
    r8::beginSpeedSession(g.det, unidenNativeSpeed);
  }
  if (!up) {
    g.upMs = 0;
    r8::beginSpeedSession(g.det, false);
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
