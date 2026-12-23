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
#include "../theme_opts.h"
#ifndef T4S3_NO_NET
#include "t4s3_net.h"        // Menu > Software Update: Wi-Fi scan and the update task (namespace upd)
#endif
#ifndef THEME_CLASSIC
#define THEME_CLASSIC 0      // 1 = the Classic theme (CYD look) for the idle and alert screens: t4s3_classic.h
#endif
#if THEME_CLASSIC
#include "../classic_style.h"
#endif
// Looks that came from the CYD, drawn shape by shape into one canvas (t4s3_gfx.h): Scope, Redline, Valentine One.
#ifndef THEME_SCOPE
#define THEME_SCOPE 0        // 1 = the Scope look (radar scope): t4s3_scope.h
#endif
#if THEME_SCOPE
#include "../scope_style.h"
#endif
#ifndef THEME_REDLINE
#define THEME_REDLINE 0      // 1 = the Redline look (Escort Redline 360 display strip): t4s3_redline.h
#endif
#if THEME_REDLINE
#include "../redline_style.h"
#endif
#ifndef THEME_VALENTINE
#define THEME_VALENTINE 0    // 1 = the Valentine One look (V1 Gen2 front panel): t4s3_valentine.h
#endif
#if THEME_VALENTINE
#include "../valentine_style.h"
#endif
#ifndef THEME_HORIZON
#define THEME_HORIZON 0      // 1 = the Horizon look (ambient dashboard: sky, hills, road): t4s3_horizon.h
#endif
#if THEME_HORIZON
#include "../horizon_style.h"
#endif
#ifndef THEME_STRATA
#define THEME_STRATA 0
#endif
#if THEME_STRATA
#include "../strata_layout.h"
#include "../strata_logo.h"
#endif
#ifndef THEME_NEXUS
#define THEME_NEXUS 0
#endif
#if THEME_NEXUS
#include "../nexus_layout.h"
#endif
#define THEME_GFX (THEME_SCOPE || THEME_REDLINE || THEME_VALENTINE || THEME_HORIZON)
#if THEME_SCOPE                // Share Tech Mono for the Scope look (fonts/font_stm*.c), declared outside namespace ui
LV_FONT_DECLARE(font_stm20) LV_FONT_DECLARE(font_stm26) LV_FONT_DECLARE(font_stm34) LV_FONT_DECLARE(font_stm44) LV_FONT_DECLARE(font_stm58)
#endif
#if THEME_HORIZON              // FreeSans for the Horizon look (fonts/font_hz*.c)
LV_FONT_DECLARE(font_hz130) LV_FONT_DECLARE(font_hz104) LV_FONT_DECLARE(font_hz30) LV_FONT_DECLARE(font_hz22)
#endif

namespace ui {
#if THEME_STRATA
static int gStrataPanel=0,gStrataBrand=0,gStrataLogo=0,gStrataZone=0;
static int gStAccent=0,gStPiMode=0;
static bool gStBandMatch=false;
static bool gStrata12h=true,gStrataClockSync=false;
static char gStrataClockMsg[90]="";
static char gStrataModel[24]="";
#include "../strata_data.h"
#endif

// ------------------------------------------------------------------ settings (Preferences namespace "r8cyd")
static t4::Orient gOrient = t4::O_LAND;    // "orient"
static bool gHud = false;                  // "hud": mirror left-right for a windshield reflection
static int gColSrc = 0;                    // "colsrc": 0 = match the detector, 1 = manual (per band, "acol" + "frame")
static int gFrameCol = 5;                  // "frame": manual frame/accent colour, index into r8::BG_PALETTE

enum Page : uint8_t { PG_MAIN, PG_MENU, PG_ORIENT, PG_COLORS, PG_DIAG, PG_FORGET, PG_FINDDET, PG_UPDATE, PG_WIFI, PG_KEYS, PG_COBRA, PG_STRATA, PG_STVEH, PG_STCLOCK, PG_STBRIGHT, PG_STLINK };
enum Kind : uint8_t { K_NONE, K_IDLE, K_ALERT, K_MENU, K_ORIENT, K_COLORS, K_DIAG, K_FORGET, K_FINDDET, K_UPDATE, K_WIFI, K_KEYS, K_UPRUN, K_COBRA, K_STRATA, K_STVEH, K_STCLOCK, K_PI, K_STALERT, K_STBRIGHT, K_STLINK };
static Page page = PG_MAIN;
static Kind cur = K_NONE;
static PiView gPv;                         // the Pi box's alert and link (spotter_link.h), refreshed by loop()
static bool rebuild = false;
static uint32_t builtDetSeq = 0xFFFFFFFF;
static uint32_t switchedMs = 0;
static lv_indev_t* touch = nullptr;
static const int TAP_SLOP = 30;            // px a finger may move and still count as a tap

static void requestRebuild() { rebuild = true; }
static bool gWifiIcon = false;             // Wi-Fi connected (a software update, or a phone on the Wi-Fi log page)

// ------------------------------------------------------------------ what the core asks of every board's UI (docs/BOARDS.md)
static int NPICK = 0;                      // Info Box pictures: the T4-S3 has none (its left box follows the detector's own setting)
static uint8_t pickList[1];
static const char* infoName(int v) { return v < IB_N ? IB_NAME[v] : ""; }
static void setBrightness(uint8_t duty) { t4::setBrightness(duty); }
#define T4_OPTS (THEME_STRATA || THEME_HORIZON || THEME_SCOPE || THEME_VALENTINE || THEME_REDLINE)
static void cfgExtra() {
  Serial.printf(" bpct=%d orient=%d hud=%d colsrc=%d frame=%d", gBrightPct, (int)gOrient, gHud ? 1 : 0, gColSrc, gFrameCol);
  if (T4_OPTS) Serial.print(" opts=1");
}

// ------------------------------------------------------------------ helpers
static lv_color_t C(uint32_t rgb) { return lv_color_hex(rgb); }
static uint32_t dim(uint32_t c, int pct) {
  return (((c >> 16 & 255) * pct / 100) << 16) | (((c >> 8 & 255) * pct / 100) << 8) | ((c & 255) * pct / 100);
}
#include "../uniden_style.h"
static const uint32_t COL_GREY = 0x8C8C8C, COL_UNLIT = 0x262626, COL_TILE =
#if THEME_NEXUS
  nexus::style::tileColor, COL_TEXT = nexus::style::textColor;
#elif THEME_HORIZON
  hzStyle::menuTile, COL_TEXT = hzStyle::menuText;
#elif THEME_SCOPE
  scopeStyle::menuTile, COL_TEXT = 0xFFFFFF;
#elif THEME_REDLINE
  redlineStyle::menuTile, COL_TEXT = 0xFFFFFF;
#elif THEME_VALENTINE
  valentineStyle::menuTile, COL_TEXT = 0xFFFFFF;
#elif THEME_CLASSIC
  classicStyle::menuTile, COL_TEXT = 0xFFFFFF;
#else
  0x1C1C1C, COL_TEXT = 0xFFFFFF;
#endif

static uint32_t segRGB(int i) {           // signal bar segment i (0..7), like the detector: green, yellow, orange, red
  if (!gColSrc && gV1Active) return 0xFF2A1E;      // a Valentine 1's bar graph is red
  if (i == 0) return 0x3CE65A;
  if (i <= 4) return 0xFFD700;
  if (i == 5) return 0xFF8C00;
  return 0xFF1E14;
}
// Laser: no strength bar, from any detector. Laser carries no strength, it is on or off: the R4 sends 5
// in every laser record, the R8W 8, a Valentine 1 lights its whole bar graph, and the Cobra laser records all had the same
// byte. Gun ID, pulse rate, jammer state and arrows still show. Radar keeps its bar.
static bool laserNoBar(const r8::Alert& a) {
  return r8::bandGroup(a.band) == r8::BG_LASER;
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
#if THEME_STRATA
  return strata::palette[gStAccent];
#endif
  const uint32_t c = v1Look() ? V1_RED : r8::BG_PALETTE[(gColSrc ? gFrameCol : d.bgColor) & 7];
#if THEME_NEXUS
  return gColSrc ? c : 0xA855F7;
#elif THEME_GFX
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

// ---- Valentine 1 bogey counter: a 7-segment digit that mirrors the V1's own (its display packet sends the segment
// image: bit 0 a (top), 1 b, 2 c, 3 d (bottom), 4 e, 5 f, 6 g (middle), 7 decimal point). Idle it shows the sweep mode
// the way the V1 does (A All Bogeys, l Logic, L Advanced Logic), during alerts the number of bogeys.
struct Seg7 { lv_obj_t* c = nullptr; lv_obj_t* s[8] = {}; uint16_t shown = 0xFFFF; uint32_t col = 0; };
static const uint32_t SEG7_OFF = 0x240A07;             // unlit segments: a faint red ghost, like an LED digit
static void seg7Make(lv_obj_t* scr, Seg7& g, int x, int y, int w, int h) {
  g = Seg7();
  g.c = box(scr, x, y, w, h, 0x000000);
  lv_obj_set_style_bg_opa(g.c, LV_OPA_TRANSP, 0);
  x = 0; y = 0;
  int t = h / 9; if (t > w / 4) t = w / 4; if (t < 8) t = 8;
  const int gap = t / 6 + 1, dw = w - t - gap * 2;   // dw: digit width (dp to its right)
  const int vh = (h - 3 * t) / 2 + t - 2 * gap;                                 // vertical segment height
  const int xs[8] = {x + t / 2 + gap, x + dw - t, x + dw - t, x + t / 2 + gap, x, x, x + t / 2 + gap, x + w - t};
  const int ys[8] = {y, y + t / 2 + gap, y + h / 2 + gap, y + h - t, y + h / 2 + gap, y + t / 2 + gap, y + (h - t) / 2,
                     y + h - t};
  for (int i = 0; i < 8; i++) {
    const bool horiz = i == 0 || i == 3 || i == 6;
    const int sw = i == 7 ? t : horiz ? dw - t - 2 * gap : t, sh = i == 7 ? t : horiz ? t : vh;
    g.s[i] = box(g.c, xs[i], ys[i], sw, sh, SEG7_OFF, t / 2);
  }
}
static void seg7Show(Seg7& g, bool on) { if (g.c) show(g.c, on); }
static void seg7Set(Seg7& g, uint8_t img, uint32_t col) {
  if (!g.s[0] || (g.shown == img && g.col == col)) return;
  g.shown = img; g.col = col;
  for (int i = 0; i < 8; i++) lv_obj_set_style_bg_color(g.s[i], C((img >> i) & 1 ? col : SEG7_OFF), 0);
}
// The V1's current bogey counter image; when it blinks (image 2 differs), alternate about 3 times a second.
// While a finished alert is still held on screen (ALERT_HOLD_MS), the counter keeps the digit it showed with the alert,
// so the bogey counter and the alert picture clear together (no sweep-mode letter next to a held alert).
static bool gBogeyHolding = false;
static uint16_t gBogeyHeld = 0;
static uint8_t v1BogeyNow() {
  const uint16_t b = gBogeyHolding ? gBogeyHeld : gV1Bogey;
  return (millis() / 160) % 2 ? (uint8_t)(b >> 8) : (uint8_t)(b & 0xFF);
}
static void setFont(lv_obj_t* l, const lv_font_t* f) {
  if (l && lv_obj_get_style_text_font(l, 0) != f) lv_obj_set_style_text_font(l, f, 0);
}

// ------------------------------------------------------------------ text fitting
// Every font the UI may use, largest first. Fitting walks down this list from a starting font and takes the first
// one that shows the text on ONE line inside its box (lv_txt_get_size), so a title never wraps mid-word and never
// gets an ellipsis while a smaller font would fit. font_mont_b130 only has band letters (V1 band), font_mont_b100
// only digits, band letters and "-.: NESWV", and the bold
// fonts have no LV_SYMBOL glyphs: a font missing any glyph of the text is skipped. Labels stay content-sized (LVGL
// never wraps them); the caller centres them in their box. Only long descriptive texts (wrap2) may use two lines,
// and then only split at a space.
static const lv_font_t* const FONTS[] = {&font_mont_b130, &font_mont_b116, &font_mont_b100, &font_mont_b56, &font_mont_b48, &font_mont_b32,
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
static void moveSlot(Slot& s, int x, int w);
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
static uint32_t longMs = 0;
static void toast(const char* t);
static void screenToast(const char* t, uint32_t ms = 2500);
static bool gIdleShowsSens = false;            // the idle screen shows the sensitivity / sweep mode right now (updateIdle): a long press then needs no toast
static int gIdleCity = -1;                     // Uniden sensitivity on the idle screen, -1 = can't change it now                    // a long press just fired: ignore the click that follows its release

static void tapEvent(lv_event_t* e) {
  lv_event_code_t code = lv_event_get_code(e);
  lv_indev_t* in = lv_indev_get_act();
  if (code == LV_EVENT_PRESSED) {
    if (in) lv_indev_get_point(in, &pressPt);
    return;
  }
  if (code != LV_EVENT_CLICKED) return;
  if (longMs && millis() - longMs < 3000) { longMs = 0; return; }
  longMs = 0;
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
#if THEME_STRATA
  // Strata secondary screens use flat, square controls rather than legacy rounded tiles.
  lv_obj_set_style_bg_color(t.btn, C(strata::bg), 0);
  lv_obj_set_style_radius(t.btn, 0, 0);
#else
  #if THEME_NEXUS
  lv_obj_set_style_radius(t.btn, nexus::style::lvglTileRadius, 0);
#elif THEME_HORIZON
  lv_obj_set_style_radius(t.btn, hzStyle::nativeMenuRadius, 0);
#elif THEME_SCOPE
  lv_obj_set_style_radius(t.btn, scopeStyle::menuRadius, 0);
#elif THEME_REDLINE
  lv_obj_set_style_radius(t.btn, redlineStyle::nativeMenuRadius, 0);
#elif THEME_VALENTINE
  lv_obj_set_style_radius(t.btn, valentineStyle::nativeMenuRadius, 0);
#elif THEME_CLASSIC
  lv_obj_set_style_radius(t.btn, classicStyle::nativeMenuRadius, 0);
#else
  lv_obj_set_style_radius(t.btn, unidenStyle::nativeMenuRadius, 0);
#endif
#endif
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
struct Status { lv_obj_t* dot; Slot txt; Slot phone; lv_obj_t* icon; lv_obj_t* iconBtn; lv_obj_t* wifi; int maxW, y, cy, phoneKey; };
static Status statusMake(lv_obj_t* scr, int maxW, int cy = TOPBAR_H / 2, uint32_t acc = COL_TEXT) {   // cy: centre line (the menu button's)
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
  st.wifi = label(scr, &lv_font_montserrat_24, COL_TEXT, LV_SYMBOL_WIFI);   // only while Wi-Fi is connected
  lv_obj_add_flag(st.wifi, LV_OBJ_FLAG_HIDDEN);
  return st;
}
static void statusUpdate(Status& st, const View& v) {
  const bool shot = ::gShot;
  // Dot: green = linked and the detector is sending data; amber = linked but no data; red = not connected (searching);
  // grey = Radar Link turned off in the menu (on purpose)
  uint32_t c = shot ? 0x3CE65A : !v.linkOn ? 0x5A5A5A : !v.connected ? 0xFF5A4F : v.mode == M_NODATA ? 0xFFB000 : 0x3CE65A;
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
  // Escort names are long ("MaxCam 360c"): where the full name doesn't fit (portrait next to "No phone"), show the model's
  // first word ("MaxCam", "Redline") rather than a clipped "MaxCam 360".
  if (gEscActive && gModelTxt[0] && strchr(gModelTxt, ' ') && strcmp(shortDet, "No data")) {
    size_t n = (size_t)(strchr(gModelTxt, ' ') - gModelTxt); if (n >= sizeof shortDet) n = sizeof shortDet - 1;
    memcpy(shortDet, gModelTxt, n); shortDet[n] = 0;
  }
  const char* t = (v.connected || shot) ? det : nullptr;
  char down[40];                                      // link down: "Searching for V1", "Connecting to R8W", "Pairing refused", "Link off"
  if (!t) {
    char mdl[16]; lt::model(mdl, sizeof mdl, gModelTxt);
    lt::bar(down, sizeof down, v.linkOn, gLinkPhase, mdl);
    t = down;
  }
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
  const bool wf = gWifiIcon;                          // Wi-Fi icon left of the phone icon, only while connected
  const int wfW = wf ? textW(LV_SYMBOL_WIFI, &lv_font_montserrat_24) + 10 : 0;
  show(st.wifi, wf);
  if (wf) lv_obj_set_pos(st.wifi, 36 + avail - phoneW - 6 - PHONE_ICON_W - wfW, st.cy - lv_font_montserrat_24.line_height / 2);
  const int tw = avail - phoneW - 6 - PHONE_ICON_W - 14 - wfW;
  if (st.txt.w != tw) { st.txt.w = tw; lv_obj_set_width(st.txt.box, tw); }
  if (t == det && !fitOne(det, tw, st.txt.h, &lv_font_montserrat_20)) t = shortDet;
  else if (t == down && !fitOne(down, tw, st.txt.h, &lv_font_montserrat_20)) {   // a long model: its first word, then none
    char mdl[16], w1[16]; lt::model(mdl, sizeof mdl, gModelTxt); lt::firstWord(w1, sizeof w1, mdl);
    lt::bar(down, sizeof down, v.linkOn, gLinkPhase, w1);
    if (!fitOne(down, tw, st.txt.h, &lv_font_montserrat_20)) lt::bar(down, sizeof down, v.linkOn, gLinkPhase, "");
  }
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
  uint8_t lay = 0; int subY = 0, subX = 0, subW = 0, modeY = 0;    // 0 box, 1 V1 (note line at the bottom, below the counter), 2 no box
  esc::SpeedSeen spd;                   // Escort family: a speed came in on this link, so the speed box shows
  Seg7 bogey;                           // Valentine 1: its bogey counter, in place of the box
} I;

static void goPage(intptr_t p) { page = (Page)p; }

// Long-press the idle screen to step the detector's sensitivity, the way its own button does. A screen note says why
// nothing changed, and names the new mode unless the idle screen already shows it (gIdleShowsSens). Where no mode write
// is known for the detector (DS1) the long press does nothing at all: only a log line, no pop-up.
// Valentine 1 (like JBV1): All Bogeys -> Logic -> Advanced Logic; the bogey counter shows A, l or L.
// Uniden: Highway -> City -> Auto -> Advanced (Settings1 byte 1, BTreqSETC:1=n, verified on an R8W); the mode
// text changes when the detector's settings are read back.
// Escort: steps through the values the detector lists (00 01 06 05 on ours).
// Cobra: Auto -> Low -> Medium -> High -> Extreme (F5 03 83 01 <val>, esc::cobraSensNext). The mode on screen changes
// only when the detector's settings report comes back (read again 400 ms after the write), not on the tap.
static void idleLongPress() {
  longMs = millis() | 1;                           // the release that follows must not open the menu
  char t[48];
#if DETECTOR_V1
  if (gV1Active) {
    static const char* const nm[] = {"?", "All Bogeys", "Logic", "Advanced Logic"};
    const uint8_t cur = gV1Mode;
    const int nx = cur == 1 ? 2 : cur == 2 ? 3 : 1;
    gV1ModeReq = nx;
    dlog("[ui] long press: V1 mode %s -> %s", v1::modeName(cur), v1::modeName((uint8_t)nx));
    if (!gIdleShowsSens) { snprintf(t, sizeof t, "V1: %s", nm[nx]); screenToast(t); }   // the bogey digit (A, L, l) already shows it
    return;
  }
#endif
  if (gEscActive && gEscCobra) {
    const int cur = gEscSens, nx = esc::cobraSensNext(cur);
    if (nx < 0) { screenToast("Cobra mode not read yet"); return; }
    dlog("[ui] long press: Cobra mode %s -> %s", esc::cobraSensName(cur) ? esc::cobraSensName(cur) : "?", esc::cobraSensName(nx));
    gEscSensReq = nx;
    if (!gIdleShowsSens) { snprintf(t, sizeof t, "Mode: %s", esc::cobraSensName(nx)); screenToast(t); }
    return;
  }
  if (gEscActive) {
    const int cur = gEscSens; const int n = gEscSensN;
    if (cur < 0 || n == 0) { screenToast("Escort sensitivity not read yet"); return; }
    if (!gEscLogin) { screenToast("Escort hasn't finished its login yet"); return; }
    int k = 0; while (k < n && gEscSensList[k] != cur) k++;
    const int nx = gEscSensList[(k + 1) % n];
    dlog("[ui] long press: Escort sensitivity %s -> %s", esc::sensName(cur) ? esc::sensName(cur) : "?", esc::sensName(nx) ? esc::sensName(nx) : "?");
    gEscSensReq = nx;
    if (!gIdleShowsSens) { snprintf(t, sizeof t, "Sensitivity: %s", esc::sensName(nx) ? esc::sensName(nx) : "next"); screenToast(t); }
    return;
  }
  if (gIdleCity < 0) {
    const Snap z = snap();
    if (z.connected && ds1Now()) { dlog("[ui] long press: DS1 mode not changed (write not known)"); return; }   // no pop-up
    screenToast(!z.connected ? "Detector not connected" : "Sensitivity not read yet");
    return;
  }
  const int nx = (gIdleCity + 1) & 3;
  dlog("[ui] long press: sensitivity %s -> %s", r8::CITY_NAMES[gIdleCity & 3], r8::CITY_NAMES[nx]);
  queueDetectorSetting(r8::S_CITY_MODE, nx);
  if (!gIdleShowsSens) { snprintf(t, sizeof t, "Sensitivity: %s", r8::CITY_NAMES[nx]); screenToast(t); }   // Scan display: the change isn't visible, so say it
}

static void buildIdle(lv_obj_t* scr, const r8::DetSettings& d) {
  I = Idle();
  const int W = t4::width(), H = t4::height();
  const bool por = t4::portrait();
  const uint32_t acc = accentRGB(d);
  I.left = d.leftDisplay; I.dmode = d.displayMode; I.scanIcon = d.scanIcon;
  onTap(scr, "screen (menu)", goPage, PG_MENU);
  lv_obj_add_event_cb(scr, [](lv_event_t*) { idleLongPress(); }, LV_EVENT_LONG_PRESSED, nullptr);

  // top bar: status | scan icon | menu button
  lv_obj_t* mb = menuButton(scr, acc);
  onTap(mb, "menu button", goPage, PG_MENU);
  const int heartX = W - MENUBTN_W - 10 - 16 - 32;
  I.st = statusMake(scr, heartX - 12 - 12, 6 + MENUBTN_H / 2, acc);
  const int barBottom = 6 + MENUBTN_H;

  // left box (square-ish), frame in the detector's colour
  int bw = unidenStyle::nativeInfoW, bh = unidenStyle::nativeInfoH, bx = unidenStyle::nativeInfoX, by = barBottom + (H - barBottom - bh) / 2;
  if (por) { bw = unidenStyle::portraitInfoW; bh = unidenStyle::portraitInfoH; bx = (W - bw) / 2; by = barBottom + unidenStyle::portraitInfoTop; }
  I.boxO = box(scr, bx, by, bw, bh, 0x000000, unidenStyle::nativeInfoRadius);
  lv_obj_set_style_border_color(I.boxO, C(acc), 0);
  lv_obj_set_style_border_width(I.boxO, unidenStyle::nativeInfoStroke, 0);
  const int ix = bx + 16, iw = bw - 32;                       // inside the frame
  const bool hasTop = d.leftDisplay == r8::LD_SPEED_COMPASS && !gV1Active;
  I.top = slot(scr, ix, by + 10, iw, 40, acc);
  I.unit = slot(scr, ix, by + bh - 50, iw, 40, acc);
  if (hasTop) I.big = slot(scr, ix, by + 52, iw, bh - 104, COL_TEXT);
  else I.big = slot(scr, ix, by + 12, iw, bh - 64, COL_TEXT);
  {                                                          // V1 bogey counter: one big digit, centred
    const int gh = por ? 300 : 260, gw = gh * 60 / 100;
    seg7Make(scr, I.bogey, (W - gw) / 2 + gw / 14, barBottom + (H - barBottom - gh) / 2, gw, gh);
    seg7Show(I.bogey, false);
  }

  // idle area: scan bar, or the sensitivity mode
  int ax, aw, acy;
  if (por) { ax = 20; aw = W - 40; acy = by + bh + (H - (by + bh)) / 2; }
  else { ax = bx + bw + 20; aw = W - ax - 16; acy = by + bh / 2; }
  // the mode slot is 124 px tall so an Escort's sensitivity word can use the 100 px font like LASER; centre unchanged
  I.mode = slot(scr, ax, acy - 69, aw, 124, acc);
  I.sub = slot(scr, ax, acy + 30, aw, 56, COL_GREY); I.subY = acy + 30; I.subX = ax; I.subW = aw; I.modeY = acy - 69;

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
  gIdleCity = (s.connected && d.valid && !ds1Now() && !gV1Active && !gEscActive) ? d.cityMode : -1;   // for the long press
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
      if (data && r8::speedAvailable(t.hasSpeed, s.det)) snprintf(big, sizeof big, "%d", r8::displaySpeed(t.speed, s.det));
      strcpy(unit, d.kmh ? "KM/H" : "MPH");
      if (I.left == r8::LD_SPEED_COMPASS) strlcpy(top, data && t.hasHeading ? t.heading.c_str() : "--", sizeof top);
  }
  slotText(I.big, big, &font_mont_b100);
  slotText(I.top, top, &font_mont_b32);
  slotText(I.unit, unit, &font_mont_b32);
  lv_obj_set_style_border_color(I.boxO, C(acc), 0);
  // Valentine 1: no box (its voltage isn't worth the space), just its bogey counter as the V1 shows it
  const bool v1 = gV1Active;
  // Escort family (Cobra RAD 700i): no speed over Bluetooth, so no empty box until one has sent a speed on this link
  const bool boxOn = !v1 && esc::showSpeedBox(gEscActive, I.spd.update(v.connected, data && t.hasSpeed));
  show(I.boxO, boxOn); show(I.big.box, boxOn); show(I.top.box, boxOn); show(I.unit.box, boxOn);

  // idle area
  char m[24] = "", sub[72] = "";
  uint32_t mc = acc;
  bool scanOn = false, sensText = false;           // sensText: the big word is the sensitivity mode
  // Status words with a short line below (src/core/link_text.h, the same words on every screen)
  const bool linkDown = !v.linkOn || !v.connected || v.mode == M_NODATA;
  if (linkDown) {
    char mdl[16]; lt::model(mdl, sizeof mdl, gModelTxt);
    lt::idle(m, sizeof m, sub, sizeof sub, v.linkOn, v.connected, v.mode == M_NODATA, gLinkPhase, mdl, v.dataAgeS, v.upAgeS);
    mc = !v.linkOn || !v.connected ? COL_GREY : 0xFFB000;
  }
  // DS1: no scanning bar on the display (the sensitivity goes there once its byte is mapped)
  else if (I.dmode == r8::DM_SCAN && !ds1Now() && !gV1Active && !gEscActive) { scanOn = true; }
  // Time display: the detector sends no clock over Bluetooth, so the sensitivity shows there, as with Mode.
  // DS1: its sensitivity byte isn't mapped yet (a DS1 set to Custom read as "Highway"), so nothing rather than a wrong mode
  else if (ds1Now()) { m[0] = 0; }
  // Escort: the sensitivity read from the detector (setting 01, esc::sensName; Cobra: esc::cobraSensName); nothing until read
  else if (gEscActive) { const char* sn = esc::sensNameFor(gEscSens, gEscCobra); strlcpy(m, sn ? sn : "", sizeof m); sensText = m[0] != 0; }
  // Valentine 1: no Uniden settings (scan bar, city mode) exist, so nothing instead of a Uniden default
#if DETECTOR_V1
  else if (gV1Active) { m[0] = 0; }               // the bogey counter already shows it (A, l, L)
#endif
  else { strlcpy(m, r8::CITY_NAMES[d.cityMode & 3], sizeof m); sensText = true; }
  uint32_t subC = COL_GREY;
  if (!sub[0] && pairingActive() && !::gShot) {      // pairing mode: say so where it's easy to see
    int ps = pairingSecsLeft();
    snprintf(sub, sizeof sub, "Pairing mode %d:%02d: connect the phone now", ps / 60, ps % 60);
    subC = COL_PAIR;
  }
  setColor(I.sub.l, subC);
  show(I.heart, false && I.scanIcon && v.connected && v.mode != M_NODATA && (millis() / 600) % 2 == 0);
  setColor(I.mode.l, mc);
  slotText(I.mode, m, gEscActive && sensText ? &font_mont_b100 : &font_mont_b56, &font_mont_b32);   // bold at every size ("Advanced" too)
  slotText(I.sub, sub, &lv_font_montserrat_24, F_MIN, true);
  show(I.sub.l, sub[0] != 0);
  // Valentine 1: the bogey counter fills the middle, so it only shows when there is no status word (SEARCHING,
  // NO DATA, ...) to put there; a note line (pairing mode) moves below it
  seg7Show(I.bogey, v1 && !m[0]);
  gIdleShowsSens = !linkDown && (v1 ? !m[0] : sensText);     // long press: no toast when the screen shows the change
  if (v1 && !m[0]) seg7Set(I.bogey, data ? v1BogeyNow() : 0x40, acc);
  const uint8_t lay = v1 ? 1 : boxOn ? 0 : 2;
  if (lay != I.lay) {                           // no box: the status word and note line centre on the screen
    I.lay = lay;
    const int W = t4::width(), H = t4::height(), cy = (6 + MENUBTN_H + H) / 2;   // middle below the top bar
    const bool wide = lay != 0;
    lv_obj_set_y(I.sub.box, lay == 1 ? H - I.sub.h - 4 : lay == 2 ? cy + 30 : I.subY);
    moveSlot(I.sub, wide ? 20 : I.subX, wide ? W - 40 : I.subW);
    lv_obj_set_y(I.mode.box, lay == 1 ? (H - I.mode.h) / 2 : lay == 2 ? cy - 69 : I.modeY);
    moveSlot(I.mode, wide ? 20 : I.subX, wide ? W - 40 : I.subW);
    lv_obj_set_x(I.sub.box, wide ? 20 : I.subX); lv_obj_set_x(I.mode.box, wide ? 20 : I.subX);
  }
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
  // Valentine 1: the other alerts as one line of up to 3 (direction, band, frequency, thin meter under), centred
  // between the strength bar and the buttons. Ordered like JBV1: band (laser, Ka, K, X), then strength; muted last.
  Slot ex[3]; lv_obj_t* exSeg[3][8] = {}; int exW = 0;
  lv_obj_t *btnMute = nullptr, *btnLock = nullptr, *lblMute = nullptr, *lblLock = nullptr;
  int aw = 160, ah = 200, btnH = 72, muteW = 0;
  int colX = 0, colW = 0;               // column right of the arrow; without an arrow band/freq/mute use the full width
  bool por = false, wide = false;
  int top = 0, btnY = 0, ax = 14, layRows = -1, barH = 28;
  int headY = 0, freqY = 0, headKey = -1;      // portrait: arrow row top, frequency top; band/mute placement cache
  bool muteOn = true;                          // the mute / jammer state line has text: else its room goes to the band
  bool noBar = false;                          // laser (laserNoBar, not V1): no strength bar, its room goes to the state line
  int rowBandW = 0, rowBandWide = 0;           // alert row band width: normal, and over the frequency and mini bar (laser)
  char lastArrow = 0; uint32_t lastArrowCol = 1;
  char muteCmd[24] = "", lockCmd[32] = "";
  int lockShown = -1;
  uint32_t toastMs = 0;
  bool v1 = false;                      // Valentine 1 linked when the screen was built: bigger band, bogey counter
  Seg7 bogey; int bogeyW = 0, bogeyH = 0, bandY = 0;
} A;

static void drawArrow(char dir, uint32_t col) {
  if (!A.canvas || (dir == A.lastArrow && col == A.lastArrowCol)) return;
  A.lastArrow = dir; A.lastArrowCol = col;
  lv_canvas_fill_bg(A.canvas, lv_color_black(), LV_OPA_COVER);
#if THEME_NEXUS
  {
  lv_draw_rect_dsc_t r; lv_draw_rect_dsc_init(&r); r.bg_opa=LV_OPA_COVER;
  for(int i=0;i<4;i++){
    const auto a=nexus::arrow({0,0,A.aw,A.ah},i);r.bg_color=C(nexus::active(dir,i)?col:0x4A4A4E);
    lv_point_t p[3]={{(lv_coord_t)a.a.x,(lv_coord_t)a.a.y},{(lv_coord_t)a.b.x,(lv_coord_t)a.b.y},{(lv_coord_t)a.c.x,(lv_coord_t)a.c.y}};
    lv_canvas_draw_polygon(A.canvas,p,3,&r);lv_canvas_draw_rect(A.canvas,a.tail.x,a.tail.y,a.tail.w,a.tail.h,&r);
  }
  r.bg_color=C(0xF4EFE3);r.radius=LV_RADIUS_CIRCLE;lv_canvas_draw_rect(A.canvas,A.aw/2-4,A.ah/2-4,8,8,&r);
  return;
  }
#endif
  if (dir != 'F' && dir != 'R' && dir != 'S') return;
  lv_draw_rect_dsc_t r;
  lv_draw_rect_dsc_init(&r);
  r.bg_color = C(col);
  r.bg_opa = LV_OPA_COVER;
  const int w = A.aw, h = A.ah, cx = w / 2;
  if (dir == 'S') {                                          // side: double-headed horizontal arrow
    const int cy = h / 2, hw = w * unidenStyle::sideHeadWidthPct / 100, hh = h * unidenStyle::sideHeadHeightPct / 100, sh = h * unidenStyle::sideShaftPct / 100;
    lv_point_t l[3] = {{0, (lv_coord_t)cy}, {(lv_coord_t)hw, (lv_coord_t)(cy - hh)}, {(lv_coord_t)hw, (lv_coord_t)(cy + hh)}};
    lv_point_t rr[3] = {{(lv_coord_t)(w - 1), (lv_coord_t)cy}, {(lv_coord_t)(w - 1 - hw), (lv_coord_t)(cy - hh)}, {(lv_coord_t)(w - 1 - hw), (lv_coord_t)(cy + hh)}};
    lv_canvas_draw_polygon(A.canvas, l, 3, &r);
    lv_canvas_draw_polygon(A.canvas, rr, 3, &r);
    lv_canvas_draw_rect(A.canvas, hw - 2, cy - sh, w - 2 * hw + 4, 2 * sh, &r);
    return;
  }
  const int head = h * unidenStyle::headHeightPct / 100, hw = w * unidenStyle::headWidthPct / 100, sw = w * unidenStyle::nativeShaftPct / 100;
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

// A short note over whatever page is showing (LVGL's top layer, so it survives a page change), e.g. the idle long press
// "Sensitivity: City". Hidden again by screenToastTick after ms.
static lv_obj_t* gToastBox = nullptr;
static lv_obj_t* gToastL = nullptr;
static uint32_t gToastMs = 0, gToastFor = 0;
static void screenToast(const char* t, uint32_t ms) {
  const int W = t4::width(), H = t4::height();
  if (!gToastBox) {
    gToastBox = lv_obj_create(lv_layer_top());
    lv_obj_clear_flag(gToastBox, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(gToastBox, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(gToastBox, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(gToastBox, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(gToastBox, C(0xFFB000), 0);
    lv_obj_set_style_border_width(gToastBox, 3, 0);
    lv_obj_set_style_radius(gToastBox, 14, 0);
    lv_obj_set_style_pad_all(gToastBox, 0, 0);
    gToastL = lv_label_create(gToastBox);
    lv_obj_set_style_text_color(gToastL, C(0xFFB000), 0);
    lv_obj_set_style_text_align(gToastL, LV_TEXT_ALIGN_CENTER, 0);
  }
  const int bw = W - 40, bh = 76;
  lv_obj_set_size(gToastBox, bw, bh);
  lv_obj_set_pos(gToastBox, 20, (H - bh) / 2);       // middle of the screen, sized for the current orientation
  fitText(gToastL, t, bw - 20, bh - 10, &font_mont_b32, &lv_font_montserrat_20);
  lv_obj_align(gToastL, LV_ALIGN_CENTER, 0, 0);       // the label sizes to its text, centred in the box
  lv_obj_clear_flag(gToastBox, LV_OBJ_FLAG_HIDDEN);
  gToastMs = millis() | 1; gToastFor = ms;
}
static void screenToastTick() {
  if (gToastMs && millis() - gToastMs > gToastFor) { gToastMs = 0; if (gToastBox) lv_obj_add_flag(gToastBox, LV_OBJ_FLAG_HIDDEN); }
}
// Brief feedback after MUTE / LOCK OUT on the alert screen; on any other page (picker, colors, idle) the screen note.
// (A.toast belongs to the alert screen, which is deleted when another page is built.)
static void toast(const char* t) {
  if (cur != K_ALERT || !A.toast.box) { screenToast(t); return; }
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
  const bool escLock = which == 1 && !strncmp(c, "ESCreqLOCK", 10);
  if (which == 1 && gEscActive && !escLock) { A.lockCmd[0] = 0; return; }   // Escort / Cobra: never a Uniden lock-out command
  queueDetectorCommand(c);
  // Cobra: a lock-out is kept by GPS position and applies on the next encounter, so the alert on show keeps alerting
  if (escLock) toast(c[11] == '1' ? "Locks out next time" : "Unlock sent");
  if (!strncmp(c, "BTreqMMEM:0", 11)) gUnlockMs = millis();
  if (!strcmp(c, "BTreqMUTE:4")) { gDisarmMs = millis(); if (A.lblMute) lv_label_set_text(A.lblMute, LV_SYMBOL_MUTE " MUTE"); strcpy(A.muteCmd, "BTreqMUTE:1"); }
  else if (which == 0) {
    gMutePend = !strcmp(c, "BTreqMUTE:1") ? 1 : 0;
    gMutePendMs = millis();
    muteUser(gMutePend == 1);                // a manual mute survives Quiet Ride (core/mute_service.h)
    strcpy(A.muteCmd, gMutePend ? "BTreqMUTE:0" : "BTreqMUTE:1");
    const bool escLatch = gEscActive && !gEscToggle;   // Redline / MaxCam: no unmute command, the button just says Muted
    if (escLatch && gMutePend) A.muteCmd[0] = 0;       // (a Cobra: UNMUTE sends 9E 00)
    if (A.lblMute) lv_label_set_text(A.lblMute, escLatch && gMutePend ? "Muted" : gMutePend ? LV_SYMBOL_VOLUME_MAX " UNMUTE" : LV_SYMBOL_MUTE " MUTE");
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
  else if (!gEscActive || gEscToggle) toast("already muted (UNMUTE button to unmute)");   // Redline / MaxCam: the button already says Muted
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
static const int EX_TXT_H = 30, EX_SEG_H = 6, EX_H = EX_TXT_H + 3 + EX_SEG_H;   // V1 extras line
static const uint32_t V1_EXTRA = 0xC8281C;     // V1 extras: dim red (grey when muted)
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
  const int avail = A.btnY - 8 - A.top, rowsH = A.v1 ? EX_H + 8 : n * ROW_H;
  if (A.v1) n = 1;
  int y, barY = 0;
  if (!A.por) {
    // with extra alert rows, give the main frequency whatever height is left over (bigger digits, no empty space)
    // single alert too: start at the big size, so it never draws small and then grows when a second slot appears
    // Valentine 1: MUTED goes under the arrow instead of in the column, so 3 extra rows fit with a full-size frequency
    // no mute / jammer state to show: its line is left out and the frequency gets its room (the band is always tall, bandRoom)
    const int mh = A.v1 || !A.muteOn ? 0 : A.muteTxt.h, nb = (A.v1 || !A.muteOn ? 3 : 4) - (A.noBar ? 1 : 0);
    const int barH = A.noBar ? 0 : A.barH;     // laser: no bar (the state line took its height, updateAlert)
    const int gp = n >= 3 ? 3 : 8;   // three or more extra rows: tighter gaps so the frequency keeps the big font
    int fh = avail - (A.band.h + mh + barH + rowsH) - (n ? nb + 1 : nb) * gp;
    if (fh > 100) fh = 100;
    if (fh < 64) fh = 64;
    setSlotH(A.freq, fh);
    const int colBlocks = A.band.h + A.freq.h + mh + barH;
    int g = (avail - colBlocks - rowsH) / (n ? nb + 1 : nb);
    if (g > 20) g = 20;
    if (g < 2) g = 2;
    const int colH = colBlocks + (nb - 1) * g;
    y = A.top + (n ? g : (avail - colH) / 2);
    const int colY = y;
    lv_obj_set_y(A.band.box, y); A.bandY = y; y += A.band.h + g;
    lv_obj_set_y(A.freq.box, y); y += A.freq.h + g;
    if (!A.v1 && A.muteOn) { lv_obj_set_y(A.muteTxt.box, y); y += A.muteTxt.h + g; }
    barY = y;
    for (int i = 0; i < 8; i++) lv_obj_set_y(A.seg[i], y);
    if (!A.noBar) y += barH + g;
    const int bf = !A.v1 && A.band.h >= 100 && !lv_label_get_text(A.freq.l)[0] ? A.band.h : A.band.h + g + A.freq.h;   // arrow centred on band + frequency (plain laser: on the word)
    int cy = colY + (bf - A.ah) / 2;
    if (cy < A.top) cy = A.top;
    if (!A.v1 && A.band.h >= 100 && !lv_label_get_text(A.freq.l)[0]) {   // plain laser: the arrow and the word sit centred in the free height
      cy = A.top + (avail - A.ah) / 2; if (cy < A.top) cy = A.top;
      lv_obj_set_y(A.band.box, cy + (A.ah - A.band.h) / 2); A.bandY = cy + (A.ah - A.band.h) / 2;
    }
    if (A.canvas) lv_obj_set_y(A.canvas, cy);
    if (A.v1) lv_obj_set_y(A.muteTxt.box, barY + (barH - A.muteTxt.h) / 2);   // V1: MUTED level with the bar, under the arrow
    (void)colH;
  } else {
    // laser (noBar): no bar block and one gap less, the rest spreads over the height
    const int headH = A.ah, barH = A.noBar ? 0 : A.barH, nob = A.noBar ? 1 : 0;
    const int blocks = headH + A.freq.h + barH + rowsH;
    int g = (avail - blocks) / ((n ? 4 : 3) - nob);
    if (g > 36) g = 36;
    if (g < 2) g = 2;
    y = A.top + (n ? g / 2 : (avail - blocks - (2 - nob) * g) / 2);
    if (A.canvas) lv_obj_set_y(A.canvas, y);
    A.headY = y; A.headKey = -1;                         // band + mute: placeHead()
    y += headH + g;
    A.freqY = y;
    lv_obj_set_y(A.freq.box, y); y += A.freq.h + g;
    barY = y;
    for (int i = 0; i < 8; i++) lv_obj_set_y(A.seg[i], y);
    if (!A.noBar) y += barH + g;
  }
  if (A.v1) {                                   // y = just below the bar + gap: centre the line between bar and buttons
    const int barBot = barY + A.barH;   // LVGL's own y is only valid after the next layout pass
    const int ey = barBot + (A.btnY - barBot - EX_H) / 2;
    for (int i = 0; i < 3; i++) {
      lv_obj_set_y(A.ex[i].box, ey);
      for (int k = 0; k < 8; k++) lv_obj_set_y(A.exSeg[i][k], ey + EX_TXT_H + 3);
    }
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
  A.st = statusMake(scr, statusW, TOPBAR_H / 2, accentRGB(d));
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
    A.v1 = gV1Active;
    A.bogeyH = 100; A.bogeyW = A.v1 ? 66 : 0;
    A.band = slot(scr, cx, 0, A.v1 ? cw - A.bogeyW - 10 : cw, A.v1 ? 112 : 64, COL_TEXT);
    A.muteTxt = slot(scr, cx, 0, cw, 56, 0xFFB000);
    A.freq = slot(scr, 12, 0, W - 24, 80, 0xFFB000);
    barX = 12; barW = W - 24; barH = 40;
  } else {
#if THEME_NEXUS
    A.aw = nexus::style::lvglAlertArrowWidth; A.ah = nexus::style::lvglAlertArrowHeight;
#else
    A.aw = 160; A.ah = 170;
#endif
    A.v1 = gV1Active;
    // V1: band and frequency start right beside the arrow, left-aligned, so the gap between them is used
    const int cx = A.ax + A.aw + (A.v1 ? 4 : 14), cw = W - cx - 12;
    const lv_align_t tal = A.v1 ? LV_ALIGN_LEFT_MID : LV_ALIGN_CENTER;
    A.colX = cx; A.colW = cw;
    A.bogeyH = 100; A.bogeyW = A.v1 ? 66 : 0;
    A.band = slot(scr, cx, 0, A.v1 ? cw - A.bogeyW - 10 : cw, A.v1 ? 96 : 60, COL_TEXT, tal);   // V1: 96 leaves the frequency 100 px digits
    A.freq = slot(scr, cx, 0, cw, 76, 0xFFB000, tal);
    A.muteTxt = A.v1 ? slot(scr, A.ax, 0, A.aw, 30, 0xFFB000) : slot(scr, cx, 0, cw, 30, 0xFFB000);
    barX = cx; barW = cw; barH = 28;
  }
  if (A.v1) { seg7Make(scr, A.bogey, A.colX + A.colW - A.bogeyW, 0, A.bogeyW, A.bogeyH); seg7Show(A.bogey, true); }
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
  A.rowBandW = bandW; A.rowBandWide = rw - dirW - 4;
  for (int r = 0; r < 4; r++) {
    A.rowDir[r] = slot(scr, rx, 0, dirW, rh, COL_TEXT);
    A.rowBand[r] = slot(scr, rx + dirW + 4, 0, bandW, rh, COL_TEXT, LV_ALIGN_LEFT_MID);
    A.rowFreq[r] = slot(scr, freqX, 0, freqW, rh, COL_TEXT, LV_ALIGN_LEFT_MID);
    for (int i = 0; i < 8; i++) A.rowSeg[r][i] = box(scr, mx + i * (msw + mgap), 0, msw, rh - 10, COL_UNLIT, 2);
  }
  if (A.v1) {
    A.exW = (W - 24) / 3;
    const int sg = 2, sw = (A.exW - 20 - 7 * sg) / 8;
    for (int i = 0; i < 3; i++) {
      const int x = 12 + i * A.exW;
      A.ex[i] = slot(scr, x, 0, A.exW, EX_TXT_H, V1_EXTRA);
      for (int k = 0; k < 8; k++) A.exSeg[i][k] = box(scr, x + 10 + k * (sw + sg), 0, sw, EX_SEG_H, COL_UNLIT, 2);
    }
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
  moveSlot(A.band, x, A.v1 ? w - A.bogeyW - 10 : w);
  if (A.v1 && A.bogey.c) lv_obj_set_x(A.bogey.c, x + w - A.bogeyW);
  if (!A.por && A.v1) moveSlot(A.muteTxt, A.ax, A.aw);   // V1 landscape: MUTED under the arrow
  else moveSlot(A.muteTxt, x, w);
  if (!A.por) {
    moveSlot(A.freq, x, w);
    placeBar(x, w);
  }
  if (A.canvas) show(A.canvas, arrow);
}

// The band is always the big size (landscape 100 px, portrait beside the arrow 130 px) where the name fits its width
// (Ka, K, X, LASER; long names stay smaller), muted or not (bench: Ka and K at 56 px were too small while muted). A mute /
// jammer state (MUTED, JAMMING ...) gets its own smaller line under the band; with none that line is left out and the
// frequency gets its room. A Valentine 1 keeps its own fixed layout.
static void bandRoom(bool mute, bool tall = false) {
  if (A.v1) return;
  const int h = A.por || tall ? 100 : 76;      // tall: landscape laser, the word LASER at the 100 px size
  if (A.band.h == h && A.muteOn == mute) return;
  A.muteOn = mute;
  setSlotH(A.band, h);
  A.layRows = -1; A.headKey = -1;                 // lay out again (state line in or out)
}
static const lv_font_t* bandFont() {
  if (A.v1) return &font_mont_b130;
  return A.band.h >= 100 ? &font_mont_b130 : A.band.h >= 76 ? &font_mont_b100 : &font_mont_b56;
}

// Portrait: band (and the mute state, when there is one) centred beside the arrow; with no arrow they sit right
// above the frequency instead, so the text block stays together.
static void placeHead(bool mute) {
  if (!A.por) return;
  if (A.v1) mute = true;                 // V1: always keep the MUTED line's room, so muting never moves Ka or the counter
  const int key = (A.wide ? 2 : 0) | (mute ? 1 : 0);
  if (A.headKey == key) return;
  A.headKey = key;
  const int bm = A.band.h + (mute ? 4 + A.muteTxt.h : 0);
  const int y = A.wide ? A.freqY - 8 - bm : A.headY + (A.ah - bm) / 2;
  lv_obj_set_y(A.band.box, y); A.bandY = y;
  lv_obj_set_y(A.muteTxt.box, y + A.band.h + 4);
}

// Long names (GATSO RT4, DS3D HD) on two lines when that gives a bigger font than one line. Portrait only, where
// there is free height: a Uniden's band is centred on the arrow, which is taller than the band slot; a V1's MUTED line
// below the band is empty while not muted. Tight line spacing (the names are capitals, no descenders). Short names and
// muted alerts keep the normal one-line slot, so Ka, K and the counter never move.
static void bandTwoLines(const char* t, bool muteShown, const lv_font_t* from) {
  static int grown = 0, baseY = 0;                 // extra height currently given to the band box, and its normal y
  int room = 0;
  if (A.por && strchr(t, ' ') && !muteShown) room = A.v1 ? A.muteTxt.h + 4 : A.ah - A.band.h - 8;
  const lv_font_t* best = nullptr; int bestSplit = -1, bestLs = 0;
  if (room > 0) {
    const lv_font_t* one = fitOne(t, A.band.w, A.band.h, from);
    const int len = (int)strlen(t);
    for (int i = fontIdx(from); i < NFONTS && (!one || i < fontIdx(one)); i++) {
      const lv_font_t* f = FONTS[i];
      if (!hasGlyphs(t, f)) continue;
      const int lh = f->line_height, ls = -lh / 5;
      if (2 * lh + ls > A.band.h + room) continue;
      int split = -1, bw = 1 << 30;
      for (int k = 1; k + 1 < len; k++) {
        if (t[k] != ' ') continue;
        char a[40]; if (k >= (int)sizeof a) break;
        memcpy(a, t, k); a[k] = 0;
        const int wa = textW(a, f), wb = textW(t + k + 1, f), m = wa > wb ? wa : wb;
        if (m <= A.band.w && m < bw) { bw = m; split = k; }
      }
      if (split >= 0) { best = f; bestSplit = split; bestLs = ls; break; }
    }
  }
  baseY = A.bandY;                                // placeHead / layoutAlert keep the normal y here
  if (best) {
    char out[40]; strlcpy(out, t, sizeof out); out[bestSplit] = '\n';
    const int need = 2 * best->line_height + bestLs, extra = need > A.band.h ? need - A.band.h : 0;
    lv_obj_set_user_data(A.band.l, nullptr);      // bypass fitText's cache; the next one-line text is fitted again
    lv_obj_set_style_text_line_space(A.band.l, bestLs, 0);
    setFont(A.band.l, best); setText(A.band.l, out);
    lv_obj_set_height(A.band.box, A.band.h + extra);
    lv_obj_set_y(A.band.box, A.v1 ? baseY : baseY - extra / 2);   // V1 grows down into the empty MUTED line
    grown = extra ? extra : 1;
  } else if (grown) {
    lv_obj_set_style_text_line_space(A.band.l, 0, 0);
    lv_obj_set_height(A.band.box, A.band.h);
    lv_obj_set_y(A.band.box, baseY);
    lv_obj_set_user_data(A.band.l, nullptr);
    slotText(A.band, t, from);
    grown = 0;
  }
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

// Laser (laserNoBar) on or off: landscape gives the bar's height to the state line; lay out again.
static void setNoBar(bool noBar) {
  if (noBar == A.noBar) return;
  A.noBar = noBar;
  if (!A.por && !A.v1) setSlotH(A.muteTxt, noBar ? 30 + A.barH : 30);   // 30: the landscape state line (buildAlert)
  A.layRows = -1; A.headKey = -1;
}

static void updateAlert(const View& v, const Snap& s) {
  statusUpdate(A.st, v);
  const r8::DetSettings& d = s.det;
  const uint32_t acc = accentRGB(d);
  if (A.toastMs && millis() - A.toastMs > 3500) { show(A.toast.box, false); A.toastMs = 0; }
  if (v.mode == M_CAM) {
    arrowColumn(false);
    setNoBar(false);                                     // the camera layout as before (its bar is hidden below)
    bandRoom(true);                                     // camera: the normal band height (its LIMIT line sits under it)
    layoutAlert(0);
    const std::string camLbl = r8::camLabel(v.camKind);   // known kinds in words, any other kind as sent
    const char* k = camLbl.c_str();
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
  // Escort family: locked out on the detector (its band byte has bit 5 clear: escAlertLocked): grey and LOCKED
  const bool escLocked = escAlertLocked(a);
  if (escLocked) lockedOut = true;
  const uint32_t LOCK_GREY = 0x6E6E6E;
  const uint32_t arrowC = lockedOut ? LOCK_GREY : muted ? dim(arrowRGB(d, bg, a.dir), 45) : arrowRGB(d, bg, a.dir);
  const uint32_t bandC = lockedOut ? LOCK_GREY : muted ? dim(bandRGB(d, bg, a.dir, a.strength), 55) : bandRGB(d, bg, a.dir, a.strength);
  drawArrow(a.dir, arrowC);
  arrowColumn(a.dir == 'F' || a.dir == 'R' || a.dir == 'S');
  // Laser: no strength bar (laserNoBar). Landscape: the state line (JAMMING, DISARMED, MUTED) takes the bar's height
  // and a bigger font; portrait: the bar's row is left out and the state line beside the arrow gets the bigger font.
  // Valentine 1: the bar is only hidden and nothing moves (its MUTED line, bogey counter and extras keep their places).
  const bool hideBar = laserNoBar(a);
  setNoBar(hideBar && !A.v1);
  std::string bn = r8::alertLabel(a);               // "GATSO RT4"; Escort / DS1 "GATSO" stays one word; Cobra LASER (its rate goes below)
  setColor(A.band.l, bandC);
  // Valentine 1 laser: no frequency, so LASER moves down into the frequency line at the big size
  // Landscape laser with no gun name and no rate to show (Uniden, Escort): the band slot grows so LASER gets the
  // 100 px size, at the top of the column like K
  const bool plainLaser = bg == r8::BG_LASER && !(d.laserGunId && a.laserId >= 0 && a.laserId < 20) && r8::laserRateText(a).empty();
  // Portrait photo radar (MRCT, GATSO): the word takes the full-width frequency line at the big size (the band slot
  // beside the arrow is too narrow for it); these alerts carry no frequency to show
  const bool wordInFreq = A.por && !A.v1 && (bg == r8::BG_MRCD || bg == r8::BG_GATSO) && !a.hasFreq;
  const bool v1Word = A.v1 && (bg == r8::BG_MRCD || bg == r8::BG_GATSO) && !a.hasFreq;   // V1 photo radar: the name takes the frequency line
  const bool v1Laser = (A.v1 && bg == r8::BG_LASER && !(d.laserGunId && a.laserId >= 0)) || wordInFreq || v1Word;
  if (A.por) {                                         // the word needs the 100 px font's height; everything else keeps 80
    const int fh = wordInFreq || v1Word ? 104 : 80;
    if (A.freq.h != fh) { setSlotH(A.freq, fh); A.layRows = -1; A.headKey = -1; }
  }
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
  } else strlcpy(st, escLocked ? "LOCKED OUT" : muteName(a.muteVal), sizeof st);
  bandRoom(st[0] != 0, !A.por && (bg == r8::BG_LASER || bg == r8::BG_MRCD || bg == r8::BG_GATSO));   // word bands (LASER, MRCT, GATSO) at the 100 px size                                // the state line in or out (the band stays big)
  slotText(A.band, v1Laser ? "" : bn.c_str(), bandFont());   // V1: band about as tall as its bogey counter
  setColor(A.muteTxt.l, jamming ? 0xFF3B30 : lockedOut ? 0x9A9A9A : v1Look() ? V1_RED : 0xFFB000);
  slotText(A.muteTxt, st, A.noBar ? &font_mont_b48 : &lv_font_montserrat_28, F_MIN, true);
  placeHead(st[0] != 0);
  bandTwoLines(v1Laser ? "" : bn.c_str(), st[0] != 0, bandFont());
  if (A.v1 && A.bogey.c) {                             // bogey counter beside the band, as the V1 shows it
    lv_obj_set_y(A.bogey.c, A.bandY + (A.band.h - A.bogeyH) / 2);
    seg7Set(A.bogey, v1BogeyNow(), muted ? dim(acc, 70) : acc);
  }
  char f[24] = "";
  if (a.hasFreq) snprintf(f, sizeof f, "%.3f", a.freqGhz);
  static const char* const guns[20] = {"Generic laser", "LTI 20/20", "Stalker", "RIEGL", "Laser Ally", "Kustom", "Atlanta",
      "Laveg", "SL700", "SCS-102", "TraffiPat", "Truspeed S", "Stealth", "TruCam", "XLR", "DragonEye",
      "DragonEye", "PoliScan", "Traffistar S350", "Vitronic PoliScan"};
  // Laser: field 5 is a gun ID (names as listed in AegisX86/UnidenR8wlink PROTOCOL.md), shown
  // when the detector's Laser Gun ID setting is on. The R8W's laser test sends ID 1.
  if (bg == r8::BG_LASER && d.laserGunId && a.laserId >= 0 && a.laserId < 20) strlcpy(f, guns[a.laserId], sizeof f);
  if (!f[0]) strlcpy(f, r8::laserRateText(a).c_str(), sizeof f);   // Cobra laser: "100 PPS" on its own line
  const uint32_t fc = v1Look() ? V1_RED : 0xFFB000;                 // frequency: amber, or V1 red
  setColor(A.freq.l, lockedOut ? LOCK_GREY : muted ? (v1Look() ? dim(fc, 55) : 0x8C6A00) : fc);
  if (v1Laser) { strlcpy(f, wordInFreq || v1Word ? bn.c_str() : "LASER", sizeof f); setColor(A.freq.l, bandC); }
  slotText(A.freq, f, !A.por && !A.v1 ? &font_mont_b116 : &font_mont_b100);   // landscape digits try the 116 px font first, then 100; gun names fall to 56 / 48 / 32
  for (int i = 0; i < 8; i++) {
    show(A.seg[i], !hideBar);
    setBg(A.seg[i], i >= a.strength ? COL_UNLIT : lockedOut ? 0x555555 : muted ? dim(segRGB(i), 45) : segRGB(i));
  }
  // rows: the OTHER alerts only (up to 4). The main alert is shown big above and never repeated below, so one
  // Ka ahead never looks like two.
  const int n = (int)s.alerts.alerts.size();
  int others[4]; int nr = 0;
  for (int k = 0; k < n && nr < 4; k++) if (k != p) others[nr++] = k;
  // Valentine 1: the layout always keeps room for 3 extra rows, so a second or third bogey appearing or going away
  // never moves the main alert (only a 5th bogey would)
  if (A.v1) {
    // JBV1 order: band (laser, Ka, K, X), then strength; muted ones last
    auto rank = [&](int k) {
      const r8::Alert& x = s.alerts.alerts[k];
      const int br[] = {4, 2, 3, 3, 1, 0};                 // BG_X, BG_K, BG_MRCD, BG_GATSO, BG_KA, BG_LASER
      const int g = r8::bandGroup(x.band);
      return (x.muted ? 100 : 0) + (g < 6 ? br[g] : 5) * 10 + (8 - x.strength);
    };
    int all[8]; int na = 0;
    for (int k = 0; k < n && na < 8; k++) if (k != p) all[na++] = k;
    for (int i = 1; i < na; i++) for (int j = i; j > 0 && rank(all[j]) < rank(all[j - 1]); j--) { int t = all[j]; all[j] = all[j - 1]; all[j - 1] = t; }
    layoutAlert(1);
    showRows(0);
    // Stable places: a signal keeps the place it first got until it goes away; a gap stays a gap, and new
    // signals fill free places in priority order. So nothing on the line moves while signals come and go.
    // A signal is matched by band and frequency within 5 MHz (V1 frequencies drift a few MHz).
    static int slotKey[3] = {-1, -1, -1};
    auto keyOf = [&](int k) { const r8::Alert& x = s.alerts.alerts[k];
      return (int)r8::bandGroup(x.band) * 100000 + (x.hasFreq ? (int)(x.freqGhz * 1000.0f + 0.5f) % 100000 : 0); };
    int slotIdx[3] = {-1, -1, -1};
    bool used[8] = {};
    for (int i = 0; i < 3; i++) {
      if (slotKey[i] < 0) continue;
      for (int j = 0; j < na; j++) {
        if (used[j]) continue;
        const int kk = keyOf(all[j]);
        if (kk / 100000 == slotKey[i] / 100000 && abs(kk % 100000 - slotKey[i] % 100000) <= 5) {
          slotIdx[i] = all[j]; used[j] = true; slotKey[i] = kk; break;
        }
      }
      if (slotIdx[i] < 0) slotKey[i] = -1;                 // that signal went away (or became the main alert)
    }
    for (int j = 0; j < na; j++) {                        // newcomers, best first, into the free places
      if (used[j]) continue;
      for (int i = 0; i < 3; i++) if (slotKey[i] < 0) { slotIdx[i] = all[j]; slotKey[i] = keyOf(all[j]); used[j] = true; break; }
    }
    const int ne = 3;
    // three fixed places, filled from the left, one font: a second or third signal never moves the first
    const int iw = A.exW;
    for (int i = 0; i < 3; i++) {
      const bool on = i < ne && slotIdx[i] >= 0;
      show(A.ex[i].box, on);
      for (int k = 0; k < 8; k++) show(A.exSeg[i][k], on && !laserNoBar(s.alerts.alerts[slotIdx[i]]));   // laser: no meter
      if (!on) continue;
      const r8::Alert& x = s.alerts.alerts[slotIdx[i]];
      const uint32_t c = x.muted ? LOCK_GREY : V1_EXTRA;
      char t[32];
      if (x.hasFreq) snprintf(t, sizeof t, "%s %s %.3f", dirSym(x.dir), r8::prettyBand(x.band).c_str(), x.freqGhz);
      else snprintf(t, sizeof t, "%s %s", dirSym(x.dir), r8::prettyBand(x.band).c_str());
      const int x0 = 12 + i * iw;
      moveSlot(A.ex[i], x0, iw);
      lv_obj_set_x(A.ex[i].box, x0);
      setColor(A.ex[i].l, c);
      slotText(A.ex[i], t, &lv_font_montserrat_24);
      const int mw = (iw > A.exW ? A.exW : iw) - 20, sg = 2, sw = (mw - 7 * sg) / 8, mx = x0 + (iw - (8 * sw + 7 * sg)) / 2;
      for (int k = 0; k < 8; k++) {
        lv_obj_set_x(A.exSeg[i][k], mx + k * (sw + sg));
        setBg(A.exSeg[i][k], k >= x.strength ? COL_UNLIT : x.muted ? 0x555555 : V1_EXTRA);
      }
    }
    nr = 0;
  } else {
    layoutAlert(nr);
    showRows(nr);
  }
  for (int r = 0; r < nr; r++) {
    const r8::Alert& x = s.alerts.alerts[others[r]];
    const r8::BandGrp xg = r8::bandGroup(x.band);
    char t[16];
    if (x.hasFreq) snprintf(t, sizeof t, "%.3f", x.freqGhz); else t[0] = 0;
    const bool xl = x.muteVal == 3 || x.muteVal == 4 || escAlertLocked(x);               // locked out: grey row
    const uint32_t rc = xl ? LOCK_GREY : 0xC8C8C8;
    setColor(A.rowDir[r].l, xl ? LOCK_GREY : 0xC8C8C8);
    setColor(A.rowBand[r].l, rc);
    setColor(A.rowFreq[r].l, rc);
    // laser row: no mini bar, the band text runs over the (empty) frequency and the bar's place
    const bool xnb = laserNoBar(x);
    moveSlot(A.rowBand[r], 12 + 44 + 4, xnb ? A.rowBandWide : A.rowBandW);   // x as in buildAlert
    slotText(A.rowDir[r], dirSym(x.dir), &lv_font_montserrat_24);
    slotText(A.rowBand[r], r8::alertLabel(x, true).c_str(), &lv_font_montserrat_24);
    slotText(A.rowFreq[r], xnb ? "" : t, &lv_font_montserrat_24);
    for (int i = 0; i < 8; i++) {
      show(A.rowSeg[r][i], !xnb);
      setBg(A.rowSeg[r][i], i >= x.strength ? COL_UNLIT : xl ? 0x555555 : segRGB(i));
    }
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
  const bool locked = a.muteVal == 3 || a.muteVal == 4 || escAlertLocked(a);
  // Escort / Cobra: never a Uniden lock-out command. A Cobra's X and K alerts get LOCK OUT, a locked-out one UNLOCK
  // (F5 01 80 / 81, verified); other Escort-protocol detectors MUTE only. A Valentine 1 has no lock-out.
  const bool lockable = !gV1Active && !gEscActive && (locked || r8::canLockOut(d, a.band));
  std::string code = lockable ? r8::lockoutCode(a.band, a.freqStr) : std::string();
  if (!code.empty()) snprintf(A.lockCmd, sizeof A.lockCmd, "BTreqMMEM:%d,%s", locked ? 0 : 1, code.c_str());
  else if (escLockButton(a)) { snprintf(A.lockCmd, sizeof A.lockCmd, "ESCreqLOCK:%d", locked ? 0 : 1); code = A.lockCmd; }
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
  if (gEscActive && !gEscToggle && isMuted) {      // Redline / MaxCam: no unmute command, so no UNMUTE button (a Cobra: 9E 00)
    A.muteCmd[0] = 0;
    setBtn(A.btnMute, A.lblMute, "Muted", false, acc, true);
  } else setBtn(A.btnMute, A.lblMute, isMuted ? LV_SYMBOL_VOLUME_MAX " UNMUTE" : LV_SYMBOL_MUTE " MUTE", true, acc, isMuted);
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
#if THEME_STRATA
  lv_obj_t* divider=lv_obj_create(scr);
  lv_obj_remove_style_all(divider);
  lv_obj_set_pos(divider,16,y+h-1);
  lv_obj_set_size(divider,w,1);
  lv_obj_set_style_bg_color(divider,C(strata::grey),0);
  lv_obj_set_style_bg_opa(divider,LV_OPA_COVER,0);
  lv_obj_clear_flag(divider,LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
#endif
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
  const int cols = por ? 2 : 3, rows = THEME_STRATA ? (por?5:4) : (por ? 5 : 3);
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
#if THEME_STRATA
  c=at(8);Tile st=tile(scr,c.x,c.y,c.w,c.h,"Home panel",acc);onTap(st.btn,"Home panel",goPage,PG_STRATA);
  backTile(scr,at(9),"EXIT",acc,PG_MAIN,&font_mont_b32);
#else
  backTile(scr, por ? cell(0, rows - 1, cols, rows, y0, cols) : cell(2, 2, cols, rows, y0), "EXIT", acc, PG_MAIN, &font_mont_b56);
#endif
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

// ------------------------------------------------------------------ Cobra settings (Cobra RAD 700i or 490i linked)
// Sensitivity, Quiet Drive, Auto Mute, Laser, Ka, Ka Super Wide, MultaRadar and Display Color (not on the RAD 490i). Every value is the
// detector's own report (settings 8A, band block 8C), never the tap's guess: a tap sends the write (verified from Drive
// Smarter 2026-12-13) and the value changes when the read-back arrives. Not read yet: the tap only says so.
enum CobraTile : uint8_t { CT_SENS, CT_QUIET, CT_AUTOMUTE, CT_LASER, CT_K, CT_KASW, CT_MULTI, CT_COLOR, CT_N };
static Tile cbT[CT_N];
static const char* const CT_TITLE[CT_N] = {"Sensitivity", "Quiet Drive", "Auto Mute", "Laser", "K", "Ka Super Wide", "MultaRadar", "Display Color"};
static bool cobraLinked() { bool l; { Guard gd; l = g.connected; } return l && gEscActive && gEscCobra; }
static int cobraBand(esc::CobraBand f) {           // -1 not read, else esc::cobraBandOn
  const int b0 = gEscBand0, b4 = gEscBand4;
  if (b0 < 0 || b4 < 0) return -1;
  esc::CobraBands c; c.b[0] = (uint8_t)b0; c.b[4] = (uint8_t)b4;
  return esc::cobraBandOn(c, f);
}
static void cobraTap(intptr_t k) {
  if (!cobraLinked()) { toast("Cobra not linked"); return; }
  char t[40]; snprintf(t, sizeof t, "%s not read yet", CT_TITLE[k]);
  auto onOff = [&](int cur, uint8_t n) {
    if (cur < 0) { toast(t); return; }
    dlog("[ui] Cobra %s %s -> %s", CT_TITLE[k], cur ? "on" : "off", cur ? "off" : "on");
    gEscSetReq = (n << 8) | (cur ? 0 : 1);
  };
  auto band = [&](esc::CobraBand f) {
    const int cur = cobraBand(f);
    if (cur < 0) { toast(t); return; }
    const bool on = cur != 1;                       // MultaRadar in an odd state (2): a tap turns it on
    dlog("[ui] Cobra %s -> %s", CT_TITLE[k], on ? "on" : "off");
    gEscBandReq = ((int)f << 1) | (on ? 1 : 0);
  };
  switch (k) {
    case CT_SENS: { const int cur = gEscSens;
      if (!esc::cobraSensName(cur)) { toast(t); return; }
      const int nx = esc::cobraSensNext(cur);
      dlog("[ui] Cobra Sensitivity %s -> %s", esc::cobraSensName(cur), esc::cobraSensName(nx));
      gEscSensReq = nx; break; }
    case CT_QUIET: onOff(gEscQuiet, esc::ST_COBRA_QUIET_DRIVE); break;
    case CT_AUTOMUTE: onOff(gEscAutoMute, esc::ST_COBRA_AUTO_MUTE); break;
    case CT_LASER: band(esc::CB_LASER); break;
    case CT_K: band(esc::CB_K); break;
    case CT_KASW: band(esc::CB_KA_SW); break;
    case CT_MULTI: band(esc::CB_MULTI); break;
    case CT_COLOR: { const int cur = gEscColor;
      if (!gEscColorOk) return;                     // RAD 490i: no display color (the tile is hidden)
      if (!esc::cobraColorName(cur)) { toast(t); return; }
      const int nx = esc::cobraColorNext(cur);
      dlog("[ui] Cobra Display Color %s -> %s", esc::cobraColorName(cur), esc::cobraColorName(nx));
      gEscSetReq = (esc::ST_COBRA_COLOR << 8) | nx; break; }
  }
}
static void buildCobra(lv_obj_t* scr, const r8::DetSettings& d) {
  const int W = t4::width();
  const bool por = t4::portrait();
  const uint32_t acc = accentRGB(d);
  pageTitle(scr, "COBRA SETTINGS", acc, W - 32);
  // landscape 3 x 3 (Back last), portrait 2 x 5 (Back spans the last row)
  const int y0 = 64, cols = por ? 2 : 3, rows = por ? 5 : 3;
  Tile* ts[CT_N];
  for (int k = 0; k < CT_N; k++) {
    const Cell c = cell(k % cols, k / cols, cols, rows, y0);
    cbT[k] = tile(scr, c.x, c.y, c.w, c.h, CT_TITLE[k], acc);
    onTap(cbT[k].btn, CT_TITLE[k], cobraTap, k);
    ts[k] = &cbT[k];
  }
  uniformTitles(ts, CT_N);
  if (por) backTile(scr, cell(0, rows - 1, cols, rows, y0, cols), "Back", acc, PG_FINDDET);
  else backTile(scr, cell(2, rows - 1, cols, rows, y0), "Back", acc, PG_FINDDET);
}
static void updateCobra() {
  const bool lnk = cobraLinked();
  auto onOff = [&](int v) { return !lnk ? "not linked" : v == 1 ? "ON" : v == 0 ? "OFF" : v == 2 ? "Mixed" : "not read yet"; };
  const char* sn = esc::cobraSensName(gEscSens);
  tileValue(cbT[CT_SENS], !lnk ? "not linked" : sn ? sn : "not read yet");
  tileValue(cbT[CT_QUIET], onOff(gEscQuiet));
  tileValue(cbT[CT_AUTOMUTE], onOff(gEscAutoMute));
  tileValue(cbT[CT_LASER], onOff(cobraBand(esc::CB_LASER)));
  tileValue(cbT[CT_K], onOff(cobraBand(esc::CB_K)));
  tileValue(cbT[CT_KASW], onOff(cobraBand(esc::CB_KA_SW)));
  tileValue(cbT[CT_MULTI], onOff(cobraBand(esc::CB_MULTI)));
  const char* cn = esc::cobraColorName(gEscColor);
  tileValue(cbT[CT_COLOR], !lnk ? "not linked" : cn ? cn : "not read yet");
  show(cbT[CT_COLOR].btn, !lnk || gEscColorOk);    // RAD 490i: no display color setting
}

// ------------------------------------------------------------------ detector picker (no restart)
// Lists every Uniden the display can see. Tap one to switch to it. A detector paired with the display before links
// straight away; a new one must be in BT pairing mode. The list and status update live.
static int pLayN = -1;   // tile count the picker is laid out for
static const int PT_MAX = 6;   // picker tiles: up to 6 detectors (2 x 3 portrait, 3 x 2 landscape)
static Tile pT[PT_MAX]; static char pAddr[PT_MAX][18]; static char pName[PT_MAX][20]; static uint8_t pType[PT_MAX]; static lv_obj_t* pStatus = nullptr;
static uint32_t pOpenMs = 0;
// Cobra linked: a Cobra Settings tile beside Back, which then takes one column (the page: buildCobra).
static Tile pBack, pCobra; static bool pCobraOn = false;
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
  if (!pickRequest()) { toast("Can't use that address"); return; }   // cancels a connect or link setup to another detector (ble_task.h)
  dlog("[ui] picked detector %s", pn);
#endif
}
static void buildFindDet(lv_obj_t* scr, const r8::DetSettings& d) {
  const int W = t4::width();
  const uint32_t acc = accentRGB(d);
  pageTitle(scr, "DETECTOR", acc, W - 32);
  pStatus = label(scr, &lv_font_montserrat_24, COL_TEXT, "Searching for detectors");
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
  pBack = backTile(scr, cell(0, 2, 2, 3, y0, 2), "Back", acc, PG_MENU);
  { const Cell q = cell(1, 2, 2, 3, y0);
    pCobra = tile(scr, q.x, q.y, q.w, q.h, "Cobra Settings", acc, &font_mont_b32, false);
    onTap(pCobra.btn, "Cobra Settings", goPage, PG_COBRA);
    lv_obj_add_flag(pCobra.btn, LV_OBJ_FLAG_HIDDEN); pCobraOn = false; }
  if (cur != K_FINDDET) pOpenMs = millis();      // a color rebuild of the open page keeps the tile order
  pLayN = -1;
#if !DEMO_MODE
  if (gPickState == 2 || gPickState == 3 || gPickState == 4 || gPickState == 5) gPickState = 0;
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
  { bool lnk; { Guard gd; lnk = g.connected; }
    const bool q = lnk && gEscActive && gEscCobra;
    if (q != pCobraOn) {
      pCobraOn = q;
      const Cell b = cell(0, 2, 2, 3, 128, q ? 1 : 2);
      lv_obj_set_size(pBack.btn, b.w, b.h); pBack.iw = b.w - 2 * (10 + 3); tileLayout(pBack);
      show(pCobra.btn, q);
    }
  }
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
        // No known name: no tile. A generic "Detector" tile can't tell the user which detector it is.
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
      c.type = (uint8_t)lt::savedAddrType(ord[a], gSavedType); c.seen = millis(); f = n++;
    }
    idx[m++] = f;
  }
  pickLayout(m);
  for (int k = 0; k < PT_MAX; k++) {
    if (k >= m) { pAddr[k][0] = 0; lv_obj_add_flag(pT[k].btn, LV_OBJ_FLAG_HIDDEN); continue; }
    const PickDet& e = l[idx[k]];
    strlcpy(pAddr[k], e.addr, sizeof pAddr[k]); strlcpy(pName[k], e.name, sizeof pName[k]); pType[k] = e.type;   // as scanned: 0 is a public address (Escort), not "unknown"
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
    else if (escName(e.name)) snprintf(v, sizeof v, known ? "paired before" : "tap to connect");   // Escort: no pairing marker known
    else if (e.pairing) snprintf(v, sizeof v, "in pairing mode");
    else if (known) snprintf(v, sizeof v, "paired before");
    else snprintf(v, sizeof v, "needs BT pairing mode");
    if (escName(e.name) && esc::initialSupport(e.name)) strlcat(v, ", initial support", sizeof v);   // Max 4, RAD 490i
    if (strcmp(pT[k].t, t)) { strlcpy(pT[k].t, t, sizeof pT[k].t); tileLayout(pT[k]); }
    tileValue(pT[k], v);
    lv_obj_set_style_border_width(pT[k].btn, cur ? 5 : 3, 0);
    lv_obj_clear_flag(pT[k].btn, LV_OBJ_FLAG_HIDDEN);
  }
  char st[120]; char nm[20]; strlcpy(nm, gPickName, sizeof nm); char* at = strchr(nm, '@'); if (at) *at = 0;
  if (gPickState == 1) snprintf(st, sizeof st, "Connecting to %s", nm);
  else if (gPickState == 3) snprintf(st, sizeof st, "Pairing refused. Turn on BT pairing on the %s.", nm);
  else if (gPickState == 4) snprintf(st, sizeof st, "Display memory full. Forget a detector.");   // the bond store has no room (ble_task.h)
  else if (gPickState == 5) snprintf(st, sizeof st, "The %s needs the Escort app login. Not supported yet.", nm);   // lk::NeedApp
  else if (gPickState == 2) snprintf(st, sizeof st, "Connected to %s.", nm);
  else if (!m) snprintf(st, sizeof st, "Searching for detectors (%u s)", (unsigned)((millis() - pOpenMs) / 1000));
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
static void toggleWifi(intptr_t) {
  if (dg::wifiOn) dg::wifiStop(); else dg::wifiStart(prefs);
  dSeq = 0xFFFFFFFF;
}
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
    snprintf(it, sizeof it, "Wi-Fi: join " BOARD_WIFI_AP_SSID " (pw %s)", dg::apPass);
    packItem(b, sizeof b, ls, it, w);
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
#elif THEME_STRATA
static const char* const LOOK_NAME = "Strata";
#elif THEME_NEXUS
static const char* const LOOK_NAME = "Nexus";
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
#if THEME_STRATA
  gStrataClockSync=false;
#endif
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
  if (code == LV_EVENT_CANCEL) { page = kbTarget == 3 ? PG_STCLOCK : kbTarget == 2 ? PG_STVEH : kbTarget == 0 ? PG_WIFI : PG_UPDATE; return; }
  if (code != LV_EVENT_READY || !kTa) return;
  const char* t = lv_textarea_get_text(kTa);
#if THEME_STRATA
  if(kbTarget==3){bool ok=strata::setLocalClock(t,gStrataZone);strlcpy(gStrataClockMsg,ok?"Clock set.":"Invalid date/time (YYYYMMDDHHMM).",sizeof gStrataClockMsg);page=PG_STCLOCK;return;}
  if(kbTarget==2){strlcpy(gStrataModel,t,sizeof gStrataModel);prefs.putString("stmodel",gStrataModel);page=PG_STVEH;return;}
#endif
  if (kbTarget == 0) { if (t[0]) kbStart(1, t); return; }          // a typed network name: now its password
  saveWifi(kbSsid, t);
  strlcpy(gUpMsg, "Saved. Tap Install to update.", sizeof gUpMsg);
  page = PG_UPDATE;
}
static void buildKeys(lv_obj_t* scr, const r8::DetSettings& d) {
  const int W = t4::width(), H = t4::height();
  const uint32_t acc = accentRGB(d);
  char t[60];
  if(kbTarget==3)strcpy(t,"Local YYYYMMDDHHMM");else if(kbTarget==2)strcpy(t,"Vehicle model");else if (kbTarget == 0) strcpy(t, "Network name"); else snprintf(t, sizeof t, "Password for %s", kbSsid);
  const int sw = 130;
  Slot ttl = slot(scr, 16, 4, W - 32, 48, acc, LV_ALIGN_LEFT_MID);
  slotText(ttl, t, &font_mont_b32, &lv_font_montserrat_20);
  kTa = lv_textarea_create(scr);
  lv_textarea_set_one_line(kTa, true);
  lv_textarea_set_max_length(kTa, kbTarget == 3 ? 12 : kbTarget == 2 ? 23 : kbTarget == 0 ? 32 : 63);
  lv_textarea_set_password_mode(kTa, kbTarget == 1 && !kbShow);
  lv_textarea_set_placeholder_text(kTa, kbTarget == 3 ? "YYYYMMDDHHMM" : kbTarget == 2 ? "type the vehicle model" : kbTarget == 0 ? "type the network name" : "type the password");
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
#if THEME_STRATA
  if(kbTarget==2)lv_textarea_set_text(kTa,gStrataModel);
  if(kbTarget==3){lv_textarea_set_accepted_chars(kTa,"0123456789");lv_keyboard_set_mode(kb,LV_KEYBOARD_MODE_NUMBER);}
#endif
  lv_obj_add_event_cb(kb, kbEvent, LV_EVENT_READY, nullptr);
  lv_obj_add_event_cb(kb, kbEvent, LV_EVENT_CANCEL, nullptr);
}

// ---- the update itself: progress screen, then the result, then a restart
static lv_obj_t *rLine = nullptr, *rErr = nullptr, *rBar = nullptr, *rPct = nullptr, *rHint = nullptr;
static void buildUpRun(lv_obj_t* scr) {
  const int W = t4::width(), H = t4::height();
  Slot ttl = slot(scr, 16, 10, W - 32, 56, 0xFFB000, LV_ALIGN_CENTER);
  slotText(ttl,
#if THEME_STRATA
  gStrataClockSync?"SYNC CLOCK":
#endif
  "SOFTWARE UPDATE", &font_mont_b48, &lv_font_montserrat_24);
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
  if (us.state == upd::S_OK) { setFont(rLine, &font_mont_b48); setColor(rLine, 0x3CE65A); setText(rLine,
#if THEME_STRATA
    gStrataClockSync?"Clock synced. Restarting...":
#endif
    "Updated. Restarting..."); }
  else if (us.state == upd::S_LATEST) { setFont(rLine, &font_mont_b32); setColor(rLine, 0x3CE65A); setText(rLine, "You have the latest version"); }
  else {
    setFont(rLine, &font_mont_b48); setColor(rLine, 0xFF3B30); setText(rLine,
#if THEME_STRATA
    gStrataClockSync?"Clock sync failed":
#endif
    "Update failed");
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

#if THEME_STRATA
#include "t4s3_gfx.h"
#include "t4s3_strata.h"
#endif
#if THEME_NEXUS
#include "t4s3_nexus.h"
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
    case K_IDLE:
#if THEME_STRATA
      stMenuPage=0;stBuildIdle(scr,s.det);
#elif THEME_NEXUS
      nxBuildIdle(scr, s.det);
#else
      buildIdle(scr, s.det);
#endif
      break;
    case K_ALERT:  buildAlert(scr, s.det); break;
#endif
    case K_MENU:
#if THEME_STRATA
      stListBuild(scr,stMenuTap,6);
#else
      buildMenu(scr,s.det);
#endif
      break;
    case K_ORIENT: buildOrient(scr, s.det); break;
#if THEME_GFX
    case K_COLORS: thColorsBuild(scr, s.det); break;
#else
    case K_COLORS:
#if THEME_STRATA
      stListBuild(scr,stColorTap,3);
#else
      buildColors(scr,s.det);
#endif
      break;
#endif
    case K_DIAG:   buildDiag(scr, s.det); break;
    case K_FORGET: buildForget(scr, s.det); break;
    case K_FINDDET: buildFindDet(scr, s.det); break;
    case K_UPDATE: buildUpdate(scr, s.det); break;
    case K_WIFI:   buildWifi(scr, s.det); break;
    case K_KEYS:   buildKeys(scr, s.det); break;
    case K_UPRUN:  buildUpRun(scr); break;
    case K_COBRA:  buildCobra(scr, s.det); break;
#if THEME_STRATA
    case K_STRATA: stSettings(scr,s.det);break;
    case K_STVEH: stVehicle(scr,s.det);break;
    case K_STCLOCK: stClock(scr,s.det);break;
    case K_STALERT: stBuildWarning(scr);break;
    case K_STBRIGHT: stBrightness(scr,s.det);break;
    case K_STLINK: stListBuild(scr,stLinkTap,6);break;
#endif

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
                                   "detector", "update", "wifi", "keyboard", "updating", "cobra", "strata", "strata vehicle", "strata clock", "pi alert", "strata alert", "strata brightness", "strata connections"};
  if (t4::touchLog) Serial.printf("[ui] screen: %s (%dx%d)\n", nm[k], t4::width(), t4::height());
}

// Install latest update: the progress screen, the update task (t4s3_net.h) followed from here, the result, a restart.
// The loop task stays in here until the restart (the update has paused Bluetooth; nothing else needs it meanwhile).
static void runUpdate(const Snap& s) {
  gUpGo = false;
  dlog("[ui] software update: start (Wi-Fi %s)", gWifiSsid);
#if !DEMO_MODE
  linkStopNow("software update");                 // a pairing under way must not hold the BLE task past the update's wait
#endif
  if (!upd::start(gWifiSsid, gWifiPass
#if THEME_STRATA
       ,gStrataClockSync
#endif
       )) {
    strlcpy(gUpMsg, "Could not start the update (out of memory). Restart the display and try again.", sizeof gUpMsg);
    page = PG_UPDATE; rebuild = true;
#if THEME_STRATA
    gStrataClockSync=false;
#endif
    return;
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
#if THEME_STRATA
  gStAccent=strata::colorIndex(prefs.getUChar("staccent",gColSrc?1+(prefs.getUChar("frame",5)&7):0));gStPiMode=strata::piMode(prefs.getUChar("stpimode",0));gStBandMatch=prefs.getBool("stbandmatch",gColSrc!=0);
  gStrataPanel=strata::panel(prefs.getUChar("stpanel",0));gStrataBrand=strata::brand(prefs.getUChar("stbrand",0));
  strlcpy(gStrataModel,prefs.getString("stmodel","").c_str(),sizeof gStrataModel);
  gStrataLogo=strata::logoStyle(prefs.getUChar("stlogo",0)); gStrataZone=strata::zone(prefs.getUChar("stzone",0)); gStrata12h=prefs.getUChar("st12h",1)!=0;
#endif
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
  {
    static uint32_t t = 0;
    if (millis() - t >= 1000) {                   // once a second: the Wi-Fi icon
      t = millis();
#ifndef T4S3_NO_NET
      gWifiIcon = WiFi.status() == WL_CONNECTED || (dg::wifiOn && WiFi.softAPgetStationNum() > 0);
#endif
    }
  }
  screenToastTick();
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
    gBogeyHolding = false; gBogeyHeld = gV1Bogey;
  } else if (v.connected && lastWarnMs && millis() - lastWarnMs < ALERT_HOLD_MS) {
    v = heldView; s.alerts = heldAlerts;             // hold the last alert picture
    gBogeyHolding = true;                            // and the bogey digit that went with it
  } else {
    lastWarnMs = 0; gBogeyHolding = false;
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
    case PG_COBRA:  want = K_COBRA; break;
#if THEME_STRATA
    case PG_STRATA: want=K_STRATA;break;
    case PG_STVEH: want=K_STVEH;break;
    case PG_STCLOCK: want=K_STCLOCK;break;
    case PG_STBRIGHT: want=K_STBRIGHT;break;
    case PG_STLINK: want=K_STLINK;break;
#endif
    default:
#if THEME_STRATA
      if(stSimple(v,s)){want=K_STALERT;break;}
#endif
      want = warn ? K_ALERT : piAlert ? K_PI : K_IDLE;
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
    case K_IDLE:
#if THEME_STRATA
      stUpdateIdle(v,s);
#elif THEME_NEXUS
      nxUpdateIdle(v, s);
#else
      updateIdle(v, s);
#endif
      break;
    case K_ALERT:  updateAlert(v, s); break;
#endif
    case K_MENU:
#if THEME_STRATA
      stMenuUpdate(v,s);
#else
      updateMenu(v);
#endif
      break;
    case K_ORIENT: updateOrient(s.det); break;
#if THEME_GFX
    case K_COLORS: thColorsUpdate(s.det); break;
#else
    case K_COLORS:
#if THEME_STRATA
      stColorUpdate(v,s);
#else
      updateColors(s.det);
#endif
      break;
#endif
    case K_DIAG:   updateDiag(v); break;
    case K_FINDDET: updateFindDet(); break;
    case K_UPDATE: updateUpdate(s.det); break;
    case K_WIFI:   updateWifi(); break;
    case K_COBRA:  updateCobra(); break;

    #if THEME_STRATA
    case K_STALERT: stWarning(v,s);break;
    case K_STLINK: stLinkUpdate(v,s);break;
#endif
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
#if T4_OPTS
// The look's own menu settings for the web installer (theme_opts.h). Same values and saved keys as the screen menus.
static void optList() {
#if THEME_STRATA
  static const char* const radar[] = {"Accent color", "Band colors"};
  static const char* const fmt[] = {"24-hour", "12-hour"};
  const char* zn[strata::ZONE_COUNT]; for (int i = 0; i < strata::ZONE_COUNT; i++) zn[i] = strata::zones[i].name;
  opts::pick("panel", "Home panel", gStrataPanel, strata::panels, strata::PANEL_COUNT);
  opts::pick("make", "Vehicle make", gStrataBrand, strata::brands, strata::MAKE_COUNT);
  opts::text("model", "Model name", gStrataModel);
  opts::pick("logo", "Logo style", gStrataLogo, strata::logoStyles, strata::LOGO_STYLE_COUNT);
  opts::pick("accent", "Accent color", gStAccent, strata::colorNames, strata::COLOR_COUNT);
  opts::pick("radar", "Radar colors", gStBandMatch ? 1 : 0, radar, 2);
  opts::pick("pimode", "Pi indicator", gStPiMode, strata::piModes, 3);
  opts::pick("zone", "Time zone", gStrataZone, zn, strata::ZONE_COUNT);
  opts::pick("clock", "Clock format", gStrata12h ? 1 : 0, fmt, 2);
#elif THEME_HORIZON
  opts::pick("scene", "Scene", gHzScene & 3, HZ_SCENE_NAMES, 4);
#elif THEME_SCOPE
  opts::pick("phos", "Phosphor", gScPh & 3, SC_PH_NAMES, 4);
  opts::onOff("speed", "Speed", gScMph);
  opts::onOff("compass", "Compass", gScCmp);
#else
#if THEME_VALENTINE
  static const char* const part[6] = {"Alert count", "Band letters", "Signal bars", "Arrows", "Icons", "Frequency"};
  const uint8_t* col = gV1Col;
#else
  static const char* const part[6] = {"Arrows", "Info box", "Frequency", "Band badge", "Signal meter", "Text"};
  const uint8_t* col = gRlCol;
#endif
  for (int i = 0; i < 6; i++) { char k[4] = {'c', (char)('0' + i), 0}; opts::pick(k, part[i], col[i] & 7, GX_PAL_NAMES, 8); }
#endif
}
static bool optSet(const char* k, const char* v) {
  int n = 0;
#if THEME_STRATA
  if (!strcmp(k, "panel") && opts::num(v, strata::PANEL_COUNT, n)) { gStrataPanel = n; prefs.putUChar("stpanel", n); }
  else if (!strcmp(k, "make") && opts::num(v, strata::MAKE_COUNT, n)) { gStrataBrand = n; prefs.putUChar("stbrand", n); }
  else if (!strcmp(k, "model") && strlen(v) < sizeof gStrataModel) { strlcpy(gStrataModel, v, sizeof gStrataModel); prefs.putString("stmodel", gStrataModel); }
  else if (!strcmp(k, "logo") && opts::num(v, strata::LOGO_STYLE_COUNT, n)) { gStrataLogo = n; prefs.putUChar("stlogo", n); }
  else if (!strcmp(k, "accent") && opts::num(v, strata::COLOR_COUNT, n)) { gStAccent = n; prefs.putUChar("staccent", n); }
  else if (!strcmp(k, "radar") && opts::num(v, 2, n)) { gStBandMatch = n; prefs.putBool("stbandmatch", gStBandMatch); }
  else if (!strcmp(k, "pimode") && opts::num(v, 3, n)) { gStPiMode = n; prefs.putUChar("stpimode", n); }
  else if (!strcmp(k, "zone") && opts::num(v, strata::ZONE_COUNT, n)) { gStrataZone = n; prefs.putUChar("stzone", n); }
  else if (!strcmp(k, "clock") && opts::num(v, 2, n)) { gStrata12h = n; prefs.putUChar("st12h", n); }
  else return false;
#elif THEME_HORIZON
  if (strcmp(k, "scene") || !opts::num(v, 4, n)) return false;
  hzSetTap(n);
#elif THEME_SCOPE
  if (!strcmp(k, "phos") && opts::num(v, 4, n)) gScPh = n;
  else if (!strcmp(k, "speed") && opts::num(v, 2, n)) gScMph = n;
  else if (!strcmp(k, "compass") && opts::num(v, 2, n)) gScCmp = n;
  else return false;
  prefs.putUChar("scph", gScPh); prefs.putBool("scmph", gScMph); prefs.putBool("sccmp", gScCmp);
#else
  if (k[0] != 'c' || k[1] < '0' || k[1] > '5' || k[2] || !opts::num(v, 8, n)) return false;
#if THEME_VALENTINE
  gV1Col[k[1] - '0'] = n; prefs.putBytes("v1col", gV1Col, 6);
#else
  gRlCol[k[1] - '0'] = n; prefs.putBytes("rlcol", gRlCol, 6);
#endif
#endif
  rebuild = true;
  return true;
}
#endif
static bool command(const char* c) {
#if T4_OPTS
  if (opts::handle(c, optList, optSet)) return true;
#endif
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
#if TEST_HOOKS
  if (!strcmp(c, "longpress")) {                  // the idle screen's long press (same handler, same screen note)
    if (cur != K_IDLE) { Serial.println("@ERR not on the idle screen"); return true; }
    const int was = gV1Mode;
    idleLongPress(); Serial.printf("@OK long press (V1 mode was %d)\n", was); return true;
  }
#endif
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
    else if (!strcmp(p, "cobra")) page = PG_COBRA;
    else { Serial.println("@ERR ui main|menu|orient|colors|diag|forget|finddet|update|wifi|cobra"); return true; }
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
