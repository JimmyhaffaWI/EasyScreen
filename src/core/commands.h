// commands.h - the USB console ("!" commands for the PC tool), brightness, and the detector writes the UI queues.
// Part of the core translation unit (see core.h); included after the board UI.
#pragma once
// ------------------------------------------------------------------ USB serial settings commands (used by the PC tool)
// Every command starts with "!" and every reply line starts with "@". Examples: !get  !set bright 3  !set acol 2 4
static void cfgReply() {
  Serial.printf("@CFG bright=%d info=%d layout=%d link=%d acol=", gBrightAuto ? BR_N : gBright, gInfo, gLayout, gLinkEnabled ? 1 : 0);
  for (int i = 0; i < AB_N; i++) Serial.printf("%s%d", i ? "," : "", gArrowCol[i]);
  ui::cfgExtra();                                                 // the board's own settings
  Serial.println();
}
// "aa:bb:cc:dd:ee:ff": exactly 17 characters, hex pairs separated by colons.
static inline bool isBtAddr(const char* s) {
  if (strlen(s) != 17) return false;
  for (int i = 0; i < 17; i++) {
    if (i % 3 == 2 ? s[i] != ':' : !isxdigit((unsigned char)s[i])) return false;
  }
  return true;
}
static bool serialCommand(const char* c) {
  char a[16] = "", k[16] = ""; int x = 0, y = 0;
  if (!strcmp(c, "ver")) {
    Serial.printf("@VER version=" FW_VERSION " build=%s mode=%s board=%s menu=%d\n", FW_BUILD, DEMO_MODE ? "demo" : "real", BOARD_NAME, (int)menuOpen);
    return true;
  }
  if (!strcmp(c, "get")) { cfgReply(); return true; }
  // Read-only speed diagnosis; no BLE requests or detector writes.
  if (!strcmp(c, "speed")) {
    Shared s; { Guard gd; s = g; }
    const bool fresh = s.connected && s.telMs && millis() - s.telMs < 5000;
    const bool rawValid = fresh && s.tel.hasSpeed;
    const bool valid = r8::speedAvailable(rawValid, s.det);
    Serial.printf("@SPEED raw=%d display=%d unit=%s known=%d native=%d pi_mph=%d gps=%d fresh=%d\n",
      rawValid ? s.tel.speed : -1, valid ? r8::displaySpeed(s.tel.speed, s.det) : -1,
      s.det.kmh ? "KM/H" : "MPH", (int)s.det.speedUnitKnown, (int)s.det.speedUsesDetectorUnit,
      r8::relaySpeedMph(s.tel.speed, rawValid, s.det), (int)s.tel.gpsLocked, (int)fresh);
    return true;
  }
  if (!strcmp(c, "list")) {                                       // names for the pickers
    for (int i = 0; i < BR_N; i++) Serial.printf("@B %d %d%%\n", i, BR_PCT[i]);
    if (BOARD_AUTO_DIM) Serial.printf("@B %d Auto\n", BR_N);
    for (int i = 0; i < LY_N; i++) Serial.printf("@L %d %s\n", i, LY_NAME[i]);
    for (int i = 0; i < AC_N; i++) Serial.printf("@C %d %s\n", i, AC_NAME[i]);
    for (int i = 0; i < AB_N; i++) Serial.printf("@A %d %s\n", i, AB_NAME[i]);
    for (int i = 0; i < IB_BASIC; i++) Serial.printf("@I %d %s\n", i, IB_NAME[i]);
    for (int i = 0; i < ui::NPICK; i++) Serial.printf("@I %d %s\n", ui::pickList[i], ui::infoName(ui::pickList[i]));
    Serial.println("@END list");
    return true;
  }
#if BOARD_TOUCH_CAL
  if (!strcmp(c, "calib")) {                                      // touch calibration, started from the PC tool
    Serial.println("@OK calibrating: follow the display (tap the 4 crosses, then Done)");
    ui::calibrate();                                              // runs now, returns when the screen shows Done
    dg::log("[pc] touch calibration run");
    Serial.println("@OK calibration finished");
    return true;
  }
#else
  if (!strcmp(c, "calib")) { Serial.println("@OK not needed: this touch screen is factory calibrated"); return true; }
#endif
#if BOARD_WEB_UPDATE
  if (sscanf(c, "wifi %d", &x) == 1) {                            // Wi-Fi page + firmware update: "!wifi 1" on, "!wifi 0" off
    if (x) { dg::wifiStart(prefs); Serial.printf("@OK wifi on: join " BOARD_WIFI_AP_SSID " (password %s), open http://192.168.4.1/update\n", dg::apPass); }
    else { dg::wifiStop(); Serial.println("@OK wifi off"); }
    return true;
  }
#endif
  if (ui::command(c)) return true;                                // !shot, !shotrows, !touchlog, !ui, !set orient/hud/... (CYD: !calib too)
#if !DEMO_MODE
#if DETECTOR_ESCORT
  if (gEscActive && (!strcmp(c, "cmd BTreqMUTE:1") || !strcmp(c, "cmd BTreqMUTE:0"))) { gEscMuteReq = c[14] == '1' ? 1 : 0; Serial.println("@OK mute, as the button"); return true; }   // the MUTE button's path
#endif
  if (!strncmp(c, "cmd ", 4) && strlen(c + 4) < sizeof gCmdTxt) {   // send a raw command to the detector, e.g. !cmd BTreqSETC:53=5
    strlcpy((char*)gCmdTxt, c + 4, sizeof gCmdTxt); gCmdReq = true; Serial.println("@OK queued"); return true;
  }
  if (!strcmp(c, "settings")) { gSetReq = true; Serial.println("@OK reading settings"); return true; }
  // Connection soak hooks (docs/TECHNICAL.md, Connection reliability). "!pick <addr>": the same path as a picker tap
  // (name and address type from the scan list, else from the detectors linked before). "!drop": close the detector
  // link cleanly, then the display reconnects by itself ([link] drop->connected ... ->ready ...).
  if (!strncmp(c, "pick ", 5) && isBtAddr(c + 5)) {
    const char* a = c + 5;
    if (!lk::addrUsable(a)) { Serial.printf("@ERR pick: %s is a hidden address, use the bonded one (!pick lists them)\n", a); return true; }
    { bool linked; { Guard gd; linked = g.connected; }
      if (linked && !strcasecmp(a, gSavedAddr.c_str())) { Serial.println("@OK already connected"); return true; } }
    char nm[sizeof gPickName] = "";
    { Guard gd;
      strlcpy(gPickAddr, a, sizeof gPickAddr);
      gPickType = (uint8_t)lt::savedAddrType(a, !strcasecmp(a, gSavedAddr.c_str()) ? gSavedType : 0);
      for (int i = 0; i < gPickN; i++) if (!strcasecmp(gPick[i].addr, a)) { strlcpy(gPickAddr, gPick[i].addr, sizeof gPickAddr); strlcpy(nm, gPick[i].name, sizeof nm); gPickType = gPick[i].type; } }
    if (!strchr(nm, '@')) { std::string rn = detNameFor(a); if (!rn.empty()) strlcpy(nm, rn.c_str(), sizeof nm); }   // takes the lock itself
    if (!nm[0] && !strcasecmp(a, gSavedAddr.c_str())) strlcpy(nm, gDetName.c_str(), sizeof nm);
    { Guard gd; strlcpy(gPickName, nm, sizeof gPickName); }
    if (!pickRequest()) { Serial.println("@ERR pick refused"); return true; }
    dlog("[usb] picked detector %s %s", nm[0] ? nm : "(no name)", a);
    Serial.printf("@OK pick %s \"%s\" type %u\n", a, nm, (unsigned)gPickType);
    return true;
  }
  if (!strcmp(c, "drop")) {
    NimBLEClient* cl = gDetCl;
    if (!cl || !cl->isConnected()) { Serial.println("@ERR no detector linked"); return true; }
    dlog("[usb] drop: closing the detector link, reconnecting");
    gCloseWhy = "!drop"; gCloseSent = true;   // a close the BLE task makes meanwhile keeps this reason
    ble_gap_terminate(cl->getConnId(), BLE_ERR_REM_USER_CONN_TERM);
    Serial.println("@OK drop");
    return true;
  }
  if (!strcmp(c, "linkstats clear")) { gLkStats.clear(); Serial.println("@OK linkstats cleared"); return true; }
  if (!strcmp(c, "linkstats")) {           // counted since power-up (kept over resets), times averaged per start kind
    const lk::Stats s = gLkStats;
    Serial.printf("@LINKSTATS boots %u picks %u connects %u ready %u drops %u failconns %u failtries %u waits %u restarts %u\n", (unsigned)s.boots,
                  (unsigned)s.picks, (unsigned)s.connects, (unsigned)s.ready, (unsigned)s.drops, (unsigned)s.failConns, (unsigned)s.failTries,
                  (unsigned)s.waitEnds, (unsigned)s.restarts);
    for (int i = 0; i < lk::Stats::NERR; i++) if (s.errN[i]) Serial.printf("@LINKERR %d %u %s\n", (int)s.errCode[i], (unsigned)s.errN[i], lk::errName(s.errCode[i]));
    for (uint8_t k = 0; k < lk::ST_N; k++) if (s.nRun[k])
      Serial.printf("@LINKTIME %s n %u connected %.1fs ready %.1fs\n", lk::startName(k), (unsigned)s.nRun[k], s.avgConnMs(k) / 1000.0, s.avgReadyMs(k) / 1000.0);
    { bool linked; { Guard gd; linked = g.connected; }
      Serial.printf("@LINKBOOT %s\n", gLkBoot[0] ? gLkBoot : "(no answer yet)");
      Serial.printf("@LINKNOW %s up %lus saved %s\n", linked ? "linked" : "down", (unsigned long)(millis() / 1000), gSavedAddr.empty() ? "-" : gSavedAddr.c_str()); }
    Serial.println("@END linkstats");
    return true;
  }
  if (!strncmp(c, "det ", 4) && isBtAddr(c + 4)) {          // pick the detector by address, e.g. !det aa:bb:cc:dd:ee:ff
    if (!lk::addrUsable(c + 4)) { Serial.println("@ERR det: not an address to connect to"); return true; }
    Preferences p;
    if (p.begin("r8relay", false)) { p.putString("addr", c + 4); p.putUChar("atype", 1); p.putString("name", ""); p.end(); }
    Serial.println("@OK detector set, rebooting"); gracefulRestart("!det", true); return true;
  }
#if TEST_HOOKS
  { int m; if (sscanf(c, "advsr %d", &m) == 1) { gNoScanRsp = !m; gAdvSig.clear(); relayAdvStart(); Serial.printf("@OK advsr %d\n", m); return true; } }
  { int m; if (sscanf(c, "advmfr %d", &m) == 1) { gMfrTest = m; Serial.printf("@OK advmfr %d\n", m); return true; } }
#if DETECTOR_V1
  if (!strncmp(c, "v1mode ", 7)) {               // same as the idle long press: 1 All Bogeys, 2 Logic, 3 Advanced Logic
    int m = atoi(c + 7); if (m < 1 || m > 3) { Serial.println("@ERR v1mode 1|2|3"); return true; }
    gV1ModeReq = m; Serial.println("@OK v1mode"); return true;
  }
  if (!strncmp(c, "v1feed ", 7)) {               // feed raw V1 frames (hex) and ignore the real V1 for 30 s
    strlcpy(gV1Inject, c + 7, sizeof gV1Inject); gV1InjectReq = true; Serial.println("@OK v1feed"); return true;
  }
#endif
  if (!strcmp(c, "stall")) { gTestStall = true; Serial.println("@OK stall"); return true; }
  if (!strcmp(c, "stall down")) { gTestStallDown = true; Serial.println("@OK stall down"); return true; }   // the down watchdog: a restart within about 60 s
#if DETECTOR_ESCORT
  if (!strncmp(c, "escsens ", 8)) { gEscSensReq = atoi(c + 8); Serial.println("@OK escsens"); return true; }   // same path as the long press
  if (!strncmp(c, "escquiet ", 9)) { gEscQuietReq = atoi(c + 9) ? 1 : 0; Serial.println("@OK escquiet"); return true; }   // Cobra Quiet Drive, same path as its tile
  // Cobra settings page paths: !cobraset <hex setting> <value> (verified ones only, e.g. "07 1", "16 6"),
  // !cobraband laser|ka|kasw|multi <1 / 0> (read-modify-write of the band block)
  { unsigned n; int v; if (sscanf(c, "cobraset %x %d", &n, &v) == 2) { gEscSetReq = (int)((n & 0xFF) << 8) | (v & 0xFF); Serial.println("@OK cobraset"); return true; } }
  { char w[8]; int v; if (sscanf(c, "cobraband %7s %d", w, &v) == 2) {
      const int f = !strcmp(w, "laser") ? 1 : !strcmp(w, "ka") ? 2 : !strcmp(w, "kasw") ? 3 : !strcmp(w, "multi") ? 4 : 0;
      if (!f) { Serial.println("@ERR cobraband laser|ka|kasw|multi 1|0"); return true; }
      gEscBandReq = (f << 1) | (v ? 1 : 0); Serial.println("@OK cobraband"); return true; } }
  if (!strncmp(c, "escp ", 5)) { strlcpy(gEscProbe, c + 5, sizeof gEscProbe); gEscProbeReq = true; Serial.println("@OK escp"); return true; }
#endif
  if (!strncmp(c, "relayname", 9)) {             // "!relayname xx" -> R8@xx (test, not saved); "!relayname" = default
    const char* a = c + 9; while (*a == ' ') a++;
    strlcpy(gNameSuffix, a, sizeof gNameSuffix);
    Serial.printf("@OK relay name suffix '%s'\n", gNameSuffix); return true;
  }
#endif
  { int m; if (sscanf(c, "autosw %d", &m) == 1) { gAutoSw = m != 0; Preferences p; if (p.begin("r8relay", false)) { p.putUChar("autosw", gAutoSw); p.end(); } Serial.printf("@OK autosw %d (known detectors %d)\n", (int)gAutoSw, gKDn); return true; } }
  if (!strcmp(c, "finddet")) { gFindDetReq = true; Serial.println("@OK forgetting saved detector, restarting"); return true; }
  if (!strcmp(c, "scan")) { gScanReq = true; Serial.println("@OK scanning 6s"); return true; }
#if DETECTOR_DS1
  // DS1 settings writes with the DS1's own numbers (Radenso's Nexus library), then Setting1 is read again and logged:
  // "!ds1 lsm off" = low speed mute off (BTreqSETC:3=0, 72=0, 79=0), "!ds1 automute off" = BTreqSETC:61=0.
  if (!strcmp(c, "ds1 lsm off") || !strcmp(c, "ds1 automute off")) {
#if DS1_WRITES
    if (!ds1Now() || !g.connected) { Serial.println("@ERR no DS1 linked"); return true; }
    gDs1Op = c[4] == 'l' ? 1 : 2; Serial.printf("@OK %s\n", c);
#else
    Serial.println("@ERR DS1 writes are off (build with -DDS1_WRITES=1)");
#endif
    return true;
  }
#endif
#endif
#if DEMO_MODE
  if (sscanf(c, "demo %d", &x) == 1 && x >= -1 && x < 56) { gDemoPin = x; Serial.printf("@OK demo %d\n", x); return true; }
#endif
#if DEMO_MODE
  if (!strncmp(c, "model ", 6)) { strlcpy(gModelTxt, c + 6, sizeof gModelTxt); gEscActive = escName(gModelTxt); gEscCobra = gEscActive && esc::muteToggles(-1, gModelTxt); gEscGps = esc::gpsFitted(gModelTxt); gEscColorOk = esc::cobraHasColor(gModelTxt); gEscSens = !gEscActive ? -1 : gEscCobra ? 10 : 0; Serial.println("@OK"); return true; }   // demo: status-line model (Escort: shows Auto, Cobra: Extreme)
  if (!strncmp(c, "escfeed", 7)) {               // demo: show Escort packets (hex, F5 framed) through the real Escort parser
    const char* p = c + 7; if (*p == 'm') p++; while (*p == ' ') p++;
    std::vector<uint8_t> b;
    for (; p[0] && p[1]; p += 2) { unsigned x; if (sscanf(p, "%2x", &x) != 1) break; b.push_back((uint8_t)x); }
    esc::Parser ps; esc::Packet pk; int n = 0, al = -1;
    r8::AlertSnapshot snap;
    for (uint8_t x : b) if (ps.feed(x, pk)) { n++; if (esc::alertsFrom(pk, snap)) al = (int)snap.alerts.size(); }
    if (al < 0) { Serial.printf("@ERR escfeed: %d packets, no alert table\n", n); return true; }
    if (c[7] == 'm') for (auto& a : snap.alerts) { a.muted = true; a.muteVal = 2; }   // "!escfeedm ...": as muted on the detector
    gEscDemoSnap = snap; gEscDemo = true;          // the demo feed shows this until "!alert" or the next escfeed
    for (size_t i = 0; i < snap.alerts.size(); i++) Serial.printf("@ALERT %s str %d dir %c raw %s\n", snap.alerts[i].band.c_str(), snap.alerts[i].strength, snap.alerts[i].dir, snap.alerts[i].freqStr.c_str());
    Serial.printf("@OK escfeed %d alerts\n", al); return true;
  }
  if (!strncmp(c, "alert", 5)) { gEscDemo = false; strlcpy(gDemoAlert, c[5] == ' ' ? c + 6 : "", sizeof gDemoAlert); Serial.println("@OK"); return true; }
#endif
  if (!strcmp(c, "pair") || sscanf(c, "pair %d", &x) == 1) {      // phone pairing mode: "!pair" 2 min, "!pair <s>", "!pair 0" ends it
    if (!strcmp(c, "pair")) x = (int)(PAIR_MENU_MS / 1000);
    if (x < 0 || x > 600) { Serial.println("@ERR pair 0..600"); return true; }
    if (x == 0) pairingClose("USB"); else pairingOpen((uint32_t)x * 1000, "USB");
    Serial.printf("@OK pairing %s %ds\n", pairingActive() ? "open" : "closed", pairingSecsLeft());
    return true;
  }
#if !DEMO_MODE                                                    // (the demo builds have no detector bonds; detBondForget is not built there)
  if (!strncmp(c, "forgetdet ", 10) && isBtAddr(c + 10)) {       // remove one detector's pairing (not the current one)
    bool ok = detBondForget(c + 10);
    Serial.printf(ok ? "@OK forgot %s\n" : "@ERR %s is the current detector or not paired\n", c + 10); return true;
  }
#endif
  if (!strcmp(c, "forgetphones")) {                               // delete every phone bond; the detector's stays
    gForgetReq = true;
#if DEMO_MODE
    gForgetReq = false; gPhoneBonds = 0;
#endif
    Serial.println("@OK forgetting phones");
    return true;
  }
#if !DEMO_MODE && RELAY
  if (!strcmp(c, "bonds")) { relayPrintBonds(); return true; }
#endif
#if DRIVE_LOG
  if (!strcmp(c, "drivelog")) { dg::driveDump(); return true; }
  if (!strcmp(c, "drivelog clear")) { dg::driveFlush(true); LittleFS.remove("/drive.old"); LittleFS.remove("/drive.log"); Serial.println("@OK drive log cleared"); return true; }
#endif
  // Restart with a clean disconnect first (gracefulRestart). A soak test of the abrupt case uses esptool's hard reset instead.
  if (!strcmp(c, "reboot")) { Serial.println("@OK rebooting"); gracefulRestart("!reboot", true); return true; }
  // Per-frame trace (Escort rx / pkt lines) on USB only, never persisted. Off at boot.
  if (!strcmp(c, "trace on") || !strcmp(c, "trace off")) { gTrace = c[7] == 'n'; Serial.printf("@OK trace %s\n", gTrace ? "on" : "off"); return true; }
  if (!strcmp(c, "clearlog")) { dg::rCount = 0; memset(dg::rLog, 0, sizeof dg::rLog); dg::log("[diag] log cleared from PC"); Serial.println("@OK"); return true; }
  if (sscanf(c, "set %15s %d %d", k, &x, &y) >= 2) {
    bool ok = true;
    if (!strcmp(k, "bright") && BOARD_AUTO_DIM && x == BR_N) {
      gBrightAuto = true; prefs.putBool("bauto", true); applyBrightness();
    }
    else if (!strcmp(k, "bright") && x >= 0 && x < BR_N) {
      gBrightAuto = false; prefs.putBool("bauto", false);
      gBright = x; gBrightPct = BR_PCT[x]; prefs.putUChar("bright", (uint8_t)gBright);
#if BOARD_BRIGHT_SLIDER
      prefs.putUChar("bpct", (uint8_t)gBrightPct);
#endif
      applyBrightness();
    }
    else if (!strcmp(k, "info") && x >= 0 && x < IB_N + NBRANDS) { gInfo = x; prefs.putUChar("ibox", (uint8_t)gInfo); }
    else if (!strcmp(k, "layout") && x >= 0 && x < LY_N) {
      gLayout = x; prefs.putUChar("layout", (uint8_t)gLayout);
      ui::setLayout(x);                  // 0 landscape, 1 landscape flipped, 2 HUD, 3 HUD flipped (the same on every board)
    }
    else if (!strcmp(k, "link") && (x == 0 || x == 1)) setLinkEnabled(x == 1);
    else if (!strcmp(k, "acol") && x >= 0 && x < AB_N && y >= 0 && y <= (x == AB_CLEAR ? AC_N : AC_N - 1)) {
      gArrowCol[x] = (uint8_t)y; prefs.putBytes("acol", gArrowCol, AB_N);
      ui::requestRebuild();
    }
    else ok = false;
    if (!ok) { Serial.println("@ERR bad value"); return true; }
    needFull = true; menuDirty = true;
    dg::log("[pc] set %s %d %d", k, x, y);
    Serial.println("@OK"); cfgReply();
    return true;
  }
  (void)a;
  return false;
}

static void applyBrightness() {
#if !BOARD_BRIGHT_SLIDER
  gBrightPct = BR_PCT[gBright];                       // stepped brightness: the percentage follows the step
  if (gBrightAuto) gBrightPct = gAutoPct;
#endif
  ui::setBrightness((uint8_t)((uint32_t)gBrightPct * 255 / 100));
}

// On-screen MUTE / LOCK OUT. Writes reach the detector only when built with -DUI_DETECTOR_WRITES=1; otherwise the
// command is logged and nothing is sent.
#ifndef UI_DETECTOR_WRITES
#define UI_DETECTOR_WRITES 0
#endif
static void queueDetectorCommand(const char* c) {
#if DETECTOR_V1 && !DEMO_MODE
  if (gV1Active) {          // Valentine One: only mute exists; lock-out and the Uniden commands do not apply
    if (!strncmp(c, "BTreqMUTE:1", 11)) gV1MuteReq = 1;
    else if (!strncmp(c, "BTreqMUTE:0", 11)) gV1MuteReq = 0;
    return;
  }
#endif
#if DETECTOR_ESCORT && !DEMO_MODE
  if (gEscActive) {         // Escort: mute (its own F5 packet), Cobra lock-out and unlock; the Uniden commands are not mapped
    if (!strncmp(c, "BTreqMUTE:1", 11)) gEscMuteReq = 1;
    else if (!strncmp(c, "BTreqMUTE:0", 11)) gEscMuteReq = 0;
    else if (!strncmp(c, "ESCreqLOCK:1", 12)) gEscLockReq = 1;
    else if (!strncmp(c, "ESCreqLOCK:0", 12)) gEscLockReq = 0;
    else dlog("[ui] Escort: %s not sent (not mapped)", c);
    return;
  }
#endif
#if UI_DETECTOR_WRITES && !DEMO_MODE
  // DS1: mute and lock-out use the Uniden commands (same module; its alerts carry the same mute field). Settings
  // writes stay off (different setting numbers) unless -DDS1_WRITES=1.
  if (ds1Now() && !DS1_WRITES && strncmp(c, "BTreqMUTE", 9) && strncmp(c, "BTreqMMEM", 9)) { dlog("[ui] DS1: %s not sent (DS1_WRITES=0)", c); return; }
  if (gCmdReq) { dlog("[ui] busy, dropped %s", c); return; }
  strlcpy((char*)gCmdTxt, c, sizeof gCmdTxt);
  gCmdMs = millis();
  gCmdReq = true;
  dlog("[ui] queued %s", c);
#else
  dlog("[ui] would send %s (UI_DETECTOR_WRITES=0)", c);
#endif
}

// Detector settings writes (BTreqSETC) are always allowed from the UI: the format is verified on hardware and the
// change is visible on the detector itself. MUTE / LOCK OUT stay behind UI_DETECTOR_WRITES until tested.
static void queueDetectorSetting(int idx, int val) {
#if !DEMO_MODE
  if (gV1Active) return;                      // no settings writes on a Valentine One
  if (gEscActive) { dlog("[ui] Escort: setting %d not sent (Escort settings not mapped)", idx); return; }
  // Never a Uniden setting number to a DS1 (its layout differs). DS1 settings go through "!ds1 ..." (DS1_WRITES).
  if (ds1Now()) { dlog("[ui] DS1: setting %d not sent (Uniden setting number)", idx); return; }
  if (gCmdReq) { dlog("[ui] busy, dropped setting %d", idx); return; }
  snprintf((char*)gCmdTxt, sizeof gCmdTxt, "BTreqSETC:%d=%d", idx, val);
  gCmdMs = millis();
  gCmdReq = true;
  dlog("[ui] queued %s", (const char*)gCmdTxt);
#endif
}
