// cyd_classic.h - the "Classic" theme of the CYD: the idle and alert screens of the original firmware (dark screen, rounded
// info box on the left, cyan-style direction arrow column, big frequency with "GHz" under it, 8 slanted signal segments, a
// divider and a status strip at the bottom with the MUTE button), drawn with TFT_eSPI's own Font 2 / 4 / 6 like the original.
// Compiled only with -DCYD_CLASSIC=1 (envs cyd_classic, cyd_classic_demo). Included by cyd_ui.h, which uses classicIdle() and
// classicAlert() instead of idleScreen() and alertScreen(). Everything else (menus, picker, pairing, Wi-Fi update, touch
// calibration, layouts, Info Box logos and car brands, MUTE / LOCK OUT) is the same code as the Uniden-look CYD build.
//
// Layout (320 x 240, landscape):   info box x 6..98   arrow x 104..158   right panel x 164..316   divider y 192
//   right panel rows: band label y 6..58 (Font 4 x2), state y 60..76 (Font 2), frequency y 78..126 (Font 6), GHz y 128..154
//   (Font 4), signal bar y 162..186; status strip y 196..239 with the buttons on its right.
// Colours: the frame and "CLEAR" follow the detector's own colour (accentRGB), never a fixed one. Band and arrow colours
// follow the detector's settings too (bandRGB / arrowRGB), like the Uniden-look screens.
// Every text sits in its own cleared box with a gap to the bars, the arrow, the info box frame and the buttons; the host
// simulator (test/cyd_classic_sim) checks that on the rendered pixels.
#pragma once
#include "../classic_style.h"

struct CFo { uint8_t font, size; };                                   // a TFT_eSPI built-in font and its size multiplier
static const CFo CF6 = {6, 1}, CF4x2 = {4, 2}, CF4 = {4, 1}, CF2 = {2, 1}, CF1 = {1, 1};
static const uint16_t CC_AMBER = u565(classicStyle::cydAmber), CC_DIMFREQ = u565(classicStyle::cydDimAmber), CC_LOCKTXT = u565(classicStyle::cydLock);

static int ccW(const char* s, const CFo& f) { tft.setTextFont(f.font); tft.setTextSize(f.size); return tft.textWidth(s); }
static void ccPut(const char* s, int x, int y, uint8_t datum, uint16_t col, const CFo& f) {
  tft.setTextFont(f.font); tft.setTextSize(f.size); tft.setTextColor(col); tft.setTextDatum(datum); tft.drawString(s, x, y);
}
// The first option whose width fits maxW (else the last one, with the text cut to the width), then draw.
static void ccFit(const char* s, int x, int y, int maxW, uint16_t col, const CFo* o, int n, uint8_t datum) {
  char t[48]; strlcpy(t, s, sizeof t);
  int i = 0;
  while (i < n - 1 && ccW(t, o[i]) > maxW) i++;
  for (int k = (int)strlen(t); k > 0 && ccW(t, o[i]) > maxW; ) t[--k] = 0;
  ccPut(t, x, y, datum, col, o[i]);
}
// A number that changes while it is on screen: drawn off-screen and pushed in one go (no blank between old and new).
// (x, y) is the draw point, (bx, by, bw, bh) the box that is replaced. Falls back to clear + draw without a buffer.
static void ccNum(const char* s, int x, int y, int bx, int by, int bw, int bh, int maxW, uint16_t col, const CFo* o, int n, uint8_t datum) {
#ifndef NO_TEXT_SPRITE
  if (!gInStrip && (gSpr.setColorDepth(16), gSpr.createSprite(bw, bh))) {
    char t[48]; strlcpy(t, s, sizeof t);
    int i = 0;
    while (i < n - 1 && ccW(t, o[i]) > maxW) i++;
    for (int k = (int)strlen(t); k > 0 && ccW(t, o[i]) > maxW; ) t[--k] = 0;
    gSpr.fillSprite(K_BLACK);
    gSpr.setTextFont(o[i].font); gSpr.setTextSize(o[i].size); gSpr.setTextColor(col); gSpr.setTextDatum(datum);
    gSpr.drawString(t, x - bx, y - by);
    gSpr.pushSprite(bx, by); gSpr.deleteSprite();
    return;
  }
#endif
  tft.fillRect(bx, by, bw, bh, K_BLACK);
  ccFit(s, x, y, maxW, col, o, n, datum);
}
static void ccPara(int x, int y, int w, int h, int sk, uint16_t c) {   // slanted segment: top edge shifted right by sk
  tft.fillTriangle(x + sk, y, x + sk + w, y, x + w, y + h, c);
  tft.fillTriangle(x + sk, y, x + w, y + h, x, y + h, c);
}
static void ccFrame(uint16_t col) {
  for (int i = 0; i < classicStyle::frameStroke; i++) tft.drawRoundRect(classicStyle::frameX + i, classicStyle::frameY + i, classicStyle::frameW - 2 * i, classicStyle::frameH - 2 * i, classicStyle::frameRadius - i, col);
}

// ------------------------------------------------------------------ info box (left)
static void ccLogo(int which) {
  const uint16_t* data = nullptr; int w = 0, h = 0;
#ifdef HAVE_BRANDS
  if (which >= IB_N && which - IB_N < NBRANDS) { const BrandImg& b = BRANDS[which - IB_N]; data = brandPixels(which - IB_N); w = b.w; h = b.h; }
#endif
#ifdef HAVE_LOGO1
  if (which == IB_LOGO1) { data = LOGO1_DATA; w = LOGO1_W; h = LOGO1_H; }
#endif
#ifdef HAVE_LOGO2
  if (which == IB_LOGO2) { data = LOGO2_DATA; w = LOGO2_W; h = LOGO2_H; }
#endif
  if (!data) { drawCarIcon(52, 98); return; }
  tft.setSwapBytes(true);
#ifndef NO_TEXT_SPRITE
  if (gInStrip) gStrip.pushImage(52 - w / 2, 95 - h / 2, w, h, data); else
#endif
  tft.pushImage(52 - w / 2, 95 - h / 2, w, h, data);
  tft.setSwapBytes(false);
}
static void ccInfoBox(const View& v, const Snap& s, bool alert, uint16_t acc) {
  const r8::DetSettings& d = s.det;
  const r8::Telemetry& t = s.tel;
  const bool data = v.connected && v.mode != M_NODATA && v.mode != M_SEARCH;
  int left = gInfoMatch ? d.leftDisplay : -1;
  bool logo = false;
  if (!gInfoMatch) {
    if (gInfo >= IB_LOGO1) logo = true;
    else if (gInfo == IB_COMPASS) left = r8::LD_COMPASS;
    else if (gInfo == IB_VOLT) left = r8::LD_VOLTAGE;
    else left = r8::LD_SPEED;
  }
  const bool kmh = d.kmh;
  char big[16] = "--", top[16] = "", unit[16] = "";
  switch (left) {
    case r8::LD_COMPASS: strlcpy(big, data && t.hasHeading ? t.heading.c_str() : "--", sizeof big); break;
    case r8::LD_VOLTAGE:
      if (data && t.hasVoltage) snprintf(big, sizeof big, "%.1f", t.voltage);
      strcpy(unit, "volts"); break;
    case r8::LD_ALTITUDE:
      if (data && t.hasAltitude) snprintf(big, sizeof big, "%d", kmh ? (int)lroundf(t.altitude * 0.3048f) : t.altitude);
      strcpy(unit, kmh ? "m" : "ft"); break;
    default:
      if (data && r8::speedAvailable(t.hasSpeed, s.det)) snprintf(big, sizeof big, "%d", r8::displaySpeed(t.speed, s.det));
      strcpy(unit, kmh ? "km/h" : "mph");
      if (left == r8::LD_SPEED_COMPASS) strlcpy(top, data && t.hasHeading ? t.heading.c_str() : "--", sizeof top);
  }
  const uint16_t fc = alert ? acc : dim565(acc, 50);                   // the detector's colour: bright on an alert, dimmed when clear
  char key[96];
  snprintf(key, sizeof key, "%s|%s|%s|%u|%d|%d|%d", left == r8::LD_COMPASS ? big : "", top, unit, (unsigned)fc, (int)logo, left, gInfo);   // the compass needle follows the heading
  const bool frameNew = chg(2, key);
  const bool hasTop = top[0] != 0;
  static const CFo HO[] = {CF4x2, CF4};
  static const CFo NO[] = {CF6, CF4x2, CF4};
  if (!frameNew) {                                                     // only the number changed: repaint just its box
    if (!logo && left != r8::LD_COMPASS && chg(13, big)) ccNum(big, 52, hasTop ? 88 : 80, 11, hasTop ? 60 : 52, 82, 56, 82, K_WHITE, NO, 3, MC_DATUM);
    return;
  }
  chg(13, big);
  tft.fillRect(0, 4, 104, 188, K_BLACK);
  if (logo) { ccLogo(gInfo); return; }                                 // logos and car brands: no outline, just the picture
  ccFrame(fc);
  if (left == r8::LD_COMPASS) {                                        // compass rose, needle, heading under it
    const int cx = 52, cy = 64, R = 32;
    tft.drawCircle(cx, cy, R, K_WHITE); tft.drawCircle(cx, cy, R - 1, K_WHITE);
    for (int dd = 0; dd < 360; dd += 45) {
      float a = dd * 0.0174533f, sx = sinf(a), sy = -cosf(a); int len = (dd % 90 == 0) ? 8 : 4;
      tft.drawLine(cx + (int)(sx * R), cy + (int)(sy * R), cx + (int)(sx * (R - len)), cy + (int)(sy * (R - len)), K_WHITE);
    }
    ccPut("N", cx, 22, MC_DATUM, CC_AMBER, CF2);
    const int deg = headingDeg(t.heading);
    if (data && t.hasHeading && deg >= 0) {
      float a = deg * 0.0174533f, sx = sinf(a), sy = -cosf(a), px = -sy, py = sx;
      tft.fillTriangle(cx + (int)(sx * 26), cy + (int)(sy * 26), cx + (int)(px * 7), cy + (int)(py * 7), cx - (int)(px * 7), cy - (int)(py * 7), K_RED);
      tft.fillTriangle(cx - (int)(sx * 12), cy - (int)(sy * 12), cx + (int)(px * 7), cy + (int)(py * 7), cx - (int)(px * 7), cy - (int)(py * 7), K_GREY);
    }
    ccFit(big, 52, 132, 82, K_WHITE, HO, 2, MC_DATUM);
    return;
  }
  if (hasTop) ccPut(top, 52, 36, MC_DATUM, acc, CF4);
  ccFit(big, 52, hasTop ? 88 : 80, 82, K_WHITE, NO, 3, MC_DATUM);
  ccPut(unit, 52, hasTop ? 140 : 138, MC_DATUM, K_WHITE, CF4);
}

// ------------------------------------------------------------------ arrow column
static void ccArrow(bool show, char dir, uint16_t col) {
  tft.fillRect(104, 4, 56, 188, K_BLACK);
  if (!show) return;
  const int cx = classicStyle::arrowCenter, top = classicStyle::arrowTop, bot = classicStyle::arrowBottom, hw = classicStyle::arrowHalfWidth, head = classicStyle::arrowHead, sw = classicStyle::arrowShaft;
  if (dir == 'F') {
    tft.fillTriangle(cx, top, cx - hw, top + head, cx + hw, top + head, col);
    tft.fillRect(cx - sw / 2, top + head - 1, sw, bot - (top + head) + 1, col);
  } else if (dir == 'R') {
    tft.fillTriangle(cx, bot, cx - hw, bot - head, cx + hw, bot - head, col);
    tft.fillRect(cx - sw / 2, top, sw, (bot - head) - top + 1, col);
  } else {                                                             // side: double-headed horizontal arrow
    const int cy = (top + bot) / 2, L = 106, R = 156;
    tft.fillTriangle(L, cy, L + 22, cy - 26, L + 22, cy + 26, col);
    tft.fillTriangle(R, cy, R - 22, cy - 26, R - 22, cy + 26, col);
    tft.fillRect(L + 20, cy - 7, (R - 20) - (L + 20), 14, col);
  }
}

// ------------------------------------------------------------------ status strip and buttons
// Fills up to two lines of Font 2 text from the pieces, in order; a piece that does not fit the first line goes to the second,
// one that fits neither is dropped (so the text can never run under the buttons on the right).
static void ccLines(const char* const* pc, int n, int maxW, char* l1, char* l2, size_t sz) {
  l1[0] = l2[0] = 0;
  for (int i = 0; i < n; i++) {
    if (!pc[i][0]) continue;
    char t[64];
    snprintf(t, sizeof t, "%s%s%s", l1, l1[0] ? "   " : "", pc[i]);
    if (!l2[0] && ccW(t, CF2) <= maxW) { strlcpy(l1, t, sz); continue; }
    snprintf(t, sizeof t, "%s%s%s", l2, l2[0] ? "   " : "", pc[i]);
    if (ccW(t, CF2) <= maxW) strlcpy(l2, t, sz);
  }
}
static int ccBtnLayout = 0;          // 0 none, 1 one button (MUTE), 2 two buttons (MUTE + LOCK OUT)
static int ccStripW() { return ccBtnLayout == 2 ? 114 - 8 - 6 : ccBtnLayout == 1 ? 212 - 8 - 6 : 304; }
static void ccStrip(const View& v, bool alertish) {
  const bool shot = ::gShot;
  const char* model = gModelTxt[0] ? gModelTxt : "R8W";
  char base[40] = "", volt[16] = "", head[8] = "", more[16] = "", phone[24] = "";
  bool amber = false;
  if (!(v.connected || shot)) { snprintf(base, sizeof base, "%s", v.linkOn ? "Looking for the detector..." : "Radar link off (menu)"); amber = true; }
  else {
#if DEMO_MODE
    if (!shot) snprintf(base, sizeof base, ccBtnLayout ? "DEMO" : "DEMO (fake alerts)");
    else
#endif
    if (v.mode == M_NODATA) snprintf(base, sizeof base, "%s: no data", model);
    else snprintf(base, sizeof base, ccBtnLayout ? "linked" : "%s linked", model);
    if (v.hasVolt) snprintf(volt, sizeof volt, "%.1fV", v.volt);
    if (!alertish && !v.heading.empty()) snprintf(head, sizeof head, "%s", v.heading.c_str());
    if (v.extraAlerts > 0) snprintf(more, sizeof more, "+%d more", v.extraAlerts);
    if (pairingActive() && !shot) { int ps = pairingSecsLeft(); snprintf(phone, sizeof phone, "PAIRING %d:%02d", ps / 60, ps % 60); }
    else if (gPhone > 0 || shot) strcpy(phone, "+PHONE");
  }
  char pm[12]; piMarkText(gPv, pm, sizeof pm);                         // "+PI": the Pi box is linked too
  const char* pcs[] = {base, volt, head, more, phone, pm};
  char l1[64], l2[64];
  ccLines(pcs, 6, ccStripW(), l1, l2, sizeof l1);
  char key[160]; snprintf(key, sizeof key, "%s|%s|%d|%d", l1, l2, (int)amber, ccBtnLayout);
  if (!chg(0, key)) return;
  tft.fillRect(0, 194, ccBtnLayout == 2 ? 110 : ccBtnLayout == 1 ? 208 : 320, 46, K_BLACK);
  ccPut(l1, 8, l2[0] ? 198 : 206, TL_DATUM, amber ? CC_AMBER : K_GREY, CF2);
  if (l2[0]) ccPut(l2, 8, 218, TL_DATUM, K_GREY, CF2);
}
static void ccBtn(int x, int y, int w, int h, const char* txt, uint16_t col, bool filled, const CFo& f) {
  tft.fillRoundRect(x, y, w, h, 8, filled ? col : K_BLACK);
  tft.drawRoundRect(x, y, w, h, 8, col);
  ccPut(txt, x + w / 2, y + h / 2, MC_DATUM, filled ? K_BLACK : col, f);
}
// Buttons y 200..236: one MUTE (x 212..316) or MUTE (x 114..212) + LOCK OUT (x 218..316). Taps anywhere else only mute.
static void ccButtons(bool lock, const char* muteTxt, const char* lockTxt, bool muteFilled, uint16_t muteCol) {
  const int y = 200, h = 36;
  hitClear();
  if (!gAlertBtns) return;                                             // no buttons: the strip uses the whole width
  tft.fillRect(lock ? 110 : 208, 194, lock ? 210 : 112, 46, K_BLACK);
  const int mx = lock ? 114 : 212, mw = lock ? 98 : 104;
  const CFo& f = (ccW(muteTxt, CF4) <= mw - 14 && (!lock || ccW(lockTxt, CF4) <= 98 - 14)) ? CF4 : CF2;
  ccBtn(mx, y, mw, h, muteTxt, muteCol, muteFilled, f); hitAdd(mx, y, mw, h, A_MUTE);
  if (lock) { ccBtn(218, y, 98, h, lockTxt, CC_AMBER, false, f); hitAdd(218, y, 98, h, A_LOCK); }
  hitAdd(0, 0, 320, 194, A_MUTEANY);                                   // elsewhere on the screen: MUTE only (checked last)
  Hit all = hits[nHits - 1];
  for (int i = nHits - 1; i > 0; i--) hits[i] = hits[i - 1];
  hits[0] = all;
}

// ------------------------------------------------------------------ idle
// The menu button, top right. Drawn after the panels of a frame (their clears reset ck 9, so it comes back at once).
static void ccMenuBtn(uint16_t acc) {
  char mk[24]; snprintf(mk, sizeof mk, "mb%u", (unsigned)acc);
  if (chg(9, mk)) { tile(272, 4, 44, 28, dim565(acc, 75), false, 2); menuIcon(272, 4, 44, 28, K_WHITE); }
}
static void classicIdle(const View& v, const Snap& s) {
  const r8::DetSettings& d = s.det;
  const uint16_t acc = u565(accentRGB(d));
  ccBtnLayout = 0;
  if (chg(1, "div")) tft.drawFastHLine(0, 192, 320, K_UNLIT);
  ccInfoBox(v, s, false, acc);

  char lab[24] = "", sub[40] = "", cap[24] = ""; uint16_t lc = acc; bool scanOn = false;
  if (!v.linkOn) { strcpy(lab, "LINK OFF"); lc = K_GREY; strcpy(sub, "Radar Link is off (menu)"); }
  else if (!v.connected) { strcpy(lab, "SEARCHING"); lc = K_GREY; strcpy(sub, "looking for the detector"); }
  else if (v.mode == M_NODATA) { strcpy(lab, "NO DATA"); lc = K_GREY; snprintf(sub, sizeof sub, "ok:%u bad:%u", (unsigned)v.pktOk, (unsigned)v.pktBad); }
  else {
    scanOn = true;
    if (gColSrc && gArrowCol[AB_CLEAR] >= AC_N) lab[0] = 0;            // "Clear text" turned off in the colors page
    else { strcpy(lab, "CLEAR"); if (gColSrc) lc = u565(r8::ARROW_PALETTE[gArrowCol[AB_CLEAR] % 7]); }
    // the detector's sensitivity mode when its display shows it (Auto, Highway ...), else "SCANNING"
    if (d.displayMode == r8::DM_SCAN || d.displayMode == r8::DM_TIME || ds1Now()) strcpy(cap, "SCANNING");
    else snprintf(cap, sizeof cap, "%s", r8::CITY_NAMES[d.cityMode & 3]);
  }
  char key[120];
  snprintf(key, sizeof key, "%s|%s|%u|%d", lab, sub, (unsigned)lc, (int)scanOn);
  if (chg(4, key)) {
    tft.fillRect(160, 4, 160, 72, K_BLACK);
    static const CFo LO[] = {CF4x2, CF4, CF2};                         // narrower than before: the menu button sits top right
    ccFit(lab, 164, 6, 102, lc, LO, 3, TL_DATUM);
    static const CFo SO[] = {CF2, CF1};
    ccFit(sub, 164, 60, 152, K_GREY, SO, 2, TL_DATUM);
    tft.fillRect(160, 78, 160, 100, K_BLACK);                          // the scan area starts clean
    ck[10][0] = 0; ck[11][0] = 0; ck[9][0] = 0;                        // the clear above also wiped the button
  }
  if (scanOn) {                                                        // a bright head sweeps back and forth with a fading trail
    const int N = 14, x0 = 164, y0 = 92, w = 9, gap = 2, h = 34, period = 2 * (N - 1);
    const int ph = (int)((millis() / 70) % period), head = ph < N ? ph : period - ph, dir = ph < N ? 1 : -1;
    char sk[16]; snprintf(sk, sizeof sk, "%d", ph);
    if (chg(10, sk)) for (int i = 0; i < N; i++) {
      const int behind = (head - i) * dir; uint16_t c = K_UNLIT;
      if (behind == 0) c = CC_AMBER; else if (behind == 1) c = RGB(170, 125, 0); else if (behind == 2) c = RGB(95, 70, 0); else if (behind == 3) c = RGB(50, 38, 0);
      tft.fillRect(x0 + i * (w + gap), y0, w, h, c);
    }
    if (chg(11, cap)) { ccPut(cap, 164, 134, TL_DATUM, K_GREY, CF2); }
  }
  ccMenuBtn(acc);                                                      // the menu button: the only way into the menu by touch
  ccStrip(v, false);
}

// ------------------------------------------------------------------ alert (and speed camera)
static void classicAlert(const View& v, const Snap& s) {
  const r8::DetSettings& d = s.det;
  const uint16_t acc = u565(accentRGB(d));
  int labelW = 152;
  if (gAlertBtns != btnsOn) { btnsOn = gAlertBtns; ck[7][0] = 0; }
#if DEMO_MODE
  if (!::gShot) {                                                      // demo alerts never end: keep the menu reachable
    labelW = 272 - 164 - 6;
  }
#endif
  char key[200];
  if (chg(1, "div")) tft.drawFastHLine(0, 192, 320, K_UNLIT);

  if (v.mode == M_CAM) {
    const uint16_t cc = u565(arrowRGB(d, r8::BG_GATSO, 'F'));
    const char* k = v.camKind == "SPEEDCAM" ? "SPEED CAM" : v.camKind == "REDLIGHT" ? "RED LIGHT" : "CAMERA";
    char b[16] = "", lim[24] = "";
    if (v.camDist >= 0) snprintf(b, sizeof b, "%d", v.camDist);
    if (v.camLimit > 0) snprintf(lim, sizeof lim, "LIMIT %d", v.camLimit);
    ccInfoBox(v, s, false, acc);
    if (chg(3, "nocamarrow")) tft.fillRect(104, 4, 56, 188, K_BLACK);
    // Label, distance and limit each repaint on their own (the distance counts down every second), drawn off-screen and
    // pushed in one go. The area is cleared once, so the menu button and the other parts never blink.
    if (chg(15, "camarea")) { tft.fillRect(160, 4, 160, 184, K_BLACK); for (int i = 16; i < 21; i++) ck[i][0] = 0; ck[9][0] = 0; }
    snprintf(key, sizeof key, "%s|%u|%d", k, (unsigned)cc, labelW);
    if (chg(16, key)) { static const CFo LO[] = {CF4x2, CF4}; ccNum(k, 164, 6, 160, 4, 160, 54, labelW, cc, LO, 2, TL_DATUM); }
    static const CFo FO[] = {CF6, CF4x2, CF4};
    if (chg(17, b)) {
      if (b[0]) ccNum(b, 164, 78, 160, 78, 160, 50, 152, CC_AMBER, FO, 3, TL_DATUM); else tft.fillRect(160, 78, 160, 50, K_BLACK);
    }
    if (chg(18, b[0] ? "ft" : "")) { tft.fillRect(160, 128, 160, 30, K_BLACK); if (b[0]) ccPut("ft", 164, 128, TL_DATUM, CC_AMBER, CF4); }
    if (chg(19, lim)) { static const CFo MO[] = {CF4, CF2}; ccNum(lim, 164, 162, 160, 160, 160, 30, 152, K_WHITE, MO, 2, TL_DATUM); }
    strcpy(muteCmd, "BTreqMUTE:1"); lockCmd[0] = 0;
    ccBtnLayout = gAlertBtns ? 1 : 0;
#if DEMO_MODE
    if (!::gShot) ccMenuBtn(acc);                                      // demo alerts never end: keep the menu reachable
#endif
    ccStrip(v, true);
    if (chg(7, gAlertBtns ? "cam" : "camoff")) ccButtons(false, "MUTE", "", true, CC_AMBER);
    return;
  }

  const int p = r8::primaryAlert(s.alerts);
  if (p < 0) return;
  const r8::Alert& a = s.alerts.alerts[p];
  const r8::BandGrp bg = r8::bandGroup(a.band);
  const bool muted = a.muteVal >= 2 && a.muteVal <= 6;
  // locked-out (mute memory) alerts are grey. The first packet for a returning signal still says "not muted", so
  // frequencies seen locked out are remembered and shown grey from the first packet; forgotten again when the detector
  // still says "not locked" 1.2 s later (unlocked in the app, on the detector, or UNLOCK here).
  static float lockedF[8] = {0}; static uint32_t openSince[8] = {0}; static uint8_t lockedN = 0;
  bool lockedOut = a.muteVal == 3 || a.muteVal == 4;
  if (a.hasFreq) {
    int hit = -1;
    for (int i = 0; i < 8; i++) if (lockedF[i] && fabsf(lockedF[i] - a.freqGhz) < 0.0025f) hit = i;
    if (lockedOut) { if (hit < 0) { hit = lockedN++ & 7; lockedF[hit] = a.freqGhz; } openSince[hit] = 0; }
    else if (hit >= 0 && a.muteVal == 1) {
      if (!openSince[hit]) openSince[hit] = millis() | 1;
      if (millis() - openSince[hit] < 1200 && !(gUnlockMs && millis() - gUnlockMs < 4000)) lockedOut = true; else lockedF[hit] = 0;
    }
  }
  const uint16_t arrow565 = lockedOut ? K_LOCK : muted ? dim565(u565(arrowRGB(d, bg, a.dir)), 45) : u565(arrowRGB(d, bg, a.dir));
  const uint16_t band565 = lockedOut ? K_LOCK : muted ? dim565(u565(bandRGB(d, bg, a.dir, a.strength)), 55) : u565(bandRGB(d, bg, a.dir, a.strength));
  const bool arrow = a.dir == 'F' || a.dir == 'R' || a.dir == 'S';
  std::string bn = r8::prettyBand(a.band);
  if (bg == r8::BG_GATSO) bn = "GATSO " + a.band;
  const bool jam = bg == r8::BG_LASER && a.hasRcv;
  bool jamming = jam && a.alertId == 2;
  if (jamming && gDisarmMs && millis() - gDisarmMs < 3000) jamming = false;
  char st[40];
  if (jam) {
    if (jamming) strcpy(st, "JAMMING");
    else if (a.rcv > 0) snprintf(st, sizeof st, "RECEIVE ONLY %ds", a.rcv);
    else if (a.rcv == -1) strcpy(st, "RECEIVE ONLY");
    else strcpy(st, "DISARMED");
    if (muted) strlcat(st, " - MUTED", sizeof st);
  } else strlcpy(st, muteName(a.muteVal), sizeof st);
  const bool piLine = !st[0] && gPv.on;                                // a Pi box alert too: on the status line, in its colour
  if (piLine) snprintf(st, sizeof st, "+ %s  %s", piKindWord(gPv.kind), gPv.tag);
  char f[24] = "", unit[8] = "";
  if (a.hasFreq) { snprintf(f, sizeof f, "%.3f", a.freqGhz); strcpy(unit, "GHz"); }
  static const char* const guns[20] = {"Generic laser", "LTI 20/20", "Stalker", "RIEGL", "Laser Ally", "Kustom", "Atlanta",
      "Laveg", "SL700", "SCS-102", "TraffiPat", "Truspeed S", "Stealth", "TruCam", "XLR", "DragonEye",
      "DragonEye", "PoliScan", "Traffistar S350", "Vitronic PoliScan"};
  const bool gun = bg == r8::BG_LASER && d.laserGunId && a.laserId >= 0 && a.laserId < 20;
  if (gun) { strlcpy(f, guns[a.laserId], sizeof f); unit[0] = 0; }
  const uint16_t sc = piLine ? piLight(gPv.kind) : jamming ? K_RED : lockedOut ? CC_LOCKTXT : CC_AMBER;
  const uint16_t fc = lockedOut ? K_LOCK : muted ? CC_DIMFREQ : CC_AMBER;

  ccInfoBox(v, s, true, acc);
  snprintf(key, sizeof key, "%d|%c|%u", (int)arrow, a.dir, (unsigned)arrow565);
  if (chg(3, key)) ccArrow(arrow, a.dir, arrow565);
  // Band label, status, frequency and unit each repaint on their own, drawn off-screen and pushed in one go: a new
  // strength colour or a drifting frequency no longer blanks the whole right panel.
  if (chg(15, "panel")) { tft.fillRect(160, 4, 160, 154, K_BLACK); for (int i = 16; i < 21; i++) ck[i][0] = 0; ck[9][0] = 0; }   // ck 9: the demo menu button is inside this area
  snprintf(key, sizeof key, "%s|%u|%d", bn.c_str(), (unsigned)band565, labelW);
  if (chg(16, key)) { static const CFo LO[] = {CF4x2, CF4}; ccNum(bn.c_str(), 164, 6, 160, 4, 160, 54, labelW, band565, LO, 2, TL_DATUM); }
  snprintf(key, sizeof key, "%s|%u", st, (unsigned)sc);
  if (chg(17, key)) { static const CFo SO[] = {CF2, CF1}; ccNum(st, 164, 60, 160, 58, 160, 20, 152, sc, SO, 2, TL_DATUM); }
  if (chg(18, gun ? "gun" : "freq")) { tft.fillRect(160, 78, 160, 80, K_BLACK); ck[19][0] = 0; ck[20][0] = 0; }
  snprintf(key, sizeof key, "%s|%u", f, (unsigned)fc);
  if (chg(19, key)) {
    if (gun) { static const CFo GO[] = {CF4, CF2, CF1}; ccNum(f, 164, 103, 160, 78, 160, 50, 152, fc, GO, 3, TL_DATUM); }
    else if (f[0]) { static const CFo FO[] = {CF6, CF4x2, CF4}; ccNum(f, 164, 78, 160, 78, 160, 50, 152, fc, FO, 3, TL_DATUM); }
    else tft.fillRect(160, 78, 160, 50, K_BLACK);
  }
  snprintf(key, sizeof key, "%s|%u", gun ? "" : unit, (unsigned)fc);
  if (chg(20, key)) { tft.fillRect(160, 128, 160, 30, K_BLACK); if (!gun && f[0]) ccPut(unit, 164, 128, TL_DATUM, fc, CF4); }
  snprintf(key, sizeof key, "%d|%d|%d", a.strength, (int)lockedOut, (int)muted);
  if (chg(8, key)) {                                                   // repaint only the segments whose colour changed
    static uint16_t last[8];
    const bool fresh = chg(12, "bars");                                // first paint of this screen: start from a clean band
    if (fresh) tft.fillRect(158, 158, 162, 32, K_BLACK);
    for (int i = 0; i < 8; i++) {
      const uint16_t c = i >= a.strength ? K_UNLIT : lockedOut ? RGB(85, 85, 85) : muted ? dim565(u565(segRGB(i)), 45) : u565(segRGB(i));
      if (!fresh && c == last[i]) continue;
      ccPara(classicStyle::meterX + i * classicStyle::meterPitch, classicStyle::meterY, classicStyle::meterW, classicStyle::meterH, classicStyle::meterSkew, c); last[i] = c;
    }
  }

  // MUTE / LOCK OUT buttons and the status strip
  bool isMuted = muteObserve(a, jam);                                   // a manual mute survives Quiet Ride (core/mute_service.h)
  if (gMutePend >= 0) {
    if ((gMutePend == 1) == isMuted || millis() - gMutePendMs > 8000) gMutePend = -1; else isMuted = gMutePend == 1;
  }
  strcpy(muteCmd, isMuted ? "BTreqMUTE:0" : "BTreqMUTE:1");
  const bool locked = a.muteVal == 3 || a.muteVal == 4;
  const bool lockable = locked || r8::canLockOut(d, a.band);
  std::string code = lockable ? r8::lockoutCode(a.band, a.freqStr) : std::string();
  if (!code.empty()) snprintf(lockCmd, sizeof lockCmd, "BTreqMMEM:%d,%s", locked ? 0 : 1, code.c_str()); else lockCmd[0] = 0;
  const char* mt = isMuted ? "UNMUTE" : "MUTE";
  uint16_t mb = CC_AMBER;
  bool showLock = !code.empty();
  if (jam) {
    if (jamming) strcpy(muteCmd, "BTreqMUTE:4");
    lockCmd[0] = 0; showLock = false;
    if (jamming) { mt = "DISARM"; mb = K_RED; }
  }
  ccBtnLayout = !gAlertBtns ? 0 : showLock ? 2 : 1;
#if DEMO_MODE
  if (!::gShot) ccMenuBtn(acc);
#endif
  ccStrip(v, true);
  snprintf(key, sizeof key, "%s|%d|%d|%s|%u|%d|%d", mt, (int)showLock, (int)locked, lockCmd, (unsigned)mb, (int)gAlertBtns, (int)isMuted);
  if (chg(7, key)) ccButtons(showLock, mt, locked ? "UNLOCK" : "LOCK OUT", !isMuted || jamming, mb);
}
