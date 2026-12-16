#include <esp_sleep.h>
// t4s3_ui.h - native LVGL 8.4 UI for the LilyGO T4-S3 (600x450 landscape / 450x600 portrait AMOLED).
// Included by board_ui.h, which core/app.cpp includes after the shared core state, so it uses g / Guard / View / buildView / prefs.
//
// Screens are separate lv_obj screens: main idle, main alert, menu, orientation, colours, diagnostics. A switch builds
// the new screen, loads it and deletes the old one, so nothing from the previous screen can be left behind.
// Taps use LVGL's own press/release/click handling; a press that moved more than TAP_SLOP pixels (a swipe) never acts.
#pragma once
#include <lvgl.h>
#include "t4s3_lvgl.h"
#include "uniden_settings.h"
#ifndef T4S3_NO_NET
#include "t4s3_net.h"        // Menu > Software Update: Wi-Fi scan and the update task (namespace upd)
#endif
#ifndef THEME_CLASSIC
#define THEME_CLASSIC 0      // 1 = the Classic theme (CYD look) for the idle and alert screens: t4s3_classic.h
#endif
// Looks that came from the CYD, drawn shape by shape into one canvas (t4s3_gfx.h): Scope, Redline, Valentine One.
#ifndef THEME_SCOPE
#define THEME_SCOPE 0        // 1 = the Scope look (radar scope): t4s3_scope.h
#endif
#ifndef THEME_REDLINE
#define THEME_REDLINE 0      // 1 = the Redline look (Escort Redline 360 display strip): t4s3_redline.h
#endif
#ifndef THEME_VALENTINE
#define THEME_VALENTINE 0    // 1 = the Valentine One look (V1 Gen2 front panel): t4s3_valentine.h
#endif
#ifndef THEME_HORIZON
#define THEME_HORIZON 0      // 1 = the Horizon look (ambient dashboard: sky, hills, road): t4s3_horizon.h
#endif
#define THEME_GFX (THEME_SCOPE || THEME_REDLINE || THEME_VALENTINE || THEME_HORIZON)
#if THEME_SCOPE                // Share Tech Mono for the Scope look (fonts/font_stm*.c), declared outside namespace ui
LV_FONT_DECLARE(font_stm20) LV_FONT_DECLARE(font_stm26) LV_FONT_DECLARE(font_stm34) LV_FONT_DECLARE(font_stm44) LV_FONT_DECLARE(font_stm58)
#endif
#if THEME_HORIZON              // FreeSans for the Horizon look (fonts/font_hz*.c)
LV_FONT_DECLARE(font_hz130) LV_FONT_DECLARE(font_hz104) LV_FONT_DECLARE(font_hz30) LV_FONT_DECLARE(font_hz22)
#endif

namespace ui {

// ------------------------------------------------------------------ settings (Preferences namespace "r8cyd")
static t4::Orient gOrient = t4::O_LAND;    // "orient"
static bool gHud = false;                  // "hud": mirror left-right for a windshield reflection
static int gColSrc = 0;                    // "colsrc": 0 = match the detector, 1 = manual (per band, "acol" + "frame")
static int gFrameCol = 5;                  // "frame": manual frame/accent colour, index into r8::BG_PALETTE

enum Page : uint8_t { PG_MAIN, PG_MENU, PG_ORIENT, PG_COLORS, PG_DIAG, PG_FORGET, PG_FINDDET, PG_UPDATE, PG_WIFI, PG_KEYS };
enum Kind : uint8_t { K_NONE, K_IDLE, K_ALERT, K_MENU, K_ORIENT, K_COLORS, K_DIAG, K_FORGET, K_FINDDET, K_UPDATE, K_WIFI, K_KEYS, K_UPRUN, K_PI };
static Page page = PG_MAIN;
static Kind cur = K_NONE;
static PiView gPv;                         // the Pi box's alert and link (spotter_link.h), refreshed by loop()
static bool rebuild = false;
static uint32_t builtDetSeq = 0xFFFFFFFF;
static uint32_t switchedMs = 0;
static lv_indev_t* touch = nullptr;
static const int TAP_SLOP = 30;            // px a finger may move and still count as a tap

static void requestRebuild() { rebuild = true; }

// ------------------------------------------------------------------ what the core asks of every board's UI (docs/BOARDS.md)
static int NPICK = 0;                      // Info Box pictures: the T4-S3 has none (its left box follows the detector's own setting)
static uint8_t pickList[1];
static const char* infoName(int v) { return v < IB_N ? IB_NAME[v] : ""; }
static void setBrightness(uint8_t duty) { t4::setBrightness(duty); }
static void cfgExtra() { Serial.printf(" bpct=%d orient=%d hud=%d colsrc=%d frame=%d", gBrightPct, (int)gOrient, gHud ? 1 : 0, gColSrc, gFrameCol); }

// ------------------------------------------------------------------ helpers
static lv_color_t C(uint32_t rgb) { return lv_color_hex(rgb); }
static uint32_t dim(uint32_t c, int pct) {
  return (((c >> 16 & 255) * pct / 100) << 16) | (((c >> 8 & 255) * pct / 100) << 8) | ((c & 255) * pct / 100);
}
static const uint32_t COL_GREY = 0x8C8C8C, COL_UNLIT = 0x262626, COL_TILE = 0x1C1C1C, COL_TEXT = 0xFFFFFF;

static uint32_t segRGB(int i) {           // signal bar segment i (0..7), like the detector: green, yellow, orange, red
  if (!gColSrc && gV1Active) return 0xFF2A1E;      // a Valentine 1's bar graph is red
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
// A Valentine 1's own display is red and can't be changed, so in Match-detector mode everything follows that red.
static const uint32_t V1_RED = 0xFF2A1E;
static bool v1Look() { return !gColSrc && gV1Active; }
#if THEME_GFX
static uint32_t thAccent(uint32_t def);   // the look's menu colour (t4s3_scope.h / t4s3_redline.h / t4s3_valentine.h)
static const char* thMenuTitle();         // the Colors tile of the menu: its title and value on this look
static const char* thMenuValue();
static void thLoad();                     // the look's own settings from preferences
#endif
static uint32_t accentRGB(const r8::DetSettings& d) {
  const uint32_t c = v1Look() ? V1_RED : r8::BG_PALETTE[(gColSrc ? gFrameCol : d.bgColor) & 7];
#if THEME_GFX
  return thAccent(c);
#else
  return c;
#endif
}
static uint32_t arrowRGB(const r8::DetSettings& d, r8::BandGrp b, char dir) {
  if (gColSrc) return r8::ARROW_PALETTE[gArrowCol[abOf(b)] % 7];
  if (v1Look()) return V1_RED;
  uint8_t v;
  if (b == r8::BG_LASER) v = (dir == 'R' && d.laserArrowR != 0xff) ? d.laserArrowR : d.laserArrowF;
  else v = (dir == 'R' && d.rearArrow[b] != 0xff) ? d.rearArrow[b] : d.arrow[b];
  return r8::ARROW_PALETTE[v % 7];
}
static uint32_t bandRGB(const r8::DetSettings& d, r8::BandGrp b, char dir, int strength) {
  if (gColSrc || b == r8::BG_LASER || v1Look()) return arrowRGB(d, b, dir);
  uint8_t v = d.bandCol[b];
  if (v == r8::BANDCOL_SIGNAL) return segRGB(strength > 0 ? strength - 1 : 0);
  if (v == r8::BANDCOL_ARROW) return arrowRGB(d, b, dir);
  return r8::ARROW_PALETTE[(v - 1) % 7];
}

static lv_obj_t* newScreen() {
  lv_obj_t* s = lv_obj_create(nullptr);
  lv_obj_set_style_bg_color(s, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);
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
// Every font the UI may use, largest first. Fitting walks down this list from a starting font and takes the first
// one that shows the text on ONE line inside its box (lv_txt_get_size), so a title never wraps mid-word and never
// gets an ellipsis while a smaller font would fit. font_mont_b100 only has digits and "-.: NESWV", and the bold
// fonts have no LV_SYMBOL glyphs: a font missing any glyph of the text is skipped. Labels stay content-sized (LVGL
// never wraps them); the caller centres them in their box. Only long descriptive texts (wrap2) may use two lines,
// and then only split at a space.
static const lv_font_t* const FONTS[] = {&font_mont_b100, &font_mont_b56, &font_mont_b48, &font_mont_b32,
    &lv_font_montserrat_32, &lv_font_montserrat_28, &lv_font_montserrat_24, &lv_font_montserrat_20, &lv_font_montserrat_16};
static const int NFONTS = sizeof FONTS / sizeof FONTS[0];
static const lv_font_t* const F_MIN = &lv_font_montserrat_16;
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
struct Slot { lv_obj_t* box; lv_obj_t* l; int w, h; };
static Slot slot(lv_obj_t* p, int x, int y, int w, int h, uint32_t col, lv_align_t al = LV_ALIGN_CENTER) {
  Slot s;
  s.box = lv_obj_create(p);
  lv_obj_remove_style_all(s.box);
  lv_obj_set_pos(s.box, x, y);
  lv_obj_set_size(s.box, w, h);
  lv_obj_clear_flag(s.box, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
  s.l = label(s.box, F_MIN, col, "");
  lv_obj_set_style_text_align(s.l, al == LV_ALIGN_LEFT_MID ? LV_TEXT_ALIGN_LEFT : al == LV_ALIGN_RIGHT_MID ? LV_TEXT_ALIGN_RIGHT : LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(s.l, al, 0, 0);
  s.w = w; s.h = h;
  return s;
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
  lv_dir_t g = lv_indev_get_gesture_dir(in);
  if (dx * dx + dy * dy > TAP_SLOP * TAP_SLOP || g != LV_DIR_NONE) {
    if (t4::touchLog) Serial.printf("[touch] swipe ignored on %s (moved %d,%d gesture %d)\n", t->name, dx, dy, (int)g);
    return;
  }
  if (millis() - switchedMs < 300) {
    if (t4::touchLog) Serial.printf("[touch] tap on %s ignored (screen just changed)\n", t->name);
    return;
  }
  if (t4::touchLog) Serial.printf("[touch] TAP %s at (%d,%d)\n", t->name, p.x, p.y);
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
// The title is always one line in the largest font that fits; the value (a short description) may take two lines
// split between words. Tiles that show a value keep room for it, so the title font doesn't change with the value.
struct Tile {
  lv_obj_t *btn = nullptr, *title = nullptr, *value = nullptr;
  int iw = 0, ih = 0;
  const lv_font_t* tf = nullptr;
  bool hasValue = false;
  char t[32] = "", v[48] = "";
};
static const int TILE_GAP = 4;
static void tileLayout(Tile& t) {
  const int vh = t.hasValue ? lv_font_montserrat_16.line_height + TILE_GAP : 0;
  const lv_font_t* f = fitText(t.title, t.t, t.iw, t.ih - vh, t.tf);
  if (t.hasValue && t.v[0]) {
    int vi = fontIdx(f) + 1;                                 // value: a size below the title, at most 24 px
    if (vi < fontIdx(&lv_font_montserrat_24)) vi = fontIdx(&lv_font_montserrat_24);
    if (vi >= NFONTS) vi = NFONTS - 1;
    fitText(t.value, t.v, t.iw, t.ih - f->line_height - TILE_GAP, FONTS[vi], F_MIN, true);
  }
  show(t.value, t.hasValue && t.v[0]);
}
static Tile tile(lv_obj_t* p, int x, int y, int w, int h, const char* title, uint32_t accent, const lv_font_t* tf = &font_mont_b32,
                 bool hasValue = true) {
  Tile t;
  const int pad = 10, border = 3;
  t.iw = w - 2 * (pad + border);
  t.ih = h - 2 * (pad + border);
  t.tf = tf;
  t.hasValue = hasValue;
  strlcpy(t.t, title, sizeof t.t);
  t.btn = lv_btn_create(p);
  lv_obj_set_pos(t.btn, x, y);
  lv_obj_set_size(t.btn, w, h);
  lv_obj_set_style_bg_color(t.btn, C(COL_TILE), 0);
  lv_obj_set_style_bg_color(t.btn, C(dim(accent, 45)), LV_STATE_PRESSED);
  lv_obj_set_style_border_color(t.btn, C(dim(accent, 70)), 0);
  lv_obj_set_style_border_width(t.btn, border, 0);
  lv_obj_set_style_radius(t.btn, 16, 0);
  lv_obj_set_style_shadow_width(t.btn, 0, 0);
  lv_obj_set_style_pad_all(t.btn, pad, 0);
  lv_obj_set_style_pad_row(t.btn, TILE_GAP, 0);
  lv_obj_clear_flag(t.btn, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_flex_flow(t.btn, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(t.btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  t.title = label(t.btn, tf, COL_TEXT, "");
  lv_obj_set_style_text_align(t.title, LV_TEXT_ALIGN_CENTER, 0);
  t.value = label(t.btn, &lv_font_montserrat_24, 0xD2D2D2, "");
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
  for (int i = 0; i < n; i++) { ts[i]->tf = FONTS[worst]; tileLayout(*ts[i]); }
}

// Grid cell (col, row) of a cols x rows grid filling x0..W-x0, y0..H-pad.
struct Cell { int x, y, w, h; };
static Cell cell(int col, int row, int cols, int rows, int y0, int span = 1) {
  const int W = t4::width(), H = t4::height(), pad = 12, gap = 12;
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

// ------------------------------------------------------------------ status bar (top-left, small)
// Status dot, detector state, and the phone state on the right of the bar: a phone icon with "Phone" (a paired phone is
// connected), "No phone", or "Pairing mode m:ss" while the display accepts a new phone. Everything stays inside
// x = 12 .. 12 + maxW; whatever else shares the top bar (menu button, scan icon) sits to the right of it.
static const int TOPBAR_H = 46;
static const int PHONE_ICON_W = 16, PHONE_ICON_H = 26;
static const uint32_t COL_PHONE = 0x4FA8FF, COL_PAIR = 0x4FA8FF, COL_NOPHONE = 0x6E6E6E;
struct Status { lv_obj_t* dot; Slot txt; Slot phone; lv_obj_t* icon; lv_obj_t* iconBtn; int maxW, y, cy, phoneKey; };
static Status statusMake(lv_obj_t* scr, int maxW, int cy = TOPBAR_H / 2) {   // cy: centre line (the menu button's)
  Status st;
  st.maxW = maxW;
  st.cy = cy;
  st.y = cy - (TOPBAR_H - 8) / 2;
  st.phoneKey = -1;
  st.dot = box(scr, 14, cy - 7, 14, 14, COL_GREY, LV_RADIUS_CIRCLE);
  st.txt = slot(scr, 36, st.y, maxW - 24, TOPBAR_H - 8, COL_GREY, LV_ALIGN_LEFT_MID);
  st.phone = slot(scr, 36, st.y, 10, TOPBAR_H - 8, COL_NOPHONE, LV_ALIGN_LEFT_MID);
  // phone icon: an outlined handset (rounded body, home-button bar)
  st.icon = box(scr, 36, cy - PHONE_ICON_H / 2, PHONE_ICON_W, PHONE_ICON_H, 0x000000, 4);
  lv_obj_set_style_border_width(st.icon, 3, 0);
  lv_obj_set_style_border_color(st.icon, C(COL_NOPHONE), 0);
  st.iconBtn = box(st.icon, (PHONE_ICON_W - 6) / 2 - 3, PHONE_ICON_H - 3 - 6, 6, 3, COL_NOPHONE, 1);
  return st;
}
static void statusUpdate(Status& st, const View& v) {
  const bool shot = ::gShot;
  uint32_t c = (v.connected || shot) ? 0x3CE65A : (v.linkOn ? 0xFFB000 : 0x5A5A5A);
  setBg(st.dot, c);
  char det[24], shortDet[12];                        // shortDet: used when det doesn't fit next to the phone state
#if DEMO_MODE
  if (shot) snprintf(det, sizeof det, "%s", gModelTxt[0] ? gModelTxt : "R8W");
  else snprintf(det, sizeof det, "DEMO (fake alerts)");   // the demo build never talks to a detector; say so
  strlcpy(shortDet, shot ? det : "DEMO", sizeof shortDet);
#else
  snprintf(det, sizeof det, "%s%s", gModelTxt[0] ? gModelTxt : "Detector", v.mode == M_NODATA ? ": no data" : "");
  strlcpy(shortDet, v.mode == M_NODATA ? "No data" : (gModelTxt[0] ? gModelTxt : "Linked"), sizeof shortDet);
#endif
  const char* t = (v.connected || shot) ? det : (v.linkOn ? "Searching" : "Link off");
  // phone state
  const bool pair = pairingActive() && !shot;
  const bool ph = gPhone > 0 || shot;
  char pt[32];
  uint32_t pc;
  if (pair) { int s = pairingSecsLeft(); snprintf(pt, sizeof pt, "Pairing mode %d:%02d", s / 60, s % 60); pc = COL_PAIR; }
  else if (ph) { strcpy(pt, "Phone"); pc = COL_PHONE; }
  else { strcpy(pt, "No phone"); pc = COL_NOPHONE; }
  char pm[12]; piMarkText(gPv, pm, sizeof pm, cur == K_ALERT);   // "+PI" after Phone; under a radar alert "+POLICE"
  if (pm[0]) { strlcat(pt, " ", sizeof pt); strlcat(pt, pm, sizeof pt); }
  const int key = (pair ? 2 : ph ? 1 : 0) + 3 * (int)(strlen(pm) + (gPv.on && cur == K_ALERT ? 16 : 0));   // the sizer's width follows the mark
  const int avail = st.maxW - 24;                     // right of the dot
  int phoneW = st.phone.w;
  if (st.phoneKey != key) {                           // the phone group's size only changes with its state
    st.phoneKey = key;
    char sizer[40]; strlcpy(sizer, pair ? "Pairing mode 8:88" : pt, sizeof sizer);   // widest countdown, so the bar doesn't jump every second
    if (pair && pm[0]) { strlcat(sizer, " ", sizeof sizer); strlcat(sizer, pm, sizeof sizer); }
    const int maxT = avail * 62 / 100 - PHONE_ICON_W - 6;
    const lv_font_t* pf = fitOne(sizer, maxT, st.phone.h, &lv_font_montserrat_20);
    if (!pf) pf = F_MIN;
    phoneW = textW(sizer, pf) + 4;
    st.phone.w = phoneW;
    lv_obj_set_size(st.phone.box, phoneW, st.phone.h);
    lv_obj_set_pos(st.phone.box, 36 + avail - phoneW, st.y);
    lv_obj_set_pos(st.icon, 36 + avail - phoneW - 6 - PHONE_ICON_W, st.cy - PHONE_ICON_H / 2);
    setFont(st.phone.l, pf);
    lv_obj_set_user_data(st.phone.l, nullptr);
  }
  setText(st.phone.l, pt);
  setColor(st.phone.l, (gPv.on && cur == K_ALERT) ? 0x8FB6FF : pc);
  if (lv_obj_get_style_border_color(st.icon, 0).full != C(pc).full) lv_obj_set_style_border_color(st.icon, C(pc), 0);
  setBg(st.iconBtn, pc);
  show(st.icon, !pair || (millis() / 500) % 2 == 0);  // the icon blinks in pairing mode
  const int tw = avail - phoneW - 6 - PHONE_ICON_W - 14;
  if (st.txt.w != tw) { st.txt.w = tw; lv_obj_set_width(st.txt.box, tw); }
  if (t == det && !fitOne(det, tw, st.txt.h, &lv_font_montserrat_20)) t = shortDet;
  fitText(st.txt.l, t, tw, st.txt.h, &lv_font_montserrat_20);
  setColor(st.txt.l, COL_GREY);
}

// Menu button (top right of the main screens).
static const int MENUBTN_W = 96, MENUBTN_H = 64;
static void goPage(intptr_t);
static lv_obj_t* menuButton(lv_obj_t* scr, uint32_t acc, int w = MENUBTN_W, int h = MENUBTN_H) {
  lv_obj_t* mb = lv_btn_create(scr);
  lv_obj_set_size(mb, w, h);
  lv_obj_set_pos(mb, t4::width() - w - 10, 6);
  lv_obj_set_style_bg_color(mb, C(COL_TILE), 0);
  lv_obj_set_style_bg_color(mb, C(dim(acc, 45)), LV_STATE_PRESSED);
  lv_obj_set_style_border_color(mb, C(dim(acc, 70)), 0);
  lv_obj_set_style_border_width(mb, 3, 0);
  lv_obj_set_style_radius(mb, 14, 0);
  lv_obj_set_style_shadow_width(mb, 0, 0);
  lv_obj_t* ml = label(mb, &lv_font_montserrat_32, COL_TEXT, LV_SYMBOL_LIST);
  if (lv_font_montserrat_32.line_height > h - 12) lv_obj_set_style_text_font(ml, &lv_font_montserrat_24, 0);
  lv_obj_center(ml);
  return mb;
}

// ------------------------------------------------------------------ main: idle
struct Idle {
  Status st;
  lv_obj_t* boxO = nullptr;
  Slot top, big, unit, mode, sub;
  lv_obj_t* scan[14] = {};
  lv_obj_t* heart = nullptr;            // the detector's "Scan Icon": a blinking heart
  int nScan = 0;
  uint8_t left = 0, dmode = 0; bool scanIcon = false;
} I;

static void goPage(intptr_t p) { page = (Page)p; }

static void buildIdle(lv_obj_t* scr, const r8::DetSettings& d) {
  I = Idle();
  const int W = t4::width(), H = t4::height();
  const bool por = t4::portrait();
  const uint32_t acc = accentRGB(d);
  I.left = d.leftDisplay; I.dmode = d.displayMode; I.scanIcon = d.scanIcon;
  onTap(scr, "screen (menu)", goPage, PG_MENU);

  // top bar: status | scan icon | menu button
  lv_obj_t* mb = menuButton(scr, acc);
  onTap(mb, "menu button", goPage, PG_MENU);
  const int heartX = W - MENUBTN_W - 10 - 16 - 32;
  I.st = statusMake(scr, heartX - 12 - 12, 6 + MENUBTN_H / 2);
  const int barBottom = 6 + MENUBTN_H;

  // left box (square-ish), frame in the detector's colour
  int bw = 250, bh = 236, bx = 22, by = barBottom + (H - barBottom - bh) / 2;
  if (por) { bw = 320; bh = 260; bx = (W - bw) / 2; by = barBottom + 18; }
  I.boxO = box(scr, bx, by, bw, bh, 0x000000, 26);
  lv_obj_set_style_border_color(I.boxO, C(acc), 0);
  lv_obj_set_style_border_width(I.boxO, 6, 0);
  const int ix = bx + 16, iw = bw - 32;                       // inside the frame
  const bool hasTop = d.leftDisplay == r8::LD_SPEED_COMPASS && !gV1Active;
  I.top = slot(scr, ix, by + 10, iw, 40, acc);
  I.unit = slot(scr, ix, by + bh - 50, iw, 40, acc);
  if (hasTop) I.big = slot(scr, ix, by + 52, iw, bh - 104, COL_TEXT);
  else I.big = slot(scr, ix, by + 12, iw, bh - 64, COL_TEXT);

  // idle area: scan bar, or the sensitivity mode
  int ax, aw, acy;
  if (por) { ax = 20; aw = W - 40; acy = by + bh + (H - (by + bh)) / 2; }
  else { ax = bx + bw + 20; aw = W - ax - 16; acy = by + bh / 2; }
  I.mode = slot(scr, ax, acy - 40, aw, 66, acc);
  I.sub = slot(scr, ax, acy + 30, aw, 56, COL_GREY);

  // Scan Icon (detector setting): a small blinking heart in the top bar, between the status and the menu button
  {
    static lv_color_t hb[32 * 28];
    I.heart = lv_canvas_create(scr);
    lv_canvas_set_buffer(I.heart, hb, 32, 28, LV_IMG_CF_TRUE_COLOR);
    lv_canvas_fill_bg(I.heart, lv_color_black(), LV_OPA_COVER);
    lv_draw_rect_dsc_t r;
    lv_draw_rect_dsc_init(&r);
    r.bg_color = C(acc); r.bg_opa = LV_OPA_COVER; r.radius = LV_RADIUS_CIRCLE;
    lv_canvas_draw_rect(I.heart, 0, 0, 17, 17, &r);
    lv_canvas_draw_rect(I.heart, 15, 0, 17, 17, &r);
    r.radius = 0;
    lv_point_t tri[3] = {{1, 11}, {31, 11}, {16, 27}};
    lv_canvas_draw_polygon(I.heart, tri, 3, &r);
    lv_obj_set_pos(I.heart, heartX, 6 + MENUBTN_H / 2 - 14);
    lv_obj_clear_flag(I.heart, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(I.heart, LV_OBJ_FLAG_HIDDEN);
  }
  I.nScan = 14;
  int gap = 4, sw = (aw - (I.nScan - 1) * gap) / I.nScan, sh = 60;
  if (sw > 22) sw = 22;
  int sx = ax + (aw - (I.nScan * sw + (I.nScan - 1) * gap)) / 2;
  int sy = acy - sh / 2;
  for (int i = 0; i < I.nScan; i++) I.scan[i] = box(scr, sx + i * (sw + gap), sy, sw, sh, COL_UNLIT, 3);
}

static void updateIdle(const View& v, const Snap& s) {
  statusUpdate(I.st, v);
  const r8::DetSettings& d = s.det;
  const uint32_t acc = accentRGB(d);
  char big[16] = "---", top[16] = "", unit[16] = "";
  const r8::Telemetry& t = s.tel;
  const bool data = v.connected && v.mode != M_NODATA && v.mode != M_SEARCH;
  // Valentine 1: no GPS, so no speed, heading, or altitude. The box shows its battery voltage instead.
  const uint8_t leftShown = gV1Active ? (uint8_t)r8::LD_VOLTAGE : I.left;
  switch (leftShown) {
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
      if (data && t.hasSpeed) snprintf(big, sizeof big, "%d", d.kmh ? (int)lroundf(t.speed * 1.609344f) : t.speed);
      strcpy(unit, d.kmh ? "KM/H" : "MPH");
      if (I.left == r8::LD_SPEED_COMPASS) strlcpy(top, data && t.hasHeading ? t.heading.c_str() : "--", sizeof top);
  }
  slotText(I.big, big, &font_mont_b100);
  slotText(I.top, top, &font_mont_b32);
  slotText(I.unit, unit, &font_mont_b32);
  lv_obj_set_style_border_color(I.boxO, C(acc), 0);

  // idle area
  char m[24] = "", sub[48] = "";
  uint32_t mc = acc;
  bool scanOn = false;
  if (!v.linkOn) { strcpy(m, "LINK OFF"); mc = COL_GREY; strcpy(sub, "Radar Link is off (menu)"); }
  else if (!v.connected) { strcpy(m, "SEARCHING"); mc = COL_GREY; strcpy(sub, "looking for the detector"); }
  else if (v.mode == M_NODATA) { strcpy(m, "NO DATA"); mc = COL_GREY; snprintf(sub, sizeof sub, "linked, waiting  ok:%u bad:%u", (unsigned)v.pktOk, (unsigned)v.pktBad); }
  // DS1: no scanning bar on the display (the sensitivity goes there once its byte is mapped)
  else if (I.dmode == r8::DM_SCAN && !ds1Now() && !gV1Active) { scanOn = true; }
  // Time display: the detector sends no clock over Bluetooth, so the sensitivity is shown instead (Mode and Time both
  // land here)
  // DS1: its sensitivity byte isn't mapped yet (a DS1 set to Custom read as "Highway"), so nothing rather than a wrong mode
  else if (ds1Now()) { m[0] = 0; }
  // Valentine 1: no Uniden settings (scan bar, city mode) exist, so nothing instead of a Uniden default
#if DETECTOR_V1
  // Valentine 1: its sweep mode (All Bogeys, Logic, Advanced Logic), as on its own display
  else if (gV1Active) { strlcpy(m, v1::modeName(gV1Mode), sizeof m); }
#endif
  else { strlcpy(m, r8::CITY_NAMES[d.cityMode & 3], sizeof m); }
  uint32_t subC = COL_GREY;
  if (!sub[0] && pairingActive() && !::gShot) {      // pairing mode: say so where it's easy to see
    int ps = pairingSecsLeft();
    snprintf(sub, sizeof sub, "Pairing mode %d:%02d: connect the phone now", ps / 60, ps % 60);
    subC = COL_PAIR;
  }
  setColor(I.sub.l, subC);
  show(I.heart, I.scanIcon && v.connected && v.mode != M_NODATA && (millis() / 600) % 2 == 0);
  setColor(I.mode.l, mc);
  slotText(I.mode, m, &font_mont_b56, &font_mont_b32);   // bold at every size ("Advanced" too)
  slotText(I.sub, sub, &lv_font_montserrat_24, F_MIN, true);
  show(I.sub.l, sub[0] != 0);
  // scanning animation: a bright head sweeps back and forth with a fading trail, in the frame colour
  const int N = I.nScan, period = 2 * (N - 1);
  int ph = (int)((millis() / 70) % period), head = ph < N ? ph : period - ph, dir = ph < N ? 1 : -1;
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
static lv_color_t* arrowBuf = nullptr;
static const int ARROW_MAXW = 180, ARROW_MAXH = 220;
// Layout (all from the screen's own width and height): top bar | arrow on the left, band / frequency / mute state /
// signal bar to its right (portrait: frequency and bar full width below) | up to 4 alert rows | MUTE + LOCK OUT.
struct AlertUi {
  Status st;
  lv_obj_t* canvas = nullptr;
  Slot band, freq, muteTxt, unit, toast;
  lv_obj_t* seg[8] = {};
  Slot rowDir[4], rowBand[4], rowFreq[4];
  lv_obj_t* rowSeg[4][8] = {};
  lv_obj_t *btnMute = nullptr, *btnLock = nullptr, *lblMute = nullptr, *lblLock = nullptr;
  int aw = 160, ah = 200, btnH = 72, muteW = 0;
  int colX = 0, colW = 0;               // column right of the arrow; without an arrow band/freq/mute use the full width
  bool por = false, wide = false;
  int top = 0, btnY = 0, ax = 14, layRows = -1, barH = 28;
  int headY = 0, freqY = 0, headKey = -1;      // portrait: arrow row top, frequency top; band/mute placement cache
  char lastArrow = 0; uint32_t lastArrowCol = 1;
  char muteCmd[24] = "", lockCmd[32] = "";
  int lockShown = -1;
  uint32_t toastMs = 0;
} A;

static void drawArrow(char dir, uint32_t col) {
  if (!A.canvas || (dir == A.lastArrow && col == A.lastArrowCol)) return;
  A.lastArrow = dir; A.lastArrowCol = col;
  lv_canvas_fill_bg(A.canvas, lv_color_black(), LV_OPA_COVER);
  if (dir != 'F' && dir != 'R' && dir != 'S') return;
  lv_draw_rect_dsc_t r;
  lv_draw_rect_dsc_init(&r);
  r.bg_color = C(col);
  r.bg_opa = LV_OPA_COVER;
  const int w = A.aw, h = A.ah, cx = w / 2;
  if (dir == 'S') {                                          // side: double-headed horizontal arrow
    const int cy = h / 2, hw = w * 30 / 100, hh = h * 26 / 100, sh = h * 8 / 100;
    lv_point_t l[3] = {{0, (lv_coord_t)cy}, {(lv_coord_t)hw, (lv_coord_t)(cy - hh)}, {(lv_coord_t)hw, (lv_coord_t)(cy + hh)}};
    lv_point_t rr[3] = {{(lv_coord_t)(w - 1), (lv_coord_t)cy}, {(lv_coord_t)(w - 1 - hw), (lv_coord_t)(cy - hh)}, {(lv_coord_t)(w - 1 - hw), (lv_coord_t)(cy + hh)}};
    lv_canvas_draw_polygon(A.canvas, l, 3, &r);
    lv_canvas_draw_polygon(A.canvas, rr, 3, &r);
    lv_canvas_draw_rect(A.canvas, hw - 2, cy - sh, w - 2 * hw + 4, 2 * sh, &r);
    return;
  }
  const int head = h * 42 / 100, hw = w * 46 / 100, sw = w * 20 / 100;
  if (dir == 'F') {
    lv_point_t t[3] = {{(lv_coord_t)cx, 0}, {(lv_coord_t)(cx - hw), (lv_coord_t)head}, {(lv_coord_t)(cx + hw), (lv_coord_t)head}};
    lv_canvas_draw_polygon(A.canvas, t, 3, &r);
    lv_canvas_draw_rect(A.canvas, cx - sw / 2, head - 2, sw, h - head + 2, &r);
  } else {
    lv_point_t t[3] = {{(lv_coord_t)cx, (lv_coord_t)(h - 1)}, {(lv_coord_t)(cx - hw), (lv_coord_t)(h - 1 - head)}, {(lv_coord_t)(cx + hw), (lv_coord_t)(h - 1 - head)}};
    lv_canvas_draw_polygon(A.canvas, t, 3, &r);
    lv_canvas_draw_rect(A.canvas, cx - sw / 2, 0, sw, h - head + 2, &r);
  }
}

static void toast(const char* t) {
  if (!A.toast.box) return;
  slotText(A.toast, t, &lv_font_montserrat_20, F_MIN, true);
  show(A.toast.box, true);
  A.toastMs = millis();
}
// Debug notes on screen ("sent BTreqMUTE:1" ...): tester builds only. They always go to the log.
#ifndef UI_DEBUG_TOASTS
#define UI_DEBUG_TOASTS 0
#endif
// MUTE / UNMUTE flips the button straight away; the detector confirms a moment later. If it hasn't within 3 s, the
// button goes back to what the detector reports.
static uint32_t gUnlockMs = 0;      // UNLOCK tapped at: forget the remembered lock-out for this frequency
static uint32_t gDisarmMs = 0;      // DISARM tapped at (jammers): treat as disarmed for 3 s while the detector catches up
static int gMutePend = -1;          // -1 none, 1 = mute requested, 0 = unmute requested
static uint32_t gMutePendMs = 0;
static void sendCmd(intptr_t which) {
  const char* c = which == 0 ? A.muteCmd : A.lockCmd;
  if (!c[0]) return;
  queueDetectorCommand(c);
  if (!strncmp(c, "BTreqMMEM:0", 11)) gUnlockMs = millis();
  if (!strcmp(c, "BTreqMUTE:4")) { gDisarmMs = millis(); if (A.lblMute) lv_label_set_text(A.lblMute, LV_SYMBOL_MUTE " MUTE"); strcpy(A.muteCmd, "BTreqMUTE:1"); }
  else if (which == 0) {
    gMutePend = !strcmp(c, "BTreqMUTE:1") ? 1 : 0;
    gMutePendMs = millis();
    muteUser(gMutePend == 1);                // a manual mute survives Quiet Ride (core/mute_service.h)
    strcpy(A.muteCmd, gMutePend ? "BTreqMUTE:0" : "BTreqMUTE:1");
    if (A.lblMute) lv_label_set_text(A.lblMute, gMutePend ? LV_SYMBOL_VOLUME_MAX " UNMUTE" : LV_SYMBOL_MUTE " MUTE");
  }
#if UI_DEBUG_TOASTS
  char b[64];
#if UI_DETECTOR_WRITES && !DEMO_MODE
  snprintf(b, sizeof b, "sent %s", c);
#else
  snprintf(b, sizeof b, "not sent (writes off): %s", c);
#endif
  toast(b);
#endif
}

// Tap anywhere on the alert screen (outside the buttons) = MUTE. It only ever mutes: UNMUTE and LOCK OUT / UNLOCK
// stay on their own buttons, so a stray tap can't unmute or lock something out. Buttons and the menu button are
// clickable and take their own taps; everything else on the screen is not clickable, so the tap falls to the screen.
// Swipes are ignored like everywhere else (tapEvent).
static void tapMute(intptr_t) {
  if (!strcmp(A.muteCmd, "BTreqMUTE:4") || !strcmp(A.muteCmd, "BTreqMUTE:1")) sendCmd(0);   // jamming: disarm; else mute
  else toast("already muted (UNMUTE button to unmute)");
}

static lv_obj_t* bigButton(lv_obj_t* scr, int x, int y, int w, int h, lv_obj_t** lbl, const char* name, intptr_t which) {
  lv_obj_t* b = lv_btn_create(scr);
  lv_obj_set_pos(b, x, y);
  lv_obj_set_size(b, w, h);
  lv_obj_set_style_radius(b, 18, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_border_width(b, 3, 0);
  lv_obj_set_style_bg_color(b, C(0x262626), 0);
  lv_obj_set_style_bg_color(b, C(0x101010), LV_STATE_DISABLED);
  lv_obj_set_style_border_color(b, C(0x3A3A3A), LV_STATE_DISABLED);
  *lbl = label(b, &font_mont_b32, COL_TEXT, "");
  lv_obj_set_style_text_color(*lbl, C(0x505050), LV_STATE_DISABLED);
  lv_obj_center(*lbl);
  onTap(b, name, sendCmd, which);
  return b;
}

static const int ROW_H = 28;
// 8 signal segments spanning exactly x .. x + w (the rounding goes into the gaps, so both ends line up)
static void placeBar(int x, int w) {
  const int gap = 6, sw = (w - 7 * gap) / 8, extra = w - (8 * sw + 7 * gap);
  for (int i = 0; i < 8; i++) {
    lv_obj_set_x(A.seg[i], x + i * (sw + gap) + extra * i / 7);
    lv_obj_set_width(A.seg[i], sw);
  }
}
static void setSlotH(Slot& s, int h) {
  if (s.h == h) return;
  s.h = h;
  lv_obj_set_height(s.box, h);
  lv_obj_set_user_data(s.l, nullptr);                  // box changed: fit again
}
// Vertical layout for n alert rows (0 = single alert): the blocks are spread evenly over the height between the top
// bar and the buttons, so nothing crowds while the screen has room; with rows the gaps shrink (and in landscape the
// frequency drops to the 56 px font) so the rows still clear the buttons.
static void layoutAlert(int n) {
  if (A.layRows == n) return;
  A.layRows = n;
  const int avail = A.btnY - 8 - A.top, rowsH = n * ROW_H;
  int y;
  if (!A.por) {
    const int barH = A.barH;
    // with extra alert rows, give the main frequency whatever height is left over (bigger digits, no empty space)
    // single alert too: start at the big size, so it never draws small and then grows when a second slot appears
    int fh = avail - (A.band.h + A.muteTxt.h + barH + rowsH) - (n ? 5 : 4) * 8;
    if (fh > 100) fh = 100;
    if (fh < 64) fh = 64;
    setSlotH(A.freq, fh);
    const int colBlocks = A.band.h + A.freq.h + A.muteTxt.h + barH;
    int g = (avail - colBlocks - rowsH) / (n ? 5 : 4);
    if (g > 20) g = 20;
    if (g < 2) g = 2;
    const int colH = colBlocks + 3 * g;
    y = A.top + (n ? g : (avail - colH) / 2);
    const int colY = y;
    lv_obj_set_y(A.band.box, y); y += A.band.h + g;
    lv_obj_set_y(A.freq.box, y); y += A.freq.h + g;
    lv_obj_set_y(A.muteTxt.box, y); y += A.muteTxt.h + g;
    for (int i = 0; i < 8; i++) lv_obj_set_y(A.seg[i], y);
    y += barH + g;
    const int bf = A.band.h + g + A.freq.h;                // arrow centred on band + frequency
    int cy = colY + (bf - A.ah) / 2;
    if (cy < A.top) cy = A.top;
    if (A.canvas) lv_obj_set_y(A.canvas, cy);
    (void)colH;
  } else {
    const int headH = A.ah, barH = A.barH;
    const int blocks = headH + A.freq.h + barH + rowsH;
    int g = (avail - blocks) / (n ? 4 : 3);
    if (g > 36) g = 36;
    if (g < 2) g = 2;
    y = A.top + (n ? g / 2 : (avail - blocks - 2 * g) / 2);
    if (A.canvas) lv_obj_set_y(A.canvas, y);
    A.headY = y; A.headKey = -1;                         // band + mute: placeHead()
    y += headH + g;
    A.freqY = y;
    lv_obj_set_y(A.freq.box, y); y += A.freq.h + g;
    for (int i = 0; i < 8; i++) lv_obj_set_y(A.seg[i], y);
    y += barH + g;
  }
  for (int r = 0; r < 4; r++) {
    const int ry = y + r * ROW_H;
    lv_obj_set_y(A.rowDir[r].box, ry); lv_obj_set_y(A.rowBand[r].box, ry); lv_obj_set_y(A.rowFreq[r].box, ry);
    for (int i = 0; i < 8; i++) lv_obj_set_y(A.rowSeg[r][i], ry + 5);
  }
}

static void buildAlert(lv_obj_t* scr, const r8::DetSettings& d) {
  A = AlertUi();
  const int W = t4::width(), H = t4::height();
  const bool por = t4::portrait();
  onTap(scr, "screen (mute)", tapMute);
  int statusW = W - 24;
#if DEMO_MODE
  if (!::gShot) {                                      // demo alerts never end: keep the menu reachable
    lv_obj_t* mb = menuButton(scr, accentRGB(d), 80, TOPBAR_H - 6);
    lv_obj_set_pos(mb, W - 90, 3);
    onTap(mb, "menu button", goPage, PG_MENU);
    statusW = W - 90 - 12 - 12;
  }
#endif
  A.st = statusMake(scr, statusW);
  const int top = TOPBAR_H + 2;
  A.btnH = por ? 80 : 72;
  const int btnY = H - A.btnH - 8;
  A.top = top; A.btnY = btnY; A.por = por; A.ax = 14;
  // x and sizes here; the vertical positions come from layoutAlert(), which spreads the blocks over the free height
  int barX, barW, barH;
  if (por) {
    A.aw = 150; A.ah = 170;
    const int cx = A.ax + A.aw + 12, cw = W - cx - 12;
    A.colX = cx; A.colW = cw;
    A.band = slot(scr, cx, 0, cw, 64, COL_TEXT);
    A.muteTxt = slot(scr, cx, 0, cw, 56, 0xFFB000);
    A.freq = slot(scr, 12, 0, W - 24, 80, 0xFFB000);
    barX = 12; barW = W - 24; barH = 40;
  } else {
    A.aw = 160; A.ah = 170;
    const int cx = A.ax + A.aw + 14, cw = W - cx - 12;
    A.colX = cx; A.colW = cw;
    A.band = slot(scr, cx, 0, cw, 60, COL_TEXT);
    A.freq = slot(scr, cx, 0, cw, 76, 0xFFB000);
    A.muteTxt = slot(scr, cx, 0, cw, 30, 0xFFB000);
    barX = cx; barW = cw; barH = 28;
  }
  A.unit = slot(scr, 0, 0, 60, 44, 0xFFB000, LV_ALIGN_BOTTOM_LEFT);   // "ft" after a camera distance, placed in update
  if (!arrowBuf) arrowBuf = (lv_color_t*)heap_caps_malloc(ARROW_MAXW * ARROW_MAXH * sizeof(lv_color_t), MALLOC_CAP_SPIRAM);
  if (arrowBuf) {
    A.canvas = lv_canvas_create(scr);
    lv_canvas_set_buffer(A.canvas, arrowBuf, A.aw, A.ah, LV_IMG_CF_TRUE_COLOR);
    lv_obj_set_pos(A.canvas, A.ax, top);
    lv_canvas_fill_bg(A.canvas, lv_color_black(), LV_OPA_COVER);
  }
  A.barH = barH;                                       // kept: LVGL sizes are only valid after the next layout pass
  for (int i = 0; i < 8; i++) A.seg[i] = box(scr, 0, 0, 10, barH, COL_UNLIT, 4);
  placeBar(barX, barW);
  // up to 4 simultaneous alerts as smaller rows (full width, below the arrow): direction, band, frequency, mini bar
  const int rx = 12, rw = W - 24, rh = ROW_H;
  const int msw = 14, mgap = 3, miniW = 8 * (msw + mgap) - mgap, mx = rx + rw - miniW;
  const int dirW = 44, bandW = por ? 100 : 120, freqX = rx + dirW + bandW + 8, freqW = mx - 10 - freqX;
  for (int r = 0; r < 4; r++) {
    A.rowDir[r] = slot(scr, rx, 0, dirW, rh, COL_TEXT);
    A.rowBand[r] = slot(scr, rx + dirW + 4, 0, bandW, rh, COL_TEXT, LV_ALIGN_LEFT_MID);
    A.rowFreq[r] = slot(scr, freqX, 0, freqW, rh, COL_TEXT, LV_ALIGN_LEFT_MID);
    for (int i = 0; i < 8; i++) A.rowSeg[r][i] = box(scr, mx + i * (msw + mgap), 0, msw, rh - 10, COL_UNLIT, 2);
  }
  A.toast = slot(scr, 12, btnY - 52, W - 24, 48, 0xFFB000);   // brief feedback after MUTE / LOCK OUT, over the rows
  lv_obj_set_style_bg_color(A.toast.box, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(A.toast.box, LV_OPA_COVER, 0);
  show(A.toast.box, false);
  const int bw = (W - 36) / 2;
  A.btnMute = bigButton(scr, 12, btnY, bw, A.btnH, &A.lblMute, "MUTE", 0);
  A.btnLock = bigButton(scr, 24 + bw, btnY, bw, A.btnH, &A.lblLock, "LOCK OUT", 1);
  A.muteW = bw;
  layoutAlert(0);
}

static void setBtn(lv_obj_t* b, lv_obj_t* l, const char* txt, bool enabled, uint32_t border, bool active) {
  lv_obj_update_layout(b);                             // a new screen's sizes are only valid after a layout pass
  fitText(l, txt, lv_obj_get_width(b) - 44, A.btnH - 16, &font_mont_b32);
  lv_obj_center(l);
  if (enabled && lv_obj_has_state(b, LV_STATE_DISABLED)) lv_obj_clear_state(b, LV_STATE_DISABLED);
  if (!enabled && !lv_obj_has_state(b, LV_STATE_DISABLED)) lv_obj_add_state(b, LV_STATE_DISABLED);
  if (lv_obj_get_style_border_color(b, 0).full != C(border).full) lv_obj_set_style_border_color(b, C(border), 0);
  uint32_t bg = active ? dim(border, 55) : 0x262626;
  if (lv_obj_get_style_bg_color(b, 0).full != C(bg).full) lv_obj_set_style_bg_color(b, C(bg), 0);
}

// MUTE takes the whole row when there is no LOCK OUT (the button only appears when the detector can lock this out).
static void layoutButtons(bool lock) {
  if (A.lockShown == (int)lock) return;
  A.lockShown = lock;
  const int W = t4::width(), bw = (W - 36) / 2;
  show(A.btnLock, lock);
  lv_obj_set_width(A.btnMute, lock ? bw : W - 24);
  lv_obj_update_layout(A.btnMute);
  lv_obj_set_user_data(A.lblMute, nullptr);            // width changed: fit the label again
  lv_obj_center(A.lblMute);
}

// No direction arrow (camera, or a laser hit the detector sends with direction 0): band, mute state and (landscape)
// frequency and signal bar move out of the arrow's column and are centred on the full width.
static void moveSlot(Slot& s, int x, int w) {
  if (s.w == w) return;
  s.w = w;
  lv_obj_set_x(s.box, x);
  lv_obj_set_width(s.box, w);
  lv_obj_set_user_data(s.l, nullptr);                 // box changed: fit again
}
static void arrowColumn(bool arrow) {
  const bool wide = !arrow;
  if (wide == A.wide) return;
  A.wide = wide;
  const int W = t4::width(), x = wide ? 12 : A.colX, w = wide ? W - 24 : A.colW;
  moveSlot(A.band, x, w);
  moveSlot(A.muteTxt, x, w);
  if (!A.por) {
    moveSlot(A.freq, x, w);
    placeBar(x, w);
  }
  if (A.canvas) show(A.canvas, arrow);
}

// Portrait: band (and the mute state, when there is one) centred beside the arrow; with no arrow they sit right
// above the frequency instead, so the text block stays together.
static void placeHead(bool mute) {
  if (!A.por) return;
  const int key = (A.wide ? 2 : 0) | (mute ? 1 : 0);
  if (A.headKey == key) return;
  A.headKey = key;
  const int bm = A.band.h + (mute ? 4 + A.muteTxt.h : 0);
  const int y = A.wide ? A.freqY - 8 - bm : A.headY + (A.ah - bm) / 2;
  lv_obj_set_y(A.band.box, y);
  lv_obj_set_y(A.muteTxt.box, y + A.band.h + 4);
}

static void showRows(int n) {
  for (int r = 0; r < 4; r++) {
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
    layoutAlert(0);
    const char* k = v.camKind == "SPEEDCAM" ? "SPEED CAM" : v.camKind == "REDLIGHT" ? "RED LIGHT" : "CAMERA";
    setColor(A.band.l, arrowRGB(d, r8::BG_GATSO, 'F'));
    slotText(A.band, k, &font_mont_b56);
    char b[16] = "";
    if (v.camDist >= 0) snprintf(b, sizeof b, "%d", v.camDist);
    // distance centred with "ft" on its baseline, right after it: fit the number leaving room for the unit
    const int ftW = textW("ft", &font_mont_b32) + 8;
    const lv_font_t* nf = fitText(A.freq.l, b, A.freq.w - 2 * ftW, A.freq.h, &font_mont_b100);
    setColor(A.freq.l, COL_TEXT);
    slotText(A.unit, v.camDist >= 0 ? "ft" : "", &font_mont_b32);
    lv_obj_update_layout(lv_obj_get_screen(A.freq.l));   // whole screen: a fresh screen has no positions yet, and "ft"
    lv_obj_align_to(A.unit.box, A.freq.l, LV_ALIGN_OUT_RIGHT_BOTTOM, 6, font_mont_b32.base_line - nf->base_line);
    show(A.unit.box, v.camDist >= 0);
    char lim[24] = "";
    if (v.camLimit > 0) snprintf(lim, sizeof lim, "LIMIT %d", v.camLimit);
    setColor(A.muteTxt.l, COL_TEXT);
    slotText(A.muteTxt, lim, &lv_font_montserrat_28);
    placeHead(lim[0] != 0);
    drawArrow(0, 0);
    for (int i = 0; i < 8; i++) show(A.seg[i], false);
    showRows(0);
    strcpy(A.muteCmd, "BTreqMUTE:1"); A.lockCmd[0] = 0;
    layoutButtons(false);
    setBtn(A.btnMute, A.lblMute, LV_SYMBOL_MUTE " MUTE", true, acc, false);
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
  drawArrow(a.dir, arrowC);
  arrowColumn(a.dir == 'F' || a.dir == 'R' || a.dir == 'S');
  std::string bn = r8::prettyBand(a.band);
  if (bg == r8::BG_GATSO) bn = "GATSO " + a.band;
  setColor(A.band.l, bandC);
  slotText(A.band, bn.c_str(), &font_mont_b56);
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
  setColor(A.muteTxt.l, jamming ? 0xFF3B30 : lockedOut ? 0x9A9A9A : v1Look() ? V1_RED : 0xFFB000);
  slotText(A.muteTxt, st, &lv_font_montserrat_28, F_MIN, true);
  placeHead(st[0] != 0);
  char f[24] = "";
  if (a.hasFreq) snprintf(f, sizeof f, "%.3f", a.freqGhz);
  static const char* const guns[20] = {"Generic laser", "LTI 20/20", "Stalker", "RIEGL", "Laser Ally", "Kustom", "Atlanta",
      "Laveg", "SL700", "SCS-102", "TraffiPat", "Truspeed S", "Stealth", "TruCam", "XLR", "DragonEye",
      "DragonEye", "PoliScan", "Traffistar S350", "Vitronic PoliScan"};
  // Laser: field 5 is a gun ID (names as listed in AegisX86/UnidenR8wlink PROTOCOL.md), shown
  // when the detector's Laser Gun ID setting is on. The R8W's laser test sends ID 1.
  if (bg == r8::BG_LASER && d.laserGunId && a.laserId >= 0 && a.laserId < 20) strlcpy(f, guns[a.laserId], sizeof f);
  const uint32_t fc = v1Look() ? V1_RED : 0xFFB000;                 // frequency: amber, or V1 red
  setColor(A.freq.l, lockedOut ? LOCK_GREY : muted ? (v1Look() ? dim(fc, 55) : 0x8C6A00) : fc);
  slotText(A.freq, f, &font_mont_b100);                  // digits use the 100 px font; gun names fall to 56 / 48 / 32
  for (int i = 0; i < 8; i++) {
    show(A.seg[i], true);
    setBg(A.seg[i], i >= a.strength ? COL_UNLIT : lockedOut ? 0x555555 : muted ? dim(segRGB(i), 45) : segRGB(i));
  }
  // rows: the OTHER alerts only (up to 4). The main alert is shown big above and never repeated below, so one
  // Ka ahead never looks like two.
  const int n = (int)s.alerts.alerts.size();
  int others[4]; int nr = 0;
  for (int k = 0; k < n && nr < 4; k++) if (k != p) others[nr++] = k;
  layoutAlert(nr);
  showRows(nr);
  for (int r = 0; r < nr; r++) {
    const r8::Alert& x = s.alerts.alerts[others[r]];
    const r8::BandGrp xg = r8::bandGroup(x.band);
    char t[16];
    if (x.hasFreq) snprintf(t, sizeof t, "%.3f", x.freqGhz); else t[0] = 0;
    const bool xl = x.muteVal == 3 || x.muteVal == 4;               // locked out: grey row
    const uint32_t rc = xl ? LOCK_GREY : 0xC8C8C8;
    setColor(A.rowDir[r].l, xl ? LOCK_GREY : 0xC8C8C8);
    setColor(A.rowBand[r].l, rc);
    setColor(A.rowFreq[r].l, rc);
    slotText(A.rowDir[r], dirSym(x.dir), &lv_font_montserrat_24);
    slotText(A.rowBand[r], r8::prettyBand(x.band).c_str(), &lv_font_montserrat_24);
    slotText(A.rowFreq[r], t, &lv_font_montserrat_24);
    for (int i = 0; i < 8; i++) setBg(A.rowSeg[r][i], i >= x.strength ? COL_UNLIT : xl ? 0x555555 : segRGB(i));
  }
  // MUTE / UNMUTE and LOCK OUT / UNLOCK
  bool isMuted = muteObserve(a, jam);      // a manual mute survives Quiet Ride (core/mute_service.h)
  if (gMutePend >= 0) {
    if ((gMutePend == 1) == isMuted || millis() - gMutePendMs > 8000) gMutePend = -1;   // confirmed, or gave up (8 s: a laser burst can pause longer than 3 s)
    else isMuted = gMutePend == 1;
  }
  strcpy(A.muteCmd, isMuted ? "BTreqMUTE:0" : "BTreqMUTE:1");
  // LOCK OUT only where the detector can actually do it (X/K; Ka and MRCD only with Mute Memory = X,K,Ka; never
  // laser or Gatso; needs GPS). UNLOCK whenever the alert is already in mute memory.
  const bool locked = a.muteVal == 3 || a.muteVal == 4;
  const bool lockable = !gV1Active && (locked || r8::canLockOut(d, a.band));   // a Valentine 1 has no lock-out
  std::string code = lockable ? r8::lockoutCode(a.band, a.freqStr) : std::string();
  if (!code.empty()) snprintf(A.lockCmd, sizeof A.lockCmd, "BTreqMMEM:%d,%s", locked ? 0 : 1, code.c_str());
  else A.lockCmd[0] = 0;
  if (jam) {
    // Jammers: DISARM while they're jamming (the whole screen disarms too), then MUTE for every later press.
    if (jamming) strcpy(A.muteCmd, "BTreqMUTE:4");
    A.lockCmd[0] = 0;                              // no RE-ARM on the display: re-arm on the detector or in the app
    layoutButtons(false);
    if (jamming) setBtn(A.btnMute, A.lblMute, "DISARM", true, 0xFF3B30, false);
    else setBtn(A.btnMute, A.lblMute, isMuted ? LV_SYMBOL_VOLUME_MAX " UNMUTE" : LV_SYMBOL_MUTE " MUTE", true, acc, isMuted);
    return;
  }
  layoutButtons(!code.empty());
  setBtn(A.btnMute, A.lblMute, isMuted ? LV_SYMBOL_VOLUME_MAX " UNMUTE" : LV_SYMBOL_MUTE " MUTE", true, acc, isMuted);
  setBtn(A.btnLock, A.lblLock, locked ? "UNLOCK" : "LOCK OUT", true, acc, false);   // same style both ways
}

// ------------------------------------------------------------------ menu
static Tile mOrient, mColors, mLink, mDiag, mPair, mForget, mDet, mUpd;
static char gWifiSsid[40] = "", gWifiPass[72] = "";   // home Wi-Fi for software updates (prefs "ssid"/"pass", as on the CYD)
static void openUpdate(intptr_t);           // Software Update page (below)
static uint32_t brightSaveAt = 0;
static lv_obj_t *mSlider = nullptr, *mBrightVal = nullptr;

static const char* orientName(t4::Orient o) {
  static const char* const n[4] = {"Landscape", "Landscape flipped", "Portrait", "Portrait flipped"};
  return n[o & 3];
}
static void savePrefs() {
  prefs.putUChar("orient", (uint8_t)gOrient);
  prefs.putBool("hud", gHud);
  prefs.putUChar("colsrc", (uint8_t)gColSrc);
  prefs.putUChar("frame", (uint8_t)gFrameCol);
}
static void toggleLink(intptr_t) { setLinkEnabled(!gLinkEnabled); }
// "Pair phone": pairing mode for 2 minutes, then back to the main screen, where the status bar counts down.
static void startPairing(intptr_t) { pairingOpen(PAIR_MENU_MS, "menu"); page = PG_MAIN; }

static void sliderEvent(lv_event_t* e) {
  lv_obj_t* s = lv_event_get_target(e);
  int v = lv_slider_get_value(s);
  if (lv_event_get_code(e) == LV_EVENT_VALUE_CHANGED) {
    gBrightPct = v; applyBrightness();
    char b[8]; snprintf(b, sizeof b, "%d%%", v); setText(mBrightVal, b);
    brightSaveAt = millis() + 800;            // saved once the finger stops (see loop), survives restarts
  }
}

// Page title, top left, one line in the largest font that fits the width it is given.
static Slot pageTitle(lv_obj_t* scr, const char* t, uint32_t acc, int w, int y = 6, int h = 50) {
  Slot s = slot(scr, 16, y, w, h, acc, LV_ALIGN_LEFT_MID);
  slotText(s, t, &font_mont_b32, &lv_font_montserrat_20);
  return s;
}
// BACK / EXIT: a tile with the bigger, bold title and the full accent frame.
static Tile backTile(lv_obj_t* scr, Cell c, const char* t, uint32_t acc, Page to, const lv_font_t* f = &font_mont_b32) {
  Tile bk = tile(scr, c.x, c.y, c.w, c.h, t, acc, f, false);
  lv_obj_set_style_border_color(bk.btn, C(acc), 0);
  onTap(bk.btn, t, goPage, to);
  return bk;
}

static void buildMenu(lv_obj_t* scr, const r8::DetSettings& d) {
  const int W = t4::width();
  const bool por = t4::portrait();
  const uint32_t acc = accentRGB(d);
  pageTitle(scr, "MENU", acc, W - 32);
  // brightness: label, slider, value (portrait: slider on its own line)
  const int by = 64;
  Slot bl = slot(scr, 16, by, por ? W - 140 : 190, 40, COL_TEXT, LV_ALIGN_LEFT_MID);
  slotText(bl, "Brightness", &lv_font_montserrat_28);
  Slot bv = slot(scr, W - 116, by, 100, 40, acc, LV_ALIGN_RIGHT_MID);
  mBrightVal = bv.l;
  char b[8]; snprintf(b, sizeof b, "%d%%", gBrightPct);
  setFont(mBrightVal, &lv_font_montserrat_28);
  lv_label_set_text(mBrightVal, b);
  mSlider = lv_slider_create(scr);
  lv_slider_set_range(mSlider, 5, 100);
  lv_slider_set_value(mSlider, gBrightPct, LV_ANIM_OFF);
  if (por) { lv_obj_set_pos(mSlider, 36, by + 58); lv_obj_set_size(mSlider, W - 72, 24); }
  else { lv_obj_set_pos(mSlider, 230, by + 8); lv_obj_set_size(mSlider, W - 230 - 150, 24); }
  lv_obj_set_ext_click_area(mSlider, 24);
  lv_obj_set_style_bg_color(mSlider, C(acc), LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(mSlider, C(COL_TEXT), LV_PART_KNOB);
  lv_obj_set_style_pad_all(mSlider, 12, LV_PART_KNOB);
  lv_obj_add_event_cb(mSlider, sliderEvent, LV_EVENT_VALUE_CHANGED, nullptr);
  // tiles: landscape 3 columns x 3 rows (Detector | Software Update | EXIT on the last row), portrait 2 x 5 with EXIT
  // across the last row
  const int y0 = por ? by + 104 : by + 56;
  const int cols = por ? 2 : 3, rows = por ? 5 : 3;
  auto at = [&](int i) { return cell(i % cols, i / cols, cols, rows, y0); };
  Cell c;
  c = at(0); mOrient = tile(scr, c.x, c.y, c.w, c.h, "Orientation", acc); onTap(mOrient.btn, "Orientation", goPage, PG_ORIENT);
#if THEME_GFX
  c = at(1); mColors = tile(scr, c.x, c.y, c.w, c.h, thMenuTitle(), acc); onTap(mColors.btn, "Colors", goPage, PG_COLORS);
#else
  c = at(1); mColors = tile(scr, c.x, c.y, c.w, c.h, "Colors", acc); onTap(mColors.btn, "Colors", goPage, PG_COLORS);
#endif
  c = at(2); mLink = tile(scr, c.x, c.y, c.w, c.h, "Radar Link", acc); onTap(mLink.btn, "Radar Link", toggleLink);
  c = at(por ? 4 : 3); mPair = tile(scr, c.x, c.y, c.w, c.h, "Pair phone", acc); onTap(mPair.btn, "Pair phone", startPairing);
  c = at(por ? 5 : 4); mForget = tile(scr, c.x, c.y, c.w, c.h, "Forget phones", acc); onTap(mForget.btn, "Forget phones", goPage, PG_FORGET);
  c = at(por ? 3 : 5); mDiag = tile(scr, c.x, c.y, c.w, c.h, "Diagnostics", acc); onTap(mDiag.btn, "Diagnostics", goPage, PG_DIAG);
  c = por ? at(6) : cell(0, 2, cols, rows, y0); mDet = tile(scr, c.x, c.y, c.w, c.h, "Detector", acc);
  onTap(mDet.btn, "Detector", goPage, PG_FINDDET);
  c = por ? at(7) : cell(1, 2, cols, rows, y0); mUpd = tile(scr, c.x, c.y, c.w, c.h, "Update", acc);   // Software Update (short: one title size for all)
  onTap(mUpd.btn, "Software Update", openUpdate);
  Tile* const ts[] = {&mOrient, &mColors, &mLink, &mDiag, &mPair, &mForget, &mDet, &mUpd};
  uniformTitles(ts, 8);
  backTile(scr, por ? cell(0, rows - 1, cols, rows, y0, cols) : cell(2, 2, cols, rows, y0), "EXIT", acc, PG_MAIN, &font_mont_b56);
}
static void updateMenu(const View& v) {
  tileValue(mDet, v.connected && gModelTxt[0] ? gModelTxt : "Find new");
  tileValue(mOrient, (String(orientName(gOrient)) + (gHud ? " + HUD" : "")).c_str());
#if THEME_GFX
  tileValue(mColors, thMenuValue());
#else
  tileValue(mColors, gColSrc ? "Display only" : "Match detector");
#endif
  tileValue(mLink, !gLinkEnabled ? "OFF" : (v.connected ? "ON - linked" : "ON - searching"));
  char b[32];
  if (v.connected && v.hasVolt) snprintf(b, sizeof b, "%.1fV", v.volt); else strcpy(b, "log, counters");
  tileValue(mDiag, b);
  if (pairingActive()) { int s = pairingSecsLeft(); snprintf(b, sizeof b, "ON %d:%02d", s / 60, s % 60); }
  else strcpy(b, "2 minutes");
  tileValue(mPair, b);
  if (gPhoneBonds >= 0) snprintf(b, sizeof b, "%d paired", (int)gPhoneBonds); else strcpy(b, "");
  tileValue(mForget, b);
  tileValue(mUpd, gWifiSsid[0] ? gWifiSsid : "set up Wi-Fi");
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
  const int W = t4::width(), H = t4::height();
  const uint32_t acc = accentRGB(d);
  pageTitle(scr, "FORGET PHONES?", acc, W - 32);
  lv_obj_t* l = label(scr, &lv_font_montserrat_28, COL_TEXT,
      "Every phone paired with this display is removed. To use a phone again, open Pair phone in this menu, "
      "then remove the \"@Display\" entry from the phone's Bluetooth list and connect again. The detector stays paired.");
  lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(l, W - 32);
  lv_obj_set_pos(l, 16, 66);
  if (H < 500) lv_obj_set_style_text_font(l, &lv_font_montserrat_24, 0);
  const int y0 = H - 12 - 120;
  Cell a = cell(0, 0, 2, 1, y0), b = cell(1, 0, 2, 1, y0);
  Tile f = tile(scr, a.x, a.y, a.w, a.h, "Forget", 0xFF3B30, &font_mont_b32, false);
  lv_obj_set_style_border_color(f.btn, C(0xFF3B30), 0);
  onTap(f.btn, "Forget phones (confirm)", forgetPhones);
  backTile(scr, b, "Cancel", acc, PG_MENU);
}

// ------------------------------------------------------------------ detector picker (no restart)
// Lists every Uniden the display can see. Tap one to switch to it. A detector paired with the display before links
// straight away; a new one must be in BT pairing mode. The list and status update live.
static int pLayN = -1;   // tile count the picker is laid out for
static const int PT_MAX = 6;   // picker tiles: up to 6 detectors (2 x 3 portrait, 3 x 2 landscape)
static Tile pT[PT_MAX]; static char pAddr[PT_MAX][18]; static char pName[PT_MAX][20]; static uint8_t pType[PT_MAX]; static lv_obj_t* pStatus = nullptr;
static uint32_t pOpenMs = 0;
static void pickSlot(intptr_t k) {
#if DEMO_MODE
  toast("demo build: no detector"); (void)k;
#else
  if (k < 0 || k >= PT_MAX || !pAddr[k][0]) return;
  { bool linked; { Guard gd; linked = g.connected; }
    if (linked && !strcasecmp(pAddr[k], gSavedAddr.c_str())) { toast("already connected"); return; } }
  { Guard gd;
    // default: the tile's own detector (the linked one isn't in the scan list, it doesn't advertise)
    strlcpy(gPickAddr, pAddr[k], sizeof gPickAddr); strlcpy(gPickName, pName[k], sizeof gPickName); gPickType = pType[k];
    for (int i = 0; i < gPickN; i++) if (!strcasecmp(gPick[i].addr, pAddr[k])) {
      strlcpy(gPickAddr, gPick[i].addr, sizeof gPickAddr); strlcpy(gPickName, gPick[i].name, sizeof gPickName);
      gPickType = gPick[i].type; } }
  char pa[sizeof gPickAddr], pn[sizeof gPickName];
  { Guard gd; strlcpy(pa, gPickAddr, sizeof pa); strlcpy(pn, gPickName, sizeof pn); }
  if (!pa[0]) return;
  if (!strchr(pn, '@')) { std::string rn = detNameFor(pa);       // takes the lock itself, so not inside the Guard
    if (!rn.empty()) { strlcpy(pn, rn.c_str(), sizeof pn); Guard gd; strlcpy(gPickName, pn, sizeof gPickName); } }   // the BLE task copies the pick under the same lock
  gPickState = 1; gPickGo = true;
  dlog("[ui] picked detector %s", pn);
#endif
}
static void buildFindDet(lv_obj_t* scr, const r8::DetSettings& d) {
  const int W = t4::width();
  const uint32_t acc = accentRGB(d);
  pageTitle(scr, "DETECTOR", acc, W - 32);
  pStatus = label(scr, &lv_font_montserrat_24, COL_TEXT, "Looking for detectors...");
  lv_label_set_long_mode(pStatus, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(pStatus, W - 32);
  lv_obj_set_pos(pStatus, 16, 62);
  const int y0 = 128;
  for (int k = 0; k < PT_MAX; k++) {
    Cell c = cell(k % 2, k / 2, 2, 3, y0);
    pT[k] = tile(scr, c.x, c.y, c.w, c.h, "", acc, &font_mont_b32, true);
    onTap(pT[k].btn, "Pick detector", pickSlot, k);
    pAddr[k][0] = 0;
    lv_obj_add_flag(pT[k].btn, LV_OBJ_FLAG_HIDDEN);
  }
  backTile(scr, cell(0, 2, 2, 3, y0, 2), "Back", acc, PG_MENU);
  if (cur != K_FINDDET) pOpenMs = millis();      // a color rebuild of the open page keeps the tile order
  pLayN = -1;
#if !DEMO_MODE
  if (gPickState == 2 || gPickState == 3) gPickState = 0;
#endif
}
// Tiles use the space they have: one detector fills the whole area above Back, two split it (stacked in portrait,
// side by side in landscape), three or four make a 2 x 2 grid (a fourth fills the empty cell, nothing resizes). Most people have one detector.
static void pickLayout(int m) {
  if (m == pLayN) return;
  pLayN = m;
  const int y0 = 128, gap = 12;
  const Cell a = cell(0, 0, 1, 3, y0), back = cell(0, 2, 2, 3, y0, 2);
  const int x = a.x, w = a.w, top = y0, hAll = back.y - gap - top;
  for (int k = 0; k < PT_MAX; k++) {
    int tx = x, ty = top, tw = w, th = hAll;
    if (m == 2) {
      if (t4::portrait()) { th = (hAll - gap) / 2; ty = top + k * (th + gap); }
      else { tw = (w - gap) / 2; tx = x + k * (tw + gap); }
    } else if (m <= 4) {
      tw = (w - gap) / 2; th = (hAll - gap) / 2; tx = x + (k % 2) * (tw + gap); ty = top + (k / 2) * (th + gap);
    } else {                                           // five or six: 2 x 3 in portrait, 3 x 2 in landscape
      const int cols = t4::portrait() ? 2 : 3, rows = t4::portrait() ? 3 : 2;
      tw = (w - (cols - 1) * gap) / cols; th = (hAll - (rows - 1) * gap) / rows;
      tx = x + (k % cols) * (tw + gap); ty = top + (k / cols) * (th + gap);
    }
    lv_obj_set_pos(pT[k].btn, tx, ty);
    lv_obj_set_size(pT[k].btn, tw, th);
    pT[k].iw = tw - 2 * (10 + 3); pT[k].ih = th - 2 * (10 + 3);
    pT[k].tf = m <= 1 ? &font_mont_b100 : m == 2 ? &font_mont_b56 : &font_mont_b32;   // b32 also fits the 6-tile grid
    tileLayout(pT[k]);
  }
}
static void updateFindDet() {
#if !DEMO_MODE
  PickDet l[7]; int n; bool linked;
  { Guard gd; n = gPickN; memcpy(l, gPick, sizeof gPick); linked = g.connected; }
  // Stable order: the current detector first, then others in the order they were first seen. A tile never moves or
  // disappears while the page is open; a detector that goes quiet shows "not seen" instead.
  static char ord[PT_MAX][18]; static char ordName[PT_MAX][20]; static int no = 0; static uint32_t ordFor = 0;
  if (ordFor != pOpenMs) { ordFor = pOpenMs; no = 0;
    if (!gSavedAddr.empty()) { { std::string rn = detNameFor(gSavedAddr.c_str());               // switched off or not linked yet: remembered name
        const char* nm = !rn.empty() ? rn.c_str() : gDetName.find('@') != std::string::npos ? gDetName.c_str()
                       : gModelTxt[0] ? gModelTxt : "";
        // No known name: no tile. A generic "Detector" tile can't tell the user which detector it is (Ariel's rule).
        if (nm[0]) { strlcpy(ordName[no], nm, 20); strlcpy(ord[no++], gSavedAddr.c_str(), 18); } } } }
  // Order: the current detector first. The others are collected for the first 3 s after the page opens,
  // then placed once: detectors paired before, most recently used first, then new ones (in pairing mode first), then
  // by name. After that a detector found later goes into the next free spot. Tiles never move while the page is open.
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
    // Bond and recency looked up once per detector (not inside the sort): fewer bond-store reads from the UI task.
    bool bnd[7] = {}; int rec[7] = {};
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
    // Full: a detector in pairing mode (someone wants to pair it now) takes the last slot of one that isn't the current
    // detector and isn't in pairing mode itself, so it can't be hidden behind four others.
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
    const bool isV1 = v1Name(e.name);
    if (isV1) { std::string ln = v1::lower(e.name);                   // "V1G2xxxx" -> "V1 Gen2"; an older V1 -> "V1"
      strlcpy(t, ln.find("v1g2") != std::string::npos || ln.find("gen2") != std::string::npos ? "V1 Gen2" : "V1", sizeof t); }
    const bool cur = !strcasecmp(e.addr, gSavedAddr.c_str());
    bool known = false;
    for (int b = 0; b < NimBLEDevice::getNumBonds() && !known; b++)
      known = !strcasecmp(NimBLEDevice::getBondedAddress(b).toString().c_str(), e.addr);
    char v[48];
    if (cur && linked) snprintf(v, sizeof v, "connected");
    else if (cur) snprintf(v, sizeof v, "selected, connecting");
    else if (millis() - e.seen > 45000) snprintf(v, sizeof v, "not seen lately");
    else if (isV1) snprintf(v, sizeof v, "tap to connect");          // a Valentine 1 needs no pairing
    else if (e.pairing) snprintf(v, sizeof v, "in pairing mode");
    else if (known) snprintf(v, sizeof v, "paired before");
    else snprintf(v, sizeof v, "needs BT pairing mode");
    if (strcmp(pT[k].t, t)) { strlcpy(pT[k].t, t, sizeof pT[k].t); tileLayout(pT[k]); }
    tileValue(pT[k], v);
    lv_obj_set_style_border_width(pT[k].btn, cur ? 5 : 3, 0);
    lv_obj_clear_flag(pT[k].btn, LV_OBJ_FLAG_HIDDEN);
  }
  char st[120]; char nm[20]; strlcpy(nm, gPickName, sizeof nm); char* at = strchr(nm, '@'); if (at) *at = 0;
  if (gPickState == 1) snprintf(st, sizeof st, "Connecting to %s...", nm);
  else if (gPickState == 3) snprintf(st, sizeof st, "%s didn't accept pairing. Turn on BT Pairing on the %s (it keeps trying).", nm, nm);
  else if (gPickState == 2) snprintf(st, sizeof st, "Connected to %s.", nm);
  else if (!m) snprintf(st, sizeof st, "Looking for detectors... (%us)", (unsigned)((millis() - pOpenMs) / 1000));
  else snprintf(st, sizeof st, "Tap a detector to switch. A new one needs BT pairing mode on.");
  if (strcmp(lv_label_get_text(pStatus), st)) {
    // The text sits above the tiles (y 62 to 122): if it wraps to more lines than fit, use a smaller font instead of
    // running under the first tile (seen in portrait with a three-line message).
    lv_label_set_text(pStatus, st);
    static const lv_font_t* const fs[] = {&lv_font_montserrat_24, &lv_font_montserrat_20, &lv_font_montserrat_16};
    for (const lv_font_t* f : fs) {
      lv_obj_set_style_text_font(pStatus, f, 0);
      lv_obj_update_layout(pStatus);
      if (lv_obj_get_height(pStatus) <= 128 - 62 - 6) break;
    }
  }
#endif
}
// ------------------------------------------------------------------ orientation page
static Tile oT[5];
static void applyOrient() {
  t4::setOrientation(gOrient, gHud);
  savePrefs();
  // Keep the CYD "layout" key in step (0 normal, 1 flip, 2 HUD, 3 HUD flip) for landscape choices.
  if (gOrient == t4::O_LAND || gOrient == t4::O_LAND_FLIP) {
    gLayout = (gOrient == t4::O_LAND_FLIP ? 1 : 0) + (gHud ? 2 : 0);
    prefs.putUChar("layout", (uint8_t)gLayout);
  }
  rebuild = true;
}
static void pickOrient(intptr_t o) { gOrient = (t4::Orient)o; applyOrient(); dlog("[ui] orientation: %s", orientName(gOrient)); }
static void toggleHud(intptr_t) { gHud = !gHud; applyOrient(); dlog("[ui] HUD mirror %s", gHud ? "on" : "off"); }
static void setLayout(int ly) {            // "!set layout N" (CYD meaning): 0 normal, 1 flip, 2 HUD, 3 HUD flip
  gOrient = (ly == 1 || ly == 3) ? t4::O_LAND_FLIP : t4::O_LAND;
  gHud = ly >= 2;
  applyOrient();
}

static void buildOrient(lv_obj_t* scr, const r8::DetSettings& d) {
  const uint32_t acc = accentRGB(d);
  pageTitle(scr, "ORIENTATION", acc, t4::width() - 32);
  const int y0 = 66;
  // landscape: 2 x 3. portrait: one full-width row per orientation (room for "Landscape flipped" in a big font),
  // then HUD mirror | BACK.
  const bool por = t4::portrait();
  auto at = [&](int i) { return por ? (i < 4 ? cell(0, i, 1, 5, y0) : cell(i - 4, 4, 2, 5, y0)) : cell(i % 2, i / 2, 2, 3, y0); };
  for (int i = 0; i < 4; i++) {
    Cell c = at(i);
    oT[i] = tile(scr, c.x, c.y, c.w, c.h, orientName((t4::Orient)i), acc);
    onTap(oT[i].btn, orientName((t4::Orient)i), pickOrient, i);
  }
  Cell c = at(4);
  oT[4] = tile(scr, c.x, c.y, c.w, c.h, "HUD mirror", acc);
  onTap(oT[4].btn, "HUD mirror", toggleHud);
  Tile* const ts[] = {&oT[0], &oT[1], &oT[2], &oT[3], &oT[4]};
  uniformTitles(ts, 5);
  backTile(scr, at(5), "BACK", acc, PG_MENU);
}
static void updateOrient(const r8::DetSettings& d) {
  const uint32_t acc = accentRGB(d);
  for (int i = 0; i < 4; i++) {
    tileValue(oT[i], gOrient == i ? "current" : "");
    lv_obj_set_style_bg_color(oT[i].btn, C(gOrient == i ? dim(acc, 40) : COL_TILE), 0);
  }
  tileValue(oT[4], gHud ? "ON" : "OFF");
}

// ------------------------------------------------------------------ colours page
static Tile cT[9];
static const r8::BandGrp kColBands[6] = {r8::BG_X, r8::BG_K, r8::BG_KA, r8::BG_MRCD, r8::BG_GATSO, r8::BG_LASER};
static const char* const kColNames[6] = {"X", "K", "Ka", "MRCD", "Gatso", "Laser"};
static void toggleColSrc(intptr_t) { gColSrc = !gColSrc; savePrefs(); rebuild = true;   // switch colors instantly
  dlog("[ui] colors: %s", gColSrc ? "manual" : "match detector"); }
// Tapping Display or a band while the colors follow the detector switches to Manual first (it used to do nothing,
// which looked broken), then steps that colour.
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
// (Settings1 byte 53, BTreqSETC:53=n, verified on an R8W); the display follows when the settings are read back. Without
// a linked detector, or in Manual mode, it changes only the display's own color.
static void cycleFrame(intptr_t) {
  bool linked; r8::DetSettings d;
  { Guard gd; linked = g.connected; d = g.det; }
  if (!gColSrc && linked && d.valid) {
    int next = (d.bgColor + 1) % 8;
    ::queueDetectorSetting(53, next);
    { Guard gd; g.det.bgColor = (uint8_t)next; g.detSeq++; }   // show it now; the settings read-back confirms it
    char b[48]; snprintf(b, sizeof b, "detector color -> %s", r8::BG_NAMES[next]); toast(b);
    return;
  }
  if (!gColSrc) { toast(linked ? "reading detector settings..." : "detector not connected"); return; }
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
  pageTitle(scr, "COLORS", acc, t4::width() - 32);
  const int y0 = 66;
  Cell c = cell(0, 0, 3, 3, y0);
  cT[0] = tile(scr, c.x, c.y, c.w, c.h, "Colors from", acc); onTap(cT[0].btn, "Color source", toggleColSrc);
  c = cell(1, 0, 3, 3, y0);
  cT[1] = tile(scr, c.x, c.y, c.w, c.h, "Display", acc); onTap(cT[1].btn, "Display color", cycleFrame);
  for (int i = 0; i < 6; i++) {
    c = cell((i + 2) % 3, (i + 2) / 3, 3, 3, y0);
    cT[2 + i] = tile(scr, c.x, c.y, c.w, c.h, kColNames[i], acc);
    onTap(cT[2 + i].btn, kColNames[i], cycleBand, i);
  }
  Tile* const ts[] = {&cT[0], &cT[1], &cT[2], &cT[3], &cT[4], &cT[5], &cT[6], &cT[7]};
  uniformTitles(ts, 8);
  backTile(scr, cell(2, 2, 3, 3, y0), "BACK", acc, PG_MENU);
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
// Landscape: title | Wi-Fi log | BACK on one row. Portrait: the title gets its own row, the two buttons go below it.
// The counters are packed item by item into lines that fit the width; the log takes the rest of the screen, each
// line cut to the width (no wrapping) and as many lines as fit.
static lv_obj_t *dInfo = nullptr, *dLog = nullptr;
static int dLogY = 0;
static Tile dWifi;
static uint32_t dSeq = 0xFFFFFFFF, dMs = 0;
static void toggleWifi(intptr_t) { if (dg::wifiOn) dg::wifiStop(); else dg::wifiStart(prefs); dSeq = 0xFFFFFFFF; }
static void buildDiag(lv_obj_t* scr, const r8::DetSettings& d) {
  const int W = t4::width(), H = t4::height();
  const bool por = t4::portrait();
  const uint32_t acc = accentRGB(d);
  const int bw = 150, bh = 80;
  const int btnY = por ? 60 : 8;
  if (por) pageTitle(scr, "DIAGNOSTICS", acc, W - 32);
  else pageTitle(scr, "DIAGNOSTICS", acc, W - 16 - 2 * bw - 12 - 12 - 12, btnY, bh);   // centred on the button row
  Tile bk = tile(scr, W - 12 - bw, btnY, bw, bh, "BACK", acc, &font_mont_b32, false);
  lv_obj_set_style_border_color(bk.btn, C(acc), 0);
  onTap(bk.btn, "BACK", goPage, PG_MENU);
  dWifi = tile(scr, W - 12 - bw - 12 - bw, btnY, bw, bh, "Wi-Fi log", acc, &lv_font_montserrat_24);
  onTap(dWifi.btn, "Wi-Fi log", toggleWifi);
  dInfo = label(scr, &lv_font_montserrat_20, COL_TEXT, "");
  lv_obj_set_pos(dInfo, 14, btnY + bh + 10);
  dLog = label(scr, &lv_font_montserrat_16, 0xB4B4B4, "");
  dLogY = btnY + bh + 10;
  lv_obj_set_pos(dLog, 14, dLogY);
  lv_obj_set_size(dLog, W - 28, H - dLogY - 8);
  lv_label_set_long_mode(dLog, LV_LABEL_LONG_CLIP);
  dSeq = 0xFFFFFFFF; dMs = 0;
}
// Appends item to the info text, on the current line if it still fits the width, else on a new line.
static void packItem(char* b, size_t n, int& lineStart, const char* item, int w) {
  const lv_font_t* f = &lv_font_montserrat_20;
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
  const int W = t4::width(), H = t4::height(), w = W - 28;
  char b[720] = "", it[96];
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
  snprintf(it, sizeof it, "Pair fails %u", (unsigned)dg::C.pairFail);
  packItem(b, sizeof b, ls, it, w);
  snprintf(it, sizeof it, "Boot #%u  up %lus", dg::rBoot, (unsigned long)(millis() / 1000));
  packItem(b, sizeof b, ls, it, w);
  snprintf(it, sizeof it, "heap %uk (min %uk)", (unsigned)(ESP.getFreeHeap() / 1024), (unsigned)(ESP.getMinFreeHeap() / 1024));
  packItem(b, sizeof b, ls, it, w);
  snprintf(it, sizeof it, "PSRAM %uk free", (unsigned)(ESP.getFreePsram() / 1024));
  packItem(b, sizeof b, ls, it, w);
  {                                                        // the Spotter (src/spotter/), when one is paired and talking
    SpotState sp; spotSnapshot(sp);
    if (sp.lastMs && millis() - sp.lastMs < 75000) {
      const bool named = sp.label[0] && strcmp(sp.label, "Spotter");
      snprintf(it, sizeof it, "%s%s%s (%s): %d hit%s, BLE %u/s, Wi-Fi %u/s", spotIsPi(sp) ? "Pi box" : "Spotter", named ? " " : "", named ? sp.label : "", sp.pos[0] ? sp.pos : "?",
               sp.n, sp.n == 1 ? "" : "s", (unsigned)sp.bleRate, (unsigned)sp.wifiRate);
      packItem(b, sizeof b, ls, it, w);
      if (sp.ip[0]) {                                        // the Pi box's phone page
        snprintf(it, sizeof it, "Pi page: http://%s (%s)", sp.ip, sp.ssid[0] ? sp.ssid : "Wi-Fi");
        strlcat(b, "\n", sizeof b); ls = (int)strlen(b);
        strlcat(b, it, sizeof b);
      }
      if (spotIsPi(sp) && sp.down) {                         // the Pi's inputs that aren't working
        snprintf(it, sizeof it, "Not working: %s", sp.downNames);
        strlcat(b, "\n", sizeof b); ls = (int)strlen(b);
        strlcat(b, it, sizeof b);
      }
      for (int i = 0; i < sp.n && i < 3; i++) {
        const SpotHit& h = sp.hits[i];
        snprintf(it, sizeof it, "%s%s %d %s", h.best >= 70 ? "! " : "", spotCatName(h.cat), (int)h.rssi, h.rule);
        strlcat(b, "\n", sizeof b); ls = (int)strlen(b);
        strlcat(b, it, sizeof b);
      }
    }
  }
  if (dg::wifiOn) {
    packItem(b, sizeof b, ls, "Wi-Fi: join R8CYD-LOG (pw r8cyd-diag)", w);
    snprintf(it, sizeof it, "open 192.168.4.1 %s", dg::staIp);
    packItem(b, sizeof b, ls, it, w);
  }
  setText(dInfo, b);
  tileValue(dWifi, dg::wifiOn ? "ON" : "OFF");
  // log below the counters: as many whole lines as fit, newest last, each cut to the width
  int infoLines = 1;
  for (const char* q = b; *q; q++) infoLines += *q == '\n';
  const int ly = dLogY + infoLines * lv_font_montserrat_20.line_height + 12;
  if (lv_obj_get_y(dLog) != ly) { lv_obj_set_pos(dLog, 14, ly); lv_obj_set_height(dLog, H - ly - 8); }
  const int maxShow = (H - ly - 8) / lv_font_montserrat_16.line_height;
  // newest entries last; a line too wide for the screen continues on the next line (indented), split at a space
  static char disp[24][104];
  int nd = 0;
  for (int i = dg::lineCount() - 1; i >= 0 && nd < maxShow; i--) {
    char l[100];
    if (!dg::line(i, l, sizeof l, true)) continue;
    char parts[4][104]; int np = 0;
    const char* rest = l;
    while (*rest && np < 4) {
      char cur[104];
      snprintf(cur, sizeof cur, "%s%s", np ? "      " : "", rest);
      if (textW(cur, &lv_font_montserrat_16) <= w) { strlcpy(parts[np++], cur, sizeof parts[0]); break; }
      int cut = (int)strlen(cur), sp = -1;
      while (cut > 0) {                                    // longest prefix that fits, ending at a space
        cur[--cut] = 0;
        if (cut > (np ? 6 : 0) && rest[cut - (np ? 6 : 0)] == ' ' && textW(cur, &lv_font_montserrat_16) <= w) { sp = cut; break; }
      }
      if (sp < 0) {                                        // no space: hard cut at the width
        snprintf(cur, sizeof cur, "%s%s", np ? "      " : "", rest);
        for (int k2 = (int)strlen(cur); k2 > 0 && textW(cur, &lv_font_montserrat_16) > w; ) cur[--k2] = 0;
        sp = (int)strlen(cur);
      }
      strlcpy(parts[np++], cur, sizeof parts[0]);
      rest += sp - (np > 1 ? 6 : 0);
      while (*rest == ' ') rest++;
    }
    if (nd + np > maxShow) break;
    for (int p = np - 1; p >= 0; p--) strlcpy(disp[nd++], parts[p], sizeof disp[0]);   // reversed: filled newest first
    if (nd >= 24) break;
  }
  static char lg[2600];
  int k = 0;
  for (int i = nd - 1; i >= 0 && k < (int)sizeof lg - 110; i--) k += snprintf(lg + k, sizeof lg - k, "%s\n", disp[i]);
  lg[k] = 0;
  setText(dLog, lg);
}

// ------------------------------------------------------------------ software update over Wi-Fi (no phone, no computer)
// Menu > Software Update: pick the home Wi-Fi (scan list or a typed name), type the password on the touch keyboard
// (saved, as on the CYD: prefs "ssid"/"pass"), then Install latest update. The display pauses Bluetooth, downloads the
// newest build of this look from GitHub (core/net_update.h; t4s3_net.h runs it in its own task), checks it and restarts.
static char gUpMsg[110] = "";        // a note on the update page ("Saved. Tap Install to update.")
static char gUpLast[64] = "";        // last step of the previous update try (from flash at start-up)
static char gResetWhy[20] = "";
static bool gUpGo = false;           // Install tapped: the loop starts the update (never from inside an LVGL event)

#if THEME_CLASSIC
static const char* const LOOK_NAME = "Classic";
#elif THEME_SCOPE
static const char* const LOOK_NAME = "Scope";
#elif THEME_REDLINE
static const char* const LOOK_NAME = "Redline";
#elif THEME_VALENTINE
static const char* const LOOK_NAME = "Valentine One";
#elif THEME_HORIZON
static const char* const LOOK_NAME = "Horizon";
#else
static const char* const LOOK_NAME = "Uniden";   // the default look (by Vortex Radar; it was called Vortex before)
#endif

// a column of text lines under the page title (labels wrap to the width)
static lv_obj_t* textCol(lv_obj_t* scr, int x, int y, int w, int h) {
  lv_obj_t* c = lv_obj_create(scr);
  lv_obj_remove_style_all(c);
  lv_obj_set_pos(c, x, y); lv_obj_set_size(c, w, h);
  lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_style_pad_row(c, 6, 0);
  lv_obj_clear_flag(c, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
  return c;
}
static lv_obj_t* textLine(lv_obj_t* col, const lv_font_t* f, uint32_t c, const char* t) {
  lv_obj_t* l = label(col, f, c, t);
  lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(l, lv_pct(100));
  return l;
}

static bool gNeedScan = true;
static void openWifi(intptr_t) { gNeedScan = true; page = PG_WIFI; }
static void openUpdate(intptr_t) { gUpMsg[0] = 0; page = PG_UPDATE; }
static Tile uInst;
static lv_obj_t *uWifi = nullptr, *uMsg = nullptr;
static void tapInstall(intptr_t) {
  if (!gWifiSsid[0]) { strlcpy(gUpMsg, "First pick your Wi-Fi: tap Wi-Fi network.", sizeof gUpMsg); return; }
  gUpGo = true;
}
static void buildUpdate(lv_obj_t* scr, const r8::DetSettings& d) {
  const int W = t4::width(), H = t4::height();
  const uint32_t acc = accentRGB(d);
  pageTitle(scr, "SOFTWARE UPDATE", acc, W - 32);
  const int y0 = H - 12 - 2 * 96 - 12;                 // two rows of buttons at the bottom
  lv_obj_t* col = textCol(scr, 16, 64, W - 32, y0 - 64 - 8);
  const lv_font_t* f = H < 500 ? &lv_font_montserrat_24 : &lv_font_montserrat_28;
  char b[120];
  snprintf(b, sizeof b, "Installed: %s (%s, %s look)", FW_BUILD, DEMO_MODE ? "demo" : "real", LOOK_NAME);
  textLine(col, &lv_font_montserrat_20, COL_TEXT, b);
  uWifi = textLine(col, f, COL_TEXT, "");
  textLine(col, &lv_font_montserrat_20, COL_GREY, "Downloads the newest version from GitHub. Bluetooth pauses, then the display restarts.");
  uMsg = textLine(col, &lv_font_montserrat_20, acc, "");
  Cell c = cell(0, 0, 2, 2, y0, 2);
  uInst = tile(scr, c.x, c.y, c.w, c.h, "Install latest update", acc, &font_mont_b32);
  onTap(uInst.btn, "Install latest update", tapInstall);
  c = cell(0, 1, 2, 2, y0);
  Tile wf = tile(scr, c.x, c.y, c.w, c.h, "Wi-Fi network", acc, &font_mont_b32, false);
  onTap(wf.btn, "Wi-Fi network", openWifi);
  backTile(scr, cell(1, 1, 2, 2, y0), "BACK", acc, PG_MENU);
}
static void updateUpdate(const r8::DetSettings& d) {
  char b[80];
  snprintf(b, sizeof b, "Wi-Fi: %s", gWifiSsid[0] ? gWifiSsid : "not set up yet");
  setText(uWifi, b);
  setColor(uWifi, gWifiSsid[0] ? COL_TEXT : 0xFFB000);
  char m[200] = "";
  if (gUpMsg[0]) { strlcpy(m, gUpMsg, sizeof m); setColor(uMsg, accentRGB(d)); }
  else if (gUpLast[0]) { snprintf(m, sizeof m, "Last try: %s\nLast restart: %s", gUpLast, gResetWhy); setColor(uMsg, 0xFFB000); }
  setText(uMsg, m);
  tileValue(uInst, gWifiSsid[0] ? "" : "set up the Wi-Fi network first");
  lv_obj_set_style_text_color(uInst.title, C(gWifiSsid[0] ? COL_TEXT : COL_GREY), 0);
}

// ---- Wi-Fi picker: networks in range, strongest first
static const int NET_MAX = 6;
static upd::Net gNets[NET_MAX]; static int gNetN = 0;
static void saveWifi(const char* ssid, const char* pass) {
  strlcpy(gWifiSsid, ssid, sizeof gWifiSsid); strlcpy(gWifiPass, pass, sizeof gWifiPass);
  prefs.putString("ssid", gWifiSsid); prefs.putString("pass", gWifiPass);
  dlog("[ui] update Wi-Fi set to %s", gWifiSsid);
}
// touch keyboard: kbTarget 0 = network name (a hidden network), 1 = password for kbSsid
static int kbTarget = 1; static char kbSsid[40] = ""; static bool kbShow = false;
static void kbStart(int target, const char* ssid) { kbTarget = target; strlcpy(kbSsid, ssid, sizeof kbSsid); kbShow = false; page = PG_KEYS; rebuild = true; }
static void pickNet(intptr_t k) {
  if (k < 0 || k >= gNetN) return;
  if (gNets[k].open) { saveWifi(gNets[k].ssid, ""); strlcpy(gUpMsg, "Saved (open network). Tap Install to update.", sizeof gUpMsg); page = PG_UPDATE; }
  else kbStart(1, gNets[k].ssid);
}
static void rescan(intptr_t) { gNeedScan = true; rebuild = true; }
static void otherNet(intptr_t) { kbStart(0, ""); }
static lv_obj_t* wStatus = nullptr;
static void buildWifi(lv_obj_t* scr, const r8::DetSettings& d) {
  const int W = t4::width(), H = t4::height();
  const uint32_t acc = accentRGB(d);
  pageTitle(scr, "CHOOSE YOUR WI-FI", acc, W - 32);
  const int bh = 84, by = H - 12 - bh;
  wStatus = label(scr, &lv_font_montserrat_28, COL_GREY, gNeedScan ? "Scanning for Wi-Fi networks..." : gNetN ? "" : "No networks found. Try Rescan.");
  lv_obj_align(wStatus, LV_ALIGN_TOP_MID, 0, 150);
  if (!gNeedScan) {
    const int top = 64, gap = 8, rh = (by - 12 - top - (NET_MAX - 1) * gap) / NET_MAX;
    for (int i = 0; i < gNetN; i++) {
      lv_obj_t* r = lv_btn_create(scr);
      lv_obj_set_pos(r, 12, top + i * (rh + gap)); lv_obj_set_size(r, W - 24, rh);
      const bool sel = !strcmp(gNets[i].ssid, gWifiSsid);
      lv_obj_set_style_bg_color(r, C(sel ? dim(acc, 40) : COL_TILE), 0);
      lv_obj_set_style_bg_color(r, C(dim(acc, 45)), LV_STATE_PRESSED);
      lv_obj_set_style_border_color(r, C(sel ? acc : dim(acc, 70)), 0);
      lv_obj_set_style_border_width(r, 3, 0); lv_obj_set_style_radius(r, 12, 0); lv_obj_set_style_shadow_width(r, 0, 0);
      lv_obj_set_style_pad_hor(r, 14, 0); lv_obj_set_style_pad_ver(r, 0, 0);
      lv_obj_clear_flag(r, LV_OBJ_FLAG_SCROLLABLE);
      char sig[24]; snprintf(sig, sizeof sig, "%s%d dBm", gNets[i].open ? "open  " : "", gNets[i].rssi);
      lv_obj_t* rl = label(r, &lv_font_montserrat_20, COL_GREY, sig);
      lv_obj_align(rl, LV_ALIGN_RIGHT_MID, 0, 0);
      lv_obj_update_layout(rl);
      const int nw = W - 24 - 28 - lv_obj_get_width(rl) - 16;
      lv_obj_t* nl = label(r, &lv_font_montserrat_28, COL_TEXT, "");
      fitText(nl, gNets[i].ssid, nw, rh - 8, &lv_font_montserrat_28);
      lv_obj_set_width(nl, nw);
      lv_label_set_long_mode(nl, LV_LABEL_LONG_DOT);
      lv_obj_align(nl, LV_ALIGN_LEFT_MID, 0, 0);
      onTap(r, "Wi-Fi network", pickNet, i);
    }
  }
  Cell a = cell(0, 0, 3, 1, by), b2 = cell(1, 0, 3, 1, by), c = cell(2, 0, 3, 1, by);
  Tile rs = tile(scr, a.x, a.y, a.w, a.h, "Rescan", acc, &font_mont_b32, false); onTap(rs.btn, "Rescan", rescan);
  Tile ot = tile(scr, b2.x, b2.y, b2.w, b2.h, "Other...", acc, &font_mont_b32, false); onTap(ot.btn, "Other network", otherNet);
  backTile(scr, c, "BACK", acc, PG_UPDATE);
}
static void updateWifi() {
  // The scan blocks for a few seconds: let the "Scanning..." screen reach the panel first, then scan and rebuild.
  if (!gNeedScan || millis() - switchedMs < 150) return;
  gNetN = upd::scan(gNets, NET_MAX);
  gNeedScan = false; rebuild = true;
  dlog("[ui] Wi-Fi scan: %d networks", gNetN);
}

// ---- keyboard page: LVGL's own text area and keyboard
static lv_obj_t *kTa = nullptr;
static Tile kShowT;
static void kbToggleShow(intptr_t) {
  kbShow = !kbShow;
  if (kTa) lv_textarea_set_password_mode(kTa, kbTarget == 1 && !kbShow);
  strlcpy(kShowT.t, kbShow ? "Hide" : "Show", sizeof kShowT.t); tileLayout(kShowT);
}
static void kbEvent(lv_event_t* e) {
  const lv_event_code_t code = lv_event_get_code(e);
  if (code == LV_EVENT_CANCEL) { page = kbTarget == 0 ? PG_WIFI : PG_UPDATE; return; }
  if (code != LV_EVENT_READY || !kTa) return;
  const char* t = lv_textarea_get_text(kTa);
  if (kbTarget == 0) { if (t[0]) kbStart(1, t); return; }          // a typed network name: now its password
  saveWifi(kbSsid, t);
  strlcpy(gUpMsg, "Saved. Tap Install to update.", sizeof gUpMsg);
  page = PG_UPDATE;
}
static void buildKeys(lv_obj_t* scr, const r8::DetSettings& d) {
  const int W = t4::width(), H = t4::height();
  const uint32_t acc = accentRGB(d);
  char t[60];
  if (kbTarget == 0) strcpy(t, "Network name"); else snprintf(t, sizeof t, "Password for %s", kbSsid);
  const int sw = 130;
  Slot ttl = slot(scr, 16, 4, W - 32, 48, acc, LV_ALIGN_LEFT_MID);
  slotText(ttl, t, &font_mont_b32, &lv_font_montserrat_20);
  kTa = lv_textarea_create(scr);
  lv_textarea_set_one_line(kTa, true);
  lv_textarea_set_max_length(kTa, kbTarget == 0 ? 32 : 63);
  lv_textarea_set_password_mode(kTa, kbTarget == 1 && !kbShow);
  lv_textarea_set_placeholder_text(kTa, kbTarget == 0 ? "type the network name" : "type the password");
  lv_obj_set_style_text_font(kTa, &lv_font_montserrat_28, 0);
  lv_obj_set_style_bg_color(kTa, C(COL_TILE), 0);
  lv_obj_set_style_text_color(kTa, C(COL_TEXT), 0);
  lv_obj_set_style_border_color(kTa, C(acc), 0);
  lv_obj_set_style_border_width(kTa, 3, 0);
  lv_obj_set_style_radius(kTa, 12, 0);
  lv_obj_set_style_text_color(kTa, C(COL_GREY), LV_PART_TEXTAREA_PLACEHOLDER);
  lv_obj_set_style_bg_color(kTa, C(acc), LV_PART_CURSOR);
  lv_obj_set_pos(kTa, 12, 56);
  lv_obj_set_size(kTa, kbTarget == 1 ? W - 24 - sw - 12 : W - 24, 64);
  lv_obj_add_state(kTa, LV_STATE_FOCUSED);                       // shows the cursor
  if (kbTarget == 1) {
    kShowT = tile(scr, W - 12 - sw, 56, sw, 64, kbShow ? "Hide" : "Show", acc, &lv_font_montserrat_28, false);
    onTap(kShowT.btn, "Show password", kbToggleShow);
  }
  lv_obj_t* kb = lv_keyboard_create(scr);
  const int ky = 132;
  lv_obj_set_align(kb, LV_ALIGN_TOP_LEFT);                      // lv_keyboard_create aligns it to the bottom
  lv_obj_set_pos(kb, 0, ky); lv_obj_set_size(kb, W, H - ky);
  lv_obj_set_style_bg_color(kb, lv_color_black(), 0);
  lv_obj_set_style_pad_all(kb, 6, 0);
  lv_obj_set_style_pad_gap(kb, 6, 0);
  lv_obj_set_style_text_font(kb, H > W ? &lv_font_montserrat_24 : &lv_font_montserrat_28, LV_PART_ITEMS);
  lv_obj_set_style_bg_color(kb, C(0x303030), LV_PART_ITEMS);
  lv_obj_set_style_text_color(kb, C(COL_TEXT), LV_PART_ITEMS);
  lv_obj_set_style_radius(kb, 8, LV_PART_ITEMS);
  lv_obj_set_style_border_width(kb, 0, LV_PART_ITEMS);
  lv_obj_set_style_bg_color(kb, C(dim(acc, 45)), LV_PART_ITEMS | LV_STATE_PRESSED);
  lv_obj_set_style_bg_color(kb, C(dim(acc, 35)), LV_PART_ITEMS | LV_STATE_CHECKED);
  lv_keyboard_set_textarea(kb, kTa);
  lv_obj_add_event_cb(kb, kbEvent, LV_EVENT_READY, nullptr);
  lv_obj_add_event_cb(kb, kbEvent, LV_EVENT_CANCEL, nullptr);
}

// ---- the update itself: progress screen, then the result, then a restart
static lv_obj_t *rLine = nullptr, *rErr = nullptr, *rBar = nullptr, *rPct = nullptr, *rHint = nullptr;
static void buildUpRun(lv_obj_t* scr) {
  const int W = t4::width(), H = t4::height();
  Slot ttl = slot(scr, 16, 10, W - 32, 56, 0xFFB000, LV_ALIGN_CENTER);
  slotText(ttl, "SOFTWARE UPDATE", &font_mont_b48, &lv_font_montserrat_24);
  rLine = label(scr, &lv_font_montserrat_28, COL_TEXT, "Starting...");
  lv_label_set_long_mode(rLine, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(rLine, W - 48);
  lv_obj_set_style_text_align(rLine, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(rLine, LV_ALIGN_TOP_MID, 0, H / 2 - 110);
  rErr = label(scr, &lv_font_montserrat_24, COL_TEXT, "");
  lv_label_set_long_mode(rErr, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(rErr, W - 48);
  lv_obj_set_style_text_align(rErr, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(rErr, LV_ALIGN_TOP_MID, 0, H / 2 + 10);
  rBar = lv_bar_create(scr);
  lv_obj_set_size(rBar, W - 96, 34);
  lv_obj_align(rBar, LV_ALIGN_TOP_MID, 0, H / 2 + 10);
  lv_bar_set_range(rBar, 0, 100);
  lv_obj_set_style_bg_color(rBar, C(0x303030), 0);
  lv_obj_set_style_bg_color(rBar, C(0x3CE65A), LV_PART_INDICATOR);
  lv_obj_add_flag(rBar, LV_OBJ_FLAG_HIDDEN);
  rPct = label(scr, &font_mont_b32, COL_TEXT, "");
  lv_obj_align(rPct, LV_ALIGN_TOP_MID, 0, H / 2 + 56);
  rHint = label(scr, &lv_font_montserrat_24, COL_GREY, "Hold BOOT to cancel");
  lv_obj_align(rHint, LV_ALIGN_BOTTOM_MID, 0, -18);
}
static void upRunShow(const upd::Status& us) {
  if (us.state == upd::S_RUN) {
    setText(rLine, us.line[0] ? us.line : "Starting...");
    if (us.pct >= 0) {
      show(rBar, true); lv_bar_set_value(rBar, us.pct, LV_ANIM_OFF);
      char p[8]; snprintf(p, sizeof p, "%d%%", us.pct); setText(rPct, p);
    }
    return;
  }
  show(rBar, false); setText(rPct, ""); setText(rErr, "");
  if (us.state == upd::S_OK) { setFont(rLine, &font_mont_b48); setColor(rLine, 0x3CE65A); setText(rLine, "Updated. Restarting..."); }
  else if (us.state == upd::S_LATEST) { setFont(rLine, &font_mont_b32); setColor(rLine, 0x3CE65A); setText(rLine, "You have the latest version"); }
  else {
    setFont(rLine, &font_mont_b48); setColor(rLine, 0xFF3B30); setText(rLine, "Update failed");
    setText(rErr, us.err);
  }
  setText(rHint, "The display restarts in a moment");
}

#include "t4s3_pi.h"           // a Pi box alert, full screen (piBuild / piUpdate), every look
#if THEME_CLASSIC
#include "t4s3_classic.h"
#endif
#if THEME_GFX
#include "t4s3_gfx.h"
#if THEME_SCOPE
#include "t4s3_scope.h"
#elif THEME_REDLINE
#include "t4s3_redline.h"
#elif THEME_HORIZON
#include "t4s3_horizon.h"
#else
#include "t4s3_valentine.h"
#endif
#endif

// ------------------------------------------------------------------ screen switching
static void build(Kind k, const Snap& s) {
  lv_obj_t* old = lv_scr_act();
  lv_obj_t* scr = newScreen();
  switch (k) {
#if THEME_CLASSIC
    case K_IDLE:   clBuildIdle(scr, s.det); break;
    case K_ALERT:  clBuildAlert(scr, s.det); break;
#elif THEME_GFX
    case K_IDLE:   thBuildIdle(scr, s.det); break;
    case K_ALERT:  thBuildAlert(scr, s.det); break;
#else
    case K_IDLE:   buildIdle(scr, s.det); break;
    case K_ALERT:  buildAlert(scr, s.det); break;
#endif
    case K_MENU:   buildMenu(scr, s.det); break;
    case K_ORIENT: buildOrient(scr, s.det); break;
#if THEME_GFX
    case K_COLORS: thColorsBuild(scr, s.det); break;
#else
    case K_COLORS: buildColors(scr, s.det); break;
#endif
    case K_DIAG:   buildDiag(scr, s.det); break;
    case K_FORGET: buildForget(scr, s.det); break;
    case K_FINDDET: buildFindDet(scr, s.det); break;
    case K_UPDATE: buildUpdate(scr, s.det); break;
    case K_WIFI:   buildWifi(scr, s.det); break;
    case K_KEYS:   buildKeys(scr, s.det); break;
    case K_UPRUN:  buildUpRun(scr); break;
    case K_PI:     piBuild(scr, s.det); break;
    default: break;
  }
  lv_scr_load(scr);
  if (old && old != scr) lv_obj_del(old);        // the previous screen goes completely
  if (touch) lv_indev_wait_release(touch);       // a finger still down from the last screen can't press the new one
  cur = k;
  builtDetSeq = s.detSeq;
  switchedMs = millis();
  rebuild = false;
  static const char* const nm[] = {"none", "idle", "alert", "menu", "orientation", "colors", "diagnostics", "forget",
                                   "detector", "update", "wifi", "keyboard", "updating", "pi alert"};
  if (t4::touchLog) Serial.printf("[ui] screen: %s (%dx%d)\n", nm[k], t4::width(), t4::height());
}

// Install latest update: the progress screen, the update task (t4s3_net.h) followed from here, the result, a restart.
// The loop task stays in here until the restart (the update has paused Bluetooth; nothing else needs it meanwhile).
static void runUpdate(const Snap& s) {
  gUpGo = false;
  dlog("[ui] software update: start (Wi-Fi %s)", gWifiSsid);
  if (!upd::start(gWifiSsid, gWifiPass)) {
    strlcpy(gUpMsg, "Could not start the update (out of memory). Restart the display and try again.", sizeof gUpMsg);
    page = PG_UPDATE; rebuild = true; return;
  }
  page = PG_UPDATE;
  build(K_UPRUN, s);
  upd::Status us; uint32_t seen = 0xFFFFFFFF;
  for (;;) {
    upd::get(us);
    if (us.seq != seen) { seen = us.seq; upRunShow(us); }
    lv_timer_handler();
    if (us.state != upd::S_RUN) break;
    delay(20);
  }
  for (uint32_t t0 = millis(); millis() - t0 < (us.state == upd::S_OK ? 1500u : 4500u);) { lv_timer_handler(); delay(20); }
  upd::restart();
}

static void pollBoot() {                         // BOOT button: hold 0.7 s = open / close the menu
  static bool down = false, fired = false;
  static uint32_t t0 = 0;
  bool d = digitalRead(BOARD_BOOT_PIN) == LOW;
  if (d && !down) { down = true; fired = false; t0 = millis(); }
  else if (d && down && !fired && millis() - t0 >= 700) { fired = true; page = page == PG_MAIN ? PG_MENU : PG_MAIN; }
  else if (!d) down = false;
}

static void begin() {
  int o = prefs.getUChar("orient", 255);
  if (o >= t4::O_N) {                            // first start on this firmware: follow the CYD "layout" setting
    gOrient = (gLayout == 1 || gLayout == 3) ? t4::O_LAND_FLIP : t4::O_LAND;
    gHud = gLayout >= 2;
  } else {
    gOrient = (t4::Orient)o;
    gHud = prefs.getBool("hud", false);
  }
  gColSrc = prefs.getUChar("colsrc", 0) ? 1 : 0;
  gFrameCol = prefs.getUChar("frame", 5) & 7;
  strlcpy(gWifiSsid, prefs.getString("ssid", "").c_str(), sizeof gWifiSsid);
  strlcpy(gWifiPass, prefs.getString("pass", "").c_str(), sizeof gWifiPass);
  strlcpy(gUpLast, prefs.getString("updstep", "").c_str(), sizeof gUpLast);
  { const char* r = "other";
    switch (esp_reset_reason()) {
      case ESP_RST_POWERON: r = "power on"; break; case ESP_RST_SW: r = "restart"; break; case ESP_RST_PANIC: r = "CRASH"; break;
      case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: r = "watchdog"; break;
      case ESP_RST_BROWNOUT: r = "LOW POWER"; break; case ESP_RST_DEEPSLEEP: r = "sleep"; break; default: break; }
    strlcpy(gResetWhy, r, sizeof gResetWhy); }
  if (gUpLast[0]) dlog("[boot] reset reason: %s, last update step: %s", gResetWhy, gUpLast);
#if THEME_GFX
  thLoad();
#endif
  if (!t4::begin(gOrient, gHud)) {
    // Seen after a crash restart: the panel stayed dark and the display hung here until unplugged. A software restart
    // doesn't reset the panel bus, a deep-sleep wake does (full system reset), so try that up to 3 times in a row.
    static RTC_NOINIT_ATTR uint32_t panelTries;
    if (esp_reset_reason() != ESP_RST_DEEPSLEEP) panelTries = 0;
    dlog("[t4s3] AMOLED panel did not start (try %u)", (unsigned)(panelTries + 1));
    if (panelTries < 3) { panelTries++; Serial.flush(); esp_sleep_enable_timer_wakeup(300000); esp_deep_sleep_start(); }
    for (;;) { Serial.println("[t4s3] AMOLED panel did not start"); delay(1000); }
  }
  for (lv_indev_t* i = lv_indev_get_next(nullptr); i; i = lv_indev_get_next(i))
    if (lv_indev_get_type(i) == LV_INDEV_TYPE_POINTER) touch = i;
  Snap s = snap();
  build(K_IDLE, s);
  lv_timer_handler();
}

// Alerts stay on screen for ALERT_HOLD_MS after the detector drops them, then clear all at once, so a short laser
// hit can be read and an alert that drops out and comes straight back doesn't blank the screen (as in
// kennygarreau/v1g2-t4s3 PR #19). Not after a link drop: that clears at once.
static const uint32_t ALERT_HOLD_MS = 3000;   // the detectors hold theirs a bit longer than 1.5 s (R9W drive)
static View heldView;
static r8::AlertSnapshot heldAlerts;
static uint32_t lastWarnMs = 0;

static void loop(const View& vIn) {
  pollBoot();
  if (gUpGo) { runUpdate(snap()); return; }     // returns only if the update could not start
  if (brightSaveAt && (int32_t)(millis() - brightSaveAt) >= 0) {
    brightSaveAt = 0;
    if (prefs.getUChar("bpct", 0) != gBrightPct) prefs.putUChar("bpct", (uint8_t)gBrightPct);
    dlog("[ui] brightness %d%% saved", gBrightPct);
  }
  Snap s = snap();
  View v = vIn;
  if (v.mode == M_ALERT || v.mode == M_CAM) {
    lastWarnMs = millis(); heldView = v; heldAlerts = s.alerts;
  } else if (v.connected && lastWarnMs && millis() - lastWarnMs < ALERT_HOLD_MS) {
    v = heldView; s.alerts = heldAlerts;             // hold the last alert picture
  } else {
    lastWarnMs = 0;
  }
  const bool warn = v.mode == M_ALERT || v.mode == M_CAM;
  static uint32_t lastPi = 0;
  if (millis() - lastPi >= 250) { lastPi = millis(); gPv = piView(); }
  const bool piAlert = gPv.on && !warn;                // your detector always wins the screen
#if MENU_CLOSE_ON_ALERT
  if (page != PG_MAIN && warn) { page = PG_MAIN; dlog("[ui] menu closed: alert"); }   // never hide a warning
  static char lastPiId[18] = "";
  if (piAlert && strcmp(lastPiId, gPv.id)) { strlcpy(lastPiId, gPv.id, sizeof lastPiId); if (page != PG_MAIN) { page = PG_MAIN; dlog("[ui] menu closed: Pi alert"); } }
  if (!gPv.on) lastPiId[0] = 0;
#endif
  Kind want;
  switch (page) {
    case PG_MENU:   want = K_MENU; break;
    case PG_ORIENT: want = K_ORIENT; break;
    case PG_COLORS: want = K_COLORS; break;
    case PG_DIAG:   want = K_DIAG; break;
    case PG_FORGET: want = K_FORGET; break;
    case PG_FINDDET: want = K_FINDDET; break;
    case PG_UPDATE: want = K_UPDATE; break;
    case PG_WIFI:   want = K_WIFI; break;
    case PG_KEYS:   want = K_KEYS; break;
    default:        want = warn ? K_ALERT : piAlert ? K_PI : K_IDLE;
  }
  // Any page follows the linked detector's colors: rebuild when its frame color changes (switching from a blue DS1 to a
  // red R4 left the picker and menu blue until you left the page).
  static uint32_t builtAcc = 0;
  const uint32_t accNow = accentRGB(s.det);
  if (want != cur || rebuild || (s.detSeq != builtDetSeq && (want == K_IDLE || want == K_COLORS)) || (accNow != builtAcc && want != K_ALERT)) {
    build(want, s); builtAcc = accNow;
  }
  switch (cur) {
#if THEME_CLASSIC
    case K_IDLE:   clUpdateIdle(v, s); break;
    case K_ALERT:  clUpdateAlert(v, s); break;
#elif THEME_GFX
    case K_IDLE:   thUpdateIdle(v, s); break;
    case K_ALERT:  thUpdateAlert(v, s); break;
#else
    case K_IDLE:   updateIdle(v, s); break;
    case K_ALERT:  updateAlert(v, s); break;
#endif
    case K_MENU:   updateMenu(v); break;
    case K_ORIENT: updateOrient(s.det); break;
#if THEME_GFX
    case K_COLORS: thColorsUpdate(s.det); break;
#else
    case K_COLORS: updateColors(s.det); break;
#endif
    case K_DIAG:   updateDiag(v); break;
    case K_FINDDET: updateFindDet(); break;
    case K_UPDATE: updateUpdate(s.det); break;
    case K_WIFI:   updateWifi(); break;
    case K_PI:     piUpdate(v, s); break;
    default: break;
  }
  ::menuOpen = page != PG_MAIN;
#if !DEMO_MODE
  gPickOpen = page == PG_FINDDET;
#endif
  lv_timer_handler();
}

// ------------------------------------------------------------------ USB commands (T4-S3 only)
static bool command(const char* c) {
  int a = 0, b = 0;
  if (!strcmp(c, "shot")) { t4::shotFreeze(); return true; }
#if !DEMO_MODE && TEST_HOOKS
  if (!strcmp(c, "pick")) {                       // detector picker list, for testing
    Guard gd;
    for (int i = 0; i < gPickN; i++) Serial.printf("@PICK %s %s type %u rssi %d pairing %d age %us\n", gPick[i].name, gPick[i].addr,
        gPick[i].type, gPick[i].rssi, gPick[i].pairing, (unsigned)((millis() - gPick[i].seen) / 1000));
    for (int b = 0; b < NimBLEDevice::getNumBonds(); b++) Serial.printf("@BONDED %s\n", NimBLEDevice::getBondedAddress(b).toString().c_str());
    Serial.printf("@PICKSTATE %d saved %s\n", (int)gPickState, gSavedAddr.c_str());
    for (int k = 0; k < PT_MAX; k++) if (pAddr[k][0]) Serial.printf("@TILE %d %s %s\n", k, pName[k][0] ? pName[k] : "?", pAddr[k]);
    return true;
  }
  { int k; if (sscanf(c, "pickgo %d", &k) == 1) { pickSlot(k); Serial.printf("@OK pick tile %d (%s)\n", k, gPickName); return true; } }
#endif
  if (!strcmp(c, "update")) {                     // Menu > Software Update > Install, from USB
    if (!gWifiSsid[0]) { Serial.println("@ERR no Wi-Fi network set up (Menu > Software Update > Wi-Fi network)"); return true; }
    gUpGo = true; Serial.printf("@OK update: joining %s\n", gWifiSsid); return true;
  }
  if (!strcmp(c, "fit")) { Serial.printf("@OK fit misses %u\n", (unsigned)fitMisses); return true; }
  if (sscanf(c, "shotrows %d %d", &a, &b) == 2) { t4::shotRows(a, b); return true; }
  if (sscanf(c, "touchlog %d", &a) == 1) {
    t4::touchLog = a != 0;
    Serial.printf("@OK touch log %s: every touch prints [touch] DOWN/move/UP with raw and LVGL coordinates, "
                  "taps print [touch] TAP <button>, swipes print [touch] swipe ignored\n", a ? "ON" : "OFF");
    return true;
  }
  if (!strncmp(c, "ui ", 3)) {
    const char* p = c + 3;
    if (!strcmp(p, "main")) page = PG_MAIN;
    else if (!strcmp(p, "menu")) page = PG_MENU;
    else if (!strcmp(p, "orient")) page = PG_ORIENT;
    else if (!strcmp(p, "colors") || !strcmp(p, "colours")) page = PG_COLORS;
    else if (!strcmp(p, "diag")) page = PG_DIAG;
    else if (!strcmp(p, "forget")) page = PG_FORGET;
    else if (!strcmp(p, "finddet")) page = PG_FINDDET;
    else if (!strcmp(p, "update")) page = PG_UPDATE;
    else if (!strcmp(p, "wifi")) { gNeedScan = true; page = PG_WIFI; }
    else { Serial.println("@ERR ui main|menu|orient|colors|diag|forget|finddet|update|wifi"); return true; }
    Serial.printf("@OK ui %s\n", p);
    return true;
  }
  char k[16];
  if (sscanf(c, "set %15s %d", k, &a) == 2) {
    if (!strcmp(k, "orient") && a >= 0 && a < t4::O_N) { gOrient = (t4::Orient)a; applyOrient(); }
    else if (!strcmp(k, "hud") && (a == 0 || a == 1)) { gHud = a == 1; applyOrient(); }
    else if (!strcmp(k, "colsrc") && (a == 0 || a == 1)) { gColSrc = a; savePrefs(); rebuild = true; }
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
