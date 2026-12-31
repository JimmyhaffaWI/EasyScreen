// relay.h - the phone relay: a BLE peripheral that presents the display as a copy of the detector, with phone
// bonding, the pairing window, and forwarding of the phone's writes. Part of the core translation unit (see core.h).
#pragma once
#if !DEMO_MODE
// ------------------------------------------------------------------ relay (BLE peripheral copy of the detector)
#if RELAY
struct RelayChar {
  const char* uuid;
  bool cmdSvc;              // lives in the command service (else the data service)
  uint32_t props;
  NimBLEUUID id;
  NimBLECharacteristic* srv;
  NimBLERemoteCharacteristic* rem;
};
enum { RC_TEL, RC_ALERT, RC_POI, RC_SET1, RC_SET2, RC_CMD, RC_RESP, RC_COUNT };
// Every relay characteristic needs an encrypted link (READ_ENC / WRITE_ENC); encryption is only possible with a bond, and
// new bonds only during pairing mode (relay_gate.c). Their CCCDs are protected the same way in relayInit().
#define RP_DATA (NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC | NIMBLE_PROPERTY::WRITE_NR | NIMBLE_PROPERTY::WRITE_ENC | NIMBLE_PROPERTY::NOTIFY)
static RelayChar rc[RC_COUNT] = {
  {"6c290d2e-1c03-aca1-ab48-a9b908bae79e", false, RP_DATA, NimBLEUUID(), nullptr, nullptr},
  {"6eb675ab-8bd1-1b9a-7444-621e52ec6823", false, RP_DATA, NimBLEUUID(), nullptr, nullptr},
  {"15005991-b131-3396-014c-664c9867b917", false, RP_DATA, NimBLEUUID(), nullptr, nullptr},
  {"2d86686a-53dc-25b3-0c4a-f0e10c8dee20", false, RP_DATA, NimBLEUUID(), nullptr, nullptr},
  {"5a87b4ef-3bfa-76a8-e642-92933c31434f", false, RP_DATA, NimBLEUUID(), nullptr, nullptr},
  {"2c86686a-53dc-25b3-0c4a-f0e10c8dee20", true,  NIMBLE_PROPERTY::WRITE_NR | NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_ENC, NimBLEUUID(), nullptr, nullptr},
  {"5987b4ef-3bfa-76a8-e642-92933c31434f", true,  NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC | NIMBLE_PROPERTY::NOTIFY,       NimBLEUUID(), nullptr, nullptr},
};
static const char* kCmdSvcUuid = "1842467c-7cbc-11e9-8f9e-2a86e4085a59";
static const uint16_t kDevInfoUuid[4] = {0x2A24, 0x2A26, 0x2A28, 0x2A29};   // model, firmware, software, manufacturer
static NimBLECharacteristic* gDevInfo[4];
static NimBLECharacteristic* gSpotChr = nullptr;    // the Spotter writes its lines here (spotter_link.h)
#if DETECTOR_V1
static NimBLECharacteristic* gV1RelN[2];   // relay copy of the Valentine One's notify characteristics (short, long)
static NimBLECharacteristic* gV1RelW[2];   // ... and its write characteristics; phone writes go on to the V1 (queue index 100 / 101)
#endif
static NimBLEServer* gSrv = nullptr;
static bool gAdv = false;
static bool gAdvWant = false;      // the relay should be advertising (detector linked); gAdv = it actually is
static uint16_t gPairCloseH = 0xffff; static uint32_t gPairCloseAt = 0;   // a new bond: close pairing unless it turns out to be a Spotter

struct WriteMsg { uint8_t idx, len; uint8_t data[244]; };
static QueueHandle_t gWriteQ = nullptr;
static std::string gCache[RC_COUNT];            // the detector's current values; handed out per read (authorized links only)
static SemaphoreHandle_t gCacheLock = nullptr;
static void cacheSet(int i, const uint8_t* d, size_t n) {
  if (gCacheLock) xSemaphoreTake(gCacheLock, portMAX_DELAY);
  gCache[i].assign((const char*)d, n);
  if (gCacheLock) xSemaphoreGive(gCacheLock);
}
static std::string cacheGet(int i) {
  if (gCacheLock) xSemaphoreTake(gCacheLock, portMAX_DELAY);
  std::string v = gCache[i];
  if (gCacheLock) xSemaphoreGive(gCacheLock);
  return v;
}

// ---- phone links: who may get data
// A phone link is "authorized" once it is encrypted with a bond that existed before (a paired phone reconnecting) or
// that was made during pairing mode. Only authorized links get notifications, reads and writes. Any other link is
// disconnected: right away when it bonds outside pairing mode, otherwise after UNAUTH_GRACE_MS (time for a bonded phone
// to switch on encryption), and when pairing mode closes.
extern "C" {
void relay_gate_set_callbacks(int (*allow)(uint16_t), void (*rejected)(uint16_t));
int relay_gate_install(uint16_t conn_handle);
int relay_gate_protect_cccd(uint16_t val_handle);
}
static const uint32_t UNAUTH_GRACE_MS = 10000;
struct PhoneLink { bool used, auth, spot; uint16_t h; uint32_t since, kickAt; uint8_t sub; ble_addr_t id; };   // spot: a Spotter, not a phone
static const uint8_t SPOT_SUB = 0x80;          // PhoneLink.sub: subscribed to the Spotter characteristic (bits 0..6: rc[])
static PhoneLink gLinks[CONFIG_BT_NIMBLE_MAX_CONNECTIONS];
static portMUX_TYPE gLinkMux = portMUX_INITIALIZER_UNLOCKED;
static const int MAX_BONDS_LIST = CONFIG_BT_NIMBLE_MAX_BONDS;
static ble_addr_t gKnown[MAX_BONDS_LIST];      // bonds that existed before this connection (reconnects are fine)
static int gKnownN = 0;
static std::string gDetBonds;                   // detector addresses ("a,b,"), never evicted or forgotten (flash "r8relay"/"dets")

static std::string addrStr(const ble_addr_t& a) { return NimBLEAddress(a).toString(); }
static bool isDetectorAddr(const ble_addr_t& a) {
  std::string s = addrStr(a);
  if (!gSavedAddr.empty() && strcasecmp(s.c_str(), gSavedAddr.c_str()) == 0) return true;
  return gDetBonds.find(s + ",") != std::string::npos;
}
static void detBondRemember(const std::string& addr) {   // the client linked to this detector: protect its bond
  std::string a = addr;
  for (auto& c : a) c = (char)tolower((unsigned char)c);
  if (gDetBonds.find(a + ",") != std::string::npos) return;
  gDetBonds += a + ",";
  Preferences p;
  if (p.begin("r8relay", false)) { p.putString("dets", gDetBonds.c_str()); p.end(); }
}
// No room to pair addr: the bond store is full, addr isn't in it, and nothing in it may go (every other bond is a
// detector's, or a phone connected right now: see storeStatusCb). A detector that pairs then fails inside the stack with no
// reason on screen, so the BLE task asks first and says so. have = bonds stored.
static bool bondNoRoomFor(const char* addr, int* have = nullptr);
// Forget a detector the display paired with before (a sold unit, or one replaced): its bond and its protected entry.
// Never the saved detector. Returns false if it isn't a known detector.
static bool detBondForget(const std::string& addr) {
  std::string a = addr;
  for (auto& c : a) c = (char)tolower((unsigned char)c);
  if (!strcasecmp(a.c_str(), gSavedAddr.c_str())) return false;
  size_t i = gDetBonds.find(a + ",");
  bool known = i != std::string::npos;
  if (known) { gDetBonds.erase(i, a.size() + 1);
    Preferences p; if (p.begin("r8relay", false)) { p.putString("dets", gDetBonds.c_str()); p.end(); } }
  bool unbonded = NimBLEDevice::deleteBond(NimBLEAddress(a, BLE_ADDR_RANDOM));
  if (NimBLEDevice::deleteBond(NimBLEAddress(a, BLE_ADDR_PUBLIC))) unbonded = true;     // an Escort has a public address
  dlog("[ble] forgot detector %s (bond %s)", a.c_str(), unbonded ? "removed" : "not found");
  return known || unbonded;
}
// Reloads the bond list (call from the BLE host task or before advertising starts) and counts the phone bonds.
static void bondsRefresh() {
  int n = 0;
  ble_addr_t a[MAX_BONDS_LIST];
  if (ble_store_util_bonded_peers(a, &n, MAX_BONDS_LIST) != 0) n = 0;
  int phones = 0;
  for (int i = 0; i < n; i++) if (!isDetectorAddr(a[i])) phones++;
  memcpy(gKnown, a, sizeof(ble_addr_t) * n);
  gKnownN = n;
  gPhoneBonds = phones;
}
static bool wasKnown(const ble_addr_t& a) {
  for (int i = 0; i < gKnownN; i++) if (ble_addr_cmp(&gKnown[i], &a) == 0) return true;
  return false;
}
static PhoneLink* linkFind(uint16_t h) {
  for (auto& l : gLinks) if (l.used && l.h == h) return &l;
  return nullptr;
}
static bool linkAuthorized(uint16_t h) {
  portENTER_CRITICAL(&gLinkMux);
  PhoneLink* l = linkFind(h);
  bool ok = l && l->auth;
  portEXIT_CRITICAL(&gLinkMux);
  return ok;
}
static int countAuth() { int n = 0; for (auto& l : gLinks) if (l.used && l.auth && !l.spot) n++; return n; }   // phones only (not a Spotter)
// Pairing Request gate (relay_gate.c): new bonds only in pairing mode.
static int gateAllow(uint16_t) { return pairingActive() ? 1 : 0; }
static void gateRejected(uint16_t h) {
  portENTER_CRITICAL(&gLinkMux);
  PhoneLink* l = linkFind(h);
  if (l) l->kickAt = millis() + 600;               // let "pairing not supported" go out, then drop the link
  portEXIT_CRITICAL(&gLinkMux);
  dg::C.pairFail++;
  dlog("[relay] pairing refused: display not in pairing mode");
}
static bool bondNoRoomFor(const char* addr, int* have) {
  int n = 0;
  ble_addr_t a[MAX_BONDS_LIST];
  if (ble_store_util_bonded_peers(a, &n, MAX_BONDS_LIST) != 0) return false;
  if (have) *have = n;
  if (n < MAX_BONDS_LIST) return false;
  for (int i = 0; i < n; i++) if (!strcasecmp(addrStr(a[i]).c_str(), addr)) return false;   // already stored: pairing again replaces it
  for (int i = 0; i < n; i++) {
    if (isDetectorAddr(a[i])) continue;
    bool connected = false;
    portENTER_CRITICAL(&gLinkMux);
    for (auto& l : gLinks) if (l.used && ble_addr_cmp(&l.id, &a[i]) == 0) connected = true;
    portEXIT_CRITICAL(&gLinkMux);
    if (!connected) return false;                                            // a phone bond can make room
  }
  return true;
}
// Too many phones: the oldest phone bond goes (never a detector's, never the phone that just paired).
static void enforcePhoneLimit(const ble_addr_t* keep) {
  int n = 0;
  ble_addr_t a[MAX_BONDS_LIST];
  if (ble_store_util_bonded_peers(a, &n, MAX_BONDS_LIST) != 0) return;
  int phones = 0;
  for (int i = 0; i < n; i++) if (!isDetectorAddr(a[i])) phones++;
  for (int i = 0; i < n && phones > MAX_PHONE_BONDS; i++) {
    if (isDetectorAddr(a[i]) || (keep && ble_addr_cmp(&a[i], keep) == 0)) continue;
    dlog("[relay] phone limit %d: forgetting oldest phone %s", MAX_PHONE_BONDS, addrStr(a[i]).c_str());
    ble_gap_unpair(&a[i]);
    phones--;
  }
}
// NimBLE asks for room when the bond store is full (default: delete the oldest bond, which could be the detector's).
static int storeStatusCb(struct ble_store_status_event* ev, void*) {
  int n = 0;
  ble_addr_t a[MAX_BONDS_LIST];
  if (ble_store_util_bonded_peers(a, &n, MAX_BONDS_LIST) == 0) {
    for (int i = 0; i < n; i++) {
      if (isDetectorAddr(a[i])) continue;
      bool connected = false;
      for (auto& l : gLinks) if (l.used && ble_addr_cmp(&l.id, &a[i]) == 0) connected = true;
      if (connected) continue;
      dlog("[relay] bond store full (event %d): forgetting oldest phone %s", ev ? ev->event_code : -1, addrStr(a[i]).c_str());
      return ble_gap_unpair(&a[i]);
    }
  }
  dlog("[relay] bond store full and no phone bond to remove: refused");
  return BLE_HS_ESTORE_CAP;
}

class SrvCb : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer* s, ble_gap_conn_desc* d) override {
    portENTER_CRITICAL(&gLinkMux);
    for (auto& l : gLinks) if (!l.used) { l = PhoneLink(); l.used = true; l.h = d->conn_handle; l.since = millis(); l.id = d->peer_id_addr; break; }
    portEXIT_CRITICAL(&gLinkMux);
    relay_gate_install(d->conn_handle);
    dg::C.phoneConnects++; dg::phoneUpMs = millis();
    dlog("[relay] phone link %u up (%s), waiting for encryption; pairing %s", d->conn_handle,
         wasKnown(d->peer_id_addr) ? "bonded" : "not bonded yet", pairingActive() ? "OPEN" : "closed");
    if (gAdv && s->getConnectedCount() < CONFIG_BT_NIMBLE_MAX_CONNECTIONS - 1) NimBLEDevice::getAdvertising()->start();
  }
  void onDisconnect(NimBLEServer*, ble_gap_conn_desc* d) override {
    bool wasAuth = false;
    portENTER_CRITICAL(&gLinkMux);
    PhoneLink* l = linkFind(d->conn_handle);
    if (l) { wasAuth = l->auth; l->used = false; }
    gPhone = countAuth();
    portEXIT_CRITICAL(&gLinkMux);
    if (wasAuth) dg::C.phoneDrops++;
    dlog("[relay] phone link %u closed after %us (%s; detector %s)", d->conn_handle, (unsigned)((millis() - dg::phoneUpMs) / 1000),
         wasAuth ? "paired phone" : "never authorized", g.connected ? "up" : "down");
    if (gAdv) NimBLEDevice::getAdvertising()->start();   // let it (or another phone) reconnect (a failed start: relayPoll retries)
  }
  void onAuthenticationComplete(ble_gap_conn_desc* d) override {
    const bool enc = d->sec_state.encrypted, bonded = d->sec_state.bonded;
    const bool known = wasKnown(d->peer_id_addr);
    bool ok = false, newBond = false;
    if (isDetectorAddr(d->peer_id_addr)) ok = false;                         // a "phone" claiming a detector's address
    else if (enc && bonded && known) ok = true;                             // a paired phone reconnecting
    else if (enc && bonded && pairingActive()) ok = newBond = true;         // pairing mode: new phone
    portENTER_CRITICAL(&gLinkMux);
    PhoneLink* l = linkFind(d->conn_handle);
    if (l) { l->id = d->peer_id_addr; l->auth = ok; if (!ok) l->kickAt = millis(); }
    gPhone = countAuth();
    portEXIT_CRITICAL(&gLinkMux);
    if (ok) {
      dlog("[relay] phone %s %s: link %u encrypted, serving data", addrStr(d->peer_id_addr).c_str(), newBond ? "PAIRED" : "reconnected", d->conn_handle);
      if (newBond) {
        enforcePhoneLimit(&d->peer_id_addr);
        bondsRefresh();
        // Close pairing in a moment, not now: a Spotter says hello right after pairing, and it must not use up the
        // window the user opened for a phone (relayPoll).
        gPairCloseH = d->conn_handle; gPairCloseAt = millis() + 2500;
      }
    } else {
      dlog("[relay] link %u refused (encrypted=%d bonded=%d known=%d pairing=%s)", d->conn_handle, enc, bonded, known, pairingActive() ? "open" : "closed");
      if (bonded && !known) { ble_store_util_delete_peer(&d->peer_id_addr); }   // a bond made outside pairing mode: drop it
    }
  }
};
class WriteCb : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c, ble_gap_conn_desc* d) override {
    if (!linkAuthorized(d->conn_handle)) { dlog("[relay] write from unpaired link %u dropped", d->conn_handle); return; }
    if (c == gSpotChr) {                        // a Spotter: mark the link (it is not a phone), then its lines
      bool first = false;
      portENTER_CRITICAL(&gLinkMux);
      PhoneLink* l = linkFind(d->conn_handle);
      if (l && !l->spot) { l->spot = true; first = true; }
      gPhone = countAuth();
      portEXIT_CRITICAL(&gLinkMux);
      if (first) dlog("[relay] link %u is a Spotter", d->conn_handle);
      std::string v = c->getValue();
      spotFeed(d->conn_handle, (const uint8_t*)v.data(), v.size());
      return;
    }
#if DETECTOR_V1
    for (int k = 0; k < 2; k++) if (gV1RelW[k] && gV1RelW[k] == c) {
      std::string v = c->getValue();
      WriteMsg m; m.idx = (uint8_t)(100 + k); m.len = (uint8_t)(v.size() > sizeof m.data ? sizeof m.data : v.size());
      memcpy(m.data, v.data(), m.len);
      if (gWriteQ) xQueueSend(gWriteQ, &m, 0);
      return;
    }
#endif
    for (int i = 0; i < RC_COUNT; i++) if (rc[i].srv == c) {
      std::string v = c->getValue();
      WriteMsg m; m.idx = (uint8_t)i; m.len = (uint8_t)(v.size() > sizeof m.data ? sizeof m.data : v.size());
      memcpy(m.data, v.data(), m.len);
      if (gWriteQ) xQueueSend(gWriteQ, &m, 0);
      return;
    }
  }
  // Reads only ever return data to an authorized link (encryption is required anyway; this is the second check).
  void onRead(NimBLECharacteristic* c, ble_gap_conn_desc* d) override {
    for (int i = 0; i < RC_COUNT; i++) if (rc[i].srv == c) {
      std::string v;
      if (linkAuthorized(d->conn_handle)) v = cacheGet(i);
      c->setValue(v);
      return;
    }
  }
  void onSubscribe(NimBLECharacteristic* c, ble_gap_conn_desc* d, uint16_t sub) override {
    if (c == gSpotChr) {
      portENTER_CRITICAL(&gLinkMux);
      PhoneLink* l = linkFind(d->conn_handle);
      if (l) l->sub = sub ? (uint8_t)(l->sub | SPOT_SUB) : (uint8_t)(l->sub & ~SPOT_SUB);
      portEXIT_CRITICAL(&gLinkMux);
      return;
    }
    for (int i = 0; i < RC_COUNT; i++) if (rc[i].srv == c) {
      portENTER_CRITICAL(&gLinkMux);
      PhoneLink* l = linkFind(d->conn_handle);
      if (l) l->sub = sub ? (uint8_t)(l->sub | (1u << i)) : (uint8_t)(l->sub & ~(1u << i));
      portEXIT_CRITICAL(&gLinkMux);
      return;
    }
  }
};
static SrvCb srvCb;
static WriteCb writeCb;

// The detector's identity is remembered in flash, so after a power-up the relay can start advertising at once
// (before the detector is even found) and the CYD can connect straight to the detector without scanning.
static std::string gDevInfoVal[4];
static std::string gAdvSig;

// Detector names by address ("e0:..:xx=R8W@xx;"), so a detector that is switched off or linked (neither advertises its
// name to us) still shows its model in the picker instead of a generic "Detector". Flash "r8relay"/"dnames".
static std::string gDetNames;
static std::string detNameFor(const char* addr) {
  std::string k = std::string(addr) + "=";
  for (auto& c : k) c = (char)tolower((unsigned char)c);
  Guard gd;
  size_t i = gDetNames.find(k);
  if (i == std::string::npos) return std::string();
  size_t e = gDetNames.find(';', i);
  return gDetNames.substr(i + k.size(), e == std::string::npos ? std::string::npos : e - i - k.size());
}
static int detRecency(const char* addr) {        // position in the list: higher = used more recently, -1 unknown
  std::string k = std::string(addr) + "=";
  for (auto& c : k) c = (char)tolower((unsigned char)c);
  Guard gd;
  size_t i = gDetNames.find(k);
  return i == std::string::npos ? -1 : (int)i;
}
static bool gDetNamesDirty = false;   // learned names waiting to be saved (written by the BLE task, at most every 30 s)
static void detNameRemember(const char* addr, const char* name, bool used = false) {   // used: move to most recent
  if (!addr || !addr[0] || !name || !name[0] || !strcmp(name, "Detector") || strchr(name, ';') || strchr(name, '=')) return;
  std::string k = std::string(addr) + "=";
  for (auto& c : k) c = (char)tolower((unsigned char)c);
  Guard gd;
  size_t i = gDetNames.find(k);
  if (i != std::string::npos) {
    size_t e = gDetNames.find(';', i);
    if (e == std::string::npos) { gDetNames.erase(i); i = std::string::npos; }       // corrupt tail: drop it
    else {
      const bool same = gDetNames.compare(i + k.size(), e - i - k.size(), name) == 0;
      if (!used) {                                   // only seen advertising: rename in place, keep its recency
        if (same) return;
        gDetNames.replace(i + k.size(), e - i - k.size(), name);
        gDetNamesDirty = true; return;
      }
      if (same && e + 1 == gDetNames.size()) return;  // already the most recent
      gDetNames.erase(i, e - i + 1);
    }
  }
  gDetNames += k + name + ";";
  while (gDetNames.size() > 400) { size_t e = gDetNames.find(';'); if (e == std::string::npos) { gDetNames.clear(); break; } gDetNames.erase(0, e + 1); }   // oldest first
  gDetNamesDirty = true;
}
static void detNameFlush(bool now = false) {         // BLE task only: one flash write, rate limited
  static uint32_t last = 0;
  if (!gDetNamesDirty || (!now && millis() - last < 30000)) return;
  std::string s; { Guard gd; s = gDetNames; gDetNamesDirty = false; }
  last = millis();
  Preferences p; if (p.begin("r8relay", false)) { p.putString("dnames", s.c_str()); p.end(); }
}

static void identLoad() {
  Preferences p;
  if (!p.begin("r8relay", false)) return;
  gDetName = p.getString("name", "").c_str();
  gDetNames = p.getString("dnames", "").c_str();
  gSavedAddr = p.getString("addr", "").c_str();
  gSavedType = p.getUChar("atype", 0);
  if (!gSavedAddr.empty() && !lk::addrUsable(gSavedAddr.c_str())) { p.remove("addr"); p.remove("atype"); gSavedAddr.clear(); }   // a saved 00:00:00:00:00:00 (bench 2026-12-14b)
  char k[4] = "di0";
  for (int i = 0; i < 4; i++) { k[2] = (char)('0' + i); gDevInfoVal[i] = p.getString(k, "").c_str(); }
  uint8_t m[32];
  size_t n = p.getBytes("mfg", m, sizeof m);
  gDetMfg.assign((const char*)m, n > sizeof m ? 0 : n);
  p.end();
  // A detector pinned at build time wins over the one remembered in flash.
  if (R8_ADDRESS[0] && strcasecmp(gSavedAddr.c_str(), R8_ADDRESS) != 0) { gSavedAddr.clear(); gDetName.clear(); gDetMfg.clear(); }
}
static void kdPersist() {
  Preferences p;
  if (!p.begin("r8relay", false)) return;
  p.putUChar("kdn", (uint8_t)gKDn);
  if (gKDn) p.putBytes("kd", gKD, sizeof(KnownDet) * gKDn);
  p.end();
}
// Stores the identity of the detector that is linked now (gSavedAddr and the gDet*/gDevInfoVal globals) in the list.
static void kdRemember() {
  if (gSavedAddr.empty()) return;
  int i = kdFind(gSavedAddr);
  if (i < 0) {
    if (gKDn < KD_MAX) i = gKDn++;
    else { for (int k = 1; k < KD_MAX; k++) gKD[k - 1] = gKD[k]; i = KD_MAX - 1; }   // full: the longest-unused one makes room
  }
  KnownDet& k = gKD[i]; memset(&k, 0, sizeof k);
  strlcpy(k.addr, gSavedAddr.c_str(), sizeof k.addr); k.type = gSavedType; strlcpy(k.name, gDetName.c_str(), sizeof k.name);
  k.mfgLen = gDetMfg.size() <= sizeof k.mfg ? (uint8_t)gDetMfg.size() : 0; if (k.mfgLen) memcpy(k.mfg, gDetMfg.data(), k.mfgLen);
  for (int d = 0; d < 4; d++) strlcpy(k.di[d], gDevInfoVal[d].c_str(), sizeof k.di[d]);
  if (i != gKDn - 1) { KnownDet t = gKD[i]; for (int m = i + 1; m < gKDn; m++) gKD[m - 1] = gKD[m]; gKD[gKDn - 1] = t; }   // most recent last
  kdPersist();
}
static void kdLoad() {
  Preferences p;
  gKDn = 0;
  if (p.begin("r8relay", true)) {
    uint8_t n = p.getUChar("kdn", 0); gAutoSw = p.getUChar("autosw", AUTOSWITCH) != 0;
    if (n > 0 && n <= KD_MAX && p.getBytes("kd", gKD, sizeof(KnownDet) * n) == sizeof(KnownDet) * n) gKDn = n;
    p.end();
  }
  for (int i = 0; i < gKDn; i++) gKD[i].addr[sizeof gKD[i].addr - 1] = 0;
  if (AUTOSWITCH && gKDn == 0 && !gSavedAddr.empty()) kdRemember();      // first start with auto-switch: the detector already saved is the first entry
}
// Makes a known detector the active one: the relay then advertises with its name, manufacturer byte and Device Info.
static void kdAdopt(int i, uint8_t type) {
  const KnownDet& k = gKD[i];
  gSavedAddr = k.addr; gSavedType = type ? type : k.type; gDetName = k.name;
  gDetMfg.assign((const char*)k.mfg, k.mfgLen);
  for (int d = 0; d < 4; d++) gDevInfoVal[d] = k.di[d];
  std::string m = gDetName.substr(0, gDetName.find('@')); if (m.size() < sizeof gModelTxt) strlcpy(gModelTxt, m.c_str(), sizeof gModelTxt);
  Preferences p;
  if (p.begin("r8relay", false)) {
    p.putString("addr", gSavedAddr.c_str()); p.putUChar("atype", gSavedType); p.putString("name", gDetName.c_str());
    if (gDetMfg.size() && gDetMfg.size() <= 32) p.putBytes("mfg", gDetMfg.data(), gDetMfg.size());
    char kk[4] = "di0"; for (int d = 0; d < 4; d++) { kk[2] = (char)('0' + d); p.putString(kk, gDevInfoVal[d].c_str()); }
    p.end();
  }
  gAdvSig.clear();
  dlog("[ble] auto-switch: now %s (%s)", gDetName.c_str(), gSavedAddr.c_str());
}
static void identSave(const std::string& addr, uint8_t type) {
  Preferences p;
  if (!p.begin("r8relay", false)) return;
  if (p.getString("name", "") != gDetName.c_str()) p.putString("name", gDetName.c_str());
  if (p.getString("addr", "") != addr.c_str()) p.putString("addr", addr.c_str());
  if (p.getUChar("atype", 255) != type) p.putUChar("atype", type);
  char k[4] = "di0";
  for (int i = 0; i < 4; i++) {
    k[2] = (char)('0' + i);
    if (!gDevInfoVal[i].empty() && p.getString(k, "") != gDevInfoVal[i].c_str()) p.putString(k, gDevInfoVal[i].c_str());
  }
  if (gDetMfg.size() <= 32 && !gDetMfg.empty()) p.putBytes("mfg", gDetMfg.data(), gDetMfg.size());
  p.end();
  gSavedAddr = addr; gSavedType = type;
#if AUTOSWITCH
  kdRemember();
#endif
}

// The display advertises as "<model>@Display" (e.g. "R8W@Display"): different from the real detector ("R8W@xx"), so the
// phone can still connect straight to the detector, but R/Tach only lists names whose part before '@' is a model it
// knows, so the model has to stay in front.
#ifndef RELAY_NAME
#define RELAY_NAME "Display"
#endif
static char gNameSuffix[12] = "";
static int gMfrTest = -1;
static bool gNoScanRsp = false;     // "!advsr 0": no scan response (test: detectors send the name only in the advertisement)           // "!advmfr <0|1|-1>": force the advertised pairing byte (test)   // "!relayname <suffix>": test other relay names (not saved)
static std::string relayName() {
  if (gV1Active) return "V1G2 Display";                // a Valentine One is linked: look like a V1 Gen2 to its apps
  std::string model = gDetName.substr(0, gDetName.find('@'));
  // Saved by address only (USB "!det"): take the model the link found (DS1 probe, or the firmware revision)
  if (model.empty()) model = ds1Now() ? "DS1" : std::string(gModelTxt);
  if (model == "Detector") model.clear();
  if (strchr(gNameSuffix, '@')) return gNameSuffix;   // test: full name ("!relayname R8W@xx")
  const char* suf = gNameSuffix[0] ? gNameSuffix : RELAY_NAME;
  return model.empty() ? std::string("Uniden ") + suf : model + "@" + suf;
}

static void relayStop();
static void relayAdvStart() {
  // Look like the detector: name in the advertisement itself (not only the scan response), and the manufacturer byte
  // the detector uses for its own BT pairing mode (0x01) while phone pairing mode is on, 0x00 otherwise.
  const bool pm = pairingActive();
  // Manufacturer data needs at least 2 bytes (a company ID): with the 1 byte the R8, R4 and DS1 send, Android can't parse
  // the advertisement at all ("unable to parse scan record"), so apps that match on the name (Highway Radar) never list
  // the display. The R8W and R4W send 2 bytes. Byte 0 is the pairing-mode flag.
  std::string mfr = gDetMfg.size() >= 2 ? gDetMfg : std::string(2, '\x00');
  mfr[0] = pm ? '\x01' : '\x00';
  if (gV1Active) mfr.clear();                 // a Valentine One's apps match on the service id, not manufacturer data
  if (gMfrTest >= 0) mfr = std::string(1, (char)gMfrTest);
  std::string sig = std::string(gV1Active ? "v1|" : "") + gDetName + "|" + mfr + "|" + gNameSuffix + "|" + std::to_string(gMfrTest) + (gNoScanRsp ? "|nsr" : "");
  gAdvWant = true;
  if (gAdv && sig == gAdvSig) return;      // already advertising the same identity
  gAdvSig = sig;
  NimBLEDevice::setDeviceName(relayName());
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  adv->stop();
  NimBLEAdvertisementData ad, sr;
  ad.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
  if (!mfr.empty() && mfr.size() <= 8) ad.setManufacturerData(mfr);
#if DETECTOR_V1
  if (gV1Active) {                          // 128-bit service id + short name fit the advertisement; the full name is in the scan response
    ad.setCompleteServices(NimBLEUUID(v1::UUID_SERVICE));
    ad.setShortName("V1G2");
  } else
#endif
  ad.setName(relayName());
  sr.setName(relayName());
  adv->setAdvertisementData(ad);
  if (!gNoScanRsp) adv->setScanResponseData(sr);
  adv->setScanResponse(!gNoScanRsp);
  gAdv = adv->start();
  // A failed start (all connection slots in use for a moment) is retried by relayPoll; log only changes.
  static int lastRes = -1; static bool lastPmLog = false;
  if ((int)gAdv != lastRes || pm != lastPmLog)
    dlog("[relay] advertising as %.24s%s: %s", relayName().c_str(), pm ? " (pairing mode)" : "", gAdv ? "ok" : "FAIL (will retry)");
  lastRes = gAdv; lastPmLog = pm;
  if (!gAdv) gAdvSig.clear();
}

static void relayInit() {
  gWriteQ = xQueueCreate(8, sizeof(WriteMsg));
  gCacheLock = xSemaphoreCreateMutex();
  gSrv = NimBLEDevice::createServer();
  gSrv->advertiseOnDisconnect(false);   // the relay decides when to advertise (only with a detector linked)
  gSrv->setCallbacks(&srvCb);
  NimBLEService* data = gSrv->createService(NimBLEUUID(r8::UUID_DATA_SERVICE));
  NimBLEService* cmd = gSrv->createService(NimBLEUUID(kCmdSvcUuid));
  NimBLEService* di = gSrv->createService(NimBLEUUID((uint16_t)0x180A));
  for (int i = 0; i < RC_COUNT; i++) {
    rc[i].id = NimBLEUUID(rc[i].uuid);
    rc[i].srv = (rc[i].cmdSvc ? cmd : data)->createCharacteristic(rc[i].id, rc[i].props);
    rc[i].srv->setCallbacks(&writeCb);
  }
  for (int i = 0; i < 4; i++) {
    gDevInfo[i] = di->createCharacteristic(NimBLEUUID(kDevInfoUuid[i]), NIMBLE_PROPERTY::READ);
    gDevInfo[i]->setValue("Uniden");
  }
  data->start(); cmd->start(); di->start();
  {                                               // the Pi box's (Spotter) service: paired (encrypted) writes only,
                                                  // and a notify back with the detector's speed (spotSpeedNotify)
    NimBLEService* ss = gSrv->createService(NimBLEUUID(SPOT_SVC_UUID));
    gSpotChr = ss->createCharacteristic(NimBLEUUID(SPOT_CHR_UUID), NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR | NIMBLE_PROPERTY::WRITE_ENC | NIMBLE_PROPERTY::NOTIFY);
    gSpotChr->setCallbacks(&writeCb);
    ss->start();
  }
#if DETECTOR_V1
  {                                               // Valentine One service for V1 apps (used while a V1 is the linked detector)
    NimBLEService* vs = gSrv->createService(NimBLEUUID(v1::UUID_SERVICE));
    const uint32_t wp = NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR | NIMBLE_PROPERTY::WRITE_ENC;
    gV1RelN[0] = vs->createCharacteristic(NimBLEUUID(v1::UUID_NOTIFY_SHORT), NIMBLE_PROPERTY::NOTIFY);
    gV1RelN[1] = vs->createCharacteristic(NimBLEUUID(v1::UUID_NOTIFY_LONG), NIMBLE_PROPERTY::NOTIFY);
    gV1RelW[0] = vs->createCharacteristic(NimBLEUUID(v1::UUID_WRITE_SHORT), wp);
    gV1RelW[1] = vs->createCharacteristic(NimBLEUUID(v1::UUID_WRITE_LONG), wp);
    gV1RelW[0]->setCallbacks(&writeCb); gV1RelW[1]->setCallbacks(&writeCb);
    vs->start();
  }
#endif
  gSrv->start();
  int prot = 0;                                   // CCCDs of the notifying characteristics: encrypted links only
  for (int i = 0; i < RC_COUNT; i++)
    if (rc[i].props & NIMBLE_PROPERTY::NOTIFY) prot += relay_gate_protect_cccd(rc[i].srv->getHandle()) == 0;
#if DETECTOR_V1
  for (int k = 0; k < 2; k++) if (gV1RelN[k]) prot += relay_gate_protect_cccd(gV1RelN[k]->getHandle()) == 0;
#endif
  if (gSpotChr) prot += relay_gate_protect_cccd(gSpotChr->getHandle()) == 0;
  relay_gate_set_callbacks(gateAllow, gateRejected);
  ble_hs_cfg.store_status_cb = storeStatusCb;      // a full bond store never evicts a detector
  identLoad();
  kdLoad();
  bool detsKnown = false;
  {
    Preferences p;
    if (p.begin("r8relay", true)) { detsKnown = p.isKey("dets"); gDetBonds = p.getString("dets", "").c_str(); p.end(); }
  }
  if (!gSavedAddr.empty()) detBondRemember(gSavedAddr);
  if (!detsKnown) {                               // first start with this firmware: keep every detector bond made before it
    int n = 0;                                    // (Uniden detectors use static addresses starting e0:00:00:00)
    ble_addr_t a[MAX_BONDS_LIST];
    if (ble_store_util_bonded_peers(a, &n, MAX_BONDS_LIST) == 0)
      for (int i = 0; i < n; i++) if (addrStr(a[i]).compare(0, 12, "e0:00:00:00:") == 0 || addrStr(a[i]).compare(0, 9, "e0:00:01:") == 0) detBondRemember(addrStr(a[i]));
  }
  bondsRefresh();
  dlog("[relay] security: bonded+encrypted only, %d CCCDs protected; bonds: %d phone, %d total", prot, (int)gPhoneBonds, gKnownN);
  if (gPhoneBonds == 0) pairingOpen(PAIR_BOOT_MS, "no phone paired yet");
  for (int i = 0; i < 4; i++) if (!gDevInfoVal[i].empty()) gDevInfo[i]->setValue(gDevInfoVal[i]);
  // Not advertised until the detector is linked: a phone that connects earlier reads empty settings (R/Tach reads them
  // once, at connect) and shows them wrong. relayLinkUp starts advertising.
}

static void relayStop() {
  gAdv = false; gAdvWant = false;
  NimBLEDevice::getAdvertising()->stop();
  if (gSrv) { std::vector<uint16_t> ids = gSrv->getPeerDevices(); for (uint16_t id : ids) gSrv->disconnect(id); }
}

// Detector link lost: drop the phones (so the app shows "not connected" instead of stale alerts) and clear cached
// values, but keep advertising so the phone reconnects to the CYD by itself.
static void relayForgetValues();
static void relayLinkDown() {
  // Nothing queued for the old link may go out when the detector comes back (a lockout stored at the wrong place).
  if (gWriteQ) xQueueReset(gWriteQ);
  gCmdReq = false; gMuteReq = -1;
  for (int i = 0; i < RC_COUNT; i++) { rc[i].rem = nullptr; if (rc[i].srv && rc[i].props & NIMBLE_PROPERTY::READ) { rc[i].srv->setValue(""); cacheSet(i, nullptr, 0); } }
  if (gSrv && gSrv->getConnectedCount() > 0) { std::vector<uint16_t> ids = gSrv->getPeerDevices(); for (uint16_t id : ids) gSrv->disconnect(id); }
  gAdvWant = false;
  if (gAdv) { gAdv = false; gAdvSig.clear(); NimBLEDevice::getAdvertising()->stop(); dlog("[relay] detector gone: not advertising until it's back"); }
  relayForgetValues();   // so the next link re-fills the phone-side values even if nothing changed
}

// Detector -> phone: cache the value (reads hand it out to authorized links) and notify the authorized phones.
static void relayPush(int idx, const uint8_t* d, size_t n) {
  if (!rc[idx].srv) return;
  cacheSet(idx, d, n);
  if (gPhone <= 0 || !gSrv) return;
  // R/Tach writes its CCCDs back to back and Android drops some ("prior command is not finished"), so telemetry is often
  // never subscribed. The real detector evidently notifies anyway, so telemetry and alerts go to every authorized phone
  // whether or not it subscribed; the rest only to authorized phones that subscribed. Unpaired links get nothing.
  uint16_t to[CONFIG_BT_NIMBLE_MAX_CONNECTIONS];
  int nt = 0;
  portENTER_CRITICAL(&gLinkMux);
  for (auto& l : gLinks) if (l.used && l.auth && (idx <= RC_ALERT || (l.sub & (1u << idx)))) to[nt++] = l.h;
  portEXIT_CRITICAL(&gLinkMux);
  for (int k = 0; k < nt; k++) {
    os_mbuf* om = ble_hs_mbuf_from_flat(d, n);
    if (om) ble_gattc_notify_custom(to[k], rc[idx].srv->getHandle(), om);
  }
}
// Polled detectors (R8, R4, DS1) send no notifications, so values the display reads must be passed to the phone too
// (as notifications, like a detector that notifies). Only when they change, to keep the phone link quiet.
static std::string gPolledLast[2];   // cleared in relayLinkDown
static void relayPolled(int idx, const std::string& v) {
  std::string* last = gPolledLast;
  if (idx < 0 || idx > 1 || v == last[idx]) return;
  last[idx] = v;
  relayPush(idx, (const uint8_t*)v.data(), v.size());
}
static uint32_t gRefreshAt = 0;   // when to re-read Settings/POI from the detector (0 = not pending)
static void onRelayNotify(NimBLERemoteCharacteristic* r, uint8_t* d, size_t n, bool) {
  if (r->getUUID().equals(rc[RC_RESP].id)) {
    Serial.printf("[resp] %.*s\n", (int)(n > 60 ? 60 : n), (const char*)d);                       // command response, e.g. RDrespACK
    gRespMs = millis();
    char b[24]; size_t k = n < sizeof b - 1 ? n : sizeof b - 1; memcpy(b, d, k); b[k] = 0;
    memcpy(gRespTxt, b, sizeof b);
    dlog("[cmd] response: %.20s", b);
  }
  for (int i = RC_POI; i < RC_COUNT; i++) if (r->getUUID().equals(rc[i].id)) {
    // R/Tach crashes on a settings value shorter than the full table,
    // seen after a laser alert. Never pass a short settings notification on: log it and re-read the full value.
    if ((i == RC_SET1 || i == RC_SET2) && n < 100) {
      char hx[40]; size_t k = 0;
      for (size_t j = 0; j < n && k + 3 < sizeof hx; j++) k += snprintf(hx + k, sizeof hx - k, "%02x", d[j]);
      hx[k] = 0;
      dlog("[relay] short SET%d notify (%uB %s) held back", i == RC_SET1 ? 1 : 2, (unsigned)n, hx);
      gRefreshAt = millis() + 300;
      return;
    }
    relayPush(i, d, n); return;
  }
}

// Phone -> detector (queued by the server callback, sent from the BLE task).
static std::string gStaticVal[RC_COUNT];
static void relayForgetValues() { for (auto& v : gStaticVal) v.clear(); gPolledLast[0].clear(); gPolledLast[1].clear(); }
static void relayLogBytes(const char* tag, int idx, const uint8_t* d, size_t n) {
  static const char* const nm[] = {"TEL", "ALERT", "POI", "SET1", "SET2", "CMD", "RESP"};
  char ln[80]; int k = snprintf(ln, sizeof ln, "%s %s len=%u ", tag, idx < RC_COUNT ? nm[idx] : "?", (unsigned)n);
  for (size_t i = 0; i < n && k < 74; i++) ln[k++] = (d[i] >= 32 && d[i] < 127) ? (char)d[i] : '.';
  ln[k] = 0; Serial.println(ln);
  for (size_t j = 0; j < n; j += 16) {
    k = snprintf(ln, sizeof ln, "%s   %03u:", tag, (unsigned)j);
    for (size_t b = j; b < n && b < j + 16; b++) k += snprintf(ln + k, sizeof ln - k, "%02x", d[b]);
    for (int w = 0; w < 40 && Serial.availableForWrite() < 64; w++) vTaskDelay(pdMS_TO_TICKS(5));
    Serial.println(ln);
  }
}
// Settings1 -> the parsed display settings the UI follows (colours, left box, idle display, speed unit).
// The last Settings1 read is kept in flash ("r8cyd"/"set1") so the next power-up shows the detector's look at once.
static void publishSettings(const std::string& v, bool save = true) {
  r8::DetSettings d = r8::parseSettings1(v);
  if (!d.valid) return;
  { Guard gd; r8::applySettingsForSession(g.det, d); g.detSeq++; }
  if (save && v.size() <= 256) {
    Preferences p;
    if (p.begin("r8cyd", false)) {
      uint8_t old[256];
      size_t n = p.getBytes("set1", old, sizeof old);
      if (n != v.size() || memcmp(old, v.data(), n)) p.putBytes("set1", v.data(), v.size());
      p.end();
    }
  }
  dlog("[set] frame=%s idle=%s scan=%s left=%s %s %s", r8::BG_NAMES[d.bgColor], r8::DISPMODE_NAMES[d.displayMode],
       d.scanIcon ? "on" : "off", r8::LEFT_NAMES[d.leftDisplay], d.kmh ? "kmh" : "mph", r8::CITY_NAMES[d.cityMode]);
}
// POI and settings never notify, so the phone would read stale/empty copies. Re-read them from the detector on link-up
// and after each forwarded write, and print what changed (this is how the settings map is learnt).
// Re-reading the detector's settings: the READ runs on the BLE task (the same task that polls the detector), never on
// the UI loop. Two tasks reading from the detector at once hung the link on an R8 (which needs polling).
static NimBLEClient* volatile gDetCl = nullptr;   // linked detector (BLE task); the UI loop may only disconnect it
static volatile uint32_t gBleBeat = 0;            // BLE task heartbeat (every pass and wait, linked or not)
static volatile bool gDetPolling = false;
static volatile bool gTestStall = false;
static volatile bool gTestStallDown = false;      // "!stall down": block the BLE task 75 s at its next pass while not linked (TEST_HOOKS)
// gStage: declared in ble_link.h
static volatile int gStatReq = 0;                 // 1 = Settings1 only, 2 = POI + Settings1 + Settings2
static std::string gStatPend[RC_COUNT]; static bool gStatHave[RC_COUNT];
static bool gSet1Fresh = false;   // Settings1 was just read at link-up (the full read right after skips it)
static void bleReadStatics() {                    // BLE task
  int r = gStatReq; if (!r) return; gStatReq = 0;
  // Settings1 first: it holds the colors and display options, so the screen matches the new detector sooner.
  static const int order[] = {RC_SET1, RC_POI, RC_SET2};
  for (int i : order) {
    if (r == 1 && i != RC_SET1) continue;
    if (gPickGo) return;                           // switching detector: don't make the user wait for these
    if (i == RC_SET1 && r != 1 && gSet1Fresh) { gSet1Fresh = false; continue; }   // just read at link-up: skip the repeat
    if (!rc[i].rem || !rc[i].rem->canRead()) continue;
    gStage = 'S'; std::string v = rc[i].rem->readValue();
    if (v.empty()) continue;
    Guard gd; gStatPend[i] = v; gStatHave[i] = true;
  }
}
static void relayApplyStatics(bool showDiff);
static void relayRefreshStatic(bool showDiff) {  // once, when the relay is set up (before the phone can read them)
  gStatReq = 2; bleReadStatics(); relayApplyStatics(showDiff);
}
static void relayApplyStatics(bool showDiff) {   // UI loop
  for (int i = RC_POI; i <= RC_SET2; i++) {
    std::string v;
    { Guard gd; if (!gStatHave[i]) continue; v.swap(gStatPend[i]); gStatHave[i] = false; }
    if (!rc[i].srv) continue;
    if (showDiff && !gStaticVal[i].empty() && v != gStaticVal[i]) {
      const std::string& o = gStaticVal[i];
      for (size_t b = 0; b < v.size() || b < o.size(); b++) {
        int ov = b < o.size() ? (uint8_t)o[b] : -1, nv = b < v.size() ? (uint8_t)v[b] : -1;
        if (ov != nv) dlog("[chg] %s byte %u: %02x -> %02x", i == RC_SET1 ? "SET1" : i == RC_SET2 ? "SET2" : "POI", (unsigned)b, ov & 0xff, nv & 0xff);
      }
    }
    if (v == gStaticVal[i]) continue;                 // unchanged: no NVS write (this also runs every 20 s)
    if (i == RC_SET1) publishSettings(v);
    gStaticVal[i] = v;
    rc[i].srv->setValue((const uint8_t*)v.data(), v.size());
    cacheSet(i, (const uint8_t*)v.data(), v.size());
    // A detector that doesn't notify (R8, R4, DS1): pass the change on as a notification, the way a notifying detector
    // confirms a setting. Without it R/Tach keeps showing the old choice for multi-option settings.
    if (showDiff && gDetPolling && ((i != RC_SET1 && i != RC_SET2) || v.size() >= 100)) {
      relayPush(i, (const uint8_t*)v.data(), v.size());
      dlog("[relay] %s changed: sent to the phone", i == RC_SET1 ? "SET1" : i == RC_SET2 ? "SET2" : "POI");
    }
  }
}
static void relayServiceWrites() {
#if MUTE_BUTTON
  if (gMuteReq >= 0) {
    int on = gMuteReq; gMuteReq = -1;
    if (rc[RC_CMD].rem) {
      const char* c = on ? "BTreqMUTE:1" : "BTreqMUTE:0";
      gStage = 'C'; rc[RC_CMD].rem->writeValue((const uint8_t*)c, strlen(c), false);
      gCmdMs = millis();
      dlog("[cmd] sent %s", c);
    } else {
      dlog("[cmd] no command characteristic");
    }
  }
#endif
#if RELAY_FORWARD_WRITES
  WriteMsg m;
  while (gWriteQ && xQueueReceive(gWriteQ, &m, 0) == pdTRUE) {
    relayLogBytes("[wr]", m.idx, m.data, m.len);                   // every phone write, in full, for learning the protocol
    if (m.idx == RC_CMD && m.len >= 11 && !memcmp(m.data, "BTreqMUTE:0", 11)) gPhoneUnmuteMs = millis() | 1;
    gStage = 'W'; if (m.idx < RC_COUNT && rc[m.idx].rem) { rc[m.idx].rem->writeValue(m.data, m.len, false); dg::C.writesFwd++; gRefreshAt = millis() + 600; }
    else dlog("[relay] write %d dropped (no detector)", m.idx);
  }
  // The detector doesn't announce changes made in its own menu, so re-read its settings every 2 s (colors, display
  // mode, ...). Only changes are applied.
  { static uint32_t tPer = 0;      // Settings1 only, every 2 s (one short read): menu changes show within ~2 s
    // every 2 s, or 60 s on a detector we already poll once a second (an R8 stalls on frequent long reads)
    if (rc[RC_SET1].rem && millis() - tPer > (gDetPolling ? 60000u : 2000u)) { tPer = millis(); if (!gStatReq) gStatReq = 1; } }
  if (gRefreshAt && (int32_t)(millis() - gRefreshAt) >= 0) { gRefreshAt = 0; gStatReq = 2; }
  relayApplyStatics(true);
#endif
}

// After connecting to the detector: look up its characteristics, subscribe to the extra ones, copy device info.
static void relayLinkUp(NimBLEClient* cl, NimBLERemoteService* dataSvc) {
  if (ds1Now()) {            // DS1: same GATT layout, so the relay works the same way (for the Radenso app)
    std::string mdl = gDetName.substr(0, gDetName.find('@'));
    if (mdl.empty()) mdl = "DS1";
    if (mdl.size() < sizeof gModelTxt) strlcpy(gModelTxt, mdl.c_str(), sizeof gModelTxt);
    dlog("[ds1] DS1 linked (%s): relaying it as %s", gDetName.c_str(), relayName().c_str());
  }
  NimBLERemoteService* cmdSvc = cl->getService(NimBLEUUID(kCmdSvcUuid));
  for (int i = 0; i < RC_COUNT; i++) {
    NimBLERemoteService* s = rc[i].cmdSvc ? cmdSvc : dataSvc;
    rc[i].rem = s ? s->getCharacteristic(rc[i].id) : nullptr;
  }
  if (!gPickGo) { gStatReq = 1; bleReadStatics(); relayApplyStatics(false); gSet1Fresh = true; }   // colors first, before subscribes and the slower reads
  for (int i = RC_POI; i < RC_COUNT; i++) {
    if (i == RC_CMD) continue;
    if (rc[i].rem && rc[i].rem->canNotify()) rc[i].rem->subscribe(true, onRelayNotify);
  }
  NimBLERemoteService* di = cl->getService(NimBLEUUID((uint16_t)0x180A));
  for (int i = 0; i < 4 && di && !gPickGo; i++) {
    NimBLERemoteCharacteristic* c = di->getCharacteristic(NimBLEUUID(kDevInfoUuid[i]));
    if (c && c->canRead()) { std::string v = c->readValue(); if (!v.empty()) { gDevInfo[i]->setValue(v); gDevInfoVal[i] = v; } }
  }
  // Detector chosen by address ("!det") or found without a scan has no saved name: take the model from the firmware /
  // software revision strings ("R8W/NA/NA/..." -> "R8W"; the Model Number characteristic only says "WBM0...") so the
  // relay still advertises "<model>@Display", the form R/Tach lists.
  if (gDetName.empty() || !(gDetName[0] == 'R' && gDetName.size() > 1 && isdigit((unsigned char)gDetName[1]))) {
    for (int k = 1; k <= 2; k++) {
      std::string mdl = gDevInfoVal[k].substr(0, gDevInfoVal[k].find_first_of("/@ "));
      if (mdl.size() >= 2 && mdl.size() <= 6 && mdl[0] == 'R' && isdigit((unsigned char)mdl[1])) {
        if (mdl != gDetName) dlog("[relay] detector model from firmware revision: %s", mdl.c_str());
        gDetName = mdl;
        break;
      }
    }
  }
  {
    // A DS1 saved by address only ("!det", or a bond with no remembered name) has no name to take the model from:
    // keep "DS1", or the status line falls back to a generic "Detector".
    std::string mdl = gDetName.substr(0, gDetName.find('@'));
    if (mdl.empty() && ds1Now()) mdl = "DS1";
    if (mdl.size() < sizeof gModelTxt) strlcpy(gModelTxt, mdl.c_str(), sizeof gModelTxt);
  }
  relayRefreshStatic(false);
  dlog("[relay] cmd=%d resp=%d set1=%d", rc[RC_CMD].rem != nullptr, rc[RC_RESP].rem != nullptr, rc[RC_SET1].rem != nullptr);
  identSave(cl->getPeerAddress().toString(), cl->getPeerAddress().getType());
  detBondRemember(cl->getPeerAddress().toString());   // a detector's bond is never evicted or forgotten
  // No phone paired yet: open the pairing window now that the display is visible (the boot window may have run out
  // while the detector was still pairing).
  if (gPhoneBonds == 0) pairingOpen(PAIR_BOOT_MS, "detector linked, no phone paired yet");
  relayAdvStart();
}

// A line to the Pi box. Sent from its own bytes, never through the characteristic's stored value: the Pi's writes land
// there too (on the host task), and either side could then read the other's line.
static void spotNotify(const char* line) {
  uint16_t to[CONFIG_BT_NIMBLE_MAX_CONNECTIONS];
  int nt = 0;
  portENTER_CRITICAL(&gLinkMux);
  for (auto& l : gLinks) if (l.used && l.auth && (l.sub & SPOT_SUB)) to[nt++] = l.h;
  portEXIT_CRITICAL(&gLinkMux);
  for (int k = 0; k < nt; k++) {
    os_mbuf* om = ble_hs_mbuf_from_flat(line, strlen(line));
    if (om) ble_gattc_notify_custom(to[k], gSpotChr->getHandle(), om);
  }
}

// Once a second, to a linked Pi box: "V|<mph>|<heading>" from the detector (speed -1 / heading - when unknown). The Pi
// uses it for distance driven ("rides along") when it has no GPS of its own. Notify only goes to a subscribed link.
static void spotSpeedNotify() {
  static uint32_t t = 0;
  if (!gSpotChr || millis() - t < 1000) return;
  t = millis();
  bool pi = false;
  portENTER_CRITICAL(&gLinkMux);
  for (auto& l : gLinks) if (l.used && l.auth && l.spot && (l.sub & SPOT_SUB)) pi = true;
  portEXIT_CRITICAL(&gLinkMux);
  if (!pi) return;
  // ...a lock-out of one of its alerts, "M|N|<proto>|<address>", once (piLockOut in spotter_link.h)...
  // ...and the detector's alerts: "A|<n>|<band>,<GHz>,<strength 1-8>,<dir F/S/R/N>;..." (up to 4), "A|0" when clear.
  // The Pi logs them on its map and counts a radar / laser alert towards its combinations.
  char line[208];
  {
    Guard gd;
    const bool fresh = g.connected && (!g.det.speedUsesDetectorUnit || (g.telMs && millis() - g.telMs < 5000));
    const int mph = r8::relaySpeedMph(g.tel.speed, fresh && g.tel.hasSpeed, g.det);
    const bool hd = g.connected && g.tel.hasHeading && g.tel.heading.size() <= 2;
    int n = snprintf(line, sizeof line, "V|%d|%s\n", mph, hd ? g.tel.heading.c_str() : "-");
    const auto& al = g.alerts.alerts;
    const int na = g.connected ? (int)(al.size() < 4 ? al.size() : 4) : 0;
    n += snprintf(line + n, sizeof line - n, "A|%d|", na);
    for (int i = 0; i < na && n < (int)sizeof line - 24; i++) {
      char band[8]; strlcpy(band, al[i].band.c_str(), sizeof band);
      for (char* c = band; *c; c++) if (*c == ' ' || *c == ',' || *c == ';' || *c == '|') *c = '_';
      n += snprintf(line + n, sizeof line - n, "%s%s,%.3f,%d,%c", i ? ";" : "", band, al[i].hasFreq ? al[i].freqGhz : 0.0f,
                    al[i].strength, al[i].dir);
    }
    if (n < (int)sizeof line - 1) { line[n++] = '\n'; line[n] = 0; }
    if (gPiMark[0] && n + strlen(gPiMark) < sizeof line) { strlcat(line, gPiMark, sizeof line); gPiMark[0] = 0; }   // NOT POLICE (spotter_link.h)
  }
  spotNotify(line);
  // The answer on the Pi's update screen, once.
  char answer = 0;
  { Guard gd; answer = gPiUpdAnswer; gPiUpdAnswer = 0; }
  if (answer) spotNotify(answer == 'n' ? "M|U|now\n" : "M|U|later\n");
  // Separate short packet fits the minimum ATT payload.
  char mark[20]="";
  {
    Guard gd;
    if (gManualState==1 && millis()-gManualAt<5000) {
      snprintf(mark,sizeof mark,"M|P|%08lx\n",(unsigned long)gManualId);
      gManualState=2;
    }
  }
  if (mark[0]) {
    spotNotify(mark);
  }
}

// Called from loop(): pairing-mode timeout, "Forget phones", and dropping links that never became authorized.
#include "NimBLEBoundedWait.h"
extern volatile uint32_t g_nimbleWaitTimeouts;   // lib/NimBLE-Arduino/src/NimBLEBoundedWait.h
static void relayPoll() {
  { static uint32_t seen = 0; uint32_t n = g_nimbleWaitTimeouts;
    if (n != seen) { dlog("[ble] no reply in %d s (step %c): link ended, reconnecting (%u)", NIMBLE_GATT_WAIT_MS / 1000, gStage ? gStage : '?', (unsigned)n);
      gLkStats.waitEnds += n - seen; seen = n; } }
  { static uint32_t seen = 0; uint32_t n = g_nimbleWaitLost;   // the wait ended because the link was gone (no wake-up came)
    if (n != seen) { dlog("[ble] wait ended with the link gone, no wake-up (step %c, %u so far)", gStage ? gStage : '?', (unsigned)n); seen = n; } }
  static uint32_t last = 0;
  if (millis() - last < 200) return;
  last = millis();
  spotSpeedNotify();
  if (gPairOn && !pairingActive()) pairingClose("timed out");
  if (gPairCloseAt && (int32_t)(millis() - gPairCloseAt) >= 0) {   // a device paired 2.5 s ago: phone or Spotter?
    bool spot = false;
    portENTER_CRITICAL(&gLinkMux);
    PhoneLink* l = linkFind(gPairCloseH);
    spot = l && l->spot;
    portEXIT_CRITICAL(&gLinkMux);
    gPairCloseAt = 0;
    if (spot) dlog("[pair] a Spotter paired; pairing stays open for a phone");
    else pairingClose("phone paired");
  }
  { static uint32_t tRetry = 0;   // not advertising though it should (a start failed while every slot was busy): retry
    if (gAdvWant && gSrv && millis() - tRetry > 2000) {
      tRetry = millis();
      if (!NimBLEDevice::getAdvertising()->isAdvertising() && gSrv->getConnectedCount() < CONFIG_BT_NIMBLE_MAX_CONNECTIONS - 1) {
        gAdv = false; relayAdvStart(); } } }
  // Watchdog: if the BLE task is stuck in a read the detector never answers (seen on an R8), drop the link. Runs on the UI loop because the stuck BLE task can't check itself. Dropping
  // that ends the read and the normal reconnect follows.
  { NimBLEClient* c = gDetCl; static uint32_t tKick = 0;
    uint32_t beat = gBleBeat;
    if (c && beat && (int32_t)(millis() - beat) > 20000 && millis() - tKick > 30000) {
      if (tKick && millis() - tKick < 40000) {             // a second stall within 40 s of the last disconnect
        // Disconnecting didn't free the BLE task (seen on R4 and R8: stuck for 10+ min). Restart; it's back in ~5 s.
        dlog("[ble] still stuck at step %c after disconnect: restarting", gStage ? gStage : '?');
        gLkStats.drops++;                                  // the link it had never got counted by the stuck BLE task
        gracefulRestart("BLE task stuck", true); }
      tKick = millis(); dlog("[ble] detector stopped answering for 20 s (step %c): reconnecting", gStage ? gStage : '?'); detClose(c, "BLE task stuck 20 s"); }
    // No detector linked: nothing to disconnect, so a BLE task stuck in a connect, pairing or discovery is restarted.
    if (lk::downStuck(gLinkEnabled, c != nullptr, beat, millis())) {
      dlog("[ble] BLE task stuck %us at step %c, no link: restarting", (unsigned)((millis() - beat) / 1000), gStage ? gStage : '?');
      gracefulRestart("BLE task stuck (down)", true); } }
  { static bool lastPm = false; static char lastSuf[12] = "";   // pairing mode / test name changed: re-advertise
    static int lastMfr = -1;
    if (gAdvWant && (pairingActive() != lastPm || strcmp(lastSuf, gNameSuffix) || lastMfr != gMfrTest)) {
      lastPm = pairingActive(); strlcpy(lastSuf, gNameSuffix, sizeof lastSuf); lastMfr = gMfrTest; relayAdvStart(); } }
  if (gFindDetReq) {
    // Forget which detector to use (its bond is kept, so switching back is quick) and restart: with nothing saved, the
    // scan links to the first Uniden detector it finds. A detector the display has never paired with must be in BT
    // pairing mode for the first link.
    gFindDetReq = false;
    Preferences p;
    if (p.begin("r8relay", false)) { p.remove("addr"); p.remove("atype"); p.remove("name"); p.end(); }
    dlog("[ble] saved detector cleared: restarting to find a detector");
    gracefulRestart("find detector", true);
  }
  if (gForgetReq) {
    gForgetReq = false;
    int n = 0, gone = 0;
    ble_addr_t a[MAX_BONDS_LIST];
    if (ble_store_util_bonded_peers(a, &n, MAX_BONDS_LIST) == 0)
      for (int i = 0; i < n; i++) if (!isDetectorAddr(a[i])) { ble_gap_unpair(&a[i]); gone++; }   // also drops its link
    bondsRefresh();
    dlog("[relay] forgot %d phone(s); %d bond(s) kept (detector)", gone, gKnownN);
  }
  uint16_t kick[CONFIG_BT_NIMBLE_MAX_CONNECTIONS];
  int nk = 0;
  const bool open = pairingActive();
  portENTER_CRITICAL(&gLinkMux);
  for (auto& l : gLinks) {
    if (!l.used || l.auth) continue;
    const bool late = !open && millis() - l.since > UNAUTH_GRACE_MS;
    const bool kicked = l.kickAt && (int32_t)(millis() - l.kickAt) >= 0;
    if ((late || kicked) && nk < CONFIG_BT_NIMBLE_MAX_CONNECTIONS) { kick[nk++] = l.h; l.kickAt = millis() + 3000; l.since = millis(); }
  }
  portEXIT_CRITICAL(&gLinkMux);
  for (int k = 0; k < nk; k++) {
    dlog("[relay] dropping link %u: not a paired phone", kick[k]);
    ble_gap_terminate(kick[k], BLE_ERR_AUTH_FAIL);
  }
}
static void relayPrintBonds() {
  int n = 0;
  ble_addr_t a[MAX_BONDS_LIST];
  if (ble_store_util_bonded_peers(a, &n, MAX_BONDS_LIST) != 0) n = 0;
  Serial.printf("@BONDS %d (max %d) phones %d pairing %s %ds\n", n, MAX_BONDS_LIST, (int)gPhoneBonds, pairingActive() ? "open" : "closed", pairingSecsLeft());
  for (int i = 0; i < n; i++) Serial.printf("@BOND %s type %d %s\n", addrStr(a[i]).c_str(), a[i].type, isDetectorAddr(a[i]) ? "detector" : "phone");
  portENTER_CRITICAL(&gLinkMux);
  PhoneLink ls[CONFIG_BT_NIMBLE_MAX_CONNECTIONS];
  memcpy(ls, gLinks, sizeof ls);
  portEXIT_CRITICAL(&gLinkMux);
  for (auto& l : ls) if (l.used) Serial.printf("@LINK %u %s auth=%d up %lus\n", l.h, addrStr(l.id).c_str(), l.auth, (unsigned long)((millis() - l.since) / 1000));
}
#endif  // RELAY
#endif  // !DEMO_MODE
