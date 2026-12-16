// t4s3_horizon.h - the Horizon look for the LilyGO T4-S3 (600 x 450 landscape, 450 x 600 portrait): an ambient "electric
// car" dashboard. A twilight sky with layered hills, a soft moon and a road (idle), your speed big in the middle, a
// Detector card and a Phone card, a status pill, and a status bar along the bottom (detector, phone, GPS, mode, menu). An
// alert is one rounded amber panel (red for laser, grey when muted or locked out): band, frequency, a direction badge and
// the strength bars, with MUTE / LOCK OUT in the bottom bar; a tap anywhere else mutes. Same look as the CYD's
// (src/boards/cyd/cyd_horizon.h), drawn into the canvas of t4s3_gfx.h. Four scenes (Menu > Horizon Settings).
// Included by t4s3_ui.h inside namespace ui when THEME_HORIZON is set.
#pragma once

static uint8_t gHzScene = 0;                               // "hzscene": 0 Twilight, 1 Desert, 2 Forest, 3 Midnight
static const char* const HZ_SCENE_NAMES[4] = {"Twilight", "Desert", "Forest", "Midnight"};
// Each scene: sky top, sky bottom, hills light, accent (text, moon).
static const uint32_t HZ_ENV[4][4] = {{0x122037, 0x405E83, 0x6E97CA, 0xD5E8FF}, {0x291B19, 0x765044, 0xCE9267, 0xFFE1BC},
                                      {0x102622, 0x315F54, 0x6EAC94, 0xD7F9E7}, {0x080B14, 0x232746, 0x535EAB, 0xDFE3FF}};
static uint32_t hzEnv(int i) { return HZ_ENV[gHzScene & 3][i]; }
static uint32_t hzMix(uint32_t a, uint32_t b, float t) {
  if (t <= 0) return a; if (t >= 1) return b;
  const int r = ((a >> 16) & 255) + (int)((((int)((b >> 16) & 255)) - (int)((a >> 16) & 255)) * t);
  const int g = ((a >> 8) & 255) + (int)((((int)((b >> 8) & 255)) - (int)((a >> 8) & 255)) * t);
  const int bl = (a & 255) + (int)((((int)(b & 255)) - (int)(a & 255)) * t);
  return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)bl;
}

// ------------------------------------------------------------------ the scene (480 x 320 design, scaled to the screen height)
static float hzLine(const int16_t* p, int n, float x) {
  for (int i = 1; i < n; i++) if (x <= p[2 * i]) {
    const float t = (x - p[2 * i - 2]) / (float)(p[2 * i] - p[2 * i - 2]);
    return p[2 * i - 1] + (p[2 * i + 1] - p[2 * i - 1]) * t;
  }
  return p[2 * n - 1];
}
static const int16_t HZ_FAR[] = {0, 164, 75, 96, 121, 138, 194, 83, 270, 153, 349, 103, 427, 148, 480, 122};
static const int16_t HZ_MID[] = {0, 194, 89, 151, 154, 182, 247, 126, 341, 192, 420, 151, 480, 180};
static float hzNear(float x) {                             // M0 218 Q115 170 211 204 T480 194
  static float tab[121]; static bool made = false;
  if (!made) {
    for (int i = 0; i <= 120; i++) tab[i] = 200;
    for (int s = 0; s <= 400; s++) {
      const float t = s / 400.0f; float bx, by;
      if (t < 0.5f) { const float u = t * 2; bx = 2 * (1 - u) * u * 115 + u * u * 211; by = (1 - u) * (1 - u) * 218 + 2 * (1 - u) * u * 170 + u * u * 204; }
      else { const float u = (t - 0.5f) * 2; bx = (1 - u) * (1 - u) * 211 + 2 * (1 - u) * u * 307 + u * u * 480; by = (1 - u) * (1 - u) * 204 + 2 * (1 - u) * u * 238 + u * u * 194; }
      const int i = (int)(bx / 4 + 0.5f); if (i >= 0 && i <= 120) tab[i] = by;
    }
    made = true;
  }
  const float f = x / 4; int i = (int)f; if (i >= 120) return tab[120];
  return tab[i] + (tab[i + 1] - tab[i]) * (f - i);
}
// Panels over the scene (cards, pill, bar, alert panel), in screen pixels; a region repaint draws them too.
struct HzPanel { int16_t x, y, w, h, r; uint32_t col; uint8_t a; };
static HzPanel gHzPan[8]; static int gHzNPan = 0; static bool gHzRoad = true;
static bool hzIn(const HzPanel& p, int x, int y) {
  if (x < p.x || y < p.y || x >= p.x + p.w || y >= p.y + p.h) return false;
  const int cx = x < p.x + p.r ? p.x + p.r : x > p.x + p.w - 1 - p.r ? p.x + p.w - 1 - p.r : x;
  const int cy = y < p.y + p.r ? p.y + p.r : y > p.y + p.h - 1 - p.r ? p.y + p.h - 1 - p.r : y;
  return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= p.r * p.r;
}
static uint32_t hzPx(int sx, int sy) {
  // one scale both ways so the moon stays round: the design's full height, centred across (a little cropped at the sides)
  const float f = 320.0f / gxH, x = (sx + 0.5f - gxW / 2) * f + (gxW < gxH ? 250 : 240), y = (sy + 0.5f) * f;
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
  for (int i = 0; i < gHzNPan; i++) if (hzIn(gHzPan[i], sx, sy)) c = gHzPan[i].a >= 100 ? gHzPan[i].col : hzMix(c, gHzPan[i].col, gHzPan[i].a / 100.0f);
  return c;
}
static void hzFill(int x0, int y0, int w, int h) {         // repaint a rectangle with the scene (and the panels on it)
  if (!gxBuf) return;
  if (x0 < 0) { w += x0; x0 = 0; } if (y0 < 0) { h += y0; y0 = 0; }
  if (x0 + w > gxW) w = gxW - x0; if (y0 + h > gxH) h = gxH - y0;
  if (w <= 0 || h <= 0) return;
  for (int y = y0; y < y0 + h; y++) {
    lv_color_t* p = gxBuf + y * gxW + x0;
    for (int x = x0; x < x0 + w; x++) *p++ = lv_color_hex(hzPx(x, y));
  }
  gxMark(x0, y0, x0 + w - 1, y0 + h - 1);
}
static void hzSpaced(const char* s, int x, int y, GxDatum d, uint32_t col, const lv_font_t* f, int sp) {   // letter-spaced text
  int w = 0; for (const char* p = s; *p; p++) { char b[2] = {*p, 0}; w += gxTextW(b, f) + (p[1] ? sp : 0); }
  int cx = (d == GX_MC || d == GX_TC) ? x - w / 2 : (d == GX_MR || d == GX_TR) ? x - w : x;
  const GxDatum dd = (d == GX_TL || d == GX_TC || d == GX_TR) ? GX_TL : GX_ML;
  for (const char* p = s; *p; p++) { char b[2] = {*p, 0}; gxText(b, cx, y, dd, col, f); cx += gxTextW(b, f) + sp; }
}

// ------------------------------------------------------------------ layout (screen pixels, per orientation)
struct HzR { int16_t x, y, w, h; };
struct HzGeo {
  bool por;
  HzR title, volt, speed, left, right, pill, bar, panel, phead, pband, pdisc, pbars;
  int discR;
};
static HzGeo HG;
static void hzGeo() {
  HzGeo& g = HG = HzGeo();
  g.por = t4::portrait();
  if (!g.por) {                                            // 600 x 450: the design x 1.25, y x 1.4
    g.title = {0, 0, 420, 64}; g.volt = {420, 8, 168, 44};
    g.speed = {150, 78, 300, 200};
    g.left = {19, 117, 118, 128}; g.right = {464, 117, 118, 128};
    g.pill = {145, 298, 310, 49}; g.bar = {15, 377, 570, 56};
    g.panel = {18, 67, 565, 288};
    g.phead = {36, 78, 528, 70}; g.pband = {36, 150, 320, 140}; g.pdisc = {354, 142, 124, 124}; g.discR = 62;
    g.pbars = {35, 309, 530, 22};
  } else {                                                 // 450 x 600: speed on top, the cards below it
    g.title = {0, 0, 300, 64}; g.volt = {300, 8, 138, 44};
    g.speed = {60, 72, 330, 228};
    g.left = {20, 312, 200, 112}; g.right = {230, 312, 200, 112};
    g.pill = {40, 440, 370, 50}; g.bar = {12, 516, 426, 70};
    g.panel = {14, 70, 422, 426};
    g.phead = {32, 82, 386, 70}; g.pband = {32, 158, 386, 150}; g.pdisc = {161, 304, 128, 128}; g.discR = 62;   // badge under the band
    g.pbars = {32, 446, 386, 26};
  }
}
static void hzPanels(const HzPanel* p, int n, bool road) { gHzNPan = n > 8 ? 8 : n; for (int i = 0; i < gHzNPan; i++) gHzPan[i] = p[i]; gHzRoad = road; }
static HzPanel hzP(const HzR& r, int rad, uint32_t col, uint8_t a) { HzPanel p = {r.x, r.y, r.w, r.h, (int16_t)rad, col, a}; return p; }

// ------------------------------------------------------------------ shared parts
static void hzTitle(const View& v) {
  char volt[12] = "";
  if (v.hasVolt) snprintf(volt, sizeof volt, "%.1f V", v.volt);
  char key[40]; snprintf(key, sizeof key, "%s|%d|%d", volt, (int)gHzScene, (int)HG.por);
  if (!gxChg(1, key)) return;
  const HzR& t = HG.title;
  hzFill(t.x, t.y, t.w, t.h);
  hzSpaced("EASYSCREEN", 20, 12, GX_TL, hzEnv(3), &lv_font_montserrat_16, 3);
  hzSpaced("HORIZON", 20, 30, GX_TL, 0xF4F8FF, &font_hz30, 6);
  const HzR& r = HG.volt;
  hzFill(r.x, r.y, r.w, r.h);
  if (volt[0]) gxText(volt, r.x + r.w, r.y + r.h / 2, GX_MR, 0xF0F6FF, &lv_font_montserrat_24);
}
struct HzCell { char t[12], v[16]; int8_t act; uint8_t span; uint32_t vc; };   // act: -1 none, 0 mute, 1 lock out, 2 menu
static HzCell hzCell(const char* t, const char* v, int8_t act, uint8_t span, uint32_t vc) {
  HzCell c; strlcpy(c.t, t, sizeof c.t); strlcpy(c.v, v, sizeof c.v); c.act = act; c.span = span; c.vc = vc; return c;
}
static void hzBar(const HzCell* c, int n, const char* key, bool muteAnywhere) {
  if (!gxChg(7, key)) return;
  const HzR& b = HG.bar;
  hzFill(b.x, b.y, b.w, b.h);
  gxHitClear();
  if (muteAnywhere) gxHit(0, 0, gxW, b.y - 4, tapMute, 0, "screen (mute)");
  int units = 0; for (int i = 0; i < n; i++) units += c[i].span ? c[i].span : 1;
  int x = b.x;
  for (int i = 0; i < n; i++) {
    const int cw = b.w * (c[i].span ? c[i].span : 1) / units, cx = x + cw / 2;
    if (i) gxFillRect(x, b.y + 10, 1, b.h - 20, 0x1E2634);
    if (c[i].v[0]) {
      gxText(c[i].t, cx, b.y + b.h / 2 - 11, GX_MC, 0xD8E4EB, &lv_font_montserrat_16);
      gxText(c[i].v, cx, b.y + b.h / 2 + 12, GX_MC, c[i].vc, &lv_font_montserrat_16);
    } else gxText(c[i].t, cx, b.y + b.h / 2, GX_MC, 0xE8EEF4, &lv_font_montserrat_28);
    if (c[i].act == 2) gxHit(x, b.y - 6, cw, b.h + 12, goPage, PG_MENU, "menu");
    else if (c[i].act >= 0) gxHit(x, b.y - 6, cw, b.h + 12, sendCmd, c[i].act, c[i].t);
    x += cw;
  }
}
static void hzStatusCells(const View& v, const Snap& s, HzCell* c) {
  const bool shot = ::gShot, pair = pairingActive() && !shot;
  const uint32_t ok = hzEnv(3), off = 0x96A0AA, warn = 0xFFB45C;
  char m[12]; strlcpy(m, gModelTxt[0] ? gModelTxt : "DETECTOR", sizeof m); for (char* p = m; *p; p++) *p = toupper(*p);
  const bool linked = v.connected || shot;
  c[0] = hzCell(m, linked ? (v.mode == M_NODATA ? "NO DATA" : "LINKED") : (v.linkOn ? "SEARCHING" : "LINK OFF"), -1, 1,
                (!linked || v.mode == M_NODATA) ? warn : ok);
  char pv[16];
  if (pair) { int ps = pairingSecsLeft(); snprintf(pv, sizeof pv, "PAIR %d:%02d", ps / 60, ps % 60); }
  else strcpy(pv, (gPhone > 0 || shot) ? "LINKED" : "NONE");
  c[1] = hzCell("PHONE", pv, -1, 1, (gPhone > 0 || shot || pair) ? ok : off);
  const bool gps = linked && s.tel.hasSpeed && v.mode != M_NODATA;
  c[2] = hzCell("GPS", gps ? "ACTIVE" : "NO FIX", -1, 1, gps ? ok : off);
  const r8::DetSettings& d = s.det;
  char mode[16];
  if (!linked || d.displayMode == r8::DM_SCAN || d.displayMode == r8::DM_TIME || ds1Now()) strcpy(mode, "SCAN");
  else { strlcpy(mode, r8::CITY_NAMES[d.cityMode & 3], sizeof mode); for (char* p = mode; *p; p++) *p = toupper(*p); }
  c[3] = hzCell("MODE", mode, -1, 1, strcmp(mode, "SCAN") ? ok : off);
  c[4] = hzCell("MENU", "SETTINGS", 2, 1, off);
}

// ------------------------------------------------------------------ idle (driving)
static void thBuildIdle(lv_obj_t* scr, const r8::DetSettings&) { hzGeo(); gxNewScreen(scr); }
static void thBuildAlert(lv_obj_t* scr, const r8::DetSettings&) { A = AlertUi(); hzGeo(); gxNewScreen(scr); }

static void thUpdateIdle(const View& v, const Snap& s) {
  char key[96];
  snprintf(key, sizeof key, "hzidle|%d|%d", (int)gHzScene, (int)HG.por);
  if (gxChg(0, key)) {
    const HzPanel P[] = {hzP(HG.left, 19, 0x07101B, 65), hzP(HG.right, 19, 0x07101B, 65), hzP(HG.pill, HG.pill.h / 2, 0x08111C, 80),
                         hzP(HG.bar, 15, 0x080E18, 100)};
    hzPanels(P, 4, true);
    for (int i = 1; i < 32; i++) gxKey[i][0] = 0;
    hzFill(0, 0, gxW, gxH);
  }
  hzTitle(v);
  const bool shot = ::gShot;
  const r8::DetSettings& d = s.det;
  const bool data = (v.connected || shot) && v.mode != M_NODATA;
  char head[8] = "", spd[8] = "--";
  if (data && !v.heading.empty()) strlcpy(head, v.heading.c_str(), sizeof head);
  if (data && s.tel.hasSpeed) snprintf(spd, sizeof spd, "%d", d.kmh ? (int)lroundf(s.tel.speed * 1.609344f) : s.tel.speed);
  snprintf(key, sizeof key, "%s|%s|%d", head, spd, (int)d.kmh);
  if (gxChg(2, key)) {
    const HzR& r = HG.speed;
    hzFill(r.x, r.y, r.w, r.h);
    const int cx = r.x + r.w / 2;
    hzSpaced(head, cx, r.y + 14, GX_MC, hzEnv(3), &lv_font_montserrat_24, 7);
    gxText(spd, cx, r.y + r.h / 2 + 6, GX_MC, 0xFFFFFF, &font_hz130);
    hzSpaced(d.kmh ? "KM/H" : "MPH", cx, r.y + r.h - 16, GX_MC, hzEnv(3), &lv_font_montserrat_24, 7);
  }
  // the cards: detector (left), phone (right)
  const bool good = (v.connected || shot) && v.mode != M_NODATA;
  const char* stTxt = (v.connected || shot) ? (v.mode == M_NODATA ? "No data" : "Linked") : (v.linkOn ? "Searching" : "Link off");
  auto card = [&](int part, const HzR& r, const char* label, const char* big, const char* small, bool on, uint32_t dot) {
    char k2[64]; snprintf(k2, sizeof k2, "%s|%s|%s|%d", label, big, small, (int)on);
    if (!gxChg(part, k2)) return;
    hzFill(r.x, r.y, r.w, r.h);
    const int px = r.x + 16;
    gxText(label, px, r.y + 26, GX_ML, hzEnv(3), &lv_font_montserrat_16);
    char b[16]; strlcpy(b, big, sizeof b); gxCut(b, &font_hz30, r.w - 28);
    gxText(b, px, r.y + r.h / 2 + 4, GX_ML, 0xFFFFFF, &font_hz30);
    gxCircle(px + 4, r.y + r.h - 24, 4, dot);
    gxText(small, px + 14, r.y + r.h - 24, GX_ML, on ? 0xB7DDCB : 0xAAB2BA, &lv_font_montserrat_16);
  };
  card(3, HG.left, "Detector", gModelTxt[0] ? gModelTxt : "--", stTxt, good, good ? 0x7CF1B8 : 0xFFB45C);
  const bool pair = pairingActive() && !shot, ph = gPhone > 0 || shot;
  char pst[16];
  if (pair) { int ps = pairingSecsLeft(); snprintf(pst, sizeof pst, "%d:%02d left", ps / 60, ps % 60); }
  else strcpy(pst, ph ? "Relay on" : "Not linked");
  card(4, HG.right, "Phone", pair ? "Pairing" : ph ? "Linked" : "None", pst, ph || pair, ph || pair ? 0x7CF1B8 : 0x96A0AA);
  // status pill
  char pill[48]; bool okPill = false;
  if (!v.linkOn) strcpy(pill, "Radar link is off");
  else if (!(v.connected || shot)) strcpy(pill, "Looking for the detector");
  else if (v.mode == M_NODATA) strcpy(pill, "No data from the detector");
  else { strcpy(pill, "No active radar alerts"); okPill = true; }
  snprintf(key, sizeof key, "%s|%d", pill, (int)okPill);
  if (gxChg(5, key)) {
    const HzR& r = HG.pill;
    hzFill(r.x, r.y, r.w, r.h);
    const int cy = r.y + r.h / 2, ix = r.x + 28;
    if (okPill) { gxLine(ix - 7, cy, ix - 2, cy + 6, 0x8CE4BB, 3); gxLine(ix - 2, cy + 6, ix + 9, cy - 6, 0x8CE4BB, 3); }
    else gxCircle(ix, cy, 5, 0xFFB45C);
    char t[48]; strlcpy(t, pill, sizeof t); gxCut(t, &lv_font_montserrat_20, r.w - 70);
    gxText(t, r.x + r.w / 2 + 14, cy, GX_MC, 0xDFEDF2, &lv_font_montserrat_20);
  }
  HzCell c[5]; hzStatusCells(v, s, c);
  char bk[200]; int bl = 0;
  for (int i = 0; i < 5; i++) bl += snprintf(bk + bl, sizeof bk - bl, "%s%s%06x|", c[i].t, c[i].v, (unsigned)c[i].vc);
  hzBar(c, 5, bk, false);
  gxFlush();
}

// ------------------------------------------------------------------ alert (and speed camera)
static void thUpdateAlert(const View& v, const Snap& s) {
  const r8::DetSettings& d = s.det;
  char head[32] = "RADAR ALERT", band[16] = "", sub[40] = "";
  char dir = 'N'; int str = 0; bool muted = false, lockedOut = false, laser = false, jamming = false, showLock = false, locked = false;
  const char* mt = "MUTE";
  if (v.mode == M_CAM) {
    strcpy(head, v.camKind == "REDLIGHT" ? "RED LIGHT CAMERA" : v.camKind == "SPEEDCAM" ? "SPEED CAMERA" : "CAMERA");
    if (v.camDist >= 0) snprintf(band, sizeof band, "%d", v.camDist); else strcpy(band, "CAM");
    if (v.camDist >= 0) strcpy(sub, v.camLimit > 0 ? "ft" : "feet ahead");
    if (v.camLimit > 0) { char t[20]; snprintf(t, sizeof t, "%sLIMIT %d", sub[0] ? "   " : "", v.camLimit); strlcat(sub, t, sizeof sub); }
    dir = 'F'; str = v.camDist < 0 ? 4 : v.camDist <= 250 ? 8 : 8 - v.camDist / 250; if (str < 1) str = 1;
    strcpy(A.muteCmd, "BTreqMUTE:1"); A.lockCmd[0] = 0;
  } else {
    const int p = r8::primaryAlert(s.alerts);
    if (p < 0) return;
    const r8::Alert& a = s.alerts.alerts[p];
    const r8::BandGrp bg = r8::bandGroup(a.band);
    const int n = (int)s.alerts.alerts.size();
    muted = a.muteVal >= 2 && a.muteVal <= 6;
    lockedOut = a.muteVal == 3 || a.muteVal == 4;
    laser = bg == r8::BG_LASER;
    std::string bn = r8::prettyBand(a.band);
    if (bg == r8::BG_GATSO) bn = "GATSO";
    strlcpy(band, bn.c_str(), sizeof band);
    if (a.hasFreq) snprintf(sub, sizeof sub, "%.3f GHz", a.freqGhz);
    if (laser && d.laserGunId && a.laserId >= 0 && a.laserId < 20) strlcpy(sub, GX_GUNS[a.laserId], sizeof sub);
    dir = a.dir; str = a.strength;
    const bool jam = laser && a.hasRcv;
    jamming = jam && a.alertId == 2 && !(gDisarmMs && millis() - gDisarmMs < 3000);
    strcpy(head, laser ? "LASER ALERT" : "RADAR ALERT");
    const bool isMuted = gxMutedNow(a);
    if (jamming) strcpy(head, "JAMMING");
    else if (lockedOut) strcpy(head, "LOCKED OUT");
    else if (isMuted || muted) strcpy(head, "MUTED");
    if (n > 1) { char t[12]; snprintf(t, sizeof t, "    1/%d", n); strlcat(head, t, sizeof head); }
    locked = lockedOut;
    showLock = gxCommands(d, a, isMuted);
    mt = isMuted ? "UNMUTE" : "MUTE";
    if (jam) { if (jamming) { strcpy(A.muteCmd, "BTreqMUTE:4"); mt = "DISARM"; } A.lockCmd[0] = 0; showLock = false; }
    muted = muted || isMuted;
  }
  uint32_t acc = laser || jamming ? 0xFF6B6B : 0xFFB45C, panel = laser || jamming ? 0x2A1616 : 0x271B1A, disc = laser || jamming ? 0x401E1E : 0x3D2317;
  uint32_t subc = laser || jamming ? 0xF6C9C9 : 0xF4D6B9, off = 0x3D3932;
  if (lockedOut || muted) { acc = 0x9AA3AD; panel = 0x1C2026; disc = 0x2A3038; subc = 0xB8C0C8; off = 0x30353C; }
  char key[128];
  snprintf(key, sizeof key, "hzalert|%d|%d|%06x|%06x", (int)gHzScene, (int)HG.por, (unsigned)panel, (unsigned)acc);
  if (gxChg(0, key)) {
    const HzR& P = HG.panel;
    const HzPanel pn[] = {hzP(P, 25, panel, 100), hzP(HG.bar, 15, 0x080E18, 100)};
    hzPanels(pn, 2, false);
    for (int i = 1; i < 32; i++) gxKey[i][0] = 0;
    hzFill(0, 0, gxW, gxH);
    gxRoundFrame(P.x, P.y, P.w, P.h, 25, 2, acc, panel);
  }
  hzTitle(v);
  // head line and speed
  char spd[8] = "";
  if (s.tel.hasSpeed) snprintf(spd, sizeof spd, "%d", d.kmh ? (int)lroundf(s.tel.speed * 1.609344f) : s.tel.speed);
  snprintf(key, sizeof key, "%s|%s|%06x", head, spd, (unsigned)acc);
  if (gxChg(2, key)) {
    const HzR& r = HG.phead;
    gxFillRect(r.x, r.y, r.w, r.h, panel);
    char h[32]; strlcpy(h, head, sizeof h);
    hzSpaced(h, r.x, r.y + 18, GX_ML, acc, &lv_font_montserrat_20, 3);
    if (spd[0]) {
      gxText(spd, r.x + r.w, r.y + 22, GX_MR, 0xF5F7FA, &font_mont_b48);
      gxText(d.kmh ? "KM/H" : "MPH", r.x + r.w, r.y + 56, GX_MR, 0xA8B0B7, &lv_font_montserrat_16);
    }
  }
  // band and the line under it
  snprintf(key, sizeof key, "%s|%s|%06x|%06x", band, sub, (unsigned)acc, (unsigned)subc);
  if (gxChg(3, key)) {
    const HzR& r = HG.pband;
    gxFillRect(r.x, r.y, r.w, r.h, panel);
    static const lv_font_t* const BIG[] = {&font_hz104, &font_mont_b56, &font_mont_b48, &font_hz30};
    char b[16]; strlcpy(b, band, sizeof b);
    const lv_font_t* f = gxPick(b, r.w - 8, r.h - 40, BIG, 4);
    gxText(b, r.x, r.y + (r.h - 40) / 2, GX_ML, acc, f);
    char t[40]; strlcpy(t, sub, sizeof t); gxCut(t, &font_hz30, r.w - 8);
    gxText(t, r.x + 6, r.y + r.h - 18, GX_ML, subc, &font_hz30);
  }
  // direction badge
  snprintf(key, sizeof key, "%c|%06x|%06x", dir, (unsigned)acc, (unsigned)disc);
  if (gxChg(6, key)) {
    const HzR& r = HG.pdisc; const int cx = r.x + r.w / 2, cy = r.y + r.h / 2, R = HG.discR;
    gxFillRect(r.x - 2, r.y - 2, r.w + 4, r.h + 4, panel);
    gxCircle(cx, cy, R, disc); gxCircle(cx, cy, R, acc, 2);
    if (dir == 'F' || dir == 'R') {
      const int sg = dir == 'F' ? 1 : -1, tipY = cy - sg * 44, baseY = cy - sg * 4, stemY = cy + sg * 30;
      gxTriangle(cx, tipY, cx - 40, baseY, cx + 40, baseY, acc);
      gxFillRect(cx - 21, sg > 0 ? baseY : stemY, 43, abs(stemY - baseY) + 1, acc);
    } else if (dir == 'S') {
      gxTriangle(cx - 46, cy, cx - 16, cy - 26, cx - 16, cy + 26, acc); gxTriangle(cx + 46, cy, cx + 16, cy - 26, cx + 16, cy + 26, acc);
      gxFillRect(cx - 17, cy - 9, 35, 19, acc);
    } else { gxCircle(cx, cy, 18, acc, 3); gxCircle(cx, cy, 7, acc); }   // no direction from this detector
  }
  // strength bars
  snprintf(key, sizeof key, "%d|%06x|%06x", str, (unsigned)acc, (unsigned)off);
  if (gxChg(10, key)) {
    const HzR& r = HG.pbars; const int gap = 8, w = (r.w - 7 * gap) / 8;
    for (int i = 0; i < 8; i++) gxRound(r.x + i * (w + gap), r.y, w, r.h, 4, i < str ? acc : off);
  }
  // bottom bar: MUTE (and LOCK OUT), or the status cells when the alert buttons are off
  HzCell c[5]; int nc;
  if (true) {                                             // the T4 always shows its alert buttons
    c[0] = hzCell(mt, "", 0, showLock ? 3 : 5, 0); nc = 1;
    if (showLock) { c[1] = hzCell(locked ? "UNLOCK" : "LOCK OUT", "", 1, 2, 0); nc = 2; }
  } else { hzStatusCells(v, s, c); nc = 4; }
  snprintf(key, sizeof key, "%d|%s|%s|%d|%s", nc, c[0].t, nc > 1 ? c[1].t : "", 1, A.lockCmd);
  hzBar(c, nc, key, true);
  gxFlush();
}

// ------------------------------------------------------------------ Menu > Horizon Settings
static const char* thMenuTitle() { return "Horizon Settings"; }
static const char* thMenuValue() { return HZ_SCENE_NAMES[gHzScene & 3]; }
static uint32_t thAccent(uint32_t def) { (void)def; return HZ_ENV[gHzScene & 3][3]; }   // menus take the scene's light colour
static void thLoad() { gHzScene = prefs.getUChar("hzscene", 0) & 3; }
static void hzSetTap(intptr_t i) { gHzScene = (uint8_t)(i & 3); prefs.putUChar("hzscene", gHzScene); rebuild = true; }
static void thColorsBuild(lv_obj_t* scr, const r8::DetSettings& d) {
  thBuildPage(scr, thAccent(0), "HORIZON SETTINGS", HZ_SCENE_NAMES, 4, hzSetTap);
  (void)d;
}
static void thColorsUpdate(const r8::DetSettings&) {
  for (int i = 0; i < 4; i++) thValue(i, i == gHzScene ? "In use" : "", HZ_ENV[i][3]);
}
