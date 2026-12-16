// t4s3_valentine.h - the "Valentine One" look on the T4-S3 (the CYD's V1 look, redrawn for the 600 x 450 AMOLED), modelled
// on the front of a Valentine One Gen2: a red 7-segment alert count, the band list (L, Ka, K, X), a stack of signal bars,
// the menu / phone / Bluetooth icons and three big arrows (front, side, rear). It replaces both the idle and the alert
// screen; unlit parts show as a faint version of their colour, like the real display.
// Compiled only with -DTHEME_VALENTINE=1 (envs t4s3_valentine, t4s3_valentine_demo); included by t4s3_ui.h in namespace ui.
//
// Landscape (600 x 450): the CYD panel at 1.875x across the top (y 0..371), the frequency line inside it as on the CYD,
//   MUTE (and LOCK OUT where it applies) along the bottom.
// Portrait (450 x 600): the panel at the full width (1.41x, y 24..302), the band and frequency on their own line in a
//   bigger font under it, MUTE / LOCK OUT along the bottom.
// Menu > Colors: a colour for each part (alert count, band letters, signal bars, arrows, icons, frequency text): the CYD's
// settings and preference key ("v1col"). Tapping anywhere on an alert mutes; UNMUTE and LOCK OUT are on their buttons.
#pragma once

static uint8_t gV1Col[6] = {0, 0, 0, 0, 5, 7};
static const uint8_t V1_DEF[6] = {0, 0, 0, 0, 5, 7};

// The CYD panel (320 x 198 design units) placed on this screen: x' = ox + x * k.
struct V1Geo { bool por; float k; int ox, oy; int fqX, fqY, fqW, fqH; int btnY, btnH; };
static V1Geo VG;
static void v1Geo() {
  V1Geo& g = VG = V1Geo();
  g.por = t4::portrait();
  if (!g.por) { g.k = 1.875f; g.ox = 0; g.oy = 0; g.fqX = 38; g.fqY = 312; g.fqW = 524; g.fqH = 52; g.btnY = 375; g.btnH = 71; }
  else { g.k = 450.0f / 320.0f; g.ox = 0; g.oy = 24; g.fqX = 16; g.fqY = 318; g.fqW = 418; g.fqH = 92; g.btnY = 470; g.btnH = 120; }
}
static int VX(float x) { return VG.ox + (int)lroundf(x * VG.k); }
static int VY(float y) { return VG.oy + (int)lroundf(y * VG.k); }
static int VK(float v) { return (int)lroundf(v * VG.k); }

static void v1Hex(float x1, float y1, float x2, float y2, float t, uint32_t c) {   // a segment: a bar with pointed ends
  const float r = t / 2;
  if (y1 == y2) {
    gxFillRect(VX(x1 + r), VY(y1 - r), VX(x2 - r) - VX(x1 + r) + 1, VK(t), c);
    gxTriangle(VX(x1), VY(y1), VX(x1 + r), VY(y1 - r), VX(x1 + r), VY(y1 + r), c);
    gxTriangle(VX(x2), VY(y2), VX(x2 - r), VY(y2 - r), VX(x2 - r), VY(y2 + r), c);
  } else {
    gxFillRect(VX(x1 - r), VY(y1 + r), VK(t), VY(y2 - r) - VY(y1 + r) + 1, c);
    gxTriangle(VX(x1), VY(y1), VX(x1 - r), VY(y1 + r), VX(x1 + r), VY(y1 + r), c);
    gxTriangle(VX(x2), VY(y2), VX(x2 - r), VY(y2 - r), VX(x2 + r), VY(y2 - r), c);
  }
}
static void v1Digit(float x0, float y0, float w, float h, float t, int n, uint32_t on, uint32_t off) {
  static const uint8_t PAT[10] = {0x7E, 0x30, 0x6D, 0x79, 0x33, 0x5B, 0x5F, 0x70, 0x7F, 0x7B};   // bits a..g = 6..0
  const float g = 3, xl = x0 + t / 2, xr = x0 + w - t / 2, yt = y0 + t / 2, ym = y0 + h / 2, yb = y0 + h - t / 2;
  const uint8_t bits = (n >= 0 && n <= 9) ? PAT[n] : 0;
  auto c = [&](int b) { return (bits & (1 << b)) ? on : off; };
  gxFillRect(VX(x0) - 2, VY(y0) - 2, VK(w) + 4, VK(h) + 4, 0x000000);
  v1Hex(xl + g, yt, xr - g, yt, t, c(6));              // a  top
  v1Hex(xr, yt + g, xr, ym - g, t, c(5));              // b  upper right
  v1Hex(xr, ym + g, xr, yb - g, t, c(4));              // c  lower right
  v1Hex(xl + g, yb, xr - g, yb, t, c(3));              // d  bottom
  v1Hex(xl, ym + g, xl, yb - g, t, c(2));              // e  lower left
  v1Hex(xl, yt + g, xl, ym - g, t, c(1));              // f  upper left
  v1Hex(xl + g, ym, xr - g, ym, t, c(0));              // g  middle
}

static void v1Panel(const View& v, const Snap& s, const r8::Alert* a, bool muted) {
  const bool alert = a != nullptr;
  const int n = alert ? (int)s.alerts.alerts.size() : 0;
  bool bandOn[4] = {false, false, false, false};                          // L, Ka, K, X
  if (alert) for (const r8::Alert& x : s.alerts.alerts) {
    if (x.band == "LASER") bandOn[0] = true; else if (x.band == "KA" || x.band == "KA POP") bandOn[1] = true;
    else if (x.band == "K" || x.band == "K POP") bandOn[2] = true; else if (x.band == "X") bandOn[3] = true;
  }
  const int str = alert ? a->strength : 0;
  const char dir = alert ? a->dir : 'N';
  char fq[40] = "";
  if (alert) {
    const std::string bn = r8::prettyBand(a->band);
    if (a->hasFreq) snprintf(fq, sizeof fq, "%s  %.3f GHz", bn.c_str(), a->freqGhz); else snprintf(fq, sizeof fq, "%s", bn.c_str());
  } else if (v.connected) strcpy(fq, "Scanning");
  if (alert && gPv.on) { if (char* g = strstr(fq, " GHz")) *g = 0; strlcat(fq, "  + ", sizeof fq); strlcat(fq, piKindWord(gPv.kind), sizeof fq); }
  const bool phone = gPhone > 0 || ::gShot;
  const uint32_t LBL_OFF = 0x4A3464;
  uint32_t cD = GX_PAL[gV1Col[0] & 7], cL = GX_PAL[gV1Col[1] & 7], cB = GX_PAL[gV1Col[2] & 7], cA = GX_PAL[gV1Col[3] & 7];
  const uint32_t BLUE = GX_PAL[gV1Col[4] & 7], cF = GX_PAL[gV1Col[5] & 7];
  if (muted) { cD = dim(cD, 45); cL = dim(cL, 45); cB = dim(cB, 45); cA = dim(cA, 45); }
  const uint32_t gD = dim(cD, 17), gB = dim(cB, 17), gA = dim(cA, 17);
  char key[80];
  snprintf(key, sizeof key, "d%d|%d|%d", n > 9 ? 9 : (alert ? n : -1), (int)muted, gV1Col[0]);
  if (gxChg(20, key)) v1Digit(12, 20, 76, 136, 16, n > 9 ? 9 : (alert ? n : -1), cD, gD);
  static const char* const LBL[4] = {"L", "Ka", "K", "X"};
  static const lv_font_t* const FL[] = {&font_mont_b48, &font_mont_b32};
  snprintf(key, sizeof key, "l%d%d%d%d|%d|%d", bandOn[0], bandOn[1], bandOn[2], bandOn[3], (int)muted, gV1Col[1]);
  if (gxChg(21, key)) for (int i = 0; i < 4; i++)
    gxTextBox(VX(94), VY(18 + i * 40), VK(48), VK(40), LBL[i], bandOn[i] ? cL : LBL_OFF, VG.por ? FL + 1 : FL, VG.por ? 1 : 2, GX_MC, 0x000000);
  snprintf(key, sizeof key, "b%d|%d|%d", str, (int)muted, gV1Col[2]);
  if (gxChg(22, key)) for (int i = 0; i < 8; i++) gxFillRect(VX(150), VY(156 - i * 20), VK(42), VK(14), i < str ? cB : gB);
  snprintf(key, sizeof key, "a%c|%d|%d", dir, (int)muted, gV1Col[3]);
  if (gxChg(23, key)) {
    const uint32_t aF = dir == 'F' ? cA : gA, aS = dir == 'S' ? cA : gA, aR = dir == 'R' ? cA : gA;
    gxTriangle(VX(272), VY(16), VX(308), VY(62), VX(236), VY(62), aF);
    gxTriangle(VX(236), VY(98), VX(256), VY(84), VX(256), VY(112), aS);
    gxTriangle(VX(308), VY(98), VX(288), VY(84), VX(288), VY(112), aS);
    gxFillRect(VX(256), VY(94), VK(32), VK(8), aS);
    gxTriangle(VX(236), VY(134), VX(308), VY(134), VX(272), VY(180), aR);
  }
  // icon column: menu button, phone (while one is connected), Bluetooth (while a detector is linked)
  const uint32_t PH = !phone ? BLUE : gPv.link == 1 ? 0xB066FF : gPv.link == 2 ? 0xFF3B30 : BLUE;   // purple: the Pi box is linked too
  snprintf(key, sizeof key, "i%d|%d|%d|%06x", (int)v.connected, (int)phone, gV1Col[4], (unsigned)PH);
  if (gxChg(19, key)) {
    const float cx = 216;
    const int lw = VK(2) < 2 ? 2 : VK(2);
    gxFillRect(VX(cx - 14), VY(36), VK(28), VK(126), 0x000000);
    gxRoundFrame(VX(cx - 11), VY(39), VK(22), VK(26), VK(4), lw, BLUE, 0x000000);
    for (int i = 0; i < 3; i++) gxFillRect(VX(cx - 6), VY(46 + i * 6), VK(12), lw, BLUE);
    if (phone) {
      gxRoundFrame(VX(cx - 8), VY(85), VK(16), VK(26), VK(3), lw, PH, 0x000000);
      gxFillRect(VX(cx - 3), VY(90), VK(6), lw, PH);
      gxCircle(VX(cx), VY(105), VK(2), PH);
    }
    if (v.connected) {
      gxLine(VX(cx), VY(131), VX(cx), VY(157), BLUE, lw); gxLine(VX(cx), VY(131), VX(cx + 7), VY(138), BLUE, lw);
      gxLine(VX(cx + 7), VY(138), VX(cx - 7), VY(150), BLUE, lw); gxLine(VX(cx), VY(157), VX(cx + 7), VY(150), BLUE, lw);
      gxLine(VX(cx + 7), VY(150), VX(cx - 7), VY(138), BLUE, lw);
    }
  }
  static const lv_font_t* const FQ_L[] = {&font_mont_b32, &lv_font_montserrat_28, &lv_font_montserrat_24};
  static const lv_font_t* const FQ_P[] = {&font_mont_b48, &font_mont_b32, &lv_font_montserrat_28};
  snprintf(key, sizeof key, "%s|%d", fq, gV1Col[5]);
  if (gxChg(18, key)) gxTextBox(VG.fqX, VG.fqY, VG.fqW, VG.fqH, fq, cF, VG.por ? FQ_P : FQ_L, 3, GX_MC, 0x000000);
}

// The alert buttons (MUTE, and LOCK OUT where it applies) and the touch areas. Not on the idle screen: there only the
// menu button.
static void v1Btn(int x, int w, const char* t, uint32_t acc, bool active) {
  gxRoundFrame(x, VG.btnY, w, VG.btnH, 18, 4, acc, active ? dim(acc, 55) : 0x101010);
  char s[16]; strlcpy(s, t, sizeof s);
  static const lv_font_t* const F[] = {&font_mont_b56, &font_mont_b48, &font_mont_b32, &lv_font_montserrat_28, &lv_font_montserrat_24};
  const lv_font_t* f = gxPick(s, w - 40, VG.btnH - 16, F, 5);
  gxText(s, x + w / 2, VG.btnY + VG.btnH / 2, GX_MC, 0xFFFFFF, f);
}
static void v1Buttons(bool alert, bool lock, const char* muteTxt, const char* lockTxt, uint32_t acc, bool muteActive) {
  const int W = t4::width();
  gxFillRect(0, VG.btnY - 2, W, VG.btnH + 4, 0x000000);
  gxHitClear();
  if (alert) gxHit(0, 0, W, VG.btnY - 4, tapMute, 0, "screen (mute)");
  gxHit(VX(194), VY(30), VK(44), VK(44), goPage, PG_MENU, "menu button");
  if (!alert) return;
  const int pad = 8, bw = (W - 3 * pad) / 2;
  if (lock) {
    v1Btn(pad, bw, muteTxt, acc, muteActive); gxHit(pad, VG.btnY, bw, VG.btnH, sendCmd, 0, muteTxt);
    v1Btn(2 * pad + bw, bw, lockTxt, acc, false); gxHit(2 * pad + bw, VG.btnY, bw, VG.btnH, sendCmd, 1, lockTxt);
  } else { v1Btn(pad, W - 2 * pad, muteTxt, acc, muteActive); gxHit(pad, VG.btnY, W - 2 * pad, VG.btnH, sendCmd, 0, muteTxt); }
}

// ------------------------------------------------------------------ idle / alert
static void thBuildIdle(lv_obj_t* scr, const r8::DetSettings&) { v1Geo(); gxNewScreen(scr); }
static void thBuildAlert(lv_obj_t* scr, const r8::DetSettings&) { A = AlertUi(); v1Geo(); gxNewScreen(scr); }

static void thUpdateIdle(const View& v, const Snap& s) {
  v1Panel(v, s, nullptr, false);
  if (gxChg(7, "idle")) v1Buttons(false, false, "", "", 0, false);
  gxFlush();
}
static void thUpdateAlert(const View& v, const Snap& s) {
  const r8::DetSettings& d = s.det;
  const uint32_t acc = accentRGB(d);
  char key[80];
  if (v.mode == M_CAM) {                                       // a camera: the panel stays clear, its distance on the line
    v1Panel(v, s, nullptr, false);
    char fq[40]; snprintf(fq, sizeof fq, "%s  %d ft", v.camKind == "REDLIGHT" ? "Red light camera" : "Speed camera", v.camDist);
    if (v.camDist < 0) strcpy(fq, "Camera");
    snprintf(key, sizeof key, "%s|%d", fq, gV1Col[5]);
    static const lv_font_t* const FQ[] = {&font_mont_b32, &lv_font_montserrat_28, &lv_font_montserrat_24};
    if (gxChg(18, key)) gxTextBox(VG.fqX, VG.fqY, VG.fqW, VG.fqH, fq, GX_PAL[gV1Col[5] & 7], FQ, 3, GX_MC, 0x000000);
    strcpy(A.muteCmd, "BTreqMUTE:1"); A.lockCmd[0] = 0;
    snprintf(key, sizeof key, "cam|%06x", (unsigned)acc);
    if (gxChg(7, key)) v1Buttons(true, false, "MUTE", "", acc, false);
    gxFlush();
    return;
  }
  const int p = r8::primaryAlert(s.alerts);
  if (p < 0) return;
  const r8::Alert& a = s.alerts.alerts[p];
  const bool isMuted = gxMutedNow(a);
  v1Panel(v, s, &a, isMuted || (a.muteVal >= 2 && a.muteVal <= 6));
  const bool lock = gxCommands(d, a, isMuted);
  const bool lockedOut = a.muteVal == 3 || a.muteVal == 4;
  snprintf(key, sizeof key, "%d|%d|%d|%06x", (int)isMuted, (int)lock, (int)lockedOut, (unsigned)acc);
  if (gxChg(7, key)) v1Buttons(true, lock, isMuted ? "UNMUTE" : "MUTE", lockedOut ? "UNLOCK" : "LOCK OUT", acc, isMuted);
  gxFlush();
}

// ------------------------------------------------------------------ Menu > Colors
static const char* thMenuTitle() { return "Colors"; }
static const char* thMenuValue() { return "Valentine One"; }
static uint32_t thAccent(uint32_t def) { return def; }
static void thLoad() { uint8_t t[6]; if (prefs.getBytes("v1col", t, 6) == 6) for (int i = 0; i < 6; i++) gV1Col[i] = t[i] & 7; }
static void v1ColTap(intptr_t i) {
  if (i >= 0 && i < 6) gV1Col[i] = (uint8_t)((gV1Col[i] + 1) % 8);
  else memcpy(gV1Col, V1_DEF, 6);
  prefs.putBytes("v1col", gV1Col, 6);
}
static void thColorsBuild(lv_obj_t* scr, const r8::DetSettings& d) {
  static const char* const nm[7] = {"Alert count", "Band letters", "Signal bars", "Arrows", "Icons", "Frequency", "Reset"};
  thBuildPage(scr, accentRGB(d), "VALENTINE COLORS", nm, 7, v1ColTap);
}
static void thColorsUpdate(const r8::DetSettings&) {
  for (int i = 0; i < 6; i++) thValue(i, GX_PAL_NAMES[gV1Col[i] & 7], GX_PAL[gV1Col[i] & 7]);
  thValue(6, "Default colors", COL_GREY);
}
