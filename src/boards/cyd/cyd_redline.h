// cyd_redline.h - the "Redline" theme of the CYD, laid out like the display strip of an Escort Redline 360: a red speed box,
// a big number box, a round band badge and a stack of vertical signal bars in one panel across the middle of the screen,
// plus four red direction arrows around it (top middle = front, bottom middle = rear, left and right middle = side).
// Drawn with the shared bitmap-font helpers (Fnt / textBox / tile / paintButtons), like the default CYD look.
// Compiled only with -DCYD_REDLINE=1 (envs cyd_redline, cyd_redline_demo). Included by cyd_ui.h, which uses redlineIdle()
// and redlineAlert() instead of idleScreen() and alertScreen(). Everything else (menus, picker, pairing, Wi-Fi update,
// touch calibration, layouts, MUTE / LOCK OUT) is the same code as the default CYD build.
//
// Layout (320 x 240, landscape): status bar y 0..29 (shared), top arrow y 32..56, panel x 30..290 y 64..152, status line
// y 154..172, bottom arrow y 174..198, buttons y 200..239 (shared). Left / right arrows sit at x 2..26 / 294..318 beside
// the panel. Arrows: a detector reports Front / Side / Rear only (never which side), so Side lights both side arrows.
// Detectors without arrows (R4 / R4W, DS1: no direction in their alerts) show no arrows at all.
#pragma once

static const uint16_t RL_RED = RGB(235, 28, 28), RL_DKRED = RGB(92, 14, 14), RL_OFF = RGB(48, 12, 12), RL_FRAME = RGB(70, 70, 70);

// Does the linked detector show direction arrows? R4 / R4W and the DS1 send no direction; an alert that does carry one
// turns the arrows on anyway (a model we don't know yet).
static bool gRlSawDir = false;
static bool rlHasArrows() {
  static char last[sizeof gModelTxt] = "";
  if (strcmp(last, gModelTxt)) { strlcpy(last, gModelTxt, sizeof last); gRlSawDir = false; }   // another detector: decide again
  if (gRlSawDir) return true;
  if (ds1Now()) return false;
  if ((gModelTxt[0] == 'R' || gModelTxt[0] == 'r') && gModelTxt[1] == '4') return false;
  return true;
}

static void rlArrows(char dir, bool show, uint16_t on) {
  const uint16_t off = show ? RL_OFF : K_BLACK;
  const uint16_t t = dir == 'F' ? on : off, b = dir == 'R' ? on : off, s = dir == 'S' ? on : off;
  tft.fillTriangle(160, 32, 136, 56, 184, 56, t);         // top middle: front
  tft.fillTriangle(160, 198, 136, 174, 184, 174, b);      // bottom middle: rear
  tft.fillTriangle(2, 108, 26, 84, 26, 132, s);           // left middle: side
  tft.fillTriangle(318, 108, 294, 84, 294, 132, s);       // right middle: side
}

// ------------------------------------------------------------------ the panel
static const int RL_PX = 30, RL_PY = 64, RL_PW = 260, RL_PH = 88;
static const int RL_SX = 36, RL_SW = 62;                  // speed box
static const int RL_NX = 102, RL_NW = 88;                 // number box
static const int RL_BCX = 219, RL_BCY = 108, RL_BR = 25;  // band badge
static const int RL_GX = 251, RL_GY = 72, RL_GH = 72;     // signal bars (8 x 3 px, 1 px apart)
static const int RL_BY = 70, RL_BH = 76;                  // box tops / heights

static void rlPanel() {
  if (!chg(10, "panel")) return;
  tft.fillRect(RL_PX, RL_PY, RL_PW, RL_PH, K_BLACK);
  frameBox(RL_PX, RL_PY, RL_PW, RL_PH, 14, 2, RL_FRAME);
  ck[3][0] = ck[4][0] = ck[5][0] = ck[6][0] = 0;          // everything inside repaints over the fresh panel
}
static void rlSpeed(const char* num, const char* unit, uint16_t fill) {
  tft.fillRoundRect(RL_SX, RL_BY, RL_SW, RL_BH, 6, fill);
  static const Fnt* const N[] = {&FB18, &FB12, &FB9};
  textBox(RL_SX + 2, RL_BY + 6, RL_SW - 4, 44, num, K_WHITE, N, 3, MC_DATUM, fill);
  textBox(RL_SX + 2, RL_BY + 50, RL_SW - 4, 20, unit, K_WHITE, L_TINY, 3, MC_DATUM, fill);
}
static void rlNumber(const char* s, uint16_t col, uint16_t fill) {
  tft.fillRoundRect(RL_NX, RL_BY, RL_NW, RL_BH, 6, fill);
  static const Fnt* const N[] = {&FB24, &FB18, &FB12, &FB9};
  textBox(RL_NX + 3, RL_BY + 8, RL_NW - 6, RL_BH - 16, s, col, N, 4, MC_DATUM, fill);
}
static void rlBadge(const char* s, uint16_t ring, uint16_t txt) {
  tft.fillCircle(RL_BCX, RL_BCY, RL_BR, K_BLACK);
  tft.drawCircle(RL_BCX, RL_BCY, RL_BR, ring); tft.drawCircle(RL_BCX, RL_BCY, RL_BR - 1, ring); tft.drawCircle(RL_BCX, RL_BCY, RL_BR - 2, ring);
  if (!s[0]) return;
  static const Fnt* const N[] = {&FB12, &FB9, &F2};
  char t[8]; strlcpy(t, s, sizeof t);
  const Fnt& f = pick(t, 2 * RL_BR - 12, N, 3);
  cut(t, f, 2 * RL_BR - 12);
  drawT(t, RL_BCX, RL_BCY, MC_DATUM, txt, f);
}
static void rlBars(int n, uint16_t on) {
  for (int i = 0; i < 8; i++) tft.fillRect(RL_GX + i * 4, RL_GY, 3, RL_GH, i < n ? on : RL_OFF);
}
static void rlStatus(const char* s, uint16_t col) { textBox(40, 154, 240, 19, s, col, L_TINY, 3); }

static void rlMenuBtn(uint16_t acc) {
  const int MBX = 320 - 46, MBY = 1, MBW = 42, MBH = 28;
  if (chg(1, "menubtn")) hitAdd(MBX, MBY, MBW, MBH, A_MENU);
  char mk[24]; snprintf(mk, sizeof mk, "mb%u", (unsigned)acc);
  if (chg(9, mk)) { tile(MBX, MBY, MBW, MBH, dim565(acc, 75), false, 2); menuIcon(MBX, MBY, MBW, MBH, K_WHITE); }
}
static void rlSpeedOf(const View& v, const r8::DetSettings& d, char* num, char* unit) {
  if (v.connected && v.hasSpeed) snprintf(num, 8, "%d", d.kmh ? (int)lroundf(v.speed * 1.609344f) : v.speed); else strcpy(num, "--");
  strcpy(unit, d.kmh ? "KM/H" : "MPH");
}

// ------------------------------------------------------------------ idle
static void redlineIdle(const View& v, const Snap& s) {
  const r8::DetSettings& d = s.det;
  const uint16_t acc = u565(accentRGB(d));
  statusBar(v, 320 - 46 - 22, acc);
  rlMenuBtn(acc);
  const bool arrows = rlHasArrows();
  char key[80];
  snprintf(key, sizeof key, "N|%d", (int)arrows);
  if (chg(2, key)) rlArrows('N', arrows, RL_RED);
  rlPanel();

  char num[8], unit[8]; rlSpeedOf(v, d, num, unit);
  snprintf(key, sizeof key, "%s|%s", num, unit);
  if (chg(4, key)) rlSpeed(num, unit, RL_RED);

  // number box: the detector's sensitivity mode word while linked, else blank
  char mode[16] = "";
  const bool linked = v.connected && v.mode != M_NODATA;
  if (linked && !(d.displayMode == r8::DM_SCAN || d.displayMode == r8::DM_TIME || ds1Now())) snprintf(mode, sizeof mode, "%s", r8::CITY_NAMES[d.cityMode & 3]);
  snprintf(key, sizeof key, "m%s", mode);
  if (chg(5, key)) rlNumber(mode, K_WHITE, RL_DKRED);
  if (chg(3, "badge_idle")) rlBadge("", RL_OFF, K_GREY);
  if (chg(6, "bars0")) rlBars(0, RL_RED);

  char sub[48] = "";
  if (!v.linkOn) strcpy(sub, "Radar Link is off (menu)");
  else if (!v.connected) strcpy(sub, "Searching...");
  else if (v.mode == M_NODATA) strcpy(sub, "No data");
  else if (pairingActive() && !::gShot) { int ps = pairingSecsLeft(); snprintf(sub, sizeof sub, "Pairing %d:%02d: connect phone", ps / 60, ps % 60); }
  else strcpy(sub, "Scanning");
  if (chg(8, sub)) rlStatus(sub, K_GREY);
}

// ------------------------------------------------------------------ alert (and camera)
static void redlineAlert(const View& v, const Snap& s) {
  const r8::DetSettings& d = s.det;
  const uint16_t acc = u565(accentRGB(d));
  statusBar(v, 320 - 46 - 22, acc);
  rlMenuBtn(acc);
  if (gAlertBtns != btnsOn) { btnsOn = gAlertBtns; ck[7][0] = 0; }
  rlPanel();
  char key[96];
  char num[8], unit[8]; rlSpeedOf(v, d, num, unit);

  if (v.mode == M_CAM) {
    snprintf(key, sizeof key, "N|%d", (int)rlHasArrows());
    if (chg(2, key)) rlArrows('N', rlHasArrows(), RL_RED);
    snprintf(key, sizeof key, "%s|%s", num, unit);
    if (chg(4, key)) rlSpeed(num, unit, RL_RED);
    char b[16] = "";
    if (v.camDist >= 0) snprintf(b, sizeof b, "%dft", v.camDist);
    snprintf(key, sizeof key, "c%s", b);
    if (chg(5, key)) rlNumber(b, K_WHITE, RL_DKRED);
    snprintf(key, sizeof key, "cam%s", v.camKind.c_str());
    if (chg(3, key)) rlBadge(v.camKind == "REDLIGHT" ? "RLC" : "CAM", RL_RED, K_WHITE);
    if (chg(6, "bars0")) rlBars(0, RL_RED);
    char lim[24] = "";
    if (v.camLimit > 0) snprintf(lim, sizeof lim, "SPEED LIMIT %d", v.camLimit);
    if (chg(8, lim)) rlStatus(lim, K_WHITE);
    strcpy(muteCmd, "BTreqMUTE:1"); lockCmd[0] = 0;
    if (chg(7, gAlertBtns ? "cam" : "camoff")) paintButtons(false, "MUTE", "", acc, false, acc);
    return;
  }

  const int p = r8::primaryAlert(s.alerts);
  if (p < 0) return;
  const r8::Alert& a = s.alerts.alerts[p];
  const r8::BandGrp bg = r8::bandGroup(a.band);
  if (a.dir == 'F' || a.dir == 'S' || a.dir == 'R') gRlSawDir = true;
  const bool lockedOut = a.muteVal == 3 || a.muteVal == 4;
  const bool muted = a.muteVal >= 2 && a.muteVal <= 6;
  const uint16_t red = lockedOut ? K_LOCK : muted ? dim565(RL_RED, 45) : RL_RED;
  const uint16_t txt = (lockedOut || muted) ? RGB(170, 170, 170) : K_WHITE;

  const bool arrows = rlHasArrows();
  snprintf(key, sizeof key, "%c|%d|%u", a.dir, (int)arrows, (unsigned)red);
  if (chg(2, key)) rlArrows(arrows ? a.dir : 'N', arrows, red);

  snprintf(key, sizeof key, "%s|%s|%u", num, unit, (unsigned)red);
  if (chg(4, key)) rlSpeed(num, unit, red);

  // number box: the frequency (34.700), or LASER
  char f[24] = "";
  if (a.hasFreq) snprintf(f, sizeof f, "%.3f", a.freqGhz);
  else if (bg == r8::BG_LASER) strcpy(f, "LASER");
  snprintf(key, sizeof key, "%s|%u|%u", f, (unsigned)txt, (unsigned)red);
  if (chg(5, key)) rlNumber(f, txt, lockedOut ? RGB(45, 45, 45) : muted ? dim565(RL_DKRED, 60) : RL_DKRED);

  // band badge: Ka / K / X / L (laser) / POP / MR
  std::string bn = r8::prettyBand(a.band);
  if (bg == r8::BG_LASER) bn = "L";
  else if (bg == r8::BG_GATSO) bn = "CAM";
  else if (bn == "K POP" || bn == "Ka POP") bn = "POP";
  else if (bn.size() > 3) bn = bn.substr(0, 3);
  snprintf(key, sizeof key, "%s|%u", bn.c_str(), (unsigned)red);
  if (chg(3, key)) rlBadge(bn.c_str(), red, txt);

  snprintf(key, sizeof key, "%d|%u", a.strength, (unsigned)red);
  if (chg(6, key)) rlBars(a.strength, red);

  // status line: laser gun, mute state, more alerts
  static const char* const guns[20] = {"Generic laser", "LTI 20/20", "Stalker", "RIEGL", "Laser Ally", "Kustom", "Atlanta",
      "Laveg", "SL700", "SCS-102", "TraffiPat", "Truspeed S", "Stealth", "TruCam", "XLR", "DragonEye",
      "DragonEye", "PoliScan", "Traffistar S350", "Vitronic PoliScan"};
  char st[48] = "";
  if (bg == r8::BG_LASER && d.laserGunId && a.laserId >= 0 && a.laserId < 20) strlcpy(st, guns[a.laserId], sizeof st);
  const char* mn = muteName(a.muteVal);
  if (mn[0]) { if (st[0]) strlcat(st, "  -  ", sizeof st); strlcat(st, mn, sizeof st); }
  if (v.extraAlerts > 0) { char t[16]; snprintf(t, sizeof t, "%s+%d more", st[0] ? "   " : "", v.extraAlerts); strlcat(st, t, sizeof st); }
  snprintf(key, sizeof key, "%s|%d", st, (int)lockedOut);
  if (chg(8, key)) rlStatus(st, lockedOut ? K_LOCK : K_GREY);

  bool isMuted = muteObserve(a, false);
  if (gMutePend >= 0) {
    if ((gMutePend == 1) == isMuted || millis() - gMutePendMs > 8000) gMutePend = -1; else isMuted = gMutePend == 1;
  }
  strcpy(muteCmd, isMuted ? "BTreqMUTE:0" : "BTreqMUTE:1");
  const bool locked = lockedOut;
  const bool lockable = r8::canLockOut(d, a.band) || locked;
  std::string code = lockable ? r8::lockoutCode(a.band, a.freqStr) : std::string();
  if (!code.empty()) snprintf(lockCmd, sizeof lockCmd, "BTreqMMEM:%d,%s", locked ? 0 : 1, code.c_str()); else lockCmd[0] = 0;
  const char* mt = isMuted ? "UNMUTE" : "MUTE";
  const bool showLock = !code.empty();
  snprintf(key, sizeof key, "%s|%d|%d|%s|%u|%d|%d", mt, (int)showLock, (int)locked, lockCmd, (unsigned)acc, (int)gAlertBtns, (int)isMuted);
  if (chg(7, key)) paintButtons(showLock, mt, locked ? "UNLOCK" : "LOCK OUT", acc, isMuted, acc);
}
