// t4s3_redline.h - the "Redline" look on the T4-S3 (the CYD's cyd_redline.h, redrawn for the 600 x 450 AMOLED), laid out
// like the display strip of an Escort Redline 360: a speed box, a frequency box, a round band badge and a rising 8-bar
// signal meter, with four direction arrows around them (top = front, bottom = rear, left and right = side; Side lights
// both, detectors that send no direction show none).
// Compiled only with -DTHEME_REDLINE=1 (envs t4s3_redline, t4s3_redline_demo); included by t4s3_ui.h inside namespace ui.
//
// Landscape (600 x 450): the CYD layout at 1.875x. Status row (link + model, FRONT arrow, phone, menu button), the panel
//   in a row across the middle with the SIDE arrows in the margins, the status line, MUTE and LOCK OUT with the REAR
//   arrow between them.
// Portrait (450 x 600): status row, FRONT arrow; the speed and frequency boxes side by side (180 x 180), the badge and the
//   meter under them, the SIDE arrows at the screen edges beside the boxes, the status line, then MUTE / LOCK OUT with
//   the REAR arrow between them.
// Menu > Colors: a colour for each part (arrows, info box, frequency box, band badge, signal meter, text), the CYD's
// settings and preference key ("rlcol").
#pragma once

static uint8_t gRlCol[6] = {0, 0, 0, 0, 0, 7};
static const uint8_t RL_DEF[6] = {0, 0, 0, 0, 0, 7};
static uint32_t rlC(int part) { return GX_PAL[gRlCol[part] & 7]; }
static uint32_t rlOff(int part) { return dim(rlC(part), 20); }
static uint32_t rlDk(int part) { return dim(rlC(part), 39); }
static uint32_t rlTone(uint32_t c, bool locked, bool muted) { return locked ? 0x6E6E6E : muted ? dim(c, 45) : c; }
static const lv_font_t* const RL_BIG[] = {&font_mont_b100, &font_mont_b56, &font_mont_b48, &font_mont_b32};
static const lv_font_t* const RL_NUM[] = {&font_mont_b56, &font_mont_b48, &font_mont_b32, &lv_font_montserrat_28};
static const lv_font_t* const RL_SM[] = {&lv_font_montserrat_24, &lv_font_montserrat_20, &lv_font_montserrat_16};
static const lv_font_t* const RL_LINE[] = {&lv_font_montserrat_32, &lv_font_montserrat_28, &lv_font_montserrat_24, &lv_font_montserrat_20};
static const lv_font_t* const RL_BADGE[] = {&font_mont_b48, &font_mont_b32, &lv_font_montserrat_28, &lv_font_montserrat_20};

static bool gRlSawDir = false;
static bool rlHasArrows() {
  static char last[sizeof gModelTxt] = "";
  if (strcmp(last, gModelTxt)) { strlcpy(last, gModelTxt, sizeof last); gRlSawDir = false; }
  if (gRlSawDir) return true;
  if (ds1Now()) return false;
  if ((gModelTxt[0] == 'R' || gModelTxt[0] == 'r') && gModelTxt[1] == '4') return false;
  return true;
}

// ------------------------------------------------------------------ geometry
struct RlRect { int x, y, w, h; };
struct RlGeo {
  bool por;
  int pts[4][6];                 // arrows: front, rear, left, right (triangles)
  RlRect menu, sbox, nbox, line, bMute, bLock, tap, panel;
  int dotX, dotY, dotR, modelX, modelW, phoneR;
  int bcx, bcy, br, bth;          // badge
  int gx, gy, gh, gw, gg;         // meter: left, bottom, height, bar width, gap
  int radius;
};
static RlGeo RG;
static void rlGeo() {
  RlGeo& g = RG = RlGeo();
  g.por = t4::portrait();
  if (!g.por) {
    const int P[4][6] = {{300, 4, 255, 49, 345, 49}, {300, 443, 255, 379, 345, 379}, {0, 189, 34, 144, 34, 234}, {599, 189, 565, 144, 565, 234}};
    memcpy(g.pts, P, sizeof P);
    g.menu = {518, 2, 79, 51};
    g.dotX = 17; g.dotY = 26; g.dotR = 9; g.modelX = 36; g.modelW = 210; g.phoneR = 506;
    g.panel = {38, 108, 524, 184};
    g.sbox = {41, 124, 150, 150}; g.nbox = {199, 124, 150, 150};
    g.bcx = 394; g.bcy = 199; g.br = 38; g.bth = 5;
    g.gx = 439; g.gy = 274; g.gh = 150; g.gw = 11; g.gg = 4;
    g.line = {49, 304, 502, 45};
    g.bMute = {4, 375, 240, 71}; g.bLock = {356, 375, 240, 71}; g.tap = {0, 0, 600, 371};
    g.radius = 12;
  } else {
    const int P[4][6] = {{225, 4, 185, 48, 265, 48}, {225, 596, 190, 540, 260, 540}, {0, 156, 28, 112, 28, 200}, {449, 156, 421, 112, 421, 200}};
    memcpy(g.pts, P, sizeof P);
    g.menu = {368, 2, 79, 51};
    g.dotX = 17; g.dotY = 26; g.dotR = 9; g.modelX = 36; g.modelW = 140; g.phoneR = 356;
    g.panel = {30, 62, 390, 340};
    g.sbox = {36, 66, 182, 182}; g.nbox = {232, 66, 182, 182};
    g.bcx = 127; g.bcy = 330; g.br = 64; g.bth = 7;
    g.gx = 234; g.gy = 396; g.gh = 128; g.gw = 18; g.gg = 5;
    g.line = {20, 416, 410, 48};
    g.bMute = {8, 486, 172, 104}; g.bLock = {270, 486, 172, 104}; g.tap = {0, 0, 450, 480};
    g.radius = 14;
  }
}

static void rlArrows(char dir, bool show, uint32_t on) {
  const uint32_t off = show ? rlOff(0) : 0x000000;
  const uint32_t c[4] = {dir == 'F' ? on : off, dir == 'R' ? on : off, dir == 'S' ? on : off, dir == 'S' ? on : off};
  for (int i = 0; i < 4; i++) { const int* p = RG.pts[i]; gxTriangle(p[0], p[1], p[2], p[3], p[4], p[5], c[i]); }
}

// ------------------------------------------------------------------ status row
static void rlStatusRow(const View& v, uint32_t acc) {
  const bool shot = ::gShot;
  const bool pair = pairingActive() && !shot, ph = gPhone > 0 || shot;
  char det[24];
#if DEMO_MODE
  if (shot) snprintf(det, sizeof det, "%s", gModelTxt[0] ? gModelTxt : "R8W"); else strcpy(det, "DEMO");
#else
  snprintf(det, sizeof det, "%s", v.mode == M_NODATA ? "No data" : (gModelTxt[0] ? gModelTxt : "Detector"));
#endif
  const char* t = (v.connected || shot) ? det : (v.linkOn ? "Searching" : "Link off");
  char pt[16]; uint32_t pc;
  const uint32_t RED = 0xEB1C1C, DIM = 0x781818;
  if (pair) { int s = pairingSecsLeft(); snprintf(pt, sizeof pt, "Pair %d:%02d", s / 60, s % 60); pc = RED; }
  else if (ph) { strcpy(pt, "Phone"); pc = RED; }
  else { strcpy(pt, "No phone"); pc = DIM; }
  char pm[12]; piMarkText(gPv, pm, sizeof pm, v.mode == M_ALERT || v.mode == M_CAM);   // "+PI"; "+POLICE" under an alert
  if (pm[0]) { strlcat(pt, " ", sizeof pt); strlcat(pt, pm, sizeof pt); }
  char key[80]; snprintf(key, sizeof key, "%s|%s|%d|%d", t, pt, (int)(v.connected || shot), (int)v.linkOn);
  if (gxChg(0, key)) {
    const int fx = RG.pts[0][2] - 6, rx = RG.pts[0][4] + 6;          // keep clear of the front arrow
    gxFillRect(0, 0, fx, 54, 0x000000);
    gxCircle(RG.dotX, RG.dotY, RG.dotR, (v.connected || shot) ? RED : (v.linkOn ? DIM : 0x5A5A5A));
    gxTextBox(RG.modelX, 6, std::min(RG.modelW, fx - RG.modelX), 42, t, (v.connected || shot) ? RED : DIM, RL_SM, 3, GX_ML, 0x000000);
    gxTextBox(rx, 6, RG.phoneR - rx, 42, pt, pc, RL_SM, 3, GX_MR, 0x000000);
  }
  char mk[24]; snprintf(mk, sizeof mk, "mb%06x", (unsigned)acc);
  if (gxChg(9, mk)) {
    const RlRect& m = RG.menu;
    gxRoundFrame(m.x, m.y, m.w, m.h, 10, 3, acc, dim(acc, 25));
    for (int i = 0; i < 3; i++) gxFillRect(m.x + m.w / 2 - 17, m.y + m.h / 2 - 12 + i * 11, 34, 4, 0xFFFFFF);
  }
}

// ------------------------------------------------------------------ the panel
static void rlPanel() {
  if (!gxChg(10, "panel")) return;
  gxFillRect(RG.panel.x, RG.panel.y, RG.panel.w, RG.panel.h, 0x000000);
  gxKey[3][0] = gxKey[4][0] = gxKey[5][0] = gxKey[6][0] = 0;
}
static void rlInfoBox(const View& v, const Snap& s, uint32_t fill, uint32_t txt) {
  const r8::DetSettings& d = s.det;
  const r8::Telemetry& t = s.tel;
  const bool data = v.connected && v.mode != M_NODATA && v.mode != M_SEARCH;
  const bool kmh = d.kmh;
  char big[16] = "--", top[8] = "", unit[12] = "";
  switch (d.leftDisplay) {                                      // the detector's own left-display setting
    case r8::LD_COMPASS: strlcpy(big, data && t.hasHeading ? t.heading.c_str() : "--", sizeof big); strcpy(unit, "HEADING"); break;
    case r8::LD_VOLTAGE: if (data && t.hasVoltage) snprintf(big, sizeof big, "%.1f", t.voltage); strcpy(unit, "VOLTS"); break;
    case r8::LD_ALTITUDE:
      if (data && t.hasAltitude) snprintf(big, sizeof big, "%d", kmh ? (int)lroundf(t.altitude * 0.3048f) : t.altitude);
      strcpy(unit, kmh ? "M" : "FT"); break;
    default:
      if (data && t.hasSpeed) snprintf(big, sizeof big, "%d", kmh ? (int)lroundf(t.speed * 1.609344f) : t.speed);
      strcpy(unit, kmh ? "KM/H" : "MPH");
      if (d.leftDisplay == r8::LD_SPEED_COMPASS) strlcpy(top, data && t.hasHeading ? t.heading.c_str() : "--", sizeof top);
  }
  char key[80]; snprintf(key, sizeof key, "%s|%s|%s|%06x|%06x", big, top, unit, (unsigned)fill, (unsigned)txt);
  if (!gxChg(4, key)) return;
  const RlRect& b = RG.sbox;
  gxRound(b.x, b.y, b.w, b.h, RG.radius, fill);
  const int u = b.h / 5;                                         // unit / heading line height
  if (top[0]) {
    gxTextBox(b.x + 6, b.y + 6, b.w - 12, u, top, txt, RL_SM, 3, GX_MC, fill);
    gxTextBox(b.x + 6, b.y + 6 + u, b.w - 12, b.h - 2 * u - 16, big, txt, RL_BIG, 4, GX_MC, fill);
  } else gxTextBox(b.x + 6, b.y + 10, b.w - 12, b.h - u - 20, big, txt, RL_BIG, 4, GX_MC, fill);
  gxTextBox(b.x + 6, b.y + b.h - u - 8, b.w - 12, u, unit, txt, RL_SM, 3, GX_MC, fill);
}
static void rlNumber(const char* s, const char* unit, uint32_t col, uint32_t fill) {
  const RlRect& b = RG.nbox;
  gxRound(b.x, b.y, b.w, b.h, RG.radius, fill);
  const int u = b.h / 5;
  if (!unit[0]) { gxTextBox(b.x + 6, b.y + 10, b.w - 12, b.h - 20, s, col, RL_NUM, 4, GX_MC, fill); return; }
  gxTextBox(b.x + 6, b.y + 10, b.w - 12, b.h - u - 20, s, col, RL_NUM, 4, GX_MC, fill);
  gxTextBox(b.x + 6, b.y + b.h - u - 8, b.w - 12, u, unit, col, RL_SM, 3, GX_MC, fill);
}
static void rlBadge(const char* s, uint32_t ring, uint32_t txt) {
  gxCircle(RG.bcx, RG.bcy, RG.br, 0x000000);
  gxCircle(RG.bcx, RG.bcy, RG.br, ring, RG.bth);
  if (!s[0]) return;
  char t[8]; strlcpy(t, s, sizeof t);
  const int w = 2 * RG.br - 2 * RG.bth - 10;
  const lv_font_t* f = gxPick(t, w, 0, RL_BADGE, 4);
  gxText(t, RG.bcx, RG.bcy, GX_MC, txt, f);
}
static void rlBars(int n, uint32_t on, uint32_t off) {
  const int top = RG.gy - RG.gh;
  for (int i = 0; i < 8; i++) {
    const int h = RG.gh * (3 + i) / 10, x = RG.gx + i * (RG.gw + RG.gg);
    gxFillRect(x, top, RG.gw, RG.gh - h, 0x000000);
    gxFillRect(x, RG.gy - h, RG.gw, h, i < n ? on : off);
  }
}
static void rlStatus(const char* s, uint32_t col) { gxTextBox(RG.line.x, RG.line.y, RG.line.w, RG.line.h, s, col, RL_LINE, 4, GX_MC, 0x000000); }

// MUTE and LOCK OUT, the rear arrow between them. Also owns the touch areas: anywhere on the alert mutes (tested last),
// the buttons, the menu button.
static void rlBtn(const RlRect& b, const char* t, uint32_t acc, bool active) {
  gxRoundFrame(b.x, b.y, b.w, b.h, 16, 4, acc, active ? dim(acc, 55) : 0x101010);
  char s[16]; strlcpy(s, t, sizeof s);
  static const lv_font_t* const F[] = {&font_mont_b48, &font_mont_b32, &lv_font_montserrat_28, &lv_font_montserrat_24};
  const lv_font_t* f = gxPick(s, b.w - 40, 0, F, 4);
  gxText(s, b.x + b.w / 2, b.y + b.h / 2, GX_MC, 0xFFFFFF, f);
}
static void rlButtons(bool on, bool lock, const char* muteTxt, const char* lockTxt, uint32_t acc, bool muteActive) {
  gxFillRect(RG.bMute.x, RG.bMute.y, RG.bMute.w, RG.bMute.h, 0x000000);
  gxFillRect(RG.bLock.x, RG.bLock.y, RG.bLock.w, RG.bLock.h, 0x000000);
  gxHitClear();
  if (on) gxHit(RG.tap.x, RG.tap.y, RG.tap.w, RG.tap.h, tapMute, 0, "screen (mute)");
  gxHit(RG.menu.x - 10, 0, RG.menu.w + 12, RG.menu.h + 14, goPage, PG_MENU, "menu button");
  if (!on) return;
  rlBtn(RG.bMute, muteTxt, acc, muteActive); gxHit(RG.bMute.x, RG.bMute.y, RG.bMute.w, RG.bMute.h, sendCmd, 0, muteTxt);
  if (lock) { rlBtn(RG.bLock, lockTxt, acc, false); gxHit(RG.bLock.x, RG.bLock.y, RG.bLock.w, RG.bLock.h, sendCmd, 1, lockTxt); }
}

// ------------------------------------------------------------------ idle / alert
static void thBuildIdle(lv_obj_t* scr, const r8::DetSettings&) { rlGeo(); gxNewScreen(scr); }
static void thBuildAlert(lv_obj_t* scr, const r8::DetSettings&) { A = AlertUi(); rlGeo(); gxNewScreen(scr); }

static void thUpdateIdle(const View& v, const Snap& s) {
  const r8::DetSettings& d = s.det;
  const uint32_t acc = accentRGB(d);
  const bool arrows = rlHasArrows();
  char key[80];
  snprintf(key, sizeof key, "N|%d|%d", (int)arrows, gRlCol[0]);
  if (gxChg(2, key)) rlArrows('N', arrows, rlC(0));
  rlStatusRow(v, acc);
  if (gxChg(7, "idle")) rlButtons(false, false, "", "", acc, false);
  rlPanel();
  rlInfoBox(v, s, rlC(1), rlC(5));
  char mode[16] = "";
  const bool linked = v.connected && v.mode != M_NODATA;
  if (linked && !(d.displayMode == r8::DM_SCAN || d.displayMode == r8::DM_TIME || ds1Now())) snprintf(mode, sizeof mode, "%s", r8::CITY_NAMES[d.cityMode & 3]);
  snprintf(key, sizeof key, "m%s|%d%d", mode, gRlCol[2], gRlCol[5]);
  if (gxChg(5, key)) rlNumber(mode, "", rlC(5), rlDk(2));
  snprintf(key, sizeof key, "bi%d", gRlCol[3]);
  if (gxChg(3, key)) rlBadge("", rlOff(3), COL_GREY);
  snprintf(key, sizeof key, "b0|%d", gRlCol[4]);
  if (gxChg(6, key)) rlBars(0, rlC(4), rlOff(4));
  char sub[48] = "";
  if (!v.linkOn) strcpy(sub, "Radar Link is off (menu)");
  else if (!v.connected) strcpy(sub, "Looking for the detector...");
  else if (v.mode == M_NODATA) strcpy(sub, "No data");
  else if (pairingActive() && !::gShot) strcpy(sub, "Pairing: connect your phone now");
  else strcpy(sub, "Scanning");
  if (gxChg(8, sub)) rlStatus(sub, COL_GREY);
  gxFlush();
}

static void thUpdateAlert(const View& v, const Snap& s) {
  const r8::DetSettings& d = s.det;
  const uint32_t acc = accentRGB(d);
  char key[96];
  if (v.mode == M_CAM) {
    snprintf(key, sizeof key, "N|%d|%d", (int)rlHasArrows(), gRlCol[0]);
    if (gxChg(2, key)) rlArrows('N', rlHasArrows(), rlC(0));
    rlStatusRow(v, acc);
    rlPanel();
    rlInfoBox(v, s, rlC(1), rlC(5));
    char b[16] = "";
    if (v.camDist >= 0) snprintf(b, sizeof b, "%d", v.camDist);
    snprintf(key, sizeof key, "c%s", b);
    if (gxChg(5, key)) rlNumber(b, b[0] ? "FEET" : "", rlC(5), rlDk(2));
    snprintf(key, sizeof key, "cam%s", v.camKind.c_str());
    if (gxChg(3, key)) rlBadge(v.camKind == "REDLIGHT" ? "RLC" : "CAM", rlC(3), rlC(5));
    if (gxChg(6, "bars0")) rlBars(0, rlC(4), rlOff(4));
    char lim[24] = "";
    if (v.camLimit > 0) snprintf(lim, sizeof lim, "SPEED LIMIT %d", v.camLimit);
    if (gxChg(8, lim)) rlStatus(lim, rlC(5));
    strcpy(A.muteCmd, "BTreqMUTE:1"); A.lockCmd[0] = 0;
    if (gxChg(7, "cam")) rlButtons(true, false, "MUTE", "", acc, false);
    gxFlush();
    return;
  }
  const int p = r8::primaryAlert(s.alerts);
  if (p < 0) return;
  const r8::Alert& a = s.alerts.alerts[p];
  const r8::BandGrp bg = r8::bandGroup(a.band);
  if (a.dir == 'F' || a.dir == 'S' || a.dir == 'R') gRlSawDir = true;
  const bool lockedOut = a.muteVal == 3 || a.muteVal == 4;
  const bool muted = a.muteVal >= 2 && a.muteVal <= 6;
  const uint32_t cArrow = rlTone(rlC(0), lockedOut, muted), cSpeed = rlTone(rlC(1), lockedOut, muted);
  const uint32_t cBadge = rlTone(rlC(3), lockedOut, muted), cMeter = rlTone(rlC(4), lockedOut, muted);
  const uint32_t cFreq = lockedOut ? 0x2D2D2D : muted ? dim(rlDk(2), 60) : rlDk(2);
  const uint32_t txt = (lockedOut || muted) ? 0xAAAAAA : rlC(5);
  const bool arrows = rlHasArrows();
  snprintf(key, sizeof key, "%c|%d|%06x", a.dir, (int)arrows, (unsigned)cArrow);
  if (gxChg(2, key)) rlArrows(arrows ? a.dir : 'N', arrows, cArrow);
  rlStatusRow(v, acc);
  rlPanel();
  rlInfoBox(v, s, cSpeed, txt);
  char f[24] = "";
  if (a.hasFreq) snprintf(f, sizeof f, "%.3f", a.freqGhz); else if (bg == r8::BG_LASER) strcpy(f, "LASER");
  snprintf(key, sizeof key, "%s|%06x|%06x", f, (unsigned)txt, (unsigned)cFreq);
  if (gxChg(5, key)) rlNumber(f, a.hasFreq ? "GHz" : "", txt, cFreq);
  std::string bn = r8::prettyBand(a.band);
  if (bg == r8::BG_LASER) bn = "L";
  else if (bg == r8::BG_GATSO) bn = "CAM";
  else if (bn == "K POP" || bn == "Ka POP") bn = "POP";
  else if (bn.size() > 3) bn = bn.substr(0, 3);
  snprintf(key, sizeof key, "%s|%06x|%06x", bn.c_str(), (unsigned)cBadge, (unsigned)txt);
  if (gxChg(3, key)) rlBadge(bn.c_str(), cBadge, txt);
  snprintf(key, sizeof key, "%d|%06x", a.strength, (unsigned)cMeter);
  if (gxChg(6, key)) rlBars(a.strength, cMeter, rlOff(4));
  char st[64] = "";
  if (bg == r8::BG_LASER && d.laserGunId && a.laserId >= 0 && a.laserId < 20) strlcpy(st, GX_GUNS[a.laserId], sizeof st);
  const char* mn = muteName(a.muteVal);
  if (mn[0]) { if (st[0]) strlcat(st, "  -  ", sizeof st); strlcat(st, mn, sizeof st); }
  const int more = (int)s.alerts.alerts.size() - 1;
  if (more > 0) { char t[16]; snprintf(t, sizeof t, "%s+%d more", st[0] ? "   " : "", more); strlcat(st, t, sizeof st); }
  snprintf(key, sizeof key, "%s|%d", st, (int)lockedOut);
  if (gxChg(8, key)) rlStatus(st, lockedOut ? 0x6E6E6E : COL_GREY);
  const bool isMuted = gxMutedNow(a);
  const bool lock = gxCommands(d, a, isMuted);
  const char* mt = isMuted ? "UNMUTE" : "MUTE";
  snprintf(key, sizeof key, "%s|%d|%d|%06x", mt, (int)lock, (int)lockedOut, (unsigned)acc);
  if (gxChg(7, key)) rlButtons(true, lock, mt, lockedOut ? "UNLOCK" : "LOCK OUT", acc, isMuted);
  gxFlush();
}

// ------------------------------------------------------------------ Menu > Colors
static const char* thMenuTitle() { return "Colors"; }
static const char* thMenuValue() { return "Redline"; }
static uint32_t thAccent(uint32_t def) { return def; }
static void thLoad() { uint8_t t[6]; if (prefs.getBytes("rlcol", t, 6) == 6) for (int i = 0; i < 6; i++) gRlCol[i] = t[i] & 7; }
static void rlColTap(intptr_t i) {
  if (i >= 0 && i < 6) gRlCol[i] = (uint8_t)((gRlCol[i] + 1) % 8);
  else memcpy(gRlCol, RL_DEF, 6);
  prefs.putBytes("rlcol", gRlCol, 6);
}
static void thColorsBuild(lv_obj_t* scr, const r8::DetSettings& d) {
  static const char* const nm[7] = {"Arrows", "Info box", "Frequency", "Band badge", "Signal meter", "Text", "Reset"};
  thBuildPage(scr, accentRGB(d), "REDLINE COLORS", nm, 7, rlColTap);
}
static void thColorsUpdate(const r8::DetSettings&) {
  for (int i = 0; i < 6; i++) thValue(i, GX_PAL_NAMES[gRlCol[i] & 7], GX_PAL[gRlCol[i] & 7]);
  thValue(6, "Default colors", COL_GREY);
}
