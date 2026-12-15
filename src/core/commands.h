// commands.h - the USB console ("!" commands for the PC tool), brightness, and the detector writes the UI queues.
// Part of the core translation unit (see core.h); included after the board UI.
#pragma once
// ------------------------------------------------------------------ USB serial settings commands (used by the PC tool)
// Every command starts with "!" and every reply line starts with "@". Examples: !get  !set bright 3  !set acol 2 4
static void cfgReply() {
  Serial.printf("@CFG bright=%d info=%d layout=%d link=%d acol=", gBright, gInfo, gLayout, gLinkEnabled ? 1 : 0);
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
  if (!strcmp(c, "list")) {                                       // names for the pickers
    for (int i = 0; i < BR_N; i++) Serial.printf("@B %d %d%%\n", i, BR_PCT[i]);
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
    if (x) { dg::wifiStart(prefs); Serial.println("@OK wifi on: join " BOARD_WIFI_AP_SSID " (password " BOARD_WIFI_AP_PASS "), open http://192.168.4.1/update"); }
    else { dg::wifiStop(); Serial.println("@OK wifi off"); }
    return true;
  }
#endif
  if (ui::command(c)) return true;                                // !shot, !shotrows, !touchlog, !ui, !set orient/hud/... (CYD: !calib too)
#if !DEMO_MODE
  if (!strncmp(c, "cmd ", 4) && strlen(c + 4) < sizeof gCmdTxt) {   // send a raw command to the detector, e.g. !cmd BTreqSETC:53=5
    strlcpy((char*)gCmdTxt, c + 4, sizeof gCmdTxt); gCmdReq = true; Serial.println("@OK queued"); return true;
  }
  if (!strcmp(c, "settings")) { gSetReq = true; Serial.println("@OK reading settings"); return true; }
  if (!strncmp(c, "det ", 4) && isBtAddr(c + 4)) {          // pick the detector by address, e.g. !det aa:bb:cc:dd:ee:ff
    Preferences p;
    if (p.begin("r8relay", false)) { p.putString("addr", c + 4); p.putUChar("atype", 1); p.putString("name", ""); p.end(); }
    Serial.println("@OK detector set, rebooting"); Serial.flush(); delay(100); ESP.restart(); return true;
  }
#if TEST_HOOKS
  { int m; if (sscanf(c, "advsr %d", &m) == 1) { gNoScanRsp = !m; gAdvSig.clear(); relayAdvStart(); Serial.printf("@OK advsr %d\n", m); return true; } }
  { int m; if (sscanf(c, "advmfr %d", &m) == 1) { gMfrTest = m; Serial.printf("@OK advmfr %d\n", m); return true; } }
#if DETECTOR_V1
  if (!strncmp(c, "v1feed ", 7)) {               // feed raw V1 frames (hex) and ignore the real V1 for 30 s
    strlcpy(gV1Inject, c + 7, sizeof gV1Inject); gV1InjectReq = true; Serial.println("@OK v1feed"); return true;
  }
#endif
  if (!strcmp(c, "stall")) { gTestStall = true; Serial.println("@OK stall"); return true; }
  if (!strncmp(c, "relayname", 9)) {             // "!relayname xx" -> R8@xx (test, not saved); "!relayname" = default
    const char* a = c + 9; while (*a == ' ') a++;
    strlcpy(gNameSuffix, a, sizeof gNameSuffix);
    Serial.printf("@OK relay name suffix '%s'\n", gNameSuffix); return true;
  }
#endif
  { int m; if (sscanf(c, "autosw %d", &m) == 1) { gAutoSw = m != 0; Preferences p; if (p.begin("r8relay", false)) { p.putUChar("autosw", gAutoSw); p.end(); } Serial.printf("@OK autosw %d (known detectors %d)\n", (int)gAutoSw, gKDn); return true; } }
  if (!strcmp(c, "finddet")) { gFindDetReq = true; Serial.println("@OK forgetting saved detector, restarting"); return true; }
  if (!strcmp(c, "scan")) { gScanReq = true; Serial.println("@OK scanning 6s"); return true; }
#endif
#if DEMO_MODE
  if (sscanf(c, "demo %d", &x) == 1 && x >= -1 && x < 56) { gDemoPin = x; Serial.printf("@OK demo %d\n", x); return true; }
#endif
#if DEMO_MODE
  if (!strncmp(c, "alert", 5)) { strlcpy(gDemoAlert, c[5] == ' ' ? c + 6 : "", sizeof gDemoAlert); Serial.println("@OK"); return true; }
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
  if (!strcmp(c, "spotride") || !strcmp(c, "spotride clear")) {      // Spotter devices learned as riding in our car
    if (c[8]) { spotRideClear(); Serial.println("@OK spotride cleared"); return true; }
    Guard gd;
    Serial.printf("@SPOTRIDE %d", gRideN);
    for (int i = 0; i < gRideN; i++) Serial.printf(" %s", gRide[i]);
    Serial.println();
    return true;
  }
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
  if (!strcmp(c, "reboot")) { Serial.println("@OK rebooting"); Serial.flush(); delay(100); ESP.restart(); return true; }
  if (!strcmp(c, "clearlog")) { dg::rCount = 0; memset(dg::rLog, 0, sizeof dg::rLog); dg::log("[diag] log cleared from PC"); Serial.println("@OK"); return true; }
  if (sscanf(c, "set %15s %d %d", k, &x, &y) >= 2) {
    bool ok = true;
    if (!strcmp(k, "bright") && x >= 0 && x < BR_N) {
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
  if (ds1Now() && !DS1_WRITES) { dlog("[ui] DS1: setting %d not sent (DS1_WRITES=0)", idx); return; }
  if (gCmdReq) { dlog("[ui] busy, dropped setting %d", idx); return; }
  snprintf((char*)gCmdTxt, sizeof gCmdTxt, "BTreqSETC:%d=%d", idx, val);
  gCmdMs = millis();
  gCmdReq = true;
  dlog("[ui] queued %s", (const char*)gCmdTxt);
#endif
}
