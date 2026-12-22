// cyd_scope.h - the "Scope" theme of the CYD: the detector drawn as a radar scope (PPI). A round scope with a turning sweep
// and your car in the middle; every alert is a blip. Where a blip sits around the car is its direction (front = up), how far
// it is from the car is its signal strength (a stronger signal sits closer to the car) and its colour is the band (amber for
// X / K / MRCD / cameras, red for Ka and laser). The panel on the right has the compass, the main alert's band, frequency
// and signal bars, the other alerts and a LOCK OUT / MUTE button. Speed sits in the top-left corner, the menu button in the
// bottom-left corner. Phosphor colour (green, cyan, white, night), speed and compass are set in Menu > Scope Settings.
// Compiled only with -DCYD_SCOPE=1 (envs cyd_scope, cyd_scope_demo). Included by cyd_ui.h, which uses scopeIdle() and
// scopeAlert() instead of idleScreen() and alertScreen(). Menus, picker, pairing, Wi-Fi update, touch calibration and
// layouts are the same code as the default CYD build.
//
// Layout (320 x 240, landscape):
//   scope: centre (120, 120), radius 108. FRONT over it, REAR under it. Speed in the top-left corner outside the circle,
//          MUTED / LOCKED in the top-right corner, the menu button in the bottom-left corner.
//   panel: x 246..318: compass (y 2..32), a line, the head label, band, frequency, 8 signal bars (y 115..199), the other
//          alerts or the voltage (y 201..215), and the sensitivity mode + phone (idle) or LOCK OUT / MUTE (alert) at the bottom.
// Tapping the scope during an alert mutes / unmutes (Alert Buttons on). A detector that reports Side lights both sides.
// The font is Share Tech Mono (SIL Open Font License 1.1, Carrois Type Design), made with tools/make_gfxfont.py.
#pragma once
#include "ShareTechMono7pt7b.h"
#include "ShareTechMono12pt7b.h"
#include "ShareTechMono16pt7b.h"

static const Fnt SM7 = {&ShareTechMono7pt7b, 0, 1}, SM12 = {&ShareTechMono12pt7b, 0, 1},
                 SM16 = {&ShareTechMono16pt7b, 0, 1};
static const Fnt* const SC_BIG[] = {&SM16, &SM12, &SM7};
static const Fnt* const SC_MID[] = {&SM12, &SM7};
static const Fnt* const SC_SM[] = {&SM7};
static const Fnt* const SC_TINY[] = {&SM7};   // 7 pt is the smallest size that stays readable (5 and 6 pt turn O into D)

// Phosphor palettes (gScPh): bright, mid, ring, grid, scope face, screen, sweep trail 1 and 2, unlit bar.
#include "../scope_style.h"
struct ScCol { uint16_t hi, mid, ring, grid, face, bg, t2, t3, off; };
static ScCol scCol() {
  const ScPal& p = SC_PAL[gScPh & 3];
  return {u565(p.hi), u565(p.mid), u565(p.ring), u565(p.grid), u565(p.face), u565(p.bg), u565(p.t2), u565(p.t3), u565(p.off)};
}
static const uint16_t SC_AMBER = RGB(255, 176, 32), SC_RED = RGB(255, 64, 64);
static uint16_t scBandCol(r8::BandGrp b) { return (b == r8::BG_KA || b == r8::BG_LASER) ? SC_RED : SC_AMBER; }

static const int SC_CX = scopeStyle::cydCenterX, SC_CY = scopeStyle::cydCenterY, SC_R = scopeStyle::cydRadius;
static void scPt(int deg, int r, int& x, int& y) {
  const float a = deg * 0.0174533f;
  x = SC_CX + (int)lroundf(r * sinf(a)); y = SC_CY - (int)lroundf(r * cosf(a));
}

// ------------------------------------------------------------------ the scope
struct ScBlip { int16_t x, y; uint16_t c; bool big; };
static ScBlip gScBl[8];
static int gScNb = 0;
static bool gScLaser = false;           // rim drawn red, no sweep
static int gScTrail[3] = {300, 294, 288};
static bool gScTrailOn = false;         // the trail is on the screen (else the next step draws it without erasing)
static uint32_t gScSweepMs = 0;

static void scCar(const ScCol& p) {
  tft.fillTriangle(SC_CX, SC_CY - 10, SC_CX + 7, SC_CY + 8, SC_CX, SC_CY + 3, p.hi);
  tft.fillTriangle(SC_CX, SC_CY - 10, SC_CX - 7, SC_CY + 8, SC_CX, SC_CY + 3, p.hi);
}
static void scGrid(const ScCol& p) {                       // everything inside the face that the sweep can draw over
  tft.drawCircle(SC_CX, SC_CY, 36, p.grid);
  tft.drawCircle(SC_CX, SC_CY, 72, p.grid);
  tft.drawFastVLine(SC_CX, SC_CY - 106, 213, p.grid);
  tft.drawFastHLine(SC_CX - 106, SC_CY, 213, p.grid);
  for (int i = 0; i < 12; i++) { int x1, y1, x2, y2; scPt(i * 30, 100, x1, y1); scPt(i * 30, 106, x2, y2); tft.drawLine(x1, y1, x2, y2, p.mid); }
}
static void scBlips() {
  for (int i = 0; i < gScNb; i++) {
    const ScBlip& b = gScBl[i];
    tft.drawCircle(b.x, b.y, b.big ? 10 : 8, dim565(b.c, 55));
    tft.fillCircle(b.x, b.y, b.big ? 5 : 4, b.c);
  }
}
static void scFace(const ScCol& p) {                       // the whole scope, fresh
  tft.fillCircle(SC_CX, SC_CY, SC_R, p.face);
  if (gScLaser) for (int i = 0; i < 3; i++) tft.drawCircle(SC_CX, SC_CY, SC_R - i, SC_RED);
  else { tft.drawCircle(SC_CX, SC_CY, SC_R, p.ring); tft.drawCircle(SC_CX, SC_CY, SC_R - 1, p.ring); }
  scGrid(p);
  gScTrailOn = false;
  scBlips();
  scCar(p);
}
static void scLine(int deg, uint16_t c) { int x1, y1, x2, y2; scPt(deg, 13, x1, y1); scPt(deg, 99, x2, y2); tft.drawLine(x1, y1, x2, y2, c); }
// One sweep step every 50 ms (6 degrees, a turn in 3 s): erase the oldest trail line, put back what it crossed (grid,
// blips, car), draw the three trail lines. Only these few lines are sent to the display.
static void scSweep(const ScCol& p) {
  if (gScLaser) return;
  const uint32_t now = millis();
  if (gScTrailOn && now - gScSweepMs < 50) return;
  gScSweepMs = now;
  if (gScTrailOn) {
    scLine(gScTrail[2], p.face);
    gScTrail[2] = gScTrail[1]; gScTrail[1] = gScTrail[0]; gScTrail[0] = (gScTrail[0] + 6) % 360;
    scGrid(p);
  }
  scLine(gScTrail[2], p.t3); scLine(gScTrail[1], p.t2); scLine(gScTrail[0], p.hi);
  gScTrailOn = true;
  scBlips();
  scCar(p);
}
// Blips: one per alert (Side = both sides), the main alert a little bigger. Strength 8 sits next to the car, 1 near the rim.
static void scAddBlip(char dir, int strength, uint16_t c, bool big) {
  const int s = strength < 1 ? 1 : strength > 8 ? 8 : strength;
  const int r = 16 + (8 - s) * 11;
  auto one = [&](int deg) { if (gScNb >= 8) return; int x, y; scPt(deg, r, x, y); gScBl[gScNb++] = {(int16_t)x, (int16_t)y, c, big}; };
  if (dir == 'S') { one(90); one(270); } else one(dir == 'R' ? 180 : 0);
}

// ------------------------------------------------------------------ corners and panel
static void scScreen(const ScCol& p) {                     // the background, FRONT / REAR, the menu button: once per screen
  char key[24]; snprintf(key, sizeof key, "scr%d", gScPh);
  if (!chg(13, key)) return;
  for (int i = 0; i < 24; i++) if (i != 13) ck[i][0] = 0;  // everything repaints over it
  tft.fillScreen(p.bg);
  drawT("FRONT", SC_CX, 6, MC_DATUM, p.mid, SM7);
  drawT("REAR", SC_CX, 234, MC_DATUM, p.ring, SM7);
  tft.fillRoundRect(4, 215, 21, 21, 3, p.face);
  tft.drawRoundRect(4, 215, 21, 21, 3, p.ring);
  for (int i = 0; i < 3; i++) tft.fillRect(9, 220 + i * 5, 11, 2, p.hi);
  tft.drawFastHLine(246, 34, 72, p.grid);
}
static void scSpeed(const View& v, const Snap& s, const ScCol& p) {
  char big[8] = "", unit[8] = "";
  if (gScMph) {
    const bool data = v.connected && v.mode != M_NODATA && v.mode != M_SEARCH && r8::speedAvailable(s.tel.hasSpeed, s.det);
    if (data) snprintf(big, sizeof big, "%d", r8::displaySpeed(s.tel.speed, s.det)); else strcpy(big, "--");
    strcpy(unit, s.det.kmh ? "KM/H" : "MPH");
  }
  char key[32]; snprintf(key, sizeof key, "%s|%s", big, unit);
  if (!chg(0, key)) return;
  if (!big[0]) { tft.fillRect(2, 2, 46, 41, p.bg); return; }
  textBox(2, 2, 46, 26, big, p.hi, SC_MID, 2, ML_DATUM, p.bg);
  textBox(3, 28, 40, 14, unit, p.mid, SC_TINY, 1, ML_DATUM, p.bg);
}
static void scCompass(const View& v, const Snap& s, const ScCol& p) {
  char h[8] = "";
  if (gScCmp) strlcpy(h, v.connected && s.tel.hasHeading ? s.tel.heading.c_str() : "--", sizeof h);
  if (!chg(1, h)) return;
  if (!h[0]) { tft.fillRect(246, 2, 72, 30, p.bg); return; }
  textBox(246, 2, 48, 30, h, p.hi, SC_MID, 2, ML_DATUM, p.bg);
  textBox(294, 10, 24, 14, "HDG", p.mid, SC_TINY, 1, MR_DATUM, p.bg);
}
static void scBars(int n, uint16_t on, const ScCol& p) {
  char key[24]; snprintf(key, sizeof key, "%d|%u", n, (unsigned)on);
  if (!chg(10, key)) return;
  for (int i = 0; i < 8; i++) tft.fillRect(250, 192 - i * 11, 22 + i * 6, 7, i < n ? on : p.off);
}
static void scText(int part, int y, int h, const char* s, uint16_t col, const Fnt* const* f, int n, const ScCol& p) {
  char key[64]; snprintf(key, sizeof key, "%s|%u", s, (unsigned)col);
  if (!chg(part, key)) return;
  if (!s[0]) { tft.fillRect(246, y, 72, h, p.bg); return; }
  textBox(246, y, 72, h, s, col, f, n, ML_DATUM, p.bg);
}
static void scCorner(const char* s, uint16_t col, const ScCol& p) {   // MUTED / LOCKED, top-right corner of the scope
  char key[32]; snprintf(key, sizeof key, "%s|%u", s, (unsigned)col);
  if (!chg(12, key)) return;
  if (!s[0]) { tft.fillRect(190, 2, 48, 14, p.bg); return; }
  textBox(190, 2, 48, 14, s, col, SC_TINY, 1, MR_DATUM, p.bg);
}
// Bottom of the panel. Idle: the sensitivity mode (or pairing) and the phone. Alert: one button, LOCK OUT / UNLOCK where the
// detector can lock out this alert, else MUTE / UNMUTE. Also owns the touch areas.
static void scBottom(bool alert, const char* btn, uint8_t btnAct, const char* word, bool phone, const ScCol& p, const char* leftBtn = "") {
  char pm[12]; piMarkText(gPv, pm, sizeof pm);
  char key[64]; snprintf(key, sizeof key, "%d|%s|%d|%s|%d|%d|%s|%s", (int)alert, btn, (int)btnAct, word, (int)phone, (int)gAlertBtns, pm, leftBtn);
  if (!chg(7, key)) return;
  tft.fillRect(246, 216, 74, 24, p.bg);
  hitClear();
  if (alert && gAlertBtns) hitAdd(SC_CX - SC_R, SC_CY - SC_R, 2 * SC_R, 2 * SC_R, A_MUTE);   // tap the scope: mute / unmute (tested last)
  hitAdd(0, 192, 48, 48, A_MENU);                                                          // the whole corner, not just the 21 px icon
  if (alert) {
    if (!gAlertBtns || !btn[0]) return;
    tft.fillRoundRect(246, 216, 72, 22, 3, p.face);
    tft.drawRoundRect(246, 216, 72, 22, 3, p.ring);
    char t[12]; strlcpy(t, btn, sizeof t); cut(t, SM7, 66);
    drawT(t, 282, 227, MC_DATUM, p.hi, SM7);
    hitAdd(240, 208, 80, 32, btnAct);
    if (leftBtn[0]) {                                              // a second button (the Pi's POLICE), left of the panel
      tft.fillRoundRect(52, 216, 72, 22, 3, p.face);
      tft.drawRoundRect(52, 216, 72, 22, 3, p.ring);
      strlcpy(t, leftBtn, sizeof t); cut(t, SM7, 66);
      drawT(t, 88, 227, MC_DATUM, p.hi, SM7);
      hitAdd(48, 208, 80, 32, A_MUTE);                              // piHitsRemap: POLICE
    }
    return;
  }
  if (!pm[0]) {
    textBox(246, 220, 48, 16, word, p.mid, SC_SM, 2, ML_DATUM, p.bg);
    textBox(294, 220, 24, 16, "PH", phone ? p.hi : p.grid, SC_TINY, 1, MR_DATUM, p.bg);
    return;
  }
  // the Pi box is linked too: "PH+PI" (or "+PI 2", "+PI !"), the sensitivity word gets less room
  char ph[12]; snprintf(ph, sizeof ph, "%s%s", phone ? "PH" : "", pm);
  for (char* c = ph; *c; c++) if (*c == ' ') memmove(c, c + 1, strlen(c));      // "PH+PI2": no room for spaces
  textBox(246, 220, 30, 16, word, p.mid, SC_TINY, 1, ML_DATUM, p.bg);
  textBox(276, 220, 42, 16, ph, gPv.link == 2 ? K_RED : gPv.down ? RGB(255, 176, 0) : RGB(143, 182, 255), SC_TINY, 1, MR_DATUM, p.bg);
}
// Base + blips: repaints the whole face when the blips or the laser rim change.
static void scScope(const ScCol& p, bool laser) {
  char key[96]; int kl = snprintf(key, sizeof key, "%d|%d|", (int)laser, gScPh);
  for (int i = 0; i < gScNb && kl < (int)sizeof key - 16; i++) kl += snprintf(key + kl, sizeof key - kl, "%d,%d,%u;", gScBl[i].x, gScBl[i].y, (unsigned)gScBl[i].c);
  if (chg(2, key)) { gScLaser = laser; scFace(p); }
  scSweep(p);
}
static const char* scWord(const View& v, const r8::DetSettings& d) {
  static char w[16];
  if (pairingActive() && !::gShot) { int s = pairingSecsLeft(); snprintf(w, sizeof w, "PR%d:%02d", s / 60, s % 60); return w; }
  if (!v.connected || v.mode == M_NODATA || d.displayMode == r8::DM_SCAN || d.displayMode == r8::DM_TIME || ds1Now()) return "";
  strlcpy(w, r8::CITY_NAMES[d.cityMode & 3], sizeof w);
  for (char* c = w; *c; c++) *c = toupper(*c);
  return w;
}

// ------------------------------------------------------------------ idle
static void scopeIdle(const View& v, const Snap& s) {
  const ScCol p = scCol();
  scScreen(p);
  gScNb = 0;
  scScope(p, false);
  scSpeed(v, s, p);
  scCompass(v, s, p);
  const char* head = !v.linkOn ? "LINK OFF" : !v.connected ? "SEARCHING" : v.mode == M_NODATA ? "NO DATA" : "READY";
  scText(4, 38, 14, head, p.mid, SC_TINY, 1, p);
  scText(5, 54, 34, "SCAN", p.hi, SC_BIG, 3, p);
  scText(6, 90, 16, v.connected ? "--.---" : "", p.mid, SC_SM, 2, p);
  scBars(0, p.hi, p);
  char ex[16] = "";
  if (v.connected && v.hasVolt) snprintf(ex, sizeof ex, "%.1fV", v.volt);
  scText(8, 201, 14, ex, p.mid, SC_TINY, 1, p);
  scCorner("", p.bg, p);
  scBottom(false, "", A_NONE, scWord(v, s.det), gPhone > 0 || ::gShot, p);
}

// ------------------------------------------------------------------ alert (and camera)
static void scopeAlert(const View& v, const Snap& s) {
  const r8::DetSettings& d = s.det;
  const ScCol p = scCol();
  if (gAlertBtns != btnsOn) { btnsOn = gAlertBtns; ck[7][0] = 0; }
  scScreen(p);
  scSpeed(v, s, p);
  scCompass(v, s, p);

  if (v.mode == M_CAM) {
    gScNb = 0;
    const int st = v.camDist < 0 ? 4 : v.camDist <= 250 ? 8 : 8 - v.camDist / 250;
    scAddBlip('F', st, SC_AMBER, true);
    scScope(p, false);
    scText(4, 38, 14, "CAMERA", p.mid, SC_TINY, 1, p);
    scText(5, 54, 34, v.camKind == "REDLIGHT" ? "RLC" : "CAM", SC_AMBER, SC_BIG, 3, p);
    char f[16] = ""; if (v.camDist >= 0) snprintf(f, sizeof f, "%d FT", v.camDist);
    scText(6, 90, 16, f, SC_AMBER, SC_SM, 2, p);
    scBars(st, SC_AMBER, p);
    char ex[16] = ""; if (v.camLimit > 0) snprintf(ex, sizeof ex, "LIMIT %d", v.camLimit);
    scText(8, 201, 14, ex, p.mid, SC_TINY, 1, p);
    scCorner("", p.bg, p);
    strcpy(muteCmd, "BTreqMUTE:1"); lockCmd[0] = 0;
    scBottom(true, "MUTE", A_MUTE, "", false, p);
    return;
  }

  const int pi = r8::primaryAlert(s.alerts);
  if (pi < 0) return;
  const r8::Alert& a = s.alerts.alerts[pi];
  const r8::BandGrp bg = r8::bandGroup(a.band);
  const bool lockedOut = a.muteVal == 3 || a.muteVal == 4;
  const bool muted = a.muteVal >= 2 && a.muteVal <= 6;
  auto tone = [&](uint16_t c, const r8::Alert& x) {
    const bool lo = x.muteVal == 3 || x.muteVal == 4, mu = x.muteVal >= 2 && x.muteVal <= 6;
    return lo ? K_LOCK : mu ? dim565(c, 45) : c;
  };
  const uint16_t c = tone(scBandCol(bg), a);

  // blips: the main alert last (on top), the others first
  gScNb = 0;
  for (size_t i = 0; i < s.alerts.alerts.size(); i++) {
    if ((int)i == pi) continue;
    const r8::Alert& o = s.alerts.alerts[i];
    scAddBlip(o.dir, o.strength, tone(scBandCol(r8::bandGroup(o.band)), o), false);
  }
  if (gPv.on && gScNb < 7) {                                   // a Pi box alert too: a blue blip on the left (no direction)
    const int st = gPv.str < 1 ? 1 : gPv.str > 8 ? 8 : gPv.str; int x, y; scPt(270, 16 + (8 - st) * 11, x, y);
    gScBl[gScNb++] = {(int16_t)x, (int16_t)y, (uint16_t)(gPv.kind == 'C' ? RGB(176, 102, 255) : RGB(47, 123, 255)), false};
  }
  scAddBlip(a.dir, a.strength, c, true);
  scScope(p, bg == r8::BG_LASER && !lockedOut);

  char head[16];
  const int n = (int)s.alerts.alerts.size();
  if (n > 1) snprintf(head, sizeof head, "ALERT 1/%d", n); else strcpy(head, "ALERT");
  scText(4, 38, 14, head, p.mid, SC_TINY, 1, p);

  std::string bn = r8::prettyBand(a.band);
  if (bg == r8::BG_LASER) bn = "LSR";
  else if (bg == r8::BG_GATSO) bn = "CAM";
  else if (bn == "K POP" || bn == "Ka POP") bn = "POP";
  scText(5, 54, 34, bn.c_str(), c, SC_BIG, 3, p);
  char f[16] = "";
  if (a.hasFreq) snprintf(f, sizeof f, "%.3f", a.freqGhz); else if (bg == r8::BG_LASER) strcpy(f, "LASER");
  scText(6, 90, 16, f, c, SC_SM, 2, p);
  scBars(a.strength, c, p);

  // under the bars: the next alert ("+1 K 24.150"), or how many more, or the laser gun
  static const char* const guns[20] = {"", "LTI 20/20", "STALKER", "RIEGL", "LASERALLY", "KUSTOM", "ATLANTA", "LAVEG", "SL700",
      "SCS-102", "TRAFFIPAT", "TRUSPEED", "STEALTH", "TRUCAM", "XLR", "DRAGONEYE", "DRAGONEYE", "POLISCAN", "S350", "POLISCAN"};
  char ex[24] = "";
  if (n == 2) {
    const r8::Alert& o = s.alerts.alerts[pi == 0 ? 1 : 0];
    std::string ob = r8::prettyBand(o.band);
    if (o.hasFreq) snprintf(ex, sizeof ex, "+%s %.3f", ob.c_str(), o.freqGhz); else snprintf(ex, sizeof ex, "+1 %s", ob.c_str());
  } else if (n > 2) snprintf(ex, sizeof ex, "+%d MORE", n - 1);
  else if (bg == r8::BG_LASER && d.laserGunId && a.laserId > 0 && a.laserId < 20) strlcpy(ex, guns[a.laserId], sizeof ex);
  const bool piLine = !ex[0] && gPv.on;                         // a Pi box alert too: under the bars, in blue
  if (piLine) snprintf(ex, sizeof ex, "+%s", piKindWord(gPv.kind));
  scText(8, 201, 14, ex, piLine ? RGB(143, 182, 255) : p.mid, SC_TINY, 1, p);

  bool isMuted = muteObserve(a, false);
  if (gMutePend >= 0) {
    if ((gMutePend == 1) == isMuted || millis() - gMutePendMs > 8000) gMutePend = -1; else isMuted = gMutePend == 1;
  }
  scCorner(lockedOut ? "LOCKED" : (isMuted || muted) ? "MUTED" : "", lockedOut ? K_LOCK : SC_AMBER, p);

  strcpy(muteCmd, isMuted ? "BTreqMUTE:0" : "BTreqMUTE:1");
  const bool lockable = r8::canLockOut(d, a.band) || lockedOut;
  std::string code = lockable ? r8::lockoutCode(a.band, a.freqStr) : std::string();
  if (!code.empty()) snprintf(lockCmd, sizeof lockCmd, "BTreqMMEM:%d,%s", lockedOut ? 0 : 1, code.c_str()); else lockCmd[0] = 0;
  if (!code.empty()) scBottom(true, lockedOut ? "UNLOCK" : "LOCK OUT", A_LOCK, "", false, p);
  else scBottom(true, isMuted ? "UNMUTE" : "MUTE", A_MUTE, "", false, p);
}
