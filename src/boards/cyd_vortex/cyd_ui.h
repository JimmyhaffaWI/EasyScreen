// cyd_ui.h - reduced LVGL 8.4 UI for the CYD, "Uniden" theme (320x240 landscape, resistive touch, no PSRAM).
// Included by board_ui.h, which core/app.cpp includes after the shared core state, so it uses g / Guard / View / buildView / prefs.
//
// It follows t4s3_ui.h (same theme, colors that follow the detector, the same alert layout ideas and the same
// MUTE / LOCK OUT / UNLOCK / DISARM rules), cut down to what fits a 320x240 screen and ~100 KB of free RAM:
//   idle   : status bar, speed / compass / volts box in the detector's frame color, sensitivity name + scan bar
//   alert  : direction arrow, band, frequency, signal bar, up to 2 more alerts, big MUTE and LOCK OUT buttons
//   camera : distance to the camera, speed limit
//   menu   : one page of nine big tiles (brightness, layout, colors, radar link, pair phone, forget phones,
//            calibrate touch, diagnostics, exit), plus the colors, forget and diagnostics pages
// Screens are separate lv_obj screens: a switch builds the new screen, loads it and deletes the old one.
// Taps act on release and only if the finger stayed put (no swipes). Tap anywhere on an alert = MUTE, never UNMUTE
// and never LOCK OUT.
#pragma once
#include "../auto_dim.h"
#include <lvgl.h>
#include "cyd_lvgl.h"
#include "../cyd/cyd_panel_colors.h"
#include "uniden_settings.h"

namespace ui {
static cydpanel::Colors panelColors;

// ------------------------------------------------------------------ settings (Preferences namespace "r8cyd")
static int gOrient = 0;                    // reported by "!get" only (T4-S3 name): 0 landscape, 1 flipped
static bool gHud = false;                  // layout is HUD or HUD flip (mirror for a windshield reflection)
static int gColSrc = 0;                    // "colsrc": 0 = match the detector, 1 = manual (per band, "acol" + "frame")
static int gFrameCol = 5;                  // "frame": manual frame/accent colour, index into r8::BG_PALETTE

enum Page : uint8_t { PG_MAIN, PG_MENU, PG_COLORS, PG_DIAG, PG_FORGET, PG_FINDDET, PG_PANEL };
enum Kind : uint8_t { K_NONE, K_IDLE, K_ALERT, K_MENU, K_COLORS, K_DIAG, K_FORGET, K_FINDDET, K_PI, K_PANEL };
static Page page = PG_MAIN;
static Kind cur = K_NONE;
static PiView gPv;
static bool rebuild = false;
static uint32_t builtDetSeq = 0xFFFFFFFF;
static uint32_t switchedMs = 0;
static lv_indev_t* touch = nullptr;
static const int TAP_SLOP = 32;            // px a finger may move between press and release and still count as a tap
static const int W = cy::W, H = cy::H;

// ------------------------------------------------------------------ what the core asks of every board's UI (docs/BOARDS.md)
static int NPICK = 0;                      // Info Box pictures: this theme has none (the left box follows the detector's own setting)
static uint8_t pickList[1];
static const char* infoName(int v) { return v < IB_N ? IB_NAME[v] : ""; }
static void setBrightness(uint8_t duty) { cy::setBrightness(duty); }
static void cfgExtra() { Serial.printf(" bpct=%d orient=%d hud=%d colsrc=%d frame=%d", gBrightPct, gOrient, gHud ? 1 : 0, gColSrc, gFrameCol); }

static void requestRebuild() { rebuild = true; }

// ------------------------------------------------------------------ helpers
static lv_color_t C(uint32_t rgb) { return lv_color_hex(rgb); }
static uint32_t dim(uint32_t c, int pct) {
  return (((c >> 16 & 255) * pct / 100) << 16) | (((c >> 8 & 255) * pct / 100) << 8) | ((c & 255) * pct / 100);
}
static const uint32_t COL_GREY = 0x8C8C8C, COL_UNLIT = 0x262626, COL_TILE = 0x1C1C1C, COL_TEXT = 0xFFFFFF;

static uint32_t segRGB(int i) {           // signal bar segment i (0..7), like the detector: green, yellow, orange, red
  if (i == 0) return 0x3CE65A;
  if (i <= 4) return 0xFFD700;
  if (i == 5) return 0xFF8C00;
  return 0xFF1E14;
}
static int abOf(r8::BandGrp b) {
  switch (b) {
    case r8::BG_K: return AB_K;   case r8::BG_KA: return AB_KA; case r8::BG_MRCD: return AB_MR;
    case r8::BG_GATSO: return AB_CAM; case r8::BG_LASER: return AB_LASER; default: return AB_X;
  }
}
static uint32_t accentRGB(const r8::DetSettings& d) {
  return r8::BG_PALETTE[(gColSrc ? gFrameCol : d.bgColor) & 7];
}
static uint32_t arrowRGB(const r8::DetSettings& d, r8::BandGrp b, char dir) {
  if (gColSrc) return r8::ARROW_PALETTE[gArrowCol[abOf(b)] % 7];
  uint8_t v;
  if (b == r8::BG_LASER) v = (dir == 'R' && d.laserArrowR != 0xff) ? d.laserArrowR : d.laserArrowF;
  else v = (dir == 'R' && d.rearArrow[b] != 0xff) ? d.rearArrow[b] : d.arrow[b];
  return r8::ARROW_PALETTE[v % 7];
}
static uint32_t bandRGB(const r8::DetSettings& d, r8::BandGrp b, char dir, int strength) {
  if (gColSrc || b == r8::BG_LASER) return arrowRGB(d, b, dir);
  uint8_t v = d.bandCol[b];
  if (v == r8::BANDCOL_SIGNAL) return segRGB(strength > 0 ? strength - 1 : 0);
  if (v == r8::BANDCOL_ARROW) return arrowRGB(d, b, dir);
  return r8::ARROW_PALETTE[(v - 1) % 7];
}

static lv_obj_t* newScreen() {
  lv_obj_t* s = lv_obj_create(nullptr);
  lv_obj_set_style_bg_color(s, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);
  lv_obj_set_style_border_width(s, 0, 0);
  lv_obj_set_style_pad_all(s, 0, 0);
  lv_obj_set_style_radius(s, 0, 0);
  lv_obj_clear_flag(s, LV_OBJ_FLAG_SCROLLABLE);
  return s;
}
static lv_obj_t* label(lv_obj_t* p, const lv_font_t* f, uint32_t col, const char* txt = "") {
  lv_obj_t* l = lv_label_create(p);
  lv_obj_set_style_text_font(l, f, 0);
  lv_obj_set_style_text_color(l, C(col), 0);
  lv_label_set_text(l, txt);
  return l;
}
static lv_obj_t* box(lv_obj_t* p, int x, int y, int w, int h, uint32_t bg, int radius = 0) {
  lv_obj_t* o = lv_obj_create(p);
  lv_obj_remove_style_all(o);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  lv_obj_set_style_bg_color(o, C(bg), 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(o, radius, 0);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
  return o;
}
// Sets a label's text only when it changed (lv_label_set_text always invalidates).
static void setText(lv_obj_t* l, const char* t) {
  if (!l) return;
  const char* o = lv_label_get_text(l);
  if (!o || strcmp(o, t)) lv_label_set_text(l, t);
}
static void setColor(lv_obj_t* l, uint32_t c) {
  if (l && lv_obj_get_style_text_color(l, 0).full != C(c).full) lv_obj_set_style_text_color(l, C(c), 0);
}
static void setBg(lv_obj_t* o, uint32_t c) {
  if (o && lv_obj_get_style_bg_color(o, 0).full != C(c).full) lv_obj_set_style_bg_color(o, C(c), 0);
}
static void show(lv_obj_t* o, bool on) {
  if (!o) return;
  if (on == lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) { if (on) lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN); }
}
static void setFont(lv_obj_t* l, const lv_font_t* f) {
  if (l && lv_obj_get_style_text_font(l, 0) != f) lv_obj_set_style_text_font(l, f, 0);
}

// ------------------------------------------------------------------ text fitting
// Every font the UI may use, largest first (bold subsets generated for this build, then LVGL's Montserrat). Fitting
// walks down this list from a starting font and takes the first one that shows the text on ONE line inside its box.
// The big bold fonts only have the glyphs they need (digits, ".-:" and NESWV for the 64 px one), the 28 / 24 px
// ones have letters and digits, and none has the LV_SYMBOL icons: a font missing any glyph of the text is skipped.
static const lv_font_t* const FONTS[] = {&cyd_b64, &cyd_b48, &cyd_b28, &cyd_b24, &lv_font_montserrat_20, &lv_font_montserrat_16,
                                         &lv_font_montserrat_14};
static const int NFONTS = sizeof FONTS / sizeof FONTS[0];
static const lv_font_t* const F_MIN = &lv_font_montserrat_14;
static int fontIdx(const lv_font_t* f) {
  for (int i = 0; i < NFONTS; i++) if (FONTS[i] == f) return i;
  return NFONTS - 1;
}
static bool hasGlyphs(const char* t, const lv_font_t* f) {
  uint32_t i = 0;
  while (t[i]) {
    uint32_t c = _lv_txt_encoded_next(t, &i);
    if (c == '\n' || c == '\r') continue;
    lv_font_glyph_dsc_t g;
    if (!lv_font_get_glyph_dsc(f, &g, c, 0)) return false;
  }
  return true;
}
static lv_point_t textSize(const char* t, const lv_font_t* f) {
  lv_point_t sz;
  lv_txt_get_size(&sz, t, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
  if (sz.y < f->line_height) sz.y = f->line_height;
  return sz;
}
static int textW(const char* t, const lv_font_t* f) { return textSize(t, f).x; }

// Largest font from..minF that shows t on one line within w x h, or nullptr.
static const lv_font_t* fitOne(const char* t, int w, int h, const lv_font_t* from, const lv_font_t* minF = F_MIN) {
  for (int i = fontIdx(from); i <= fontIdx(minF); i++) {
    if (!hasGlyphs(t, FONTS[i])) continue;
    lv_point_t s = textSize(t, FONTS[i]);
    if (s.x <= w && s.y <= h) return FONTS[i];
  }
  return nullptr;
}
// Two lines split at the space that balances them best (never inside a word); writes the split text to out.
static const lv_font_t* fitTwo(const char* t, int w, int h, const lv_font_t* from, const lv_font_t* minF, char* out, size_t n) {
  const size_t len = strlen(t);
  if (len + 1 > n || len + 1 > 96) return nullptr;
  for (int i = fontIdx(from); i <= fontIdx(minF); i++) {
    const lv_font_t* f = FONTS[i];
    if (!hasGlyphs(t, f) || 2 * f->line_height > h) continue;
    int best = -1, bestW = 1 << 30;
    for (size_t k = 1; k + 1 < len; k++) {
      if (t[k] != ' ') continue;
      char a[96];
      memcpy(a, t, k); a[k] = 0;
      int wa = textW(a, f), wb = textW(t + k + 1, f), m = wa > wb ? wa : wb;
      if (m <= w && m < bestW) { bestW = m; best = (int)k; }
    }
    if (best >= 0) { memcpy(out, t, len + 1); out[best] = '\n'; return f; }
  }
  return nullptr;
}
static uint32_t fitMisses = 0;                 // texts that did not fit even in the smallest font ("!fit" prints the count)
// Sets a label's text in the largest font (from..minF) that fits w x h. Cached per label: the work only happens when
// the text or the box changes. Returns the font used.
static const lv_font_t* fitText(lv_obj_t* l, const char* t, int w, int h, const lv_font_t* from, const lv_font_t* minF = F_MIN,
                                bool wrap2 = false) {
  if (!l) return minF;
  uint32_t key = 2166136261u;
  for (const char* p = t; *p; p++) key = (key ^ (uint8_t)*p) * 16777619u;
  key = (((key ^ (uint32_t)w) * 16777619u ^ (uint32_t)h) * 16777619u ^ (uint32_t)fontIdx(from)) * 16777619u ^ (uint32_t)fontIdx(minF) ^ (wrap2 ? 0x80000000u : 0);
  if ((uint32_t)(uintptr_t)lv_obj_get_user_data(l) == key && key) return lv_obj_get_style_text_font(l, 0);
  lv_obj_set_user_data(l, (void*)(uintptr_t)key);
  char out[96];
  strlcpy(out, t, sizeof out);
  const lv_font_t* f = fitOne(t, w, h, from, minF);
  if (!f && wrap2) f = fitTwo(t, w, h, from, minF, out, sizeof out);
  if (!f) { fitMisses++; Serial.printf("[fit] too big for %dx%d: \"%s\"\n", w, h, t); f = minF; }
  setFont(l, f);
  setText(l, out);
  return f;
}

// An invisible w x h box at (x, y) holding one label, centred in it (or aligned left / right) at any size.
struct Slot { lv_obj_t* box; lv_obj_t* l; int w, h; lv_align_t al; };
static void alignSlot(Slot& s) {
  lv_obj_set_style_text_align(s.l, s.al == LV_ALIGN_LEFT_MID ? LV_TEXT_ALIGN_LEFT : s.al == LV_ALIGN_RIGHT_MID ? LV_TEXT_ALIGN_RIGHT : LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(s.l, s.al, 0, 0);
}
static Slot slot(lv_obj_t* p, int x, int y, int w, int h, uint32_t col, lv_align_t al = LV_ALIGN_CENTER) {
  Slot s;
  s.box = lv_obj_create(p);
  lv_obj_remove_style_all(s.box);
  lv_obj_set_pos(s.box, x, y);
  lv_obj_set_size(s.box, w, h);
  lv_obj_clear_flag(s.box, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
  s.l = label(s.box, F_MIN, col, "");
  s.w = w; s.h = h; s.al = al;
  alignSlot(s);
  return s;
}
static void moveSlot(Slot& s, int x, int y, int w, int h, lv_align_t al) {
  lv_obj_set_pos(s.box, x, y);
  if (s.w != w || s.h != h) { lv_obj_set_size(s.box, w, h); s.w = w; s.h = h; }
  if (s.al != al) { s.al = al; alignSlot(s); }
}
static const lv_font_t* slotText(Slot& s, const char* t, const lv_font_t* from, const lv_font_t* minF = F_MIN, bool wrap2 = false) {
  return fitText(s.l, t, s.w, s.h, from, minF, wrap2);
}

// ------------------------------------------------------------------ taps (press -> release, no swipe)
typedef void (*Action)(intptr_t arg);
struct Tap { Action fn; intptr_t arg; const char* name; };
static lv_point_t pressPt;

static void tapEvent(lv_event_t* e) {
  lv_event_code_t code = lv_event_get_code(e);
  lv_indev_t* in = lv_indev_get_act();
  if (code == LV_EVENT_PRESSED) {
    if (in) lv_indev_get_point(in, &pressPt);
    return;
  }
  if (code != LV_EVENT_CLICKED) return;
  Tap* t = (Tap*)lv_event_get_user_data(e);
  if (!t || !in) return;
  lv_point_t p;
  lv_indev_get_point(in, &p);
  int dx = p.x - pressPt.x, dy = p.y - pressPt.y;
  if (dx * dx + dy * dy > TAP_SLOP * TAP_SLOP) {
    if (cy::touchLog) Serial.printf("[touch] swipe ignored on %s (moved %d,%d)\n", t->name, dx, dy);
    return;
  }
  if (millis() - switchedMs < 300) {
    if (cy::touchLog) Serial.printf("[touch] tap on %s ignored (screen just changed)\n", t->name);
    return;
  }
  if (cy::touchLog) Serial.printf("[touch] TAP %s at (%d,%d)\n", t->name, p.x, p.y);
  t->fn(t->arg);
}
// Tap descriptors live as long as the screen: allocated per screen, freed when it is deleted.
static void freeTap(lv_event_t* e) { delete (Tap*)lv_event_get_user_data(e); }
static void onTap(lv_obj_t* o, const char* name, Action fn, intptr_t arg = 0) {
  Tap* t = new Tap{fn, arg, name};
  lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(o, tapEvent, LV_EVENT_PRESSED, t);
  lv_obj_add_event_cb(o, tapEvent, LV_EVENT_CLICKED, t);
  lv_obj_add_event_cb(o, freeTap, LV_EVENT_DELETE, t);
}

// A big button: dark tile with a coloured outline, title + optional value line, stacked and centred (flex column).
// The title is one line (two for a long one, split at a space) in the largest font that fits; the value is a small
// grey line under it.
struct Tile {
  lv_obj_t *btn = nullptr, *title = nullptr, *value = nullptr;
  int iw = 0, ih = 0;
  const lv_font_t* tf = nullptr;
  bool hasValue = false;
  char t[32] = "", v[40] = "";
};
static const int TILE_GAP = 2;
static void tileLayout(Tile& t) {
  const int vh = t.hasValue ? lv_font_montserrat_14.line_height + TILE_GAP : 0;
  fitText(t.title, t.t, t.iw, t.ih - vh, t.tf, &lv_font_montserrat_14, true);
  if (t.hasValue && t.v[0]) fitText(t.value, t.v, t.iw, 2 * lv_font_montserrat_14.line_height, &lv_font_montserrat_14, F_MIN, true);
  show(t.value, t.hasValue && t.v[0]);
}
static Tile tile(lv_obj_t* p, int x, int y, int w, int h, const char* title, uint32_t accent, const lv_font_t* tf = &lv_font_montserrat_20,
                 bool hasValue = true) {
  Tile t;
  const int pad = 3, border = 3;
  t.iw = w - 2 * (pad + border);
  t.ih = h - 2 * (pad + border);
  t.tf = tf;
  t.hasValue = hasValue;
  strlcpy(t.t, title, sizeof t.t);
  t.btn = lv_btn_create(p);
  lv_obj_set_pos(t.btn, x, y);
  lv_obj_set_size(t.btn, w, h);
  lv_obj_set_style_bg_color(t.btn, C(COL_TILE), 0);
  lv_obj_set_style_bg_opa(t.btn, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(t.btn, C(dim(accent, 45)), LV_STATE_PRESSED);
  lv_obj_set_style_border_color(t.btn, C(dim(accent, 70)), 0);
  lv_obj_set_style_border_width(t.btn, border, 0);
  lv_obj_set_style_radius(t.btn, 12, 0);
  lv_obj_set_style_shadow_width(t.btn, 0, 0);
  lv_obj_set_style_pad_all(t.btn, pad, 0);
  lv_obj_set_style_pad_row(t.btn, TILE_GAP, 0);
  lv_obj_clear_flag(t.btn, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(t.btn, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(t.btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  t.title = label(t.btn, tf, COL_TEXT, "");
  lv_obj_set_style_text_align(t.title, LV_TEXT_ALIGN_CENTER, 0);
  t.value = label(t.btn, &lv_font_montserrat_14, 0xD2D2D2, "");
  lv_obj_set_style_text_align(t.value, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_add_flag(t.value, LV_OBJ_FLAG_HIDDEN);
  tileLayout(t);
  return t;
}
static void tileValue(Tile& t, const char* v) {
  if (!strcmp(t.v, v)) return;
  strlcpy(t.v, v, sizeof t.v);
  tileLayout(t);
}
// Tiles of one group get the same title size (the smallest any of them needs), so a page doesn't mix sizes.
static void uniformTitles(Tile* const* ts, int n) {
  int worst = 0;
  for (int i = 0; i < n; i++) { int k = fontIdx(lv_obj_get_style_text_font(ts[i]->title, 0)); if (k > worst) worst = k; }
  for (int i = 0; i < n; i++) { ts[i]->tf = FONTS[worst]; lv_obj_set_user_data(ts[i]->title, nullptr); tileLayout(*ts[i]); }
}

// Grid cell (col, row) of a cols x rows grid filling the screen below y0.
struct Cell { int x, y, w, h; };
static Cell cell(int col, int row, int cols, int rows, int y0, int span = 1) {
  const int pad = 6, gap = 6;
  int w = (W - 2 * pad - (cols - 1) * gap) / cols;
  int h = (H - y0 - pad - (rows - 1) * gap) / rows;
  return {pad + col * (w + gap), y0 + row * (h + gap), w * span + gap * (span - 1), h};
}

// ------------------------------------------------------------------ shared snapshot
struct Snap {
  r8::Telemetry tel;
  r8::AlertSnapshot alerts;
  r8::DetSettings det;
  uint32_t detSeq;
  bool connected;
};
static Snap snap() {
  Snap s;
  Guard gd;
  s.tel = g.tel; s.alerts = g.alerts; s.det = g.det; s.detSeq = g.detSeq; s.connected = g.connected;
  return s;
}

// ------------------------------------------------------------------ status bar (top, small)
// Status dot and detector state on the left, the phone state on the right: "Phone" (a paired phone is connected),
// "No phone", or "Pairing m:ss" while the display accepts a new phone. Everything stays inside x = 0 .. maxW.
static const int TOPBAR_H = 22;
static const uint32_t COL_PHONE = 0x4FA8FF, COL_PAIR = 0x4FA8FF, COL_NOPHONE = 0x6E6E6E;
struct Status { lv_obj_t* dot; Slot txt; Slot phone; int maxW; };
static Status statusMake(lv_obj_t* scr, int maxW) {
  Status st;
  st.maxW = maxW;
  const int phoneW = 104;
  st.dot = box(scr, 8, TOPBAR_H / 2 - 5, 10, 10, COL_GREY, LV_RADIUS_CIRCLE);
  st.txt = slot(scr, 24, 0, maxW - 24 - phoneW - 12, TOPBAR_H, COL_GREY, LV_ALIGN_LEFT_MID);
  st.phone = slot(scr, maxW - phoneW - 8, 0, phoneW, TOPBAR_H, COL_NOPHONE, LV_ALIGN_RIGHT_MID);   // 8 px from the edge
  return st;
}
static void statusUpdate(Status& st, const View& v) {
  const bool shot = ::gShot;
  uint32_t c = (v.connected || shot) ? 0x3CE65A : (v.linkOn ? 0xFFB000 : 0x5A5A5A);
  setBg(st.dot, c);
  char det[24];
#if DEMO_MODE
  if (shot) snprintf(det, sizeof det, "%s", gModelTxt[0] ? gModelTxt : "R8W");
  else snprintf(det, sizeof det, "DEMO (fake alerts)");
#else
  snprintf(det, sizeof det, "%s%s", gModelTxt[0] ? gModelTxt : "Detector", v.mode == M_NODATA ? ": no data" : "");
#endif
  const char* t = (v.connected || shot) ? det : (v.linkOn ? "Searching" : "Link off");
  const bool pair = pairingActive() && !shot;
  const bool ph = gPhone > 0 || shot;
  char pt[24];
  uint32_t pc;
  if (pair) { int s = pairingSecsLeft(); snprintf(pt, sizeof pt, "Pairing %d:%02d", s / 60, s % 60); pc = COL_PAIR; }
  else if (ph) { strcpy(pt, "Phone"); pc = COL_PHONE; }
  else { strcpy(pt, "No phone"); pc = COL_NOPHONE; }
  char pm[12]; piMarkText(gPv, pm, sizeof pm, cur == K_ALERT);
  if (!pair && pm[0]) {
    strlcat(pt, " ", sizeof pt); strlcat(pt, pm, sizeof pt);
    pc = gPv.link == 2 ? 0xFF3B30 : gPv.down ? 0xFFB000 : 0x8FB6FF;
  }
  setColor(st.phone.l, pc);
  slotText(st.phone, pt, &lv_font_montserrat_16);
  fitText(st.txt.l, t, st.txt.w, st.txt.h, &lv_font_montserrat_16);
  setColor(st.txt.l, COL_GREY);
}

// Menu button (idle screen, top right). The whole idle screen opens the menu too.
static const int MENUBTN_W = 76, MENUBTN_H = 36;
static void goPage(intptr_t);
static lv_obj_t* menuButton(lv_obj_t* scr, uint32_t acc, int w = MENUBTN_W, int h = MENUBTN_H) {
  lv_obj_t* mb = lv_btn_create(scr);
  lv_obj_set_size(mb, w, h);
  lv_obj_set_pos(mb, W - w - 4, 2);
  lv_obj_set_style_bg_color(mb, C(COL_TILE), 0);
  lv_obj_set_style_bg_opa(mb, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(mb, C(dim(acc, 45)), LV_STATE_PRESSED);
  lv_obj_set_style_border_color(mb, C(dim(acc, 70)), 0);
  lv_obj_set_style_border_width(mb, 2, 0);
  lv_obj_set_style_radius(mb, 10, 0);
  lv_obj_set_style_shadow_width(mb, 0, 0);
  lv_obj_set_style_pad_all(mb, 0, 0);
  lv_obj_t* ml = label(mb, h >= 30 ? &lv_font_montserrat_20 : &lv_font_montserrat_14, COL_TEXT, "MENU");
  lv_obj_center(ml);
  return mb;
}

// ------------------------------------------------------------------ main: idle
struct Idle {
  Status st;
  lv_obj_t* boxO = nullptr;
  Slot top, big, unit, mode, sub;
  lv_obj_t* scan[10] = {};
  int nScan = 0;
  uint8_t left = 0, dmode = 0;
} I;

static void goPage(intptr_t p) { page = (Page)p; }

static void buildIdle(lv_obj_t* scr, const r8::DetSettings& d) {
  I = Idle();
  const uint32_t acc = accentRGB(d);
  I.left = d.leftDisplay; I.dmode = d.displayMode;
  onTap(scr, "screen (menu)", goPage, PG_MENU);

  lv_obj_t* mb = menuButton(scr, acc);
  onTap(mb, "menu button", goPage, PG_MENU);
  I.st = statusMake(scr, W - MENUBTN_W - 10);

  // left box, frame in the detector's colour
  const int bx = 8, by = 42, bw = 152, bh = 190;
  I.boxO = box(scr, bx, by, bw, bh, 0x000000, 20);
  lv_obj_set_style_border_color(I.boxO, C(acc), 0);
  lv_obj_set_style_border_width(I.boxO, 4, 0);
  const int ix = bx + 8, iw = bw - 16;                        // inside the frame
  const bool hasTop = d.leftDisplay == r8::LD_SPEED_COMPASS;
  I.top = slot(scr, ix, by + 8, iw, 30, acc);
  I.unit = slot(scr, ix, by + bh - 40, iw, 30, acc);
  if (hasTop) I.big = slot(scr, ix, by + 40, iw, bh - 82, COL_TEXT);
  else I.big = slot(scr, ix, by + 14, iw, bh - 56, COL_TEXT);

  // right of it: sensitivity mode (or the scan bar), status line
  const int ax = bx + bw + 8, aw = W - ax - 6;
  I.mode = slot(scr, ax, 76, aw, 34, acc);
  I.sub = slot(scr, ax, 168, aw, 56, COL_GREY);
  I.nScan = 10;
  const int gap = 3, sw = (aw - (I.nScan - 1) * gap) / I.nScan, sh = 34;
  const int sx = ax + (aw - (I.nScan * sw + (I.nScan - 1) * gap)) / 2;
  for (int i = 0; i < I.nScan; i++) I.scan[i] = box(scr, sx + i * (sw + gap), 114, sw, sh, COL_UNLIT, 3);
}

static void updateIdle(const View& v, const Snap& s) {
  statusUpdate(I.st, v);
  const r8::DetSettings& d = s.det;
  const uint32_t acc = accentRGB(d);
  char big[16] = "---", top[16] = "", unit[16] = "";
  const r8::Telemetry& t = s.tel;
  const bool data = v.connected && v.mode != M_NODATA && v.mode != M_SEARCH;
  switch (I.left) {
    case r8::LD_COMPASS:
      strlcpy(big, data && t.hasHeading ? t.heading.c_str() : "--", sizeof big);
      strcpy(unit, "HEADING");
      break;
    case r8::LD_VOLTAGE:
      if (data && t.hasVoltage) snprintf(big, sizeof big, "%.1f", t.voltage); else strcpy(big, "--");
      strcpy(unit, "VOLTS");
      break;
    case r8::LD_ALTITUDE:
      if (data && t.hasAltitude) snprintf(big, sizeof big, "%d", d.kmh ? (int)lroundf(t.altitude * 0.3048f) : t.altitude);
      strcpy(unit, d.kmh ? "M" : "FT");
      break;
    default:                                   // Speed, Speed + Compass
      if (data && r8::speedAvailable(t.hasSpeed, s.det)) snprintf(big, sizeof big, "%d", r8::displaySpeed(t.speed, s.det));
      strcpy(unit, d.kmh ? "KM/H" : "MPH");
      if (I.left == r8::LD_SPEED_COMPASS) strlcpy(top, data && t.hasHeading ? t.heading.c_str() : "--", sizeof top);
  }
  slotText(I.big, big, &cyd_b64);
  slotText(I.top, top, &cyd_b28);
  slotText(I.unit, unit, &cyd_b28);
  lv_obj_set_style_border_color(I.boxO, C(acc), 0);

  char m[24] = "", sub[48] = "";
  uint32_t mc = acc;
  bool scanOn = false;
  if (!v.linkOn) { strcpy(m, "LINK OFF"); mc = COL_GREY; strcpy(sub, "Radar Link is off (menu)"); }
  else if (!v.connected) { strcpy(m, "SEARCHING"); mc = COL_GREY; strcpy(sub, "looking for the detector"); }
  else if (v.mode == M_NODATA) { strcpy(m, "NO DATA"); mc = COL_GREY; snprintf(sub, sizeof sub, "linked, waiting  ok:%u bad:%u", (unsigned)v.pktOk, (unsigned)v.pktBad); }
  else if (I.dmode == r8::DM_SCAN) { scanOn = true; }
  // Time display: the detector sends no clock over Bluetooth, so the sensitivity is shown instead
  else { strlcpy(m, r8::CITY_NAMES[d.cityMode & 3], sizeof m); }
  uint32_t subC = COL_GREY;
  if (!sub[0] && pairingActive() && !::gShot) {      // pairing mode: say so where it's easy to see
    int ps = pairingSecsLeft();
    snprintf(sub, sizeof sub, "Pairing mode %d:%02d: connect the phone now", ps / 60, ps % 60);
    subC = COL_PAIR;
  }
  setColor(I.sub.l, subC);
  setColor(I.mode.l, mc);
  slotText(I.mode, m, &cyd_b28, &cyd_b24);
  slotText(I.sub, sub, &lv_font_montserrat_16, F_MIN, true);
  // scanning animation: a bright head sweeps back and forth with a fading trail, in the frame colour
  const int N = I.nScan, period = 2 * (N - 1);
  int ph = (int)((millis() / 90) % period), head = ph < N ? ph : period - ph, dir = ph < N ? 1 : -1;
  for (int i = 0; i < N; i++) {
    show(I.scan[i], scanOn);
    if (!scanOn) continue;
    int behind = (head - i) * dir;
    uint32_t c = COL_UNLIT;
    if (behind == 0) c = acc; else if (behind == 1) c = dim(acc, 65); else if (behind == 2) c = dim(acc, 38); else if (behind == 3) c = dim(acc, 20);
    setBg(I.scan[i], c);
  }
}

// ------------------------------------------------------------------ main: alert
// Layout (320x240): status bar | arrow on the left, band / frequency / signal bar to its right | up to 2 more alerts
// as rows | MUTE + LOCK OUT, each at least 70 x 60. The state text ("MUTED", "JAMMING"...) sits right of the band.
static const int ARW = 64, ARH_MAX = 96;                      // direction arrow: a 1 bit image, recolored per band
static uint8_t arrowBits[(ARW / 8) * ARH_MAX];                // 768 bytes
static lv_img_dsc_t arrowDsc;
static const int BTN_Y = 176, BTN_H = 60, ROW_H = 18, MAX_ROWS = 2;
struct AlertUi {
  Status st;
  lv_obj_t* arrow = nullptr;
  Slot band, freq, state, unit, toast;
  lv_obj_t* seg[8] = {};
  Slot rowDir[MAX_ROWS], rowBand[MAX_ROWS], rowFreq[MAX_ROWS];
  lv_obj_t* rowSeg[MAX_ROWS][8] = {};
  lv_obj_t *btnMute = nullptr, *btnLock = nullptr, *lblMute = nullptr, *lblLock = nullptr;
  int colX = 0, colW = 0, ah = 90;
  bool wide = false;                    // no arrow: the column uses the full width
  int layRows = -1, layCam = -1, lockShown = -1;
  char lastArrow = 0; uint32_t lastArrowCol = 1; int lastArrowH = 0;
  char muteCmd[24] = "", lockCmd[32] = "";
  uint32_t toastMs = 0;
} A;

static void rasterArrow(char dir, int h) {
  memset(arrowBits, 0, sizeof arrowBits);
  const int w = ARW, cx = w / 2, stride = ARW / 8;
  auto put = [&](int x, int y) { if (x >= 0 && x < w && y >= 0 && y < h) arrowBits[y * stride + (x >> 3)] |= (uint8_t)(0x80 >> (x & 7)); };
  if (dir == 'S') {                                          // side: double-headed horizontal arrow
    const int cy = h / 2, hw = w * 30 / 100, hh = h * 26 / 100, sh = h * 8 / 100;
    for (int x = 0; x < w; x++) {
      int half;
      if (x < hw) half = hh * x / hw;                        // left head: point at x = 0
      else if (x >= w - hw) half = hh * (w - 1 - x) / hw;    // right head
      else half = sh;
      if (x >= hw - 2 && x < w - hw + 2 && half < sh) half = sh;
      for (int y = cy - half; y <= cy + half; y++) put(x, y);
    }
    return;
  }
  const int head = h * 42 / 100, hw = w * 46 / 100, sw = w * 24 / 100;
  for (int y = 0; y < h; y++) {
    const int yy = dir == 'R' ? h - 1 - y : y;               // rear: the same shape upside down
    int half = yy < head ? hw * (yy + 1) / head : sw / 2;
    for (int x = cx - half; x < cx + half; x++) put(x, y);
  }
}
static void drawArrow(char dir, uint32_t col, int h) {
  if (!A.arrow || (dir == A.lastArrow && col == A.lastArrowCol && h == A.lastArrowH)) return;
  if (dir != A.lastArrow || h != A.lastArrowH) {
    if (dir == 'F' || dir == 'R' || dir == 'S') {
      rasterArrow(dir, h);
      arrowDsc.header.cf = LV_IMG_CF_ALPHA_1BIT;
      arrowDsc.header.w = ARW; arrowDsc.header.h = h; arrowDsc.header.always_zero = 0;
      arrowDsc.data_size = (ARW / 8) * h;
      arrowDsc.data = arrowBits;
      lv_img_set_src(A.arrow, &arrowDsc);
    }
  }
  A.lastArrow = dir; A.lastArrowCol = col; A.lastArrowH = h;
  lv_obj_set_style_img_recolor(A.arrow, C(col), 0);
  lv_obj_set_style_img_recolor_opa(A.arrow, LV_OPA_COVER, 0);
  lv_obj_invalidate(A.arrow);
}

static void toast(const char* t) {
  if (!A.toast.box) return;
  slotText(A.toast, t, &lv_font_montserrat_16, F_MIN, true);
  show(A.toast.box, true);
  A.toastMs = millis();
}
// MUTE / UNMUTE flips the button straight away; the detector confirms a moment later. If it hasn't within 8 s (a
// laser burst can pause longer than 3 s), the button goes back to what the detector reports.
static uint32_t gUnlockMs = 0;      // UNLOCK tapped at: forget the remembered lock-out for this frequency
static uint32_t gDisarmMs = 0;      // DISARM tapped at (jammers): treat as disarmed for 3 s while the detector catches up
static int gMutePend = -1;          // -1 none, 1 = mute requested, 0 = unmute requested
static uint32_t gMutePendMs = 0;
static void sendCmd(intptr_t which) {
  const char* c = which == 0 ? A.muteCmd : A.lockCmd;
  if (!c[0]) return;
  queueDetectorCommand(c);
  if (!strncmp(c, "BTreqMMEM:0", 11)) gUnlockMs = millis();
  if (!strcmp(c, "BTreqMUTE:4")) { gDisarmMs = millis(); if (A.lblMute) lv_label_set_text(A.lblMute, "MUTE"); strcpy(A.muteCmd, "BTreqMUTE:1"); }
  else if (which == 0) {
    gMutePend = !strcmp(c, "BTreqMUTE:1") ? 1 : 0;
    gMutePendMs = millis();
    muteUser(gMutePend == 1);                // a manual mute survives Quiet Ride (core/mute_service.h)
    strcpy(A.muteCmd, gMutePend ? "BTreqMUTE:0" : "BTreqMUTE:1");
    if (A.lblMute) lv_label_set_text(A.lblMute, gMutePend ? "UNMUTE" : "MUTE");
  }
}

// Tap anywhere on the alert screen (outside the buttons) = MUTE. It only ever mutes: UNMUTE and LOCK OUT / UNLOCK
// stay on their own buttons, so a stray tap can't unmute or lock something out. Buttons are clickable and take
// their own taps; everything else on the screen is not clickable, so the tap falls to the screen. Swipes are
// ignored like everywhere else (tapEvent).
static void tapMute(intptr_t) {
  if (!strcmp(A.muteCmd, "BTreqMUTE:4") || !strcmp(A.muteCmd, "BTreqMUTE:1")) sendCmd(0);   // jamming: disarm; else mute
  else toast("already muted (UNMUTE button to unmute)");
}

static lv_obj_t* bigButton(lv_obj_t* scr, int x, int w, lv_obj_t** lbl, const char* name, intptr_t which) {
  lv_obj_t* b = lv_btn_create(scr);
  lv_obj_set_pos(b, x, BTN_Y);
  lv_obj_set_size(b, w, BTN_H);
  lv_obj_set_style_radius(b, 14, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_border_width(b, 3, 0);
  lv_obj_set_style_pad_all(b, 0, 0);
  lv_obj_set_style_bg_color(b, C(0x262626), 0);
  lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(b, C(0x3A3A3A), 0);
  *lbl = label(b, &cyd_b28, COL_TEXT, "");
  lv_obj_center(*lbl);
  onTap(b, name, sendCmd, which);
  return b;
}

static void placeBar(int x, int w) {
  const int gap = 4, sw = (w - 7 * gap) / 8, extra = w - (8 * sw + 7 * gap);
  for (int i = 0; i < 8; i++) {
    lv_obj_set_x(A.seg[i], x + i * (sw + gap) + extra * i / 7);
    lv_obj_set_width(A.seg[i], sw);
  }
}
// Vertical layout for n extra rows (0 = single alert, or a camera). With no rows the frequency gets the 64 px digits
// and the room below; with rows the 48 px digits and two rows under the signal bar.
static void layoutAlert(int n, bool cam) {
  const int key = n + (cam ? 10 : 0);
  if (A.layRows == key) return;
  A.layRows = key;
  const int x = A.wide ? 6 : A.colX, w = A.wide ? W - 12 : A.colW;
  int bandY, freqY, freqH, barY, barH, arrowY, rowY;
  if (n == 0) { bandY = 24; freqY = 56; freqH = 66; barY = 130; barH = 22; arrowY = 28; A.ah = 96; rowY = 160; }
  else        { bandY = 22; freqY = 52; freqH = 50; barY = 108; barH = 14; arrowY = 28; A.ah = 76; rowY = 128; }
  if (cam) { barY = 130; }
  moveSlot(A.band, x, bandY, A.wide ? w : w - 104, 30, A.wide ? LV_ALIGN_CENTER : LV_ALIGN_LEFT_MID);
  moveSlot(A.freq, x, freqY, w, freqH, LV_ALIGN_CENTER);
  if (cam) moveSlot(A.state, 6, 136, W - 12, 30, LV_ALIGN_CENTER);
  else moveSlot(A.state, x + w - 100, bandY - 2, 100, 34, LV_ALIGN_RIGHT_MID);
  for (int i = 0; i < 8; i++) { lv_obj_set_y(A.seg[i], barY); lv_obj_set_height(A.seg[i], barH); }
  if (A.arrow) lv_obj_set_pos(A.arrow, 6, arrowY);
  for (int r = 0; r < MAX_ROWS; r++) {
    const int ry = rowY + r * ROW_H + r * 2;
    lv_obj_set_y(A.rowDir[r].box, ry); lv_obj_set_y(A.rowBand[r].box, ry); lv_obj_set_y(A.rowFreq[r].box, ry);
    for (int i = 0; i < 8; i++) lv_obj_set_y(A.rowSeg[r][i], ry + 3);
  }
  A.lastArrowH = 0;                                    // arrow height changed: draw it again
}

static void buildAlert(lv_obj_t* scr, const r8::DetSettings& d) {
  A = AlertUi();
  onTap(scr, "screen (mute)", tapMute);
  int statusW = W;
#if DEMO_MODE
  if (!::gShot) {                                      // demo alerts never end: keep the menu reachable
    lv_obj_t* mb = menuButton(scr, accentRGB(d), 56, 20);
    lv_obj_set_pos(mb, W - 58, 1);
    onTap(mb, "menu button", goPage, PG_MENU);
    statusW = W - 62;
  }
#endif
  A.st = statusMake(scr, statusW);
  A.colX = 6 + ARW + 8; A.colW = W - A.colX - 6;
  A.band = slot(scr, A.colX, 0, A.colW - 104, 30, COL_TEXT, LV_ALIGN_LEFT_MID);
  A.freq = slot(scr, A.colX, 0, A.colW, 60, 0xFFB000);
  A.state = slot(scr, A.colX + A.colW - 100, 0, 100, 34, 0xFFB000, LV_ALIGN_RIGHT_MID);
  A.unit = slot(scr, 0, 0, 40, 30, 0xFFB000, LV_ALIGN_BOTTOM_LEFT);   // "ft" after a camera distance, placed in update
  A.arrow = lv_img_create(scr);
  lv_obj_clear_flag(A.arrow, LV_OBJ_FLAG_CLICKABLE);
  for (int i = 0; i < 8; i++) A.seg[i] = box(scr, 0, 0, 10, 14, COL_UNLIT, 3);
  placeBar(A.colX, A.colW);
  // up to 2 more alerts as small rows (full width): direction, band, frequency, mini bar
  const int rx = 8, msw = 8, mgap = 2, miniW = 8 * (msw + mgap) - mgap, mx = W - 8 - miniW;
  for (int r = 0; r < MAX_ROWS; r++) {
    A.rowDir[r] = slot(scr, rx, 0, 30, ROW_H, COL_TEXT);
    A.rowBand[r] = slot(scr, rx + 34, 0, 96, ROW_H, COL_TEXT, LV_ALIGN_LEFT_MID);
    A.rowFreq[r] = slot(scr, rx + 134, 0, mx - 8 - (rx + 134), ROW_H, COL_TEXT, LV_ALIGN_LEFT_MID);
    for (int i = 0; i < 8; i++) A.rowSeg[r][i] = box(scr, mx + i * (msw + mgap), 0, msw, ROW_H - 6, COL_UNLIT, 2);
  }
  A.toast = slot(scr, 6, 128, W - 12, 40, 0xFFB000);   // brief feedback after a tap, over the rows
  lv_obj_set_style_bg_color(A.toast.box, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(A.toast.box, LV_OPA_COVER, 0);
  show(A.toast.box, false);
  const int bw = (W - 20) / 2;
  A.btnMute = bigButton(scr, 8, bw, &A.lblMute, "MUTE", 0);
  A.btnLock = bigButton(scr, 12 + bw, bw, &A.lblLock, "LOCK OUT", 1);
  layoutAlert(0, false);
}

static void setBtn(lv_obj_t* b, lv_obj_t* l, const char* txt, uint32_t border, bool active) {
  lv_obj_update_layout(b);                             // a new screen's sizes are only valid after a layout pass
  fitText(l, txt, lv_obj_get_width(b) - 12, BTN_H - 12, &cyd_b28, &cyd_b24);
  lv_obj_center(l);
  if (lv_obj_get_style_border_color(b, 0).full != C(border).full) lv_obj_set_style_border_color(b, C(border), 0);
  uint32_t bg = active ? dim(border, 55) : 0x262626;
  if (lv_obj_get_style_bg_color(b, 0).full != C(bg).full) lv_obj_set_style_bg_color(b, C(bg), 0);
}

// MUTE takes the whole row when there is no LOCK OUT (the button only appears when the detector can lock this out).
static void layoutButtons(bool lock) {
  if (A.lockShown == (int)lock) return;
  A.lockShown = lock;
  const int bw = (W - 20) / 2;
  show(A.btnLock, lock);
  lv_obj_set_width(A.btnMute, lock ? bw : W - 16);
  lv_obj_update_layout(A.btnMute);
  lv_obj_set_user_data(A.lblMute, nullptr);            // width changed: fit the label again
  lv_obj_center(A.lblMute);
}

// No direction arrow (camera, or a laser hit the detector sends with direction 0): band and frequency use the
// full width.
static void arrowColumn(bool arrow) {
  const bool wide = !arrow;
  if (wide == A.wide) return;
  A.wide = wide;
  A.layRows = -1;                                      // layoutAlert() places everything again
  placeBar(wide ? 6 : A.colX, wide ? W - 12 : A.colW);
  show(A.arrow, arrow);
}

static void showRows(int n) {
  for (int r = 0; r < MAX_ROWS; r++) {
    const bool on = r < n;
    show(A.rowDir[r].box, on); show(A.rowBand[r].box, on); show(A.rowFreq[r].box, on);
    for (int i = 0; i < 8; i++) show(A.rowSeg[r][i], on);
  }
}

static const char* muteName(int m) {
  switch (m) {
    case 2: return "MUTED"; case 3: return "MUTE MEMORY"; case 4: return "AUTO MUTE MEMORY";
    case 5: return "BLOCKED"; case 6: return "QUIET RIDE"; default: return "";
  }
}
static const char* dirSym(char d) { return d == 'F' ? LV_SYMBOL_UP : d == 'R' ? LV_SYMBOL_DOWN : d == 'S' ? LV_SYMBOL_LEFT LV_SYMBOL_RIGHT : " "; }

static void updateAlert(const View& v, const Snap& s) {
  statusUpdate(A.st, v);
  const r8::DetSettings& d = s.det;
  const uint32_t acc = accentRGB(d);
  if (A.toastMs && millis() - A.toastMs > 3500) { show(A.toast.box, false); A.toastMs = 0; }
  if (v.mode == M_CAM) {
    arrowColumn(false);
    layoutAlert(0, true);
    const char* k = v.camKind == "SPEEDCAM" ? "SPEED CAM" : v.camKind == "REDLIGHT" ? "RED LIGHT" : "CAMERA";
    setColor(A.band.l, arrowRGB(d, r8::BG_GATSO, 'F'));
    slotText(A.band, k, &cyd_b28);
    char b[16] = "";
    if (v.camDist >= 0) snprintf(b, sizeof b, "%d", v.camDist);
    // distance centred with "ft" on its baseline right after it: fit the number leaving room for the unit
    const int ftW = textW("ft", &cyd_b28) + 6;
    const lv_font_t* nf = fitText(A.freq.l, b, A.freq.w - 2 * ftW, A.freq.h, &cyd_b64);
    setColor(A.freq.l, COL_TEXT);
    slotText(A.unit, v.camDist >= 0 ? "ft" : "", &cyd_b28);
    lv_obj_update_layout(lv_obj_get_screen(A.freq.l));
    lv_obj_align_to(A.unit.box, A.freq.l, LV_ALIGN_OUT_RIGHT_BOTTOM, 4, cyd_b28.base_line - nf->base_line);
    show(A.unit.box, v.camDist >= 0);
    char lim[24] = "";
    if (v.camLimit > 0) snprintf(lim, sizeof lim, "LIMIT %d", v.camLimit);
    setColor(A.state.l, COL_TEXT);
    slotText(A.state, lim, &cyd_b28, F_MIN);
    drawArrow(0, 0, A.ah);
    for (int i = 0; i < 8; i++) show(A.seg[i], false);
    showRows(0);
    strcpy(A.muteCmd, "BTreqMUTE:1"); A.lockCmd[0] = 0;
    layoutButtons(false);
    setBtn(A.btnMute, A.lblMute, "MUTE", acc, false);
    return;
  }
  show(A.unit.box, false);
  const int p = r8::primaryAlert(s.alerts);
  if (p < 0) return;
  const r8::Alert& a = s.alerts.alerts[p];
  const r8::BandGrp bg = r8::bandGroup(a.band);
  const bool muted = a.muteVal >= 2 && a.muteVal <= 6;
  // In (auto) mute memory: grey. The detector's first packet for a returning signal still says "not muted", and the
  // lock-out follows ~0.3 s later, so frequencies seen locked out are remembered and shown grey from the first packet.
  // If the detector still says "not locked" 1.2 s later (unlocked in the app, on the detector, or UNLOCK here), forget it.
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
  const uint32_t LOCK_GREY = 0x6E6E6E;
  const uint32_t arrowC = lockedOut ? LOCK_GREY : muted ? dim(arrowRGB(d, bg, a.dir), 45) : arrowRGB(d, bg, a.dir);
  const uint32_t bandC = lockedOut ? LOCK_GREY : muted ? dim(bandRGB(d, bg, a.dir, a.strength), 55) : bandRGB(d, bg, a.dir, a.strength);
  arrowColumn(a.dir == 'F' || a.dir == 'R' || a.dir == 'S');
  // rows: the OTHER alerts only (up to MAX_ROWS). The main alert is shown big above and never repeated below, so one
  // Ka ahead never looks like two.
  const int n = (int)s.alerts.alerts.size();
  int others[MAX_ROWS]; int nr = 0;
  for (int k = 0; k < n && nr < MAX_ROWS; k++) if (k != p) others[nr++] = k;
  layoutAlert(nr, false);
  drawArrow(a.dir, arrowC, A.ah);
  std::string bn = r8::prettyBand(a.band);
  if (bg == r8::BG_GATSO) bn = "GATSO " + a.band;
  setColor(A.band.l, bandC);
  slotText(A.band, bn.c_str(), &cyd_b28, &cyd_b24);
  // Laser with jammers connected (the detector adds a receive-mode field): show what the jammers are doing.
  const bool jam = bg == r8::BG_LASER && a.hasRcv;
  bool jamming = jam && a.alertId == 2;
  if (jamming && gDisarmMs && millis() - gDisarmMs < 3000) jamming = false;     // DISARM tapped: show it at once
  char st[40];
  if (jam) {
    if (jamming) strcpy(st, "JAMMING");
    else if (a.rcv > 0) snprintf(st, sizeof st, "RECEIVE ONLY %ds", a.rcv);
    else if (a.rcv == -1) strcpy(st, "RECEIVE ONLY");
    else strcpy(st, "DISARMED");
    if (muted) strlcat(st, " - MUTED", sizeof st);
  } else strlcpy(st, muteName(a.muteVal), sizeof st);
  setColor(A.state.l, jamming ? 0xFF3B30 : lockedOut ? 0x9A9A9A : 0xFFB000);
  slotText(A.state, st, &lv_font_montserrat_16, F_MIN, true);
  char f[24] = "";
  if (a.hasFreq) snprintf(f, sizeof f, "%.3f", a.freqGhz);
  static const char* const guns[20] = {"Generic laser", "LTI 20/20", "Stalker", "RIEGL", "Laser Ally", "Kustom", "Atlanta",
      "Laveg", "SL700", "SCS-102", "TraffiPat", "Truspeed S", "Stealth", "TruCam", "XLR", "DragonEye",
      "DragonEye", "PoliScan", "Traffistar S350", "Vitronic PoliScan"};
  // Laser: field 5 is a gun ID (names as listed in AegisX86/UnidenR8wlink PROTOCOL.md), shown
  // when the detector's Laser Gun ID setting is on. The R8W's laser test sends ID 1.
  if (bg == r8::BG_LASER && d.laserGunId && a.laserId >= 0 && a.laserId < 20) strlcpy(f, guns[a.laserId], sizeof f);
  setColor(A.freq.l, lockedOut ? LOCK_GREY : muted ? 0x8C6A00 : 0xFFB000);
  slotText(A.freq, f, &cyd_b64);                         // digits use the 64 / 48 px fonts; gun names fall to 28 / 24 / 20 / 16
  for (int i = 0; i < 8; i++) {
    show(A.seg[i], true);
    setBg(A.seg[i], i >= a.strength ? COL_UNLIT : lockedOut ? 0x555555 : muted ? dim(segRGB(i), 45) : segRGB(i));
  }
  showRows(nr);
  for (int r = 0; r < nr; r++) {
    const r8::Alert& x = s.alerts.alerts[others[r]];
    char t[16];
    if (x.hasFreq) snprintf(t, sizeof t, "%.3f", x.freqGhz); else t[0] = 0;
    const bool xl = x.muteVal == 3 || x.muteVal == 4;               // locked out: grey row
    const uint32_t rc = xl ? LOCK_GREY : 0xC8C8C8;
    setColor(A.rowDir[r].l, rc);
    setColor(A.rowBand[r].l, rc);
    setColor(A.rowFreq[r].l, rc);
    slotText(A.rowDir[r], dirSym(x.dir), &lv_font_montserrat_16);
    slotText(A.rowBand[r], r8::prettyBand(x.band).c_str(), &lv_font_montserrat_16);
    slotText(A.rowFreq[r], t, &lv_font_montserrat_16);
    for (int i = 0; i < 8; i++) setBg(A.rowSeg[r][i], i >= x.strength ? COL_UNLIT : xl ? 0x555555 : segRGB(i));
  }
  // MUTE / UNMUTE and LOCK OUT / UNLOCK
  bool isMuted = muteObserve(a, jamming);   // a manual mute survives Quiet Ride (core/mute_service.h)
  if (gMutePend >= 0) {
    if ((gMutePend == 1) == isMuted || millis() - gMutePendMs > 8000) gMutePend = -1;   // confirmed, or gave up
    else isMuted = gMutePend == 1;
  }
  strcpy(A.muteCmd, isMuted ? "BTreqMUTE:0" : "BTreqMUTE:1");
  // LOCK OUT only where the detector can actually do it (X/K; Ka and MRCD only with Mute Memory = X,K,Ka; never
  // laser or Gatso; needs GPS). UNLOCK whenever the alert is already in mute memory.
  const bool locked = a.muteVal == 3 || a.muteVal == 4;
  const bool lockable = locked || r8::canLockOut(d, a.band);
  std::string code = lockable ? r8::lockoutCode(a.band, a.freqStr) : std::string();
  if (!code.empty()) snprintf(A.lockCmd, sizeof A.lockCmd, "BTreqMMEM:%d,%s", locked ? 0 : 1, code.c_str());
  else A.lockCmd[0] = 0;
  if (jam) {
    // Jammers: DISARM while they're jamming (the whole screen disarms too), then MUTE for every later press.
    if (jamming) strcpy(A.muteCmd, "BTreqMUTE:4");
    A.lockCmd[0] = 0;                              // no RE-ARM on the display: re-arm on the detector or in the app
    layoutButtons(false);
    if (jamming) setBtn(A.btnMute, A.lblMute, "DISARM", 0xFF3B30, false);
    else setBtn(A.btnMute, A.lblMute, isMuted ? "UNMUTE" : "MUTE", acc, isMuted);
    return;
  }
  layoutButtons(!code.empty());
  setBtn(A.btnMute, A.lblMute, isMuted ? "UNMUTE" : "MUTE", acc, isMuted);
  setBtn(A.btnLock, A.lblLock, locked ? "UNLOCK" : "LOCK OUT", acc, false);   // same style both ways
}

// ------------------------------------------------------------------ menu
static Tile mBright, mLayout, mColors, mLink, mPair, mForget, mDet, mDiag;
static void savePrefs() {
  prefs.putUChar("colsrc", (uint8_t)gColSrc);
  prefs.putUChar("frame", (uint8_t)gFrameCol);
}
static void toggleLink(intptr_t) { setLinkEnabled(!gLinkEnabled); }
// "Pair phone": pairing mode for 2 minutes, then back to the main screen, where the status bar counts down.
static void startPairing(intptr_t) { pairingOpen(PAIR_MENU_MS, "menu"); page = PG_MAIN; }
static void cycleBright(intptr_t) {                  // 5% .. 100%, then Auto
  if (gBrightAuto) { gBrightAuto = false; gBright = 0; }
  else if (gBright == BR_N - 1) gBrightAuto = true;
  else gBright++;
  gBrightPct = BR_PCT[gBright];
  prefs.putBool("bauto", gBrightAuto);
  prefs.putUChar("bright", (uint8_t)gBright);
  prefs.putUChar("bpct", (uint8_t)gBrightPct);
  applyBrightness();
}
static void applyLayout() {
  gHud = gLayout >= LY_HUD;
  gOrient = (gLayout == LY_FLIP || gLayout == LY_HUDFLIP) ? 1 : 0;
  prefs.putUChar("layout", (uint8_t)gLayout);
  cy::setRotation(page == PG_MAIN ? layoutRotation() : menuRotation());   // the menu is never mirrored; Flip turns it over
}
static void cycleLayout(intptr_t) { gLayout = (gLayout + 1) % LY_N; applyLayout(); dlog("[ui] layout: %s", LY_NAME[gLayout]); }
static void setLayout(int ly) { gLayout = ly; applyLayout(); rebuild = true; }
static bool gCalibReq = false;
static void calibTap(intptr_t) { gCalibReq = true; }

static void backTile(lv_obj_t* scr, Cell c, const char* t, uint32_t acc, Page to) {
  Tile bk = tile(scr, c.x, c.y, c.w, c.h, t, acc, &cyd_b28, false);
  lv_obj_set_style_border_color(bk.btn, C(acc), 0);
  onTap(bk.btn, t, goPage, to);
}

static void buildMenu(lv_obj_t* scr, const r8::DetSettings& d) {
  const uint32_t acc = accentRGB(d);
  auto at = [&](int i) { return cell(i % 3, i / 3, 3, 4, 6); };
  Cell c;
  c = at(0); mBright = tile(scr, c.x, c.y, c.w, c.h, "Brightness", acc); onTap(mBright.btn, "Brightness", cycleBright);
  c = at(1); mLayout = tile(scr, c.x, c.y, c.w, c.h, "Layout", acc); onTap(mLayout.btn, "Layout", cycleLayout);
  c = at(2); mColors = tile(scr, c.x, c.y, c.w, c.h, "Colors", acc); onTap(mColors.btn, "Colors", goPage, PG_COLORS);
  c = at(3); mLink = tile(scr, c.x, c.y, c.w, c.h, "Radar Link", acc); onTap(mLink.btn, "Radar Link", toggleLink);
  c = at(4); mPair = tile(scr, c.x, c.y, c.w, c.h, "Pair phone", acc); onTap(mPair.btn, "Pair phone", startPairing);
  c = at(5); mForget = tile(scr, c.x, c.y, c.w, c.h, "Forget phones", acc); onTap(mForget.btn, "Forget phones", goPage, PG_FORGET);
  c = at(6); mDet = tile(scr, c.x, c.y, c.w, c.h, "Detector", acc); onTap(mDet.btn, "Detector", goPage, PG_FINDDET);
  c = at(7); mDiag = tile(scr, c.x, c.y, c.w, c.h, "Diagnostics", acc); onTap(mDiag.btn, "Diagnostics", goPage, PG_DIAG);
  Tile* const ts[] = {&mBright, &mLayout, &mColors, &mLink, &mPair, &mForget, &mDet, &mDiag};
  uniformTitles(ts, 8);
  backTile(scr, at(8), "Display setup", acc, PG_PANEL);
  backTile(scr, at(9), "EXIT", acc, PG_MAIN);
}
static void panelPick(intptr_t i) {
  if(i==0) panelColors.invert=!panelColors.invert;
  else if(i==1) panelColors.rgb=!panelColors.rgb;
  else if(i==2) panelColors.defaults();
  else return;
  panelColors.save(prefs);
  cy::setPanelColors(panelColors.invert,panelColors.rgb);
  rebuild=true;
}
static void buildPanel(lv_obj_t* scr, const r8::DetSettings& d) {
  const uint32_t acc=accentRGB(d);
  Tile inv=tile(scr, 4, 8, 154, 64, "Inversion", acc);
  tileValue(inv,panelColors.invert?"ON":"OFF"); onTap(inv.btn,"Inversion",panelPick,0);
  Tile order=tile(scr, 162, 8, 154, 64, "Color order", acc);
  tileValue(order,panelColors.rgb?"RGB":"BGR"); onTap(order.btn,"Color order",panelPick,1);
  const uint32_t colors[]={0xFF0000,0x00FF00,0x0000FF,0xFFFFFF,0x000000};
  const char* names[]={"RED","GREEN","BLUE","WHITE","BLACK"};
  for(int i=0;i<5;i++) {
    lv_obj_t* sw=lv_obj_create(scr);
    lv_obj_set_pos(sw,5+i*62,84); lv_obj_set_size(sw,60,50);
    lv_obj_set_style_bg_color(sw,C(colors[i]),0); lv_obj_set_style_bg_opa(sw,LV_OPA_COVER,0);
    lv_obj_set_style_border_color(sw,C(0xFFFFFF),0);
    lv_obj_clear_flag(sw,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t* n=label(scr,&lv_font_montserrat_14,0xFFFFFF,names[i]);
    lv_obj_align_to(n,sw,LV_ALIGN_OUT_BOTTOM_MID,0,5);
  }
  Tile reset=tile(scr,4,178,154,56,"Restore defaults",acc);
  onTap(reset.btn,"Restore defaults",panelPick,2);
  backTile(scr,{162,178,154,56},"BACK",acc,PG_MENU);
}
static void updateMenu(const View& v) {
  char b[32];
  snprintf(b, sizeof b, "%d%%", gBrightPct);
  tileValue(mBright, b);
  tileValue(mLayout, LY_NAME[gLayout % LY_N]);
  tileValue(mColors, gColSrc ? "Display only" : "Match detector");
  tileValue(mLink, !gLinkEnabled ? "OFF" : (v.connected ? "ON, linked" : "ON, searching"));
  if (pairingActive()) { int s = pairingSecsLeft(); snprintf(b, sizeof b, "ON %d:%02d", s / 60, s % 60); }
  else strcpy(b, "2 minutes");
  tileValue(mPair, b);
  if (gPhoneBonds >= 0) snprintf(b, sizeof b, "%d paired", (int)gPhoneBonds); else strcpy(b, "");
  tileValue(mForget, b);
  tileValue(mDet, v.connected && gModelTxt[0] ? gModelTxt : "Find new");
  if (v.connected && v.hasVolt) snprintf(b, sizeof b, "%.1fV", v.volt); else strcpy(b, "log, counters");
  tileValue(mDiag, b);
}

// ------------------------------------------------------------------ detector picker (no restart)
// Lists every Uniden / Radenso the display can see. Tap one to switch to it. A detector paired with the display before
// links straight away; a new one must be in BT pairing mode. The list and status update live. Up to 6 tiles: one fills
// the area, two sit side by side, three or four make 2 x 2, five or six make 3 x 2.
static const int PT_MAX = 6;
static Tile pT[PT_MAX]; static char pAddr[PT_MAX][18]; static char pName[PT_MAX][20]; static uint8_t pType[PT_MAX];
static lv_obj_t* pStatus = nullptr;
static int pLayN = -1;                     // tile count the picker is laid out for
static uint32_t pOpenMs = 0;
static const char* pNote = nullptr;        // a one-off line for the status (e.g. "already connected")
static const int PK_TOP = 44, PK_BACK_H = 48;
static void pickSlot(intptr_t k) {
#if DEMO_MODE
  pNote = "demo build: no detector"; (void)k;
#else
  if (k < 0 || k >= PT_MAX || !pAddr[k][0]) return;
  { bool linked; { Guard gd; linked = g.connected; }
    if (linked && !strcasecmp(pAddr[k], gSavedAddr.c_str())) { pNote = "Already connected."; return; } }
  { Guard gd;
    // default: the tile's own detector (the linked one isn't in the scan list, it doesn't advertise)
    strlcpy(gPickAddr, pAddr[k], sizeof gPickAddr); strlcpy(gPickName, pName[k], sizeof gPickName); gPickType = pType[k];
    for (int i = 0; i < gPickN; i++) if (!strcasecmp(gPick[i].addr, pAddr[k])) {
      strlcpy(gPickAddr, gPick[i].addr, sizeof gPickAddr); strlcpy(gPickName, gPick[i].name, sizeof gPickName);
      gPickType = gPick[i].type; } }
  if (!gPickAddr[0]) return;
  if (!strchr(gPickName, '@')) { std::string rn = detNameFor(gPickAddr); if (!rn.empty()) { Guard gd; strlcpy(gPickName, rn.c_str(), sizeof gPickName); } }
  if (!pickRequest()) return;                                      // cancels a connect or link setup to another detector
  dlog("[ui] picked detector %s", gPickName);
#endif
}
static void buildFindDet(lv_obj_t* scr, const r8::DetSettings& d) {
  const uint32_t acc = accentRGB(d);
  pStatus = label(scr, &lv_font_montserrat_14, COL_TEXT, "Looking for detectors...");
  lv_label_set_long_mode(pStatus, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(pStatus, W - 12);
  lv_obj_set_pos(pStatus, 6, 4);
  for (int k = 0; k < PT_MAX; k++) {
    pT[k] = tile(scr, 6, PK_TOP, 100, 60, "", acc, &cyd_b24, true);
    onTap(pT[k].btn, "Pick detector", pickSlot, k);
    pAddr[k][0] = 0;
    lv_obj_add_flag(pT[k].btn, LV_OBJ_FLAG_HIDDEN);
  }
  backTile(scr, {6, H - PK_BACK_H - 6, W - 12, PK_BACK_H}, "BACK", acc, PG_MENU);
  if (cur != K_FINDDET) pOpenMs = millis();      // a color rebuild of the open page keeps the tile order
  pLayN = -1; pNote = nullptr;
#if !DEMO_MODE
  if (gPickState == 2 || gPickState == 3) gPickState = 0;
#endif
}
static void pickLayout(int m) {
  if (m == pLayN) return;
  pLayN = m;
  const int gap = 6, x = 6, w = W - 12, top = PK_TOP, hAll = H - PK_BACK_H - 6 - gap - top;
  for (int k = 0; k < PT_MAX; k++) {
    int cols = m <= 2 ? m : m <= 4 ? 2 : 3, rows = m <= 2 ? 1 : 2;
    if (cols < 1) cols = 1;
    const int tw = (w - (cols - 1) * gap) / cols, th = (hAll - (rows - 1) * gap) / rows;
    lv_obj_set_pos(pT[k].btn, x + (k % cols) * (tw + gap), top + (k / cols) * (th + gap));
    lv_obj_set_size(pT[k].btn, tw, th);
    pT[k].iw = tw - 2 * (3 + 3); pT[k].ih = th - 2 * (3 + 3);
    pT[k].tf = m <= 2 ? &cyd_b28 : &cyd_b24;
    tileLayout(pT[k]);
  }
}
static void updateFindDet() {
#if !DEMO_MODE
  PickDet l[7]; int n; bool linked;
  { Guard gd; n = gPickN; memcpy(l, gPick, sizeof gPick); linked = g.connected; }
  // Stable order: the current detector first, then the others. A tile never moves or disappears while the page is open;
  // a detector that goes quiet shows "not seen lately" instead.
  static char ord[PT_MAX][18]; static char ordName[PT_MAX][20]; static int no = 0; static uint32_t ordFor = 0;
  if (ordFor != pOpenMs) { ordFor = pOpenMs; no = 0;
    if (!gSavedAddr.empty()) { { std::string rn = detNameFor(gSavedAddr.c_str());               // switched off or not linked yet: remembered name
        const char* nm = !rn.empty() ? rn.c_str() : gDetName.find('@') != std::string::npos ? gDetName.c_str()
                       : gModelTxt[0] ? gModelTxt : "Detector";
        strlcpy(ordName[no], nm, 20); } strlcpy(ord[no++], gSavedAddr.c_str(), 18); } }
  // The others are collected for the first 3 s after the page opens, then placed once: detectors paired before, most
  // recently used first, then new ones (in pairing mode first), then by name. A detector found later takes the next free spot.
  static bool placed = false; static uint32_t placedFor = 0;
  if (placedFor != pOpenMs) { placedFor = pOpenMs; placed = false; }
  for (int i = 0; i < n; i++) if (l[i].name[0]) detNameRemember(l[i].addr, l[i].name);   // learn names while they advertise
  if (!placed && millis() - pOpenMs >= 3000) {
    placed = true;
    int c[7], nc = 0;
    for (int i = 0; i < n; i++) {
      bool have = false; for (int a = 0; a < no; a++) if (!strcasecmp(ord[a], l[i].addr)) have = true;
      if (!have && millis() - l[i].seen < 45000) c[nc++] = i;
    }
    bool bnd[7] = {}; int rec[7] = {};         // bond and recency looked up once per detector, not inside the sort
    { const int nb = NimBLEDevice::getNumBonds();
      for (int x = 0; x < nc; x++) {
        for (int b = 0; b < nb; b++) if (!strcasecmp(NimBLEDevice::getBondedAddress(b).toString().c_str(), l[c[x]].addr)) bnd[c[x]] = true;
        rec[c[x]] = detRecency(l[c[x]].addr);
      } }
    for (int x = 1; x < nc; x++) for (int y = x; y > 0; y--) {          // insertion sort, at most 6 entries
      const PickDet &p1 = l[c[y - 1]], &p2 = l[c[y]];
      const bool b1 = bnd[c[y - 1]], b2 = bnd[c[y]];
      bool swap;
      if (b1 != b2) swap = b2;
      else if (b1 && rec[c[y]] != rec[c[y - 1]]) swap = rec[c[y]] > rec[c[y - 1]];
      else if (b1) swap = strcmp(p2.name, p1.name) < 0;
      else if (p1.pairing != p2.pairing) swap = p2.pairing;
      else swap = strcmp(p2.name, p1.name) < 0;
      if (!swap) break;
      int t = c[y]; c[y] = c[y - 1]; c[y - 1] = t;
    }
    for (int x = 0; x < nc && no < PT_MAX; x++) strlcpy(ord[no++], l[c[x]].addr, 18);
  }
  for (int i = 0; i < n && placed; i++) {
    bool have = false; for (int a = 0; a < no; a++) if (!strcasecmp(ord[a], l[i].addr)) have = true;
    if (have || millis() - l[i].seen >= 45000) continue;
    if (no < PT_MAX) { strlcpy(ord[no++], l[i].addr, 18); continue; }
    // Full: a detector in pairing mode takes the last slot of one that isn't the current detector and isn't in pairing mode.
    if (!l[i].pairing) continue;
    for (int a = no - 1; a > 0; a--) {
      bool pm = false; for (int j = 0; j < n; j++) if (!strcasecmp(l[j].addr, ord[a]) && l[j].pairing) pm = true;
      if (!pm) { strlcpy(ord[a], l[i].addr, 18); break; }
    }
  }
  int idx[7], m = 0;
  for (int a = 0; a < no; a++) {
    int f = -1; for (int i = 0; i < n; i++) if (!strcasecmp(l[i].addr, ord[a])) f = i;
    if (f < 0) {                                   // the linked detector doesn't advertise: make an entry for it
      if (n >= 7) continue;
      PickDet& c = l[n]; memset(&c, 0, sizeof c);
      strlcpy(c.addr, ord[a], sizeof c.addr); strlcpy(c.name, ordName[a], sizeof c.name);   // name when the page opened
      c.type = gSavedType; c.seen = millis(); f = n++;
    }
    idx[m++] = f;
  }
  pickLayout(m);
  for (int k = 0; k < PT_MAX; k++) {
    if (k >= m) { pAddr[k][0] = 0; lv_obj_add_flag(pT[k].btn, LV_OBJ_FLAG_HIDDEN); continue; }
    const PickDet& e = l[idx[k]];
    strlcpy(pAddr[k], e.addr, sizeof pAddr[k]); strlcpy(pName[k], e.name, sizeof pName[k]); pType[k] = e.type ? e.type : 1;
    char t[24]; strlcpy(t, e.name, sizeof t);
    char* at = strchr(t, '@'); if (at) *at = 0;                     // "R8W@xx" -> "R8W"
    const bool isCur = !strcasecmp(e.addr, gSavedAddr.c_str());
    bool known = false;
    for (int b = 0; b < NimBLEDevice::getNumBonds() && !known; b++)
      known = !strcasecmp(NimBLEDevice::getBondedAddress(b).toString().c_str(), e.addr);
    char v[48];
    if (isCur && linked) snprintf(v, sizeof v, "connected");
    else if (isCur) snprintf(v, sizeof v, "selected, connecting");
    else if (millis() - e.seen > 45000) snprintf(v, sizeof v, "not seen lately");
    else if (e.pairing) snprintf(v, sizeof v, "in pairing mode");
    else if (known) snprintf(v, sizeof v, "paired before");
    else snprintf(v, sizeof v, m >= 5 ? "not paired yet" : "needs BT pairing mode");   // the 3 x 2 tiles are narrow
    if (strcmp(pT[k].t, t)) { strlcpy(pT[k].t, t, sizeof pT[k].t); tileLayout(pT[k]); }
    tileValue(pT[k], v);
    lv_obj_set_style_border_width(pT[k].btn, isCur ? 5 : 3, 0);
    lv_obj_clear_flag(pT[k].btn, LV_OBJ_FLAG_HIDDEN);
  }
  char st[120]; char nm[20]; strlcpy(nm, gPickName, sizeof nm); char* at = strchr(nm, '@'); if (at) *at = 0;
  if (gPickState == 1) snprintf(st, sizeof st, "Connecting to %s...", nm);
  else if (gPickState == 3) snprintf(st, sizeof st, "%s didn't accept pairing. Turn on BT Pairing on it (it keeps trying).", nm);
  else if (gPickState == 2) snprintf(st, sizeof st, "Connected to %s.", nm);
  else if (pNote) snprintf(st, sizeof st, "%s", pNote);
  else if (!m) snprintf(st, sizeof st, "Looking for detectors... (%us)", (unsigned)((millis() - pOpenMs) / 1000));
  else snprintf(st, sizeof st, "Tap a detector to switch. A new one needs BT pairing mode on.");
  if (strcmp(lv_label_get_text(pStatus), st)) lv_label_set_text(pStatus, st);
#else
  if (pNote && strcmp(lv_label_get_text(pStatus), pNote)) lv_label_set_text(pStatus, pNote);
#endif
}

// ------------------------------------------------------------------ forget phones (confirm)
static void forgetPhones(intptr_t) {
  gForgetReq = true;
#if DEMO_MODE
  gForgetReq = false; gPhoneBonds = 0;
#endif
  dlog("[ui] forget phones");
  page = PG_MENU;
}
static void buildForget(lv_obj_t* scr, const r8::DetSettings& d) {
  const uint32_t acc = accentRGB(d);
  lv_obj_t* t = label(scr, &cyd_b28, acc, "FORGET PHONES?");
  lv_obj_set_pos(t, 10, 8);
  lv_obj_t* l = label(scr, &lv_font_montserrat_14, COL_TEXT,
      "Every phone paired with this display is removed. To use a phone again, open Pair phone in the menu, "
      "then remove the \"@Display\" entry from the phone's Bluetooth list and connect again. The detector stays paired.");
  lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(l, W - 20);
  lv_obj_set_pos(l, 10, 42);
  Cell a = cell(0, 0, 2, 1, 150), b = cell(1, 0, 2, 1, 150);   // two 60 px high tiles, as big as MUTE
  Tile f = tile(scr, a.x, a.y, a.w, a.h, "Forget", 0xFF3B30, &cyd_b28, false);
  lv_obj_set_style_border_color(f.btn, C(0xFF3B30), 0);
  onTap(f.btn, "Forget phones (confirm)", forgetPhones);
  backTile(scr, b, "Cancel", acc, PG_MENU);
}

// ------------------------------------------------------------------ colors page
static Tile cT[9];
static const r8::BandGrp kColBands[6] = {r8::BG_X, r8::BG_K, r8::BG_KA, r8::BG_MRCD, r8::BG_GATSO, r8::BG_LASER};
static const char* const kColNames[6] = {"X", "K", "Ka", "MRCD", "Gatso", "Laser"};
static void toggleColSrc(intptr_t) { gColSrc = !gColSrc; savePrefs(); rebuild = true;   // switch colors instantly
  dlog("[ui] colors: %s", gColSrc ? "manual" : "match detector"); }
// Tapping Display or a band while the colors follow the detector switches to Manual first, then steps that colour.
static void manualFirst() {
  if (gColSrc) return;
  const Snap s = snap();                                // start from the colours on screen now (the detector's)
  gFrameCol = s.det.bgColor & 7;
  for (int i = 0; i < 6; i++) {
    const uint32_t c = arrowRGB(s.det, kColBands[i], 'F');
    for (int k = 0; k < 7; k++) if (r8::ARROW_PALETTE[k] == c) gArrowCol[abOf(kColBands[i])] = (uint8_t)k;
  }
  prefs.putBytes("acol", gArrowCol, AB_N);
  gColSrc = 1; savePrefs();
  dlog("[ui] colors: manual (picked a color)");
}
// Display color. In "Match detector" mode with a detector linked, this changes the detector's own Background Color
// (BTreqSETC:53=n); the display follows when the settings are read back. Without a linked detector, or in Manual
// mode, it changes only the display's own color.
static void cycleFrame(intptr_t) {
  bool linked; r8::DetSettings d;
  { Guard gd; linked = g.connected; d = g.det; }
  if (!gColSrc && linked && d.valid) {
    int next = (d.bgColor + 1) % 8;
    ::queueDetectorSetting(53, next);
    { Guard gd; g.det.bgColor = (uint8_t)next; g.detSeq++; }   // show it now; the settings read-back confirms it
    return;
  }
  if (!gColSrc) return;
  gFrameCol = (gFrameCol + 1) % 8; savePrefs(); rebuild = true;
}
static void cycleBand(intptr_t i) {
  manualFirst();
  int ab = abOf(kColBands[i]);
  gArrowCol[ab] = (uint8_t)((gArrowCol[ab] + 1) % AC_N);
  prefs.putBytes("acol", gArrowCol, AB_N);
}
static void buildColors(lv_obj_t* scr, const r8::DetSettings& d) {
  const uint32_t acc = accentRGB(d);
  Cell c = cell(0, 0, 3, 3, 6);
  cT[0] = tile(scr, c.x, c.y, c.w, c.h, "Source", acc); onTap(cT[0].btn, "Color source", toggleColSrc);
  c = cell(1, 0, 3, 3, 6);
  cT[1] = tile(scr, c.x, c.y, c.w, c.h, "Display", acc); onTap(cT[1].btn, "Display color", cycleFrame);
  for (int i = 0; i < 6; i++) {
    c = cell((i + 2) % 3, (i + 2) / 3, 3, 3, 6);
    cT[2 + i] = tile(scr, c.x, c.y, c.w, c.h, kColNames[i], acc);
    onTap(cT[2 + i].btn, kColNames[i], cycleBand, i);
  }
  Tile* const ts[] = {&cT[0], &cT[1], &cT[2], &cT[3], &cT[4], &cT[5], &cT[6], &cT[7]};
  uniformTitles(ts, 8);
  backTile(scr, cell(2, 2, 3, 3, 6), "BACK", acc, PG_MENU);
}
static void updateColors(const r8::DetSettings& d) {
  tileValue(cT[0], gColSrc ? "Display only" : "Match detector");
  const uint32_t fc = r8::BG_PALETTE[(gColSrc ? gFrameCol : d.bgColor) & 7];
  tileValue(cT[1], r8::BG_NAMES[(gColSrc ? gFrameCol : d.bgColor) & 7]);
  setColor(cT[1].value, fc);
  for (int i = 0; i < 6; i++) {
    uint32_t c = arrowRGB(d, kColBands[i], 'F');
    const char* n = "?";
    for (int k = 0; k < 7; k++) if (r8::ARROW_PALETTE[k] == c) n = r8::ARROW_NAMES[k];
    tileValue(cT[2 + i], n);
    setColor(cT[2 + i].value, c);
    setColor(cT[2 + i].title, gColSrc ? COL_TEXT : COL_GREY);
  }
  setColor(cT[1].title, gColSrc ? COL_TEXT : COL_GREY);
}

// ------------------------------------------------------------------ diagnostics page
// Counters packed into lines, the newest log lines under them, Wi-Fi log and BACK on the bottom row.
static lv_obj_t *dInfo = nullptr, *dLog = nullptr;
static Tile dWifi, dCal;
static uint32_t dSeq = 0xFFFFFFFF, dMs = 0;
static void toggleWifi(intptr_t) { if (dg::wifiOn) dg::wifiStop(); else dg::wifiStart(prefs); dSeq = 0xFFFFFFFF; }
static void buildDiag(lv_obj_t* scr, const r8::DetSettings& d) {
  const uint32_t acc = accentRGB(d);
  const int bh = 48, by = H - bh - 6;
  const int bw = (W - 4 * 6) / 3;                          // Wi-Fi log | Calibrate touch | BACK
  dWifi = tile(scr, 6, by, bw, bh, "Wi-Fi log", acc, &lv_font_montserrat_16);
  onTap(dWifi.btn, "Wi-Fi log", toggleWifi);
  dCal = tile(scr, 12 + bw, by, bw, bh, "Calibrate touch", acc, &lv_font_montserrat_16, false);
  onTap(dCal.btn, "Calibrate touch", calibTap);
  Tile bk = tile(scr, W - 6 - bw, by, bw, bh, "BACK", acc, &cyd_b24, false);
  lv_obj_set_style_border_color(bk.btn, C(acc), 0);
  onTap(bk.btn, "BACK", goPage, PG_MENU);
  dInfo = label(scr, &lv_font_montserrat_14, COL_TEXT, "");
  lv_obj_set_pos(dInfo, 6, 4);
  dLog = label(scr, &lv_font_montserrat_14, 0xB4B4B4, "");
  lv_label_set_long_mode(dLog, LV_LABEL_LONG_CLIP);
  lv_obj_set_pos(dLog, 6, 80);
  lv_obj_set_size(dLog, W - 12, by - 84);
  dSeq = 0xFFFFFFFF; dMs = 0;
}
// Appends item to the info text, on the current line if it still fits the width, else on a new line.
static void packItem(char* b, size_t n, int& lineStart, const char* item, int w) {
  const lv_font_t* f = &lv_font_montserrat_14;
  size_t len = strlen(b);
  if (len > (size_t)lineStart) {
    char ln[160];
    snprintf(ln, sizeof ln, "%s   %s", b + lineStart, item);
    if (textW(ln, f) <= w) { strlcat(b, "   ", n); strlcat(b, item, n); return; }
    strlcat(b, "\n", n);
    lineStart = (int)strlen(b);
  }
  strlcat(b, item, n);
}
static void updateDiag(const View& v) {
  if (millis() - dMs < 1000 && dSeq == dg::seq) return;
  dMs = millis(); dSeq = dg::seq;
  const int w = W - 12;
  char b[420] = "", it[96];
  int ls = 0;
  if (v.hasVolt) snprintf(it, sizeof it, "Voltage %.1fV", v.volt); else strcpy(it, "Voltage --");
  packItem(b, sizeof b, ls, it, w);
  snprintf(it, sizeof it, "Detector %s", v.connected ? "linked" : (v.linkOn ? "searching" : "link off"));
  packItem(b, sizeof b, ls, it, w);
  snprintf(it, sizeof it, "Phones %d", (int)gPhone);
  packItem(b, sizeof b, ls, it, w);
  snprintf(it, sizeof it, "Packets ok %u bad %u", (unsigned)v.pktOk, (unsigned)v.pktBad);
  packItem(b, sizeof b, ls, it, w);
  snprintf(it, sizeof it, "Link ups %u drops %u", (unsigned)dg::C.detConnects, (unsigned)dg::C.detDrops);
  packItem(b, sizeof b, ls, it, w);
  snprintf(it, sizeof it, "Boot #%u  up %lus", dg::rBoot, (unsigned long)(millis() / 1000));
  packItem(b, sizeof b, ls, it, w);
  snprintf(it, sizeof it, "heap %uk (min %uk, block %uk)", (unsigned)(ESP.getFreeHeap() / 1024), (unsigned)(ESP.getMinFreeHeap() / 1024),
           (unsigned)(ESP.getMaxAllocHeap() / 1024));
  packItem(b, sizeof b, ls, it, w);
  lv_mem_monitor_t mm;
  lv_mem_monitor(&mm);
  snprintf(it, sizeof it, "LVGL %uk used, %uk free, biggest %uk", (unsigned)((mm.total_size - mm.free_size) / 1024),
           (unsigned)(mm.free_size / 1024), (unsigned)(mm.free_biggest_size / 1024));
  packItem(b, sizeof b, ls, it, w);
  if (dg::wifiOn) {
    snprintf(it, sizeof it, "Wi-Fi: join " BOARD_WIFI_AP_SSID " (pw %s)", dg::apPass);
    packItem(b, sizeof b, ls, it, w);
    snprintf(it, sizeof it, "open 192.168.4.1 %s", dg::staIp);
    packItem(b, sizeof b, ls, it, w);
  }
  { SpotState sp; spotSnapshot(sp);
    if (sp.lastMs) {
      snprintf(it, sizeof it, "%s %s%s", spotIsPi(sp) ? "Pi" : "Spotter", sp.ip[0] ? sp.ip : sp.fw, sp.down ? " (input down)" : "");
      packItem(b, sizeof b, ls, it, w);
    }
  }
  setText(dInfo, b);
  tileValue(dWifi, dg::wifiOn ? "ON" : "OFF");
  int infoLines = 1;
  for (const char* q = b; *q; q++) infoLines += *q == '\n';
  const int ly = 4 + infoLines * lv_font_montserrat_14.line_height + 6;
  const int by = H - 48 - 6;
  if (lv_obj_get_y(dLog) != ly) { lv_obj_set_pos(dLog, 6, ly); lv_obj_set_height(dLog, by - ly - 2); }
  const int maxShow = (by - ly - 2) / lv_font_montserrat_14.line_height;
  // Newest entries last, each cut to the width. Backfill one bounded buffer
  // instead of reserving a second array: the no-PSRAM CYD needs the static DRAM.
  static char lg[8 * 100 + 1];
  char* start = lg + sizeof lg - 1;
  *start = '\0';
  int nd = 0;
  for (int i = dg::lineCount() - 1; i >= 0 && nd < maxShow && nd < 8; i--) {
    char l[100];
    if (!dg::line(i, l, sizeof l, true)) continue;
    for (int k2 = (int)strlen(l); k2 > 0 && textW(l, &lv_font_montserrat_14) > w; ) l[--k2] = 0;
    const size_t n = strlen(l);
    if (n + 1 > (size_t)(start - lg)) break;
    *--start = '\n';
    start -= n;
    memcpy(start, l, n);
    ++nd;
  }
  setText(dLog, start);
}

// ------------------------------------------------------------------ touch calibration (Menu > Calibrate touch)
// Tap four crosshairs; the measured mapping is stored in flash and shared with every build of this project (the
// same "tcal" record the original CYD firmware uses). The BOOT button cancels. Drawn in the normal orientation. This
// runs inside the main loop and reads the touch controller itself (LVGL is told to ignore the touch meanwhile).
static void pumpLvgl(int ms) {
  const uint32_t t0 = millis();
  do { lv_timer_handler(); delay(5); } while (millis() - t0 < (uint32_t)ms);
}
static lv_obj_t* calScreen() {
  lv_obj_t* s = newScreen();
  lv_scr_load(s);
  return s;
}
static void calMessage(lv_obj_t* s, const char* l1, const char* l2, uint32_t col) {
  lv_obj_t* a = label(s, &cyd_b28, col, l1);
  lv_obj_align(a, LV_ALIGN_CENTER, 0, -20);
  if (l2 && l2[0]) {
    lv_obj_t* b = label(s, &lv_font_montserrat_16, COL_TEXT, l2);
    lv_label_set_long_mode(b, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(b, W - 40);
    lv_obj_set_style_text_align(b, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(b, LV_ALIGN_CENTER, 0, 24);
  }
}
static void drawCross(lv_obj_t* s, int x, int y, uint32_t col) {
  box(s, x - 14, y - 1, 29, 3, col);
  box(s, x - 1, y - 14, 3, 29, col);
  lv_obj_t* r = box(s, x - 8, y - 8, 17, 17, 0x000000, LV_RADIUS_CIRCLE);
  lv_obj_set_style_border_color(r, C(col), 0);
  lv_obj_set_style_border_width(r, 2, 0);
}
static bool bootDown() { return digitalRead(BOARD_BOOT_PIN) == LOW; }
// Waits for a press, averages the raw readings while it is held, then waits for release. False on timeout (20 s) or BOOT.
static bool captureRaw(int& outRx, int& outRy) {
  int x, y, rx, ry;
  uint32_t t0 = millis();
  while (xt::read(x, y, &rx, &ry) && millis() - t0 < 5000) delay(10);   // let go first
  delay(150);
  t0 = millis();
  while (!xt::read(x, y, &rx, &ry)) {
    if (bootDown()) return false;
    if (millis() - t0 > 20000) return false;
    delay(10);
  }
  long sx = 0, sy = 0; int n = 0;
  uint32_t t1 = millis();
  while (millis() - t1 < 350) {
    if (xt::read(x, y, &rx, &ry)) { sx += rx; sy += ry; n++; }
    delay(8);
  }
  if (n < 5) return false;
  outRx = (int)(sx / n); outRy = (int)(sy / n);
  t0 = millis();
  while (xt::read(x, y, &rx, &ry) && millis() - t0 < 5000) delay(10);   // wait for release
  return true;
}
static void runCalibration() {
  cy::touchSuspend = true;
  uint32_t t = millis();
  while (bootDown() && millis() - t < 3000) delay(10);
  cy::setRotation(TFT_ROT);
  const int px[4] = {xt::kTx0, xt::kTx1, xt::kTx1, xt::kTx0};
  const int py[4] = {xt::kTy0, xt::kTy0, xt::kTy1, xt::kTy1};
  int rx[4], ry[4];
  bool ok = true;
  for (int i = 0; i < 4 && ok; i++) {
    lv_obj_t* old = lv_scr_act();
    lv_obj_t* s = calScreen();
    if (old != s) lv_obj_del(old);
    drawCross(s, px[i], py[i], 0xFFBE00);
    char msg[40];
    snprintf(msg, sizeof msg, "Tap the + with a fingertip (%d of 4)", i + 1);
    lv_obj_t* a = label(s, &lv_font_montserrat_16, COL_TEXT, msg);
    lv_obj_align(a, LV_ALIGN_CENTER, 0, -4);
    lv_obj_t* b = label(s, &lv_font_montserrat_14, COL_GREY, "BOOT button = cancel");
    lv_obj_align(b, LV_ALIGN_CENTER, 0, 20);
    pumpLvgl(60);
    if (!captureRaw(rx[i], ry[i])) {
      lv_obj_t* old2 = lv_scr_act(); lv_obj_t* s2 = calScreen(); lv_obj_del(old2);
      calMessage(s2, "Calibration cancelled", "old settings kept", 0xFFBE00);
      pumpLvgl(1200);
      ok = false;
    }
  }
  if (ok) {
    xt::Cal c;
    if (!xt::fitCal(rx, ry, c)) {
      lv_obj_t* old2 = lv_scr_act(); lv_obj_t* s2 = calScreen(); lv_obj_del(old2);
      calMessage(s2, "Calibration failed", "taps were too close together, try again", 0xFF3B30);
      pumpLvgl(2000);
    } else {
      xt::cal() = c;
      xt::saveCal(prefs);
      Serial.printf("[touch] calibrated: swap=%d aL=%.0f aR=%.0f bT=%.0f bB=%.0f\n", c.swap, c.aL, c.aR, c.bT, c.bB);
      // Quick check: a dot follows the finger. Tap DONE to finish (the BOOT button also works).
      lv_obj_t* old2 = lv_scr_act(); lv_obj_t* s2 = calScreen(); lv_obj_del(old2);
      lv_obj_t* a = label(s2, &cyd_b28, 0x3CE65A, "Saved");
      lv_obj_align(a, LV_ALIGN_TOP_MID, 0, 8);
      lv_obj_t* b = label(s2, &lv_font_montserrat_16, COL_TEXT, "Touch the screen to test: the dot follows your finger");
      lv_label_set_long_mode(b, LV_LABEL_LONG_WRAP);
      lv_obj_set_width(b, W - 40);
      lv_obj_set_style_text_align(b, LV_TEXT_ALIGN_CENTER, 0);
      lv_obj_align(b, LV_ALIGN_TOP_MID, 0, 44);
      const int bx = 90, by = 98, bw = 140, bh = 60;
      lv_obj_t* done = box(s2, bx, by, bw, bh, 0xFFBE00, 12);
      lv_obj_t* dl = label(done, &cyd_b28, 0x000000, "Done");
      lv_obj_center(dl);
      lv_obj_t* hint = label(s2, &lv_font_montserrat_14, COL_GREY, "or press the BOOT button");
      lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -6);
      lv_obj_t* dot = box(s2, 0, 0, 10, 10, 0xFF00FF, LV_RADIUS_CIRCLE);
      lv_obj_add_flag(dot, LV_OBJ_FLAG_HIDDEN);
      uint32_t t1 = millis();
      while (millis() - t1 < 120000 && !bootDown()) {
        int x, y;
        if (xt::read(x, y)) {
          if (x >= bx && x < bx + bw && y >= by && y < by + bh) break;               // DONE
          lv_obj_set_pos(dot, x - 5, y - 5);
          lv_obj_clear_flag(dot, LV_OBJ_FLAG_HIDDEN);
        }
        lv_timer_handler();
        delay(10);
      }
    }
  }
  uint32_t t2 = millis();
  while (bootDown() && millis() - t2 < 3000) delay(10);
  { int x, y; t2 = millis(); while (xt::read(x, y) && millis() - t2 < 3000) delay(10); }   // wait for the finger to lift
  cy::touchSuspend = false;
  cur = K_NONE;                                          // the screen is gone: build the menu again
  page = PG_MENU;
  rebuild = true;
}

// Optional Pi alert screen. Radar alerts continue to use the normal alert renderer.
static struct PiPanel { Status status; Slot word, tag, approach; lv_obj_t* seg[8]; lv_obj_t* police; } gPiPanel;
static void piPressMute(intptr_t) { piMute(gPv); }
static void piPressLock(intptr_t) { piLockOut(gPv); }
static void piPressPolice(intptr_t) { piManualMark(gPv); }
static void buildPi(lv_obj_t* scr, const r8::DetSettings& d) {
  gPiPanel = PiPanel();
  gPiPanel.status = statusMake(scr, W);
  gPiPanel.word = slot(scr, 8, 30, W-16, 51, COL_TEXT);
  gPiPanel.tag = slot(scr, 8, 83, W-16, 37, 0xFFB000);
  gPiPanel.approach = slot(scr, 8, 122, W-16, 22, COL_GREY);
  const int gap = 5, sw = (W-16-7*gap)/8;
  for (int i=0; i<8; i++) gPiPanel.seg[i] = box(scr, 8+i*(sw+gap), 150, sw, 22, COL_UNLIT, 3);
  const uint32_t acc = accentRGB(d);
  Tile m = tile(scr, 8, 184, 148, 48, "POLICE", acc, &cyd_b24, false);
  Tile n = tile(scr, 164, 184, 148, 48, "NOT POLICE", acc, &cyd_b24, false);
  onTap(m.btn, "Log police", piPressPolice);
  gPiPanel.police = m.title;
  onTap(n.btn, "Mark Pi alert", piPressLock);
  onTap(scr, "Mute Pi screen", piPressMute);
}
static void updatePi(const View& v) {
  statusUpdate(gPiPanel.status, v);
  const char* police = piPoliceLabel();
  if (strcmp(lv_label_get_text(gPiPanel.police), police)) lv_label_set_text(gPiPanel.police, police);
  const uint32_t c = gPv.kind == 'C' ? 0xB066FF : 0x2F7BFF;
  setColor(gPiPanel.word.l, c);
  slotText(gPiPanel.word, piKindWord(gPv.kind), &cyd_b28);
  slotText(gPiPanel.tag, gPv.tag, &cyd_b28);
  slotText(gPiPanel.approach, gPv.appr ? "APPROACHING" : "", &lv_font_montserrat_16);
  for (int i=0; i<8; i++) setBg(gPiPanel.seg[i], i < gPv.str ? c : COL_UNLIT);
}

// ------------------------------------------------------------------ screen switching
static void build(Kind k, const Snap& s) {
  cy::setRotation((k == K_IDLE || k == K_ALERT || k == K_PI) ? layoutRotation() : menuRotation());   // the menu is never mirrored
  lv_obj_t* old = lv_scr_act();
  lv_obj_t* scr = newScreen();
  switch (k) {
    case K_IDLE:   buildIdle(scr, s.det); break;
    case K_ALERT:  buildAlert(scr, s.det); break;
    case K_PI:     buildPi(scr, s.det); break;
    case K_MENU:   buildMenu(scr, s.det); break;
    case K_PANEL: buildPanel(scr,s.det); break;
    case K_COLORS: buildColors(scr, s.det); break;
    case K_DIAG:   buildDiag(scr, s.det); break;
    case K_FORGET: buildForget(scr, s.det); break;
    case K_FINDDET: buildFindDet(scr, s.det); break;
    default: break;
  }
  lv_scr_load(scr);
  if (old && old != scr) lv_obj_del(old);        // the previous screen goes completely
  if (touch) lv_indev_wait_release(touch);       // a finger still down from the last screen can't press the new one
  cur = k;
  builtDetSeq = s.detSeq;
  switchedMs = millis();
  rebuild = false;
  static const char* const nm[] = {"none", "idle", "alert", "menu", "colors", "diagnostics", "forget", "detector", "pi alert", "display compatibility"};
  if (cy::touchLog) Serial.printf("[ui] screen: %s (%dx%d)\n", nm[k], W, H);
}

static void pollBoot() {                         // BOOT button: hold 0.7 s = open / close the menu
  static bool down = false, fired = false;
  static uint32_t t0 = 0;
  bool d = bootDown();
  if (d && !down) { down = true; fired = false; t0 = millis(); }
  else if (d && down && !fired && millis() - t0 >= 700) { fired = true; page = page == PG_MAIN ? PG_MENU : PG_MAIN; }
  else if (!d) down = false;
}

static void begin() {
  gColSrc = prefs.getUChar("colsrc", 0) ? 1 : 0;
  gFrameCol = prefs.getUChar("frame", 5) & 7;
  gHud = gLayout >= LY_HUD;
  gOrient = (gLayout == LY_FLIP || gLayout == LY_HUDFLIP) ? 1 : 0;
  panelColors.load(prefs);
  if (!cy::begin(layoutRotation(),panelColors.invert,panelColors.rgb)) {
    for (;;) { Serial.println("[cyd] LVGL display did not start"); delay(1000); }
  }
  for (lv_indev_t* i = lv_indev_get_next(nullptr); i; i = lv_indev_get_next(i))
    if (lv_indev_get_type(i) == LV_INDEV_TYPE_POINTER) touch = i;
  Snap s = snap();
  build(K_IDLE, s);
  lv_timer_handler();
}

// Alerts stay on screen for alertHoldMs() after the detector drops them, then clear all at once, so a short laser
// hit can be read and an alert that drops out and comes straight back doesn't blank the screen. Not after a link
// drop: that clears at once.
static View heldView;
static r8::AlertSnapshot heldAlerts;
static uint32_t lastWarnMs = 0;

// Touch and drawing only (cheap): main.cpp calls it on every pass, and the full update below about 25 times a second.
static void pump() {
  pollBoot();
  lv_timer_handler();
}

// Reads the light sensor twice a second. The reading is kept even when Auto is off, so switching it on acts at once.
static void autoDimTick() {
  static uint32_t last = 0;
  if (last && millis() - last < 500) return;
  if (!last) analogSetPinAttenuation(34, ADC_0db);      // the CYD sensor's signal is small
  last = millis() | 1;
  static autodim::Light light;
  gLightRaw = analogRead(34);
  const int pct = light.update(gLightRaw);
  if (pct != gAutoPct) { gAutoPct = pct; if (gBrightAuto) applyBrightness(); }
}
static void loop(const View& vIn) {
  autoDimTick();
  if (gCalibReq) { gCalibReq = false; runCalibration(); return; }
  Snap s = snap();
  View v = vIn;
  if (v.mode == M_ALERT || v.mode == M_CAM) {
    lastWarnMs = millis(); heldView = v; heldAlerts = s.alerts;
  } else if (v.connected && lastWarnMs && millis() - lastWarnMs < alertHoldMs(heldAlerts)) {
    v = heldView; s.alerts = heldAlerts;             // hold the last alert picture
  } else {
    lastWarnMs = 0;
  }
  const bool warn = v.mode == M_ALERT || v.mode == M_CAM;
  static uint32_t lastPi = 0;
  if (millis() - lastPi >= 250) { lastPi = millis(); gPv = piView(); }
  const bool piAlert = gPv.on && !warn;
  static char lastPiId[18] = "";
  if (piAlert && strcmp(lastPiId, gPv.id)) { strlcpy(lastPiId, gPv.id, sizeof lastPiId); page = PG_MAIN; }
  if (!gPv.on) lastPiId[0] = 0;
#if MENU_CLOSE_ON_ALERT
  if (page != PG_MAIN && warn) { page = PG_MAIN; dlog("[ui] menu closed: alert"); }   // never hide a warning
#endif
  Kind want;
  switch (page) {
    case PG_MENU:   want = K_MENU; break;
    case PG_PANEL: want = K_PANEL; break;
    case PG_COLORS: want = K_COLORS; break;
    case PG_DIAG:   want = K_DIAG; break;
    case PG_FORGET: want = K_FORGET; break;
    case PG_FINDDET: want = K_FINDDET; break;
    default:        want = warn ? K_ALERT : piAlert ? K_PI : K_IDLE;
  }
  if (want != cur || rebuild || (s.detSeq != builtDetSeq && (want == K_IDLE || want == K_COLORS))) build(want, s);
  switch (cur) {
    case K_IDLE:   updateIdle(v, s); break;
    case K_ALERT:  updateAlert(v, s); break;
    case K_PI:     updatePi(v); break;
    case K_MENU:   updateMenu(v); break;
    case K_COLORS: updateColors(s.det); break;
    case K_DIAG:   updateDiag(v); break;
    case K_FINDDET: updateFindDet(); break;
    default: break;
  }
  ::menuOpen = page != PG_MAIN;
#if !DEMO_MODE
  gPickOpen = page == PG_FINDDET;
#endif
  pump();
}

static void calibrate() { runCalibration(); }   // from core/commands.h (!calib): runs now, returns when the screen shows Done

// ------------------------------------------------------------------ USB commands
static bool command(const char* c) {
  if (!strcmp(c,"paneldefault")) { panelPick(2); Serial.println("@OK"); return true; }
  int a = 0;
  if (!strcmp(c, "calib")) {                       // touch calibration, started from the PC tool
    Serial.println("@OK calibrating: follow the display (tap the 4 crosses, then Done)");
    gCalibReq = true;
    return true;
  }
  if (!strcmp(c, "fit")) { Serial.printf("@OK fit misses %u\n", (unsigned)fitMisses); return true; }
  if (sscanf(c, "touchlog %d", &a) == 1) {
    cy::touchLog = a != 0;
    Serial.printf("@OK touch log %s: every press prints [touch] DOWN / UP with screen and logical coordinates, "
                  "taps print [touch] TAP <button>, swipes print [touch] swipe ignored\n", a ? "ON" : "OFF");
    return true;
  }
  if (!strncmp(c, "ui ", 3)) {
    const char* p = c + 3;
    if (!strcmp(p, "main")) page = PG_MAIN;
    else if (!strcmp(p, "menu")) page = PG_MENU;
    else if (!strcmp(p, "colors") || !strcmp(p, "colours")) page = PG_COLORS;
    else if (!strcmp(p, "diag")) page = PG_DIAG;
    else if (!strcmp(p, "forget")) page = PG_FORGET;
    else if (!strcmp(p, "finddet")) page = PG_FINDDET;
    else { Serial.println("@ERR ui main|menu|colors|diag|forget|finddet"); return true; }
    Serial.printf("@OK ui %s\n", p);
    return true;
  }
  char k[16];
  if (sscanf(c, "set %15s %d", k, &a) == 2) {
    if (!strcmp(k, "colsrc") && (a == 0 || a == 1)) { gColSrc = a; savePrefs(); rebuild = true; }
    else if (!strcmp(k, "frame") && a >= 0 && a < 8) { gFrameCol = a; savePrefs(); rebuild = true; }
    else if (!strcmp(k, "shot") && (a == 0 || a == 1)) {   // screenshot mode, not saved
      ::gShot = a == 1; rebuild = true;
#if DEMO_MODE
      if (::gShot && gPhoneBonds < 0) gPhoneBonds = 1;   // like real use: one phone paired
#endif
    }
    else if (!strcmp(k, "bpct") && a >= 5 && a <= 100) { gBrightPct = a; prefs.putUChar("bpct", (uint8_t)a); applyBrightness(); rebuild = true; }
    else return false;                           // not ours: main.cpp handles bright/info/layout/link/acol
    Serial.println("@OK");
    cfgReply();
    return true;
  }
  return false;
}

}  // namespace ui
