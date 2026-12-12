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
  for (uint32_t w = 0; w < secs * 10 + 10 && scan->isScanning() && !gPickGo; w++) vTaskDelay(pdMS_TO_TICKS(100));
  if (scan->isScanning()) scan->stop();
  gBleBeat = millis();
}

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
      vTaskDelay(pdMS_TO_TICKS(300)); continue;
    }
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
      useDirect = true; waitLogMs = waitSince = 0; gPairBackoffMs = 0;
    }
    if (gPickOpen && gPickState != 1) { scan->setWindow(97); boundedScan(scan, 2); scan->setWindow(37); scan->clearResults(); }   // fill the picker list
    bool direct = false;
#if RELAY
    if (useDirect && !gSavedAddr.empty()) {          // known detector: connect straight away, no scan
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
      vTaskDelay(pdMS_TO_TICKS(500)); useDirect = true; continue;
    }
    if (!gLinkEnabled) continue;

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
      if (direct && !busy && cerr != BLE_HS_ENOADDR && ++directFails >= 4) { useDirect = false; directFails = 0; }   // next round: scan, in case the address changed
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
#if DRIVE_LOG
      // Drive log: save a full settings dump ~10 s after each detector link-up (to map a new detector's settings).
      static uint32_t tSetDump = 0, dumpedFor = 0;
      // Off: this dump's GATT lookups hung the link on a DS1 and an R8 (seen live). "!settings" still dumps on request.
      dumpedFor = tLink;
      if (dumpedFor != tLink) { if (!tSetDump) tSetDump = millis() + 10000; if ((int32_t)(millis() - tSetDump) >= 0) { gSetReq = true; dumpedFor = tLink; tSetDump = 0; } }
#endif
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
