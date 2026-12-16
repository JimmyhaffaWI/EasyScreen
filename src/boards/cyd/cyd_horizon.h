// cyd_horizon.h - the Horizon look for the CYD: an ambient "electric car" dashboard. A twilight sky with layered mountains, a
// soft moon and a road (idle), your speed big in the middle, a Detector card and a Phone card either side, a status pill,
// and a status bar along the bottom (detector, phone, GPS, mode, menu). An alert is one rounded amber panel: band, frequency,
// a direction badge and the strength bars, with MUTE / LOCK OUT in the bottom bar (or tap anywhere to mute).
// Laid out on a 480 x 320 design (docs/images/horizon-design/) and scaled to 320 x 240. Four scenes (Menu > Horizon
// Settings): Twilight, Desert, Forest, Midnight. Included by cyd_ui.h when CYD_HORIZON is set; uses its helpers.
#pragma once
#include "HzSans37pt7b.h"      // FreeSans (GNU FreeFont, GPL with font exception), digits only: the speed
#include "HzSans28pt7b.h"      // FreeSans up to 'a': the band label (Ka, K, X, LASER)

static const Fnt HZ_NUM = {&HzSans37pt7b, 0, 1}, HZ_BIG = {&HzSans28pt7b, 0, 1}, FS24 = {&FreeSans24pt7b, 0, 1},
                 FS18 = {&FreeSans18pt7b, 0, 1}, FS12 = {&FreeSans12pt7b, 0, 1}, FS9 = {&FreeSans9pt7b, 0, 1};

// ------------------------------------------------------------------ the scene (design coordinates, 480 x 320)
// Each scene: sky top, sky bottom, mountain light, accent (text, moon). Twilight is the default.
static const uint32_t HZ_ENV[4][4] = {{0x122037, 0x405E83, 0x6E97CA, 0xD5E8FF}, {0x291B19, 0x765044, 0xCE9267, 0xFFE1BC},
                                      {0x102622, 0x315F54, 0x6EAC94, 0xD7F9E7}, {0x080B14, 0x232746, 0x535EAB, 0xDFE3FF}};
static uint32_t hzEnv(int i) { return HZ_ENV[gHzScene & 3][i]; }
static uint32_t hzMix(uint32_t a, uint32_t b, float t) {          // a -> b by t (0..1), 0xRRGGBB
  if (t <= 0) return a; if (t >= 1) return b;
  const int r = ((a >> 16) & 255) + (int)((((int)((b >> 16) & 255)) - (int)((a >> 16) & 255)) * t);
  const int g = ((a >> 8) & 255) + (int)((((int)((b >> 8) & 255)) - (int)((a >> 8) & 255)) * t);
  const int bl = (a & 255) + (int)((((int)(b & 255)) - (int)(a & 255)) * t);
  return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)bl;
}
static float hzLine(const int16_t* p, int n, float x) {           // piecewise-linear ridge: y at x
  for (int i = 1; i < n; i++) if (x <= p[2 * i]) {
    const float t = (x - p[2 * i - 2]) / (float)(p[2 * i] - p[2 * i - 2]);
    return p[2 * i - 1] + (p[2 * i + 1] - p[2 * i - 1]) * t;
  }
  return p[2 * n - 1];
}
static const int16_t HZ_FAR[] = {0, 164, 75, 96, 121, 138, 194, 83, 270, 153, 349, 103, 427, 148, 480, 122};
static const int16_t HZ_MID[] = {0, 194, 89, 151, 154, 182, 247, 126, 341, 192, 420, 151, 480, 180};
static float hzNear(float x) {                                    // M0 218 Q115 170 211 204 T480 194: the foreground hill
  static float tab[121]; static bool made = false;
  if (!made) {                                                    // sampled once, every 4 design pixels
    for (int i = 0; i <= 120; i++) tab[i] = 200;
    for (int s = 0; s <= 400; s++) {
      const float t = s / 400.0f;
      float bx, by;
      if (t < 0.5f) { const float u = t * 2; bx = (1 - u) * (1 - u) * 0 + 2 * (1 - u) * u * 115 + u * u * 211; by = (1 - u) * (1 - u) * 218 + 2 * (1 - u) * u * 170 + u * u * 204; }
      else { const float u = (t - 0.5f) * 2; bx = (1 - u) * (1 - u) * 211 + 2 * (1 - u) * u * 307 + u * u * 480; by = (1 - u) * (1 - u) * 204 + 2 * (1 - u) * u * 238 + u * u * 194; }
      const int i = (int)(bx / 4 + 0.5f); if (i >= 0 && i <= 120) tab[i] = by;
    }
    made = true;
  }
  const float f = x / 4; int i = (int)f; if (i >= 120) return tab[120];
  return tab[i] + (tab[i + 1] - tab[i]) * (f - i);
}
// Panels drawn over the scene (cards, pill, bar), in design coordinates: a region repaint draws them too.
struct HzPanel { int16_t x, y, w, h, r; uint32_t col; uint8_t a; };   // a: opacity in % (100 = solid)
static HzPanel gHzPan[8]; static int gHzNPan = 0; static bool gHzRoad = true;
static void hzPanels(const HzPanel* p, int n, bool road) { gHzNPan = n > 8 ? 8 : n; for (int i = 0; i < gHzNPan; i++) gHzPan[i] = p[i]; gHzRoad = road; }
static bool hzIn(const HzPanel& p, float x, float y) {
  if (x < p.x || y < p.y || x >= p.x + p.w || y >= p.y + p.h) return false;
  const float cx = x < p.x + p.r ? p.x + p.r : x > p.x + p.w - p.r ? p.x + p.w - p.r : x;
  const float cy = y < p.y + p.r ? p.y + p.r : y > p.y + p.h - p.r ? p.y + p.h - p.r : y;
  return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= (float)p.r * p.r;
}
static uint32_t hzPx(float x, float y) {                          // the scene's colour at a design point
  uint32_t c = hzMix(hzEnv(0), hzEnv(1), y / 320.0f);
  if ((x - 360) * (x - 360) + (y - 99) * (y - 99) <= 35 * 35) c = hzMix(c, hzEnv(3), 0.12f);
  if (y >= hzLine(HZ_FAR, 8, x)) c = hzMix(c, hzEnv(2), 0.12f);
  if (y >= hzLine(HZ_MID, 7, x)) c = hzMix(c, hzEnv(0), 0.5f);
  if (y >= hzNear(x)) c = hzEnv(0);
  if (gHzRoad && y >= 199) {
    const float u = (y - 199) / 121.0f, xl = 226 + (91 - 226) * u, xr = 254 + (389 - 254) * u;
    if (x >= xl && x <= xr) c = hzMix(c, hzMix(hzEnv(2), 0x050912, u), 0.08f + 0.82f * u);
    if (fabsf(x - 240) <= 1.2f && ((y >= 205 && y <= 217) || (y >= 230 && y <= 247) || (y >= 264 && y <= 290))) c = hzMix(c, hzEnv(3), 0.18f);
  }
  for (int i = 0; i < gHzNPan; i++) if (hzIn(gHzPan[i], x, y)) c = gHzPan[i].a >= 100 ? gHzPan[i].col : hzMix(c, gHzPan[i].col, gHzPan[i].a / 100.0f);
  return c;
}
// Screen <-> design: the 480 x 320 design is stretched to 320 x 240 (x by 2/3, y by 3/4).
static inline int HX(float x) { return (int)(x * 320 / 480 + 0.5f); }
static inline int HY(float y) { return (int)(y * 240 / 320 + 0.5f); }
static void hzFill(int x0, int y0, int w, int h) {                // repaint a screen rectangle with the scene, in runs
  for (int y = y0; y < y0 + h; y++) {
    const float dy = (y + 0.5f) * 320 / 240;
    int runX = x0; uint16_t runC = 0;
    for (int x = x0; x <= x0 + w; x++) {
      const uint16_t c = x < x0 + w ? u565(hzPx((x + 0.5f) * 480 / 320, dy)) : (uint16_t)~runC;
      if (x == x0) { runC = c; continue; }
      if (c != runC) { tft.drawFastHLine(runX, y, x - runX, runC); runX = x; runC = c; }
    }
  }
}
// Draw a part of the screen over the scene, off-screen in one go when there is memory for it (no flicker).
template <class F> static void hzRegion(int x, int y, int w, int h, F draw) {
#ifndef NO_TEXT_SPRITE
  if (!gInStrip && (gSpr.setColorDepth(16), gSpr.createSprite(w, h))) {
    TFT_eSPI* old = tftP; tftP = &gSpr; gInStrip = true;
    gSpr.setViewport(-x, -y, x + w, y + h, true);               // screen coordinates inside the sprite
    hzFill(x, y, w, h); draw();
    gSpr.resetViewport(); gInStrip = false; tftP = old;
    gSpr.pushSprite(x, y); gSpr.deleteSprite();
    return;
  }
#endif
  hzFill(x, y, w, h); draw();
}
static void hzSpaced(const char* s, int x, int y, uint8_t datum, uint16_t col, const Fnt& f, int sp) {   // letter-spaced text
  setF(f);
  int w = 0; for (const char* p = s; *p; p++) { char b[2] = {*p, 0}; w += tft.textWidth(b) + (p[1] ? sp : 0); }
  int cx = datum == MC_DATUM || datum == BC_DATUM ? x - w / 2 : datum == MR_DATUM || datum == BR_DATUM ? x - w : x;
  for (const char* p = s; *p; p++) { char b[2] = {*p, 0}; drawT(b, cx, y, datum == BC_DATUM || datum == BR_DATUM || datum == BL_DATUM ? BL_DATUM : ML_DATUM, col, f); setF(f); cx += tft.textWidth(b) + sp; }
}

// ------------------------------------------------------------------ shared parts: title, status bar
static void hzTitle(const View& v, bool alertScr) {
  char volt[12] = "";
  if (v.hasVolt) snprintf(volt, sizeof volt, "%.1f V", v.volt);
  char key[40]; snprintf(key, sizeof key, "%s|%d|%d", volt, (int)gHzScene, (int)alertScr);
  if (!chg(1, key)) return;
  hzRegion(0, 0, 320, HY(47), [&] {
    hzSpaced("EASYSCREEN", HX(16), 12, BL_DATUM, u565(hzEnv(3)), {nullptr, 1, 1}, 2);
    hzSpaced("HORIZON", HX(16), 33, BL_DATUM, u565(0xF4F8FF), FS9, 3);
    if (volt[0]) drawT(volt, HX(464), HY(30), MR_DATUM, u565(0xF0F6FF), F2);
  });
}
static const HzPanel HZ_BAR = {12, 268, 456, 40, 12, 0x080E18, 100};
// Five cells: title over value. id: what a tap does (A_NONE / A_MENU / A_MUTE / A_LOCK); a cell with span 2 or 3 is wider.
struct HzCell { char t[12], v[16]; uint8_t id; uint8_t span; uint16_t vc; };
static HzCell hzCell(const char* t, const char* v, uint8_t id, uint8_t span, uint16_t vc) {
  HzCell c; strlcpy(c.t, t, sizeof c.t); strlcpy(c.v, v, sizeof c.v); c.id = id; c.span = span; c.vc = vc; return c;
}
static void hzBar(const HzCell* c, int n, const char* key) {
  if (!chg(7, key)) return;
  const int bx = HX(HZ_BAR.x), by = HY(HZ_BAR.y), bw = HX(HZ_BAR.x + HZ_BAR.w) - bx, bh = HY(HZ_BAR.y + HZ_BAR.h) - by;
  hitClear();
  hzRegion(bx, by, bw, bh, [&] {
    int units = 0; for (int i = 0; i < n; i++) units += c[i].span ? c[i].span : 1;
    int x = bx;
    for (int i = 0; i < n; i++) {
      const int cw = bw * (c[i].span ? c[i].span : 1) / units, cx = x + cw / 2;
      if (i) tft.drawFastVLine(x, by + 7, bh - 14, RGB(30, 38, 52));
      if (c[i].v[0]) {
        drawT(c[i].t, cx, by + bh / 2 - 6, MC_DATUM, RGB(216, 228, 235), {nullptr, 1, 1});
        drawT(c[i].v, cx, by + bh / 2 + 6, MC_DATUM, c[i].vc, {nullptr, 1, 1});
      } else drawT(c[i].t, cx, by + bh / 2, MC_DATUM, RGB(232, 238, 244), F2);
      x += cw;
    }
  });
  int x = bx, units = 0; for (int i = 0; i < n; i++) units += c[i].span ? c[i].span : 1;
  for (int i = 0; i < n; i++) {
    const int cw = bw * (c[i].span ? c[i].span : 1) / units;
    if (c[i].id != A_NONE) hitAdd(x, by - 4, cw, bh + 8, c[i].id);
    x += cw;
  }
}
static void hzStatusCells(const View& v, const Snap& s, HzCell* c) {
  const bool shot = ::gShot, pair = pairingActive() && !shot;
  const uint16_t ok = u565(hzEnv(3)), off = RGB(150, 160, 170), warn = RGB(255, 180, 92);
  c[0] = hzCell("", "", A_NONE, 1, ok);
  strlcpy(c[0].t, gModelTxt[0] ? gModelTxt : "DETECTOR", sizeof c[0].t);
  for (char* p = c[0].t; *p; p++) *p = toupper(*p);
  strlcpy(c[0].v, (v.connected || shot) ? (v.mode == M_NODATA ? "NO DATA" : "LINKED") : (v.linkOn ? "SEARCHING" : "LINK OFF"), sizeof c[0].v);
  if (!(v.connected || shot) || v.mode == M_NODATA) c[0].vc = warn;
  c[1] = hzCell("PHONE", "", A_NONE, 1, ok);
  { char pm[12]; if (piMarkText(gPv, pm, sizeof pm)[0]) snprintf(c[1].t, sizeof c[1].t, "PHONE %s", pm); }   // "+PI": Pi box linked too
  if (pair) { int ps = pairingSecsLeft(); snprintf(c[1].v, sizeof c[1].v, "PAIR %d:%02d", ps / 60, ps % 60); }
  else if (gPhone > 0 || shot) strcpy(c[1].v, "LINKED"); else { strcpy(c[1].v, "NONE"); c[1].vc = off; }
  c[2] = hzCell("GPS", "", A_NONE, 1, ok);
  const bool gps = (v.connected || shot) && v.hasSpeed && v.mode != M_NODATA;
  strcpy(c[2].v, gps ? "ACTIVE" : "NO FIX"); if (!gps) c[2].vc = off;
  c[3] = hzCell("MODE", "", A_NONE, 1, ok);
  const r8::DetSettings& d = s.det;
  if (!(v.connected || shot) || d.displayMode == r8::DM_SCAN || d.displayMode == r8::DM_TIME || ds1Now()) { strcpy(c[3].v, "SCAN"); c[3].vc = off; }
  else { strlcpy(c[3].v, r8::CITY_NAMES[d.cityMode & 3], sizeof c[3].v); for (char* p = c[3].v; *p; p++) *p = toupper(*p); }
  c[4] = hzCell("MENU", "SETTINGS", A_MENU, 1, off);
}

// ------------------------------------------------------------------ idle (driving)
static void horizonIdle(const View& v, const Snap& s) {
  static const HzPanel P[] = {{15, 83, 94, 91, 15, 0x07101B, 65}, {371, 83, 94, 91, 15, 0x07101B, 65},
                              {116, 212, 248, 35, 17, 0x08111C, 80}, HZ_BAR};
  char key[96];
  snprintf(key, sizeof key, "hzidle|%d", (int)gHzScene);
  if (chg(0, key)) { hzPanels(P, 4, true); hzFill(0, 0, 320, 240); for (int i = 1; i < 24; i++) ck[i][0] = 0; }
  hzTitle(v, false);
  const bool shot = ::gShot, data = (v.connected || shot) && v.mode != M_NODATA;
  const r8::DetSettings& d = s.det;
  // heading, speed, unit
  char head[8] = "", spd[8] = "--";
  if (data && !v.heading.empty()) strlcpy(head, v.heading.c_str(), sizeof head);
  if (data && v.hasSpeed) snprintf(spd, sizeof spd, "%d", d.kmh ? (int)lroundf(v.speed * 1.609344f) : v.speed);
  snprintf(key, sizeof key, "%s|%s|%d", head, spd, (int)d.kmh);
  if (chg(2, key)) hzRegion(HX(122), HY(56), HX(358) - HX(122), HY(198) - HY(56), [&] {
    hzSpaced(head, HX(240), HY(75), BC_DATUM, u565(hzEnv(3)), F2, 4);
    setF(HZ_NUM); tft.setTextColor(K_WHITE); tft.setTextDatum(BC_DATUM); tft.drawString(spd, HX(240), HY(171));
    hzSpaced(d.kmh ? "KM/H" : "MPH", HX(240), HY(193), BC_DATUM, u565(hzEnv(3)), F2, 4);
  });
  // left card: the detector
  char stTxt[12]; strlcpy(stTxt, (v.connected || shot) ? (v.mode == M_NODATA ? "No data" : "Linked") : (v.linkOn ? "Search" : "Off"), sizeof stTxt);
  cut(stTxt, {nullptr, 1, 1}, HX(106) - HX(31) - 7);
  const bool good = (v.connected || shot) && v.mode != M_NODATA;
  snprintf(key, sizeof key, "%s|%s", gModelTxt, stTxt);
  if (chg(3, key)) hzRegion(HX(18), HY(86), HX(106) - HX(18), HY(171) - HY(86), [&] {
    drawT("Detector", HX(28), HY(101), ML_DATUM, u565(hzEnv(3)), {nullptr, 1, 1});
    char m[12]; strlcpy(m, gModelTxt[0] ? gModelTxt : "--", sizeof m); cut(m, FS9, HX(106) - HX(28));
    drawT(m, HX(28), HY(125), ML_DATUM, K_WHITE, FS9);
    tft.fillCircle(HX(31), HY(148), 2, good ? RGB(124, 241, 184) : RGB(255, 180, 92));
    drawT(stTxt, HX(31) + 5, HY(148), ML_DATUM, good ? RGB(183, 221, 203) : RGB(255, 210, 160), {nullptr, 1, 1});
  });
  // right card: the phone
  const bool pair = pairingActive() && !shot, ph = gPhone > 0 || shot;
  char ptop[16], pst[16];
  if (pair) { int ps = pairingSecsLeft(); strcpy(ptop, "Pairing"); snprintf(pst, sizeof pst, "%d:%02d left", ps / 60, ps % 60); }
  else if (ph) { strcpy(ptop, "Linked"); strcpy(pst, "Relay"); }
  else { strcpy(ptop, "None"); strcpy(pst, "Off"); }
  { char pm[12]; if (!pair && piMarkText(gPv, pm, sizeof pm)[0]) strlcpy(pst, pm, sizeof pst); }   // "+PI": the Pi box is linked too
  cut(pst, {nullptr, 1, 1}, HX(462) - HX(387) - 7);                 // stay inside the card (a full-screen compose doesn't clip)
  snprintf(key, sizeof key, "%s|%s", ptop, pst);
  if (chg(4, key)) hzRegion(HX(374), HY(86), HX(462) - HX(374), HY(171) - HY(86), [&] {
    drawT("Phone", HX(384), HY(101), ML_DATUM, u565(hzEnv(3)), {nullptr, 1, 1});
    drawT(ptop, HX(384), HY(125), ML_DATUM, K_WHITE, FS9);
    tft.fillCircle(HX(387), HY(148), 2, ph || pair ? RGB(124, 241, 184) : RGB(150, 160, 170));
    drawT(pst, HX(387) + 5, HY(148), ML_DATUM, ph || pair ? RGB(183, 221, 203) : RGB(170, 178, 186), {nullptr, 1, 1});
  });
  // status pill
  char pill[48]; bool okPill = false;
  if (!v.linkOn) strcpy(pill, "Radar link is off");
  else if (!(v.connected || shot)) strcpy(pill, "Looking for detector");
  else if (v.mode == M_NODATA) strcpy(pill, "No data from detector");
  else { strcpy(pill, "No radar alerts"); okPill = true; }
  snprintf(key, sizeof key, "%s|%d", pill, (int)okPill);
  if (chg(5, key)) hzRegion(HX(118), HY(214), HX(362) - HX(118), HY(245) - HY(214), [&] {
    const int cy = HY(229.5f);
    if (okPill) { tft.drawLine(HX(134), cy, HX(138), cy + 3, RGB(140, 228, 187)); tft.drawLine(HX(138), cy + 3, HX(146), cy - 4, RGB(140, 228, 187));
                  tft.drawLine(HX(134), cy + 1, HX(138), cy + 4, RGB(140, 228, 187)); tft.drawLine(HX(138), cy + 4, HX(146), cy - 3, RGB(140, 228, 187)); }
    else tft.fillCircle(HX(140), cy, 3, RGB(255, 180, 92));
    char t[48]; strlcpy(t, pill, sizeof t); cut(t, F2, HX(358) - HX(150));
    drawT(t, HX(253), cy, MC_DATUM, RGB(223, 237, 242), F2);
  });
  HzCell c[5]; hzStatusCells(v, s, c);
  char bk[160]; int bl = 0;
  for (int i = 0; i < 5; i++) bl += snprintf(bk + bl, sizeof bk - bl, "%s%s%u|", c[i].t, c[i].v, (unsigned)c[i].vc);
  hzBar(c, 5, bk);
}

// ------------------------------------------------------------------ alert (and speed camera)
static void horizonAlert(const View& v, const Snap& s) {
  const r8::DetSettings& d = s.det;
  if (gAlertBtns != btnsOn) { btnsOn = gAlertBtns; ck[7][0] = 0; }
  char key[128];
  // what to show
  char head[32] = "RADAR ALERT", band[16] = "", sub[32] = "";
  char dir = 'N'; int str = 0; bool muted = false, lockedOut = false, laser = false, jamming = false, showLock = false, locked = false;
  const char* mt = "MUTE";
  int n = 0;
  if (v.mode == M_CAM) {
    strcpy(head, v.camKind == "REDLIGHT" ? "RED LIGHT CAMERA" : v.camKind == "SPEEDCAM" ? "SPEED CAMERA" : "CAMERA");
    if (v.camDist >= 0) snprintf(band, sizeof band, "%d", v.camDist); else strcpy(band, "CAM");
    if (v.camDist >= 0) strcpy(sub, v.camLimit > 0 ? "ft" : "feet ahead");
    if (v.camLimit > 0) { char t[20]; snprintf(t, sizeof t, "%sLIMIT %d", sub[0] ? "  -  " : "", v.camLimit); strlcat(sub, t, sizeof sub); }
    dir = 'F'; str = v.camDist < 0 ? 4 : v.camDist <= 250 ? 8 : 8 - v.camDist / 250; if (str < 1) str = 1;
    strcpy(muteCmd, "BTreqMUTE:1"); lockCmd[0] = 0;
  } else {
    const int p = r8::primaryAlert(s.alerts);
    if (p < 0) return;
    const r8::Alert& a = s.alerts.alerts[p];
    const r8::BandGrp bg = r8::bandGroup(a.band);
    n = (int)s.alerts.alerts.size();
    muted = a.muteVal >= 2 && a.muteVal <= 6;
    // locked-out alerts are grey from the first packet of a returning signal (same rule as the other looks)
    static float lockedF[8] = {0}; static uint32_t openSince[8] = {0}; static uint8_t lockedN = 0;
    lockedOut = a.muteVal == 3 || a.muteVal == 4;
    if (a.hasFreq) {
      int hit = -1;
      for (int i = 0; i < 8; i++) if (lockedF[i] && fabsf(lockedF[i] - a.freqGhz) < 0.0025f) hit = i;
      if (lockedOut) { if (hit < 0) { hit = lockedN++ & 7; lockedF[hit] = a.freqGhz; } openSince[hit] = 0; }
      else if (hit >= 0 && a.muteVal == 1) {
        if (!openSince[hit]) openSince[hit] = millis() | 1;
        if (millis() - openSince[hit] < 1200 && !(gUnlockMs && millis() - gUnlockMs < 4000)) lockedOut = true; else lockedF[hit] = 0;
      }
    }
    laser = bg == r8::BG_LASER;
    std::string bn = r8::prettyBand(a.band);
    if (bg == r8::BG_GATSO) bn = "GATSO";
    strlcpy(band, bn.c_str(), sizeof band);
    if (a.hasFreq) snprintf(sub, sizeof sub, "%.3f GHz", a.freqGhz);
    static const char* const guns[20] = {"Generic laser", "LTI 20/20", "Stalker", "RIEGL", "Laser Ally", "Kustom", "Atlanta",
        "Laveg", "SL700", "SCS-102", "TraffiPat", "Truspeed S", "Stealth", "TruCam", "XLR", "DragonEye",
        "DragonEye", "PoliScan", "Traffistar S350", "Vitronic PoliScan"};
    if (laser && d.laserGunId && a.laserId >= 0 && a.laserId < 20) strlcpy(sub, guns[a.laserId], sizeof sub);
    dir = a.dir; str = a.strength;
    const bool jam = laser && a.hasRcv;
    jamming = jam && a.alertId == 2 && !(gDisarmMs && millis() - gDisarmMs < 3000);
    strcpy(head, laser ? "LASER ALERT" : "RADAR ALERT");
    if (jamming) strcpy(head, "JAMMING");
    else if (lockedOut) strcpy(head, "LOCKED OUT");
    else if (muted) strlcpy(head, muteName(a.muteVal), sizeof head);
    if (n > 1) { char t[12]; snprintf(t, sizeof t, "   1/%d", n); strlcat(head, t, sizeof head); }
    if (gPv.on) { char pm[16]; piMarkText(gPv, pm, sizeof pm, true); strlcat(head, "  ", sizeof head); strlcat(head, pm, sizeof head); }   // "+POLICE"
    bool isMuted = muteObserve(a, jam);
    if (gMutePend >= 0) { if ((gMutePend == 1) == isMuted || millis() - gMutePendMs > 8000) gMutePend = -1; else isMuted = gMutePend == 1; }
    strcpy(muteCmd, isMuted ? "BTreqMUTE:0" : "BTreqMUTE:1");
    locked = a.muteVal == 3 || a.muteVal == 4;
    const bool lockable = !gV1Active && (locked || r8::canLockOut(d, a.band));
    std::string code = lockable ? r8::lockoutCode(a.band, a.freqStr) : std::string();
    if (!code.empty()) snprintf(lockCmd, sizeof lockCmd, "BTreqMMEM:%d,%s", locked ? 0 : 1, code.c_str()); else lockCmd[0] = 0;
    mt = isMuted ? "UNMUTE" : "MUTE";
    showLock = !code.empty();
    if (jam) { if (jamming) { strcpy(muteCmd, "BTreqMUTE:4"); mt = "DISARM"; } lockCmd[0] = 0; showLock = false; }
  }
  // colours: amber radar, red laser / jamming, grey when muted or locked out
  uint32_t acc = laser || jamming ? 0xFF6B6B : 0xFFB45C, panel = laser || jamming ? 0x2A1616 : 0x271B1A, disc = laser || jamming ? 0x401E1E : 0x3D2317;
  uint32_t subc = laser || jamming ? 0xF6C9C9 : 0xF4D6B9;
  if (lockedOut || muted) { acc = 0x9AA3AD; panel = 0x1C2026; disc = 0x2A3038; subc = 0xB8C0C8; }
  const HzPanel P[] = {{14, 48, 452, 205, 20, panel, 100}, HZ_BAR};
  snprintf(key, sizeof key, "hzalert|%d|%06x|%06x", (int)gHzScene, (unsigned)panel, (unsigned)acc);
  if (chg(0, key)) {
    hzPanels(P, 2, false);
    hzFill(0, 0, 320, 240);
    tft.drawRoundRect(HX(14), HY(48), HX(466) - HX(14), HY(253) - HY(48), 13, u565(acc));
    for (int i = 1; i < 24; i++) ck[i][0] = 0;
  }
  hzTitle(v, true);
  const uint16_t A = u565(acc), PNL = u565(panel);
  // head line and speed
  char spd[8] = "";
  if (v.hasSpeed) snprintf(spd, sizeof spd, "%d", d.kmh ? (int)lroundf(v.speed * 1.609344f) : v.speed);
  snprintf(key, sizeof key, "%s|%s|%06x", head, spd, (unsigned)acc);
  if (chg(2, key)) {
    tft.fillRect(HX(24), HY(51), HX(456) - HX(24), HY(102) - HY(51), PNL);   // from just inside the frame: the head text reaches above HY(56)
    char h[32]; strlcpy(h, head, sizeof h); cut(h, F2, HX(380) - HX(30));
    hzSpaced(h, HX(30), HY(72), BL_DATUM, A, F2, 1);
    if (spd[0]) { drawT(spd, HX(445), HY(76), MR_DATUM, RGB(245, 247, 250), FB12); drawT(d.kmh ? "KM/H" : "MPH", HX(445), HY(97), MR_DATUM, RGB(168, 176, 183), {nullptr, 1, 1}); }
  }
  // band and the line under it
  snprintf(key, sizeof key, "%s|%s|%06x|%06x", band, sub, (unsigned)acc, (unsigned)subc);
  if (chg(3, key)) {
    tft.fillRect(HX(24), HY(103), HX(280) - HX(24), HY(208) - HY(103), PNL);
    static const Fnt* const BIG[] = {&HZ_BIG, &FS24, &FS18, &FS12};
    const Fnt& bf = pick(band, HX(278) - HX(30), BIG, 4);
    drawT(band, HX(30), HY(167), BL_DATUM, A, bf);
    char t[32]; strlcpy(t, sub, sizeof t); cut(t, FS9, HX(280) - HX(36));
    drawT(t, HX(36), HY(194), BL_DATUM, u565(subc), FS9);
  }
  // direction badge
  snprintf(key, sizeof key, "%c|%06x|%06x", dir, (unsigned)acc, (unsigned)disc);
  if (chg(6, key)) {
    const int cx = HX(333), cy = HY(145), r = 33;
    tft.fillRect(cx - r - 2, cy - r - 2, 2 * r + 5, 2 * r + 5, PNL);
    tft.fillCircle(cx, cy, r, u565(disc)); tft.drawCircle(cx, cy, r, A);
    const uint16_t c = A;
    if (dir == 'F' || dir == 'R') {
      const int s = dir == 'F' ? 1 : -1, tipY = cy - s * 24, baseY = cy - s * 2, stemY = cy + s * 16;
      tft.fillTriangle(cx, tipY, cx - 22, baseY, cx + 22, baseY, c);
      tft.fillRect(cx - 11, s > 0 ? baseY : stemY, 23, abs(stemY - baseY) + 1, c);
    } else if (dir == 'S') {
      tft.fillTriangle(cx - 25, cy, cx - 9, cy - 14, cx - 9, cy + 14, c); tft.fillTriangle(cx + 25, cy, cx + 9, cy - 14, cx + 9, cy + 14, c);
      tft.fillRect(cx - 10, cy - 5, 21, 11, c);
    } else { tft.drawCircle(cx, cy, 10, c); tft.fillCircle(cx, cy, 4, c); }   // no direction from this detector
  }
  // strength bars
  snprintf(key, sizeof key, "%d|%06x", str, (unsigned)acc);
  if (chg(10, key)) {
    const float x0 = 28, w = 47.75f, gap = 6;
    for (int i = 0; i < 8; i++) {
      const int x1 = HX(x0 + i * (w + gap)), x2 = HX(x0 + i * (w + gap) + w);
      tft.fillRoundRect(x1, HY(220), x2 - x1, HY(236) - HY(220), 3, i < str ? A : u565(lockedOut || muted ? 0x30353C : 0x3D3932));
    }
  }
  // bottom bar: MUTE (and LOCK OUT), or the status cells when the buttons are off
  HzCell c[5]; int nc;
  if (gAlertBtns) {
    c[0] = hzCell("", "", A_MUTE, (uint8_t)(showLock ? 3 : 5), 0); strlcpy(c[0].t, mt, sizeof c[0].t);
    nc = 1;
    if (showLock) { c[1] = hzCell("", "", A_LOCK, 2, 0); strlcpy(c[1].t, locked ? "UNLOCK" : "LOCK OUT", sizeof c[1].t); nc = 2; }
  } else { hzStatusCells(v, s, c); c[4] = hzCell("", "", A_NONE, 1, 0); strcpy(c[4].t, ""); nc = 4; }
  snprintf(key, sizeof key, "%d|%s|%s|%d|%s", nc, c[0].t, nc > 1 ? c[1].t : "", (int)gAlertBtns, lockCmd);
  hzBar(c, nc, key);
  if (gAlertBtns) {                                                    // anywhere else on the screen: MUTE only (tested last)
    static bool added = false; (void)added;
    if (nHits < 48 && (nHits == 0 || hits[0].id != A_MUTEANY)) {
      for (int i = nHits; i > 0; i--) hits[i] = hits[i - 1];
      hits[0] = {0, 0, 320, (int16_t)(HY(HZ_BAR.y) - 4), A_MUTEANY, 0}; nHits++;
    }
  }
}
