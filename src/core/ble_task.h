// ble_task.h - the BLE task: scan, connect, read and subscribe, settings read/write, picker. Part of the core
// translation unit (see core.h).
#pragma once
#if !DEMO_MODE

// Scan without blocking on the scan-complete event: a blocking NimBLEScan::start() can wait forever when that event
// never arrives (seen unlinked: the BLE task sat ~7 min, picker taps did nothing). Start, wait up to the duration plus
// 1 s, stop. A picker tap ends the wait early.
static uint8_t gOwnRnd[6]; static bool gOwnRndSet = false;   // our random static address (little-endian)
// A NimBLE host reset (controller error, seen during detector stalls) clears the random address. Every connect then
// fails with err 21 (BLE_HS_ENOADDR) and scans and advertising stop too, until a reboot. Put it back.
static void ensureOwnAddr() {
  if (!gOwnRndSet || !ble_hs_synced()) return;     // mid-reset: wait until the host is back, or the reset wipes it again
  if (ble_hs_id_copy_addr(BLE_ADDR_RANDOM, nullptr, nullptr) == 0) return;
  static uint32_t fails = 0;
  int rc = ble_hs_id_set_rnd(gOwnRnd);
  if (rc == 0) { dlog("[ble] our address was cleared (host reset): restored"); fails = 0; }
  else if (fails++ == 0) dlog("[ble] our address was cleared (host reset): restore failed, rc %d (will retry)", rc);
}
static int directFails = 0;   // direct connects to the saved address that failed in a row
static uint32_t gBusyN = 0;   // connect attempts in a row refused as busy (err 2 / err 0)
static void boundedScan(NimBLEScan* scan, uint32_t secs) {
  if (!scan->start(secs, [](NimBLEScanResults) {}, false)) return;
  // Also stops as soon as the radar link is turned off (menu, or the update screen pausing Bluetooth before it tears
  // the BLE stack down): otherwise a scan already under way can run for several more seconds unnoticed.
  for (uint32_t w = 0; w < secs * 10 + 10 && scan->isScanning() && !gPickGo && gLinkEnabled; w++) vTaskDelay(pdMS_TO_TICKS(100));
  if (scan->isScanning()) scan->stop();
  gBleBeat = millis();
}


// ------------------------------------------------------------------ Valentine One Gen2 session
#if DETECTOR_V1
static v1::State gV1;                              // frames in, alert table out (touched by the notification callbacks only)
static v1::Decoder gV1DecS, gV1DecL;               // one reassembly buffer per notify characteristic
static volatile uint32_t gV1LastMs = 0;
static volatile uint32_t gV1HoldMs = 0;           // test hook: ignore the real V1 until this time (screenshots)

static void v1Publish() {
  r8::AlertSnapshot snap = gV1.snapshot();
  Guard gd;
  g.alerts = snap;
  g.telMs = millis();
  g.tel = r8::Telemetry();                          // a V1 sends no GPS: only its battery voltage
  if (gV1.volts > 0) { g.tel.hasVoltage = true; g.tel.voltage = gV1.volts; }
  gV1Mode = gV1.disp.mode;
  g.pktOk++;
  snprintf(g.lastRaw, sizeof g.lastRaw, "V1 %s fr%u al%u", gV1.version.c_str(), (unsigned)gV1.frames, (unsigned)gV1.alertRows);
}
static void v1Feed(v1::Decoder& dec, const uint8_t* d, size_t n) {
#if TEST_HOOKS
  if (gV1HoldMs) { if ((int32_t)(gV1HoldMs - millis()) > 0) return; gV1HoldMs = 0; }
#endif
  std::vector<v1::Frame> fr = dec.feed(d, n);
  bool ch = false;
  for (size_t i = 0; i < fr.size(); i++) {
    static uint32_t logged = 0;
    if (logged < 12 || fr[i].id == v1::PK_ALERT) { logged++; char h[80]; size_t k = 0;
      for (size_t j = 0; j < fr[i].payload.size() && k + 3 < sizeof h; j++) k += snprintf(h + k, sizeof h - k, "%02x", fr[i].payload[j]);
      Serial.printf("[v1] id %02x %s\n", fr[i].id, h); }
    ch |= gV1.onFrame(fr[i]);
  }
  gV1LastMs = millis();
  if (!fr.empty()) { if (ch) v1Publish(); else { Guard gd; g.telMs = millis(); } }
}
#if RELAY
// V1 -> phone: the notification bytes go to every authorized (paired) phone unchanged, so the phone app sees the same frames.
static void v1RelayPush(int k, const uint8_t* d, size_t n) {
  if (gPhone <= 0 || !gSrv || !gV1RelN[k]) return;
  uint16_t to[CONFIG_BT_NIMBLE_MAX_CONNECTIONS];
  int nt = 0;
  portENTER_CRITICAL(&gLinkMux);
  for (auto& l : gLinks) if (l.used && l.auth) to[nt++] = l.h;
  portEXIT_CRITICAL(&gLinkMux);
  for (int i = 0; i < nt; i++) {
    os_mbuf* om = ble_hs_mbuf_from_flat(d, n);
    if (om) ble_gattc_notify_custom(to[i], gV1RelN[k]->getHandle(), om);
  }
}
#endif
static void onV1Short(NimBLERemoteCharacteristic*, uint8_t* d, size_t n, bool) { v1Feed(gV1DecS, d, n);
#if RELAY
  v1RelayPush(0, d, n);
#endif
}
static void onV1Long(NimBLERemoteCharacteristic*, uint8_t* d, size_t n, bool) { v1Feed(gV1DecL, d, n);
#if RELAY
  v1RelayPush(1, d, n);
#endif
}

static NimBLERemoteCharacteristic* v1Char(NimBLEClient* cl, NimBLERemoteService* svc, const char* uuid) {
  NimBLERemoteCharacteristic* c = svc ? svc->getCharacteristic(NimBLEUUID(uuid)) : nullptr;
  if (c) return c;
  std::vector<NimBLERemoteService*>* all = cl->getServices(true);     // the V1 may group its characteristics differently
  if (all) for (NimBLERemoteService* x : *all) { c = x->getCharacteristic(NimBLEUUID(uuid)); if (c) return c; }
  return nullptr;
}
static bool v1Send(NimBLERemoteCharacteristic* w, uint8_t id) {
  if (!w) return false;
  std::vector<uint8_t> f = v1::buildFrame(id);
  bool ok = w->writeValue(f.data(), f.size(), false);              // write without response, as the V1 apps do
  if (!ok) dlog("[v1] send %02x FAILED", id);
  return ok;
}

// Runs while a Valentine One is linked. Returns when the link drops, the radar link is switched off or another detector is
// picked. No pairing: no bond is needed.
static void v1Session(NimBLEClient* cl) {
  NimBLERemoteService* svc = cl->getService(NimBLEUUID(v1::UUID_SERVICE));
  NimBLERemoteCharacteristic* ns = v1Char(cl, svc, v1::UUID_NOTIFY_SHORT);
  NimBLERemoteCharacteristic* nl = v1Char(cl, svc, v1::UUID_NOTIFY_LONG);
  NimBLERemoteCharacteristic* w = v1Char(cl, svc, v1::UUID_WRITE_SHORT);
  NimBLERemoteCharacteristic* wl = v1Char(cl, svc, v1::UUID_WRITE_LONG);
  if (!w) w = wl;
  dlog("[v1] svc=%d notify short=%d long=%d write=%d", svc != nullptr, ns != nullptr, nl != nullptr, w != nullptr);
  bool sub = false;
  // Like the Valentine library and v1g2-t4s3: subscribe the short V1-out characteristic, then write its CCCD (0x0100)
  // explicitly with a response, so notifications are on even if the subscribe's own CCCD write didn't stick.
  gStage = 'N';                                     // subscribe + CCCD write (blocking GATT calls)
  if (ns && ns->canNotify()) {
    sub |= ns->subscribe(true, onV1Short);
    NimBLERemoteDescriptor* cccd = ns->getDescriptor(NimBLEUUID((uint16_t)0x2902));
    const uint8_t on[2] = {0x01, 0x00};
    bool wr = cccd && cccd->writeValue(on, 2, true);
    dlog("[v1] cccd %d write %d", cccd != nullptr, wr);
  }
  if (nl && nl->canNotify()) sub |= nl->subscribe(true, onV1Long);
  if (!sub || !w) { dlog("[v1] cannot use this device (subscribe=%d write=%d)", sub, w != nullptr); return; }
  gV1.clear(); gV1DecS.reset(); gV1DecL.reset(); gV1HoldMs = 0;
  v1Send(w, v1::PK_REQ_VERSION);
  vTaskDelay(pdMS_TO_TICKS(150));
  v1Send(w, v1::PK_START_ALERTS);
  gDetName = "V1";
  strlcpy(gModelTxt, "V1", sizeof gModelTxt);
  identSave(cl->getPeerAddress().toString(), cl->getPeerAddress().getType());
  gV1Active = true; gV1MuteReq = -1; gCmdReq = false;
#if RELAY
  if (gWriteQ) xQueueReset(gWriteQ);
  if (gPhoneBonds == 0) pairingOpen(PAIR_BOOT_MS, "V1 linked, no phone paired yet");
  relayAdvStart();                                  // advertise as "V1G2 Display" with the V1 service
#endif
  { Guard gd; g.telMs = millis(); }
  setLink(true);
  dg::C.detConnects++; dg::linkUpMs = millis();
  dlog("[v1] Valentine One linked");
  if (gPickState == 1 || gPickState == 3) gPickState = 2;
  uint32_t tStart = millis(), tKick = millis(), tBat = 0;
  gBleBeat = millis(); gDetCl = cl; gDetPolling = false;
  while (cl->isConnected() && gLinkEnabled && !gPickGo) {
    vTaskDelay(pdMS_TO_TICKS(50));
    gBleBeat = millis(); gStage = 'L';
    if (gV1MuteReq >= 0) {
      int on = gV1MuteReq; gV1MuteReq = -1;
      gStage = 'C'; v1Send(w, on ? v1::PK_MUTE_ON : v1::PK_MUTE_OFF);
      dlog("[v1] mute %s", on ? "on" : "off");
    }
    gCmdReq = false;                               // Uniden-style commands do not apply
#if RELAY
    { WriteMsg m;                                  // phone app -> V1 (frames pass through unchanged)
      while (gWriteQ && xQueueReceive(gWriteQ, &m, 0) == pdTRUE) {
        if (m.idx != 100 && m.idx != 101) continue;
        NimBLERemoteCharacteristic* t = (m.idx == 101 && wl) ? wl : w;
        char h[64]; size_t k = 0; for (size_t j = 0; j < m.len && k + 3 < sizeof h; j++) k += snprintf(h + k, sizeof h - k, "%02x", m.data[j]);
        gStage = 'W'; bool ok = t->writeValue(m.data, m.len, !t->canWriteNoResponse());
        dlog("[v1] phone wrote %uB %s: %s", (unsigned)m.len, h, ok ? "sent" : "FAILED");
        dg::C.writesFwd++;
      } }
#endif
    gSetReq = false; gScanReq = false;
    if (gPickOpen) { static uint32_t tPick = 0;
      if (millis() - tPick > 6000) { tPick = millis(); NimBLEScan* sc = NimBLEDevice::getScan(); sc->setWindow(97); sc->start(2, false); sc->setWindow(37); sc->clearResults(); gBleBeat = millis(); } }
    // Silent for 3 s: ask for alert data again (the V1 stops sending after a reset or when another app took over).
    if (millis() - gV1LastMs > 3000 && millis() - tKick > 3000 && millis() - tStart > 1500) { tKick = millis(); gStage = 'C'; v1Send(w, v1::PK_START_ALERTS); }
#if TEST_HOOKS
    if (gV1InjectReq) { gV1InjectReq = false;
      uint8_t b[100]; size_t n = 0;
      for (const char* p = gV1Inject; p[0] && p[1] && n < sizeof b; p += 2) { unsigned x; if (sscanf(p, "%2x", &x) != 1) break; b[n++] = (uint8_t)x; }
      gV1HoldMs = millis() + 30000;                 // the real V1's notifications stay out while gV1 is fed here
      vTaskDelay(pdMS_TO_TICKS(20));                // let a notification already in v1Feed finish
      v1::Decoder dec; std::vector<v1::Frame> fr = dec.feed(b, n);
      for (size_t i = 0; i < fr.size(); i++) gV1.onFrame(fr[i]);
      v1Publish();
      dlog("[v1] injected %u frames", (unsigned)fr.size());
    }
#endif
    if (millis() - tStart > 2000 && (tBat == 0 || millis() - tBat > 30000)) {   // battery voltage for the idle screen
      tBat = millis(); gStage = 'C'; v1Send(w, v1::PK_REQ_BATTERY);
    }
  }
  gV1Active = false;
  { Guard gd; g.tel = r8::Telemetry(); } gV1Mode = 0;   // no V1 voltage or mode left for the next detector
  gDetCl = nullptr;
  setLink(false);
#if RELAY
  relayLinkDown();                                  // drop the phones and stop advertising until a V1 is linked again
#endif
  { uint32_t sec = (millis() - dg::linkUpMs) / 1000; dg::C.lastLinkSec = sec; if (sec > dg::C.longestLinkSec) dg::C.longestLinkSec = sec;
    if (gLinkEnabled && !gPickGo) { dg::C.detDrops++; dlog("[v1] link was up %us, then dropped", (unsigned)sec); } }
}
#endif  // DETECTOR_V1

// ------------------------------------------------------------------ Escort / Beltronics / Cobra session
#if DETECTOR_ESCORT
// UNTESTED on our hardware. Implements the startup sequence verified by vortexopenclaw/radar-detector-protocols on the
// MaxCam 360c, Max 4 and Cobra RAD 700i/490i (the models that log in without the withheld Redline/MKII pre-login step):
// subscribe to the notify characteristic, send status, run the two-way challenge/response login, then poll status and decode
// the alert frames. Everything the detector sends is handled in the notify callback (escHandle); the session loop sends the
// requests. The login uses the keys in escort_keys.h via esc::Login.
static esc::Parser gEscPar;
static esc::Login gEscLogin(true);                 // BLE key set (all these models are Bluetooth LE)
static volatile bool gEscGotStatus = false;        // a status reply (99) has arrived
static volatile bool gEscLoggedIn = false;         // the detector accepted the login (A3 00)
static volatile bool gEscMuted = false;            // status byte bit 2: the detector is muted
static volatile bool gEscHaveChallenge = false;    // the detector sent its challenge (A1), waiting to be answered
static uint8_t gEscChallenge[10];
static char gEscModel[24] = "";
static volatile bool gEscModelNew = false;

// Map one decoded alert list into the shared r8 snapshot the UI and relay already draw, and publish it.
static void escPublishAlerts(const esc::Packet& p) {
  r8::AlertSnapshot snap; snap.ok = true;
  for (const esc::Alert& e : esc::alerts(p)) {
    r8::Alert a;
    switch (e.band) {
      case esc::BAND_X:     a.band = "X"; break;
      case esc::BAND_K:     a.band = "K"; break;
      case esc::BAND_KA:    a.band = "KA"; break;
      case esc::BAND_POP:   a.band = "KA POP"; break;
      case esc::BAND_LASER: a.band = "LASER"; break;
      case esc::BAND_KU:    a.band = "K"; break;          // the UI has no Ku band: show as K (rare)
      default:              a.band = "KA"; break;          // Strelka / unknown: show something rather than drop it
    }
    a.strength = e.strength <= 0 ? 1 : (e.strength * 7) / 31 + 1;   // 0..31 -> 1..8
    if (a.strength > 8) a.strength = 8;
    if (e.band != esc::BAND_LASER && e.freqMHz > 0) {
      a.hasFreq = true; a.freqGhz = e.freqMHz / 1000.0f;
      char b[16]; snprintf(b, sizeof b, "%.4f", a.freqGhz); a.freqStr = b;
    }
    a.dir = e.dir == esc::DIR_FRONT ? 'F' : e.dir == esc::DIR_REAR ? 'R' : e.dir == esc::DIR_SIDE ? 'S' : 'N';
    if (e.suppressed) { a.muteVal = 3; a.muted = true; }   // band-byte bit 5 clear: locked out / suppressed (Cobra)
    else if (gEscMuted) { a.muteVal = 2; a.muted = true; } // detector-wide mute from the status byte
    snap.alerts.push_back(a);
  }
  Guard gd;
  g.alerts = snap;
  g.notifyCount++;
}

// One decoded F5 packet from the detector.
static void escHandle(const esc::Packet& p) {
  switch (p.cmd) {
    case esc::RS_STATUS:                                   // 99: status byte, optionally followed by a full alert list
      if (!p.data.empty()) { gEscMuted = (p.data[0] & 0x04) != 0; gEscGotStatus = true; }
      if (p.data.size() > 2) {                             // combined status frame: data = status, form byte, records...
        esc::Packet inner; inner.cmd = p.data[1];
        inner.data.assign(p.data.begin() + 2, p.data.end());
        if (esc::isAlertReply(inner)) escPublishAlerts(inner);
      }
      break;
    case esc::RS_ALERTS: case esc::RS_ALERTS_FR:           // 82 / A9 alert list (empty = all clear)
      escPublishAlerts(p);
      break;
    case esc::RS_LOGIN_REQUEST:                            // A1: the detector's challenge -> answer it (also the Max 4 re-challenge)
      if (p.data.size() >= 10) { memcpy(gEscChallenge, p.data.data(), 10); gEscHaveChallenge = true; }
      break;
    case esc::RS_LOGIN_ANSWER:                             // A2: the detector's answer to our challenge
      dlog("[esc] login: detector answer %s", gEscLogin.verify(p) ? "verified" : "unverified");
      break;
    case esc::RS_LOGIN_STATUS:                             // A3 00: login accepted
      gEscLoggedIn = true; dlog("[esc] login accepted");
      break;
    case esc::RS_MODEL_INFO: {                             // 95: family byte + model name
      int fam = -1; std::string m = esc::modelName(p, &fam);
      strlcpy(gEscModel, m.c_str(), sizeof gEscModel); gEscModelNew = true;
      dlog("[esc] model \"%s\" (family %d)", m.c_str(), fam);
      break; }
    case esc::RS_VERSION: case esc::RS_SETTINGS: case esc::RS_BANDS: break;   // read but not surfaced yet
    default: break;
  }
}

static void onEscRx(NimBLERemoteCharacteristic*, uint8_t* d, size_t n, bool) {
  esc::Packet p;
  for (size_t i = 0; i < n; i++) if (gEscPar.feed(d[i], p)) escHandle(p);
}

static bool escWrite(NimBLERemoteCharacteristic* tx, const std::vector<uint8_t>& f) {
  if (!tx || f.empty()) return false;
  return tx->writeValue(f.data(), f.size(), false);      // write without response, as the app does
}

// Runs while an Escort/Beltronics/Cobra is linked (already paired/bonded). svc is the Escort or Cobra service. Returns when
// the link drops or the radar link is switched off or another detector is picked.
static void escortSession(NimBLEClient* cl, NimBLERemoteService* svc) {
  NimBLERemoteCharacteristic* rx = svc->getCharacteristic(NimBLEUUID(esc::uuid::ESCORT_LIVE_RX));
  NimBLERemoteCharacteristic* tx = svc->getCharacteristic(NimBLEUUID(esc::uuid::ESCORT_LIVE_TX));
  if (!rx || !tx || !rx->canNotify()) { dlog("[esc] missing TX/RX (rx=%d tx=%d)", rx != nullptr, tx != nullptr); return; }
  gStage = 'N';
  gEscPar.reset();
  gEscGotStatus = gEscLoggedIn = gEscMuted = gEscHaveChallenge = gEscModelNew = false;
  gEscModel[0] = 0;
  bool sub = rx->subscribe(true, onEscRx);
  { NimBLERemoteDescriptor* cccd = rx->getDescriptor(NimBLEUUID((uint16_t)0x2902));   // force notifications on, like the V1 path
    const uint8_t on[2] = {0x01, 0x00}; if (cccd) cccd->writeValue(on, 2, true); }
  if (!sub) { dlog("[esc] subscribe failed"); return; }

  // Startup: status, then our challenge (A3), then A5 so the MaxCam/Cobra send their own challenge; answer any A1 with A4.
  escWrite(tx, esc::build(esc::RQ_STATUS));
  vTaskDelay(pdMS_TO_TICKS(150));
  escWrite(tx, gEscLogin.request(esp_random(), esp_random()));     // our challenge
  vTaskDelay(pdMS_TO_TICKS(150));
  escWrite(tx, esc::build(esc::RQ_LOGIN_STATUS));                   // F5 01 A5
  { const uint32_t t0 = millis();                                  // answer the detector's challenge and wait for acceptance
    while (!gEscLoggedIn && cl->isConnected() && gLinkEnabled && !gPickGo && millis() - t0 < 6000) {
      if (gEscHaveChallenge) { gEscHaveChallenge = false; esc::Packet c; c.cmd = esc::RS_LOGIN_REQUEST; c.data.assign(gEscChallenge, gEscChallenge + 10); escWrite(tx, gEscLogin.answer(c)); }
      vTaskDelay(pdMS_TO_TICKS(30));
    } }
  if (!gEscLoggedIn) {
    // The Redline 360c and MAX 360c MKII need the withheld pre-login step and never answer; others should have logged in.
    dlog("[esc] login did not complete (needs the pre-login step on Redline/MKII, or an unsupported model); dropping");
    return;
  }
  escWrite(tx, esc::build(esc::RQ_MODEL_INFO));
  vTaskDelay(pdMS_TO_TICKS(80));
  escWrite(tx, esc::build(esc::RQ_VERSION));

  gDetName = "Escort";
  strlcpy(gModelTxt, "Escort", sizeof gModelTxt);
  identSave(cl->getPeerAddress().toString(), cl->getPeerAddress().getType());
  gEscActive = true; gEscMuteReq = -1; gCmdReq = false;
  { Guard gd; g.telMs = millis(); g.tel = r8::Telemetry(); }
  setLink(true);
  dg::C.detConnects++; dg::linkUpMs = millis();
  dlog("[esc] Escort/Cobra linked");
  if (gPickState == 1 || gPickState == 3) gPickState = 2;
  uint32_t tStart = millis(), tPoll = 0;
  gBleBeat = millis(); gDetCl = cl; gDetPolling = false;
  while (cl->isConnected() && gLinkEnabled && !gPickGo) {
    vTaskDelay(pdMS_TO_TICKS(50));
    gBleBeat = millis(); gStage = 'L';
    if (gEscHaveChallenge) { gEscHaveChallenge = false;             // Max 4 re-challenges about every 7.5 s
      esc::Packet c; c.cmd = esc::RS_LOGIN_REQUEST; c.data.assign(gEscChallenge, gEscChallenge + 10);
      gStage = 'C'; escWrite(tx, gEscLogin.answer(c)); }
    if (gEscMuteReq >= 0) { int on = gEscMuteReq; gEscMuteReq = -1; gStage = 'C'; escWrite(tx, esc::buildMute(on != 0)); dlog("[esc] mute %s", on ? "on" : "off"); }
    if (gEscModelNew) { gEscModelNew = false; if (gEscModel[0]) { gDetName = gEscModel; strlcpy(gModelTxt, gEscModel, sizeof gModelTxt); } }
    gCmdReq = gSetReq = gScanReq = false;                          // Uniden-style text commands do not apply here
    if (millis() - tPoll >= 1000) { tPoll = millis(); gStage = 'C'; escWrite(tx, esc::build(esc::RQ_STATUS)); }   // poll status ~1/s
    (void)tStart;
  }
  gEscActive = false;
  { Guard gd; g.tel = r8::Telemetry(); }
  gDetCl = nullptr;
  setLink(false);
  { uint32_t sec = (millis() - dg::linkUpMs) / 1000; dg::C.lastLinkSec = sec; if (sec > dg::C.longestLinkSec) dg::C.longestLinkSec = sec;
    if (gLinkEnabled && !gPickGo) { dg::C.detDrops++; dlog("[esc] link was up %us, then dropped", (unsigned)sec); } }
}
#endif  // DETECTOR_ESCORT

static void bleTask(void*) {
  static ScanCb scanCb;
  static ClientCb clientCb;
  NimBLEDevice::init("r8-cyd");
#if DETECTOR_STYLE_ADDR
  // Use a detector-style random static address (from this chip's MAC) instead of the chip's public address, one
  // identity for every detector. Phone apps filter on it: Highway Radar lists Unidens only at e0:00:00:00:xx:xx, and
  // Radenso's apps list DS1s only at e0:00:01:xx:xx:xx, so no single address suits both (iOS apps can't see addresses,
  // so this only matters on Android). Default DS1-style: R/Tach (name only) and Nexus both work; Highway Radar's
  // Uniden list doesn't (DETECTOR_ADDR_DS1=0 trades Nexus for that). Changing it re-pairs everything once.
  int addrRc = -1;
  { uint8_t mac[6]; esp_read_mac(mac, ESP_MAC_BT);
#if DETECTOR_ADDR_DS1
    uint8_t rnd[6] = {mac[5], mac[4], mac[3], 0x01, 0x00, 0xe0};     // little-endian: e0:00:01:<mac[3]>:<mac[4]>:<mac[5]>
#else
    uint8_t rnd[6] = {mac[5], mac[4], 0x00, 0x00, 0x00, 0xe0};       // little-endian: e0:00:00:00:<mac[4]>:<mac[5]>
#endif
    int rc = ble_hs_id_set_rnd(rnd); addrRc = rc;
    if (rc == 0) { memcpy(gOwnRnd, rnd, 6); gOwnRndSet = true; }
    if (rc == 0) NimBLEDevice::setOwnAddrType(BLE_OWN_ADDR_RANDOM);
    dlog("[ble] own address %02x:%02x:%02x:%02x:%02x:%02x (random static): %s", rnd[5], rnd[4], rnd[3], rnd[2], rnd[1], rnd[0], rc == 0 ? "ok" : "FAILED"); }
  { Preferences p;                                // first boot with a new address: old bonds can't work, drop them once
    const uint8_t want = DETECTOR_ADDR_DS1 ? 1 : 2;
    if (p.begin("r8relay", false)) {
      if (addrRc == 0 && p.getUChar("addrv", 0) != want) { int n = NimBLEDevice::getNumBonds(); NimBLEDevice::deleteAllBonds(); p.putUChar("addrv", want);
        p.remove("dets"); dlog("[ble] new address: removed %d old pairings (detectors and phones pair again once)", n); }
      p.end(); } }
#endif
  NimBLEDevice::setPower(ESP_PWR_LVL_P9);
  NimBLEDevice::setSecurityAuth(true, false, true);          // bonding, no MITM, secure connections
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT); // "just works" pairing
  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setAdvertisedDeviceCallbacks(&scanCb, false);
  scan->setActiveScan(true);
  scan->setInterval(97);
  scan->setWindow(37);
#if RELAY
  relayInit();
#endif

  for (;;) {
    setLink(false);
    delete gFoundAddr;
    gFoundAddr = nullptr;
    if (!gLinkEnabled) {                                                // link switched off in the menu
#if RELAY
      if (gAdv || gPhone > 0) relayStop();
#endif
      gBleStopped = true;          // nothing of ours is touching the BLE stack now: safe for NimBLEDevice::deinit()
      vTaskDelay(pdMS_TO_TICKS(300)); continue;
    }
    gBleStopped = false;           // about to scan, connect or pair: deinit must wait for us to park again first
#if RELAY
    // (advertising restarts when the detector links again)
#endif

    ensureOwnAddr();
    detNameFlush();
    static bool useDirect = true;
    static uint32_t waitLogMs = 0, waitSince = 0;
    if (gPickGo) {                                   // picker: switch detector, no restart
      char pAddr[sizeof gPickAddr], pName[sizeof gPickName]; uint8_t pType;
      { Guard gd;                                    // copy the pick, then clear it, so a second tap can't change it mid-copy
        strlcpy(pAddr, gPickAddr, sizeof pAddr); strlcpy(pName, gPickName, sizeof pName); pType = gPickType;
        gSavedAddr = pAddr; gSavedType = pType;
        gDetName = pName;
        gPickGo = false; }
      { std::string m = gDetName.substr(0, gDetName.find('@')); if (m.size() < sizeof gModelTxt) strlcpy(gModelTxt, m.c_str(), sizeof gModelTxt); }
      { Preferences p; if (p.begin("r8relay", false)) { p.putString("addr", pAddr); p.putUChar("atype", pType); p.putString("name", pName); p.end(); } }
      dlog("[ble] detector picked: %s %s", pName, pAddr);
      { int ki = gAutoSw ? kdFind(pAddr) : -1; if (ki >= 0) kdAdopt(ki, pType); }   // picked one linked before: relay uses its stored identity
      useDirect = true; waitLogMs = waitSince = 0; gPairBackoffMs = 0;
    }
    if (gPickOpen && gPickState != 1) { scan->setWindow(97); boundedScan(scan, 2); scan->setWindow(37); scan->clearResults(); }   // fill the picker list
    bool direct = false;
#if RELAY
    if (useDirect && !gSavedAddr.empty()) {          // known detector: connect straight away, no scan
      delete gFoundAddr;                             // the picker scan above may have set it
      gFoundAddr = new NimBLEAddress(gSavedAddr, gSavedType);
      direct = true;
      if (!waitSince) dlog("[ble] connecting to saved detector %s", gSavedAddr.c_str());
    }
#endif
    if (!direct) {
      Serial.println("[ble] scanning...");
      boundedScan(scan, 6);             // up to 6 s, or until the callback stops it
      scan->clearResults();
    }
    if (!gFoundAddr) {
      // A saved detector that isn't answering (busy with a phone, switched off, out of range): keep retrying it,
      // never adopt another detector. "!det <addr>" picks a different one.
      if (!gSavedAddr.empty() && (!waitLogMs || millis() - waitLogMs >= 60000)) {
        if (!waitSince) waitSince = millis();
        waitLogMs = millis();
        dlog("[ble] waiting for saved detector %s (%us)", gSavedAddr.c_str(), (unsigned)((millis() - waitSince) / 1000));
      }
      vTaskDelay(pdMS_TO_TICKS(500));
      { static bool flip = false; flip = !flip; useDirect = !(gAutoSw && gKDn >= 2) || flip; }   // several known: alternate direct tries with scans
      continue;
    }
    if (!gLinkEnabled) continue;

    if (gAutoSw && !direct && !gPickOpen && !gPickGo) {       // found a different detector linked before: become that detector
      int ki = kdFind(gFoundAddr->toString());
      if (ki >= 0 && strcasecmp(gSavedAddr.c_str(), gFoundAddr->toString().c_str()) != 0) kdAdopt(ki, gFoundAddr->getType());
    }
    NimBLEClient* cl = NimBLEDevice::createClient();
    cl->setClientCallbacks(&clientCb, false);
    cl->setConnectTimeout(direct ? 4 : 8);
    if (!cl->connect(*gFoundAddr)) {
      const int cerr = cl->getLastError();
      dg::C.connFail++;
      // err 2 (BLE_HS_EALREADY): an earlier connect attempt is still pending in the host. It never clears by itself
      // (seen: hundreds of err 2 in a row, scans blocked so the picker showed nearby detectors as "not seen lately",
      // and a detector in pairing mode timed out). Cancel the stale attempt; only log the first of a run.
      // err 2 (EALREADY) also comes back while a scan is still running in the host (the GAP master is busy with
      // discovery), even after NimBLEScan reports it stopped; err 0 means the client object was still busy. Find out
      // which and clear it, every time, and log the state so a repeat can be diagnosed.
      const bool busy = cerr == BLE_HS_EALREADY || cerr == 0;
      if (busy && !ble_hs_synced()) { vTaskDelay(pdMS_TO_TICKS(200)); }   // host not ready (err 0 also means this): just wait
      else if (busy) {
        const int disc = ble_gap_disc_active(), conn = ble_gap_conn_active(), sc = scan->isScanning();
        int rd = 0, rcn = 0;
        if (disc) rd = ble_gap_disc_cancel();
        if (conn) rcn = ble_gap_conn_cancel();
        if (sc && !disc) scan->stop();
        if (gBusyN++ < 3) dlog("[ble] connect failed (err %d): disc %d conn %d scanning %d -> cancel %d/%d", cerr, disc, conn, sc, rd, rcn);
      } else if (cerr == BLE_HS_ENOADDR) { ensureOwnAddr();
      } else { if (gBusyN > 3) dlog("[ble] (%u x busy)", (unsigned)gBusyN); gBusyN = 0; dlog("[ble] connect failed (err %d)", cerr); }
      NimBLEDevice::deleteClient(cl);
      // err 574 (HCI 0x3E, connection not established) is usually a missed timing window, not a changed address:
      // retry the known address a few times before falling back to a 6 s scan (that scan made switching take ~14 s).
      if (direct && !busy && cerr != BLE_HS_ENOADDR && ++directFails >= ((gAutoSw && gKDn >= 2) ? 1 : 4)) { useDirect = false; directFails = 0; }   // several known detectors: after one miss scan for any of them (the scan also finds the saved one)   // next round: scan, in case the address changed
      vTaskDelay(pdMS_TO_TICKS(direct ? 150 : 2000));
      continue;
    }
    directFails = 0;
    if (gBusyN > 3) dlog("[ble] (%u x busy before this connect)", (unsigned)gBusyN);
    gBusyN = 0;
    useDirect = true;
    waitLogMs = waitSince = 0;
    gDs1Probe = false;
    if (!gLinkEnabled) {                 // switched off while connecting: let go immediately
      cl->disconnect();
      NimBLEDevice::deleteClient(cl);
      continue;
    }

#if DETECTOR_V1
    if (v1Name(gDetName)) {              // Valentine One: no pairing, own protocol
      v1Session(cl);
      if (cl->isConnected()) cl->disconnect();
      NimBLEDevice::deleteClient(cl);
      vTaskDelay(pdMS_TO_TICKS(1000));
      continue;
    }
#endif
    // Pair/bond first: the detector appears to drop unauthenticated clients and return empty reads.
    dlog("[ble] pairing...");
    bool paired = cl->secureConnection();
    if (!paired) dg::C.pairFail++;
    dlog("[ble] pair: %s (err %d)", paired ? "ok" : "FAILED", paired ? 0 : cl->getLastError());
    if (!paired) vTaskDelay(pdMS_TO_TICKS(150));  // let the detector's disconnect land before checking
    if (!paired || !cl->isConnected()) {
      if (cl->isConnected()) cl->disconnect();
      // The R8W answers a refused pairing with SMP "repeated attempts" (err 0x509) if we retry every few seconds, so
      // back off (10 s, doubling, max 60 s). Pairing mode on the detector: MENU > BT Pairing > MENU.
      gPairBackoffMs = gPairBackoffMs ? (gPairBackoffMs * 2 > 60000 ? 60000 : gPairBackoffMs * 2) : 10000;
      if (gPickState == 1 || gPickState == 3) { gPickState = 3; gPairBackoffMs = 10000; }
      dlog("[ble] dropped during pairing; retry in %us (is the detector in BT Pairing mode?)", (unsigned)(gPairBackoffMs / 1000));
      NimBLEDevice::deleteClient(cl);
      // Wait, but keep the picker's list fresh (it showed nearby detectors as "not seen lately" during a 60 s back-off),
      // and let a pick end the wait.
      { const uint32_t t0 = millis();
        while (millis() - t0 < gPairBackoffMs && !gPickGo) {
          if (gPickOpen) { scan->setWindow(97); boundedScan(scan, 2); scan->setWindow(37); scan->clearResults(); }
          else vTaskDelay(pdMS_TO_TICKS(100));
        } }
      continue;
    }
    gPairBackoffMs = 0;
    vTaskDelay(pdMS_TO_TICKS(200));

#if DETECTOR_ESCORT
    {   // Escort / Beltronics / Cobra: own F5 protocol on the Escort service (or the Cobra service with the same characteristics)
      NimBLERemoteService* es = cl->getService(NimBLEUUID(esc::uuid::ESCORT_SERVICE));
      if (!es) es = cl->getService(NimBLEUUID(esc::uuid::COBRA_IRADAR_SERVICE));
      if (es) {
        escortSession(cl, es);
        if (cl->isConnected()) cl->disconnect();
        NimBLEDevice::deleteClient(cl);
        vTaskDelay(pdMS_TO_TICKS(1000));
        continue;
      }
    }
#endif

#if DETECTOR_DS1
    if (gDetName.empty()) {   // saved/pinned by address, no name: the DS1's firmware string (Device Information, 0x2A28) starts with "DS1"
      NimBLERemoteService* di = cl->getService(NimBLEUUID((uint16_t)0x180A));
      NimBLERemoteCharacteristic* vc = di ? di->getCharacteristic(NimBLEUUID((uint16_t)0x2A28)) : nullptr;
      if (vc && vc->canRead() && ds1::versionIsDs1(std::string(vc->readValue()))) { gDs1Probe = true; dlog("[ds1] firmware string says DS1"); }
    }
#endif
    const bool ds1 = ds1Now();
    NimBLERemoteService* svc = cl->getService(r8::UUID_DATA_SERVICE);
    NimBLERemoteCharacteristic* tc = svc ? svc->getCharacteristic(r8::UUID_TELEMETRY) : nullptr;
    NimBLERemoteCharacteristic* ac = svc ? svc->getCharacteristic(r8::UUID_ALERTS) : nullptr;
    // DS1: telemetry may not notify (then it is read once a second)
    if (!tc || !ac || !ac->canNotify() || (!ds1 && !tc->canNotify())) {
      dlog("[ble] data svc/chars missing: svc=%d t=%d a=%d", svc!=nullptr, tc!=nullptr, ac!=nullptr);
      cl->disconnect();
      NimBLEDevice::deleteClient(cl);
      vTaskDelay(pdMS_TO_TICKS(5000));
      continue;
    }
    dlog("[ble] T: read=%d notif=%d ind=%d", tc->canRead(), tc->canNotify(), tc->canIndicate());
    dlog("[ble] A: read=%d notif=%d ind=%d", ac->canRead(), ac->canNotify(), ac->canIndicate());
    bool okT = (ds1 && !tc->canNotify()) ? true : tc->subscribe(true, onTelemetry);
    bool okA = ac->subscribe(true, onAlerts);
    dlog("[ble] subscribe T=%s A=%s", okT ? "ok" : "FAIL", okA ? "ok" : "FAIL");
    if (!okT || !okA) {
      // Some devices only send data over an encrypted (paired) link. Try to secure it, then subscribe again.
      dlog("[ble] trying to pair...");
      NimBLEDevice::setSecurityAuth(true, false, true);
      NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
      dlog("[ble] pair: %s", cl->secureConnection() ? "ok" : "FAILED");
      okT = (ds1 && !tc->canNotify()) ? true : tc->subscribe(true, onTelemetry);
      okA = ac->subscribe(true, onAlerts);
      dlog("[ble] resub T=%s A=%s", okT ? "ok" : "FAIL", okA ? "ok" : "FAIL");
    }
    // Read the current values once, so the real packet format shows up immediately.
    if (tc->canRead()) {
      std::string v = tc->readValue();
      dlog("[ble] tel read %uB: %.24s", (unsigned)v.size(), v.c_str());
      if (!v.empty()) handleTelemetry(v, false);
    }
    if (ac->canRead()) {
      std::string v = ac->readValue();
      dlog("[ble] alert read %uB: %.22s", (unsigned)v.size(), v.c_str());
      if (!v.empty()) handleAlerts(v, false);
    }
    setLink(true);
    dg::C.detConnects++; dg::linkUpMs = millis();
    dlog("[ble] detector link UP (#%u)", (unsigned)dg::C.detConnects);
    if (gDetName.find('@') != std::string::npos) detNameRemember(gSavedAddr.c_str(), gDetName.c_str(), true);
    detNameFlush(true);
    if (gPickState == 1 || gPickState == 3) gPickState = 2;
#if RELAY
    relayLinkUp(cl, svc);
#endif

    // If no notification arrives within 4 s, fall back to reading the values once a second.
    uint32_t tLink = millis(), tPoll = 0;
    bool polling = false;
    gBleBeat = millis(); gDetCl = cl; gDetPolling = false;
    while (cl->isConnected() && gLinkEnabled) {
      vTaskDelay(pdMS_TO_TICKS(50));
      gBleBeat = millis(); gStage = 'L';
      detNameFlush();
      if (TEST_HOOKS && gTestStall) { gTestStall = false; dlog("[ble] test stall 20 s"); vTaskDelay(pdMS_TO_TICKS(20000)); }
      if (gPickGo) { dlog("[ble] switching detector"); cl->disconnect(); break; }
      { static uint32_t tPick = 0;                   // picker open: scan 3 s every 8 s so other detectors show up
        // Not blocking: a blocking scan waits forever if the scan-complete event never comes (likely cause of a pick that
        // froze the link at step L). Start it, wait up to 3 s, then stop it.
        if (gPickOpen && !gPickGo && millis() - tPick > 6000) { tPick = millis(); gStage = 'P';
          scan->setWindow(97);
          if (scan->start(2, [](NimBLEScanResults) {}, false)) {
            for (int w = 0; w < 30 && scan->isScanning() && !gPickGo; w++) vTaskDelay(pdMS_TO_TICKS(100));
            if (scan->isScanning()) scan->stop();
          }
          scan->setWindow(37); scan->clearResults(); gBleBeat = millis(); gStage = 'L'; } }
#if RELAY
      relayServiceWrites();
#endif
      if (gCmdReq) {
        char cmd[sizeof gCmdTxt];                 // copy first: the UI / USB may queue the next command once the flag clears
        strlcpy(cmd, (const char*)gCmdTxt, sizeof cmd);
        gCmdReq = false;
        NimBLERemoteService* cs = cl->getService(NimBLEUUID("1842467c-7cbc-11e9-8f9e-2a86e4085a59"));
        NimBLERemoteCharacteristic* cc = cs ? cs->getCharacteristic(NimBLEUUID("2c86686a-53dc-25b3-0c4a-f0e10c8dee20")) : nullptr;
        if (cc) { cc->writeValue((const uint8_t*)cmd, strlen(cmd), false); Serial.printf("[cmd] sent %s\n", cmd); }
        else Serial.println("[cmd] no command characteristic");
#if RELAY
        gRefreshAt = millis() + 800;     // re-read settings and print what changed
#endif
      }
      // No automatic settings dump after a link-up: its GATT lookups hung the link on a DS1 and an R8 (seen live).
      // "!settings" still dumps on request (gSetReq below).
      if (gSetReq) {
        gSetReq = false;
        static const char* const su[] = {"2d86686a-53dc-25b3-0c4a-f0e10c8dee20", "5a87b4ef-3bfa-76a8-e642-92933c31434f",
                                          "6c290d2e-1c03-aca1-ab48-a9b908bae79e", "6eb675ab-8bd1-1b9a-7444-621e52ec6823",
                                          "15005991-b131-3396-014c-664c9867b917"};
        for (int i = 0; i < 5; i++) {
          gStage = 'G'; NimBLERemoteCharacteristic* ch = svc->getCharacteristic(su[i]);
          if (!ch) { Serial.printf("[set] %d missing\n", i); continue; }
          gStage = 'D'; NimBLERemoteDescriptor* ds = ch->getDescriptor(NimBLEUUID((uint16_t)0x2901));
          std::string nm = ds ? std::string(ds->readValue()) : std::string("?");
          std::string v = (i < 2) ? std::string(ch->readValue()) : std::string();
          for (int w = 0; w < 40 && Serial.availableForWrite() < 128; w++) vTaskDelay(pdMS_TO_TICKS(5));
          Serial.printf("[set] %d %.8s name=\"%s\" len=%u\n", i, su[i], nm.c_str(), (unsigned)v.size());
#if DRIVE_LOG
          { char h[96]; snprintf(h, sizeof h, "[set] %d %.8s name=\"%.20s\" len=%u", i, su[i], nm.c_str(), (unsigned)v.size()); dg::dlAppend('S', h); }
#endif
          for (size_t j = 0; j < v.size(); j += 16) {          // 16 bytes per line, flushed: USB CDC drops bytes on long bursts
            char ln[64]; int k = snprintf(ln, sizeof ln, "[set] %d %03u:", i, (unsigned)j);
            for (size_t b = j; b < v.size() && b < j + 16; b++) k += snprintf(ln + k, sizeof ln - k, "%02x", (uint8_t)v[b]);
            // Tx timeout is 0 on the T4-S3 (never stall without a PC), so wait for buffer room ourselves.
            for (int w = 0; w < 40 && Serial.availableForWrite() < 64; w++) vTaskDelay(pdMS_TO_TICKS(5));
            Serial.println(ln); vTaskDelay(pdMS_TO_TICKS(40));
#if DRIVE_LOG
            dg::dlAppend('S', ln);
#endif
          }
        }
      }
#if RELAY
      bleReadStatics();
#endif
      if (gScanReq) { gScanReq = false; Serial.println("[ble] scan while linked"); boundedScan(scan, 6); scan->clearResults(); }
      uint32_t notified;
      { Guard gd; notified = g.notifyCount; }
      if (!polling && notified == 0 && millis() - tLink > 4000) {
        polling = true; gDetPolling = true;
        dlog("[ble] no notifications in 4s; polling");
      }
      // Alerts are only notified when they change. Re-read them every 2 s so a missed "all clear" can't leave a stale
      // alert (and its MUTE button) on screen.
      static uint32_t tSync = 0;
      if (!polling && millis() - tSync >= 2000) {
        tSync = millis();
        gStage = 'a'; if (ac->canRead()) { std::string v = ac->readValue(); if (!v.empty()) handleAlerts(v, false); }
      }
      if (polling && millis() - tPoll >= 1000) {
        tPoll = millis();
        static uint32_t pn = 0;
        gStage = 't'; if (tc->canRead()) { std::string v = tc->readValue(); if ((pn++ % 5) == 0) dlog("[poll] tel %uB", (unsigned)v.size()); if (!v.empty()) { handleTelemetry(v, false);
#if RELAY
          relayPolled(0, v);
#endif
        } }
        gStage = 'A'; if (ac->canRead()) { std::string v = ac->readValue(); if (!v.empty()) { handleAlerts(v, false);
#if RELAY
          relayPolled(1, v);
#endif
        } }
      }
    }
    gDetCl = nullptr;
#if RELAY
    relayLinkDown();
#endif
    {
      uint32_t sec = (millis() - dg::linkUpMs) / 1000;
      dg::C.lastLinkSec = sec; if (sec > dg::C.longestLinkSec) dg::C.longestLinkSec = sec;
      if (gLinkEnabled) { dg::C.detDrops++; dlog("[ble] link was up %us, then dropped", (unsigned)sec); }
      else dlog("[ble] link closed from menu after %us", (unsigned)sec);
    }
    if (cl->isConnected()) cl->disconnect();   // link switched off in the menu

    NimBLEDevice::deleteClient(cl);
    vTaskDelay(pdMS_TO_TICKS(gPickGo ? 150 : 1000));   // switching detector: go straight to the new one
  }
}

#endif  // !DEMO_MODE
