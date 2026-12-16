// t4s3_classic.h - the "Classic" theme for the T4-S3: the idle and alert screens of the original CYD firmware
// redrawn with LVGL at 600x450 (landscape) and 450x600 (portrait). Compiled only with -DTHEME_CLASSIC=1
// (envs t4s3_classic, t4s3_classic_demo); included by t4s3_ui.h inside namespace ui, which switches build() and loop()
// to these screens. Everything that is not the idle or alert screen (menu, colors, picker, diagnostics) is the Vortex code.
//
// The look, from the CYD at 320x240, scaled by 1.875 to the 600x450 panel (not pixel-doubled):
//   - black screen, no top bar; a rounded box on the left with the speed (frame: the detector's color, dimmed, when clear; red on an alert)
//   - the direction arrow in its own column, the band name big, the frequency in amber with "GHz" under it
//   - 8 slanted signal segments (green, yellow, orange, red)
//   - a status strip at the bottom behind a thin line: link state, volts, phone; the MUTE button (amber) on the right
//   - idle: "CLEAR" and the amber scanning bar with "SCANNING" under it
// Added to the original look because the T4-S3 build has them: LOCK OUT / UNLOCK, the other alerts as text lines in the
// strip (the main alert is never repeated), grey locked-out alerts, laser gun names, jammer state, speed cameras.
#pragma once
// (no namespace here: the including file is already inside namespace ui)

static const uint32_t CL_AMBER = 0xFFB000, CL_DIMAMBER = 0x8C6A00, CL_GREEN_DIM = 0x146E28, CL_RED = 0xFF1E14, CL_LOCK = 0x6E6E6E;

// ------------------------------------------------------------------ geometry
struct ClGeo {
  int W, H;
  bool por;
  int bx, by, bw, bh;            // info box (speed)
  int ax, ay, aw, ah;            // arrow canvas
  int px, pw;                    // right panel with the arrow column
  int px2, pw2;                  // right panel without an arrow (camera, laser without direction)
  int bandY, bandH, stateY, stateH, freqY, freqH, unitY, unitH, barY, barH;
  int divY, stripY, line1, rowY, btnY, btnH;
  int idleLabelY, idleLabelH, scanY, scanH, capY;
};
static ClGeo CG;
static void clGeo(bool alert) {
  ClGeo& g = CG = ClGeo();
  g.W = t4::width(); g.H = t4::height(); g.por = t4::portrait();
  if (!g.por) {
    g.bx = 11; g.by = 19; g.bw = 172; g.bh = 319;
    g.ax = 195; g.ay = 26; g.aw = 102; g.ah = 308;
    g.px = 300; g.pw = 294; g.px2 = 200; g.pw2 = 394;
    g.bandY = 8; g.bandH = 76; g.stateY = 84; g.stateH = 36;
    g.freqY = 124; g.freqH = 118; g.unitY = 244; g.unitH = 36;
    g.barY = 300; g.barH = 50;
    g.divY = 358; g.stripY = 364; g.line1 = 364; g.rowY = 392; g.btnY = 372; g.btnH = 72;
    g.idleLabelY = 8; g.idleLabelH = 76; g.scanY = 172; g.scanH = 64; g.capY = 250;
  } else if (!alert) {
    g.bx = 65; g.by = 24; g.bw = 320; g.bh = 300;
    g.px = g.px2 = 20; g.pw = g.pw2 = 410;
    g.divY = 548; g.stripY = 554; g.line1 = 560;
    g.idleLabelY = 342; g.idleLabelH = 76; g.scanY = 436; g.scanH = 64; g.capY = 508;
  } else {
    g.ax = 16; g.ay = 16; g.aw = 120; g.ah = 170;
    g.px = 148; g.pw = 286; g.px2 = 16; g.pw2 = 418;
    g.bandY = 34; g.bandH = 76; g.stateY = 114; g.stateH = 40;
    g.freqY = 196; g.freqH = 118; g.unitY = 314; g.unitH = 34;
    g.barY = 352; g.barH = 50;
    g.divY = 412; g.stripY = 418; g.line1 = 418; g.rowY = 446; g.btnY = 512; g.btnH = 78;
  }
}

// ------------------------------------------------------------------ shared pieces: info box, arrow, signal bar
static lv_color_t *clArrowBuf = nullptr, *clBarBuf = nullptr;
static const int CL_ARROW_PX = 125 * 312, CL_BAR_PX = 430 * 56;
static void clAlloc() {
  if (!clArrowBuf) clArrowBuf = (lv_color_t*)heap_caps_malloc(CL_ARROW_PX * sizeof(lv_color_t), MALLOC_CAP_SPIRAM);
  if (!clBarBuf) clBarBuf = (lv_color_t*)heap_caps_malloc(CL_BAR_PX * sizeof(lv_color_t), MALLOC_CAP_SPIRAM);
}
static lv_obj_t* clCanvas(lv_obj_t* scr, lv_color_t* buf, int x, int y, int w, int h) {
  if (!buf) return nullptr;
  lv_obj_t* c = lv_canvas_create(scr);
  lv_canvas_set_buffer(c, buf, w, h, LV_IMG_CF_TRUE_COLOR);
  lv_obj_set_pos(c, x, y);
  lv_obj_clear_flag(c, LV_OBJ_FLAG_CLICKABLE);
  lv_canvas_fill_bg(c, lv_color_black(), LV_OPA_COVER);
  return c;
}

struct ClInfo { lv_obj_t* frame = nullptr; Slot top, big, cap; };
static ClInfo CI;                                   // the info box of the screen on show (idle, or a landscape alert)
static void clInfoBuild(lv_obj_t* scr, bool alert, uint32_t clearRGB) {
  CI = ClInfo();
  const ClGeo& g = CG;
  CI.frame = box(scr, g.bx, g.by, g.bw, g.bh, 0x000000, 34);
  lv_obj_set_style_border_color(CI.frame, C(alert ? CL_RED : dim(clearRGB, 55)), 0);   // clear: the detector's own color, dimmed
  lv_obj_set_style_border_width(CI.frame, 7, 0);
  const int ix = g.bx + 12, iw = g.bw - 24;
  CI.top = slot(scr, ix, g.by + 14, iw, 40, COL_TEXT);
  CI.big = slot(scr, ix, g.by + (int)(g.bh * 0.41f) - 40, iw, g.bh * 40 / 100 > 124 ? 124 : g.bh * 40 / 100, COL_TEXT);
  CI.cap = slot(scr, ix, g.by + (int)(g.bh * 0.75f) - 20, iw, 40, COL_TEXT);
}
// Number and caption for what the detector's own "left display" setting asks for (the Vortex screens do the same).
static void clInfoUpdate(const View& v, const Snap& s) {
  if (!CI.frame) return;
  const r8::DetSettings& d = s.det;
  const r8::Telemetry& t = s.tel;
  const bool data = v.connected && v.mode != M_NODATA && v.mode != M_SEARCH;
  char big[16] = "--", top[16] = "", cap[16] = "";
  switch (d.leftDisplay) {
    case r8::LD_COMPASS:
      strlcpy(big, data && t.hasHeading ? t.heading.c_str() : "--", sizeof big);
      break;
    case r8::LD_VOLTAGE:
      if (data && t.hasVoltage) snprintf(big, sizeof big, "%.1f", t.voltage);
      strcpy(cap, "volts");
      break;
    case r8::LD_ALTITUDE:
      if (data && t.hasAltitude) snprintf(big, sizeof big, "%d", d.kmh ? (int)lroundf(t.altitude * 0.3048f) : t.altitude);
      strcpy(cap, d.kmh ? "m" : "ft");
      break;
    default:
      if (data && t.hasSpeed) snprintf(big, sizeof big, "%d", d.kmh ? (int)lroundf(t.speed * 1.609344f) : t.speed);
      strcpy(cap, d.kmh ? "km/h" : "mph");
      if (d.leftDisplay == r8::LD_SPEED_COMPASS) strlcpy(top, data && t.hasHeading ? t.heading.c_str() : "--", sizeof top);
  }
  slotText(CI.big, big, &font_mont_b100);
  slotText(CI.top, top, &font_mont_b32);
  slotText(CI.cap, cap, &lv_font_montserrat_32, &lv_font_montserrat_20);
}

// Direction arrow in the proportions of the CYD's: a 3-sided head (44% of the width each side, 34% of the height) on a
// shaft (26% of the width); the side arrow is double headed.
static char clArrowDir = 0; static uint32_t clArrowCol = 1;
static void clArrow(lv_obj_t* canvas, int w, int h, char dir, uint32_t col) {
  if (!canvas || (dir == clArrowDir && col == clArrowCol)) return;
  clArrowDir = dir; clArrowCol = col;
  lv_canvas_fill_bg(canvas, lv_color_black(), LV_OPA_COVER);
  if (dir != 'F' && dir != 'R' && dir != 'S') return;
  lv_draw_rect_dsc_t r;
  lv_draw_rect_dsc_init(&r);
  r.bg_color = C(col); r.bg_opa = LV_OPA_COVER;
  const int cx = w / 2;
  if (dir == 'S') {
    const int cy = h / 2, hw = w * 38 / 100, hh = w * 38 / 100, sh = w * 11 / 100;
    lv_point_t l[3] = {{0, (lv_coord_t)cy}, {(lv_coord_t)hw, (lv_coord_t)(cy - hh)}, {(lv_coord_t)hw, (lv_coord_t)(cy + hh)}};
    lv_point_t rr[3] = {{(lv_coord_t)(w - 1), (lv_coord_t)cy}, {(lv_coord_t)(w - 1 - hw), (lv_coord_t)(cy - hh)}, {(lv_coord_t)(w - 1 - hw), (lv_coord_t)(cy + hh)}};
    lv_canvas_draw_polygon(canvas, l, 3, &r);
    lv_canvas_draw_polygon(canvas, rr, 3, &r);
    lv_canvas_draw_rect(canvas, hw - 2, cy - sh, w - 2 * hw + 4, 2 * sh, &r);
    return;
  }
  const int head = h * 34 / 100, hw = w * 44 / 100, sw = w * 26 / 100;
  if (dir == 'F') {
    lv_point_t t[3] = {{(lv_coord_t)cx, 0}, {(lv_coord_t)(cx - hw), (lv_coord_t)head}, {(lv_coord_t)(cx + hw), (lv_coord_t)head}};
    lv_canvas_draw_polygon(canvas, t, 3, &r);
    lv_canvas_draw_rect(canvas, cx - sw / 2, head - 2, sw, h - head + 2, &r);
  } else {
    lv_point_t t[3] = {{(lv_coord_t)cx, (lv_coord_t)(h - 1)}, {(lv_coord_t)(cx - hw), (lv_coord_t)(h - 1 - head)}, {(lv_coord_t)(cx + hw), (lv_coord_t)(h - 1 - head)}};
    lv_canvas_draw_polygon(canvas, t, 3, &r);
    lv_canvas_draw_rect(canvas, cx - sw / 2, 0, sw, h - head + 2, &r);
  }
}

// 8 slanted segments (parallelograms) like the CYD's, filling exactly w pixels.
static int clBarKey = -1;
static void clBar(lv_obj_t* canvas, int w, int h, int strength, bool locked, bool muted) {
  if (!canvas) return;
  const int key = (w << 16) | (strength << 8) | (locked ? 2 : 0) | (muted ? 1 : 0);
  if (key == clBarKey) return;
  clBarKey = key;
  lv_canvas_fill_bg(canvas, lv_color_black(), LV_OPA_COVER);
  const int skew = h * 24 / 100 + 1, gap = 4, sw = (w - skew - 7 * gap) / 8;
  lv_draw_rect_dsc_t r;
  lv_draw_rect_dsc_init(&r);
  r.bg_opa = LV_OPA_COVER;
  for (int i = 0; i < 8; i++) {
    r.bg_color = C(i >= strength ? COL_UNLIT : locked ? 0x555555 : muted ? dim(segRGB(i), 45) : segRGB(i));
    const int x = i * (sw + gap);
    lv_point_t p[4] = {{(lv_coord_t)(x + skew), 0}, {(lv_coord_t)(x + skew + sw), 0}, {(lv_coord_t)(x + sw), (lv_coord_t)(h - 1)}, {(lv_coord_t)x, (lv_coord_t)(h - 1)}};
    lv_canvas_draw_polygon(canvas, p, 4, &r);
  }
}

// ------------------------------------------------------------------ status strip text
static void clStatusText(char* out, size_t n, const View& v, bool alert, int more) {
  const bool shot = ::gShot;
  const char* model = gModelTxt[0] ? gModelTxt : "R8W";
  size_t k = 0;
  if (!(v.connected || shot)) { char mdl[16]; lt::model(mdl, sizeof mdl, gModelTxt); lt::bar(out, n, v.linkOn, gLinkPhase, mdl); return; }
#if DEMO_MODE
  if (!shot) k = snprintf(out, n, "DEMO (fake alerts)");
  else
#endif
  {
    if (v.mode == M_NODATA) k = snprintf(out, n, "%s: no data", model);
    else if (!alert) k = snprintf(out, n, "%s linked", model);
    else out[0] = 0;
  }
  if (v.hasVolt || shot) { float vv = v.hasVolt ? v.volt : 12.1f; if (k < n) k += snprintf(out + k, n - k, k ? "   %.1fV" : "%.1fV", vv); }
  if (!alert && !v.heading.empty() && k < n) k += snprintf(out + k, n - k, "   %s", v.heading.c_str());
  if (pairingActive() && !shot) { int ps = pairingSecsLeft(); if (k < n) k += snprintf(out + k, n - k, "   PAIRING %d:%02d", ps / 60, ps % 60); }
  else if ((gPhone > 0 || shot) && k < n) k += snprintf(out + k, n - k, k ? "   +PHONE" : "+PHONE");
  { char pm[12]; piMarkText(gPv, pm, sizeof pm, alert); if (pm[0] && k < n) k += snprintf(out + k, n - k, k ? "   %s" : "%s", pm); }   // "+PI", "+POLICE" under an alert
  if (more > 0 && k < n) k += snprintf(out + k, n - k, k ? "   +%d more" : "+%d more", more);
  if (gWifiIcon && k < n) snprintf(out + k, n - k, k ? "   " LV_SYMBOL_WIFI : LV_SYMBOL_WIFI);   // Wi-Fi connected right now
}

// ------------------------------------------------------------------ idle
struct ClIdle { Slot label, cap, stat; lv_obj_t* scan[14] = {}; int nScan = 14;
  bool wide = false; esc::SpeedSeen spd; } CLI;   // wide: no info box (Escort family with no speed), the rest takes its place
// Scanning bar boxes across x .. x + w at y.
static void clScanPlace(int x, int w, int y) {
  const int gap = CG.por ? 5 : 4, sw = (w - 4 - (CLI.nScan - 1) * gap) / CLI.nScan, sx = x + (w - (CLI.nScan * sw + (CLI.nScan - 1) * gap)) / 2;
  for (int i = 0; i < CLI.nScan; i++) { lv_obj_set_pos(CLI.scan[i], sx + i * (sw + gap), y); lv_obj_set_size(CLI.scan[i], sw, CG.scanH); }
}
// With or without the info box. Landscape: the label, caption and bar take the full width, centred. Portrait: they move
// up into the middle of the space above the strip.
static void clIdleLayout(bool wide) {
  CLI.wide = wide;
  const ClGeo& g = CG;
  const int x = wide && !g.por ? 20 : g.px, w = wide && !g.por ? g.W - 40 : g.pw;
  const int dy = wide && g.por ? (g.divY - (g.capY + 34 - g.idleLabelY)) / 2 - g.idleLabelY : 0;
  const lv_align_t al = g.por || wide ? LV_ALIGN_CENTER : LV_ALIGN_LEFT_MID;
  const lv_text_align_t ta = al == LV_ALIGN_CENTER ? LV_TEXT_ALIGN_CENTER : LV_TEXT_ALIGN_LEFT;
  Slot* ss[2] = {&CLI.label, &CLI.cap};
  for (Slot* s : ss) { moveSlot(*s, x, w); lv_obj_set_x(s->box, x); lv_obj_set_style_text_align(s->l, ta, 0); lv_obj_align(s->l, al, 0, 0); }
  lv_obj_set_y(CLI.label.box, g.idleLabelY + dy); lv_obj_set_y(CLI.cap.box, g.capY + dy);
  clScanPlace(x, w, g.scanY + dy);
}
static void clBuildIdle(lv_obj_t* scr, const r8::DetSettings& d) {
  CLI = ClIdle();
  clGeo(false);
  clAlloc();
  const ClGeo& g = CG;
  onTap(scr, "screen (menu)", goPage, PG_MENU);
  // long press: step the detector's sensitivity, as on the Vortex screen (idleLongPress: Uniden, Escort, V1 writes only)
  lv_obj_add_event_cb(scr, [](lv_event_t*) { idleLongPress(); }, LV_EVENT_LONG_PRESSED, nullptr);
  clInfoBuild(scr, false, accentRGB(d));
  box(scr, 0, g.divY, g.W, 2, COL_UNLIT);
  const lv_align_t al = g.por ? LV_ALIGN_CENTER : LV_ALIGN_LEFT_MID;
  CLI.label = slot(scr, g.px, g.idleLabelY, g.pw, g.idleLabelH, accentRGB(d), al);
  CLI.cap = slot(scr, g.px, g.capY, g.pw, 34, COL_GREY, al);
  CLI.stat = slot(scr, 14, g.line1, g.W - 28, 28, COL_GREY, LV_ALIGN_LEFT_MID);
  CLI.nScan = 14;
  for (int i = 0; i < CLI.nScan; i++) CLI.scan[i] = box(scr, 0, 0, 1, 1, COL_UNLIT, 0);
  clScanPlace(g.px, g.pw, g.scanY);
}
static void clUpdateIdle(const View& v, const Snap& s) {
  const r8::DetSettings& d = s.det;
  clInfoUpdate(v, s);
  {                                                   // Escort family (Cobra RAD 700i): no speed, so no empty box
    const bool data = v.connected && v.mode != M_NODATA && v.mode != M_SEARCH;
    const bool boxOn = esc::showSpeedBox(gEscActive, CLI.spd.update(v.connected, data && s.tel.hasSpeed));
    show(CI.frame, boxOn); show(CI.top.box, boxOn); show(CI.big.box, boxOn); show(CI.cap.box, boxOn);
    if (boxOn == CLI.wide) clIdleLayout(!boxOn);
  }
  moveSlot(CLI.stat, 14, CG.W - 28);
  char lab[24] = "", cap[48] = "";
  uint32_t lc = accentRGB(d);                         // CLEAR in the detector's color
  bool scanOn = false, sensText = false;              // sensText: the caption is the sensitivity mode
  gIdleCity = (s.connected && d.valid && !ds1Now() && !gV1Active && !gEscActive) ? d.cityMode : -1;   // for the long press
  if (!v.linkOn || !v.connected) { char mdl[16]; lt::model(mdl, sizeof mdl, gModelTxt); lt::idle(lab, sizeof lab, cap, sizeof cap, v.linkOn, v.connected, false, gLinkPhase, mdl, v.dataAgeS); lc = COL_GREY; cap[0] = 0; }
  else if (v.mode == M_NODATA) {                      // linked, but the detector sends nothing: say so in plain words
    char mdl[16]; lt::model(mdl, sizeof mdl, gModelTxt); lt::idle(lab, sizeof lab, cap, sizeof cap, true, true, true, gLinkPhase, mdl, v.dataAgeS, v.upAgeS);
    lc = CL_AMBER;
  }
  else {
    scanOn = true;
    const bool own = gColSrc != 0;
    if (own && gArrowCol[AB_CLEAR] >= AC_N) lab[0] = 0;                // "Clear text" turned off in the colors page
    else { strcpy(lab, "CLEAR"); if (own) lc = r8::ARROW_PALETTE[gArrowCol[AB_CLEAR] % 7]; }
    // the detector's sensitivity mode when its display shows it (Auto, Highway ...), else the CYD's "SCANNING"
    // Escort: its sensitivity (setting 01, esc::sensName; Cobra: esc::cobraSensName) where a Uniden shows its mode;
    // SCANNING until read or when the value has no name yet (logged as "[esc] setting 01 = n")
    if (gEscActive) { const char* sn = esc::sensNameFor(gEscSens, gEscCobra); strlcpy(cap, sn ? sn : "SCANNING", sizeof cap); sensText = sn != nullptr; }
    else if (d.displayMode == r8::DM_SCAN || d.displayMode == r8::DM_TIME || ds1Now()) strcpy(cap, "SCANNING");
    else { snprintf(cap, sizeof cap, "%s", r8::CITY_NAMES[d.cityMode & 3]); sensText = true; }
  }
  gIdleShowsSens = sensText;                          // long press: no toast when the caption shows the change
  setColor(CLI.label.l, lc);
  slotText(CLI.label, lab, &font_mont_b56, &font_mont_b32);
  show(CLI.label.l, lab[0] != 0);
  uint32_t cc = COL_GREY;
  if (!scanOn && !cap[0] && pairingActive() && !::gShot) {
    int ps = pairingSecsLeft(); snprintf(cap, sizeof cap, "Pairing %d:%02d: connect phone", ps / 60, ps % 60); cc = COL_PAIR;
  }
  setColor(CLI.cap.l, cc);
  slotText(CLI.cap, cap, &lv_font_montserrat_28, &lv_font_montserrat_16);
  show(CLI.cap.l, cap[0] != 0);
  char st[96];
  clStatusText(st, sizeof st, v, false, 0);
  setColor(CLI.stat.l, v.connected || ::gShot ? COL_GREY : CL_AMBER);
  slotText(CLI.stat, st, &lv_font_montserrat_24, &lv_font_montserrat_16);
  // scanning bar: an amber head sweeps back and forth with a fading trail (same colors as the CYD)
  static const uint32_t trail[4] = {CL_AMBER, 0xAA7D00, 0x5F4600, 0x322600};
  const int N = CLI.nScan, period = 2 * (N - 1);
  const int ph = (int)((millis() / 70) % period), head = ph < N ? ph : period - ph, dir = ph < N ? 1 : -1;
  for (int i = 0; i < N; i++) {
    show(CLI.scan[i], scanOn);
    if (!scanOn) continue;
    const int behind = (head - i) * dir;
    setBg(CLI.scan[i], behind >= 0 && behind < 4 ? trail[behind] : COL_UNLIT);
  }
}

// ------------------------------------------------------------------ alert
struct ClAlert {
  Slot band, state, freq, unit, stat;
  Slot rowDir[2], rowBand[2], rowFreq[2];
  lv_obj_t *arrow = nullptr, *bar = nullptr, *div = nullptr;
  int statW = 186;                                     // the strip text's full width
  lv_obj_t *btnMute = nullptr, *btnLock = nullptr, *lblMute = nullptr, *lblLock = nullptr;
  int wide = -1, lockShown = -1, nRows = -1, barW = 0;
  bool hasBox = false, demoMenu = false;
} CLA;

static lv_obj_t* clButton(lv_obj_t* scr, lv_obj_t** lbl, const char* name, intptr_t which) {
  lv_obj_t* b = lv_btn_create(scr);
  lv_obj_set_style_radius(b, 16, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_border_width(b, 3, 0);
  lv_obj_set_style_border_color(b, C(CL_AMBER), 0);
  *lbl = label(b, &font_mont_b32, COL_TEXT, "");
  onTap(b, name, sendCmd, which);
  return b;
}
// Filled amber with black text (MUTE), or dark with an amber frame and amber text (UNMUTE, LOCK OUT, UNLOCK).
static void clBtnStyle(lv_obj_t* b, lv_obj_t* l, const char* txt, uint32_t col, bool filled) {
  lv_obj_update_layout(b);
  fitText(l, txt, lv_obj_get_width(b) - 14, CG.btnH - 12, &font_mont_b48, &font_mont_b32);
  lv_obj_center(l);
  setBg(b, filled ? col : 0x000000);
  if (lv_obj_get_style_border_color(b, 0).full != C(col).full) lv_obj_set_style_border_color(b, C(col), 0);
  setColor(l, filled ? 0x000000 : col);
}

static void clBuildAlert(lv_obj_t* scr, const r8::DetSettings& d) {
  A = AlertUi();
  CLA = ClAlert();
  clGeo(true);
  clAlloc();
  clArrowDir = 0; clArrowCol = 1; clBarKey = -1;
  const ClGeo& g = CG;
  onTap(scr, "screen (mute)", tapMute);
  CLA.hasBox = !g.por;
  if (CLA.hasBox) clInfoBuild(scr, true, 0); else CI = ClInfo();
  CLA.div = box(scr, 0, g.divY, g.W, 2, COL_UNLIT);
  CLA.arrow = clCanvas(scr, clArrowBuf, g.ax, g.ay, g.aw, g.ah);
  CLA.bar = clCanvas(scr, clBarBuf, g.px, g.barY, g.pw, g.barH);
  CLA.barW = g.pw;
  int bandW = g.pw;
#if DEMO_MODE
  if (!::gShot) {                                    // demo alerts never end: keep the menu reachable
    lv_obj_t* mb = menuButton(scr, CL_AMBER, 80, 52);
    lv_obj_set_pos(mb, g.W - 90, 4);
    onTap(mb, "menu button", goPage, PG_MENU);
    CLA.demoMenu = true;
    bandW -= 90;
  }
#endif
  CLA.band = slot(scr, g.px, g.bandY, bandW, g.bandH, COL_TEXT, LV_ALIGN_LEFT_MID);
  CLA.state = slot(scr, g.px, g.stateY, g.pw, g.stateH, CL_AMBER, LV_ALIGN_LEFT_MID);
  CLA.freq = slot(scr, g.px, g.freqY, g.pw, g.freqH, CL_AMBER, LV_ALIGN_LEFT_MID);
  CLA.unit = slot(scr, g.px, g.unitY, g.pw, g.unitH, CL_AMBER, LV_ALIGN_LEFT_MID);
  CLA.stat = slot(scr, 14, g.line1, 186, 28, COL_GREY, LV_ALIGN_LEFT_MID);
  for (int r = 0; r < 2; r++) {
    const int y = g.rowY + r * 28;
    CLA.rowDir[r] = slot(scr, 14, y, 40, 28, COL_TEXT);
    CLA.rowBand[r] = slot(scr, 58, y, 70, 28, COL_TEXT, LV_ALIGN_LEFT_MID);
    CLA.rowFreq[r] = slot(scr, 132, y, 94, 28, COL_TEXT, LV_ALIGN_LEFT_MID);
  }
  CLA.btnMute = clButton(scr, &CLA.lblMute, "MUTE", 0);
  CLA.btnLock = clButton(scr, &CLA.lblLock, "LOCK OUT", 1);
  lv_obj_set_height(CLA.btnMute, g.btnH); lv_obj_set_height(CLA.btnLock, g.btnH);
  lv_obj_set_y(CLA.btnMute, g.btnY); lv_obj_set_y(CLA.btnLock, g.btnY);
  A.toast = slot(scr, 8, g.stripY + 2, g.W - 16, g.H - g.stripY - 4, CL_AMBER);   // brief feedback over the strip
  lv_obj_set_style_bg_color(A.toast.box, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(A.toast.box, LV_OPA_COVER, 0);
  show(A.toast.box, false);
}

// The band's height: with a mute / jammer state to show (MUTED, JAMMING ...) its own line under the band; most alerts have
// none, and then the band takes that line's room too. The band uses the 100 px font either way where the name fits
// (Ka, K, X: its 73 px line fits the 76 px band), so muting never shrinks it.
static void clBandRoom(bool state) {
  const ClGeo& g = CG;
  setSlotH(CLA.band, state ? g.bandH : g.stateY + g.stateH - g.bandY);
}

// Positions that depend on the alert: arrow column or not, LOCK OUT button or not, number of rows.
static void clLayoutAlert(bool arrow, bool lock, int nRows) {
  const ClGeo& g = CG;
  if (CLA.wide != (arrow ? 0 : 1)) {
    CLA.wide = arrow ? 0 : 1;
    const int x = arrow ? g.px : g.px2, w = arrow ? g.pw : g.pw2;
    moveSlot(CLA.band, x, CLA.demoMenu ? w - 90 : w);
    moveSlot(CLA.state, x, w);
    moveSlot(CLA.freq, x, w);
    moveSlot(CLA.unit, x, w);
    lv_obj_set_x(CLA.bar, x);
    if (CLA.bar) lv_canvas_set_buffer(CLA.bar, clBarBuf, w, g.barH, LV_IMG_CF_TRUE_COLOR);   // wider without the arrow column
    CLA.barW = w;
    clBarKey = -1;
    if (CLA.arrow) show(CLA.arrow, arrow);
  }
  if (CLA.lockShown != (int)lock) {
    CLA.lockShown = lock;
    show(CLA.btnLock, lock);
    int mx, mw, lx, lw;
    if (!g.por) { mw = lock ? 190 : 196; mx = g.W - 6 - mw; lw = 190; lx = mx - 10 - lw; }
    else { mw = lock ? 207 : g.W - 24; mx = g.W - 12 - mw; lw = 207; lx = 12; }
    lv_obj_set_x(CLA.btnMute, mx); lv_obj_set_width(CLA.btnMute, mw);
    lv_obj_set_x(CLA.btnLock, lx); lv_obj_set_width(CLA.btnLock, lw);
    lv_obj_set_user_data(CLA.lblMute, nullptr); lv_obj_set_user_data(CLA.lblLock, nullptr);
    // the strip text keeps to the left of the buttons (landscape); portrait has the buttons on their own row
    const int tw = g.por ? g.W - 28 : (lock ? lx : mx) - 14 - 10;
    CLA.statW = tw;
    moveSlot(CLA.stat, 14, tw);
    for (int r = 0; r < 2; r++) {
      const int fx = g.por ? 132 : 132;
      moveSlot(CLA.rowFreq[r], fx, g.por ? g.W - 14 - fx : tw - (fx - 14) > 40 ? tw - (fx - 14) : 40);
    }
  }
  if (CLA.nRows != nRows) {
    CLA.nRows = nRows;
    for (int r = 0; r < 2; r++) {
      const bool on = r < nRows;
      show(CLA.rowDir[r].box, on); show(CLA.rowBand[r].box, on); show(CLA.rowFreq[r].box, on);
    }
  }
}

static void clUpdateAlert(const View& v, const Snap& s) {
  const r8::DetSettings& d = s.det;
  const ClGeo& g = CG;
  if (A.toastMs && millis() - A.toastMs > 3500) { show(A.toast.box, false); A.toastMs = 0; }
  clInfoUpdate(v, s);
  moveSlot(CLA.stat, 14, CLA.statW);
  char stt[96];
  if (v.mode == M_CAM) {
    const std::string camLbl = r8::camLabel(v.camKind);   // known kinds in words, any other kind as sent
    const char* k = camLbl.c_str();
    setColor(CLA.band.l, arrowRGB(d, r8::BG_GATSO, 'F'));
    clBandRoom(true);
    slotText(CLA.band, k, &font_mont_b56, &font_mont_b32);
    char b[16] = "";
    if (v.camDist >= 0) snprintf(b, sizeof b, "%d", v.camDist);
    setColor(CLA.freq.l, COL_TEXT);
    slotText(CLA.freq, b, &font_mont_b100);
    setColor(CLA.unit.l, CL_AMBER);
    slotText(CLA.unit, v.camDist >= 0 ? "ft" : "", &lv_font_montserrat_32);
    char lim[24] = "";
    if (v.camLimit > 0) snprintf(lim, sizeof lim, "LIMIT %d", v.camLimit);
    // the limit sits where the signal bar is on a radar alert (as on the CYD)
    clArrow(CLA.arrow, g.aw, g.ah, 0, 0);
    show(CLA.bar, false);
    setColor(CLA.state.l, COL_TEXT);
    setSlotH(CLA.state, g.stateH);                     // a laser before may have left it at the bar's height
    slotText(CLA.state, lim, &lv_font_montserrat_32, &lv_font_montserrat_20);
    lv_obj_set_y(CLA.state.box, g.barY);
    clStatusText(stt, sizeof stt, v, true, 0);
    slotText(CLA.stat, stt, &lv_font_montserrat_24, &lv_font_montserrat_16);
    strcpy(A.muteCmd, "BTreqMUTE:1"); A.lockCmd[0] = 0;
    clLayoutAlert(false, false, 0);
    clBtnStyle(CLA.btnMute, CLA.lblMute, "MUTE", CL_AMBER, true);
    return;
  }
  lv_obj_set_y(CLA.state.box, g.stateY);
  const int p = r8::primaryAlert(s.alerts);
  if (p < 0) return;
  const r8::Alert& a = s.alerts.alerts[p];
  const r8::BandGrp bg = r8::bandGroup(a.band);
  const bool muted = a.muteVal >= 2 && a.muteVal <= 6;
  // locked-out (mute memory) alerts are grey, also from the first packet of a returning signal (same rule as the Vortex screen)
  static float lockedF[8] = {0}; static uint32_t openSince[8] = {0}; static uint8_t lockedN = 0;
  bool lockedOut = a.muteVal == 3 || a.muteVal == 4;
  if (a.hasFreq) {
    int hit = -1;
    for (int i = 0; i < 8; i++) if (lockedF[i] && fabsf(lockedF[i] - a.freqGhz) < 0.0025f) hit = i;
    if (lockedOut) {
      if (hit < 0) { hit = lockedN++ & 7; lockedF[hit] = a.freqGhz; }
      openSince[hit] = 0;
    } else if (hit >= 0 && a.muteVal == 1) {
      if (!openSince[hit]) openSince[hit] = millis() | 1;
      if (millis() - openSince[hit] < 1200 && !(gUnlockMs && millis() - gUnlockMs < 4000)) lockedOut = true;
      else lockedF[hit] = 0;
    }
  }
  // Escort family: locked out on the detector (its band byte has bit 5 clear: escAlertLocked): grey and LOCKED
  const bool escLocked = escAlertLocked(a);
  if (escLocked) lockedOut = true;
  const uint32_t arrowC = lockedOut ? CL_LOCK : muted ? dim(arrowRGB(d, bg, a.dir), 45) : arrowRGB(d, bg, a.dir);
  const uint32_t bandC = lockedOut ? CL_LOCK : muted ? dim(bandRGB(d, bg, a.dir, a.strength), 55) : bandRGB(d, bg, a.dir, a.strength);
  const bool arrow = a.dir == 'F' || a.dir == 'R' || a.dir == 'S';
  // Laser from any detector (laserNoBar): no strength bar. The state (JAMMING, DISARMED, MUTED) moves down into the bar's place in a
  // bigger font, as the camera LIMIT does, and the band takes the state line's room.
  const bool noBar = laserNoBar(a);
  show(CLA.bar, !noBar);
  clArrow(CLA.arrow, g.aw, g.ah, a.dir, arrowC);
  std::string bn = r8::alertLabel(a);               // "GATSO RT4"; Escort / DS1 "GATSO" stays one word; Cobra LASER (its rate goes below)
  setColor(CLA.band.l, bandC);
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
  } else strlcpy(st, escLocked ? "LOCKED OUT" : muteName(a.muteVal), sizeof st);
  clBandRoom(st[0] != 0 && !noBar);                  // no state line: the band takes its room too
  slotText(CLA.band, bn.c_str(), &font_mont_b100, &font_mont_b32);   // big with or without the state line
  setColor(CLA.state.l, jamming ? 0xFF3B30 : lockedOut ? 0x9A9A9A : CL_AMBER);
  setSlotH(CLA.state, noBar ? g.barH : g.stateH);
  lv_obj_set_y(CLA.state.box, noBar ? g.barY : g.stateY);
  slotText(CLA.state, st, noBar ? &font_mont_b48 : &lv_font_montserrat_28, F_MIN);
  char f[24] = "";
  if (a.hasFreq) snprintf(f, sizeof f, "%.3f", a.freqGhz);
  static const char* const guns[20] = {"Generic laser", "LTI 20/20", "Stalker", "RIEGL", "Laser Ally", "Kustom", "Atlanta",
      "Laveg", "SL700", "SCS-102", "TraffiPat", "Truspeed S", "Stealth", "TruCam", "XLR", "DragonEye",
      "DragonEye", "PoliScan", "Traffistar S350", "Vitronic PoliScan"};
  const bool gun = bg == r8::BG_LASER && d.laserGunId && a.laserId >= 0 && a.laserId < 20;
  if (gun) strlcpy(f, guns[a.laserId], sizeof f);
  if (!f[0]) strlcpy(f, r8::laserRateText(a).c_str(), sizeof f);   // Cobra laser: "100 PPS" on its own line
  setColor(CLA.freq.l, lockedOut ? CL_LOCK : muted ? CL_DIMAMBER : CL_AMBER);
  slotText(CLA.freq, f, &font_mont_b100, &font_mont_b32);
  setColor(CLA.unit.l, lockedOut ? CL_LOCK : muted ? CL_DIMAMBER : CL_AMBER);
  slotText(CLA.unit, a.hasFreq && !gun ? "GHz" : "", &lv_font_montserrat_32);
  clBar(CLA.bar, CLA.barW, g.barH, a.strength, lockedOut, muted);

  // the other alerts (never the main one) as text lines in the strip; what does not fit becomes "+N more"
  const int n = (int)s.alerts.alerts.size();
  int others[2]; int nr = 0, more = 0;
  for (int k = 0; k < n; k++) { if (k == p) continue; if (nr < 2) others[nr++] = k; else more++; }
  for (int r = 0; r < nr; r++) {
    const r8::Alert& x = s.alerts.alerts[others[r]];
    char t[16];
    if (x.hasFreq) snprintf(t, sizeof t, "%.3f", x.freqGhz); else t[0] = 0;
    const bool xl = x.muteVal == 3 || x.muteVal == 4 || escAlertLocked(x);
    const uint32_t rc = xl ? CL_LOCK : 0xC8C8C8;
    setColor(CLA.rowDir[r].l, rc); setColor(CLA.rowBand[r].l, rc); setColor(CLA.rowFreq[r].l, rc);
    slotText(CLA.rowDir[r], dirSym(x.dir), &lv_font_montserrat_24);
    slotText(CLA.rowBand[r], r8::alertLabel(x, true).c_str(), &lv_font_montserrat_24, &lv_font_montserrat_16);
    slotText(CLA.rowFreq[r], t, &lv_font_montserrat_24, &lv_font_montserrat_16);
  }
  clStatusText(stt, sizeof stt, v, true, more);
  slotText(CLA.stat, stt, &lv_font_montserrat_24, &lv_font_montserrat_16);

  // MUTE / UNMUTE and LOCK OUT / UNLOCK (rules as on the Vortex screen)
  bool isMuted = muteObserve(a, jam);
  if (gMutePend >= 0) {
    if ((gMutePend == 1) == isMuted || millis() - gMutePendMs > 8000) gMutePend = -1;
    else isMuted = gMutePend == 1;
  }
  strcpy(A.muteCmd, isMuted ? "BTreqMUTE:0" : "BTreqMUTE:1");
  const bool escMuted = gEscActive && !gEscToggle && isMuted;   // Redline / MaxCam: no unmute command, the button just says Muted (a Cobra: UNMUTE sends 9E 00)
  if (escMuted) A.muteCmd[0] = 0;
  const bool locked = a.muteVal == 3 || a.muteVal == 4 || escAlertLocked(a);
  const bool lockable = !gV1Active && !gEscActive && (locked || r8::canLockOut(d, a.band));   // Escort: no Uniden lock-out
  std::string code = lockable ? r8::lockoutCode(a.band, a.freqStr) : std::string();
  if (!code.empty()) snprintf(A.lockCmd, sizeof A.lockCmd, "BTreqMMEM:%d,%s", locked ? 0 : 1, code.c_str());
  else if (escLockButton(a)) { snprintf(A.lockCmd, sizeof A.lockCmd, "ESCreqLOCK:%d", locked ? 0 : 1); code = A.lockCmd; }   // Cobra X / K, or locked out
  else A.lockCmd[0] = 0;
  bool lock = !code.empty();
  if (jam) {
    if (jamming) strcpy(A.muteCmd, "BTreqMUTE:4");
    A.lockCmd[0] = 0; lock = false;
  }
  clLayoutAlert(arrow, lock, nr);
  if (jamming) clBtnStyle(CLA.btnMute, CLA.lblMute, "DISARM", CL_RED, true);
  else clBtnStyle(CLA.btnMute, CLA.lblMute, escMuted ? "Muted" : isMuted ? "UNMUTE" : "MUTE", CL_AMBER, !isMuted);
  if (lock) clBtnStyle(CLA.btnLock, CLA.lblLock, locked ? "UNLOCK" : "LOCK OUT", CL_AMBER, false);
}

