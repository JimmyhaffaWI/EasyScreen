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
// Escort family only: the display's other addresses (lk::slotAddr). Bench: after a reset of the display a Cobra RAD 700i
// and a Redline 360c refused it for minutes (err 13, err 574) until they were power cycled, and a RAD 490i refused both
// addresses it had paired with for 35+ min (2026-12-13 20:39). A 574 means it was advertising and our connect went
// unanswered. So after ALT_AFTER_574 of those in a row the next try comes from a new address (a stranger to the
// detector, which pairs anew anyway, lk::nextSlot). Tries that saw nothing (err 13, a scan without it) switch too, after
// lk::ALT_AFTER_NOT_SEEN, back to the address it last answered on: a detector calling back only that one is invisible
// from the others. A boot starts on the address the Escort-family detector last answered on (lk::AddrMemo). Uniden, DS1
// and V1 always use the first address (their bonds are tied to it).
static uint8_t gOwnPrim[6];       // the first (usual) address, little-endian
static int gOwnSlot = 0;          // the address in use now (0 = the first)
static lk::AltCount gAltN;        // 574s or refused pairings, and tries that saw nothing, in a row (Escort family)
static lk::AddrMemo gAddrMemo;    // the address an Escort-family detector last answered on (NVS r8relay "alt2")
// True if that address is in use now. The controller can refuse the change (while advertising, scanning or initiating):
// then the caller keeps its count and tries again on the next pass (the first failure and every 50th are logged).
static bool ownAddrSelect(int slot) {
  if (!gOwnRndSet) return false;
  slot %= lk::ADDR_SLOTS;
  if (slot == gOwnSlot) return true;
  uint8_t a[6];
  lk::slotAddr(gOwnPrim, slot, a);
  const int rc = ble_hs_id_set_rnd(a);
  static uint32_t fails = 0;
  if (rc == 0) { memcpy(gOwnRnd, a, 6); gOwnSlot = slot; fails = 0; }
  if (rc == 0 || fails++ % 50 == 0)
    dlog("[link] display address %02x:%02x:%02x:%02x:%02x:%02x (%s): %s", a[5], a[4], a[3], a[2], a[1], a[0], lk::slotName(slot), rc == 0 ? "ok" : "FAILED");
  return rc == 0;
}
// Picker tap or USB !pick (gPickAddr, gPickName, gPickType filled in first): the BLE task switches to it. A connect
// still waiting for another detector is cancelled, and a link still being set up to another detector (pairing, service
// discovery) is closed, so the pick goes first instead of waiting out a 5 s connect window or a pairing timeout.
// An address that can't be connected to (all zero: a bonded detector the scan saw under its hidden address) is refused:
// false, nothing changes.
static bool pickRequest() {
  char to[18], want[18];
  { Guard gd; strlcpy(to, gConnTo, sizeof to); strlcpy(want, gPickAddr, sizeof want); }
  if (!lk::addrUsable(want)) { dlog("[link] pick refused: %s is not an address to connect to", want); return false; }
  gPickMs = millis() | 1;
  gPickState = 1; gPickGo = true;
  if (!to[0] || lk::pickKeepsLink(to, want)) return true;   // the same detector: the BLE task keeps its link (pickKept)
  const int h = gConnPendH;
  if (h >= 0) { gCloseWhy = lk::closeReason(gCloseWhy, gCloseSent, "another detector picked"); gCloseSent = true; ble_gap_terminate((uint16_t)h, BLE_ERR_REM_USER_CONN_TERM); dlog("[link] pick: closing the link setup to %s", to); }
  else if (ble_gap_conn_active()) { const int rc = ble_gap_conn_cancel(); dlog("[link] pick: connect to %s cancelled (rc %d)", to, rc); }
  return true;
}
// Before the BLE stack is freed (a software update): the link goes off and a link still being set up (pairing or service
// discovery, which can block for many seconds) or a connect under way is ended now, so the BLE task parks quickly.
static void linkStopNow(const char* why) {
  gLinkEnabled = false;
  const int h = gConnPendH;
  if (h >= 0) { gCloseWhy = lk::closeReason(gCloseWhy, gCloseSent, why); gCloseSent = true; ble_gap_terminate((uint16_t)h, BLE_ERR_REM_USER_CONN_TERM); }
  else if (ble_gap_conn_active()) ble_gap_conn_cancel();
  dlog("[link] stopped: %s", why);
}
// The detector answered for the first time on this link: the run is over, log its times.
// gTrySince: when this run of searching / connecting began (0 = answered, or not trying). Cleared at the first answer,
// not at a link-level connect: a detector that links and then refuses or stays silent keeps its run clock, so NOT
// FOUND, the advert window and the slower retry after a minute still come.
static uint32_t gTrySince = 0;
static lk::NeedApp gNeedApp;      // an Escort that only answers after Drive Smarter's account login (lk::NeedApp)
static lk::Calm gCalm;            // calm relink after an Escort-family link ended (lk::Calm)
static bool gEscAcctLayout = false;   // the Escort just linked has the account characteristics (set by escSession)
static void boundedScan(NimBLEScan* scan, uint32_t secs);
static void pickerScan(NimBLEScan* scan, uint32_t secs);
static lk::LayoutCache gEscLayout;       // Escort service layout per address, learned before pairing (NVS r8relay "escl")
static lk::LookFails gLookFails;         // looks that told nothing, per address (RAM): after 2 it pairs as before
static char gPairOnce[18] = "";          // picked while stored as the account layout: paired once (lk::escPlanFor, review M1)
static lk::EscPlan escPlanNow(const char* addr) {
  return lk::escPlanFor(gEscLayout.get(addr), gLookFails.exhausted(addr), gPairOnce[0] && lk::LayoutCache::same(gPairOnce, addr));
}
static void layoutSet(const char* addr, uint8_t layout) {
  if (!gEscLayout.set(addr, layout)) return;
  char b[lk::LayoutCache::N * 21 + 1]; gEscLayout.save(b, sizeof b);
  Preferences p; if (p.begin("r8relay", false)) { p.putString("escl", b); p.end(); }
}
extern "C" int ble_store_util_delete_peer(const ble_addr_t* peer_id_addr);   // NimBLE host (ble_store_util.c)
// Our stored keys for the Escort at a, removed (lk::escBondDrop). keepLink: from the store only, so a link to it stays
// up for the pairing that follows (NimBLEDevice::deleteBond, ble_gap_unpair, would end it). True if there were any.
static bool escKeysDrop(const std::string& a, bool keepLink) {
  for (int b = 0; b < NimBLEDevice::getNumBonds(); b++) {
    NimBLEAddress ba = NimBLEDevice::getBondedAddress(b);
    if (strcasecmp(ba.toString().c_str(), a.c_str())) continue;
    if (!keepLink) return NimBLEDevice::deleteBond(ba);
    ble_addr_t p; p.type = ba.getType(); memcpy(p.val, ba.getNative(), 6);
    return ble_store_util_delete_peer(&p) == 0;
  }
  return false;
}
// NOT SUPPORTED on screen (lt::NEEDAPP, picker state 5) for lk::NeedApp::RETRY_MS: a pick or the menu ends the wait.
static void needAppWait() {
  gLinkPhase = lt::NEEDAPP;
  if (gPickState == 1 || gPickState == 3 || gPickState == 4) gPickState = 5;
  NimBLEScan* scan = NimBLEDevice::getScan();
  const uint32_t t0 = millis();
  while (millis() - t0 < lk::NeedApp::RETRY_MS && !gPickGo && gLinkEnabled) {
    gBleBeat = millis(); gStage = 'b';
    if (gPickOpen) { pickerScan(scan, 2); }
    else vTaskDelay(pdMS_TO_TICKS(100));
  }
}
static char gLkBoot[72] = "";      // this boot's boot run, for !linkstats (@LINKBOOT): its summary or why it failed
static void lkReady() {
  gAltN.answered();                                 // the detector talks to us: no reason left to switch address
  gNeedApp.clear(); gCalm.clear();
  gTrySince = 0;
  if (!gPickGo && (gPickState == 1 || gPickState == 3 || gPickState == 4 || gPickState == 5)) gPickState = 2;   // the picker says connected only now
  if (!gRun.ready(millis())) return;
  gLkStats.ready++; gLkStats.addRun(gRun);
  char b[72]; lk::summary(b, sizeof b, gRun); dlog("%s", b);
  if (gRun.kind == lk::ST_BOOT) strlcpy(gLkBoot, b, sizeof gLkBoot);
  dg::flushReq = true;                              // into the drive log now: a soak test may cut the power next
}
// A run still going after lt::NOT_FOUND_S: say why, once.
static void lkRunTick() {
  if (!gRun.active || gRun.failLogged || millis() - gRun.t0 < (uint32_t)lt::NOT_FOUND_S * 1000) return;
  gRun.failLogged = true;
  char b[72]; lk::failText(b, sizeof b, gRun, millis()); dlog("%s", b);
  if (gRun.kind == lk::ST_BOOT) strlcpy(gLkBoot, b, sizeof gLkBoot);
  dg::flushReq = true;
}
// The link dropped. A run that never got its first answer goes on (its 20 s line still tells), otherwise a new one starts.
static void lkDropped() {
  gLkStats.drops++;
  if (gRun.active) gRun.tConn = 0; else gRun.start(lk::ST_DROP, millis());
}
static int directFails = 0;   // direct connects to the saved address that failed in a row
static uint32_t failRun = 0;  // the run of tries the "connect failed" log count belongs to (gTrySince)
static uint32_t gBusyN = 0;   // connect attempts in a row refused as busy (err 2 / err 0)
static uint32_t gBusySince = 0;   // when the current run of busy results began (0 = not busy)
static lk::Streak gNoAddr;        // connects failing with err 21 (no own address) without a break
static uint8_t gBusyLvl = 0;      // how far the busy recovery has gone this run: 1 clients deleted, 2 host reset
// The phase to show while the link is down: a saved detector that hasn't connected for lt::NOT_FOUND_S is NOT FOUND, not
// CONNECTING forever (it flipped back to CONNECTING on every try). NOT ADVERTISING once the scans have seen other devices
// but nothing from it for lt::NOT_ADV_S (lk::Silence). Refused and memory full keep their own words.
static uint8_t downPhase(uint8_t p) {
  if ((p == lt::SEARCH || p == lt::CONNECT) && gNeedApp.on) return lt::NEEDAPP;
  if ((p == lt::SEARCH || p == lt::CONNECT) && gTrySince && !gSavedAddr.empty() && millis() - gTrySince >= (uint32_t)lt::NOT_FOUND_S * 1000) {
    Guard gd; return gSilence.silent(gTrySince, millis()) ? lt::NOTADV : lt::NOTFOUND;
  }
  return p;
}
// While the link is down and a detector is saved: one line per advert window (lk::AdvWin), what the scans saw.
static void lkAdvTick() {
  const uint32_t now = millis();
  if (!gTrySince || gSavedAddr.empty()) { Guard gd; gAdvWin.t0 = 0; gSilence.logged = false; return; }   // linked, or nothing to look for
  char b[96], e[72] = "", r[72] = "";
  bool silentNow = false;
  { Guard gd;                                       // (dlog takes its own lock: log after this one)
    if (!gSilence.logged && gSilence.silent(gTrySince, now)) { gSilence.logged = true; silentNow = true; }
  }
  if (silentNow) dlog("[link] detector silent %ds, asking for a power cycle", lt::NOT_ADV_S);
  { Guard gd;
    if (!gAdvWin.t0) { gAdvWin.reset(now | 1); return; }
    if (!lk::advWinDue(now - gTrySince, now - gAdvWin.t0)) return;
    lk::advWinText(b, sizeof b, gAdvWin, now, gOwnSlot);
    if (gAdvWin.savedSeen()) lk::advDetText(r, sizeof r, gAdvWin);   // its signal, and how soon a scan heard it
    if (gAdvWin.elsewhere) snprintf(e, sizeof e, "[link] adv: %s also at %s", gDetName.c_str(), gAdvWin.elseAddr);
    gAdvWin.reset(now | 1); }
  dlog("%s", b);
  if (r[0]) dlog("%s", r);
  if (e[0]) dlog("%s", e);
}
static uint32_t gRetryMs = 0;     // wait before the next connect try after a failed one (1 s, doubling, max 8 s)
static int pairFailsInRow = 0;    // failed pairings in a row (lk::showRefused)
// Take the pick (gPickAddr, gPickName, gPickType): save it and start its run. linked: the link to it is already up or
// being set up (a tap on the detector being connected), so it is kept and the run counts as connected now.
static void takePick(bool linked) {
  char pAddr[sizeof gPickAddr], pName[sizeof gPickName]; uint8_t pType; bool ok;
  { Guard gd;                                      // copy the pick, then clear it, so a second tap can't change it mid-copy
    strlcpy(pAddr, gPickAddr, sizeof pAddr); strlcpy(pName, gPickName, sizeof pName); pType = gPickType;
    // The one place a pick is saved: an address that can't be connected to never is (review L1: a tap on a bad tile while
    // a good pick was still pending overwrote gPickAddr after pickRequest had checked it).
    ok = lk::addrUsable(pAddr);
    if (ok) { gSavedAddr = pAddr; gSavedType = pType; } else gPickMs = 0;
    if (ok && (pName[0] || !linked)) gDetName = pName;   // kept link: a pick without a name keeps the one its session runs on
    gPickGo = false; }
  if (!ok) { gPickState = 0; dlog("[link] pick refused: %s is not an address to connect to", pAddr); return; }   // the picker lists again
  { std::string m = gDetName.substr(0, gDetName.find('@')); if (m.size() < sizeof gModelTxt) strlcpy(gModelTxt, m.c_str(), sizeof gModelTxt); }
  { Preferences p; if (p.begin("r8relay", false)) { p.putString("addr", pAddr); p.putUChar("atype", pType); p.putString("name", gDetName.c_str()); p.end(); } }
  dlog(linked ? "[ble] detector picked: %s %s (link kept)" : "[ble] detector picked: %s %s", pName, pAddr);
  { int ki = gAutoSw ? kdFind(pAddr) : -1; if (ki >= 0) kdAdopt(ki, pType); }   // picked one linked before: relay uses its stored identity
  gPairBackoffMs = 0; gRetryMs = 0; gNeedApp.clear(); gCalm.clear(); pairFailsInRow = 0;
  gLookFails.clear(pAddr);                        // picked: looked at again from the start
  gPairOnce[0] = 0;
  if (escName(gDetName) && gEscLayout.get(pAddr) == lk::LAYOUT_ACCOUNT) {   // the user asks for it: pair it once, the link decides
    strlcpy(gPairOnce, pAddr, sizeof gPairOnce);
    dlog("[esc] picked, stored as needing the Escort app: pairing it once");
    dlog("[esc] the phone may lose its pairing with it");
  }
  if (gEscLayout.forget(pAddr)) { char b[lk::LayoutCache::N * 21 + 1]; gEscLayout.save(b, sizeof b);   // picked: looked at again (no pairing)
    Preferences p; if (p.begin("r8relay", false)) { p.putString("escl", b); p.end(); } }
  gRun.start(lk::ST_PICK, gPickMs ? gPickMs : millis()); gPickMs = 0; gLkStats.picks++;
  if (linked) gRun.connected(millis());
  gTrySince = millis() | 1;                        // a new pick gets its own 20 s before NOT FOUND (lkReady clears it)
  if (!linked) gLinkPhase = lt::SEARCH;
}
// A pick of the detector this link is to, up or being set up (pickRequest leaves that one alone): taken in place, so
// the link it asked for is not torn down and paired again. True if it was. Any other pick: false, the caller lets go.
static bool pickKept() {
  if (!gPickGo) return false;
  bool same;
  { Guard gd; same = lk::pickKeepsLink(gConnTo, gPickAddr); }
  if (!same) return false;
  takePick(true);
  return true;
}
extern "C" void ble_hs_sched_reset(int reason);   // NimBLE host (ble_hs.c): queue a full host reset
// Bench: a saved detector that kept refusing (err 574) left the host with ble_gap_conn_active() = 1 for good. Every
// connect then failed with err 2, ble_gap_conn_cancel() returned 0 but changed nothing, scans were blocked and only a
// hard reset helped. So escalate while it stays busy: after 3 busy results delete every client, after 5 s reset the
// NimBLE host (the relay's GATT server stays registered, phones reconnect, our address is put back by ensureOwnAddr),
// after 20 s restart the display. Each step is logged once per run. During a calm relink (lk::Calm) no host reset, and
// the restart only after 60 s: the clients are deleted and the connect cancelled, then the tries go on.
static void busyRecover() {
  const uint32_t now = millis();
  if (!gBusySince) gBusySince = now ? now : 1;
  const uint32_t age = now - gBusySince;
  const bool calm = gCalm.on(now);
  if (age >= (calm ? 60000u : 20000u)) {
    dlog("[ble] host still busy after %us: restarting", (unsigned)(age / 1000));
    gracefulRestart("host busy", true);   // flushed: boot #96 (bench 2026-12-13 21:19) lost this line and its reason
  }
  if (gBusyLvl < 2 && age >= 5000 && !calm) {
    gBusyLvl = 2;
    dlog("[ble] host still busy after %us: resetting the BLE host", (unsigned)(age / 1000));
    ble_hs_sched_reset(BLE_HS_ETIMEOUT);
    for (int i = 0; i < 40 && (ble_hs_synced() || i < 2); i++) vTaskDelay(pdMS_TO_TICKS(50));   // let the reset start
    for (int i = 0; i < 60 && !ble_hs_synced(); i++) vTaskDelay(pdMS_TO_TICKS(50));             // and finish (up to 3 s)
    ensureOwnAddr();
    dlog("[ble] BLE host reset: %s", ble_hs_synced() ? "synced" : "not synced yet");
    return;
  }
  if (gBusyLvl < 1 && gBusyN >= 3) {
    gBusyLvl = 1;
    std::list<NimBLEClient*> all = *NimBLEDevice::getClientList();   // a copy: deleteClient edits the list
    int n = 0;
    for (NimBLEClient* c : all) if (NimBLEDevice::deleteClient(c)) n++;
    if (ble_gap_conn_active()) ble_gap_conn_cancel();
    dlog("[ble] host busy %u times: deleted %d client(s), conn %d", (unsigned)gBusyN, n, ble_gap_conn_active());
  }
}
static void busyClear() {
  if (gBusyLvl) dlog("[ble] host free again (recovery step %u)", (unsigned)gBusyLvl);
  gBusySince = 0; gBusyLvl = 0;
}
// The link's parameters as they are now: logged right after the connect and whenever they change (checked every 2 s
// from the session loops). If a detector still ended up with more than 4 s of supervision timeout, ask for about 3 s
// once or twice per link (never a Valentine One). What the detector accepted shows in the next "[link] params" line.
// After secureConnection(): true once the link is encrypted, logged with what the pairing gave (lk::secNext). A "paired"
// that came back before encryption (NimBLE wakes on the MTU event too) waits once more for the pairing in progress.
static bool linkEncrypted(NimBLEClient* cl, bool paired) {
  for (int waits = 0;; waits++) {
    ble_gap_conn_desc d;
    const bool up = cl->isConnected() && ble_gap_conn_find(cl->getConnId(), &d) == 0;
    switch (lk::secNext(paired, up, up && d.sec_state.encrypted, waits)) {
      case lk::SEC_GO: { char s[72]; lk::secDesc(s, sizeof s, true, d.sec_state.authenticated, d.sec_state.bonded, d.sec_state.key_size);
        dlog("[ble] link security: %s", s); return true; }
      case lk::SEC_AGAIN: dlog("[ble] pairing returned before encryption: waiting for it");
        gStage = 'p'; paired = cl->secureConnection(); gBleBeat = millis(); gStage = 'N'; break;
      default: if (paired && up) dlog("[ble] link not encrypted after pairing: dropping"); return false;
    }
  }
}

static void lkParamsTick(NimBLEClient* cl, bool fresh = false) {
  static uint32_t tChk = 0; static uint16_t lastItvl = 0, lastLat = 0, lastSup = 0; static uint8_t asked = 0;
  if (fresh) { lastItvl = lastLat = lastSup = 0; asked = 0; tChk = 0; gLinkRssi = 0; gLinkRssiMs = 0; gLinkScanEndMs = 0; }
  if (!fresh && millis() - tChk < 2000) return;
  tChk = millis();
  ble_gap_conn_desc d;
  if (!cl || !cl->isConnected() || ble_gap_conn_find(cl->getConnId(), &d) != 0) return;
  { int8_t r = 0; if (ble_gap_conn_rssi(cl->getConnId(), &r) == 0 && r) { gLinkRssi = r; gLinkRssiMs = millis() | 1; } }   // for lk::lostText
  if (d.conn_itvl != lastItvl || d.conn_latency != lastLat || d.supervision_timeout != lastSup) {
    lastItvl = d.conn_itvl; lastLat = d.conn_latency; lastSup = d.supervision_timeout;
    dlog("[link] params %ums lat %u sup %ums rssi %d", itvlMs(d.conn_itvl), d.conn_latency, (unsigned)d.supervision_timeout * 10, gLinkRssiMs ? (int)gLinkRssi : 0);
  }
  if (gConnV1 || asked >= 2) return;
  const uint16_t want = lk::supervisionFor(d.conn_itvl, d.conn_latency, d.supervision_timeout);
  if (want == d.supervision_timeout) return;
  asked++;
  dlog("[link] asking for sup %ums (try %u)", (unsigned)want * 10, (unsigned)asked);
  cl->updateConnParams(d.conn_itvl, d.conn_itvl, d.conn_latency, want);
}
// Clean disconnect before a restart we chose. Every link (the detector and any phone) gets a terminate, then up to
// 500 ms for the disconnect events, so the detector frees its side at once instead of waiting out its supervision
// timeout. A bonus only: a power cut, a reset from the USB chip (esptool, a firmware upload) or a crash skips it, and
// reconnecting must work without it (lkParamsTick, lk::retryWaitMs). Runs once: from gracefulRestart, and from
// esp_restart() itself (shutdown handler) for every other restart path (Wi-Fi update, the update screen).
static volatile bool gShutDone = false;
static void bleShutdown(const char* why) {
  if (gShutDone) return;
  gShutDone = true;
  if (!NimBLEDevice::getInitialized() || !ble_hs_synced()) return;
  // The handles we track ourselves (the client list and the server's peer list may be changing in other tasks).
  uint16_t hs[CONFIG_BT_NIMBLE_MAX_CONNECTIONS + 2]; int n = 0;
  { NimBLEClient* c = gDetCl; const int ph = gConnPendH;
    if (c) hs[n++] = c->getConnId();
    if (ph >= 0 && (!n || hs[0] != (uint16_t)ph)) hs[n++] = (uint16_t)ph; }
#if RELAY
  portENTER_CRITICAL(&gLinkMux);
  for (auto& l : gLinks) if (l.used && n < (int)(sizeof hs / sizeof hs[0])) hs[n++] = l.h;
  portEXIT_CRITICAL(&gLinkMux);
#endif
  { int m = 0; for (int i = 0; i < n; i++) { ble_gap_conn_desc d; if (ble_gap_conn_find(hs[i], &d) == 0) hs[m++] = hs[i]; } n = m; }
  const uint32_t t0 = millis();
  gCloseWhy = "restart";
  for (int i = 0; i < n; i++) ble_gap_terminate(hs[i], BLE_ERR_REM_USER_CONN_TERM);
  int left = n;
  while (left > 0 && millis() - t0 < 500) {
    vTaskDelay(pdMS_TO_TICKS(10));
    left = 0; for (int i = 0; i < n; i++) { ble_gap_conn_desc d; if (ble_gap_conn_find(hs[i], &d) == 0) left++; }
  }
  dlog("[link] restart (%s): closed %d link(s) in %ums%s", why, n - left, (unsigned)(millis() - t0), left ? ", some still open" : "");
}
static void bleShutdownHandler() { dg::restartWhy("restart, no reason given", true); bleShutdown("restart"); }
static void boundedScan(NimBLEScan* scan, uint32_t secs) {
  gScanT0 = millis() | 1;
  if (!scan->start(secs, [](NimBLEScanResults) {}, false)) { gScanT0 = 0; return; }
  // Also stops as soon as the radar link is turned off (menu, or the update screen pausing Bluetooth before it tears
  // the BLE stack down): otherwise a scan already under way can run for several more seconds unnoticed.
  const uint32_t t0 = millis();
  for (uint32_t w = 0; w < secs * 10 + 10 && scan->isScanning() && !gPickGo && gLinkEnabled; w++) vTaskDelay(pdMS_TO_TICKS(100));
  if (scan->isScanning()) scan->stop();
  gScanT0 = 0;
  { Guard gd; gAdvWin.scanMs += millis() - t0; }
  gBleBeat = millis();
}
// A picker scan with no detector linked (filling the list, back-off and NOT SUPPORTED waits): full duty, or the short
// window while a phone is linked to the relay (lk::pickScanWindow).
static void pickerScan(NimBLEScan* scan, uint32_t secs) {
  scan->setWindow(lk::pickScanWindow(gPhone > 0));
  boundedScan(scan, secs);
  scan->setWindow(lk::SCAN_WINDOW_MS); scan->clearResults();
}
// A scan while a detector is linked (picker page, USB !scan): a short listening window so the link's connection events
// keep their slots (lk::LINKED_SCAN_WINDOW_MS). Noted for the line logged if the link is lost (lk::lostText).
static void linkedScan(NimBLEScan* scan, uint32_t secs) {
  scan->setWindow(lk::LINKED_SCAN_WINDOW_MS);
  gLinkScanOn = true;
  boundedScan(scan, secs);
  gLinkScanOn = false; gLinkScanEndMs = millis() | 1;
  scan->setWindow(lk::SCAN_WINDOW_MS); scan->clearResults();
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
  gV1Bogey = (uint16_t)(gV1.disp.bogey1 | (gV1.disp.bogey2 << 8));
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
    if (logged < 12) { logged++; char h[80]; size_t k = 0;
      for (size_t j = 0; j < fr[i].payload.size() && k + 3 < sizeof h; j++) k += snprintf(h + k, sizeof h - k, "%02x", fr[i].payload[j]);
      Serial.printf("[v1] id %02x %s\n", fr[i].id, h); }
    const bool hadDisp = gV1.haveDisp; const v1::Display before = gV1.disp; const size_t nBefore = gV1.table.size();
    ch |= gV1.onFrame(fr[i]);
    // Drive log: every change of the V1's mute state, laser or alert count, so mute problems can be read after a test.
    if (fr[i].id == v1::PK_DISPLAY && gV1.haveDisp && (!hadDisp || before.softMute != gV1.disp.softMute ||
        before.muteLed != gV1.disp.muteLed || before.laser != gV1.disp.laser))
      dlog("[v1] state soft=%d led=%d laser=%d img=%02x", gV1.disp.softMute, gV1.disp.muteLed, gV1.disp.laser, gV1.disp.bandArrow);
    if (fr[i].id == v1::PK_ALERT && gV1.table.size() != nBefore) {
      char t[96]; size_t k = 0;
      for (const auto& r : gV1.table) if (k + 20 < sizeof t) k += snprintf(t + k, sizeof t - k, " %x/%u/%c%s", r.band, (unsigned)r.mhz, r.dir, r.priority ? "*" : "");
      t[k] = 0;
      dlog("[v1] table %u:%s", (unsigned)gV1.table.size(), t);
    }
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
  gV1Active = true; gV1MuteReq = -1; gV1ModeReq = -1; gCmdReq = false;
#if RELAY
  if (gWriteQ) xQueueReset(gWriteQ);
  if (gPhoneBonds == 0) pairingOpen(PAIR_BOOT_MS, "V1 linked, no phone paired yet");
  relayAdvStart();                                  // advertise as "V1G2 Display" with the V1 service
#endif
  { Guard gd; g.telMs = millis(); }
  dg::C.detConnects++; dg::linkUpMs = millis();     // connected on screen at its first frame (below)
  dlog("[v1] Valentine One linked");
  bool up = false;
  uint32_t tStart = millis(), tKick = millis(), tBat = 0;
  const uint32_t v1Seen0 = gV1LastMs;
  gBleBeat = millis(); gDetCl = cl; gDetPolling = false;
  int kickFails = 0;
  while (cl->isConnected() && gLinkEnabled && (!gPickGo || pickKept())) {
    vTaskDelay(pdMS_TO_TICKS(50));
    gBleBeat = millis(); gStage = 'L';
    lkParamsTick(cl);
    if (gV1LastMs != v1Seen0) {                    // the V1's first frame on this link
      if (!up) { up = true; setLink(true); }
      lkReady();
    }
    lkRunTick();
    if (gV1MuteReq >= 0) {
      int on = gV1MuteReq; gV1MuteReq = -1;
      gStage = 'C'; v1Send(w, on ? v1::PK_MUTE_ON : v1::PK_MUTE_OFF);
      dlog("[v1] mute %s", on ? "on" : "off");
    }
    if (gV1ModeReq > 0) {                          // reqChangeMode: 1 All Bogeys, 2 Logic, 3 Advanced Logic
      const uint8_t md = (uint8_t)gV1ModeReq; gV1ModeReq = -1;
      std::vector<uint8_t> f = v1::buildFrame(v1::PK_CHANGE_MODE, {md});
      gStage = 'C'; bool ok = w->writeValue(f.data(), f.size(), false);
      dlog("[v1] mode -> %s: %s", v1::modeName(md), ok ? "sent" : "FAILED");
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
      // Bounded, non-blocking scan at the normal duty: a blocking full-duty scan here starved the V1 link (the V1 dropped
      // it after a few minutes with the picker open) and could hang the BLE task (watchdog restart at step L).
      if (millis() - tPick > 6000) { tPick = millis(); gStage = 'P'; linkedScan(NimBLEDevice::getScan(), 2); gBleBeat = millis(); } }
    // Silent for 3 s: ask for alert data again (the V1 stops sending after a reset or when another app took over).
    if (millis() - gV1LastMs > 3000 && millis() - tKick > 3000 && millis() - tStart > 1500) {
      tKick = millis(); gStage = 'C';
      if (v1Send(w, v1::PK_START_ALERTS)) kickFails = 0; else kickFails++;
    }
    // Dead link: a linked V1 streams display data ~15 times a second. Silent for 8 s with failing writes means the V1 has
    // gone (it shows no Bluetooth light) even though the stack still reports a connection, so drop it and reconnect
    // instead of showing "connected" with NO DATA until the 20 s watchdog or forever.
    // Silence alone decides: the 08:30 failure had writes "succeeding" (no-response writes only queue) while the V1 was gone.
#if TEST_HOOKS
    if (gV1HoldMs) gV1LastMs = millis();          // frames are being injected: the real V1's are ignored on purpose
#endif
    if (millis() - gV1LastMs > 8000 && millis() - tStart > 8000) {
      dlog("[v1] silent %lus (start-alerts writes failing: %d): dropping the link to reconnect", (unsigned long)((millis() - gV1LastMs) / 1000), kickFails);
      gStage = 'D'; detClose(cl, "V1 silent 8 s");
      for (int i = 0; i < 20 && cl->isConnected(); i++) vTaskDelay(pdMS_TO_TICKS(100));
      gBleBeat = millis();
      break;
    }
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
  { Guard gd; g.tel = r8::Telemetry(); } gV1Mode = 0; gV1Bogey = 0;   // no V1 voltage or mode left for the next detector
  gDetCl = nullptr;
  setLink(false);
#if RELAY
  relayLinkDown();                                  // drop the phones and stop advertising until a V1 is linked again
#endif
  { uint32_t sec = (millis() - dg::linkUpMs) / 1000; dg::C.lastLinkSec = sec; if (sec > dg::C.longestLinkSec) dg::C.longestLinkSec = sec;
    if (gLinkEnabled && !gPickGo) { dg::C.detDrops++; lkDropped(); dlog("[v1] link was up %us, then dropped", (unsigned)sec); } }
}
#endif  // DETECTOR_V1

// ------------------------------------------------------------------ DS1 extras (Response, Setting1)
#if DETECTOR_DS1
// DS1, before Alerts: notify on Response (5987b4ef), then Setting1 (2d86686a), the order Radenso's Nexus library uses.
// Our DS1 sent no alert notifications while we skipped Response; whether this order changes that is logged by ds1Tick.
static void ds1SubscribeFirst(NimBLEClient* cl, NimBLERemoteService* svc) {
  NimBLERemoteService* cs = cl->getService(NimBLEUUID(ds1::UUID_CMD_SERVICE));
  NimBLERemoteCharacteristic* rc = cs ? cs->getCharacteristic(NimBLEUUID(ds1::UUID_RESPONSE)) : nullptr;
  NimBLERemoteCharacteristic* sc = svc ? svc->getCharacteristic(NimBLEUUID(ds1::UUID_SETTING1)) : nullptr;
  const bool okR = rc && (rc->canNotify() || rc->canIndicate()) && rc->subscribe(rc->canNotify(), onDs1Resp);
  const bool okS = sc && (sc->canNotify() || sc->canIndicate()) && sc->subscribe(sc->canNotify(), onDs1Setting1);
  dlog("[ds1] subscribe resp=%s setting1=%s", !rc ? "missing" : okR ? "ok" : "FAIL", !sc ? "missing" : okS ? "ok" : "FAIL");
}
// Per link: what ds1Tick has logged so far, and the Setting1 read.
struct Ds1Link {
  bool notifyLogged = false, noneLogged = false;
  uint32_t readAt = 3000;    // read Setting1 this long after link-up (0 = not wanted now)
  uint32_t tReq = 0;         // read started (0 = none running)
  uint32_t seq = 0;          // gDs1Set1Seq already logged
};
// Setting1 read without the blocking readValue (whose 5 s bound ends the link): our own read with a 4 s timeout that
// only gives up. A settings dump right after link-up once hung the link, so it is one read, a few seconds in, and the
// polling reads wait while it runs (one GATT request at a time, like Nexus).
static volatile int gDs1RdSt = 0;                  // 0 idle, 1 waiting, 2 done, 3 failed
static volatile uint32_t gDs1RdGen = 0;            // a callback from an older (timed out) read is ignored
static std::string gDs1Rd;                         // (Guard)
static int ds1ReadCb(uint16_t, const struct ble_gatt_error* err, struct ble_gatt_attr* attr, void* arg) {
  if ((uint32_t)(uintptr_t)arg != gDs1RdGen || gDs1RdSt != 1) return 0;
  if (err->status == 0 && attr) { Guard gd; if (gDs1Rd.size() < 256) gDs1Rd.append((const char*)attr->om->om_data, OS_MBUF_PKTLEN(attr->om)); return 0; }
  gDs1RdSt = (err->status == BLE_HS_EDONE || err->status == BLE_HS_ATT_ERR(BLE_ATT_ERR_ATTR_NOT_LONG)) ? 2 : 3;
  return 0;
}
// Each pass of the link loop: Response texts ("[ds1] resp RDrespACK"), and whether alert notifications arrive: the first
// one is logged, and so is an alert that showed up by polling with no notification yet (once each per link). Polling
// stays on as the fallback either way.
// Also: the Setting1 read and its log line, and the "!ds1" writes. Returns true while a Setting1 read runs (the caller
// then skips its own reads).
static bool ds1Tick(Ds1Link& d, NimBLEClient* cl, NimBLERemoteService* svc, uint32_t tLink, bool polling) {
  std::vector<std::string> q; bool alertShown; std::string set1; uint32_t seq;
  { Guard gd; q.swap(gDs1RespQ); alertShown = !g.alerts.alerts.empty(); set1 = gDs1Set1; seq = gDs1Set1Seq; }
  for (const std::string& r : q) dlog("[ds1] resp %.40s", r8::cleanup(r).c_str());
  if (!d.notifyLogged && gDs1AlertNotifies) { d.notifyLogged = true; dlog("[ds1] alert notify (after %us, polling %d)", (unsigned)((millis() - tLink) / 1000), (int)polling); }
  if (!d.notifyLogged && !d.noneLogged && alertShown) { d.noneLogged = true; dlog("[ds1] alert read by polling, no alert notify yet (polling %d)", (int)polling); }
  if (seq != d.seq) { d.seq = seq; dlog("[ds1] setting1 notify %uB %s", (unsigned)set1.size(), ds1::settingsLine(set1).c_str()); }
  // "!ds1 lsm off" / "!ds1 automute off": the DS1's own setting numbers (ds1_protocol.h), then read Setting1 again.
  const int op = gDs1Op;
  if (op && !d.tReq) {
    gDs1Op = 0;
#if DS1_WRITES
    NimBLERemoteService* cs = cl->getService(NimBLEUUID(ds1::UUID_CMD_SERVICE));
    NimBLERemoteCharacteristic* cc = cs ? cs->getCharacteristic(NimBLEUUID(ds1::UUID_COMMAND)) : nullptr;
    const char* const* cmds = op == 1 ? ds1::LSM_OFF : ds1::AUTOMUTE_OFF;
    const int n = op == 1 ? 3 : 1;
    if (!cc) dlog("[ds1] no command characteristic");
    else for (int i = 0; i < n && cl->isConnected(); i++) {
      cc->writeValue((const uint8_t*)cmds[i], strlen(cmds[i]), false); dlog("[ds1] tx %s", cmds[i]);
      vTaskDelay(pdMS_TO_TICKS(150));
    }
    d.readAt = millis() - tLink + 800;
#else
    dlog("[ds1] write %d not sent (DS1_WRITES=0)", op);
#endif
  }
  // Setting1 read: start, then wait for the callback (4 s at most).
  NimBLERemoteCharacteristic* sc = svc ? svc->getCharacteristic(NimBLEUUID(ds1::UUID_SETTING1)) : nullptr;
  if (!d.tReq && d.readAt && millis() - tLink >= d.readAt && !paramHold()) {
    d.readAt = 0;
    if (sc && sc->canRead()) {
      { Guard gd; gDs1Rd.clear(); }
      gDs1RdSt = 1; gDs1RdGen++;
      const int rc = ble_gattc_read_long(cl->getConnId(), sc->getHandle(), 0, ds1ReadCb, (void*)(uintptr_t)gDs1RdGen);
      if (rc) { gDs1RdSt = 0; dlog("[ds1] setting1 read not started, rc %d", rc); }
      else d.tReq = millis() | 1;
    } else dlog("[ds1] setting1 not readable");
  }
  if (d.tReq) {
    const int st = gDs1RdSt;
    if (st == 2) { std::string v; { Guard gd; v = gDs1Rd; } d.tReq = 0; gDs1RdSt = 0;
      dlog("[ds1] setting1 %uB %s", (unsigned)v.size(), ds1::settingsLine(v).c_str()); }
    else if (st == 3) { d.tReq = 0; gDs1RdSt = 0; dlog("[ds1] setting1 read failed"); }
    else if (millis() - d.tReq > 4000) { d.tReq = 0; gDs1RdSt = 0; gDs1RdGen++; dlog("[ds1] setting1 read timed out (4 s)"); }
  }
  return d.tReq != 0;
}
#endif

// ------------------------------------------------------------------ Escort (REDLINE 360c, MAXcam 360c) session
#if DETECTOR_ESCORT
// Notifications land here from the NimBLE host task; the session loop (BLE task) takes the packets out under the lock.
static esc::Parser gEscPs[3];
static std::vector<esc::Packet> gEscIn;            // guarded by gLock
static volatile uint32_t gEscRxN[3] = {0, 0, 0};
static volatile uint32_t gEscJunkN = 0;            // notifications dropped as not F5 (Max 4, esc::feedNotify)
static void escRx(int k, const uint8_t* d, size_t n) {
  gEscRxN[k]++;
  if (gTrace) {                                     // raw notification bytes: "!trace on", USB only (never persisted)
    char h[100] = ""; size_t j = 0; for (size_t i = 0; i < n && j + 3 < sizeof h; i++) j += snprintf(h + j, sizeof h - j, "%02x", d[i]);
    h[j] = 0;                                       // an empty notification prints an empty line, never stack garbage
    Serial.printf("[esc] rx%d %s\n", k, h);
  }
  if (!esc::feedNotify(gEscPs[k], d, n, [](const esc::Packet& p) { Guard gd; if (gEscIn.size() < 32) gEscIn.push_back(p); }, (uint32_t)millis())) gEscJunkN++;
}
static void onEscRx0(NimBLERemoteCharacteristic*, uint8_t* d, size_t n, bool) { escRx(0, d, n); }
static void onEscRx1(NimBLERemoteCharacteristic*, uint8_t* d, size_t n, bool) { escRx(1, d, n); }
static void onEscRx2(NimBLERemoteCharacteristic*, uint8_t* d, size_t n, bool) { escRx(2, d, n); }

static bool escSend(NimBLERemoteCharacteristic* w, const std::vector<uint8_t>& f, bool quiet = false) {
  if (!w || f.empty()) return false;
  char h[64]; size_t j = 0; for (size_t i = 0; i < f.size() && j + 3 < sizeof h; i++) j += snprintf(h + j, sizeof h - j, "%02x", f[i]);
  gStage = 'C';
  bool ok = w->writeValue(f.data(), f.size(), !w->canWriteNoResponse());
  if (!quiet || !ok) dlog("[esc] tx %s %s", h, ok ? "" : "FAILED");
  return ok;
}

#if TEST_HOOKS
// "!escp <op> <char> [hex]" while an Escort is linked: op w = write with response, n = without, r = read; <char> = the
// characteristic's 4th to 8th hex digits ("dea", "df1"). For mapping the link on a real detector.
static char gEscProbe[96]; static volatile bool gEscProbeReq = false;
static void escProbe(NimBLERemoteService* svc) {
  char op = 0, cid[12] = "", hx[80] = "";
  if (sscanf(gEscProbe, "%c %11s %79s", &op, cid, hx) < 2) { dlog("[esc] probe: bad args"); return; }
  NimBLERemoteCharacteristic* ch = nullptr;
  std::vector<NimBLERemoteCharacteristic*>* all = svc->getCharacteristics(false);
  if (all) for (auto* c : *all) { std::string u = c->getUUID().toString(); if (u.size() > 8 && u.compare(5, strlen(cid), cid) == 0) ch = c; }
  if (!ch) { dlog("[esc] probe: no characteristic %s", cid); return; }
  if (op == 'r') { gStage = 'R'; std::string v = ch->readValue(); char h[90]; size_t j = 0;
    for (size_t i = 0; i < v.size() && j + 3 < sizeof h; i++) j += snprintf(h + j, sizeof h - j, "%02x", (uint8_t)v[i]);
    h[j] = 0; dlog("[esc] read %s %uB %s", cid, (unsigned)v.size(), h); return; }
  std::vector<uint8_t> b; for (const char* q = hx; q[0] && q[1]; q += 2) { unsigned x; if (sscanf(q, "%2x", &x) != 1) break; b.push_back((uint8_t)x); }
  gStage = 'W'; bool ok = ch->writeValue(b.data(), b.size(), op == 'w');
  dlog("[esc] probe %c %s %s: %s", op, cid, hx, ok ? "ok" : "FAILED");
}
#endif

// The detector's display colour and arrow mode, as the display's frame and arrow colours (Match detector).
static void escApplyLook(int col, int arrows) {
  static const uint8_t bg[4] = {1, 5, 2, 0};       // Amber, Red, Green, Blue -> r8::BG_PALETTE
  static const uint8_t ar[4] = {3, 0, 2, 1};       // -> r8::ARROW_PALETTE (Amber shown as Orange)
  Guard gd; r8::DetSettings& d = g.det;
  if (col >= 0 && col < 4) d.bgColor = bg[col];
  const uint8_t a = (col >= 0 && col < 4) ? ar[col] : 0;
  if (arrows == esc::ARROWS_BAND) {                // Band arrows: X green, K blue, Ka and laser red (owner's manual)
    for (auto& x : d.arrow) x = 0;
    d.arrow[r8::BG_X] = 2; d.arrow[r8::BG_K] = 1; d.arrow[r8::BG_KA] = 0; d.laserArrowF = 0;
  } else { for (auto& x : d.arrow) x = a; d.laserArrowF = a; }   // Single / Multiple: the display colour
  for (auto& x : d.rearArrow) x = 0xff;
  d.laserArrowR = 0xff;
  g.detSeq++;
}

// Runs while an Escort is linked (paired already: every characteristic needs an encrypted link). Returns when the link
// drops, the radar link is switched off or another detector is picked: true if the detector answered on this link.
static bool escSession(NimBLEClient* cl) {
  NimBLERemoteService* svc = cl->getService(NimBLEUUID(esc::UUID_SERVICE));
  const bool cobra = !svc;
  if (!svc) svc = cl->getService(NimBLEUUID(esc::UUID_COBRA_SERVICE));   // Cobra RAD 700i: same protocol, Cobra's service id
  NimBLERemoteCharacteristic* tx[2] = {svc ? svc->getCharacteristic(NimBLEUUID(esc::UUID_TX)) : nullptr,
                                       svc ? svc->getCharacteristic(NimBLEUUID(esc::UUID_TX2)) : nullptr};
  NimBLERemoteCharacteristic* rx[3] = {svc ? svc->getCharacteristic(NimBLEUUID(esc::UUID_RX)) : nullptr,
                                       svc ? svc->getCharacteristic(NimBLEUUID(esc::UUID_RX2)) : nullptr,
                                       svc ? svc->getCharacteristic(NimBLEUUID(esc::UUID_RX3)) : nullptr};
  if (cobra && svc && (!tx[0] || !rx[0])) {          // Cobra ids not the Escort's: its first write and first notify characteristic
    std::vector<NimBLERemoteCharacteristic*>* all = svc->getCharacteristics(true);
    if (all) for (auto* c : *all) {
      if (!tx[0] && (c->canWrite() || c->canWriteNoResponse())) tx[0] = c;
      if (!rx[0] && (c->canNotify() || c->canIndicate())) rx[0] = c;
    }
    if (tx[0] && rx[0]) dlog("[esc] Cobra: write %s, notify %s", tx[0]->getUUID().toString().c_str(), rx[0]->getUUID().toString().c_str());
  }
  dlog("[esc] svc=%d%s tx=%d/%d rx=%d/%d/%d", svc != nullptr, cobra ? " (Cobra)" : "", tx[0] != nullptr, tx[1] != nullptr, rx[0] != nullptr, rx[1] != nullptr, rx[2] != nullptr);
  if (!svc || !tx[0] || !rx[0]) { dlog("[esc] not the Escort layout we know"); return false; }
  // The account characteristics (Redline 360c, Max 360c MKII): Drive Smarter writes the account there before its login.
  gEscAcctLayout = !cobra && svc->getCharacteristic(NimBLEUUID(esc::UUID_CRED_ID)) != nullptr;
  { Guard gd; gEscIn.clear(); }
  for (int k = 0; k < 3; k++) { gEscPs[k].reset(); gEscRxN[k] = 0; }
  gEscJunkN = 0; uint32_t junkSeen = 0;
  gStage = 'N';
#if TEST_HOOKS
  // !esccred: Drive Smarter's account step before subscribing (escort_protocol.h UUID_CRED_ID / UUID_CRED_KEY), Escort only.
  int credMode = esc::CRED_NONE; bool credMiss = false;   // credMiss: "no answer to 94" logged
  { Preferences p; if (p.begin("r8relay", true)) { credMode = p.getUChar("esccred", esc::CRED_NONE); p.end(); } }
  if (cobra) credMode = esc::CRED_NONE;
  if (credMode != esc::CRED_NONE) {
    NimBLERemoteCharacteristic* cc[2] = {svc->getCharacteristic(NimBLEUUID(esc::UUID_CRED_ID)), svc->getCharacteristic(NimBLEUUID(esc::UUID_CRED_KEY))};
    int ok = 0, n = 0;
    for (const esc::CredWrite& w : esc::credWrites(credMode)) {
      n++; gStage = 'W';
      const bool r = cc[w.key] && cc[w.key]->writeValue(w.v.data(), w.v.size(), true);   // write request, like the app
      ok += r ? 1 : 0;
      if (!r) dlog("[esc] cred write %u (%uB to %s) FAILED%s", (unsigned)n, (unsigned)w.v.size(), w.key ? "df2" : "df1", cc[w.key] ? "" : ": no such characteristic");
      gBleBeat = millis();
    }
    dlog("[esc] cred %s: %d of %d writes ok", esc::credModeName(credMode), ok, n);
  } else dlog("[esc] cred %s", esc::credModeName(credMode));
#endif
  void (*cbs[3])(NimBLERemoteCharacteristic*, uint8_t*, size_t, bool) = {onEscRx0, onEscRx1, onEscRx2};
  int subs = 0; bool subbed[3] = {false, false, false};
  // Escort: the app's order, ...ded (0x0033), ...df0 (0x003A), ...deb (0x002D). Cobra: as before.
  static const int ESC_SUB_ORDER[3] = {1, 2, 0}, COBRA_SUB_ORDER[3] = {0, 1, 2};
  for (int i = 0; i < 3; i++) { const int k = (cobra ? COBRA_SUB_ORDER : ESC_SUB_ORDER)[i];
    if (rx[k] && (rx[k]->canNotify() || rx[k]->canIndicate())) { subbed[k] = rx[k]->subscribe(rx[k]->canNotify(), cbs[k]); subs += subbed[k] ? 1 : 0; } }
  dlog("[esc] subscribed %d", subs);
  if (!subs) return false;
  // Redline / MaxCam / Max 4 (Escort service) and the Cobra RAD 490i: Drive Smarter's login order, esc::LoginSeq (A3
  // first, 94 after the login). The app reads nothing between subscribing and A3, so neither do we. Cobra RAD 700i: 94
  // first as before (it answers that, bench tested). The RAD 490i is known by its name only (it sends maker 00).
  const bool seqMode = !cobra || esc::nameIsRad490(gDetName);
  if (!seqMode) { std::vector<NimBLERemoteCharacteristic*>* all = svc->getCharacteristics(false);   // what the readable ones hold (docs)
    if (all) for (auto* c : *all) if (c->canRead()) { gStage = 'R'; std::string v = c->readValue(); char h[70]; size_t j = 0;
      if (c->getUUID() == NimBLEUUID(esc::UUID_CRED_ID)) { dlog("[esc] %.8s read %uB (account id, not logged)", c->getUUID().toString().c_str(), (unsigned)v.size()); gBleBeat = millis(); continue; }
      for (size_t i = 0; i < v.size() && j + 3 < sizeof h; i++) j += snprintf(h + j, sizeof h - j, "%02x", (uint8_t)v[i]);
      h[j] = 0; dlog("[esc] %.8s read %uB %s", c->getUUID().toString().c_str(), (unsigned)v.size(), h); gBleBeat = millis(); } }

  esc::Login login(true);                           // Bluetooth LE key set (Cobra, 94 first)
  esc::LoginSeq seq(true);                          // Redline / MaxCam: the app's order
  esc::ReLogin relog;                               // Max 4: a new A1 every 7.5 s after the login (counted, not logged)
  bool loginQuiet = false;                          // this packet is a re-challenge after the first: no log lines
  bool legacy = !seqMode;                           // the detector's answers to 94 drive the login (Cobra; fallback otherwise)
  bool stallLogged = false;
  // Arrows or not: from the advertised name now, from the model reply (95) once it comes. Unknown: the frames decide.
  esc::Arrows arw = esc::arrowsForModel(gDetName);
  int txi = 0;                                      // which write characteristic gets answers (0 = ...dea, 1 = ...dec)
  bool loggedIn = false, verified = false, asked = false;   // asked: we sent our own login request
  const std::string model = esc::displayName(gDetName);
  strlcpy(gModelTxt, model.c_str(), sizeof gModelTxt);
  gEscActive = true; gEscMuteReq = -1; gCmdReq = false;
  { Guard gd; g.telMs = millis(); g.tel = r8::Telemetry(); g.det = r8::DetSettings(); g.detSeq++; }   // no Uniden settings or colors left over
  // Connected on screen (and in the picker) only at the detector's first answer, below: a link that never answers stays
  // CONNECTING instead of flipping between connected and connecting every 10 s.
  dg::C.detConnects++; dg::linkUpMs = millis();
  dlog("[esc] %s linked", model.c_str());
  detBondRemember(cl->getPeerAddress().toString());   // an Escort's bond is a detector's: never evicted as if it were a phone's
  if (gDetName.size()) detNameRemember(gSavedAddr.c_str(), model.c_str(), true);
  detNameFlush(true);
  { Preferences p; if (p.begin("r8relay", false)) { if (p.getString("name", "") != model.c_str()) p.putString("name", model.c_str()); p.end(); } }

  if (seqMode) {                                   // the app sends A3 about 0.8 s after its last subscribe
    for (int i = 0; i < 16 && cl->isConnected(); i++) { vTaskDelay(pdMS_TO_TICKS(50)); gBleBeat = millis(); }
    const std::vector<uint8_t> a3 = seq.start(esp_random(), esp_random(), millis()); asked = true;
    const bool ok = escSend(tx[0], a3, true);
    dlog("[esc] login A3 sent %s%s", esc::hexBytes(a3).c_str(), ok ? "" : " FAILED");
  } else escSend(tx[0], esc::build(esc::RQ_STATUS));   // Cobra: a client that isn't logged in gets the detector's login request back
  uint32_t tStart = millis(), tLast = millis(), tStatus = millis(), tAlertPkt = 0;
  int infoStep = 0; uint32_t tInfo = 0;
  bool gotAny = false, probed = false; int firstStep = 0;   // first-request retry (see "No answer at all" below)
  // What reaches the persistent logs on this link: the first reply of each kind, every setting change (old -> new),
  // mute and lock-out events, and one line per alert episode. Per-frame lines only with "!trace on", on USB.
  bool seenCmd[256] = {}; uint8_t setVal[64] = {}; bool setAny[64] = {}; uint32_t badSet = 0, badFrm = 0;   // invalid 8A frames, other frames (esc::frameValid)
  lk::Episode ep;
  esc::MuteTrack mt;                                // the detector's mute state (status 99 bit 2, 9E 01 echo, 80 01 button)
  mt.toggle = cobra || esc::muteToggles(-1, gDetName);   // Cobra: its mute button toggles (the model reply confirms it)
  gEscToggle = mt.toggle;
  gEscCobra = mt.toggle;                            // the same test: Cobra service, or the name RAD 700i (model info confirms it)
  int col = -1, arrows = -1;                        // display colour (setting 16) and arrow mode (1B) as read
  uint32_t tReadBack = 0;                           // Cobra write sent: ask for the settings (84 00) again 400 ms later
  uint32_t tBandBack = 0;                           // Cobra band write sent: ask for the band block (86) again 400 ms later
  esc::CobraBands bands; bool haveBands = false;    // Cobra band block as last read (8C), written back read-modify-write
  gEscSens = -1; gEscSensReq = -1; gEscSensN = 0; gEscLogin = false; gEscQuiet = -1; gEscQuietReq = -1;
  gEscAutoMute = -1; gEscColor = -1; gEscSetReq = -1; gEscBand0 = -1; gEscBand4 = -1; gEscBandReq = -1; gEscLockReq = -1;
  gEscGps = esc::gpsFitted(gDetName); gEscColorOk = esc::cobraHasColor(gDetName);   // RAD 490i: no GPS, no display color
  gBleBeat = millis(); gDetCl = cl; gDetPolling = false;
  while (cl->isConnected() && gLinkEnabled && (!gPickGo || pickKept())) {
    vTaskDelay(pdMS_TO_TICKS(50));
    gBleBeat = millis(); gStage = 'L';
    lkParamsTick(cl);
    std::vector<esc::Packet> in;
    { Guard gd; in.swap(gEscIn); }
    if (!in.empty()) {                              // the detector's first answer on this link
      if (!gotAny) {
#if TEST_HOOKS
        dlog("[esc] cred %s: answered %s after %u ms (first pkt %s)", esc::credModeName(credMode), seqMode ? "A3" : "94", (unsigned)(millis() - tStart), esc::hex(in[0]).c_str());
#endif
        setLink(true);
        if (gAddrMemo.save(gOwnSlot)) { Preferences p; if (p.begin("r8relay", false)) { p.putUChar("alt2", gAddrMemo.stored); p.end(); } }
      }
      gotAny = true; lkReady();
    }
#if TEST_HOOKS
    if (!gotAny && !credMiss && millis() - tStart > 10000) { credMiss = true; dlog("[esc] cred %s: no answer to %s in 10 s", esc::credModeName(credMode), seqMode ? "A3" : "94"); }
#endif
    lkRunTick();
    if (gEscJunkN != junkSeen) { if (!junkSeen) dlog("[esc] non-F5 notification dropped (Max 4 style)"); junkSeen = gEscJunkN; }
    if (const int k = relog.reportDue(millis())) dlog("[esc] login re-challenges on this link: %d so far, all answered", k);
    for (const esc::Packet& p : in) {
      tLast = millis();
      if (!esc::frameValid(p)) {                     // an alert or status frame of a length that can't be right (junk)
        if (!badFrm++) dlog("[esc] frame dropped, length not valid: %.28s", esc::hex(p).c_str());
        continue;
      }
      loginQuiet = false;
      if (seqMode) {                                // A1 -> A4, A2 -> A5 00 (esc::LoginSeq), each step logged with its bytes
        const bool loginPkt = p.cmd == esc::RS_LOGIN_REQUEST || p.cmd == esc::RS_LOGIN_ANSWER || p.cmd == esc::RS_LOGIN_STATUS;
        loginQuiet = loginPkt && !relog.logIt(seq.done(), p.cmd, millis());
        std::vector<std::vector<uint8_t>> out;
        if (seq.feed(p, millis(), out)) {
          const std::string hx = esc::hex(p);
          if (p.cmd == esc::RS_LOGIN_ANSWER) verified = seq.verified();
          if (!loginQuiet) {
            if (p.cmd == esc::RS_LOGIN_REQUEST) dlog("[esc] login A1 got %s%s", hx.c_str(), seq.done() ? " (after the login: more are only counted)" : "");
            else if (p.cmd == esc::RS_LOGIN_ANSWER) dlog("[esc] login A2 got %s (%s)", hx.c_str(), verified ? "checks out" : "does NOT check out");
            else dlog("[esc] login status got %s", hx.c_str());
          }
          for (const auto& f : out) {
            const bool ok = escSend(tx[txi], f, true);
            if (!loginQuiet || !ok) dlog("[esc] login %s sent %s%s", f.size() > 2 && f[2] == esc::RQ_LOGIN_STATUS ? "A5" : "A4", esc::hexBytes(f).c_str(), ok ? "" : " FAILED");
          }
        }
      }
      // Any reply means the detector talks to us. Our MAXcam 360c answered status, model, version and settings on the
      // bonded link with no login request; then ask it to prove the key once (A3), which checks our login code too.
      if (legacy && !loggedIn && p.cmd != esc::RS_LOGIN_REQUEST) { loggedIn = true; tInfo = millis(); }
      if (!asked && p.cmd != esc::RS_LOGIN_REQUEST) { asked = true; escSend(tx[txi], login.request(esp_random(), esp_random())); }
      { const std::string hx = esc::hex(p);
        const bool alertPkt = p.cmd == esc::RS_ALERTS_FR || p.cmd == esc::RS_ALERTS || (p.cmd == esc::RS_STATUS && p.data.size() > 2);
        if (!alertPkt && !seenCmd[p.cmd]) { seenCmd[p.cmd] = true; dlog("[esc] pkt %s", hx.c_str()); }   // first of each kind
        else if (gTrace) Serial.printf("[esc] pkt %s\n", hx.c_str()); }
      r8::AlertSnapshot snap;
      const bool table = esc::alertsFrom(p, snap);
      const bool lk0 = mt.locked;
      const bool muteChg = mt.feed(p, table ? (int)snap.alerts.size() : -1, millis());
      // Cobra: 84 / 86 ack a lock-out / unlock (not proof, the band byte is). 80 a press of the detector's
      // button (Cobra: logged with how it was taken), 9E the echo of our mute (or another app's). Every one goes to the log.
      if (p.cmd == esc::RS_LOCK || p.cmd == esc::RS_UNLOCK || p.cmd == esc::RS_MUTE_BUTTON || p.cmd == esc::RQ_MUTE) {
        char h[24] = ""; size_t j = 0; for (size_t i = 0; i < p.data.size() && j + 3 < sizeof h; i++) j += snprintf(h + j, sizeof h - j, "%02x", p.data[i]);
        if (p.cmd == esc::RS_LOCK || p.cmd == esc::RS_UNLOCK) dlog("[esc] lockout event %02x %s", p.cmd, h);
        else if (p.cmd == esc::RS_MUTE_BUTTON && mt.toggle && mt.press) dlog("[esc] mute event %02x %s (button: %s)", p.cmd, h, esc::pressName(mt.press));
        else dlog("[esc] mute event %02x %s (%s)", p.cmd, h, p.cmd == esc::RQ_MUTE ? "echo" : "button");
      }
      if (mt.locked != lk0) dlog("[esc] %s (pkt %s)", mt.locked ? "locked out (shows LOCKED)" : "lock-out cleared", esc::hex(p).c_str());
      if (muteChg) {
        dlog("[esc] %s (pkt %s)", mt.muted ? "muted" : "not muted", esc::hex(p).c_str());
        if (!table) { Guard gd; for (auto& a : g.alerts.alerts) { a.muted = mt.muted; a.muteVal = mt.muted ? 2 : 1; } }
      }
      if (table) {
        tAlertPkt = millis();
        for (auto& a : snap.alerts) { a.muted = mt.muted; a.muteVal = mt.muted ? 2 : 1; }
        esc::applyArrows(snap, arw);                // MAX 4, Passport, Cobra...: no arrow, whatever the bits say
        if (!snap.ok) dlog("[esc] alert with a band code we don't know: %s", esc::hex(p).c_str());
        dg::raw('A', esc::hex(p), gTrace);         // the drive log gets alert episodes instead (below)
        { const int e = ep.feed((int)snap.alerts.size(), millis());
          if (e == 1) {
            const int pi = r8::primaryAlert(snap); const r8::Alert& a = snap.alerts[pi >= 0 ? pi : 0];
            char f[20] = "", r[16] = "";
            if (a.hasFreq) snprintf(f, sizeof f, " %.3f GHz", a.freqGhz);
            if (a.laserRate > 0) snprintf(r, sizeof r, " %d pps", a.laserRate);
            dlog("[alert] start %s%s%s str %d%s (%u)", a.band.c_str(), f, r, a.strength, mt.muted ? " muted" : "", (unsigned)snap.alerts.size());
          } else if (e == 2) dlog("[alert] end after %us, up to %d at once", (unsigned)((millis() - ep.t0) / 1000), ep.maxN); }
        { static r8::LaserLog ll; const int pps = ll.feed(snap); if (pps) dlog("[laser] pps=%d", pps); }   // drive log: guns by pulse rate
        Guard gd; g.alerts = snap; g.telMs = millis(); g.pktOk++;
        continue;
      }
      switch (p.cmd) {
        case esc::RS_LOGIN_REQUEST: {               // the detector wants proof we know its key
          if (seqMode) break;                       // answered above
          std::vector<uint8_t> a = login.answer(p);
          escSend(tx[txi], a);
          if (!asked) { asked = true; escSend(tx[txi], login.request(esp_random(), esp_random())); }   // and we ask it to prove the same
          loggedIn = true; tInfo = millis();
          break; }
        case esc::RS_LOGIN_ANSWER: if (seqMode) break; verified = login.verify(p); dlog("[esc] detector login answer %s", verified ? "checks out" : "does NOT check out"); break;
        // 00 after our answer: the detector then starts asking for speed data and accepts setting writes (seen), so 00 = OK
        case esc::RS_LOGIN_STATUS: gEscLogin = !p.data.empty() && p.data[0] == 0; if (!loginQuiet) dlog("[esc] login status %d", p.data.empty() ? -1 : p.data[0]); if (!seqMode) loggedIn = true; break;
        case esc::RS_GPS_EQUIPPED:                  // 97 -> 81 01 GPS fitted, 81 00 none (RAD 490i): no lock-out without GPS
          if (p.data.size() == 1) { gEscGps = esc::gpsFitted(gDetName, p.data[0]); dlog("[esc] gps fitted %d", (int)gEscGps); }
          break;
        case esc::RS_VERSION: dlog("[esc] version \"%s\"", esc::versionText(p).c_str()); break;   // Max 4: no closing 00
        case esc::RS_SETTING_INFO:
          if (p.data.size() >= 2 && p.data[0] == 0x01) { uint8_t n = 0; for (size_t i = 1; i < p.data.size() && n < sizeof gEscSensList; i++) gEscSensList[n++] = p.data[i]; gEscSensN = n; }
          break;
        case esc::RS_MODEL_INFO: { int mk = -1; std::string m = esc::modelName(p, &mk);
          const esc::Arrows ma = esc::arrowsForModel(m);
          if (ma != esc::HAS_ARROWS_UNKNOWN) arw = ma;
          dlog("[esc] model info maker %d \"%s\" arrows %s", mk, m.c_str(), arw == esc::HAS_ARROWS_YES ? "yes" : arw == esc::HAS_ARROWS_NO ? "no" : "unknown");
          if (!mt.toggle && esc::muteToggles(mk, m)) { mt.toggle = true; gEscToggle = true; gEscCobra = true; dlog("[esc] mute button toggles (Cobra)"); }
          gEscGps = esc::gpsFitted(m, gEscGps); if (!esc::cobraHasColor(m)) gEscColorOk = false;   // RAD 490i by its model reply too
          if (arw == esc::HAS_ARROWS_NO) { Guard gd; esc::applyArrows(g.alerts, arw); }
          break; }
        case esc::RS_SETTINGS: {
          if (!esc::settingsValid(p)) {               // garbage (esc::settingsValid): nothing of it reaches the screen
            if (!badSet++) dlog("[esc] settings frame dropped, not valid: %.28s", esc::hex(p).c_str());
            break;
          }
          int c0 = col, a0 = arrows;
          // First sight on this link: packed into "[esc] settings 01=10 16=0 ..." lines. A change: one line, old -> new.
          static const char kHd[] = "[esc] settings";
          char first[72]; size_t fl = (size_t)snprintf(first, sizeof first, "%s", kHd);
          esc::eachSetting(p, [&](uint8_t s, uint8_t v) {
            if (s < 64 && (!setAny[s] || setVal[s] != v)) {
              if (!setAny[s]) {
                if (fl + 8 >= sizeof first) { dlog("%s", first); fl = (size_t)snprintf(first, sizeof first, "%s", kHd); }
                fl += (size_t)snprintf(first + fl, sizeof first - fl, " %02x=%d", s, v);
              } else dlog("[esc] setting %02x: %d -> %d", s, setVal[s], v);
              setAny[s] = true; setVal[s] = v;
              if (s == esc::ST_COBRA_QUIET_DRIVE && gEscCobra) { if (v <= 1) dlog("[esc] quiet drive %s", v ? "on" : "off"); else dlog("[esc] quiet drive ? (%d)", v); } }
            if (gEscCobra) {                            // the Cobra settings page shows these as read
              if (s == esc::ST_COBRA_QUIET_DRIVE) gEscQuiet = v <= 1 ? v : -1;
              else if (s == esc::ST_COBRA_AUTO_MUTE) gEscAutoMute = v <= 1 ? v : -1;
              else if (s == esc::ST_COBRA_COLOR) gEscColor = esc::cobraColorName(v) ? v : -1;
            }
            if (s == 0x01) gEscSens = v; else if (s == 0x16) col = v; else if (s == 0x1B) arrows = v; });
          if (fl > sizeof kHd - 1) dlog("%s", first);
          if (col != c0 || arrows != a0) escApplyLook(col, arrows);
          break; }
        case esc::RS_BANDS: {                       // Cobra band block (F5 06 8C b0 b1 b2 b3 b4)
          esc::CobraBands nb;
          if (!gEscCobra || !esc::cobraBandsFrom(p, nb)) break;
          if (!haveBands || memcmp(nb.b, bands.b, 5))
            dlog("[esc] cobra bands %02x %02x %02x %02x %02x: laser %s, K %s, Ka SW %s, MultaRadar %s", nb.b[0], nb.b[1], nb.b[2], nb.b[3], nb.b[4],
                 esc::cobraBandOn(nb, esc::CB_LASER) ? "on" : "off", esc::cobraBandOn(nb, esc::CB_K) ? "on" : "off",
                 esc::cobraBandOn(nb, esc::CB_KA_SW) ? "on" : "off", esc::cobraBandOn(nb, esc::CB_MULTI) == 1 ? "on" : esc::cobraBandOn(nb, esc::CB_MULTI) == 0 ? "off" : "?");
          bands = nb; haveBands = true; gEscBand0 = nb.b[0]; gEscBand4 = nb.b[4];
          break; }
        default: break;
      }
      { Guard gd; g.telMs = millis(); }
    }
    // Redline / MaxCam: 3 s after A5 00 the first 94, then the info requests (A5 is not sent again).
    if (seqMode && seq.statusDue(millis())) {
      dlog("[esc] login done (A2 %s, status %d, A1 x%d): status request", seq.verified() ? "checks out" : seq.gotA2() ? "does NOT check out" : "none", seq.status(), seq.a1Count());
      escSend(tx[0], esc::build(esc::RQ_STATUS));
      if (!loggedIn) { loggedIn = true; tInfo = millis(); }
    }
    if (seqMode && gotAny && !seq.a5Sent() && !stallLogged && seq.sinceA3(millis()) > 5000) {
      stallLogged = true; dlog("[esc] login stalled: A1 x%d, no A2 in 5 s after A3", seq.a1Count());
    }
    // Redline / MaxCam / Max 4 with no answer at all to A3: 2.4 s, the same A3 again (the Max 4 answered the app's resend,
    // not its first A3); 5 s, 94 the old way (a MaxCam answers that); 9 s, drop the link.
    if (!gotAny && seqMode) {
      const uint32_t q = millis() - tStart;
      { const std::vector<uint8_t> a3 = seq.resendDue(millis());
        if (!a3.empty()) { const bool ok = escSend(tx[0], a3, true); dlog("[esc] login A3 resent %s%s", esc::hexBytes(a3).c_str(), ok ? "" : " FAILED"); } }
      if (firstStep == 0 && q > 5000) {
        firstStep = 1; legacy = true;
        dlog("[esc] login: no answer to A3 in 5 s, sending 94");
        escSend(tx[0], esc::build(esc::RQ_STATUS));
      } else if (q > 9000 && !probed) {
        dlog("[esc] no answer to A3 or 94 in 9s: dropping, pairing anew next try"); gCloseWhy = "no answer to the login in 9 s";
        break;
      }
    } else if (!gotAny) {
      // Cobra: no answer at all to the first request (bench: a Redline paired and subscribed, then never answered 94 on either
      // write characteristic, and refused the display after it restarted). 3 s: subscribe again and resend once. 6 s:
      // try the second write characteristic. 9 s: drop the link, so the next try pairs anew (its 20 s line then says
      // "linked, no answer"). A !escp probe on this link keeps it up as before (TEST_HOOKS).
      const uint32_t q = millis() - tStart;
      if (firstStep == 0 && q > 3000) {
        firstStep = 1; gStage = 'N';
        int re = 0;
        for (int k = 0; k < 3; k++) if (subbed[k]) { rx[k]->unsubscribe(); re += rx[k]->subscribe(rx[k]->canNotify(), cbs[k]) ? 1 : 0; }
        dlog("[esc] no answer in 3s: subscribed again (%d of %d), resending", re, subs);
        escSend(tx[0], esc::build(esc::RQ_STATUS));
        gBleBeat = millis();
      } else if (firstStep == 1 && q > 6000 && tx[1]) {
        firstStep = 2; txi = 1; dlog("[esc] no answer on ...dea, trying ...dec");
        escSend(tx[1], esc::build(esc::RQ_STATUS));
      } else if (q > 9000 && !probed) {
        dlog("[esc] no answer to the first request in 9s: dropping, pairing anew next try"); gCloseWhy = "no answer in 9 s";
        break;
      }
    }
    // After the login: model, version, GPS fitted, settings (read-only requests, one every 300 ms).
    if (loggedIn && infoStep < 7 && millis() - tInfo > 300) {
      tInfo = millis();
      static const uint8_t zero = 0;
      switch (infoStep++) {
        // A5 (login state) first: our MAXcam answers it with its own login request about 4.5 s later (seen twice); without
        // that login it ignores setting writes. It never asked on its own within 3 min.
        case 0: if (!seqMode) escSend(tx[txi], esc::build(0xA5));           // Redline / MaxCam: A5 00 went out in the login,
                else if (!seq.a5Sent()) escSend(tx[txi], esc::LoginSeq::buildLoginStatus());   // unless A3 got no answer (94 fallback)
                break;
        case 1: escSend(tx[txi], esc::build(esc::RQ_MODEL_INFO)); break;
        case 2: escSend(tx[txi], esc::build(esc::RQ_VERSION)); break;
        case 3: escSend(tx[txi], esc::build(esc::RQ_GPS_EQUIPPED)); break;
        case 4: escSend(tx[txi], esc::build(esc::RQ_SETTINGS, &zero, 1)); break;
        case 5: { const uint8_t one = 0x01; escSend(tx[txi], esc::build(esc::RQ_SETTING_INFO, &one, 1)); break; }   // sensitivity values
        case 6: if (gEscCobra) escSend(tx[txi], esc::build(esc::RQ_BANDS)); break;   // Cobra band block: F5 01 86 -> 8C
      }
    }
    // Status once a second while no alert table has arrived for 2 s (keeps the screen fresh, and status replies carry
    // the alert table too).
    if (loggedIn && infoStep >= 6 && millis() - tStatus > 1000 && millis() - tAlertPkt > 2000) { tStatus = millis(); escSend(tx[txi], esc::build(esc::RQ_STATUS), true); }
    if (gEscSensReq >= 0) {                          // verified on our MAXcam: 83 01 vv, read back in the 8A reply
      const int sv = gEscSensReq; const uint8_t d[2] = {0x01, (uint8_t)sv}; gEscSensReq = -1;
      // Cobra: F5 03 83 01 <val> (verified, Drive Smarter 2026-12-13), only its own values. The screen keeps the mode the
      // detector reports: the settings are asked for again 400 ms later (tReadBack), gEscSens is never set here.
      if (gEscCobra) {
        if (!esc::cobraSensName(sv)) dlog("[esc] cobra set 01 = %d not sent: not a Cobra mode", sv);
        else if (!loggedIn) dlog("[esc] cobra set 01 = %d not sent: the detector hasn't answered yet", sv);
        else { dlog("[esc] cobra set 01 = %d", sv); escSend(tx[txi], esc::buildSettingSet(esc::ST_SENSITIVITY, (uint8_t)sv)); tReadBack = millis() | 1; }
      }
      else if (gEscLogin) escSend(tx[txi], esc::build(esc::RQ_SETTING_SET, d, 2));
      else dlog("[esc] sensitivity not sent: the detector hasn't asked for our login yet (it ignores writes before)");
    }
    // Cobra settings page and USB: F5 03 83 <n> <v>, verified from Drive Smarter 2026-12-13 16:43 (07 auto mute, 16
    // display color, 29 Quiet Drive). Only verified settings and values go out. Read back like the mode.
    if (gEscQuietReq >= 0) { if (gEscQuietReq == 0 || gEscQuietReq == 1) gEscSetReq = (esc::ST_COBRA_QUIET_DRIVE << 8) | gEscQuietReq; gEscQuietReq = -1; }
    if (gEscSetReq >= 0) {
      const int sn = (gEscSetReq >> 8) & 0xFF, sv = gEscSetReq & 0xFF; gEscSetReq = -1;
      if (!gEscCobra) dlog("[esc] setting %02x not sent: not a Cobra", sn);
      else if (!esc::cobraSettingOk(sn, sv, gEscColorOk)) dlog("[esc] cobra set %02x = %d not sent: not a verified value", sn, sv);
      else if (!loggedIn) dlog("[esc] cobra set %02x = %d not sent: the detector hasn't answered yet", sn, sv);
      else { dlog("[esc] cobra set %02x = %d", sn, sv); escSend(tx[txi], esc::buildSettingSet((uint8_t)sn, (uint8_t)sv)); tReadBack = millis() | 1; }
    }
    // Cobra bands (laser, Ka, Ka Super Wide, MultaRadar): the whole block, F5 06 85 b0 b1 b2 b3 b4, from the one last
    // read with only the asked bit (or b4) changed. Verified from Drive Smarter 16:43 and the Cobra's menu 17:03. Read
    // back with F5 01 86 400 ms later: the page shows the 8C reply, never the write.
    if (gEscBandReq >= 0) {
      const esc::CobraBand f = (esc::CobraBand)(gEscBandReq >> 1); const bool on = gEscBandReq & 1; gEscBandReq = -1;
      if (!gEscCobra) dlog("[esc] %s not sent: not a Cobra", esc::cobraBandName(f));
      else if (!haveBands) dlog("[esc] cobra %s not sent: bands not read yet", esc::cobraBandName(f));
      else {
        const esc::CobraBands nb = esc::cobraBandsWith(bands, f, on);
        dlog("[esc] cobra %s %s: bands %02x .. %02x -> %02x .. %02x", esc::cobraBandName(f), on ? "on" : "off", bands.b[0], bands.b[4], nb.b[0], nb.b[4]);
        escSend(tx[txi], esc::buildBandsSet(nb)); tBandBack = millis() | 1;
      }
    }
    if (tBandBack && millis() - tBandBack > 400) { tBandBack = 0; escSend(tx[txi], esc::build(esc::RQ_BANDS), true); }
    if (tReadBack && millis() - tReadBack > 400) {   // the 8A reply sets what the screen shows (gEscSens)
      tReadBack = 0; const uint8_t z = 0; escSend(tx[txi], esc::build(esc::RQ_SETTINGS, &z, 1), true);
    }
    // Cobra lock-out from the display (LOCK OUT / UNLOCK): F5 01 80 / F5 01 81, verified from Drive Smarter 2026-12-13
    // 16:56. Stored by GPS position and applied on the next encounter (needs a GPS fix on the detector; we don't block
    // without one). The 84 6F / 86 6F acks are logged as lockout events; LOCKED shows only from the band byte.
    if (gEscLockReq >= 0) {
      const bool on = gEscLockReq == 1; gEscLockReq = -1;
      if (gEscGps == 0) dlog("[esc] %s not sent: no GPS on this detector", on ? "lock out" : "unlock");
      else if (!loggedIn) dlog("[esc] %s not sent: the detector hasn't answered yet", on ? "lock out" : "unlock");
      else {
        dlog("[esc] %s (alert now %s)", on ? "lock out f50180, applies next encounter" : "unlock f50181", mt.locked ? "locked" : "not locked");
        escSend(tx[txi], esc::build(on ? esc::RQ_LOCK : esc::RQ_UNLOCK));
      }
    }
    // Mute: F5 02 9E 01, verified on the Cobra RAD 700i and MaxCam 360c (echoed back, then status 99 bit 2). 9E 01 sets
    // muted (a second one does not unmute a Cobra). Cobra unmute: F5 02 9E 00 (verified, Drive Smarter 16:49),
    // echoed in about 100 ms. Redline / MaxCam: no unmute is ever sent.
    if (gEscMuteReq >= 0) {
      const bool on = gEscMuteReq == 1; gEscMuteReq = -1;
      if (on) {
        if (mt.toggle) dlog("[esc] cobra mute tx 9E 01 (now %s)", mt.muted ? "muted" : "not muted");
        escSend(tx[txi], esc::buildMute());
      } else if (mt.toggle) {
        dlog("[esc] cobra unmute tx 9E 00 (now %s)", mt.muted ? "muted" : "not muted");
        escSend(tx[txi], esc::buildUnmute());
      } else dlog("[esc] unmute not sent (an Escort has no unmute command)");
    }
#if TEST_HOOKS
    if (gEscProbeReq) { gEscProbeReq = false; probed = true; escProbe(svc); tLast = millis(); }
#endif
    gCmdReq = false; gSetReq = false;                     // Uniden-style commands do not apply
    if (gScanReq) {                                       // USB !scan: one 6 s scan that only lists what it sees (it never picks)
      gScanReq = false; Serial.println("[ble] scan while linked"); gStage = 'P';
      NimBLEScan* sc = NimBLEDevice::getScan(); gPickScan = true; linkedScan(sc, 6); gPickScan = false;
      gBleBeat = millis(); tLast = millis(); }
    if (gPickOpen) { static uint32_t tPick = 0;
      if (millis() - tPick > 6000) { tPick = millis(); gStage = 'P'; linkedScan(NimBLEDevice::getScan(), 2); gBleBeat = millis(); } }
    if (millis() - tLast > (TEST_HOOKS ? 90000u : 15000u) && millis() - tStart > 15000) { dlog("[esc] silent for %u s (login %d), dropping the link", (unsigned)((millis() - tLast) / 1000), (int)loggedIn); gCloseWhy = "detector silent 15 s"; break; }
  }
  if (ep.on) dlog("[alert] end after %us (link down)", (unsigned)((millis() - ep.t0) / 1000));
  gEscActive = false; gEscToggle = false; gEscCobra = false; gEscSens = -1; gEscSensN = 0; gEscLogin = false; gEscQuiet = -1;
  gEscAutoMute = -1; gEscColor = -1; gEscBand0 = -1; gEscBand4 = -1; gEscGps = -1; gEscColorOk = true;
  if (gEscJunkN) dlog("[esc] non-F5 notifications dropped on this link: %u", (unsigned)gEscJunkN);
  if (badSet > 1) dlog("[esc] invalid settings frames dropped on this link: %u", (unsigned)badSet);
  if (badFrm > 1) dlog("[esc] invalid frames dropped on this link: %u", (unsigned)badFrm);
  if (relog.n > 1) dlog("[esc] login re-challenges on this link: %d, all answered", relog.n);
  { Guard gd; g.tel = r8::Telemetry(); }
  gDetCl = nullptr;
  setLink(false);
  { uint32_t sec = (millis() - dg::linkUpMs) / 1000; dg::C.lastLinkSec = sec; if (sec > dg::C.longestLinkSec) dg::C.longestLinkSec = sec;
    if (gLinkEnabled && !gPickGo) { dg::C.detDrops++; lkDropped(); dlog("[esc] link was up %us (login %d, verified %d), then dropped", (unsigned)sec, (int)loggedIn, (int)verified); } }
  return gotAny;
}
#endif  // DETECTOR_ESCORT

// Uniden / DS1 polling read without the 5 s bound that ends the link: our own read, a second wait for a reply that is
// late (lk::pollNext), then the link is ended with a reason in the log. PR_OK: out holds the value. PR_FAIL: the read
// failed or was refused (empty, as readValue gave). PR_GONE: the link went. PR_NOREPLY: no reply in 2 waits. PR_ABORT:
// the menu switched the link off or another detector was picked (lk::pollStop): the caller ends the link.
enum { PR_OK, PR_FAIL, PR_GONE, PR_NOREPLY, PR_ABORT };
static volatile int gPrSt = 0;                     // 0 idle, 1 waiting, 2 done, 3 failed
static volatile uint32_t gPrGen = 0;               // a callback from an older read is ignored
static std::string gPrBuf;                         // (Guard)
static int pollReadCb(uint16_t, const struct ble_gatt_error* err, struct ble_gatt_attr* attr, void* arg) {
  if ((uint32_t)(uintptr_t)arg != gPrGen || gPrSt != 1) return 0;
  if (err->status == 0 && attr) {
    // The whole fragment (up to MTU - 1 bytes): read_long moves its offset by all of it, so a cut lost the rest
    // silently (review L3). 512 bytes at most in all, the longest value ATT allows.
    const uint16_t l = OS_MBUF_PKTLEN(attr->om);
    Guard gd;
    const size_t o = gPrBuf.size(), k = lk::fragTake(o, l, 512);
    if (k) { gPrBuf.resize(o + k); if (os_mbuf_copydata(attr->om, 0, k, &gPrBuf[o]) != 0) gPrBuf.resize(o); }
    return 0;
  }
  gPrSt = (err->status == BLE_HS_EDONE || err->status == BLE_HS_ATT_ERR(BLE_ATT_ERR_ATTR_NOT_LONG)) ? 2 : 3;
  return 0;
}
static int pollRead(NimBLEClient* cl, NimBLERemoteCharacteristic* ch, char step, std::string& out) {
  out.clear();
  { Guard gd; gPrBuf.clear(); }
  gPrGen++; gPrSt = 1;
  gStage = step;
  if (ble_gattc_read_long(cl->getConnId(), ch->getHandle(), 0, pollReadCb, (void*)(uintptr_t)gPrGen)) { gPrSt = 0; return cl->isConnected() ? PR_FAIL : PR_GONE; }
  const uint32_t t0 = millis(); bool again = false;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(10)); gBleBeat = millis();
    const int st = gPrSt;
    if (st == 2) { { Guard gd; out = gPrBuf; } gPrSt = 0; return PR_OK; }
    if (st == 3) { gPrSt = 0; return cl->isConnected() ? PR_FAIL : PR_GONE; }
    if (!cl->isConnected()) { gPrSt = 0; gPrGen++; return PR_GONE; }
    { bool same = false; if (gPickGo) { Guard gd; same = lk::pickKeepsLink(gConnTo, gPickAddr); }
      if (lk::pollStop(gLinkEnabled, gPickGo, same)) { gPrSt = 0; gPrGen++; return PR_ABORT; } }
    switch (lk::pollNext(millis() - t0, again)) {
      case lk::POLL_WAIT: break;
      case lk::POLL_AGAIN: again = true; dlog("[poll] step %c: no reply in %us, waiting once more", step, (unsigned)(lk::POLL_REPLY_MS / 1000)); break;
      default: gPrSt = 0; gPrGen++; dlog("[poll] step %c: no reply in %us: ending the link", step, (unsigned)(2 * lk::POLL_REPLY_MS / 1000)); return PR_NOREPLY;
    }
  }
}

static void bleTask(void*) {
  static ScanCb scanCb;
  static ClientCb clientCb;
  if (!gLkStats.valid()) gLkStats.clear();
  gLkStats.boots++;
  gRun.start(lk::ST_BOOT, 0);                       // boot->connected counts from the reset
  NimBLEDevice::init("r8-cyd");
  esp_register_shutdown_handler(bleShutdownHandler);   // every esp_restart() closes our links first (bleShutdown)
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
    if (rc == 0) { memcpy(gOwnRnd, rnd, 6); memcpy(gOwnPrim, rnd, 6); gOwnRndSet = true; }
    if (rc == 0) NimBLEDevice::setOwnAddrType(BLE_OWN_ADDR_RANDOM);
    dlog("[ble] own address %02x:%02x:%02x:%02x:%02x:%02x (random static): %s", rnd[5], rnd[4], rnd[3], rnd[2], rnd[1], rnd[0], rc == 0 ? "ok" : "FAILED"); }
  { Preferences p;                                // first boot with a new address: old bonds can't work, drop them once
    const uint8_t want = DETECTOR_ADDR_DS1 ? 1 : 2;
    if (p.begin("r8relay", false)) {
      if (addrRc == 0 && p.getUChar("addrv", 0) != want) { int n = NimBLEDevice::getNumBonds(); NimBLEDevice::deleteAllBonds(); p.putUChar("addrv", want);
        p.remove("dets"); dlog("[ble] new address: removed %d old pairings (detectors and phones pair again once)", n); }
      p.end(); } }
  { Preferences p; if (p.begin("r8relay", true)) { gAddrMemo.stored = p.getUChar("alt2", 0); p.end(); } }
  { Preferences p; if (p.begin("r8relay", true)) { gEscLayout.load(p.getString("escl", "").c_str()); p.end(); } }
#endif
  NimBLEDevice::setPower(ESP_PWR_LVL_P9);
  NimBLEDevice::setSecurityAuth(true, false, true);          // bonding, no MITM, secure connections
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT); // "just works" pairing
  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setAdvertisedDeviceCallbacks(&scanCb, false);
  scan->setActiveScan(true);
  scan->setInterval(lk::SCAN_INTERVAL_MS);
  scan->setWindow(lk::SCAN_WINDOW_MS);
#if RELAY
  relayInit();
#endif

  for (;;) {
    gBleBeat = millis(); gStage = 'k';               // the down watchdog (relayPoll, lk::downStuck)
    setLink(false);
    delete gFoundAddr;
    gFoundAddr = nullptr;
    gConnPendH = -1; { Guard gd; gConnTo[0] = 0; }
    lkRunTick();
    lkAdvTick();
    if (!gLinkEnabled) {                                                // link switched off in the menu
      gRun.active = false;                         // no run while off: nothing to time
#if RELAY
      if (gAdv || gPhone > 0) relayStop();
#endif
      gBleStopped = true;          // nothing of ours is touching the BLE stack now: safe for NimBLEDevice::deinit()
      gTrySince = 0;
      vTaskDelay(pdMS_TO_TICKS(300)); continue;
    }
    gBleStopped = false;           // about to scan, connect or pair: deinit must wait for us to park again first
#if TEST_HOOKS
    if (gTestStallDown) { gTestStallDown = false; dlog("[ble] test stall 75 s, no link"); vTaskDelay(pdMS_TO_TICKS(75000)); }
#endif
#if RELAY
    // (advertising restarts when the detector links again)
#endif

    ensureOwnAddr();
    detNameFlush();
    if (!gTrySince) gTrySince = millis() | 1;
    static bool useDirect = true;
    static uint32_t waitLogMs = 0, waitSince = 0, connLogMs = 0;
    if (gPickGo) {                                   // picker: switch detector, no restart
      takePick(false);
      useDirect = true; waitLogMs = waitSince = connLogMs = 0;
    }
    if (gPickOpen && gPickState != 1) {             // fill the picker list (only: gPickScan)
      gPickScan = true; pickerScan(scan, 2); gPickScan = false; }
    bool direct = false;
#if RELAY
    if (useDirect && !gSavedAddr.empty()) {          // known detector: connect straight away, no scan
      delete gFoundAddr;                             // the picker scan above may have set it
      gFoundAddr = new NimBLEAddress(gSavedAddr, gSavedType);
      direct = true;
      // Once per run of failed tries (then at most once a minute), not every try: it once filled the log every 150 ms.
      if (!connLogMs || millis() - connLogMs >= 60000) { connLogMs = millis() | 1; dlog("[ble] connecting to saved detector %s", gSavedAddr.c_str()); }
    }
#endif
    if (!direct) {
      Serial.println("[ble] scanning...");
      boundedScan(scan, 6);             // up to 6 s, or until the callback stops it
      scan->clearResults();
    }
    if (!gFoundAddr) {
      if (!direct && !gSavedAddr.empty() && escName(gDetName)) gAltN.scanMissed();   // a scan that didn't see it (lk::AltCount)
      // A saved detector that isn't answering (busy with a phone, switched off, out of range): keep retrying it,
      // never adopt another detector. "!det <addr>" picks a different one.
      if (!gSavedAddr.empty() && (!waitLogMs || millis() - waitLogMs >= 60000)) {
        if (!waitSince) waitSince = millis();
        waitLogMs = millis();
        dlog("[ble] waiting for saved detector %s (%us)", gSavedAddr.c_str(), (unsigned)((millis() - waitSince) / 1000));
      }
      gLinkPhase = downPhase(lt::SEARCH);
      { const uint32_t w = lk::retryWaitMs(millis() - gTrySince), t0 = millis();
        while (millis() - t0 < w && !gPickGo && gLinkEnabled) { vTaskDelay(pdMS_TO_TICKS(50)); gBleBeat = millis(); } }
      { static bool flip = false; flip = !flip; useDirect = !(gAutoSw && gKDn >= 2) || flip; }   // several known: alternate direct tries with scans
      continue;
    }
    if (!gLinkEnabled) continue;

    if (gAutoSw && !direct && !gPickOpen && !gPickGo) {       // found a different detector linked before: become that detector
      int ki = kdFind(gFoundAddr->toString());
      if (ki >= 0 && strcasecmp(gSavedAddr.c_str(), gFoundAddr->toString().c_str()) != 0) kdAdopt(ki, gFoundAddr->getType());
    }
#if DETECTOR_ESCORT
    // Escort with the account layout (lk::LayoutCache): never connected or paired, so the phone keeps its bond and link.
    if (escName(gDetName) && gFoundAddr && escPlanNow(gFoundAddr->toString().c_str()) == lk::PLAN_SKIP) {
      const std::string m = esc::displayName(gDetName);
      dlog("[esc] %s needs the Escort app login: not connecting", m.c_str());
      dlog("[esc] not paired, so the phone keeps its pairing. Next check in %u min", (unsigned)(lk::NeedApp::RETRY_MS / 60000));
      gNeedApp.on = true; gTrySince = 0;
      needAppWait();
      gNeedApp.clear();
      continue;
    }
    // Escort: our MAXcam 360c never finished encryption with keys from an earlier pairing (each reconnect hung 35 s), but a
    // fresh pairing works at once every time. So pair anew on every connect. (Before connecting: removing a bond also ends
    // the link to that peer.) A detector looked at first keeps its keys until the look says it pairs (lk::escBondDrop).
    bool escKeysGone = false;            // our keys for it were removed before the connect
    if (escName(gDetName) && gFoundAddr && lk::escBondDrop(escPlanNow(gFoundAddr->toString().c_str())) == lk::DROP_BEFORE_CONNECT) {
      escKeysDrop(gFoundAddr->toString(), false); escKeysGone = true; }
#endif
    NimBLEClient* cl = NimBLEDevice::createClient();
    cl->setClientCallbacks(&clientCb, false);
    cl->setConnectTimeout(direct ? lk::DIRECT_TIMEOUT_S : 8);
    // Escort family: open with the supervision timeout it asks for a moment later (lk::ESC_CONNECT_SUP_MS), not 2.56 s.
    if (escName(gDetName)) cl->setConnectionParams(BLE_GAP_INITIAL_CONN_ITVL_MIN, BLE_GAP_INITIAL_CONN_ITVL_MAX, 0, lk::ESC_CONNECT_SUP_MS / 10);
    gLinkPhase = downPhase(lt::CONNECT);
    gConnV1 = v1Name(gDetName); gParamAsks = 0; gParamHoldUntil = 0;
    { Guard gd; strlcpy(gConnTo, gFoundAddr->toString().c_str(), sizeof gConnTo); }
    static bool memoUsed = false;          // first Escort-family try of this boot: from the address it last answered on
    if (!escName(gDetName)) ownAddrSelect(0);
    else if (!memoUsed) {
      memoUsed = true;
      const int st = gAddrMemo.startSlot();
      if (st && ownAddrSelect(st)) dlog("[link] starting on the %s display address (last answered there)", lk::slotName(st));
    }
    else if (gCalm.on(millis())) {}           // calm relink: stay on the address the detector last linked with
    else if (const int why = gAltN.due()) {
      const int to = lk::nextSlot(gOwnSlot, why, gAddrMemo.startSlot());
      char b[80]; lk::altText(b, sizeof b, why, to);
      if (ownAddrSelect(to)) { gAltN.clear(); dlog("%s", b); }   // refused: the count stays, tried again next pass
    }
    { Guard gd; gAdvWin.tries++; }
#if DETECTOR_ESCORT
    // The detector's Security Request is ignored from the connect on when a look may follow (lk::secHoldAtConnect).
    const bool secHeld = lk::secHoldAtConnect(escName(gDetName), nameMatches(gDetName), escPlanNow(gFoundAddr->toString().c_str()));
#else
    const bool secHeld = false;
#endif
    const uint32_t heldAtConnect = g_nimbleSecReqHeld;
    g_nimbleSecReqHold = secHeld ? 0xFFFE : 0xFFFF;
    gBleBeat = millis(); gStage = 'k';
    const bool linkedNow = cl->connect(*gFoundAddr);
    g_nimbleSecReqHold = linkedNow && secHeld && cl->isConnected() ? cl->getConnId() : 0xFFFF;   // this link only from now on
    if (!linkedNow) {
      gLinkPhase = downPhase(lt::SEARCH);
      const int cerr = cl->getLastError();
      if (gPickGo) {                                 // cancelled for a pick (pickRequest), or a pick came meanwhile
        dlog("[link] connect stopped for the pick (err %d)", cerr);
        NimBLEDevice::deleteClient(cl);
        continue;
      }
      dg::C.connFail++;
      gLkStats.fail(cerr, gRun.firstFail()); gRun.fail(cerr);
      // err 2 (BLE_HS_EALREADY): an earlier connect attempt is still pending in the host. It never clears by itself
      // (seen: hundreds of err 2 in a row, scans blocked so the picker showed nearby detectors as "not seen lately",
      // and a detector in pairing mode timed out). Cancel the stale attempt; only log the first of a run.
      // err 2 (EALREADY) also comes back while a scan is still running in the host (the GAP master is busy with
      // discovery), even after NimBLEScan reports it stopped; err 0 means the client object was still busy. Find out
      // which and clear it, every time, and log the state so a repeat can be diagnosed.
      const bool busy = cerr == BLE_HS_EALREADY || cerr == 0;
      if (cerr != BLE_HS_ENOADDR) gNoAddr.clear();
      if (escName(gDetName)) gAltN.connectFailed(cerr == BLE_HS_ERR_HCI_BASE + BLE_ERR_CONN_ESTABLISHMENT ? 574 : cerr == BLE_HS_ETIMEOUT ? 13 : cerr);   // lk::AltCount
      if (busy && !ble_hs_synced()) { vTaskDelay(pdMS_TO_TICKS(200)); busyRecover(); }   // host not ready (err 0 also means this): wait, but not forever
      else if (busy) {
        const int disc = ble_gap_disc_active(), conn = ble_gap_conn_active(), sc = scan->isScanning();
        int rd = 0, rcn = 0;
        if (disc) rd = ble_gap_disc_cancel();
        if (conn) rcn = ble_gap_conn_cancel();
        if (sc && !disc) scan->stop();
        if (gBusyN++ < 3) dlog("[ble] connect failed (err %d): disc %d conn %d scanning %d -> cancel %d/%d", cerr, disc, conn, sc, rd, rcn);
      } else if (cerr == BLE_HS_ENOADDR) { ensureOwnAddr();
        if (gNoAddr.hit(millis(), lk::NOADDR_RESTART_MS)) {
          dlog("[ble] no own address for %us (err 21): restarting", (unsigned)(lk::NOADDR_RESTART_MS / 1000));
          gracefulRestart("no own address", true);
        }
      } else { if (gBusyN > 3) dlog("[ble] (%u x busy)", (unsigned)gBusyN); gBusyN = 0; busyClear();
        // The first few of a run, then once a minute: a detector switched off for an hour is ~700 tries.
        static uint32_t nFail = 0, tFailLog = 0;
        if (gTrySince != failRun) { failRun = gTrySince; nFail = 0; }
        if (gCalm.on(millis())) {                  // calm relink: every try, with what the scans last saw of the detector
          const uint32_t seen = gSavedSeenMs; char b[80];
          lk::calmTryText(b, sizeof b, ++gCalm.tries, cerr, gSavedRssi, seen ? millis() - seen : ~0u); dlog("%s", b);
        } else if (++nFail <= 5 || millis() - tFailLog >= 60000) { tFailLog = millis(); dlog("[ble] connect failed (err %d %s), try %u, %s addr", cerr, lk::errName(cerr), (unsigned)nFail, lk::slotName(gOwnSlot)); } }
      NimBLEDevice::deleteClient(cl);
      if (busy && ble_hs_synced()) busyRecover();          // after our own client is gone, so step 1 finds only leftovers
      // err 574 (HCI 0x3E, connection not established) is usually a missed timing window, not a changed address:
      // retry the known address a few times before falling back to a 6 s scan (that scan made switching take ~14 s).
      if (direct && !busy && cerr != BLE_HS_ENOADDR && ++directFails >= lk::directBeforeScan(escName(gDetName), gAutoSw && gKDn >= 2)) { useDirect = false; directFails = 0; }   // several known detectors: after one miss scan for any of them (the scan also finds the saved one)   // next round: scan, in case the address changed
      // Next try: a host that stays busy backs off (1 s, doubling, max 8 s). Anything else (not seen, connect not
      // answered) tries again almost at once for the first minute of the run, then about once a second: a detector that
      // comes back, or one that only advertises in a short burst right after it lost us, is caught at once (lk::retryWaitMs).
      // A pick ends the wait.
      if (busy) gRetryMs = gRetryMs ? (gRetryMs * 2 > 8000 ? 8000 : gRetryMs * 2) : 1000;
      { const uint32_t w = busy ? gRetryMs : gCalm.retryMs(millis(), lk::retryWaitMs(millis() - gTrySince)), t0 = millis();
        while (millis() - t0 < w && !gPickGo && gLinkEnabled) { vTaskDelay(pdMS_TO_TICKS(w < 100 ? w : 50)); gBleBeat = millis(); } }
      continue;
    }
    directFails = 0; gAltN.linked(); gNoAddr.clear();       // refusals keep counting until the detector answers (lkReady)
    gConnPendH = cl->getConnId();        // a pick of another detector closes it while it is set up (pickRequest)
    gLkStats.connects++;
    if (gRun.connected(millis())) dlog("[link] %s->connected %ums (%u failed tries), %s addr", lk::startName(gRun.kind), (unsigned)gRun.connMs(), (unsigned)gRun.tries, lk::slotName(gOwnSlot));
    else dlog("[link] connected");
    lkParamsTick(cl, true);              // what the link opened with
    if (gBusyN > 3) dlog("[ble] (%u x busy before this connect)", (unsigned)gBusyN);
    gBusyN = 0; busyClear(); gRetryMs = 0;   // gTrySince runs on until the detector answers (lkReady)
    { Guard gd; gSilence.feed(true, millis()); }   // it advertised (the connect took): not NOT ADVERTISING
    useDirect = true;
    waitLogMs = waitSince = connLogMs = 0;
    gDs1Probe = false;
    if (!gLinkEnabled) {                 // switched off while connecting: let go immediately
      detClose(cl, "link switched off");
      NimBLEDevice::deleteClient(cl);
      continue;
    }

#if DETECTOR_V1
    if (v1Name(gDetName)) {              // Valentine One: no pairing, own protocol
      gConnPendH = -1;
      v1Session(cl);
      detClose(cl, !gLinkEnabled ? "link switched off" : gPickGo ? "another detector picked" : nullptr);
      NimBLEDevice::deleteClient(cl);
      vTaskDelay(pdMS_TO_TICKS(1000));
      continue;
    }
#endif
    // The bond store can be full (every bond a detector's, or phones connected right now): pairing then fails inside the
    // stack with nothing to see. Say so instead (picker: "Display memory full. Forget a detector."; USB !forgetdet <addr>).
    { int nb = 0;
      if (bondNoRoomFor(gFoundAddr->toString().c_str(), &nb)) {
        dg::C.pairFail++;
        gLinkPhase = lt::FULL;
        if (gPickState == 1 || gPickState == 3 || gPickState == 4) gPickState = 4;
        dlog("[ble] bond store full (%d of %d): can't pair a new detector. Forget one (!forgetdet)", nb, MAX_BONDS_LIST);
        detClose(cl, "bond store full");
        NimBLEDevice::deleteClient(cl);
        const uint32_t t0 = millis();
        while (millis() - t0 < 10000 && !gPickGo && gLinkEnabled) {
          gBleBeat = millis(); gStage = 'b';
          if (gPickOpen) { pickerScan(scan, 2); }
          else vTaskDelay(pdMS_TO_TICKS(100));
        }
        continue;
      } }
#if DETECTOR_ESCORT
    // No name we know (a pick by address only, or a saved detector whose name was lost): the services decide. Bench
    // 2026-12-13 20:27: a Max 360c MKII picked with no name ran the Uniden session ("data svc/chars missing") and dropped.
    // Before pairing, so an Escort pairs the Escort way (no identity key).
    if (!nameMatches(gDetName)) {
      const bool e = cl->getService(NimBLEUUID(esc::UUID_SERVICE)) != nullptr;
      const bool c = !e && cl->getService(NimBLEUUID(esc::UUID_COBRA_SERVICE)) != nullptr;
      if (e || c) {
        std::string nm = cl->getValue(NimBLEUUID((uint16_t)0x1800), NimBLEUUID((uint16_t)0x2A00));   // its GAP device name
        while (!nm.empty() && !nm.back()) nm.pop_back();
        if (!esc::nameIsEscort(nm)) nm = std::string(c ? "Cobra " : "Escort ") + (nm.empty() ? "detector" : nm);
        { Guard gd; gDetName = nm; }
        dlog("[esc] no known name, %s service found: Escort session as \"%s\"", c ? "Cobra" : "Escort", nm.c_str());
      }
    }
#endif
#if DETECTOR_ESCORT
    // Escort service layout not known for this address (lk::LayoutCache): look before pairing. The account layout
    // (b5e22df1, Redline 360c, Max 360c MKII) is closed here, unpaired. Discovery needs no pairing. A Security Request the
    // detector sends meanwhile is ignored (g_nimbleSecReqHold): NimBLE would pair on its own and take the phone's bond.
    bool looked = false;                 // the look ran: our old keys go only now, just before our own pairing
    if (escName(gDetName) && escPlanNow(gFoundAddr->toString().c_str()) == lk::PLAN_LOOK_FIRST) {
      const std::string a = gFoundAddr->toString();
      g_nimbleSecReqHold = cl->getConnId();
      looked = true;
      gStage = 'y'; gBleBeat = millis();      // y: the layout look (S is the settings read)
      NimBLERemoteService* es = cl->getService(NimBLEUUID(esc::UUID_SERVICE));
      const bool cobraSvc = !es && cl->isConnected() && cl->getService(NimBLEUUID(esc::UUID_COBRA_SERVICE)) != nullptr;
      const bool acct = es && es->getCharacteristic(NimBLEUUID(esc::UUID_CRED_ID)) != nullptr;
      gBleBeat = millis(); gStage = 'N';
      bool up;
      { ble_gap_conn_desc d; up = cl->isConnected() && ble_gap_conn_find(cl->getConnId(), &d) == 0;
        const unsigned held = (unsigned)(g_nimbleSecReqHeld - heldAtConnect);   // since the connect
        if (held) dlog("[esc] security request from the detector during the look: ignored (%u)", held);
        if (up && (d.sec_state.encrypted || d.sec_state.bonded)) dlog("[esc] paired by the detector's request during the look (enc %d bond %d)", d.sec_state.encrypted, d.sec_state.bonded); }
      // A layout is stored only from a look that finished on a live link: the Escort service seen and then the link lost
      // during the characteristic lookup is not proof of the plain layout (review H2).
      const lk::LookNext nx = lk::lookNext(acct, es || cobraSvc, up);
      if (nx == lk::LOOK_ACCOUNT || nx == lk::LOOK_PAIR) {
        layoutSet(a.c_str(), acct ? lk::LAYOUT_ACCOUNT : lk::LAYOUT_PLAIN);
        gLookFails.clear(a.c_str());
        dlog("[esc] layout before pairing: %s", acct ? "account (needs the Escort app)" : "plain, pairing");
      } else if (nx == lk::LOOK_PAIR_BLIND) {
        gLookFails.failed(a.c_str(), true);
        dlog("[esc] layout before pairing: services not found, link up: pairing, not looked at again");
      } else if (nx == lk::LOOK_GONE) {    // never pairing on a dead link: a short wait, then a new connect, nothing counted
        const bool counted = gLinkEnabled && !gPickGo;
        if (counted) gLookFails.failed(a.c_str());
        dlog("[esc] layout before pairing: link gone during the look%s", !counted ? "" : gLookFails.exhausted(a.c_str()) ? ", pairing as before next try" : ", looking again");
        detClose(cl, gPickGo ? "another detector picked" : !gLinkEnabled ? "link switched off" : nullptr);
        NimBLEDevice::deleteClient(cl);
        gLinkPhase = downPhase(lt::CONNECT);
        const uint32_t t0 = millis();
        while (millis() - t0 < 1000 && !gPickGo && gLinkEnabled) { vTaskDelay(pdMS_TO_TICKS(50)); gBleBeat = millis(); }
        continue;
      }
      if (acct) {                        // (the hold stays until the link is gone: ClientCb::onDisconnect)
        dlog("[esc] %s needs the Escort app login: closed unpaired", esc::displayName(gDetName).c_str());
        detClose(cl, "needs the Escort app, not paired");
        NimBLEDevice::deleteClient(cl);
        gNeedApp.on = true; gTrySince = 0;
        needAppWait();
        gNeedApp.clear();
        continue;
      }
    }
#endif
    // Pair/bond first: the detector appears to drop unauthenticated clients and return empty reads.
    dlog("[ble] pairing...");
    gBleBeat = millis(); gStage = 'p';
    // Escort family: pair without handing over our identity key (IRK). A detector holding it ignores every connect from
    // our identity address, the only one we use (Network Privacy mode, inferred from the RAD 490i bench 2026-12-13 20:39:
    // each address it had paired with got err 574 for 35+ min, a Mac connected at once). Unidens, DS1 and V1 as before.
    const bool noIrk = escName(gDetName);
#if DETECTOR_ESCORT
    if (gPairOnce[0] && lk::LayoutCache::same(gPairOnce, gFoundAddr->toString().c_str())) gPairOnce[0] = 0;   // used now
    // Looked at first, or known as an Escort only from its services (no name): our old keys go now, from the store only
    // so the link stays up for the pairing.
    if (escName(gDetName) && !escKeysGone && escKeysDrop(gFoundAddr->toString(), true)) dlog("[esc] old pairing removed before pairing anew");
    if (!looked && g_nimbleSecReqHeld != heldAtConnect) dlog("[ble] security request from the detector before pairing: ignored (%u)", (unsigned)(g_nimbleSecReqHeld - heldAtConnect));
#endif
    g_nimbleSecReqHold = 0xFFFF;         // our own pairing now: nothing held
    if (noIrk) NimBLEDevice::setSecurityInitKey(BLE_SM_PAIR_KEY_DIST_ENC);
    bool paired = cl->secureConnection();
    gBleBeat = millis(); gStage = 'N';
    if (!gPickGo) paired = linkEncrypted(cl, paired);   // nothing is written before the link is encrypted
    if (noIrk) NimBLEDevice::setSecurityInitKey(BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID);
    gBleBeat = millis(); gStage = 'N';
    pickKept();                          // a tap on this very detector: keep the link
    if (gPickGo) {                       // another detector was picked meanwhile (pickRequest closed this link)
      dlog("[link] pairing stopped for the pick");
      detClose(cl, "another detector picked");
      NimBLEDevice::deleteClient(cl);
      continue;
    }
    if (!paired) { dg::C.pairFail++; const int pe = cl->getLastError(); gLkStats.fail(pe ? pe : 14, gRun.firstFail()); gRun.fail(pe ? pe : 14); }
    dlog("[ble] pair: %s (err %d)", paired ? "ok" : "FAILED", paired ? 0 : cl->getLastError());
    if (!paired) vTaskDelay(pdMS_TO_TICKS(150));  // let the detector's disconnect land before checking
#if DETECTOR_ESCORT
    // Escort: our MAXcam 360c never finished encryption with the keys from an earlier pairing (35 s, no answer), while a
    // fresh pairing worked at once. So a refused stored pairing is dropped on our side and the next try pairs anew.
    if (!paired && escName(gDetName) && gFoundAddr) {
      // A detector that refuses to pair right after a power cut of the display may be holding the old link or keys for
      // our address: counts toward the second address like a 574 (lk::ALT_AFTER_574). Not during a calm relink.
      if (!gCalm.on(millis())) gAltN.refused();
      const std::string a = gFoundAddr->toString();
      gCloseWhy = "pairing failed";                  // removing the bond also ends a link still up
      for (int b = 0; b < NimBLEDevice::getNumBonds(); b++) {
        NimBLEAddress ba = NimBLEDevice::getBondedAddress(b);
        if (!strcasecmp(ba.toString().c_str(), a.c_str())) { NimBLEDevice::deleteBond(ba); dlog("[esc] stored pairing refused: removed, pairing anew next try"); break; }
      }
    }
#endif
    if (!paired || !cl->isConnected()) {
      detClose(cl, "pairing failed");
      // The R8W answers a refused pairing with SMP "repeated attempts" (err 0x509) if we retry every few seconds, so
      // back off (10 s, doubling, max 60 s). Pairing mode on the detector: MENU > BT Pairing > MENU.
      const bool full = gFoundAddr && bondNoRoomFor(gFoundAddr->toString().c_str());   // the store filled up meanwhile: that is the reason
      // Escort family: 2 s doubling to 8 s. It pairs anew on every connect, and a refusal right after a power cut is
      // the detector still holding the old link (lk::pairBackoffMs). Its first failure in a row is retried quietly: the
      // screen keeps CONNECTING (lk::showRefused).
      const bool escFam = escName(gDetName);
      pairFailsInRow++;
      const bool shown = full || lk::showRefused(escFam, pairFailsInRow);
      gLinkPhase = full ? lt::FULL : shown ? lt::REFUSED : downPhase(lt::CONNECT);
      gPairBackoffMs = lk::pairBackoffMs(gPairBackoffMs, escFam);
      if (full) {
        dlog("[ble] pairing failed: the bond store is full (!forgetdet <addr>)");
        if (gPickState == 1 || gPickState == 3 || gPickState == 4) { gPickState = 4; gPairBackoffMs = 10000; }
      } else if (shown && (gPickState == 1 || gPickState == 3 || gPickState == 4)) { gPickState = 3; if (!escFam) gPairBackoffMs = 10000; }
      if (shown) dlog("[ble] dropped during pairing; retry in %us (is the detector in BT Pairing mode?)", (unsigned)(gPairBackoffMs / 1000));
      else dlog("[ble] dropped during pairing; retry in %us, not shown as refused yet", (unsigned)(gPairBackoffMs / 1000));
      NimBLEDevice::deleteClient(cl);
      // Wait, but keep the picker's list fresh (it showed nearby detectors as "not seen lately" during a 60 s back-off),
      // and let a pick end the wait.
      { const uint32_t t0 = millis();
        while (millis() - t0 < gPairBackoffMs && !gPickGo && gLinkEnabled) {
          gBleBeat = millis(); gStage = 'b';
          if (gPickOpen) { pickerScan(scan, 2); }
          else vTaskDelay(pdMS_TO_TICKS(100));
        } }
      continue;
    }
    gPairBackoffMs = 0; pairFailsInRow = 0;
    vTaskDelay(pdMS_TO_TICKS(200));
#if DETECTOR_ESCORT
    if (escName(gDetName)) {             // Escort: bonded link, then its own protocol (login, F5 packets)
      gConnPendH = -1;
      // Linked, no answer (bench: a Redline after a display restart): counts like a refusal, so two in a row switch the
      // display address instead of the same address getting the same silence every 10 s.
      gEscAcctLayout = false;
      const bool answered = escSession(cl);
      bool needApp = false;
      if (gLinkEnabled && !gPickGo) {
        if (answered) {                    // a link that worked ended (drop or close): calm relink (lk::Calm)
          gCalm.start(millis());
          dlog("[link] calm relink: first try in %us, then every %us, same address, %u min",
               (unsigned)(lk::Calm::FIRST_MS / 1000), (unsigned)(lk::Calm::GAP_MS / 1000), (unsigned)(lk::Calm::SPAN_MS / 60000));
        } else if (!gCalm.on(millis())) gAltN.noAnswer();
        // What this link proved (lk::layoutAfter): an answer stores PLAIN, the account layout with no answer ACCOUNT.
        if (const uint8_t lay = lk::layoutAfter(gEscAcctLayout, answered)) layoutSet(gFoundAddr->toString().c_str(), lay);   // the plan's key
        if (gNeedApp.linkEnded(gEscAcctLayout, answered)) {
          dlog("[esc] %s answers nothing after %d links", gModelTxt, lk::NeedApp::AFTER);
          dlog("[esc] it needs the Escort app login, not supported yet. Next try in %u min", (unsigned)(lk::NeedApp::RETRY_MS / 60000));
        }
        needApp = gNeedApp.on;
      }
      detClose(cl, !gLinkEnabled ? "link switched off" : gPickGo ? "another detector picked" : nullptr);
      NimBLEDevice::deleteClient(cl);
      if (needApp) { needAppWait(); continue; }   // NOT SUPPORTED on screen, a slow retry (a pick or the menu ends the wait)
      { const uint32_t w = gPickGo ? 150 : answered && gCalm.on(millis()) ? lk::Calm::FIRST_MS : 1000, t0 = millis();
        while (millis() - t0 < w && (w == 150 || (!gPickGo && gLinkEnabled))) { vTaskDelay(pdMS_TO_TICKS(50)); gBleBeat = millis(); } }
      continue;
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
      detClose(cl, "data service missing");
      NimBLEDevice::deleteClient(cl);
      const uint32_t t0 = millis();                  // 5 s, but a pick (or the menu) goes first
      while (millis() - t0 < 5000 && !gPickGo && gLinkEnabled) { vTaskDelay(pdMS_TO_TICKS(50)); gBleBeat = millis(); }
      continue;
    }
    dlog("[ble] T: read=%d notif=%d ind=%d", tc->canRead(), tc->canNotify(), tc->canIndicate());
    dlog("[ble] A: read=%d notif=%d ind=%d", ac->canRead(), ac->canNotify(), ac->canIndicate());
    bool okT = true, okA = true;
    // DS1: Nexus's order (Response, Setting1, then Alerts). Telemetry last. Uniden: telemetry, then alerts, as before.
    auto subTA = [&]() {
#if DETECTOR_DS1
      if (ds1) { ds1SubscribeFirst(cl, svc); okA = ac->subscribe(true, onAlerts); okT = tc->canNotify() ? tc->subscribe(true, onTelemetry) : true; return; }
#endif
      okT = tc->subscribe(true, onTelemetry); okA = ac->subscribe(true, onAlerts);
    };
#if DETECTOR_DS1
    gDs1AlertNotifies = 0; { Guard gd; gDs1RespQ.clear(); gDs1Set1.clear(); }
#endif
    subTA();
    dlog("[ble] subscribe T=%s A=%s", okT ? "ok" : "FAIL", okA ? "ok" : "FAIL");
    if (!okT || !okA) {
      // Some devices only send data over an encrypted (paired) link. Try to secure it, then subscribe again.
      dlog("[ble] trying to pair...");
      gBleBeat = millis(); gStage = 'p';
      NimBLEDevice::setSecurityAuth(true, false, true);
      NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
      dlog("[ble] pair: %s", cl->secureConnection() ? "ok" : "FAILED");
      gBleBeat = millis(); gStage = 'N';
      subTA();
      dlog("[ble] resub T=%s A=%s", okT ? "ok" : "FAIL", okA ? "ok" : "FAIL");
    }
    // Read the current values once, so the real packet format shows up immediately.
    const uint32_t rx0 = gDetRxMs;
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
    pickKept();                          // (relayLinkUp skips its reads while a pick waits)
    // Subscribes refused twice and the reads gave nothing: no link to show. Drop it and try again (a pick or the menu
    // ends the wait). One subscribe refused with data read: polling covers it, as before.
    if ((!okT || !okA) && gDetRxMs == rx0) {
      dlog("[ble] subscribe failed, no data read: dropping, trying again");
      detClose(cl, "subscribe failed, no data");
      NimBLEDevice::deleteClient(cl);
      const uint32_t t0 = millis();
      while (millis() - t0 < 2000 && !gPickGo && gLinkEnabled) { vTaskDelay(pdMS_TO_TICKS(50)); gBleBeat = millis(); }
      continue;
    }
    // This is the native Uniden/DS1 protocol path. Only Uniden uses the
    // detector-selected speed unit; DS1 shares the GATT layout, not the policy.
    setLink(true, !ds1);
    dg::C.detConnects++; dg::linkUpMs = millis();
    dlog("[ble] detector link UP (#%u)", (unsigned)dg::C.detConnects);
    if (gDetName.find('@') != std::string::npos) detNameRemember(gSavedAddr.c_str(), gDetName.c_str(), true);
    detNameFlush(true);
#if RELAY
    gBleBeat = millis();
    relayLinkUp(cl, svc);
#endif

    gConnPendH = -1;                     // linked: the loop below checks gPickGo itself
    // If no notification arrives within 4 s, fall back to reading the values once a second.
    uint32_t tLink = millis(), tPoll = 0, tQuiet = tLink;   // tQuiet: no-data check counts from here (lk::dataSilent)
    bool polling = false;
#if DETECTOR_DS1
    Ds1Link d1;
#endif
    gBleBeat = millis(); gDetCl = cl; gDetPolling = false;
    while (cl->isConnected() && gLinkEnabled) {
      vTaskDelay(pdMS_TO_TICKS(50));
      gBleBeat = millis(); gStage = 'L';
      lkParamsTick(cl);
      { bool any; { Guard gd; any = g.pktOk || g.notifyCount; } if (any) lkReady(); }   // first data read or notified
      lkRunTick();
      detNameFlush();
      if (TEST_HOOKS && gTestStall) { gTestStall = false; dlog("[ble] test stall 20 s"); vTaskDelay(pdMS_TO_TICKS(20000)); tQuiet = millis(); }
      if (lk::dataSilent(millis(), tQuiet, gDetRxMs)) {
        dlog("[ble] no data from the detector for %us: dropping the link", (unsigned)(lk::DATA_SILENT_MS / 1000));
        detClose(cl, "no data 15 s"); break;
      }
      if (gPickGo && !pickKept()) { dlog("[ble] switching detector"); detClose(cl, "another detector picked"); break; }
      { static uint32_t tPick = 0;                   // picker open: scan 3 s every 8 s so other detectors show up
        // Not blocking: a blocking scan waits forever if the scan-complete event never comes (likely cause of a pick that
        // froze the link at step L). Start it, wait up to 3 s, then stop it.
        // A short listening window while linked (lk::LINKED_SCAN_WINDOW_MS): the R8 missed a read reply with the full one.
        if (gPickOpen && !gPickGo && millis() - tPick > 6000) { tPick = millis(); gStage = 'P';
          linkedScan(scan, 2); gBleBeat = millis(); gStage = 'L'; } }
#if RELAY
      relayServiceWrites();
#endif
      if (gCmdReq) {
        char cmd[sizeof gCmdTxt];                 // copy first: the UI / USB may queue the next command once the flag clears
        strlcpy(cmd, (const char*)gCmdTxt, sizeof cmd);
        gCmdReq = false;
        NimBLERemoteService* cs = cl->getService(NimBLEUUID("1842467c-7cbc-11e9-8f9e-2a86e4085a59"));
        NimBLERemoteCharacteristic* cc = cs ? cs->getCharacteristic(NimBLEUUID("2c86686a-53dc-25b3-0c4a-f0e10c8dee20")) : nullptr;
        if (cc) { cc->writeValue((const uint8_t*)cmd, strlen(cmd), false); Serial.printf("[cmd] sent %s\n", cmd);
          // Show the result quickly: a DS1 doesn't notify, so without this the new mute state waited for the next poll.
          if (!strncmp(cmd, "BTreqMUTE", 9) || !strncmp(cmd, "BTreqMMEM", 9)) {
            vTaskDelay(pdMS_TO_TICKS(250));
            gStage = 'a'; if (ac->canRead()) { std::string v = ac->readValue(); if (!v.empty()) handleAlerts(v, false); }
            gStage = 'L';
          } }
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
#if RELAY
          // A manual Settings1 read must also update the displayed units. Do not
          // issue another BLE read, and leave DS1 parsing unchanged.
          if (i == 0 && !ds1 && r8::parseSettings1(v).valid) {
            { Guard gd; gStatPend[RC_SET1] = v; gStatHave[RC_SET1] = true; }
            relayApplyStatics(false);
          }
#endif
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
        tQuiet = millis();                           // the dump blocks the reads: count the silence from its end
      }
#if RELAY
      bleReadStatics();
#endif
      if (gScanReq) { gScanReq = false; Serial.println("[ble] scan while linked"); linkedScan(scan, 6); tQuiet = millis(); }
      bool ds1Busy = false;                          // a DS1 Setting1 read is running: no other read now
#if DETECTOR_DS1
      if (ds1) ds1Busy = ds1Tick(d1, cl, svc, tLink, polling);
#endif
      uint32_t notified;
      { Guard gd; notified = g.notifyCount; }
      if (!polling && notified == 0 && millis() - tLink > 4000) {
        polling = true; gDetPolling = true;
        dlog("[ble] no notifications in 4s; polling");
      }
      // Alerts are only notified when they change. Re-read them every 2 s so a missed "all clear" can't leave a stale
      // alert (and its MUTE button) on screen.
      if (paramHold()) ds1Busy = true;               // the detector's new link parameters are coming: no read now
      // Polling reads: a late reply gets a second wait before the link ends (pollRead, lk::pollNext).
      static uint32_t tSync = 0;
      int pr = PR_OK;
      if (!polling && !ds1Busy && millis() - tSync >= 2000) {
        tSync = millis();
        if (ac->canRead()) { std::string v; pr = pollRead(cl, ac, 'a', v); if (!v.empty()) handleAlerts(v, false); }
      }
      if (polling && !ds1Busy && millis() - tPoll >= 1000) {
        tPoll = millis();
        static uint32_t pn = 0;
        if (tc->canRead()) { std::string v; pr = pollRead(cl, tc, 't', v); if (pr == PR_OK && (pn++ % 5) == 0) dlog("[poll] tel %uB", (unsigned)v.size()); if (!v.empty()) { handleTelemetry(v, false);
#if RELAY
          relayPolled(0, v);
#endif
        } }
        if (pr <= PR_FAIL && ac->canRead()) { std::string v; pr = pollRead(cl, ac, 'A', v); if (!v.empty()) { handleAlerts(v, false);
#if RELAY
          relayPolled(1, v);
#endif
        } }
      }
      gStage = 'L';
      if (pr == PR_NOREPLY) { detClose(cl, "no reply to a poll in 8 s"); break; }
      if (pr == PR_ABORT) { if (gPickGo) dlog("[ble] switching detector"); detClose(cl, gPickGo ? "another detector picked" : "link switched off"); break; }
    }
    gDetCl = nullptr;
#if RELAY
    relayLinkDown();
#endif
    {
      uint32_t sec = (millis() - dg::linkUpMs) / 1000;
      dg::C.lastLinkSec = sec; if (sec > dg::C.longestLinkSec) dg::C.longestLinkSec = sec;
      if (gLinkEnabled) { dg::C.detDrops++; if (!gPickGo) lkDropped(); dlog("[ble] link was up %us, then dropped", (unsigned)sec); }
      else dlog("[ble] link closed from menu after %us", (unsigned)sec);
    }
    detClose(cl, gLinkEnabled ? nullptr : "link switched off");   // a close the loop sent keeps its reason (lk::closeReason)

    NimBLEDevice::deleteClient(cl);
    vTaskDelay(pdMS_TO_TICKS(gPickGo ? 150 : 1000));   // switching detector: go straight to the new one
  }
}

#endif  // !DEMO_MODE

static void gracefulRestart(const char* why, bool flushLog) {
  dg::restartWhy(why);                      // on the next boot line even if the drive log can't be written now
#if !DEMO_MODE
  gLkStats.restarts++;
  bleShutdown(why);
#else
  dlog("[link] restart (%s)", why);
#endif
  if (flushLog) dg::driveFlush(true);
  Serial.flush();
  delay(100);
  ESP.restart();
}
