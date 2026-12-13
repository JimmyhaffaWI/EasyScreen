// cyd_redline.h - the "Redline" theme of the CYD: modelled on the layout of a visor-mount Escort-style detector (a round
// band badge in the middle, a horizontal signal bar under it, and four corner lights for directional threat), drawn with
// the shared bitmap-font helpers (same Fnt / textBox / tile / paintButtons system as the default CYD look).
// Compiled only with -DCYD_REDLINE=1 (envs cyd_redline, cyd_redline_demo). Included by cyd_ui.h, which uses redlineIdle()
// and redlineAlert() instead of idleScreen() and alertScreen(). Everything else (menus, picker, pairing, Wi-Fi update,
// touch calibration, layouts, Info Box logos/brands, MUTE / LOCK OUT) is the same code as the default CYD build.
//
// Layout (320 x 240, landscape): corner wedges sit in the band between the status bar (y < TOP_H) and the button row
// (y >= BTN_Y), so they never cover the status text or the menu button; centre content (badge, text, bar) stays inside
// x 70..250 so it never runs under a wedge. Corner lights: the detector reports direction as Front / Side / Rear only
// (never left vs. right), so a threat lights the two top corners for Front, the two bottom corners for Rear, and all
// four for Side.
#pragma once

static const uint16_t RL_UNLIT = RGB(40, 14, 14);   // a corner's resting (unlit) colour
static const int RL_CW = 54;                        // corner wedge size

static void rlCorners(char dir, uint16_t on) {
  const uint16_t top = (dir == 'F' || dir == 'S') ? on : RL_UNLIT;
  const uint16_t bot = (dir == 'R' || dir == 'S') ? on : RL_UNLIT;
  tft.fillTriangle(0, TOP_H, RL_CW, TOP_H, 0, TOP_H + RL_CW, top);
  tft.fillTriangle(320, TOP_H, 320 - RL_CW, TOP_H, 320, TOP_H + RL_CW, top);
  tft.fillTriangle(0, BTN_Y, RL_CW, BTN_Y, 0, BTN_Y - RL_CW, bot);
  tft.fillTriangle(320, BTN_Y, 320 - RL_CW, BTN_Y, 320, BTN_Y - RL_CW, bot);
}

// Centre band badge: a filled ring with the band name in the middle (blank while idle).
static const int RL_CX = 160, RL_CY = 92, RL_R = 50;
static void rlBadge(const char* label, uint16_t col, bool lit) {
  tft.fillCircle(RL_CX, RL_CY, RL_R, lit ? dim565(col, 22) : K_TILE);
  tft.drawCircle(RL_CX, RL_CY, RL_R, col); tft.drawCircle(RL_CX, RL_CY, RL_R - 1, col);
  if (!label[0]) return;
  static const Fnt* const L_BADGE[] = {&FB24, &FB18, &FB12, &FB9};
  char t[24]; strlcpy(t, label, sizeof t);
  const Fnt& f = pick(t, 2 * (RL_R - 12), L_BADGE, 4, 2 * (RL_R - 12));
  cut(t, f, 2 * (RL_R - 12));
  drawT(t, RL_CX, RL_CY, MC_DATUM, lit ? K_WHITE : K_GREY, f);   // drawn straight onto the circle just filled above, no box clear
}

static void rlMenuBtn(uint16_t acc) {
  const int MBX = 320 - 46, MBY = 1, MBW = 42, MBH = 28;
  if (chg(1, "menubtn")) hitAdd(MBX, MBY, MBW, MBH, A_MENU);
  char mk[24]; snprintf(mk, sizeof mk, "mb%u", (unsigned)acc);
  if (chg(9, mk)) { tile(MBX, MBY, MBW, MBH, dim565(acc, 75), false, 2); menuIcon(MBX, MBY, MBW, MBH, K_WHITE); }
}

// ------------------------------------------------------------------ idle
static void redlineIdle(const View& v, const Snap& s) {
  const r8::DetSettings& d = s.det;
  const uint16_t acc = u565(accentRGB(d));
  statusBar(v, 320 - 46 - 22, acc);
  if (chg(2, "corners_off")) rlCorners('N', RL_UNLIT);
  rlMenuBtn(acc);
  if (chg(3, "badge_off")) rlBadge("", K_TILE, false);

  char sub[48] = "";
  if (!v.linkOn) strcpy(sub, "Radar Link is off (menu)");
  else if (!v.connected) strcpy(sub, "Searching...");
  else if (v.mode == M_NODATA) strcpy(sub, "No data");
  else if (d.displayMode == r8::DM_SCAN || d.displayMode == r8::DM_TIME || ds1Now()) strcpy(sub, "Scanning");
  else snprintf(sub, sizeof sub, "%s", r8::CITY_NAMES[d.cityMode & 3]);
  if (v.connected && v.hasSpeed) { char t[16]; snprintf(t, sizeof t, "  %d MPH", v.speed); strlcat(sub, t, sizeof sub); }
  char key[80]; snprintf(key, sizeof key, "%s|%u", sub, (unsigned)acc);
  if (chg(5, key)) textBox(70, 150, 180, 28, sub, acc, L_SM, 3);
  if (chg(8, "nobar")) tft.fillRect(70, 180, 180, 12, K_BLACK);   // nothing at idle where the strength bar sits on an alert
}

// ------------------------------------------------------------------ alert (and camera)
static void redlineAlert(const View& v, const Snap& s) {
  const r8::DetSettings& d = s.det;
  const uint16_t acc = u565(accentRGB(d));
  statusBar(v, 320 - 46 - 22, acc);
  if (gAlertBtns != btnsOn) { btnsOn = gAlertBtns; ck[7][0] = 0; }

  if (v.mode == M_CAM) {
    const uint16_t cc = u565(arrowRGB(d, r8::BG_GATSO, 'F'));
    const char* k = v.camKind == "REDLIGHT" ? "R/L" : "CAM";
    if (chg(2, "corners_off_cam")) rlCorners('N', RL_UNLIT);
    rlMenuBtn(acc);
    char key[64]; snprintf(key, sizeof key, "%s|%u", k, (unsigned)cc);
    if (chg(3, key)) rlBadge(k, cc, true);
    char b[32] = "";
    if (v.camDist >= 0) snprintf(b, sizeof b, "%d ft", v.camDist);
    if (v.camLimit > 0) { char l2[16]; snprintf(l2, sizeof l2, "  LIMIT %d", v.camLimit); strlcat(b, l2, sizeof b); }
    if (chg(5, b)) textBox(70, 150, 180, 28, b, K_WHITE, L_SM, 3);
    if (chg(8, "nobar_cam")) tft.fillRect(70, 180, 180, 12, K_BLACK);
    strcpy(muteCmd, "BTreqMUTE:1"); lockCmd[0] = 0;
    if (chg(7, gAlertBtns ? "cam" : "camoff")) paintButtons(false, "MUTE", "", acc, false, acc);
    return;
  }

  const int p = r8::primaryAlert(s.alerts);
  if (p < 0) return;
  const r8::Alert& a = s.alerts.alerts[p];
  const r8::BandGrp bg = r8::bandGroup(a.band);
  const bool lockedOut = a.muteVal == 3 || a.muteVal == 4;
  const bool muted = a.muteVal >= 2 && a.muteVal <= 6;
  const uint16_t badge565 = lockedOut ? K_LOCK : muted ? dim565(u565(bandRGB(d, bg, a.dir, a.strength)), 55) : u565(bandRGB(d, bg, a.dir, a.strength));
  const uint16_t litC = lockedOut ? K_LOCK : muted ? dim565(acc, 45) : acc;   // corner lights follow the detector's own colour, like the rest of the app

  char key[80];
  snprintf(key, sizeof key, "%c|%u", a.dir, (unsigned)litC);
  if (chg(2, key)) rlCorners(a.dir, litC);
  rlMenuBtn(acc);

  std::string bn = r8::prettyBand(a.band);
  if (bg == r8::BG_GATSO) bn = "GATSO";
  snprintf(key, sizeof key, "%s|%u|%d", bn.c_str(), (unsigned)badge565, (int)lockedOut);
  if (chg(3, key)) rlBadge(bn.c_str(), badge565, true);

  char f[24] = "";
  if (a.hasFreq) snprintf(f, sizeof f, "%.3f GHz", a.freqGhz);
  static const char* const guns[20] = {"Generic laser", "LTI 20/20", "Stalker", "RIEGL", "Laser Ally", "Kustom", "Atlanta",
      "Laveg", "SL700", "SCS-102", "TraffiPat", "Truspeed S", "Stealth", "TruCam", "XLR", "DragonEye",
      "DragonEye", "PoliScan", "Traffistar S350", "Vitronic PoliScan"};
  if (bg == r8::BG_LASER && d.laserGunId && a.laserId >= 0 && a.laserId < 20) strlcpy(f, guns[a.laserId], sizeof f);
  if (!f[0]) strlcpy(f, muteName(a.muteVal), sizeof f);
  const uint16_t fc = lockedOut ? K_LOCK : muted ? K_DIMAMBER : K_WHITE;
  snprintf(key, sizeof key, "%s|%u", f, (unsigned)fc);
  if (chg(5, key)) textBox(70, 150, 180, 28, f, fc, L_SM, 3);

  snprintf(key, sizeof key, "%d|%d|%d", a.strength, (int)lockedOut, (int)muted);
  if (chg(8, key)) bar8(70, 180, 180, 12, a.strength, lockedOut, muted, 2);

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
