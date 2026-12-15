// t4s3_scope.h - the "Scope" look on the T4-S3 (the CYD's cyd_scope.h, redrawn for the 600 x 450 AMOLED): the detector drawn
// as a radar scope. A round scope with a turning sweep and your car in the middle; every alert is a blip. Where a blip sits
// around the car is its direction (front = up, Side lights both sides), how close it is to the car is its signal strength
// and its colour is the band (amber X / K / MRCD / cameras, red Ka / laser). Laser stops the sweep and turns the rim red.
// Compiled only with -DTHEME_SCOPE=1 (envs t4s3_scope, t4s3_scope_demo); included by t4s3_ui.h inside namespace ui.
//
// Landscape (600 x 450): the CYD layout at 1.875x: scope on the left (centre 225,225, radius 202), speed in its top-left
//   corner, MUTED in its top-right corner, the menu button in its bottom-left corner; the panel on the right (x 461..596)
//   has the compass, the main alert's band, frequency and signal bars, the next alert and LOCK OUT / MUTE.
// Portrait (450 x 600): the scope on top (radius 190), speed and compass in its top corners, the menu button and MUTED in
//   its bottom corners; under it a wide panel: the head line and the next alert, band and frequency side by side, a
//   horizontal signal meter, and the mode / phone (idle) or LOCK OUT / MUTE (alert) at the bottom.
// Menu > Scope Settings: phosphor colour (green, cyan, white, night), speed and compass on / off (same settings and
// preference keys as the CYD: "scph", "scmph", "sccmp"). Text is Share Tech Mono (OFL, fonts/font_stm*.c).
#pragma once

static uint8_t gScPh = 0;
static bool gScMph = true, gScCmp = true;
static const char* const SC_PH_NAMES[4] = {"Green", "Cyan", "White", "Night"};
struct ScPal { uint32_t hi, mid, ring, grid, face, bg, t2, t3, off; };
static const ScPal SC_PAL[4] = {
  {0x39FF6A, 0x2FA858, 0x1F7A3E, 0x0F3D1F, 0x03120A, 0x020A05, 0x1C8F43, 0x0F4D24, 0x0B2614},   // green
  {0x3DE8FF, 0x2AA6B8, 0x1C6E7A, 0x0E363D, 0x030F12, 0x02080A, 0x1E8C9C, 0x0E4750, 0x0A2328},   // cyan
  {0xE8F0F2, 0xA3AEB2, 0x5E686C, 0x2A3033, 0x0B0D0E, 0x060708, 0x8A9498, 0x41484B, 0x1C2022},   // white
  {0x1FA84A, 0x17803A, 0x10532A, 0x0A2A16, 0x020904, 0x010502, 0x146E33, 0x0B3A1C, 0x071A0D},   // night: dim green
};
static const uint32_t SC_AMBER = 0xFFB020, SC_RED = 0xFF4040, SC_LOCK = 0x6E6E6E;
static uint32_t scBandCol(r8::BandGrp b) { return (b == r8::BG_KA || b == r8::BG_LASER) ? SC_RED : SC_AMBER; }
static const ScPal& scP() { return SC_PAL[gScPh & 3]; }
static const lv_font_t* const SC_BIG[] = {&font_stm58, &font_stm44, &font_stm34, &font_stm26};
static const lv_font_t* const SC_MID[] = {&font_stm44, &font_stm34, &font_stm26};
static const lv_font_t* const SC_SM[] = {&font_stm26, &font_stm20};
static const lv_font_t* const SC_TINY[] = {&font_stm20};

// ------------------------------------------------------------------ geometry
struct ScRect { int x, y, w, h; };
struct ScGeo {
  bool por;
  int cx, cy, r;                     // the scope
  float k;                           // inner scale (r / 108, the CYD's radius)
  int frontY, rearY;                 // centres of FRONT / REAR
  ScRect speed, unit, cmp, hdg, corner, menu, menuHit;
  ScRect head, band, freq, extra, btn, word, phone;
  int barX, barY, barDir;            // landscape: bars stacked upwards from barY; portrait: a row from barX
  int px, pw;                        // landscape panel column (divider line)
};
static ScGeo SG;
static void scGeo() {
  ScGeo& g = SG = ScGeo();
  g.por = t4::portrait();
  if (!g.por) {
    g.cx = 225; g.cy = 225; g.r = 202;
    g.frontY = 11; g.rearY = 439;
    g.speed = {6, 4, 86, 50}; g.unit = {8, 54, 76, 26};
    g.corner = {352, 4, 94, 28}; g.menu = {8, 403, 40, 40}; g.menuHit = {0, 360, 92, 90};
    g.px = 461; g.pw = 135;
    g.cmp = {461, 4, 90, 56}; g.hdg = {551, 18, 45, 28};
    g.head = {461, 70, 135, 28}; g.band = {461, 100, 135, 66}; g.freq = {461, 168, 135, 32};
    g.barX = 469; g.barY = 360;
    g.extra = {461, 376, 135, 28}; g.btn = {461, 406, 135, 40}; g.word = {461, 412, 92, 32}; g.phone = {553, 412, 43, 32};
  } else {
    g.cx = 225; g.cy = 214; g.r = 190;
    g.frontY = 11; g.rearY = 416;
    g.speed = {6, 4, 84, 50}; g.unit = {8, 54, 76, 26};
    g.cmp = {360, 4, 84, 50}; g.hdg = {370, 54, 74, 26};
    g.corner = {346, 386, 98, 28}; g.menu = {10, 376, 40, 40}; g.menuHit = {0, 340, 96, 92};
    g.head = {16, 434, 210, 28}; g.extra = {226, 434, 208, 28};
    g.band = {16, 464, 150, 66}; g.freq = {176, 464, 258, 66};
    g.barX = 16; g.barY = 560;
    g.word = {16, 566, 240, 32}; g.phone = {370, 566, 64, 32}; g.btn = {270, 560, 164, 38};
  }
  g.k = g.r / 108.0f;
}
static int scS(float v) { return (int)lroundf(v * SG.k); }
static void scPt(int deg, float r, int& x, int& y) {
  const float a = deg * 0.0174533f;
  x = SG.cx + (int)lroundf(r * sinf(a)); y = SG.cy - (int)lroundf(r * cosf(a));
}

// ------------------------------------------------------------------ the scope
struct ScBlip { int16_t x, y; uint32_t c; bool big; };
static ScBlip gScBl[8];
static int gScNb = 0;
static bool gScLaser = false, gScTrailOn = false;
static int gScTrail[3] = {300, 294, 288};
static uint32_t gScSweepMs = 0;

static void scCar() {
  const uint32_t c = scP().hi;
  const int cx = SG.cx, cy = SG.cy;
  gxTriangle(cx, cy - scS(10), cx + scS(7), cy + scS(8), cx, cy + scS(3), c);
  gxTriangle(cx, cy - scS(10), cx - scS(7), cy + scS(8), cx, cy + scS(3), c);
}
static void scGrid() {
  const ScPal& p = scP();
  gxCircle(SG.cx, SG.cy, scS(36), p.grid, 2);
  gxCircle(SG.cx, SG.cy, scS(72), p.grid, 2);
  const int h = scS(106);
  gxFillRect(SG.cx - 1, SG.cy - h, 2, 2 * h, p.grid);
  gxFillRect(SG.cx - h, SG.cy - 1, 2 * h, 2, p.grid);
  for (int i = 0; i < 12; i++) { int x1, y1, x2, y2; scPt(i * 30, scS(100), x1, y1); scPt(i * 30, scS(106), x2, y2); gxLine(x1, y1, x2, y2, p.mid, 3); }
}
static void scBlips() {
  for (int i = 0; i < gScNb; i++) {
    const ScBlip& b = gScBl[i];
    gxCircle(b.x, b.y, scS(b.big ? 10 : 8), dim(b.c, 55), 3);
    gxCircle(b.x, b.y, scS(b.big ? 5 : 4), b.c);
  }
}
static void scFace() {
  const ScPal& p = scP();
  gxCircle(SG.cx, SG.cy, SG.r, p.face);
  gxCircle(SG.cx, SG.cy, SG.r, gScLaser ? SC_RED : p.ring, gScLaser ? 6 : 3);
  scGrid();
  gScTrailOn = false;
  scBlips();
  scCar();
}
static void scLine(int deg, uint32_t c, int w) { int x1, y1, x2, y2; scPt(deg, scS(13), x1, y1); scPt(deg, scS(99), x2, y2); gxLine(x1, y1, x2, y2, c, w); }
// One sweep step every 50 ms (6 degrees, one turn in 3 s): erase the oldest trail line, put back what it crossed, draw
// the three trail lines. Only that wedge is sent to the panel.
static void scSweep() {
  if (gScLaser) return;
  const uint32_t now = millis();
  if (gScTrailOn && now - gScSweepMs < 50) return;
  gScSweepMs = now;
  const ScPal& p = scP();
  if (gScTrailOn) {
    scLine(gScTrail[2], p.face, 5);
    gScTrail[2] = gScTrail[1]; gScTrail[1] = gScTrail[0]; gScTrail[0] = (gScTrail[0] + 6) % 360;
    scGrid();
  }
  scLine(gScTrail[2], p.t3, 3); scLine(gScTrail[1], p.t2, 3); scLine(gScTrail[0], p.hi, 4);
  gScTrailOn = true;
  scBlips();
  scCar();
}
static void scAddBlip(char dir, int strength, uint32_t c, bool big) {
  const int s = strength < 1 ? 1 : strength > 8 ? 8 : strength;
  const float r = scS(16 + (8 - s) * 11);
  auto one = [&](int deg) { if (gScNb >= 8) return; int x, y; scPt(deg, r, x, y); gScBl[gScNb++] = {(int16_t)x, (int16_t)y, c, big}; };
  if (dir == 'S') { one(90); one(270); } else one(dir == 'R' ? 180 : 0);
}
static void scScope(bool laser) {
  char key[96]; int kl = snprintf(key, sizeof key, "%d|%d|", (int)laser, gScPh);
  for (int i = 0; i < gScNb && kl < (int)sizeof key - 20; i++) kl += snprintf(key + kl, sizeof key - kl, "%d,%d,%06x;", gScBl[i].x, gScBl[i].y, (unsigned)gScBl[i].c);
  if (gxChg(2, key)) { gScLaser = laser; scFace(); }
  scSweep();
}

// ------------------------------------------------------------------ corners and panel
static void scTextR(int part, const ScRect& r, const char* s, uint32_t col, const lv_font_t* const* f, int n, GxDatum d) {
  char key[80]; snprintf(key, sizeof key, "%s|%06x", s, (unsigned)col);
  if (!gxChg(part, key)) return;
  gxTextBox(r.x, r.y, r.w, r.h, s, col, f, n, d, scP().bg);
}
static void scScreen() {                                       // background, FRONT / REAR, menu button: once per screen
  char key[16]; snprintf(key, sizeof key, "scr%d%d", gScPh, (int)SG.por);
  if (!gxChg(13, key)) return;
  for (int i = 0; i < 32; i++) if (i != 13) gxKey[i][0] = 0;
  const ScPal& p = scP();
  gxFillScreen(p.bg);
  gxText("FRONT", SG.cx, SG.frontY, GX_MC, p.mid, &font_stm20);
  gxText("REAR", SG.cx, SG.rearY, GX_MC, p.ring, &font_stm20);
  const ScRect& m = SG.menu;
  gxRoundFrame(m.x, m.y, m.w, m.h, 6, 2, p.ring, p.face);
  for (int i = 0; i < 3; i++) gxFillRect(m.x + 9, m.y + 10 + i * 9, m.w - 18, 3, p.hi);
  if (!SG.por) gxFillRect(SG.px, 62, SG.pw, 2, p.grid);
  gxHitClear();
}
static void scSpeed(const View& v, const Snap& s) {
  char big[8] = "", unit[8] = "";
  if (gScMph) {
    const bool data = v.connected && v.mode != M_NODATA && v.mode != M_SEARCH && s.tel.hasSpeed;
    if (data) snprintf(big, sizeof big, "%d", s.det.kmh ? (int)lroundf(s.tel.speed * 1.609344f) : s.tel.speed); else strcpy(big, "--");
    strcpy(unit, s.det.kmh ? "KM/H" : "MPH");
  }
  scTextR(0, SG.speed, big, scP().hi, SC_MID, 3, GX_ML);
  scTextR(1, SG.unit, unit, scP().mid, SC_TINY, 1, GX_ML);
}
static void scCompass(const View& v, const Snap& s) {
  char h[8] = "";
  if (gScCmp) strlcpy(h, v.connected && s.tel.hasHeading ? s.tel.heading.c_str() : "--", sizeof h);
  scTextR(3, SG.cmp, h, scP().hi, SC_MID, 3, SG.por ? GX_MR : GX_ML);
  scTextR(9, SG.hdg, h[0] ? "HDG" : "", scP().mid, SC_TINY, 1, GX_MR);
}
static void scBars(int n, uint32_t on) {
  char key[24]; snprintf(key, sizeof key, "%d|%06x", n, (unsigned)on);
  if (!gxChg(10, key)) return;
  const uint32_t off = scP().off;
  for (int i = 0; i < 8; i++) {
    const uint32_t c = i < n ? on : off;
    if (!SG.por) gxFillRect(SG.barX, SG.barY - (int)lroundf(i * 20.6f), (int)lroundf((22 + i * 6) * 1.875f), 13, c);
    else {                                                     // a row of 8 rising bars, bottoms lined up
      const int w = 47, x = SG.barX + i * 53, h = 8 + i * 3;
      gxFillRect(x, SG.barY - 32, w, 32 - h, scP().bg);
      gxFillRect(x, SG.barY - h, w, h, c);
    }
  }
}
// Bottom of the panel: idle = sensitivity mode + phone; alert = one button (LOCK OUT / UNLOCK where the detector can lock
// this alert out, else MUTE / UNMUTE). Also owns the touch areas: tap the scope = mute (alert), the menu corner.
static int scBtnAct = -1;
static void scBottom(bool alert, const char* btn, int act, const char* word, bool phone) {
  char pm[12]; piMarkText(gPv, pm, sizeof pm);
  char key[80]; snprintf(key, sizeof key, "%d|%s|%d|%s|%d|%s", (int)alert, btn, act, word, (int)phone, pm);
  if (!gxChg(7, key)) return;
  const ScPal& p = scP();
  gxFillRect(SG.por ? 16 : SG.btn.x, SG.btn.y, SG.por ? 418 : SG.btn.w, SG.btn.h, p.bg);
  gxHitClear();
  if (alert) gxHit(SG.cx - SG.r, SG.cy - SG.r, 2 * SG.r, 2 * SG.r, tapMute, 0, "scope (mute)");
  gxHit(SG.menuHit.x, SG.menuHit.y, SG.menuHit.w, SG.menuHit.h, goPage, PG_MENU, "menu button");
  if (alert) {
    if (!btn[0]) return;
    const ScRect& b = SG.btn;
    gxRoundFrame(b.x, b.y, b.w, b.h, 8, 3, p.ring, p.face);
    char t[12]; strlcpy(t, btn, sizeof t);
    const lv_font_t* f = gxPick(t, b.w - 12, b.h, SC_SM, 2);
    gxText(t, b.x + b.w / 2, b.y + b.h / 2, GX_MC, p.hi, f);
    gxHit(b.x - 6, b.y - 8, b.w + 10, b.h + 12, sendCmd, act, btn);
    return;
  }
  gxTextBox(SG.word.x, SG.word.y, SG.word.w, SG.word.h, word, p.mid, SC_SM, 2, GX_ML, p.bg);
  if (!pm[0]) { gxTextBox(SG.phone.x, SG.phone.y, SG.phone.w, SG.phone.h, "PH", phone ? p.hi : p.grid, SC_SM, 2, GX_MR, p.bg); return; }
  char ph[16]; snprintf(ph, sizeof ph, "%s%s", phone ? "PH" : "", pm);                  // the Pi box is linked too: "PH+PI"
  for (char* c = ph; *c; c++) if (*c == ' ') memmove(c, c + 1, strlen(c));
  const int pw = SG.phone.w * 5 / 2;
  gxTextBox(SG.phone.x + SG.phone.w - pw, SG.phone.y, pw, SG.phone.h, ph, gPv.link == 2 ? 0xFF4040 : gPv.down ? 0xFFB000 : 0x8FB6FF, SC_SM, 2, GX_MR, p.bg);
}
static const char* scWord(const View& v, const r8::DetSettings& d) {
  static char w[24];
  if (pairingActive() && !::gShot) { int s = pairingSecsLeft(); snprintf(w, sizeof w, "PAIR %d:%02d", s / 60, s % 60); return w; }
  if (!v.connected || v.mode == M_NODATA || d.displayMode == r8::DM_SCAN || d.displayMode == r8::DM_TIME || ds1Now()) return "";
  strlcpy(w, r8::CITY_NAMES[d.cityMode & 3], sizeof w);
  for (char* c = w; *c; c++) *c = toupper(*c);
  return w;
}

// ------------------------------------------------------------------ idle / alert
static void thBuildIdle(lv_obj_t* scr, const r8::DetSettings&) { scGeo(); gxNewScreen(scr); }
static void thBuildAlert(lv_obj_t* scr, const r8::DetSettings&) { A = AlertUi(); scGeo(); gxNewScreen(scr); }

static void thUpdateIdle(const View& v, const Snap& s) {
  const ScPal& p = scP();
  scScreen();
  gScNb = 0;
  scScope(false);
  scSpeed(v, s);
  scCompass(v, s);
  const char* head = !v.linkOn ? "LINK OFF" : !v.connected ? "SEARCHING" : v.mode == M_NODATA ? "NO DATA" : "READY";
  scTextR(4, SG.head, head, p.mid, SC_SM, 2, GX_ML);
  scTextR(5, SG.band, "SCAN", p.hi, SC_BIG, 4, GX_ML);
  scTextR(6, SG.freq, v.connected ? "--.---" : "", p.mid, SC_SM, 2, GX_ML);
  scBars(0, p.hi);
  char ex[16] = "";
  if (v.connected && v.hasVolt) snprintf(ex, sizeof ex, "%.1fV", v.volt);
  scTextR(8, SG.extra, ex, p.mid, SC_SM, 2, SG.por ? GX_MR : GX_ML);
  scTextR(12, SG.corner, "", p.bg, SC_SM, 1, GX_MR);
  scBottom(false, "", 0, scWord(v, s.det), gPhone > 0 || ::gShot);
  gxFlush();
}

static void thUpdateAlert(const View& v, const Snap& s) {
  const r8::DetSettings& d = s.det;
  const ScPal& p = scP();
  scScreen();
  scSpeed(v, s);
  scCompass(v, s);
  if (v.mode == M_CAM) {
    gScNb = 0;
    const int st = v.camDist < 0 ? 4 : v.camDist <= 250 ? 8 : 8 - v.camDist / 250;
    scAddBlip('F', st, SC_AMBER, true);
    scScope(false);
    scTextR(4, SG.head, "CAMERA", p.mid, SC_SM, 2, GX_ML);
    scTextR(5, SG.band, v.camKind == "REDLIGHT" ? "RLC" : "CAM", SC_AMBER, SC_BIG, 4, GX_ML);
    char f[16] = ""; if (v.camDist >= 0) snprintf(f, sizeof f, "%d FT", v.camDist);
    scTextR(6, SG.freq, f, SC_AMBER, SG.por ? SC_MID : SC_SM, SG.por ? 3 : 2, GX_ML);
    scBars(st, SC_AMBER);
    char ex[16] = ""; if (v.camLimit > 0) snprintf(ex, sizeof ex, "LIMIT %d", v.camLimit);
    scTextR(8, SG.extra, ex, p.mid, SC_SM, 2, SG.por ? GX_MR : GX_ML);
    scTextR(12, SG.corner, "", p.bg, SC_SM, 1, GX_MR);
    strcpy(A.muteCmd, "BTreqMUTE:1"); A.lockCmd[0] = 0;
    scBottom(true, "MUTE", 0, "", false);
    gxFlush();
    return;
  }
  const int pi = r8::primaryAlert(s.alerts);
  if (pi < 0) return;
  const r8::Alert& a = s.alerts.alerts[pi];
  const r8::BandGrp bg = r8::bandGroup(a.band);
  const bool lockedOut = a.muteVal == 3 || a.muteVal == 4;
  const bool muted = a.muteVal >= 2 && a.muteVal <= 6;
  auto tone = [&](uint32_t c, const r8::Alert& x) {
    const bool lo = x.muteVal == 3 || x.muteVal == 4, mu = x.muteVal >= 2 && x.muteVal <= 6;
    return lo ? SC_LOCK : mu ? dim(c, 45) : c;
  };
  const uint32_t c = tone(scBandCol(bg), a);
  gScNb = 0;
  for (size_t i = 0; i < s.alerts.alerts.size(); i++) {
    if ((int)i == pi) continue;
    const r8::Alert& o = s.alerts.alerts[i];
    scAddBlip(o.dir, o.strength, tone(scBandCol(r8::bandGroup(o.band)), o), false);
  }
  scAddBlip(a.dir, a.strength, c, true);
  scScope(bg == r8::BG_LASER && !lockedOut);

  const int n = (int)s.alerts.alerts.size();
  char head[16]; if (n > 1) snprintf(head, sizeof head, "ALERT 1/%d", n); else strcpy(head, "ALERT");
  scTextR(4, SG.head, head, p.mid, SC_SM, 2, GX_ML);
  std::string bn = r8::prettyBand(a.band);
  if (bg == r8::BG_LASER) bn = "LSR";
  else if (bg == r8::BG_GATSO) bn = "CAM";
  else if (bn == "K POP" || bn == "Ka POP") bn = "POP";
  scTextR(5, SG.band, bn.c_str(), c, SC_BIG, 4, GX_ML);
  char f[24] = "";
  const bool gun = bg == r8::BG_LASER && d.laserGunId && a.laserId > 0 && a.laserId < 20;
  if (a.hasFreq) snprintf(f, sizeof f, "%.3f", a.freqGhz); else if (bg == r8::BG_LASER) strcpy(f, "LASER");
  scTextR(6, SG.freq, f, c, SG.por ? SC_MID : SC_SM, SG.por ? 3 : 2, GX_ML);
  scBars(a.strength, c);
  char ex[32] = "";
  if (n == 2) {
    const r8::Alert& o = s.alerts.alerts[pi == 0 ? 1 : 0];
    std::string ob = r8::prettyBand(o.band);
    if (o.hasFreq) snprintf(ex, sizeof ex, "+%s %.3f", ob.c_str(), o.freqGhz); else snprintf(ex, sizeof ex, "+1 %s", ob.c_str());
  } else if (n > 2) snprintf(ex, sizeof ex, "+%d MORE", n - 1);
  else if (gun) strlcpy(ex, GX_GUNS[a.laserId], sizeof ex);
  const bool piLine = !ex[0] && gPv.on;                         // a Pi box alert too: here, in blue
  if (piLine) snprintf(ex, sizeof ex, "+%s", piKindWord(gPv.kind));
  for (char* q = ex; *q; q++) *q = toupper(*q);
  scTextR(8, SG.extra, ex, piLine ? 0x8FB6FF : p.mid, SC_SM, 2, SG.por ? GX_MR : GX_ML);

  const bool isMuted = gxMutedNow(a);
  scTextR(12, SG.corner, lockedOut ? "LOCKED" : (isMuted || muted) ? "MUTED" : "", lockedOut ? SC_LOCK : SC_AMBER, SC_SM, 1, GX_MR);
  const bool lock = gxCommands(d, a, isMuted);
  if (lock) scBottom(true, lockedOut ? "UNLOCK" : "LOCK OUT", 1, "", false);
  else scBottom(true, isMuted ? "UNMUTE" : "MUTE", 0, "", false);
  gxFlush();
}

// ------------------------------------------------------------------ Menu > Scope Settings
static const char* thMenuTitle() { return "Scope Settings"; }
static const char* thMenuValue() { return SC_PH_NAMES[gScPh & 3]; }
static uint32_t thAccent(uint32_t def) { (void)def; return SC_PAL[gScPh & 3].hi; }   // menus take the phosphor colour
static void thLoad() { gScPh = prefs.getUChar("scph", 0) & 3; gScMph = prefs.getBool("scmph", true); gScCmp = prefs.getBool("sccmp", true); }
static void scSetTap(intptr_t i) {
  if (i == 0) gScPh = (uint8_t)((gScPh + 1) % 4);
  else if (i == 1) gScMph = !gScMph;
  else if (i == 2) gScCmp = !gScCmp;
  else { gScPh = 0; gScMph = gScCmp = true; }
  prefs.putUChar("scph", gScPh); prefs.putBool("scmph", gScMph); prefs.putBool("sccmp", gScCmp);
  rebuild = true;                                            // the page and the menu take the new phosphor colour
}
static void thColorsBuild(lv_obj_t* scr, const r8::DetSettings& d) {
  static const char* const nm[4] = {"Phosphor", "Speed", "Compass", "Reset"};
  thBuildPage(scr, thAccent(0), "SCOPE SETTINGS", nm, 4, scSetTap);
  (void)d;
}
static void thColorsUpdate(const r8::DetSettings&) {
  const uint32_t hi = SC_PAL[gScPh & 3].hi;
  thValue(0, SC_PH_NAMES[gScPh & 3], hi);
  thValue(1, gScMph ? "ON" : "OFF", gScMph ? hi : COL_GREY);
  thValue(2, gScCmp ? "ON" : "OFF", gScCmp ? hi : COL_GREY);
  thValue(3, "Default", COL_GREY);
}
