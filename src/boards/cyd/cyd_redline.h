// cyd_redline.h - the "Redline" theme of the CYD, laid out like the display strip of an Escort Redline 360: a red speed box,
// a frequency box, a round band badge and a stack of vertical signal bars in one big panel, with four red direction arrows
// around it (top middle = front, bottom middle = rear, left and right middle = side).
// Compiled only with -DCYD_REDLINE=1 (envs cyd_redline, cyd_redline_demo). Included by cyd_ui.h, which uses redlineIdle()
// and redlineAlert() instead of idleScreen() and alertScreen(). Menus, picker, pairing, Wi-Fi update, touch calibration and
// layouts are the same code as the default CYD build.
//
// Layout (320 x 240, landscape), built to give the panel as much of the screen as possible:
//   y   0..28   status row: link dot + detector model (left), FRONT arrow (centre), phone state + menu button (right)
//   y  66..146  the panel (no frame, two 80 x 80 boxes): speed box, frequency box, band badge, a rising 8-bar signal meter, x 22..296;
//               the SIDE arrows sit in the margins left and right of it (x 0..18 / 301..319)
//   y 162..186  status line (laser gun, mute state, more alerts / link state)
//   y 200..238  MUTE (left) and LOCK OUT (right) with the REAR arrow between them
// A detector reports Front / Side / Rear only (never which side), so Side lights both side arrows. Detectors whose alerts
// carry no direction (R4 / R4W, DS1) show no arrows at all.
#pragma once

// Colours: each part has its own, picked in Menu > Colors (gRlCol, "rlcol", index into V1_PAL; default red, white text).
// 0 arrows, 1 info box, 2 frequency box (drawn as a dark shade of the colour), 3 band badge, 4 signal meter, 5 text.
static uint16_t rlC(int part) { return u565(V1_PAL[gRlCol[part] & 7]); }
static uint16_t rlOff(int part) { return dim565(rlC(part), 20); }       // an unlit arrow / meter bar / idle badge
static uint16_t rlDk(int part) { return dim565(rlC(part), 39); }        // the frequency box fill
// A muted alert dims every part, a locked-out one turns them grey.
static uint16_t rlTone(uint16_t c, bool locked, bool muted) { return locked ? K_LOCK : muted ? dim565(c, 45) : c; }

// Does the linked detector show direction arrows? R4 / R4W and the DS1 send no direction; an alert that does carry one
// turns the arrows on anyway (a model we don't know yet). Decided again whenever the detector changes.
static bool gRlSawDir = false;
static bool rlHasArrows() {
  static char last[sizeof gModelTxt] = "";
  if (strcmp(last, gModelTxt)) { strlcpy(last, gModelTxt, sizeof last); gRlSawDir = false; }
  if (gRlSawDir) return true;
  if (ds1Now()) return false;
  if ((gModelTxt[0] == 'R' || gModelTxt[0] == 'r') && gModelTxt[1] == '4') return false;
  return true;
}

static void rlArrows(char dir, bool show, uint16_t on) {
  const uint16_t off = show ? rlOff(0) : K_BLACK;
  const uint16_t t = dir == 'F' ? on : off, b = dir == 'R' ? on : off, s = dir == 'S' ? on : off;
  tft.fillTriangle(160, 2, 136, 26, 184, 26, t);          // top middle: front (in the status row)
  tft.fillTriangle(160, 236, 136, 202, 184, 202, b);      // bottom middle: rear (between the buttons)
  tft.fillTriangle(0, 101, 18, 77, 18, 125, s);           // left middle: side
  tft.fillTriangle(319, 101, 301, 77, 301, 125, s);       // right middle: side
}

// ------------------------------------------------------------------ status row
static const int RL_MBX = 276, RL_MBY = 1, RL_MBW = 42, RL_MBH = 27;   // menu button
static void rlStatusRow(const View& v, uint16_t acc) {
  const bool shot = ::gShot;
  const bool pair = pairingActive() && !shot, ph = gPhone > 0 || shot;
  char det[24];
#if DEMO_MODE
  if (shot) snprintf(det, sizeof det, "%s", gModelTxt[0] ? gModelTxt : "R8W"); else strcpy(det, "DEMO");
#else
  snprintf(det, sizeof det, "%s", v.mode == M_NODATA ? "No data" : (gModelTxt[0] ? gModelTxt : "Detector"));
#endif
  const char* t = (v.connected || shot) ? det : (v.linkOn ? "Searching" : "Link off");
  char pt[16]; uint16_t pc;
  // all in red, like the rest of the look: bright when connected, dim when not
  const uint16_t RED = RGB(235, 28, 28), DIM = RGB(120, 24, 24);
  if (pair) { int s = pairingSecsLeft(); snprintf(pt, sizeof pt, "Pair %d:%02d", s / 60, s % 60); pc = RED; }
  else if (ph) { strcpy(pt, "Phone"); pc = RED; }
  else { strcpy(pt, "No phone"); pc = DIM; }
  char key[80]; snprintf(key, sizeof key, "%s|%s|%d|%d", t, pt, (int)(v.connected || shot), (int)v.linkOn);
  if (chg(0, key)) {
    tft.fillRect(0, 0, 132, 29, K_BLACK);
    tft.fillCircle(9, 14, 5, (v.connected || shot) ? RED : (v.linkOn ? DIM : RGB(90, 90, 90)));
    char tt[24]; strlcpy(tt, t, sizeof tt); cut(tt, FB9, 110);
    drawT(tt, 20, 14, ML_DATUM, (v.connected || shot) ? RED : DIM, FB9);
    tft.fillRect(188, 0, RL_MBX - 188 - 2, 29, K_BLACK);
    drawT(pt, RL_MBX - 6, 14, MR_DATUM, pc, FB9);
  }
  char mk[24]; snprintf(mk, sizeof mk, "mb%u", (unsigned)acc);
  if (chg(9, mk)) { tile(RL_MBX, RL_MBY, RL_MBW, RL_MBH, dim565(acc, 75), false, 2); menuIcon(RL_MBX, RL_MBY, RL_MBW, RL_MBH, K_WHITE); }
}

// ------------------------------------------------------------------ the panel
static const int RL_PX = 20, RL_PY = 58, RL_PW = 280, RL_PH = 98;   // the area the panel clears (no frame drawn)
static const int RL_BY = 66, RL_BH = 80;                  // box tops / heights: the two boxes are 80 x 80 squares
static const int RL_SX = 22, RL_SW = 80;                  // speed box
static const int RL_NX = 106, RL_NW = 80;                 // frequency box
static const int RL_BCX = 210, RL_BCY = 106, RL_BR = 20;  // band badge
static const int RL_GX = 234, RL_GW = 6, RL_GG = 2;       // signal meter: 8 bars, 6 px wide, 2 px apart, rising left to right
static void rlPanel() {
  if (!chg(10, "panel")) return;
  tft.fillRect(RL_PX, RL_PY, RL_PW, RL_PH, K_BLACK);
  ck[3][0] = ck[4][0] = ck[5][0] = ck[6][0] = 0;          // everything inside repaints over the fresh panel
}
// The info box (left square): what Menu > Info Box picks, like the other looks: the detector's own left-display setting
// (speed, speed + compass, compass, voltage, altitude) or, chosen on the display, speed / voltage / compass / your logo
// (no car brands on this look). Numbers sit on the box colour; a logo sits on black (scaled down to fit the square when it is bigger).
static void rlLogo(int which, int x0, int y0, int bw, int bh) {
  const uint16_t* data = nullptr; int w = 0, h = 0;
#ifdef HAVE_LOGO1
  if (which == IB_LOGO1) { data = LOGO1_DATA; w = LOGO1_W; h = LOGO1_H; }
#endif
#ifdef HAVE_LOGO2
  if (which == IB_LOGO2) { data = LOGO2_DATA; w = LOGO2_W; h = LOGO2_H; }
#endif
  if (!data || w <= 0 || h <= 0) { drawT("--", x0 + bw / 2, y0 + bh / 2, MC_DATUM, K_GREY, FB18); return; }
  int dw = w, dh = h;                                           // fit inside the box, keeping the shape
  if (dw > bw || dh > bh) { if (w * bh > h * bw) { dw = bw; dh = h * bw / w; } else { dh = bh; dw = w * bh / h; } }
  if (dw < 1) dw = 1;
  if (dh < 1) dh = 1;
  const int x = x0 + (bw - dw) / 2, y = y0 + (bh - dh) / 2;
  static uint16_t row[96];
  if (dw > 96) return;
  tft.setSwapBytes(true);
  for (int r = 0; r < dh; r++) {                                 // nearest-neighbour scaling, one row at a time
    const uint16_t* src = data + (r * h / dh) * w;
    for (int c = 0; c < dw; c++) row[c] = src[c * w / dw];
#ifndef NO_TEXT_SPRITE
    if (gInStrip) gStrip.pushImage(x, y + r, dw, 1, row); else
#endif
    tft.pushImage(x, y + r, dw, 1, row);
  }
  tft.setSwapBytes(false);
}
static void rlInfoBox(const View& v, const Snap& s, uint16_t fill, uint16_t txt) {
  const r8::DetSettings& d = s.det;
  const r8::Telemetry& t = s.tel;
  const bool data = v.connected && v.mode != M_NODATA && v.mode != M_SEARCH;
  int left = gInfoMatch ? d.leftDisplay : -1;
  bool logo = false;
  if (!gInfoMatch) {
    if (gInfo >= IB_N) left = r8::LD_SPEED;                       // a car brand (picked on another look): no brands here, show speed
    else if (gInfo >= IB_LOGO1) logo = true;
    else if (gInfo == IB_COMPASS) left = r8::LD_COMPASS;
    else if (gInfo == IB_VOLT) left = r8::LD_VOLTAGE;
    else left = r8::LD_SPEED;
  }
  const bool kmh = d.kmh;
  char big[16] = "--", top[8] = "", unit[12] = "";
  switch (left) {
    case r8::LD_COMPASS: strlcpy(big, data && t.hasHeading ? t.heading.c_str() : "--", sizeof big); strcpy(unit, "HEADING"); break;
    case r8::LD_VOLTAGE: if (data && t.hasVoltage) snprintf(big, sizeof big, "%.1f", t.voltage); strcpy(unit, "VOLTS"); break;
    case r8::LD_ALTITUDE:
      if (data && t.hasAltitude) snprintf(big, sizeof big, "%d", kmh ? (int)lroundf(t.altitude * 0.3048f) : t.altitude);
      strcpy(unit, kmh ? "M" : "FT"); break;
    default:
      if (data && t.hasSpeed) snprintf(big, sizeof big, "%d", kmh ? (int)lroundf(t.speed * 1.609344f) : t.speed);
      strcpy(unit, kmh ? "KM/H" : "MPH");
      if (left == r8::LD_SPEED_COMPASS) strlcpy(top, data && t.hasHeading ? t.heading.c_str() : "--", sizeof top);
  }
  char key[80];
  snprintf(key, sizeof key, "%d|%d|%s|%s|%s|%u|%u", (int)logo, logo ? gInfo : left, big, top, unit, (unsigned)fill, (unsigned)txt);
  if (!chg(4, key)) return;
  if (logo) { tft.fillRect(RL_SX, RL_BY, RL_SW, RL_BH, K_BLACK); rlLogo(gInfo, RL_SX, RL_BY, RL_SW, RL_BH); return; }
  tft.fillRoundRect(RL_SX, RL_BY, RL_SW, RL_BH, 6, fill);
  static const Fnt* const N[] = {&FB24, &FB18, &FB12};
  if (top[0]) {                                                  // speed with the heading over it
    textBox(RL_SX + 3, RL_BY + 3, RL_SW - 6, 18, top, txt, L_TINY, 3, MC_DATUM, fill);
    textBox(RL_SX + 3, RL_BY + 20, RL_SW - 6, 38, big, txt, N, 3, MC_DATUM, fill);
  } else textBox(RL_SX + 3, RL_BY + 6, RL_SW - 6, 44, big, txt, N, 3, MC_DATUM, fill);
  textBox(RL_SX + 3, RL_BY + 56, RL_SW - 6, 20, unit, txt, L_TINY, 3, MC_DATUM, fill);
}
static void rlNumber(const char* s, const char* unit, uint16_t col, uint16_t fill) {
  tft.fillRoundRect(RL_NX, RL_BY, RL_NW, RL_BH, 8, fill);
  static const Fnt* const N[] = {&FB24, &FB18, &FB12, &FB9};
  if (!unit[0]) { textBox(RL_NX + 3, RL_BY + (RL_BH - 44) / 2, RL_NW - 6, 44, s, col, N, 4, MC_DATUM, fill); return; }   // alone: centred
  textBox(RL_NX + 3, RL_BY + 6, RL_NW - 6, 44, s, col, N, 4, MC_DATUM, fill);
  textBox(RL_NX + 3, RL_BY + 52, RL_NW - 6, 20, unit, col, L_TINY, 3, MC_DATUM, fill);
}
static void rlBadge(const char* s, uint16_t ring, uint16_t txt) {
  tft.fillCircle(RL_BCX, RL_BCY, RL_BR, K_BLACK);
  for (int i = 0; i < 3; i++) tft.drawCircle(RL_BCX, RL_BCY, RL_BR - i, ring);
  if (!s[0]) return;
  static const Fnt* const N[] = {&FB12, &FB9, &F2};
  char t[8]; strlcpy(t, s, sizeof t);
  const Fnt& f = pick(t, 2 * RL_BR - 10, N, 3);
  cut(t, f, 2 * RL_BR - 10);
  drawT(t, RL_BCX, RL_BCY, MC_DATUM, txt, f);
}
static void rlBars(int n, uint16_t on, uint16_t off) {          // a staircase: bar i is (3 + i) / 10 of the box height, bottoms lined up
  const int bot = RL_BY + RL_BH;
  for (int i = 0; i < 8; i++) {
    const int h = RL_BH * (3 + i) / 10, x = RL_GX + i * (RL_GW + RL_GG);
    tft.fillRect(x, RL_BY, RL_GW, RL_BH - h, K_BLACK);
    tft.fillRect(x, bot - h, RL_GW, h, i < n ? on : off);
  }
}
static void rlStatus(const char* s, uint16_t col) { textBox(26, 162, 268, 24, s, col, L_SM, 3); }

// MUTE (left) and LOCK OUT (right), leaving the middle of the row to the rear arrow. Also owns the touch areas: the menu
// button, the buttons, and "anywhere else mutes" (tested last).
static const int RL_BTY = 200, RL_BTH = 38, RL_BTW = 128;
static void rlButtons(bool on, bool lock, const char* muteTxt, const char* lockTxt, uint16_t acc, bool muteActive) {
  tft.fillRect(0, RL_BTY - 1, 134, 240 - RL_BTY + 1, K_BLACK);
  tft.fillRect(186, RL_BTY - 1, 134, 240 - RL_BTY + 1, K_BLACK);
  hitClear();
  if (on && gAlertBtns) hitAdd(0, 0, 320, 198, A_MUTEANY);
  hitAdd(RL_MBX, RL_MBY, RL_MBW, RL_MBH, A_MENU);
  if (!on || !gAlertBtns) return;
  drawBtn(2, RL_BTY, RL_BTW, RL_BTH, muteTxt, acc, muteActive, true); hitAdd(2, RL_BTY, RL_BTW, RL_BTH, A_MUTE);
  if (lock) { drawBtn(320 - 2 - RL_BTW, RL_BTY, RL_BTW, RL_BTH, lockTxt, acc, false, true); hitAdd(320 - 2 - RL_BTW, RL_BTY, RL_BTW, RL_BTH, A_LOCK); }
}


// ------------------------------------------------------------------ idle
static void redlineIdle(const View& v, const Snap& s) {
  const r8::DetSettings& d = s.det;
  const uint16_t acc = u565(accentRGB(d));
  const bool arrows = rlHasArrows();
  char key[80];
  snprintf(key, sizeof key, "N|%d", (int)arrows);
  if (chg(2, key)) rlArrows('N', arrows, rlC(0));
  rlStatusRow(v, acc);
  if (chg(7, "idle")) rlButtons(false, false, "", "", acc, false);
  rlPanel();

  rlInfoBox(v, s, rlC(1), rlC(5));

  // frequency box: the detector's sensitivity mode word while linked, else blank
  char mode[16] = "";
  const bool linked = v.connected && v.mode != M_NODATA;
  if (linked && !(d.displayMode == r8::DM_SCAN || d.displayMode == r8::DM_TIME || ds1Now())) snprintf(mode, sizeof mode, "%s", r8::CITY_NAMES[d.cityMode & 3]);
  snprintf(key, sizeof key, "m%s", mode);
  if (chg(5, key)) rlNumber(mode, "", rlC(5), rlDk(2));
  if (chg(3, "badge_idle")) rlBadge("", rlOff(3), K_GREY);
  if (chg(6, "bars0")) rlBars(0, rlC(4), rlOff(4));

  char sub[48] = "";
  if (!v.linkOn) strcpy(sub, "Radar Link is off (menu)");
  else if (!v.connected) strcpy(sub, "Looking for the detector...");
  else if (v.mode == M_NODATA) strcpy(sub, "No data");
  else if (pairingActive() && !::gShot) strcpy(sub, "Pairing: connect your phone now");
  else strcpy(sub, "Scanning");
  if (chg(8, sub)) rlStatus(sub, K_GREY);
}

// ------------------------------------------------------------------ alert (and camera)
static void redlineAlert(const View& v, const Snap& s) {
  const r8::DetSettings& d = s.det;
  const uint16_t acc = u565(accentRGB(d));
  if (gAlertBtns != btnsOn) { btnsOn = gAlertBtns; ck[7][0] = 0; }
  char key[96];

  if (v.mode == M_CAM) {
    snprintf(key, sizeof key, "N|%d", (int)rlHasArrows());
    if (chg(2, key)) rlArrows('N', rlHasArrows(), rlC(0));
    rlStatusRow(v, acc);
    rlPanel();
    rlInfoBox(v, s, rlC(1), rlC(5));
    char b[16] = "";
    if (v.camDist >= 0) snprintf(b, sizeof b, "%d", v.camDist);
    snprintf(key, sizeof key, "c%s", b);
    if (chg(5, key)) rlNumber(b, b[0] ? "FEET" : "", rlC(5), rlDk(2));
    snprintf(key, sizeof key, "cam%s", v.camKind.c_str());
    if (chg(3, key)) rlBadge(v.camKind == "REDLIGHT" ? "RLC" : "CAM", rlC(3), rlC(5));
    if (chg(6, "bars0")) rlBars(0, rlC(4), rlOff(4));
    char lim[24] = "";
    if (v.camLimit > 0) snprintf(lim, sizeof lim, "SPEED LIMIT %d", v.camLimit);
    if (chg(8, lim)) rlStatus(lim, rlC(5));
    strcpy(muteCmd, "BTreqMUTE:1"); lockCmd[0] = 0;
    snprintf(key, sizeof key, "cam|%d|%u", (int)gAlertBtns, (unsigned)acc);
    if (chg(7, key)) rlButtons(true, false, "MUTE", "", acc, false);
    return;
  }

  const int p = r8::primaryAlert(s.alerts);
  if (p < 0) return;
  const r8::Alert& a = s.alerts.alerts[p];
  const r8::BandGrp bg = r8::bandGroup(a.band);
  if (a.dir == 'F' || a.dir == 'S' || a.dir == 'R') gRlSawDir = true;
  const bool lockedOut = a.muteVal == 3 || a.muteVal == 4;
  const bool muted = a.muteVal >= 2 && a.muteVal <= 6;
  const uint16_t cArrow = rlTone(rlC(0), lockedOut, muted), cSpeed = rlTone(rlC(1), lockedOut, muted);
  const uint16_t cBadge = rlTone(rlC(3), lockedOut, muted), cMeter = rlTone(rlC(4), lockedOut, muted);
  const uint16_t cFreq = lockedOut ? RGB(45, 45, 45) : muted ? dim565(rlDk(2), 60) : rlDk(2);
  const uint16_t txt = (lockedOut || muted) ? RGB(170, 170, 170) : rlC(5);

  const bool arrows = rlHasArrows();
  snprintf(key, sizeof key, "%c|%d|%u", a.dir, (int)arrows, (unsigned)cArrow);
  if (chg(2, key)) rlArrows(arrows ? a.dir : 'N', arrows, cArrow);
  rlStatusRow(v, acc);
  rlPanel();

  rlInfoBox(v, s, cSpeed, txt);

  // frequency box: 34.700 over GHz, or LASER
  char f[24] = "";
  if (a.hasFreq) snprintf(f, sizeof f, "%.3f", a.freqGhz);
  else if (bg == r8::BG_LASER) strcpy(f, "LASER");
  snprintf(key, sizeof key, "%s|%u|%u", f, (unsigned)txt, (unsigned)cFreq);
  if (chg(5, key)) rlNumber(f, a.hasFreq ? "GHz" : "", txt, cFreq);

  // band badge: Ka / K / X / L (laser) / POP / MR
  std::string bn = r8::prettyBand(a.band);
  if (bg == r8::BG_LASER) bn = "L";
  else if (bg == r8::BG_GATSO) bn = "CAM";
  else if (bn == "K POP" || bn == "Ka POP") bn = "POP";
  else if (bn.size() > 3) bn = bn.substr(0, 3);
  snprintf(key, sizeof key, "%s|%u|%u", bn.c_str(), (unsigned)cBadge, (unsigned)txt);
  if (chg(3, key)) rlBadge(bn.c_str(), cBadge, txt);

  snprintf(key, sizeof key, "%d|%u", a.strength, (unsigned)cMeter);
  if (chg(6, key)) rlBars(a.strength, cMeter, rlOff(4));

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
  if (chg(7, key)) rlButtons(true, showLock, mt, locked ? "UNLOCK" : "LOCK OUT", acc, isMuted);
}
