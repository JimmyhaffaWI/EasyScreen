// cyd_ui.h - the Uniden screens (idle, alert, speed camera, menu pages) drawn for the CYD: 320x240, TFT_eSPI.
// Included by board_ui.h, which core/app.cpp includes after the shared core state (g / Guard / View / buildView / prefs / gLayout ...).
//
// The T4-S3 build draws the same screens with LVGL at 600x450. Here they are redrawn with plain TFT_eSPI calls at 320x240.
// Nothing is repainted unless its content changed (small per-part keys), so the screen does not flicker.
// CYD-only things kept from the original firmware: touch calibration, the four screen layouts (Normal / Flip / HUD /
// HUD flip), the six brightness steps, the Info Box logos and car brands, the per-band colours, the BOOT button.
#pragma once
#include "uniden_settings.h"
#include "net_update.h"
#include "FreeSansBold32pt7b.h"     // big band label (tools/make_gfxfont.py)
#include "../theme_opts.h"
#include "../auto_dim.h"

#ifndef CROWPANEL_STRATA
#define CROWPANEL_STRATA 0
#endif
#if CROWPANEL_STRATA
#include "../crowpanel/strata_geometry.h"
#endif
#ifndef CYD_STRATA
#define CYD_STRATA 0
#endif
#if CYD_STRATA
#include "../strata_layout.h"
#include "../strata_logo.h"
#endif
#ifndef CYD_NEXUS
#define CYD_NEXUS 0
#endif
#if CYD_NEXUS
#include "../nexus_layout.h"
#endif

#if defined(ILI9341_2_DRIVER)
#include "cyd_panel_colors.h"
#define CYD_PANEL_COMPAT 1
#else
#define CYD_PANEL_COMPAT 0
#endif

namespace ui {
#if CYD_PANEL_COMPAT
static cydpanel::Colors panelColors;
#endif
static void panelRotation(int rot) {
#if CYD_PANEL_COMPAT
  panelColors.rotate(tftHW, rot);
#else
  tft.setRotation(rot);
#endif
}
#if CYD_STRATA
static int gStrataPanel=0,gStrataBrand=0,gStrataLogo=0,gStrataZone=0;
static int gStAccent=0,gStPiMode=0;
static bool gStBandMatch=false;
static bool gStrata12h=true,gStrataClockSync=false;
static char gStrataClockMsg[90]="";
static char gStrataModel[24]="";
#include "../strata_data.h"
#endif

// ------------------------------------------------------------------ settings (Preferences namespace "r8cyd")
static int gColSrc = 0;              // "colsrc": 0 = colours follow the detector, 1 = the display's own (per band, "acol" + "frame")
static int gFrameCol = 5;            // "frame": own frame/accent colour, index into r8::BG_PALETTE
static bool gInfoMatch = true;       // "ibmatch": the left box follows the detector's own display setting (else Menu > Info Box)
#if CYD_CLASSIC
#include "../classic_style.h"
#endif
#ifndef CYD_VALENTINE
#define CYD_VALENTINE 0
#endif
#if CYD_VALENTINE
#include "../valentine_style.h"
#endif
#ifndef CYD_REDLINE
#define CYD_REDLINE 0
#endif
#if CYD_REDLINE
#include "../redline_style.h"
#endif
// Valentine One look: its own colours ("v1col"): digits, band letters, signal bars, arrows, icons, frequency text. Index into V1_PAL.
static uint8_t gV1Col[6] = {0, 0, 0, 0, 5, 7};
static const uint8_t V1_DEF[6] = {0, 0, 0, 0, 5, 7};
static const uint32_t V1_PAL[8] = {0xFF1E14, 0xFF8C00, 0xFFDC00, 0x2FD35A, 0x00D2E6, 0x1E78FF, 0xA35BFF, 0xFFFFFF};
static const char* const V1_NAMES[8] = {"Red", "Orange", "Yellow", "Green", "Cyan", "Blue", "Violet", "White"};
// Redline look: its own colours ("rlcol"): arrows, info box, frequency box, band badge, signal meter, text. Index into V1_PAL.
static uint8_t gRlCol[6] = {0, 0, 0, 0, 0, 7};
static const uint8_t RL_DEF[6] = {0, 0, 0, 0, 0, 7};
#ifndef CYD_HORIZON
#define CYD_HORIZON 0
#endif
#if CYD_HORIZON
#include "../horizon_style.h"
#endif
// Horizon look (cyd_horizon.h): its scene ("hzscene": 0 Twilight, 1 Desert, 2 Forest, 3 Midnight).
static uint8_t gHzScene = 0;
static const char* const HZ_SCENE_NAMES[4] = {"Twilight", "Desert", "Forest", "Midnight"};
static const uint32_t HZ_ACC[4] = {0xD5E8FF, 0xFFE1BC, 0xD7F9E7, 0xDFE3FF};
#ifndef CYD_SCOPE
#define CYD_SCOPE 0
#endif
#if CYD_SCOPE
#include "../scope_style.h"
#endif
// Scope look (cyd_scope.h): phosphor colour ("scph": 0 green, 1 cyan, 2 white, 3 night), speed ("scmph") and compass ("sccmp") on/off.
static uint8_t gScPh = 0;
static bool gScMph = true, gScCmp = true;
static const uint32_t SC_HI[4] = {0x39FF6A, 0x3DE8FF, 0xE8F0F2, 0x1FA84A};
static const char* const SC_PH_NAMES[4] = {"Green", "Cyan", "White", "Night"};
static bool v1Look() { return CYD_VALENTINE; }   // the Valentine look is the build you flashed (installer: Look > Valentine One); other builds never use it
static bool gAlertBtns = true;       // "btns": MUTE / LOCK OUT buttons (and tap-to-mute) send commands to the detector

// Info Box choices beyond Speed / Voltage / Compass: logos and car brands, by name (the core reads these for "!list" and "!set info")
static const char* infoName(int v) {
#ifdef HAVE_BRANDS
  if (v >= IB_N && v - IB_N < NBRANDS) return BRANDS[v - IB_N].name;
#endif
  return v < IB_N ? IB_NAME[v] : "";
}
static uint8_t pickList[NBRANDS + 2];
static int NPICK = 0;
static void buildPickList() {
  NPICK = 0;
#if CYD_REDLINE || CYD_SCOPE || CYD_HORIZON          // the Redline, Scope and Horizon looks: no logos or car brands
  return;
#endif
#ifdef HAVE_LOGO1
  pickList[NPICK++] = IB_LOGO1;
#endif
#ifdef HAVE_LOGO2
  pickList[NPICK++] = IB_LOGO2;
#endif
  for (int i = 0; i < NBRANDS; i++) pickList[NPICK++] = (uint8_t)(IB_N + i);
  for (int i = 1; i < NPICK; i++) {                                  // insertion sort by name
    uint8_t v = pickList[i]; int j = i - 1;
    while (j >= 0 && strcasecmp(infoName(pickList[j]), infoName(v)) > 0) { pickList[j + 1] = pickList[j]; j--; }
    pickList[j + 1] = v;
  }
}

static char wifiSsid[40] = "", wifiPass[72] = "";   // home Wi-Fi for software updates (prefs "ssid"/"pass", same keys as the Wi-Fi log page)
static char updMsg[110] = "";

enum Page : uint8_t { PG_MAIN, PG_MENU, PG_LAYOUT, PG_INFO, PG_BRAND, PG_COLORS, PG_DIAG, PG_FORGET, PG_FINDDET, PG_UPDATE, PG_WIFI, PG_KEYS, PG_STVEH, PG_STCLOCK, PG_PANEL };
static Page page = PG_MAIN;
static Page drawn = (Page)255;
static bool needRepaint = true;
static int drawnRot = -1;
#if CROWPANEL_STRATA
static bool nativeStrataDrawn=false;
#endif

// ------------------------------------------------------------------ colours and fonts
static inline uint16_t u565(uint32_t rgb) { return RGB((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255); }
static uint16_t dim565(uint16_t c, int pct) {
  int r = ((c >> 11) & 31) * pct / 100, g = ((c >> 5) & 63) * pct / 100, b = (c & 31) * pct / 100;
  return (uint16_t)((r << 11) | (g << 5) | b);
}
static const uint16_t K_BLACK = 0x0000, K_WHITE = 0xFFFF, K_GREY = RGB(140, 140, 140), K_UNLIT = RGB(38, 38, 38),
                      K_TILE = RGB(28, 28, 28), K_LOCK = RGB(110, 110, 110), K_PHONE = RGB(79, 168, 255),
                      K_NOPHONE = RGB(110, 110, 110), K_AMBER = RGB(255, 176, 0), K_DIMAMBER = RGB(140, 106, 0),
                      K_RED = RGB(255, 59, 48);
// Pi box alerts (spotter_link.h piView): POLICE in police blue, CAMERA in purple, each with a lighter shade for small text
static const uint16_t K_POL = RGB(47, 123, 255), K_POLL = RGB(143, 182, 255), K_CAMP = RGB(176, 102, 255), K_CAMPL = RGB(201, 163, 255);
static PiView gPv;                                       // refreshed by loop(); what the screens show of the Pi box
static uint16_t piCol(char k) { return k == 'C' ? K_CAMP : K_POL; }
static uint16_t piLight(char k) { return k == 'C' ? K_CAMPL : K_POLL; }
static uint16_t piMarkCol() { return gPv.link == 2 ? K_RED : gPv.down ? K_AMBER : K_POLL; }   // amber: an input is down

struct Fnt { const GFXfont* gf; uint8_t font; uint8_t sz; };       // gf: a FreeSans bold face; else a built-in TFT_eSPI font
static const Fnt FB32 = {&FreeSansBold32pt7b, 0, 1}, FB24 = {&FreeSansBold24pt7b, 0, 1}, FB24x2 = {&FreeSansBold24pt7b, 0, 2}, FB18 = {&FreeSansBold18pt7b, 0, 1}, FB12 = {&FreeSansBold12pt7b, 0, 1},
                 FB9 = {&FreeSansBold9pt7b, 0, 1}, F2 = {nullptr, 2, 1}, F1 = {nullptr, 1, 1};
static void setF(const Fnt& f) {
  if (f.gf) tft.setFreeFont(f.gf); else { tft.setFreeFont(nullptr); tft.setTextFont(f.font); }
  tft.setTextSize(f.sz);
}
static int tw(const char* s, const Fnt& f) { setF(f); return tft.textWidth(s); }
static int fh(const Fnt& f) { setF(f); return tft.fontHeight(); }
static void drawT(const char* s, int x, int y, uint8_t datum, uint16_t col, const Fnt& f) {
  setF(f); tft.setTextColor(col); tft.setTextDatum(datum); tft.drawString(s, x, y);
}
// Ink extent of s above (top < 0) and below (bottom > 0) the baseline, from the glyph table. Built-in fonts: the cell.
static void inkV(const char* s, const Fnt& f, int& top, int& bottom) {
  if (!f.gf) { top = -fh(f); bottom = 0; return; }
  top = 0; bottom = 0;
  for (const char* c = s; *c; c++) {
    if ((uint8_t)*c < f.gf->first || (uint8_t)*c > f.gf->last) continue;
    const GFXglyph& g = f.gf->glyph[(uint8_t)*c - f.gf->first];
    if (!g.height) continue;
    top = std::min(top, (int)g.yOffset * f.sz); bottom = std::max(bottom, ((int)g.yOffset + g.height) * f.sz);
  }
}
// The first font in the list whose width (and, when given, ink height) fits; the last one if none does (then the text
// is cut to the width). Height matters: a 24 pt descender ("g" in DragonEye) used to run into the signal bar.
static const Fnt& pick(const char* s, int maxW, const Fnt* const* opts, int n, int maxH = 0) {
  for (int i = 0; i < n; i++) {
    if (tw(s, *opts[i]) > maxW) continue;
    if (maxH) { int t, b; inkV(s, *opts[i], t, b); if (b - t > maxH) continue; }
    return *opts[i];
  }
  return *opts[n - 1];
}
static void cut(char* s, const Fnt& f, int maxW) {
  for (int n = (int)strlen(s); n > 0 && tw(s, f) > maxW; ) s[--n] = 0;
}
// Fitted, clipped text inside a box (clears the box first). The ink is centred vertically inside the box, so text never
// spills into the box above or below (FreeFont middle datums centre the font cell, not the ink).
// A box that changes while it is on screen (speed, band, frequency) is drawn off-screen and pushed in one go, so the old text
// is never seen cleared before the new text appears (that blank was the "jerk"). If the buffer can't be had, it is drawn directly.
#ifndef NO_TEXT_SPRITE
static TFT_eSprite gSpr(&tftHW);
static TFT_eSprite gStrip(&tftHW);
static bool gInStrip = false;          // a whole screen is being composed in strips: no nested sprites, draw straight into `tft`
#else
static const bool gInStrip = false;
#endif
static void textBox(int x, int y, int w, int h, const char* s, uint16_t col, const Fnt* const* opts, int n, uint8_t datum = MC_DATUM, uint16_t bg = K_BLACK) {
#ifndef NO_TEXT_SPRITE
  // CYD Strata text boxes contain exactly two colours. A 1-bpp mask
  // needs at most ~3.5 KB for even the clock, rather than 53 KB in RGB565.
  // The panel expands the mask to the original foreground/background colours.
#if CYD_STRATA && !CROWPANEL_STRATA
  if (!gInStrip && s[0] && w > 0 && h > 0 && w <= 320 && h <= 240) {
    gSpr.setColorDepth(1);
    if (gSpr.createSprite(w, h)) {
      gSpr.fillSprite(0);
#else
  if (!gInStrip && s[0] && w * h <= 14000 && w > 0 && h > 0) {
    gSpr.setColorDepth(16);
    if (gSpr.createSprite(w, h)) {
      gSpr.fillSprite(bg);
#endif
      char t[64]; strlcpy(t, s, sizeof t);
      const Fnt& f = pick(t, w - 2, opts, n, h);
      cut(t, f, w - 2);
      if (f.gf) gSpr.setFreeFont(f.gf); else { gSpr.setFreeFont(nullptr); gSpr.setTextFont(f.font); }
      gSpr.setTextSize(f.sz);
#if CYD_STRATA && !CROWPANEL_STRATA
      gSpr.setTextColor(TFT_WHITE); // mask ink is always ON, even for black text
#else
      gSpr.setTextColor(col);
#endif
      const bool left = datum == TL_DATUM || datum == ML_DATUM || datum == BL_DATUM, right = datum == TR_DATUM || datum == MR_DATUM || datum == BR_DATUM;
      const int px = left ? 1 : right ? w - 1 : w / 2;
      if (f.gf && (datum == ML_DATUM || datum == MC_DATUM || datum == MR_DATUM)) {
        int top, bottom; inkV(t, f, top, bottom);
        gSpr.setTextDatum(left ? L_BASELINE : right ? R_BASELINE : C_BASELINE);
        gSpr.drawString(t, px, (h - (bottom - top)) / 2 - top);
      } else {
        gSpr.setTextDatum(datum);
        gSpr.drawString(t, px, datum == TL_DATUM || datum == TC_DATUM || datum == TR_DATUM ? 0 : h / 2);
      }
#if CYD_STRATA && !CROWPANEL_STRATA
      gSpr.setBitmapColor(col, bg);
#endif
      gSpr.pushSprite(x, y); gSpr.deleteSprite();
      return;
    }
  }
#endif
  tft.fillRect(x, y, w, h, bg);
  if (!s[0]) return;
  char t[64]; strlcpy(t, s, sizeof t);
  const Fnt& f = pick(t, w - 2, opts, n, h);
  cut(t, f, w - 2);
  const bool left = datum == TL_DATUM || datum == ML_DATUM || datum == BL_DATUM, right = datum == TR_DATUM || datum == MR_DATUM || datum == BR_DATUM;
  int px = left ? x + 1 : right ? x + w - 1 : x + w / 2;
  if (f.gf && (datum == ML_DATUM || datum == MC_DATUM || datum == MR_DATUM)) {
    int top, bottom; inkV(t, f, top, bottom);
    const int base = y + (h - (bottom - top)) / 2 - top;
    drawT(t, px, base, left ? L_BASELINE : right ? R_BASELINE : C_BASELINE, col, f);
    return;
  }
  int py = datum == TL_DATUM || datum == TC_DATUM || datum == TR_DATUM ? y : y + h / 2;
  drawT(t, px, py, datum, col, f);
}
static const Fnt* const L_BIG[] = {&FB24, &FB18, &FB12, &FB9};
static const Fnt* const L_MID[] = {&FB18, &FB12, &FB9};
static const Fnt* const L_SM[] = {&FB12, &FB9, &F2};
static const Fnt* const L_TINY[] = {&FB9, &F2, &F1};
static const Fnt* const L_2[] = {&F2, &F1};

// per-part change keys: a part is repainted only when its key changes
static char ck[24][96];
static bool chg(int i, const char* k) { if (!strcmp(ck[i], k)) return false; strlcpy(ck[i], k, sizeof ck[i]); return true; }
static void resetKeys() { memset(ck, 0, sizeof ck); }

// ------------------------------------------------------------------ detector colours (same rules as the T4-S3 screens)
static int abOf(r8::BandGrp b) {
  switch (b) {
    case r8::BG_K: return AB_K;   case r8::BG_KA: return AB_KA; case r8::BG_MRCD: return AB_MR;
    case r8::BG_GATSO: return AB_CAM; case r8::BG_LASER: return AB_LASER; default: return AB_X;
  }
}
static uint32_t segRGB(int i) { return i == 0 ? 0x3CE65A : i <= 4 ? 0xFFD700 : i == 5 ? 0xFF8C00 : 0xFF1E14; }
static uint32_t accentRGB(const r8::DetSettings& d) {
#if CYD_STRATA
  return strata::palette[gStAccent];
#endif
#if CYD_NEXUS
  if (!gColSrc) return 0xA855F7;
#endif
#if CYD_HORIZON
  (void)d; return HZ_ACC[gHzScene & 3];                                 // the Horizon look: menus in the scene's light colour
#endif
#if CYD_SCOPE
  (void)d; return SC_HI[gScPh & 3];                                     // the Scope look: menus in the phosphor colour
#endif
  return r8::BG_PALETTE[(gColSrc ? gFrameCol : d.bgColor) & 7]; }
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

// ------------------------------------------------------------------ snapshot, touch coordinates
struct Snap { r8::Telemetry tel; r8::AlertSnapshot alerts; r8::DetSettings det; uint32_t detSeq; bool connected; };
static Snap snap() {
  Snap s; Guard gd;
  s.tel = g.tel; s.alerts = g.alerts; s.det = g.det; s.detSeq = g.detSeq; s.connected = g.connected;
  return s;
}
static int rotFor(Page p) { return p == PG_MAIN ? layoutRotation() : menuRotation(); }
// the touch controller reports the normal orientation; map it to the coordinates the current picture was drawn in
static void toDrawn(int rot, int& x, int& y) {
  if (rot == TFT_ROT) return;
  if (rot == FLIP_ROT) { x = BOARD_SCREEN_W-1-x; y = BOARD_SCREEN_H-1-y; }
  else if (rot == HUD_MIRROR_ROT) { x = BOARD_SCREEN_W-1-x; }
  else if (rot == HUD_FLIP_ROT) { y = BOARD_SCREEN_H-1-y; }
}

// ------------------------------------------------------------------ buttons (hit areas of the screen currently drawn)
struct Hit { int16_t x, y, w, h; uint8_t id; int16_t arg; };
static Hit hits[48];
static int nHits = 0;
static void hitClear() { nHits = 0; }
static void hitAdd(int x, int y, int w, int h, uint8_t id, int arg = 0) { if (nHits < 48) hits[nHits++] = {(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, id, (int16_t)arg}; }
enum Act : uint8_t { A_NONE, A_MENU, A_BACK, A_EXIT, A_MUTE, A_LOCK, A_MUTEANY, A_ITEM, A_OPT, A_PGUP, A_PGDN, A_PICK, A_WIFI, A_FORGET, A_KEY, A_UPDGO, A_NETS, A_RESCAN, A_OTHER, A_PIMUTE, A_PILOCK, A_STRATA, A_PIMARK };
// A look's own alert buttons, reused for a Pi box alert: their taps go to the Pi alert (spotter_link.h), not the detector
static void piHitsRemap() {
  for (int i = 0; i < nHits; i++) {
    if (hits[i].id == A_MUTE) hits[i].id = A_PIMARK;                 // the left button is POLICE
    else if (hits[i].id == A_MUTEANY) hits[i].id = A_PIMUTE;          // anywhere else: mute
    else if (hits[i].id == A_LOCK) hits[i].id = A_PILOCK;
  }
}
static const Hit* hitAt(int x, int y) {
  for (int i = nHits - 1; i >= 0; i--) {
    const Hit& h = hits[i];
    if (x >= h.x && x < h.x + h.w && y >= h.y && y < h.y + h.h) return &h;
  }
  return nullptr;
}

// ------------------------------------------------------------------ small drawing helpers
// The main alert bar: only the segments whose colour changed are redrawn (full = first draw or new position/size).
static void bar8Main(int x, int y, int w, int h, int strength, bool locked, bool muted, int gap, bool full) {
  static int gx = -1, gy = -1, gw = -1, gh = -1; static uint16_t last[8];
  if (gx != x || gy != y || gw != w || gh != h) { gx = x; gy = y; gw = w; gh = h; full = true; }
  const int sw = (w - 7 * gap) / 8, extra = w - 7 * gap - 8 * sw;
  if (full) tft.fillRect(0, y - 2, 320, h + 4, K_BLACK);
  int cx = x;
  for (int i = 0; i < 8; i++) {
    const int ww = sw + (i < extra ? 1 : 0);
    const uint16_t c = i >= strength ? K_UNLIT : locked ? RGB(85, 85, 85) : muted ? dim565(u565(segRGB(i)), 45) : u565(segRGB(i));
    if (full || c != last[i]) { tft.fillRoundRect(cx, y, ww, h, h > 9 ? 3 : 1, c); last[i] = c; }
    cx += ww + gap;
  }
}
static void bar8(int x, int y, int w, int h, int strength, bool locked, bool muted, int gap) {
  const int sw = (w - 7 * gap) / 8, extra = w - 7 * gap - 8 * sw;       // the leftover pixels go into the first segments
  int cx = x;
  for (int i = 0; i < 8; i++) {
    const int ww = sw + (i < extra ? 1 : 0);
    uint16_t c = i >= strength ? K_UNLIT : locked ? RGB(85, 85, 85) : muted ? dim565(u565(segRGB(i)), 45) : u565(segRGB(i));
    tft.fillRoundRect(cx, y, ww, h, h > 9 ? 3 : 1, c);
    cx += ww + gap;
  }
}
#include "../uniden_style.h"
static void arrowShape(int x, int y, int w, int h, char dir, uint16_t col) {
  tft.fillRect(x, y, w, h, K_BLACK);
#if CYD_NEXUS
  for(int i=0;i<4;i++){
    const auto a=nexus::arrow({x,y,w,h},i); const uint16_t c=nexus::active(dir,i)?col:RGB(74,74,78);
    tft.fillTriangle(a.a.x,a.a.y,a.b.x,a.b.y,a.c.x,a.c.y,c);
    tft.fillRect(a.tail.x,a.tail.y,a.tail.w,a.tail.h,c);
  }
  tft.fillCircle(x+w/2,y+h/2,3,K_WHITE);
  return;
#endif
  if (dir != 'F' && dir != 'R' && dir != 'S') return;
  const int cx = x + w / 2;
  if (dir == 'S') {                                                   // side: double-headed horizontal arrow
    const int cy = y + h / 2, hw = w * unidenStyle::sideHeadWidthPct / 100, hh = h * unidenStyle::sideHeadHeightPct / 100, sh = h * unidenStyle::sideShaftPct / 100 + 1;
    tft.fillTriangle(x, cy, x + hw, cy - hh, x + hw, cy + hh, col);
    tft.fillTriangle(x + w - 1, cy, x + w - 1 - hw, cy - hh, x + w - 1 - hw, cy + hh, col);
    tft.fillRect(x + hw - 1, cy - sh, w - 2 * hw + 2, 2 * sh, col);
    return;
  }
  const int head = h * unidenStyle::headHeightPct / 100, hw = w * unidenStyle::headWidthPct / 100, sw = w * unidenStyle::cydShaftPct / 100;
  if (dir == 'F') {
    tft.fillTriangle(cx, y, cx - hw, y + head, cx + hw, y + head, col);
    tft.fillRect(cx - sw / 2, y + head - 1, sw, h - head + 1, col);
  } else {
    tft.fillTriangle(cx, y + h - 1, cx - hw, y + h - 1 - head, cx + hw, y + h - 1 - head, col);
    tft.fillRect(cx - sw / 2, y, sw, h - head + 1, col);
  }
}
static void smallDir(int cx, int cy, char d, uint16_t col) {          // direction symbol for the alert rows
  if (d == 'F') tft.fillTriangle(cx, cy - 6, cx - 6, cy + 5, cx + 6, cy + 5, col);
  else if (d == 'R') tft.fillTriangle(cx, cy + 6, cx - 6, cy - 5, cx + 6, cy - 5, col);
  else if (d == 'S') { tft.fillTriangle(cx - 8, cy, cx - 2, cy - 5, cx - 2, cy + 5, col); tft.fillTriangle(cx + 8, cy, cx + 2, cy - 5, cx + 2, cy + 5, col); }
}
static void frameBox(int x, int y, int w, int h, int r, int t, uint16_t col) {
  for (int i = 0; i < t; i++) tft.drawRoundRect(x + i, y + i, w - 2 * i, h - 2 * i, r > i ? r - i : 0, col);
}
// a rounded tile: dark body, coloured frame, optional pressed/selected fill
static void tile(int x, int y, int w, int h, uint16_t frame, bool selected = false, int t = 2) {
#if CYD_STRATA
  tft.fillRect(x,y,w,h,selected?dim565(frame,35):K_BLACK);
  const int border=selected?t+1:t;
  for(int i=0;i<border && w>2*i && h>2*i;i++)tft.drawRect(x+i,y+i,w-2*i,h-2*i,frame);
#else
  #if CYD_NEXUS
  const int radius = nexus::style::cydTileRadius;
#elif CYD_HORIZON
  const int radius = hzStyle::cydMenuRadius;
#elif CYD_SCOPE
  const int radius = scopeStyle::menuRadius;
#elif CYD_REDLINE
  const int radius = redlineStyle::cydMenuRadius;
#elif CYD_VALENTINE
  const int radius = valentineStyle::cydMenuRadius;
#elif CYD_CLASSIC
  const int radius = classicStyle::cydMenuRadius;
#else
  const int radius = unidenStyle::cydMenuRadius;
#endif
  tft.fillRoundRect(x, y, w, h, radius, selected ? dim565(frame, 35) :
#if CYD_HORIZON
    u565(hzStyle::menuTile));
#elif CYD_SCOPE
    u565(SC_PAL[gScPh & 3].face));
#elif CYD_REDLINE
    u565(redlineStyle::menuTile));
#elif CYD_VALENTINE
    u565(valentineStyle::menuTile));
#elif CYD_CLASSIC
    u565(classicStyle::menuTile));
#else
    K_TILE);
#endif
  frameBox(x, y, w, h, radius, selected ? t + 1 : t, frame);
#endif
}
static void phoneIcon(int x, int cy, uint16_t col) {
  tft.drawRoundRect(x, cy - 8, 9, 16, 2, col); tft.drawRoundRect(x + 1, cy - 7, 7, 14, 2, col);
  tft.fillRect(x + 3, cy + 4, 3, 2, col);
}
static void menuIcon(int x, int y, int w, int h, uint16_t col) {      // list symbol
  for (int i = 0; i < 3; i++) { tft.fillRect(x + w / 2 - 9, y + h / 2 - 8 + i * 7, 3, 3, col); tft.fillRect(x + w / 2 - 4, y + h / 2 - 8 + i * 7, 13, 3, col); }
}

// ------------------------------------------------------------------ status bar (dot, detector state, phone state)
static const int TOP_H = 30;
static void statusBar(const View& v, int maxX, uint16_t accent) {
  const bool shot = ::gShot;
  const bool pair = pairingActive() && !shot, ph = gPhone > 0 || shot;
  const int pairBlink = pair ? (int)((millis() / 500) & 1) : 0;
  char det[24];
#if DEMO_MODE
  if (shot) snprintf(det, sizeof det, "%s", gModelTxt[0] ? gModelTxt : "R8W"); else strcpy(det, "DEMO");
#else
  snprintf(det, sizeof det, "%s", v.mode == M_NODATA ? "No data" : (gModelTxt[0] ? gModelTxt : "Detector"));
#endif
  const char* t = (v.connected || shot) ? det : (v.linkOn ? "Searching" : "Link off");
  char pt[24]; uint16_t pc;
  if (pair) { int s = pairingSecsLeft(); snprintf(pt, sizeof pt, "Pairing %d:%02d", s / 60, s % 60); pc = K_PHONE; }
  else if (ph) { strcpy(pt, "Phone"); pc = K_PHONE; }
  else { strcpy(pt, "No phone"); pc = K_NOPHONE; }
  char key[96];
  char pm[12]; piMarkText(gPv, pm, sizeof pm);                          // "+PI" after Phone: the Pi box is linked too
  snprintf(key, sizeof key, "%s|%s|%d|%d|%d|%u|%s|%u", t, pt, (int)(v.connected || shot), (int)v.linkOn, pairBlink, (unsigned)accent, pm, (unsigned)piMarkCol());
  if (!chg(0, key)) return;
  tft.fillRect(0, 0, maxX, TOP_H, K_BLACK);
  const uint16_t dot = (v.connected || shot) ? RGB(60, 230, 90) : (v.linkOn ? K_AMBER : RGB(90, 90, 90));
  tft.fillCircle(11, TOP_H / 2, 5, dot);
  const int pmW = pm[0] ? tw(pm, F2) + 4 : 0;
  if (pm[0]) drawT(pm, maxX - 4 - pmW + 4, TOP_H / 2, ML_DATUM, piMarkCol(), F2);
  const int phW = tw(pt, FB9);
  const int phX = maxX - 4 - pmW - phW;                                 // phone text, right-aligned (before the +PI mark)
  drawT(pt, phX, TOP_H / 2, ML_DATUM, pc, FB9);
  if (!pair || pairBlink) phoneIcon(phX - 14, TOP_H / 2, pc);
  char tt[24]; strlcpy(tt, t, sizeof tt);
  const int avail = phX - 20 - 26;
  cut(tt, FB9, avail);
  drawT(tt, 22, TOP_H / 2, ML_DATUM, K_GREY, FB9);
}


static int headingDeg(const std::string& h) {
  static const char* const n[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
  for (int i = 0; i < 8; i++) if (h == n[i]) return i * 45;
  return -1;
}
// Logo images are the user's own (tools/make_logo.py -> custom_logo1.h / custom_logo2.h, brands.h). Without one: a generic car icon.
static void drawCarIcon(int cx, int cy) {
  const uint16_t body = RGB(190, 190, 190), glass = RGB(40, 60, 80);
  tft.fillRoundRect(cx - 36, cy - 6, 72, 26, 8, body);
  tft.fillTriangle(cx - 26, cy - 6, cx - 16, cy - 26, cx + 20, cy - 26, body);
  tft.fillTriangle(cx - 26, cy - 6, cx + 20, cy - 26, cx + 32, cy - 6, body);
  tft.fillTriangle(cx - 20, cy - 8, cx - 13, cy - 22, cx - 2, cy - 22, glass);
  tft.fillTriangle(cx - 20, cy - 8, cx - 2, cy - 22, cx - 2, cy - 8, glass);
  tft.fillTriangle(cx + 2, cy - 22, cx + 17, cy - 22, cx + 26, cy - 8, glass);
  tft.fillTriangle(cx + 2, cy - 22, cx + 26, cy - 8, cx + 2, cy - 8, glass);
  for (int i = -1; i <= 1; i += 2) {
    tft.fillCircle(cx + i * 22, cy + 20, 10, K_BLACK);
    tft.fillCircle(cx + i * 22, cy + 20, 8, RGB(70, 70, 70));
    tft.fillCircle(cx + i * 22, cy + 20, 3, body);
  }
}
// Car-brand logos are stored zlib-compressed (brands.h). The one on screen is unpacked into RAM (at most 96 x 90 x 2 =
// 17 KB) and kept until another logo is picked; on the ESP32 by the inflater in its ROM (no library, no flash).
#ifdef HAVE_BRANDS
#ifdef ESP_PLATFORM
#include "rom/miniz.h"
#else
#include <zlib.h>                                                       // host simulator
#endif
static const uint16_t* brandPixels(int k) {
  static int have = -1; static uint16_t* buf = nullptr;
  if (k == have) return buf;
  const BrandImg& b = BRANDS[k];
  const size_t n = (size_t)b.w * b.h * 2;
  free(buf); buf = (uint16_t*)malloc(n); have = -1;
  if (!buf) return nullptr;
  bool ok;
#ifdef ESP_PLATFORM
  tinfl_decompressor* d = (tinfl_decompressor*)malloc(sizeof(tinfl_decompressor));   // ~11 KB: on the heap, not the stack
  ok = d != nullptr;
  if (ok) {
    tinfl_init(d); size_t in = b.zlen, out = n;
    ok = tinfl_decompress(d, b.z, &in, (mz_uint8*)buf, (mz_uint8*)buf, &out,
                          TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF) == TINFL_STATUS_DONE && out == n;
    free(d);
  }
#else
  uLongf out = n; ok = uncompress((Bytef*)buf, &out, b.z, b.zlen) == Z_OK && out == n;
#endif
  if (!ok) { free(buf); buf = nullptr; return nullptr; }               // shows the generic car icon instead
  have = k; return buf;
}
#endif
static void drawLogoAt(int which, int cx, int cy) {                // a logo or car brand (Menu > Info Box), centred on cx, cy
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
  if (!data) { drawCarIcon(cx, cy); return; }
  tft.setSwapBytes(true);
#ifndef NO_TEXT_SPRITE
  if (gInStrip) gStrip.pushImage(cx - w / 2, cy - h / 2, w, h, data); else          // pushImage is not virtual: the sprite's own is needed here
#endif
  tft.pushImage(cx - w / 2, cy - h / 2, w, h, data);
  tft.setSwapBytes(false);
}
static void drawLogo(int which) { drawLogoAt(which, 75, 118); }       // the Uniden look's left box

// ------------------------------------------------------------------ main: idle
static void idleScreen(const View& v, const Snap& s) {
  const r8::DetSettings& d = s.det;
  const uint32_t accRGB = accentRGB(d);
  const uint16_t acc = u565(accRGB);
  const int MBX = 320 - 46, MBY = 1, MBW = 42, MBH = 28;
  if (chg(1, "menubtn")) { hitAdd(MBX, MBY, MBW, MBH, A_MENU); }
  char mk[24]; snprintf(mk, sizeof mk, "mb%u", (unsigned)acc);
  if (chg(2, mk)) { tile(MBX, MBY, MBW, MBH, dim565(acc, 75), false, 2); menuIcon(MBX, MBY, MBW, MBH, K_WHITE); }
  statusBar(v, MBX - 22, acc);

  // left box
  const int bx = unidenStyle::cydInfoX, by = unidenStyle::cydInfoY, bw = unidenStyle::cydInfoW, bh = unidenStyle::cydInfoH;
  const bool data = v.connected && v.mode != M_NODATA && v.mode != M_SEARCH;
  const r8::Telemetry& t = s.tel;
  int left = gInfoMatch ? d.leftDisplay : -1;
  char big[16] = "---", top[16] = "", unit[16] = "";
  bool logo = false, dial = false;
  if (!gInfoMatch) {
    if (gInfo >= IB_LOGO1) logo = true;
    else if (gInfo == IB_COMPASS) left = r8::LD_COMPASS;
    else if (gInfo == IB_VOLT) left = r8::LD_VOLTAGE;
    else left = r8::LD_SPEED;
  }
  const bool kmh = d.kmh;
  switch (left) {
    case r8::LD_COMPASS:
      strlcpy(big, data && t.hasHeading ? t.heading.c_str() : "--", sizeof big); strcpy(unit, "HEADING");
      dial = !gInfoMatch; break;
    case r8::LD_VOLTAGE:
      if (data && t.hasVoltage) snprintf(big, sizeof big, "%.1f", t.voltage); else strcpy(big, "--");
      strcpy(unit, "VOLTS"); break;
    case r8::LD_ALTITUDE:
      if (data && t.hasAltitude) snprintf(big, sizeof big, "%d", kmh ? (int)lroundf(t.altitude * 0.3048f) : t.altitude);
      strcpy(unit, kmh ? "M" : "FT"); break;
    default:
      if (data && r8::speedAvailable(t.hasSpeed, s.det)) snprintf(big, sizeof big, "%d", r8::displaySpeed(t.speed, s.det));
      strcpy(unit, kmh ? "KM/H" : "MPH");
      if (left == r8::LD_SPEED_COMPASS) strlcpy(top, data && t.hasHeading ? t.heading.c_str() : "--", sizeof top);
  }
  char key[160];
  snprintf(key, sizeof key, "%s|%s|%s|%u|%d|%d|%d", top, unit, dial ? big : "", (unsigned)acc, (int)logo, (int)dial, gInfo);
  const bool frameNew = chg(3, key);   // frame, heading dial, labels
  if (frameNew) {
    tft.fillRect(0, 36, 150, 176, K_BLACK);
    if (logo) {
      drawLogo(gInfo);
    } else {
      frameBox(bx, by, bw, bh, unidenStyle::cydInfoRadius, unidenStyle::cydInfoStroke, acc);
      if (dial) {
        const int cx = bx + bw / 2, cy = by + 62, R = 34;
        tft.drawCircle(cx, cy, R, K_WHITE); tft.drawCircle(cx, cy, R - 1, K_WHITE);
        for (int dd = 0; dd < 360; dd += 45) {
          float a = dd * 0.0174533f, sx = sinf(a), sy = -cosf(a); int len = (dd % 90 == 0) ? 8 : 4;
          tft.drawLine(cx + (int)(sx * R), cy + (int)(sy * R), cx + (int)(sx * (R - len)), cy + (int)(sy * (R - len)), K_WHITE);
        }
        drawT("N", cx, cy - R + 14, MC_DATUM, acc, F2);
        int deg = headingDeg(t.heading);
        if (data && t.hasHeading && deg >= 0) {
          float a = deg * 0.0174533f, sx = sinf(a), sy = -cosf(a), px = -sy, py = sx;
          tft.fillTriangle(cx + (int)(sx * 27), cy + (int)(sy * 27), cx + (int)(px * 7), cy + (int)(py * 7), cx - (int)(px * 7), cy - (int)(py * 7), K_RED);
          tft.fillTriangle(cx - (int)(sx * 12), cy - (int)(sy * 12), cx + (int)(px * 7), cy + (int)(py * 7), cx - (int)(px * 7), cy - (int)(py * 7), K_GREY);
        }
        textBox(bx + 8, by + bh - 28, bw - 16, 22, unit, acc, L_SM, 3);
      } else {
        const bool hasTop = top[0] != 0;
        if (hasTop) textBox(bx + 8, by + 8, bw - 16, 26, top, acc, L_SM, 3);
        textBox(bx + 8, by + bh - 30, bw - 16, 24, unit, acc, L_SM, 3);
      }
    }
  }
  // the number alone: a speed change repaints only this box (drawn off-screen), never the frame around it
  if (!logo && (chg(13, big) || frameNew)) {
    if (dial) textBox(bx + 8, by + bh - 62, bw - 16, 34, big, K_WHITE, L_MID, 3);
    else {
      static const Fnt* const NUM[] = {&FB24x2, &FB24, &FB18, &FB12};
      const bool hasTop = top[0] != 0;
      textBox(bx + 8, by + (hasTop ? 34 : 14), bw - 16, bh - (hasTop ? 70 : 54), big, K_WHITE, NUM, 4);
    }
  }

  // right side: sensitivity mode, scan animation, or the link state
  const int ax = 152, aw = 160, acy = by + bh / 2;
  char m[24] = "", sub[48] = ""; uint16_t mc = acc, sc = K_GREY; bool scanOn = false;
  if (!v.linkOn) { strcpy(m, "LINK OFF"); mc = K_GREY; strcpy(sub, "Radar Link is off (menu)"); }
  else if (!v.connected) { strcpy(m, "SEARCHING"); mc = K_GREY; strcpy(sub, "looking for the detector"); }
  else if (v.mode == M_NODATA) { strcpy(m, "NO DATA"); mc = K_GREY; snprintf(sub, sizeof sub, "ok:%u bad:%u", (unsigned)v.pktOk, (unsigned)v.pktBad); }
  else {
    scanOn = true;                                                     // idle and linked: the scanning bar runs under the sensitivity text
    if (d.displayMode == r8::DM_SCAN || d.displayMode == r8::DM_TIME || ds1Now()) m[0] = 0;   // DS1: its sensitivity byte is not mapped yet, so no (wrong) mode word
    else {
      strlcpy(m, r8::CITY_NAMES[d.cityMode & 3], sizeof m);
      if (gColSrc) { if (gArrowCol[AB_CLEAR] >= AC_N) m[0] = 0; else mc = u565(r8::ARROW_PALETTE[gArrowCol[AB_CLEAR] % 7]); }   // "Clear text" colour / off
    }
  }
  if (!sub[0] && pairingActive() && !::gShot) {
    int ps = pairingSecsLeft(); snprintf(sub, sizeof sub, "Pairing %d:%02d: connect phone", ps / 60, ps % 60); sc = K_PHONE;
  }
  snprintf(key, sizeof key, "%s|%s|%u|%u|%d", m, sub, (unsigned)mc, (unsigned)sc, (int)scanOn);
  if (chg(4, key)) {
    tft.fillRect(ax, 60, aw, 120, K_BLACK);
    ck[5][0] = 0;
    if (!scanOn) {
      textBox(ax, acy - 30, aw, 44, m, mc, L_BIG, 4);
      textBox(ax, acy + 18, aw, 36, sub, sc, L_TINY, 3);
    } else {
      if (m[0]) textBox(ax, acy - 40, aw, 44, m, mc, L_BIG, 4);
      if (sub[0]) textBox(ax, acy + 44, aw, 22, sub, sc, L_TINY, 3);
    }
  }
  if (scanOn) {                                                        // a bright head sweeps back and forth with a fading trail
    const int N = 14, period = 2 * (N - 1), gap = 3, sw = 8, sh = m[0] ? 22 : 36;
    const int sx = ax + (aw - (N * sw + (N - 1) * gap)) / 2, sy = m[0] ? acy + 14 : acy - sh / 2;
    int ph = (int)((millis() / 70) % period), head = ph < N ? ph : period - ph, dir = ph < N ? 1 : -1;
    char sk[16]; snprintf(sk, sizeof sk, "%d,%u", ph, (unsigned)acc);
    if (chg(5, sk)) for (int i = 0; i < N; i++) {
      int behind = (head - i) * dir; uint16_t c = K_UNLIT;
      if (behind == 0) c = acc; else if (behind == 1) c = dim565(acc, 65); else if (behind == 2) c = dim565(acc, 38); else if (behind == 3) c = dim565(acc, 20);
      tft.fillRoundRect(sx + i * (sw + gap), sy, sw, sh, 2, c);
    }
  } else ck[5][0] = 0;
  // the detector's Scan Icon setting: a small blinking heart left of the menu button
  const bool heart = d.scanIcon && v.connected && v.mode != M_NODATA && (millis() / 600) % 2 == 0;
  snprintf(key, sizeof key, "%d|%u", (int)heart, (unsigned)acc);
  if (chg(6, key)) {
    const int hx = MBX - 22, hy = 15;
    tft.fillRect(hx - 2, 2, 20, 26, K_BLACK);
    if (heart) { tft.fillCircle(hx + 4, hy - 2, 4, acc); tft.fillCircle(hx + 11, hy - 2, 4, acc); tft.fillTriangle(hx, hy, hx + 15, hy, hx + 7, hy + 9, acc); }
  }
}

// ------------------------------------------------------------------ main: alert (and camera)
static uint32_t gUnlockMs = 0;      // UNLOCK tapped at: forget the remembered lock-out for this frequency
static uint32_t gDisarmMs = 0;      // DISARM tapped (jammers): treat as disarmed for 3 s while the detector catches up
static int gMutePend = -1;          // -1 none, 1 = mute requested, 0 = unmute requested
static uint32_t gMutePendMs = 0;
static char muteCmd[24] = "", lockCmd[32] = "";
static bool btnLockShown = false, btnsOn = false;
static const char* muteName(int m) {
  switch (m) { case 2: return "MUTED"; case 3: return "MUTE MEMORY"; case 4: return "AUTO MUTE MEMORY"; case 5: return "BLOCKED"; case 6: return "QUIET RIDE"; default: return ""; }
}
static void sendCmd(int which) {
  const char* c = which == 0 ? muteCmd : lockCmd;
  if (!c[0] || !gAlertBtns) return;
  queueDetectorCommand(c);
  if (!strncmp(c, "BTreqMMEM:0", 11)) gUnlockMs = millis();
  if (!strcmp(c, "BTreqMUTE:4")) { gDisarmMs = millis(); strcpy(muteCmd, "BTreqMUTE:1"); }
  else if (which == 0) {
    gMutePend = !strcmp(c, "BTreqMUTE:1") ? 1 : 0; gMutePendMs = millis();
    muteUser(gMutePend == 1);                                          // a manual mute survives Quiet Ride (core/mute_service.h)
    strcpy(muteCmd, gMutePend ? "BTreqMUTE:0" : "BTreqMUTE:1");
    ck[7][0] = 0;                                                      // repaint the buttons now
  }
}
static void drawBtn(int x, int y, int w, int h, const char* txt, uint16_t border, bool active, bool enabled) {
  tft.fillRoundRect(x, y, w, h, 10, enabled ? (active ? dim565(border, 45) : RGB(38, 38, 38)) : RGB(16, 16, 16));
  frameBox(x, y, w, h, 10, 2, enabled ? border : RGB(58, 58, 58));
  char t[24]; strlcpy(t, txt, sizeof t);
  const Fnt& f = pick(t, w - 12, L_SM, 3);
  cut(t, f, w - 12);
  drawT(t, x + w / 2, y + h / 2, MC_DATUM, enabled ? K_WHITE : RGB(80, 80, 80), f);
}
static const int BTN_Y = 200, BTN_H = 36;
static void paintButtons(bool lock, const char* muteTxt, const char* lockTxt, uint16_t acc, bool muteActive, uint16_t muteBorder) {
  const int bw = (320 - 18) / 2;
  tft.fillRect(0, BTN_Y - 2, 320, 240 - BTN_Y + 2, K_BLACK);
  hitClear();
  if (gAlertBtns) {
    if (lock) {
      drawBtn(6, BTN_Y, bw, BTN_H, muteTxt, muteBorder, muteActive, true); hitAdd(6, BTN_Y, bw, BTN_H, A_MUTE);
      drawBtn(12 + bw, BTN_Y, bw, BTN_H, lockTxt, acc, false, true); hitAdd(12 + bw, BTN_Y, bw, BTN_H, A_LOCK);
    } else {
      drawBtn(6, BTN_Y, 308, BTN_H, muteTxt, muteBorder, muteActive, true); hitAdd(6, BTN_Y, 308, BTN_H, A_MUTE);
    }
    hitAdd(0, 0, 320, BTN_Y - 2, A_MUTEANY);                           // elsewhere on the screen: MUTE only (added first = checked last)
    // keep the order: the catch-all must be tested last
    Hit all = hits[nHits - 1];
    for (int i = nHits - 1; i > 0; i--) hits[i] = hits[i - 1];
    hits[0] = all;
  }
}

static void alertScreen(const View& v, const Snap& s) {
  const r8::DetSettings& d = s.det;
  const uint16_t acc = u565(accentRGB(d));
  int maxX = 320;
#if DEMO_MODE
  if (!::gShot) {                                                      // demo alerts never end: keep the menu reachable
    char mk[24]; snprintf(mk, sizeof mk, "dm%u", (unsigned)acc);
    if (chg(8, mk)) { tile(272, 2, 44, 26, dim565(acc, 75), false, 2); menuIcon(272, 2, 44, 26, K_WHITE); }
    maxX = 268;
  }
#endif
  statusBar(v, maxX, acc);
  if (gAlertBtns != btnsOn) { btnsOn = gAlertBtns; ck[7][0] = 0; }

  if (v.mode == M_CAM) {
    const uint16_t cc = u565(arrowRGB(d, r8::BG_GATSO, 'F'));
    const char* k = v.camKind == "SPEEDCAM" ? "SPEED CAM" : v.camKind == "REDLIGHT" ? "RED LIGHT" : "CAMERA";
    char b[16] = "", lim[24] = "";
    if (v.camDist >= 0) snprintf(b, sizeof b, "%d", v.camDist);
    if (v.camLimit > 0) snprintf(lim, sizeof lim, "LIMIT %d", v.camLimit);
    // Each part repaints on its own (the distance counts down every second): the area is cleared once, never per change.
    if (chg(15, "camarea")) { tft.fillRect(0, TOP_H, 320, BTN_Y - TOP_H - 2, K_BLACK); for (int i = 16; i < 19; i++) ck[i][0] = 0; }
    char key[96]; snprintf(key, sizeof key, "%s|%u", k, (unsigned)cc);
    if (chg(16, key)) textBox(8, 34, 304, 34, k, cc, L_MID, 3);
    if (chg(17, b)) {
      static const Fnt* const NUM[] = {&FB24x2, &FB24, &FB18};
      const int ftW = 40;
      const Fnt& nf = pick(b, 304 - 2 * ftW, NUM, 3);
      const int nW = tw(b, nf), nx = 160 - (nW + ftW) / 2, ftY = 118 + fh(nf) / 2 - 16;
      const int bx0 = 6, by0 = 68, bw0 = 308, bh0 = 96;                // the number box, between the label and the limit line
      bool done = false;
#ifndef NO_TEXT_SPRITE
      if (!gInStrip && (gSpr.setColorDepth(8), gSpr.createSprite(bw0, bh0))) {   // white and amber only: 8 bit keeps the buffer small
        gSpr.fillSprite(K_BLACK);
        gSpr.setFreeFont(nf.gf); gSpr.setTextSize(nf.sz); gSpr.setTextColor(K_WHITE); gSpr.setTextDatum(ML_DATUM);
        gSpr.drawString(b, nx - bx0, 118 - by0);
        if (b[0]) { gSpr.setFreeFont(&FreeSansBold12pt7b); gSpr.setTextSize(1); gSpr.setTextColor(K_AMBER); gSpr.drawString("ft", nx + nW + 6 - bx0, ftY - by0); }
        gSpr.pushSprite(bx0, by0); gSpr.deleteSprite(); done = true;
      }
#endif
      if (!done) {
        tft.fillRect(bx0, by0, bw0, bh0, K_BLACK);
        drawT(b, nx, 118, ML_DATUM, K_WHITE, nf);
        if (b[0]) drawT("ft", nx + nW + 6, ftY, ML_DATUM, K_AMBER, FB12);
      }
    }
    if (chg(18, lim)) textBox(8, 164, 304, 28, lim, K_WHITE, L_SM, 3);
    strcpy(muteCmd, "BTreqMUTE:1"); lockCmd[0] = 0;
    if (chg(7, gAlertBtns ? "cam" : "camoff")) paintButtons(false, "MUTE", "", acc, false, acc);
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
  const uint32_t arrowC = lockedOut ? 0x6E6E6E : 0;
  const uint16_t arrow565 = lockedOut ? K_LOCK : muted ? dim565(u565(arrowRGB(d, bg, a.dir)), 45) : u565(arrowRGB(d, bg, a.dir));
  const uint16_t band565 = lockedOut ? K_LOCK : muted ? dim565(u565(bandRGB(d, bg, a.dir, a.strength)), 55) : u565(bandRGB(d, bg, a.dir, a.strength));
  (void)arrowC;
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
  char f[24] = "";
  if (a.hasFreq) snprintf(f, sizeof f, "%.3f", a.freqGhz);
  static const char* const guns[20] = {"Generic laser", "LTI 20/20", "Stalker", "RIEGL", "Laser Ally", "Kustom", "Atlanta",
      "Laveg", "SL700", "SCS-102", "TraffiPat", "Truspeed S", "Stealth", "TruCam", "XLR", "DragonEye",
      "DragonEye", "PoliScan", "Traffistar S350", "Vitronic PoliScan"};
  if (bg == r8::BG_LASER && d.laserGunId && a.laserId >= 0 && a.laserId < 20) strlcpy(f, guns[a.laserId], sizeof f);
  const uint16_t mc = jamming ? K_RED : lockedOut ? RGB(154, 154, 154) : K_AMBER;
  const uint16_t fc = lockedOut ? K_LOCK : muted ? K_DIMAMBER : K_AMBER;

  // other alerts (the main one is never repeated below)
  const int n = (int)s.alerts.alerts.size();
  int others[4]; int nr = 0;
  const bool piRow = gPv.on;                                           // a Pi box alert too: the last row (your detector keeps the main block)
  const int maxRows = (gAlertBtns ? 2 : 3) - (piRow ? 1 : 0);
  for (int k = 0; k < n && nr < maxRows; k++) if (k != p) others[nr++] = k;
  const int rowsN = nr + (piRow ? 1 : 0);

  // main block
#if CYD_NEXUS
  const int alertColumn=nexus::style::cydAlertColumn, alertArrowWidth=nexus::style::cydAlertArrowWidth;
#else
  const int alertColumn=86, alertArrowWidth=70;
#endif
  const int colX = arrow ? alertColumn : 8, colW = 312-colX;
  // Main-block layout: with other alerts listed below it fits above them (to y 134); alone it spreads down to the buttons.
  // No status line (a plain alert): the band label gets that space too.
  struct { int bottom, arrowY, arrowH, bandY, bandH, stY, stH, freqY, freqH, barY, barH; } ML;
  const bool hasSt = st[0] != 0;
  if (rowsN > 0) {
    if (hasSt) ML = {134, 40, 84, 30, 34, 67, 14, 85, 33, 122, 12};
    else       ML = {134, 40, 84, 30, 50, 0, 0, 83, 35, 122, 12};
  } else {
    if (hasSt) ML = {BTN_Y - 2, 48, 104, 34, 52, 92, 18, 116, 40, 166, 16};
    else       ML = {BTN_Y - 2, 46, 104, 36, 56, 0, 0, 100, 44, 160, 16};
  }
  char key[200];
  // The block is cleared only when its layout changes. Arrow, band label, status and frequency each repaint on their own
  // (text is drawn off-screen and pushed in one go), so a new strength colour or frequency no longer wipes the whole block.
  snprintf(key, sizeof key, "%d|%d|%d|%d|%d|%d", (int)arrow, rowsN > 0 ? 1 : 0, (int)hasSt, ML.bottom, ML.bandY, ML.freqY);
  const bool mainRepainted = chg(15, key);
  // With rows below, clear down to 138, where the rows' own clearing starts: anything left between is never wiped.
  if (mainRepainted) { tft.fillRect(0, TOP_H, 320, (rowsN > 0 ? 138 : ML.bottom) - TOP_H, K_BLACK); for (int i = 16; i < 20; i++) ck[i][0] = 0; }
  snprintf(key, sizeof key, "%c|%u|%d|%d", a.dir, (unsigned)arrow565, ML.arrowY, ML.arrowH);
  if (chg(16, key) && arrow) { tft.fillRect(0, TOP_H, colX-2, ML.bottom - TOP_H, K_BLACK); arrowShape(8, ML.arrowY, alertArrowWidth, ML.arrowH, a.dir, arrow565); }
  // Stacked boxes with clear space between them, so band, status and frequency never touch (ink is fitted to each
  // box by textBox). The band label is as big as its box allows.
  static const Fnt* const L_BAND[] = {&FB32, &FB24, &FB18, &FB12, &FB9};
  snprintf(key, sizeof key, "%s|%u|%d|%d", bn.c_str(), (unsigned)band565, colX, colW);
  if (chg(17, key)) textBox(colX, ML.bandY, colW, ML.bandH, bn.c_str(), band565, L_BAND, 5);
  snprintf(key, sizeof key, "%s|%u|%d|%d", st, (unsigned)mc, colX, colW);
  if (ML.stH && chg(18, key)) textBox(colX, ML.stY, colW, ML.stH, st, mc, L_TINY, 3);
  static const Fnt* const FQ[] = {&FB24, &FB18, &FB12, &FB9};
  snprintf(key, sizeof key, "%s|%u|%d|%d", f, (unsigned)fc, colX, colW);
  if (chg(19, key)) textBox(colX, ML.freqY, colW, ML.freqH, f, fc, FQ, 4);
  snprintf(key, sizeof key, "%d|%d|%d|%d|%d|%d", a.strength, (int)lockedOut, (int)muted, colX, colW, ML.barY);
  if (chg(10, key) || mainRepainted) bar8Main(colX, ML.barY, colW, ML.barH, a.strength, lockedOut, muted, 4, mainRepainted);

  // rows
  char rk[200] = ""; int rl = 0;
  for (int r = 0; r < nr; r++) {
    const r8::Alert& x = s.alerts.alerts[others[r]];
    rl += snprintf(rk + rl, sizeof rk - rl, "%c%s%.3f%d%d;", x.dir, x.band.c_str(), x.hasFreq ? x.freqGhz : 0.f, x.strength, x.muteVal);
  }
  if (piRow) rl += snprintf(rk + rl, sizeof rk - rl, "pi%c%s%d", gPv.kind, gPv.tag, gPv.str);
  if (chg(11, rk) && rowsN > 0) {                    // no rows: the main block owns that space (cleared above)
    tft.fillRect(0, 138, 320, BTN_Y - 140, K_BLACK);
    if (piRow) {                                     // the Pi box's alert: a framed row, POLICE / CAMERA and its tag
      const int ry = 140 + nr * 28, cy = ry + 12, c = piCol(gPv.kind);
      tft.drawRoundRect(4, ry - 1, 312, 26, 6, c);
      tft.fillTriangle(18, cy - 6, 24, cy, 18, cy + 6, c); tft.fillTriangle(18, cy - 6, 12, cy, 18, cy + 6, c);
      drawT(piKindWord(gPv.kind), 32, cy, ML_DATUM, piLight(gPv.kind), FB12);
      char t[16]; strlcpy(t, gPv.tag, sizeof t); cut(t, FB9, 124);
      drawT(t, 130, cy, ML_DATUM, K_AMBER, FB9);
      for (int i = 0; i < 8; i++) tft.fillRect(260 + i * 7, cy - 5, 5, 10, i < gPv.str ? c : K_UNLIT);
    }
    for (int r = 0; r < nr; r++) {
      const r8::Alert& x = s.alerts.alerts[others[r]];
      const bool xl = x.muteVal == 3 || x.muteVal == 4;
      const uint16_t rc = xl ? K_LOCK : RGB(200, 200, 200);
      const int ry = 140 + r * 28, cy = ry + 12;
      smallDir(18, cy, x.dir, rc);
      char t[16] = ""; if (x.hasFreq) snprintf(t, sizeof t, "%.3f", x.freqGhz);
      drawT(r8::prettyBand(x.band).c_str(), 36, cy, ML_DATUM, rc, FB12);
      drawT(t, 100, cy, ML_DATUM, rc, FB12);
      bar8(214, cy - 5, 98, 10, x.strength, xl, false, 2);
    }
  }

  // MUTE / LOCK OUT buttons
  bool isMuted = muteObserve(a, jam);                                   // a manual mute survives Quiet Ride (core/mute_service.h)
  if (gMutePend >= 0) {
    if ((gMutePend == 1) == isMuted || millis() - gMutePendMs > 8000) gMutePend = -1; else isMuted = gMutePend == 1;
  }
  strcpy(muteCmd, isMuted ? "BTreqMUTE:0" : "BTreqMUTE:1");
  const bool locked = a.muteVal == 3 || a.muteVal == 4;
  const bool lockable = !gV1Active && (locked || r8::canLockOut(d, a.band));   // a Valentine One has no lock-out
  std::string code = lockable ? r8::lockoutCode(a.band, a.freqStr) : std::string();
  if (!code.empty()) snprintf(lockCmd, sizeof lockCmd, "BTreqMMEM:%d,%s", locked ? 0 : 1, code.c_str()); else lockCmd[0] = 0;
  const char* mt = isMuted ? "UNMUTE" : "MUTE";
  uint16_t mb = acc;
  bool showLock = !code.empty();
  if (jam) {
    if (jamming) strcpy(muteCmd, "BTreqMUTE:4");
    lockCmd[0] = 0; showLock = false;
    if (jamming) { mt = "DISARM"; mb = K_RED; }
  }
  snprintf(key, sizeof key, "%s|%d|%d|%s|%u|%d|%d", mt, (int)showLock, (int)locked, lockCmd, (unsigned)acc, (int)gAlertBtns, (int)isMuted);
  if (chg(7, key)) paintButtons(showLock, mt, locked ? "UNLOCK" : "LOCK OUT", acc, isMuted, mb);
}

#if CYD_CLASSIC
#include "cyd_classic.h"       // the Classic idle and alert screens (classicIdle / classicAlert), used by loop() below
#endif
#if CYD_REDLINE
#include "cyd_redline.h"       // the Redline idle and alert screens (redlineIdle / redlineAlert), used by loop() below
#endif
#if CYD_STRATA
#include "cyd_strata.h"
#endif
#if CYD_NEXUS
#include "cyd_nexus.h"
#endif
#if CYD_HORIZON
#include "cyd_horizon.h"       // the Horizon idle and alert screens (horizonIdle / horizonAlert), used by loop() below
#endif
#if CYD_SCOPE
#include "cyd_scope.h"         // the Scope idle and alert screens (scopeIdle / scopeAlert), used by loop() below
#endif

// ------------------------------------------------------------------ menu pages

#if CYD_VALENTINE
#include "../valentine_style.h"
// ------------------------------------------------------------------ Valentine One look
// Modelled on the front of a Valentine One Gen2: a red 7-segment alert count, the band list (L, Ka, K, X), a stack of signal
// bars, the Bluetooth symbol and three big arrows (front, side, rear). It replaces both the idle and the alert screen.
static void v1Hex(int x1, int y1, int x2, int y2, int t, uint16_t c) {   // one segment: a bar with pointed ends, (x1,y1)-(x2,y2) is its centre line
  const int r = t / 2;
  if (y1 == y2) {                                                         // horizontal
    tft.fillRect(x1 + r, y1 - r, x2 - x1 - 2 * r + 1, t, c);
    tft.fillTriangle(x1, y1, x1 + r, y1 - r, x1 + r, y1 + r, c); tft.fillTriangle(x2, y2, x2 - r, y2 - r, x2 - r, y2 + r, c);
  } else {                                                                // vertical
    tft.fillRect(x1 - r, y1 + r, t, y2 - y1 - 2 * r + 1, c);
    tft.fillTriangle(x1, y1, x1 - r, y1 + r, x1 + r, y1 + r, c); tft.fillTriangle(x2, y2, x2 - r, y2 - r, x2 + r, y2 - r, c);
  }
}
static void v1Digit(int x0, int y0, int w, int h, int t, int n, uint16_t on, uint16_t off) {
     // bits a..g = 6..0; 10 = "P"
  const int g = 3, xl = x0 + t / 2, xr = x0 + w - t / 2, yt = y0 + t / 2, ym = y0 + h / 2, yb = y0 + h - t / 2;
  const uint8_t bits = (n >= 0 && n <= 10) ? valentineStyle::PAT[n] : 0;
  const uint16_t c[7] = {(bits & 0x40) ? on : off, (bits & 0x20) ? on : off, (bits & 0x10) ? on : off, (bits & 0x08) ? on : off,
                         (bits & 0x04) ? on : off, (bits & 0x02) ? on : off, (bits & 0x01) ? on : off};
  v1Hex(xl + g, yt, xr - g, yt, t, c[0]);              // a  top
  v1Hex(xr, yt + g, xr, ym - g, t, c[1]);              // b  upper right
  v1Hex(xr, ym + g, xr, yb - g, t, c[2]);              // c  lower right
  v1Hex(xl + g, yb, xr - g, yb, t, c[3]);              // d  bottom
  v1Hex(xl, ym + g, xl, yb - g, t, c[4]);              // e  lower left
  v1Hex(xl, yt + g, xl, ym - g, t, c[5]);              // f  upper left
  v1Hex(xl + g, ym, xr - g, ym, t, c[6]);              // g  middle
}
static void v1Panel(const View& v, const Snap& s) {
  const bool alert = v.mode == M_ALERT;
  const int n = alert ? (int)s.alerts.alerts.size() : 0;
  bool bandOn[4] = {false, false, false, false};                          // L, Ka, K, X
  if (alert) for (const r8::Alert& a : s.alerts.alerts) {
    if (a.band == "LASER") bandOn[0] = true; else if (a.band == "KA" || a.band == "KA POP") bandOn[1] = true;
    else if (a.band == "K" || a.band == "K POP") bandOn[2] = true; else if (a.band == "X") bandOn[3] = true;
  }
  // A Pi box alert while the detector is quiet: a "P" on the digit, its strength on the bars (police blue), and
  // "POLICE  Body cam" on the bottom line; under a radar alert it only adds "+ POLICE" to that line.
  const bool pi = !alert && gPv.on;
  const int str = alert ? v.strength : pi ? gPv.str : 0;
  const char dir = alert ? v.dir : 'N';
  const bool muted = alert && v.muted;
  char fq[40] = "";
  if (alert) { if (v.hasFreq) snprintf(fq, sizeof fq, "%s  %.3f%s", v.band.c_str(), v.freq, gPv.on ? "" : " GHz"); else snprintf(fq, sizeof fq, "%s", v.band.c_str()); }
  else if (pi) snprintf(fq, sizeof fq, "%s  %s", piKindWord(gPv.kind), gPv.tag);
  else if (v.connected) strcpy(fq, "Scanning");
  if (alert && gPv.on) { strlcat(fq, "  + ", sizeof fq); strlcat(fq, piKindWord(gPv.kind), sizeof fq); }
  const int cxI = 216;
  const bool phone = gPhone > 0 || ::gShot;                               // a phone is connected to the display (the relay)
  // Each part has its own change key and repaints on its own, over itself (no clear-then-draw), so a strength change
  // touches only the bars, a new frequency only its line, and nothing blinks. Text is drawn off-screen and pushed whole.
  const bool first = !ck[20][0];                                          // first paint (or after a screen change): start from black
  const uint16_t LBL_OFF = u565(valentineStyle::unlitBand);
  uint16_t cD = u565(V1_PAL[gV1Col[0] & 7]), cL = u565(V1_PAL[gV1Col[1] & 7]), cB = u565(V1_PAL[gV1Col[2] & 7]), cA = u565(V1_PAL[gV1Col[3] & 7]);
  const uint16_t BLUE = u565(V1_PAL[gV1Col[4] & 7]), cF = u565(V1_PAL[gV1Col[5] & 7]);
  if (muted) { cD = dim565(cD, 45); cL = dim565(cL, 45); cB = dim565(cB, 45); cA = dim565(cA, 45); }
  if (pi) { cD = piCol(gPv.kind); cB = cD; }
  const uint16_t gD = dim565(cD, 17), gB = dim565(cB, 17), gA = dim565(cA, 17);   // unlit parts: a faint version of the same colour
  char key[80];
  if (first) tft.fillRect(0, 0, 320, 198, K_BLACK);
  const int dg = pi ? 10 : n > 9 ? 9 : (alert ? n : -1);
  snprintf(key, sizeof key, "d%d|%d|%d|%u", dg, (int)muted, gV1Col[0], (unsigned)cD);
  if (chg(20, key) || first) v1Digit(valentineStyle::digitX, valentineStyle::digitY, valentineStyle::digitW, valentineStyle::digitH, valentineStyle::digitThickness, dg, cD, gD);
  static const char* const LBL[4] = {"L", "Ka", "K", "X"};
  static const Fnt* const L_LBL[] = {&FB18};
  snprintf(key, sizeof key, "l%d%d%d%d|%d|%d", bandOn[0], bandOn[1], bandOn[2], bandOn[3], (int)muted, gV1Col[1]);
  if (chg(21, key) || first) for (int i = 0; i < 4; i++) textBox(94, 38 + i * 40 - 20, 48, 40, LBL[i], bandOn[i] ? cL : LBL_OFF, L_LBL, 1, MC_DATUM);
  snprintf(key, sizeof key, "b%d|%d|%d|%u", str, (int)muted, gV1Col[2], (unsigned)cB);
  if (chg(22, key) || first) for (int i = 0; i < 8; i++) tft.fillRect(150, 156 - i * 20, 42, 14, i < str ? cB : gB);   // bar 0 is the bottom one
  snprintf(key, sizeof key, "a%c|%d|%d", dir, (int)muted, gV1Col[3]);
  if (chg(23, key) || first) {
    const uint16_t aF = dir == 'F' ? cA : gA, aS = dir == 'S' ? cA : gA, aR = dir == 'R' ? cA : gA;
    const uint16_t colors[4]={aF,aS,aS,aR};
    for(int i=0;i<4;++i){const int* p=valentineStyle::arrows[i]; tft.fillTriangle(p[0],p[1],p[2],p[3],p[4],p[5],colors[i]);}
    tft.fillRect(valentineStyle::sideX,valentineStyle::sideY,valentineStyle::sideW,valentineStyle::sideH,aS);
  }
  // Icon column, evenly spaced: menu button, phone (only while one is connected), Bluetooth (only while a detector is linked).
  // They change rarely, so this is the one part that is cleared and redrawn.
  // The phone turns purple while the Pi box is linked too (red when the Pi box went quiet)
  const uint16_t PH = !phone ? BLUE : gPv.link == 1 ? K_CAMP : gPv.link == 2 ? K_RED : BLUE;
  snprintf(key, sizeof key, "i%d|%d|%d|%u", (int)v.connected, (int)phone, gV1Col[4], (unsigned)PH);
  if (chg(19, key) || first) {
    tft.fillRect(cxI - 14, 36, 28, 126, K_BLACK);
    const int cx = cxI;
    tft.drawRoundRect(cx - 11, 39, 22, 26, 3, BLUE); tft.drawRoundRect(cx - 10, 40, 20, 24, 2, BLUE);         // menu button: three lines in a frame
    for (int i = 0; i < 3; i++) tft.fillRect(cx - 6, 46 + i * 6, 12, 2, BLUE);
    if (phone) {
      tft.drawRoundRect(cx - 8, 85, 16, 26, 3, PH); tft.drawRoundRect(cx - 7, 86, 14, 24, 2, PH);
      tft.drawFastHLine(cx - 3, 90, 6, PH); tft.fillCircle(cx, 105, 2, PH);
    }
    if (v.connected) {
      tft.drawLine(cx, 131, cx, 157, BLUE); tft.drawLine(cx, 131, cx + 7, 138, BLUE); tft.drawLine(cx + 7, 138, cx - 7, 150, BLUE);
      tft.drawLine(cx, 157, cx + 7, 150, BLUE); tft.drawLine(cx + 7, 150, cx - 7, 138, BLUE);
    }
  }
  static const Fnt* const L_FQ[] = {&FB12};
  snprintf(key, sizeof key, "%s|%d", fq, gV1Col[5]);
  if (chg(18, key) || first) textBox(20, 168, 280, 26, fq, cF, L_FQ, 1, MC_DATUM);
}
static void v1Screen(const View& v, const Snap& s) {
  const uint16_t acc = u565(accentRGB(s.det));
  const bool alert = v.mode == M_ALERT;
  const int HX = 194, HY = 30, HW = 44, HH = 44;                           // touch area around the menu button in the icon column
  if (!alert && gPv.on) {                                                  // a Pi box alert: MUTE / NOT POLICE (for the Pi, not the detector)
    v1Panel(v, s);
    char key[48]; snprintf(key, sizeof key, "v1pi|%u|%d|%s", (unsigned)acc, (int)gAlertBtns, piPoliceLabel());
    if (chg(7, key)) { paintButtons(true, piPoliceLabel(), "NOT POLICE", acc, false, acc); piHitsRemap(); hitAdd(HX, HY, HW, HH, A_MENU); }
    return;
  }
  if (!alert) {
    if (chg(1, "menubtn")) hitAdd(HX, HY, HW, HH, A_MENU);
    v1Panel(v, s);
    return;
  }
  v1Panel(v, s);
  if (gAlertBtns != btnsOn) { btnsOn = gAlertBtns; ck[7][0] = 0; }
  bool isMuted = v.muted;
  if (gMutePend >= 0) { if ((gMutePend == 1) == isMuted || millis() - gMutePendMs > 8000) gMutePend = -1; else isMuted = gMutePend == 1; }
  strcpy(muteCmd, isMuted ? "BTreqMUTE:0" : "BTreqMUTE:1"); lockCmd[0] = 0;
  char key[64]; snprintf(key, sizeof key, "v1b|%d|%u|%d", (int)isMuted, (unsigned)acc, (int)gAlertBtns);
  if (chg(7, key)) { paintButtons(false, isMuted ? "UNMUTE" : "MUTE", "", acc, isMuted, acc); hitAdd(HX, HY, HW, HH, A_MENU); }   // added last = tested first
}
#endif  // CYD_VALENTINE
#include "cyd_pi.h"            // a Pi box alert, full screen in each look (piScreen), used by loop() below
struct Tile { const char* title; char value[28]; };
static const int TILE_W = 102, TILE_H = 44, TILE_GX = 4, TILE_GY = 8, TILE_Y0 = 32;
static void tileAt(int i, int cols, int& x, int& y) { x = 4 + (i % cols) * (TILE_W + TILE_GX); y = TILE_Y0 + (i / cols) * (TILE_H + TILE_GY); }
static void drawTile(int x, int y, int w, int h, const char* title, const char* value, uint16_t acc, bool sel = false, bool enabled = true, uint16_t valCol = 0) {
#if CROWPANEL_STRATA
  if(nativeStrataDrawn){
    w=crowstrata::x(x+w)-crowstrata::x(x);h=crowstrata::y(y+h)-crowstrata::y(y);x=crowstrata::x(x);y=crowstrata::y(y);
    const bool two=value&&value[0];const uint16_t frame=enabled?acc:RGB(60,60,60);
    tile(x,y,w,h,frame,sel);
    const uint16_t bg=sel?dim565(frame,35):K_BLACK;
    textBox(x+8,y+4,w-16,two?h/2-4:h-8,title,enabled?K_WHITE:K_GREY,L_MID,3,MC_DATUM,bg);
    if(two)textBox(x+8,y+h/2,w-16,h/2-4,value,enabled?(valCol?valCol:acc):K_GREY,L_SM,3,MC_DATUM,bg);
    return;
  }
#endif
  tile(x, y, w, h, enabled ? acc : RGB(60, 60, 60), sel);
  char t[32]; strlcpy(t, title, sizeof t);
  const Fnt& f = pick(t, w - 8, L_TINY, 3); cut(t, f, w - 8);
  const bool two = value && value[0];
  drawT(t, x + w / 2, y + (two ? h / 2 - 9 : h / 2), MC_DATUM, enabled ? K_WHITE : RGB(110, 110, 110), f);
  if (two) {
    char v[32]; strlcpy(v, value, sizeof v);
    const Fnt& vf = pick(v, w - 8, L_2, 2); cut(v, vf, w - 8);
    drawT(v, x + w / 2, y + h / 2 + 10, MC_DATUM, enabled ? (valCol ? valCol : acc) : RGB(110, 110, 110), vf);
  }
}
static void pageTitle(const char* t, uint16_t acc) {
#if CROWPANEL_STRATA
  if(nativeStrataDrawn){
    textBox(8,0,464,38,t,acc,L_BIG,4,ML_DATUM,K_BLACK);
    tft.fillRect(8,36,464,1,u565(strata::grey));return;
  }
#endif
#if CYD_STRATA
  tft.fillRect(0,0,320,28,K_BLACK);
  static const Fnt* const titleF[]={&FB12,&FB9};textBox(8,0,304,26,t,acc,titleF,2,ML_DATUM,K_BLACK);
  tft.fillRect(5,27,310,1,u565(strata::grey));
#else
  tft.fillRect(0, 0, 320, 28, K_BLACK); drawT(t, 8, 14, ML_DATUM, acc, FB12);
#endif
}

// Display gamma: the ILI9341's own curve 3 (2.5, command 0x26) instead of the default 2.2. Deeper blacks and stronger colours on
// this washed-out panel (chosen by trying 2.2 / 2.5 / 1.8 on a real CYD).
static void applyGamma() { tft.writecommand(0x26); tft.writedata(0x04); }
static uint32_t brightSaveAt = 0;
static int brandPage = 0;
static const int BRANDS_PER_PAGE = 8;
static void savePrefs() {
  prefs.putUChar("colsrc", (uint8_t)gColSrc); prefs.putUChar("frame", (uint8_t)gFrameCol);
  prefs.putBool("ibmatch", gInfoMatch); prefs.putBool("btns", gAlertBtns);
}
enum Item : uint8_t { I_BRIGHT, I_LAYOUT, I_COLORS, I_INFO, I_LINK, I_BTNS, I_PAIR, I_FORGET, I_DIAG, I_DET, I_UPDATE, I_CALIB, I_EXIT, I_PANEL, I_N };
static void openPage(Page p) { page = p; }
static void calibrateAndRepaint();
static void goBack() {
#if CYD_STRATA
  if(page==PG_BRAND){page=PG_STVEH;return;}
  if(page==PG_STVEH||page==PG_STCLOCK){page=PG_INFO;return;}
#endif
  page = (page == PG_BRAND) ? PG_INFO : (page == PG_WIFI || page == PG_KEYS) ? PG_UPDATE : PG_MENU; }

#if CYD_STRATA
static int stMenuPage=0;
static void kbStart(int target,const char* ssid);
#endif
static void menuItemTap(int i) {
#if CYD_STRATA
  if(i==20){stMenuPage=(stMenuPage+1)%(CYD_PANEL_COMPAT?4:3);resetKeys();return;}
  if(i==21){openPage(PG_STVEH);return;}
  if(i==22){kbStart(2,"");return;}
  if(i==23){openPage(PG_STCLOCK);return;}
  if(i==24){stMenuPage=0;resetKeys();return;}
  if(i==25){gStPiMode=(gStPiMode+1)%3;prefs.putUChar("stpimode",gStPiMode);resetKeys();return;}
#endif
  switch (i) {
    case I_BRIGHT:                                    // 5% .. 100%, then Auto
      if (gBrightAuto) { gBrightAuto = false; gBright = 0; }
      else if (gBright == BR_N - 1) gBrightAuto = true;
      else gBright++;
      prefs.putBool("bauto", gBrightAuto); prefs.putUChar("bright", (uint8_t)gBright); applyBrightness(); break;
    case I_LAYOUT: openPage(PG_LAYOUT); break;
    case I_COLORS: openPage(PG_COLORS); break;
    case I_INFO: openPage(PG_INFO); break;
    case I_LINK: setLinkEnabled(!gLinkEnabled); break;
    case I_BTNS: gAlertBtns = !gAlertBtns; savePrefs(); dlog("[ui] alert buttons %s", gAlertBtns ? "on" : "off"); break;
    case I_PAIR: pairingOpen(PAIR_MENU_MS, "menu"); page = PG_MAIN; break;
    case I_FORGET: openPage(PG_FORGET); break;
    case I_DIAG: openPage(PG_DIAG); break;
    case I_DET: openPage(PG_FINDDET); break;
    case I_UPDATE: updMsg[0] = 0; openPage(PG_UPDATE); break;
    case I_CALIB: calibrateAndRepaint(); break;
    case I_EXIT: page = PG_MAIN; break;
#if CYD_PANEL_COMPAT
    case I_PANEL: openPage(PG_PANEL); break;
#endif
  }
}
// Where menu item i sits in the grid, or -1 if this build hides it. Scope: Info Box is gone (speed and compass are on the
// Scope Settings page), the tiles after it move up one place.
static int menuSlot(int i) {
  if (!CYD_PANEL_COMPAT && i == I_PANEL) return -1;
  if ((CYD_SCOPE || CYD_HORIZON) && i == I_INFO) return -1;              // no Info Box on these looks
  return ((CYD_SCOPE || CYD_HORIZON) && i > I_INFO) ? i - 1 : i;
}
// A main menu tile: one font on every tile (drawTile fits each text on its own, so sizes jumped from tile to tile).
static void mainTile(int x, int y, int w, int h, const char* title, const char* value, uint16_t acc) {
#if CROWPANEL_STRATA
  drawTile(x, y, w, h, title, value, acc);
#else
  tile(x, y, w, h, acc, false);
  const bool two = value && value[0];
  char t[32]; strlcpy(t, title, sizeof t); cut(t, F2, w - 6);
  drawT(t, x + w / 2, y + (two ? 11 : h / 2), MC_DATUM, K_WHITE, F2);
  if (two) { char s[32]; strlcpy(s, value, sizeof s); cut(s, F2, w - 6); drawT(s, x + w / 2, y + 27, MC_DATUM, acc, F2); }
#endif
}
static void menuScreen(const View& v, const r8::DetSettings& d) {
  // The accent colour is taken once, when the menu opens. It follows the detector's own setting, which is re-read every
  // couple of seconds; if that value ever changed while the menu was open, the whole menu would repaint.
  static uint16_t accM = 0;
  if (!ck[14][0]) accM = u565(accentRGB(d));
  const uint16_t acc = accM;
  char val[I_N][28];
  // No raw light-sensor number here: it changes on every read and made the Brightness row flicker.
  if (gBrightAuto) snprintf(val[I_BRIGHT], 28, "Auto %d%%", gAutoPct);
  else snprintf(val[I_BRIGHT], 28, "%d%%", BR_PCT[gBright]);
  snprintf(val[I_LAYOUT], 28, "%s", LY_NAME[gLayout]);
  snprintf(val[I_COLORS], 28, "%s", v1Look() ? "Valentine One" : CYD_REDLINE ? "Redline" : CYD_SCOPE ? SC_PH_NAMES[gScPh & 3] : CYD_HORIZON ? HZ_SCENE_NAMES[gHzScene & 3] : gColSrc ? "Display only" : "Match detector");
  snprintf(val[I_INFO], 28, "%s", gInfoMatch ? "Match detector" : (CYD_REDLINE && gInfo >= IB_LOGO1) ? IB_NAME[IB_SPEED] : infoName(gInfo));
#if CYD_STRATA
  snprintf(val[I_INFO],28,"%s",strata::panels[gStrataPanel]);
#endif
  snprintf(val[I_LINK], 28, "%s", !gLinkEnabled ? "OFF" : (v.connected ? "ON - linked" : "ON - searching"));
  snprintf(val[I_BTNS], 28, "%s", gAlertBtns ? "ON" : "OFF");
  if (pairingActive()) { int s = pairingSecsLeft(); snprintf(val[I_PAIR], 28, "ON %d:%02d", s / 60, s % 60); } else strcpy(val[I_PAIR], "2 minutes");
  if (gPhoneBonds >= 0) snprintf(val[I_FORGET], 28, "%d paired", (int)gPhoneBonds); else val[I_FORGET][0] = 0;
  if (v.connected && v.hasVolt) snprintf(val[I_DIAG], 28, "%.1fV", v.volt); else strcpy(val[I_DIAG], "log, counters");
  snprintf(val[I_DET], 28, "%s", v.connected && gModelTxt[0] ? gModelTxt : "Find new");
  if (wifiSsid[0]) snprintf(val[I_UPDATE], 28, "%s", wifiSsid); else strcpy(val[I_UPDATE], "set up Wi-Fi");
  strcpy(val[I_CALIB], ""); strcpy(val[I_EXIT], ""); strcpy(val[I_PANEL], "LCD colors");
#if CYD_STRATA
  {
    StrataTft g;
    // Each page lists only the rows this build has, with a single Back row.
    struct Row{const char* label;const char* value;int item;}rows[6];int n=0;
    auto add=[&](const char* label,const char* value,int item){rows[n++]={label,value,item};};
    if(stMenuPage==0){
      add("Home panel",val[I_INFO],I_INFO);add("Vehicle brand",strata::brands[gStrataBrand],21);add("Model name",gStrataModel,22);
      add("Accent color",strata::colorNames[gStAccent],I_COLORS);add("Brightness",val[I_BRIGHT],I_BRIGHT);add("Connections / More","",20);
    }else if(stMenuPage==1){
      add("Radar Link",val[I_LINK],I_LINK);add("Pair phone",val[I_PAIR],I_PAIR);add("Forget phones",val[I_FORGET],I_FORGET);
      add("Detector",val[I_DET],I_DET);add("Diagnostics",val[I_DIAG],I_DIAG);add("More settings","",20);
    }else if(stMenuPage==2){
      add("Screen layout",val[I_LAYOUT],I_LAYOUT);add("Alert buttons",val[I_BTNS],I_BTNS);add("Clock settings","",23);
      add("Software update",wifiSsid[0]?val[I_UPDATE]:"Set up",I_UPDATE);
      if(BOARD_TOUCH_CAL)add("Calibrate touch","",I_CALIB);
      if(CYD_PANEL_COMPAT)add("Display / More","",20);
      else{if(gPv.link)add("Pi display",strata::piModes[gStPiMode],25);add("Back","",24);}
    }else{
      add("Display setup","LCD colors",I_PANEL);
      if(gPv.link)add("Pi display",strata::piModes[gStPiMode],25);
      add("Back","",24);
    }
    if(chg(14,gPv.link?"strata menu pi":"strata menu")){tft.fillScreen(K_BLACK);hitClear();
      for(int r=0;r<n;r++)hitAdd(0,strata::style::menuY(r),strata::style::menuWidth,strata::style::menuHeight,A_ITEM,rows[r].item);
      hitAdd(272,0,48,32,A_EXIT);
    }
    strata::Data st;st.radar=v.connected;st.fresh=v.connected&&v.mode!=M_NODATA;st.phone=gPhone>0||::gShot;st.bt=v.linkOn;
    strata::header(g,st,accentRGB(d));
    for(int r=0;r<n;r++){char k[64];snprintf(k,sizeof k,"%s|%s|%d",rows[r].label,rows[r].value,gStAccent);if(chg(15+r,k))strataRow(g,r,rows[r].label,rows[r].value,accentRGB(d));}
    return;
  }
#endif
  static const char* const T[I_N] = {"Brightness", "Screen Layout", CYD_SCOPE ? "Scope Setup" : CYD_HORIZON ? "Horizon Setup" : "Color Settings", "Info Box", "Radar Link", "Alert Buttons",
                                      "Pair Phone", "Forget Phones", "Diagnostics", "Detector", "Update", "Calibrate", "EXIT", "Display Setup"};
  // Only a tile whose text changed is redrawn (the pairing countdown, voltage and link state change often): repainting the
  // whole menu every time made the screen flicker.
  const bool frame = chg(14, "menu");
  if (frame) {
    Serial.printf("[ui] menu frame painted (accent %04x)\n", (unsigned)acc);
    tft.fillScreen(K_BLACK);
    pageTitle("MENU", acc);
    hitClear();
    for (int i = 0; i < I_N; i++) { const int k = menuSlot(i); ck[i][0] = 0; if (k >= 0) hitAdd(4 + (k % 3) * (TILE_W + TILE_GX), 30 + (k / 3) * 41, TILE_W, 37, A_ITEM, i); }
  }
  for (int i = 0; i < I_N; i++) {
    const int k = menuSlot(i);
    if (k < 0) continue;
    char tk[48]; snprintf(tk, sizeof tk, "%s|%u", val[i], (unsigned)acc);
    if (!chg(i, tk)) continue;
    mainTile(4 + (k % 3) * (TILE_W + TILE_GX), 30 + (k / 3) * 41, TILE_W, 37, T[i], val[i], acc);   // 5 rows of 37 px
  }
}

static void optionScreen(const char* title, const char* const* names, int n, int cur, uint16_t acc, const char* extraKey) {
  char key[120]; snprintf(key, sizeof key, "%s|%d|%u|%s", title, cur, (unsigned)acc, extraKey);
  if (!chg(0, key)) return;
  tft.fillScreen(K_BLACK); pageTitle(title, acc); hitClear();
  for (int i = 0; i < n; i++) {
    const int x = 4 + (i % 2) * 158, y = 36 + (i / 2) * 52;
    drawTile(x, y, 154, 44, names[i], "", acc, i == cur);
    hitAdd(x, y, 154, 44, A_OPT, i);
  }
  const int by = 36 + ((n + 1) / 2) * 52;
  drawTile(4, by > 188 ? 188 : by, 154, 44, "BACK", "", acc); hitAdd(4, by > 188 ? 188 : by, 154, 44, A_BACK);
}

#if CYD_PANEL_COMPAT
static void panelScreen(const r8::DetSettings& d) {
  if (!chg(0, "panel colors")) return;
  const uint16_t acc = u565(accentRGB(d));
  tft.fillScreen(K_BLACK); pageTitle("DISPLAY COMPATIBILITY", acc); hitClear();
  drawTile(4,36,154,44,"Inversion",panelColors.invert?"ON":"OFF",acc);
  hitAdd(4,36,154,44,A_OPT,0);
  drawTile(162,36,154,44,"Color order",panelColors.rgb?"RGB":"BGR",acc);
  hitAdd(162,36,154,44,A_OPT,1);
  const uint16_t swatches[] = {0xF800,0x07E0,0x001F,0xFFFF,0x0000};
  const char* names[] = {"RED","GREEN","BLUE","WHITE","BLACK"};
  for (int i=0;i<5;i++) {
    int x=5+i*62;
    tft.fillRect(x,96,60,44,swatches[i]); tft.drawRect(x,96,60,44,K_WHITE);
    drawT(names[i],x+30,151,MC_DATUM,K_WHITE,F2);
  }
  drawTile(4,184,154,44,"Restore defaults","",acc); hitAdd(4,184,154,44,A_OPT,2);
  drawTile(162,184,154,44,"BACK","",acc); hitAdd(162,184,154,44,A_BACK);
}
static void panelPick(int i) {
  if (i==0) panelColors.invert=!panelColors.invert;
  else if(i==1) panelColors.rgb=!panelColors.rgb;
  else if(i==2) panelColors.defaults();
  else return;
  panelColors.save(prefs);
  panelColors.apply(tftHW, menuRotation());
  needRepaint=true; resetKeys();
}
#endif

static void layoutScreen(const r8::DetSettings& d) {
  static const char* const nm[LY_N] = {"Normal", "Flip", "HUD (mirror)", "HUD flip"};
  optionScreen("SCREEN LAYOUT", nm, LY_N, gLayout, u565(accentRGB(d)), "");
}
static void layoutPick(int i) { gLayout = i; prefs.putUChar("layout", (uint8_t)gLayout); drawn = (Page)255; needRepaint = true; }

static void kbStart(int target,const char* ssid);
static void infoScreen(const r8::DetSettings& d) {
#if CYD_STRATA
  { const uint16_t acc=u565(accentRGB(d));
  char key[64];snprintf(key,sizeof key,"st|%d|%d|%u",gStrataPanel,gStrataBrand,(unsigned)acc);
  if(!chg(0,key))return;
  tft.fillScreen(K_BLACK);pageTitle("HOME PANEL",acc);hitClear();
  for(int i=0;i<strata::PANEL_COUNT;i++){
    int x=4+(i%2)*158,y=32+(i/2)*39;
    drawTile(x,y,154,35,strata::panels[i],"",acc,i==gStrataPanel);hitAdd(x,y,154,35,A_OPT,i);
  }
  drawTile(162,149,154,35,"Vehicle setup",strata::brands[gStrataBrand],acc);hitAdd(162,149,154,35,A_OPT,7);
  drawTile(4,193,154,40,"BACK","",acc);hitAdd(4,193,154,40,A_BACK);
  drawTile(162,193,154,40,"Clock settings","",acc);hitAdd(162,193,154,40,A_OPT,8);
  return; }
#endif
  const uint16_t acc = u565(accentRGB(d));
  static const char* nm[6]; int n = 0, cur = -1;
  nm[n++] = "Match detector"; nm[n++] = "Speed"; nm[n++] = "Voltage"; nm[n++] = "Compass";
  cur = gInfoMatch ? 0 : (gInfo == IB_SPEED ? 1 : gInfo == IB_VOLT ? 2 : gInfo == IB_COMPASS ? 3 : (NPICK ? 4 : -1));
#if CYD_REDLINE
  if (!gInfoMatch && gInfo >= IB_LOGO1) cur = 1;                       // a logo / car brand from another look shows as Speed here
#else
  if (NPICK) nm[n++] = "Logos, brands";
#endif
  optionScreen("INFO BOX", nm, n, cur, acc, "");
}
#if CYD_STRATA
static void strataVehicleScreen(const r8::DetSettings& d){
 const uint16_t a=u565(accentRGB(d));char k[100];snprintf(k,sizeof k,"veh|%d|%d|%s|%u",gStrataBrand,gStrataLogo,gStrataModel,(unsigned)a);
 if(!chg(0,k))return;
 tft.fillScreen(K_BLACK);pageTitle("VEHICLE SETUP",a);hitClear();
 drawTile(4,34,312,44,"Vehicle make",strata::brands[gStrataBrand],a);hitAdd(4,34,312,44,A_OPT,20);
 drawTile(4,83,312,44,"Model name",gStrataModel[0]?gStrataModel:"Tap to enter",a);hitAdd(4,83,312,44,A_OPT,21);
 drawTile(4,132,312,44,"Logo style",strata::logoStyles[gStrataLogo],a);hitAdd(4,132,312,44,A_OPT,22);
 drawTile(4,181,312,44,"BACK","",a);hitAdd(4,181,312,44,A_BACK);
}
static void strataClockScreen(const r8::DetSettings& d){
 const uint16_t a=u565(accentRGB(d));char k[140];snprintf(k,sizeof k,"clock|%d|%d|%s|%u",gStrataZone,gStrata12h,gStrataClockMsg,(unsigned)a);
 if(!chg(0,k))return;
 tft.fillScreen(K_BLACK);pageTitle("CLOCK SETTINGS",a);hitClear();
 drawTile(4,34,154,43,"Time zone",strata::zones[gStrataZone].name,a);hitAdd(4,34,154,43,A_OPT,30);
 drawTile(162,34,154,43,"Format",gStrata12h?"12-hour":"24-hour",a);hitAdd(162,34,154,43,A_OPT,31);
 drawTile(4,82,154,43,"Set date/time","YYYYMMDDHHMM",a);hitAdd(4,82,154,43,A_OPT,32);
 drawTile(162,82,154,43,"Sync via Wi-Fi","Pauses/restarts",a);hitAdd(162,82,154,43,A_OPT,33);
 drawTile(4,130,154,40,"Wi-Fi setup","",a);hitAdd(4,130,154,40,A_OPT,34);
 drawTile(162,130,154,40,"BACK","",a);hitAdd(162,130,154,40,A_BACK);
 char line[90];strlcpy(line,gStrataClockMsg[0]?gStrataClockMsg:"Choose your local zone; DST is automatic.",sizeof line);
#if CROWPANEL_STRATA
 textBox(6,233,468,38,line,K_GREY,L_SM,3,MC_DATUM,K_BLACK);
 textBox(6,273,468,38,"Set/sync after full power loss.",K_GREY,L_SM,3,MC_DATUM,K_BLACK);
#else
 textBox(4,175,312,28,line,K_GREY,L_TINY,3,MC_DATUM,K_BLACK);
 textBox(4,205,312,28,"Set/sync after full power loss.",K_GREY,L_TINY,3,MC_DATUM,K_BLACK);
#endif
}
#endif
static void infoPick(int i) {
#if CYD_STRATA
  if(i==8){openPage(PG_STCLOCK);return;}
  if(i==7){openPage(PG_STVEH);return;}
  else if(i>=0&&i<strata::PANEL_COUNT){gStrataPanel=i;prefs.putUChar("stpanel",i);page=PG_MAIN;}
  needRepaint=true;resetKeys();return;
#endif
  if (i == 0) { gInfoMatch = true; savePrefs(); }
  else if (i <= 3) { gInfoMatch = false; gInfo = i == 1 ? IB_SPEED : i == 2 ? IB_VOLT : IB_COMPASS; prefs.putUChar("ibox", (uint8_t)gInfo); savePrefs(); }
#if !CYD_REDLINE
  else { brandPage = 0; openPage(PG_BRAND); return; }
#endif
  needRepaint = true; resetKeys();
}
static void brandScreen(const r8::DetSettings& d) {
#if CYD_STRATA
  { const uint16_t a=u565(accentRGB(d));char k[48];snprintf(k,sizeof k,"stbrand|%d|%d",brandPage,gStrataBrand);
  if(!chg(0,k))return;tft.fillScreen(K_BLACK);pageTitle("VEHICLE BRAND",a);hitClear();
  int first=brandPage*8;
  for(int i=0;i<8&&first+i<strata::MAKE_COUNT;i++){int x=4+(i%2)*158,y=32+(i/2)*40;
    drawTile(x,y,154,34,strata::brands[first+i],"",a,first+i==gStrataBrand);hitAdd(x,y,154,34,A_PICK,first+i);}
  drawTile(4,196,100,38,"PREV","",a,false,brandPage>0);if(brandPage>0)hitAdd(4,196,100,38,A_PGUP);
  drawTile(110,196,100,38,"BACK","",a);hitAdd(110,196,100,38,A_BACK);
  bool more=first+8<strata::MAKE_COUNT;drawTile(216,196,100,38,"NEXT","",a,false,more);if(more)hitAdd(216,196,100,38,A_PGDN);
  return; }
#endif
  const uint16_t acc = u565(accentRGB(d));
  char key[60]; snprintf(key, sizeof key, "brand|%d|%d|%u", brandPage, gInfo, (unsigned)acc);
  if (!chg(0, key)) return;
  tft.fillScreen(K_BLACK); pageTitle("LOGOS AND CAR BRANDS", acc); hitClear();
  const int first = brandPage * BRANDS_PER_PAGE;
  for (int k = 0; k < BRANDS_PER_PAGE && first + k < NPICK; k++) {
    const int x = 4 + (k % 2) * 158, y = 32 + (k / 2) * 40;
    drawTile(x, y, 154, 34, infoName(pickList[first + k]), "", acc, !gInfoMatch && gInfo == pickList[first + k]);
    hitAdd(x, y, 154, 34, A_PICK, first + k);
  }
  const int y = 196;
  drawTile(4, y, 100, 38, "PREV", "", acc, false, brandPage > 0); if (brandPage > 0) hitAdd(4, y, 100, 38, A_PGUP);
  drawTile(110, y, 100, 38, "BACK", "", acc); hitAdd(110, y, 100, 38, A_BACK);
  const bool more = first + BRANDS_PER_PAGE < NPICK;
  drawTile(216, y, 100, 38, "NEXT", "", acc, false, more); if (more) hitAdd(216, y, 100, 38, A_PGDN);
}
static void brandPick(int idx) {
#if CYD_STRATA
  if(idx>=0&&idx<strata::MAKE_COUNT){gStrataBrand=idx;prefs.putUChar("stbrand",idx);page=PG_STVEH;needRepaint=true;}return;
#endif
  if (idx < 0 || idx >= NPICK) return;
  gInfo = pickList[idx]; gInfoMatch = false; prefs.putUChar("ibox", (uint8_t)gInfo); savePrefs();
  page = PG_MAIN; needRepaint = true;
}

// Colours page: "Colors from", the frame colour and the per-band arrow colours. Tapping a colour while the colours follow the
// detector switches to Display colours first (starting from what is on screen), then steps that colour.
static const r8::BandGrp kColBands[6] = {r8::BG_X, r8::BG_K, r8::BG_KA, r8::BG_MRCD, r8::BG_GATSO, r8::BG_LASER};
static const char* const kColNames[6] = {"X band", "K band", "Ka band", "MRCD / MRCT", "Gatso / camera", "Laser"};
static void manualFirst() {
  if (gColSrc) return;
  const Snap s = snap();
  gFrameCol = s.det.bgColor & 7;
  for (int i = 0; i < 6; i++) {
    const uint32_t c = arrowRGB(s.det, kColBands[i], 'F');
    for (int k = 0; k < 7; k++) if (r8::ARROW_PALETTE[k] == c) gArrowCol[abOf(kColBands[i])] = (uint8_t)k;
  }
  prefs.putBytes("acol", gArrowCol, AB_N);
  gColSrc = 1; savePrefs();
}
#if CYD_VALENTINE
static const char* const V1_PART[6] = {"Alert count", "Band letters", "Signal bars", "Arrows", "Icons", "Frequency text"};
static void v1ColorsScreen(const r8::DetSettings& d) {
  const uint16_t acc = u565(accentRGB(d));
  char key[64]; snprintf(key, sizeof key, "v1col|%d%d%d%d%d%d", gV1Col[0], gV1Col[1], gV1Col[2], gV1Col[3], gV1Col[4], gV1Col[5]);
  if (!chg(0, key)) return;
  tft.fillScreen(K_BLACK); pageTitle("VALENTINE COLORS", acc); hitClear();
  int x, y;
  for (int i = 0; i < 6; i++) {
    const uint32_t c = V1_PAL[gV1Col[i] & 7];
    tileAt(i, 3, x, y); drawTile(x, y, TILE_W, TILE_H, V1_PART[i], V1_NAMES[gV1Col[i] & 7], acc, false, true, u565(c));
    hitAdd(x, y, TILE_W, TILE_H, A_OPT, i);
  }
  tileAt(6, 3, x, y); drawTile(x, y, TILE_W, TILE_H, "Reset", "Default colors", acc); hitAdd(x, y, TILE_W, TILE_H, A_OPT, 6);
  tileAt(11, 3, x, y); drawTile(x, y, TILE_W, TILE_H, "BACK", "", acc); hitAdd(x, y, TILE_W, TILE_H, A_BACK);
}
static void v1ColorsPick(int i) {
  if (i >= 0 && i < 6) gV1Col[i] = (uint8_t)((gV1Col[i] + 1) % 8);
  else if (i == 6) memcpy(gV1Col, V1_DEF, 6);
  prefs.putBytes("v1col", gV1Col, 6); resetKeys();
}
#endif
#if CYD_REDLINE
static const char* const RL_PART[6] = {"Arrows", "Info box", "Frequency box", "Band badge", "Signal meter", "Text"};
static void rlColorsScreen(const r8::DetSettings& d) {
  const uint16_t acc = u565(accentRGB(d));
  char key[64]; snprintf(key, sizeof key, "rlcol|%d%d%d%d%d%d", gRlCol[0], gRlCol[1], gRlCol[2], gRlCol[3], gRlCol[4], gRlCol[5]);
  if (!chg(0, key)) return;
  tft.fillScreen(K_BLACK); pageTitle("REDLINE COLORS", acc); hitClear();
  int x, y;
  for (int i = 0; i < 6; i++) {
    const uint32_t c = V1_PAL[gRlCol[i] & 7];
    tileAt(i, 3, x, y); drawTile(x, y, TILE_W, TILE_H, RL_PART[i], V1_NAMES[gRlCol[i] & 7], acc, false, true, u565(c));
    hitAdd(x, y, TILE_W, TILE_H, A_OPT, i);
  }
  tileAt(6, 3, x, y); drawTile(x, y, TILE_W, TILE_H, "Reset", "Default colors", acc); hitAdd(x, y, TILE_W, TILE_H, A_OPT, 6);
  tileAt(11, 3, x, y); drawTile(x, y, TILE_W, TILE_H, "BACK", "", acc); hitAdd(x, y, TILE_W, TILE_H, A_BACK);
}
static void rlColorsPick(int i) {
  if (i >= 0 && i < 6) gRlCol[i] = (uint8_t)((gRlCol[i] + 1) % 8);
  else if (i == 6) memcpy(gRlCol, RL_DEF, 6);
  prefs.putBytes("rlcol", gRlCol, 6); resetKeys();
}
#endif
#if CYD_SCOPE
// Scope settings: phosphor colour, speed and compass on / off. Tap a tile to step it.
static void scColorsScreen(const r8::DetSettings& d) {
  const uint16_t acc = u565(accentRGB(d));
  char key[48]; snprintf(key, sizeof key, "sccol|%d|%d|%d", gScPh, (int)gScMph, (int)gScCmp);
  if (!chg(0, key)) return;
  tft.fillScreen(K_BLACK); pageTitle("SCOPE SETTINGS", acc); hitClear();
  int x, y;
  tileAt(0, 3, x, y); drawTile(x, y, TILE_W, TILE_H, "Phosphor", SC_PH_NAMES[gScPh & 3], acc, false, true, acc); hitAdd(x, y, TILE_W, TILE_H, A_OPT, 0);
  tileAt(1, 3, x, y); drawTile(x, y, TILE_W, TILE_H, "Speed", gScMph ? "ON" : "OFF", acc, gScMph); hitAdd(x, y, TILE_W, TILE_H, A_OPT, 1);
  tileAt(2, 3, x, y); drawTile(x, y, TILE_W, TILE_H, "Compass", gScCmp ? "ON" : "OFF", acc, gScCmp); hitAdd(x, y, TILE_W, TILE_H, A_OPT, 2);
  tileAt(3, 3, x, y); drawTile(x, y, TILE_W, TILE_H, "Reset", "Default", acc); hitAdd(x, y, TILE_W, TILE_H, A_OPT, 3);
  drawT("Band colors stay fixed: amber K / X,", 8, 142, ML_DATUM, K_GREY, F2);
  drawT("red Ka / laser.", 8, 158, ML_DATUM, K_GREY, F2);
  tileAt(11, 3, x, y); drawTile(x, y, TILE_W, TILE_H, "BACK", "", acc); hitAdd(x, y, TILE_W, TILE_H, A_BACK);
}
static void scColorsPick(int i) {
  if (i == 0) gScPh = (uint8_t)((gScPh + 1) % 4);
  else if (i == 1) gScMph = !gScMph;
  else if (i == 2) gScCmp = !gScCmp;
  else if (i == 3) { gScPh = 0; gScMph = gScCmp = true; }
  prefs.putUChar("scph", gScPh); prefs.putBool("scmph", gScMph); prefs.putBool("sccmp", gScCmp); resetKeys();
}
#endif
#if CYD_HORIZON
// Horizon settings: the scene. Tap a tile to pick it.
static void hzColorsScreen(const r8::DetSettings& d) {
  const uint16_t acc = u565(accentRGB(d));
  char key[24]; snprintf(key, sizeof key, "hzcol|%d", gHzScene);
  if (!chg(0, key)) return;
  tft.fillScreen(K_BLACK); pageTitle("HORIZON SETTINGS", acc); hitClear();
  int x, y;
  for (int i = 0; i < 4; i++) {
    tileAt(i, 3, x, y);
    drawTile(x, y, TILE_W, TILE_H, "Scene", HZ_SCENE_NAMES[i], u565(HZ_ACC[i]), i == gHzScene, true, u565(HZ_ACC[i]));
    hitAdd(x, y, TILE_W, TILE_H, A_OPT, i);
  }
  drawT("The sky, the hills and the light colour", 8, 142, ML_DATUM, K_GREY, F2);
  drawT("of the text. Alerts stay amber, laser red.", 8, 158, ML_DATUM, K_GREY, F2);
  tileAt(11, 3, x, y); drawTile(x, y, TILE_W, TILE_H, "BACK", "", acc); hitAdd(x, y, TILE_W, TILE_H, A_BACK);
}
static void hzColorsPick(int i) { gHzScene = (uint8_t)(i & 3); prefs.putUChar("hzscene", gHzScene); resetKeys(); }
#endif
static void colorsScreen(const r8::DetSettings& d) {
#if CYD_STRATA
  { char k[32];snprintf(k,sizeof k,"%d%d%d",gStAccent,gStBandMatch,gStPiMode);
    if(!chg(0,k))return;
    tft.fillScreen(K_BLACK);hitClear();pageTitle("STRATA COLORS",u565(accentRGB(d)));
    StrataTft g;
    const char* titles[]={"Accent color","Radar colors","Back"};
    const char* vals[]={strata::colorNames[gStAccent],gStBandMatch?(gColSrc?"Saved band":"Detector"):"Accent",""};
    for(int i=0;i<3;i++){strataRow(g,i,titles[i],vals[i],accentRGB(d));hitAdd(0,strata::style::menuY(i),strata::style::menuWidth,strata::style::menuHeight,i==2?A_BACK:A_OPT,i);}
    return;
  }
#endif

#if CYD_HORIZON
  hzColorsScreen(d); return;
#endif
#if CYD_SCOPE
  scColorsScreen(d); return;
#endif
#if CYD_VALENTINE
  v1ColorsScreen(d); return;
#endif
#if CYD_REDLINE
  rlColorsScreen(d); return;
#endif
  const uint16_t acc = u565(accentRGB(d));
  char key[200]; int kl = snprintf(key, sizeof key, "col|%d|%d|%u|", gColSrc, gFrameCol, (unsigned)d.bgColor);
  for (int i = 0; i < AB_N; i++) kl += snprintf(key + kl, sizeof key - kl, "%d,", gArrowCol[i]);
  for (int i = 0; i < 6; i++) kl += snprintf(key + kl, sizeof key - kl, "%u,", (unsigned)arrowRGB(d, kColBands[i], 'F'));
  if (!chg(0, key)) return;
  tft.fillScreen(K_BLACK); pageTitle("COLOR SETTINGS", acc); hitClear();
  int x, y;
  tileAt(0, 3, x, y); drawTile(x, y, TILE_W, TILE_H, "Colors from", gColSrc ? "Display only" : "Match detector", acc); hitAdd(x, y, TILE_W, TILE_H, A_OPT, 0);
  const uint32_t fc = r8::BG_PALETTE[(gColSrc ? gFrameCol : d.bgColor) & 7];
  tileAt(1, 3, x, y); drawTile(x, y, TILE_W, TILE_H, "Display", r8::BG_NAMES[(gColSrc ? gFrameCol : d.bgColor) & 7], acc, false, true, u565(fc)); hitAdd(x, y, TILE_W, TILE_H, A_OPT, 1);
  {                                                                      // "Clear text": the idle sensitivity text, own colours only
    const uint8_t cv = gArrowCol[AB_CLEAR];
    tileAt(2, 3, x, y);
    drawTile(x, y, TILE_W, TILE_H, "Clear text", cv >= AC_N ? "Off (hidden)" : AC_NAME[cv], acc, false, true, cv >= AC_N ? K_GREY : u565(r8::ARROW_PALETTE[cv % 7]));
    hitAdd(x, y, TILE_W, TILE_H, A_OPT, 8);
  }
  for (int i = 0; i < 6; i++) {
    const uint32_t c = arrowRGB(d, kColBands[i], 'F');
    const char* n = "?"; for (int k = 0; k < 7; k++) if (r8::ARROW_PALETTE[k] == c) n = r8::ARROW_NAMES[k];
    tileAt(3 + i, 3, x, y); drawTile(x, y, TILE_W, TILE_H, kColNames[i], n, acc, false, true, u565(c));
    hitAdd(x, y, TILE_W, TILE_H, A_OPT, 2 + i);
  }
  tileAt(11, 3, x, y); drawTile(x, y, TILE_W, TILE_H, "BACK", "", acc); hitAdd(x, y, TILE_W, TILE_H, A_BACK);
}
static void colorsPick(int i) {
#if CYD_STRATA
  if(i==0){gStAccent=(gStAccent+1)%strata::COLOR_COUNT;prefs.putUChar("staccent",gStAccent);}
  if(i==1){gStBandMatch=!gStBandMatch;prefs.putBool("stbandmatch",gStBandMatch);}
  resetKeys();return;
#endif

#if CYD_HORIZON
  hzColorsPick(i); return;
#endif
#if CYD_SCOPE
  scColorsPick(i); return;
#endif
#if CYD_VALENTINE
  v1ColorsPick(i); return;
#endif
#if CYD_REDLINE
  rlColorsPick(i); return;
#endif
  const Snap s = snap();
  if (i == 0) { gColSrc = !gColSrc; savePrefs(); }
  else if (i == 1) {
    bool linked; r8::DetSettings d;
    { Guard gd; linked = g.connected; d = g.det; }
    if (!gColSrc && linked && d.valid) {                  // follows the detector: change the detector's own background colour
      int next = (d.bgColor + 1) % 8;
      ::queueDetectorSetting(53, next);
      { Guard gd; g.det.bgColor = (uint8_t)next; g.detSeq++; }
    } else if (gColSrc) { gFrameCol = (gFrameCol + 1) % 8; savePrefs(); }
  } else if (i == 8) {
    manualFirst();
    gArrowCol[AB_CLEAR] = (uint8_t)((gArrowCol[AB_CLEAR] + 1) % (AC_N + 1)); prefs.putBytes("acol", gArrowCol, AB_N);
  } else if (i >= 2 && i < 8) {
    manualFirst();
    const int ab = abOf(kColBands[i - 2]);
    gArrowCol[ab] = (uint8_t)((gArrowCol[ab] + 1) % AC_N); prefs.putBytes("acol", gArrowCol, AB_N);
  }
  (void)s; resetKeys();
}

// ------------------------------------------------------------------ diagnostics
static uint32_t dSeq = 0xFFFFFFFF, dMs = 0;
static void diagScreen(const View& v, const r8::DetSettings& d) {
  const uint16_t acc = u565(accentRGB(d));
  if (!chg(0, "diag") ) {
    if (millis() - dMs < 1000 && dSeq == dg::seq) return;
  }
  if (millis() - dMs < 1000 && dSeq == dg::seq && ck[1][0]) return;
  dMs = millis(); dSeq = dg::seq; strcpy(ck[1], "x");
  tft.fillScreen(K_BLACK); hitClear();
  drawT("DIAGNOSTICS", 8, 14, ML_DATUM, acc, FB12);
  drawTile(180, 2, 64, 26, "Wi-Fi log", "", acc, dg::wifiOn); hitAdd(180, 2, 64, 26, A_WIFI);
  drawTile(246, 2, 70, 26, "BACK", "", acc); hitAdd(246, 2, 70, 26, A_BACK);
  char b[96]; int y = 34;
  snprintf(b, sizeof b, "Detector %s   Phones %d   %s", v.connected ? "linked" : (v.linkOn ? "searching" : "link off"), (int)gPhone, v.hasVolt ? "" : "");
  drawT(b, 6, y, TL_DATUM, K_WHITE, F2); y += 16;
  snprintf(b, sizeof b, "Packets ok %u bad %u   Link ups %u drops %u", (unsigned)v.pktOk, (unsigned)v.pktBad, (unsigned)dg::C.detConnects, (unsigned)dg::C.detDrops);
  drawT(b, 6, y, TL_DATUM, K_WHITE, F2); y += 16;
  snprintf(b, sizeof b, "Boot #%u  up %lus  heap %uk (min %uk)", dg::rBoot, (unsigned long)(millis() / 1000), (unsigned)(ESP.getFreeHeap() / 1024), (unsigned)(ESP.getMinFreeHeap() / 1024));
  drawT(b, 6, y, TL_DATUM, K_WHITE, F2); y += 16;
  {                                                        // the Spotter (src/spotter/), when one is paired and talking
    SpotState sp; spotSnapshot(sp);
    if (sp.lastMs && millis() - sp.lastMs < 75000) {
      const bool named = sp.label[0] && strcmp(sp.label, "Spotter");
      snprintf(b, sizeof b, "%s%s%s (%s): %d hit%s  BLE %u/s  Wi-Fi %u/s", spotIsPi(sp) ? "Pi box" : "Spotter", named ? " " : "", named ? sp.label : "", sp.pos[0] ? sp.pos : "?",
               sp.n, sp.n == 1 ? "" : "s", (unsigned)sp.bleRate, (unsigned)sp.wifiRate);
      cut(b, F2, 308);
      drawT(b, 6, y, TL_DATUM, K_PHONE, F2); y += 16;
      if (sp.ip[0]) {                                        // the Pi box's phone page
        snprintf(b, sizeof b, "Pi page: http://%s  (%s)", sp.ip, sp.ssid[0] ? sp.ssid : "Wi-Fi");
        cut(b, F1, 308);
        drawT(b, 6, y, TL_DATUM, RGB(180, 180, 180), F1); y += 11;
      }
      if (spotIsPi(sp) && sp.down) {                         // the Pi's inputs that aren't working
        snprintf(b, sizeof b, "Not working: %s", sp.downNames);
        cut(b, F1, 308);
        drawT(b, 6, y, TL_DATUM, K_AMBER, F1); y += 11;
      }
      for (int i = 0; i < sp.n && i < 3; i++) {
        const SpotHit& h = sp.hits[i];
        snprintf(b, sizeof b, "%s%s %d %s %s", h.best >= 70 ? "! " : "  ", spotCatName(h.cat), (int)h.rssi, h.rule, h.name);
        cut(b, F1, 308);
        drawT(b, 6, y, TL_DATUM, h.best >= 70 ? K_WHITE : RGB(180, 180, 180), F1); y += 11;
      }
    }
  }
  if (dg::wifiOn) { snprintf(b, sizeof b, "Wi-Fi " BOARD_WIFI_AP_SSID " pw %s  http://192.168.4.1 (update: /update) %s", dg::apPass, dg::staIp); drawT(b, 6, y, TL_DATUM, K_PHONE, F1); y += 12; }
  y += 2;
  const int maxLines = (238 - y) / 9;
  for (int i = dg::lineCount() - 1, shown = 0; i >= 0 && shown < maxLines; i--) {
    char l[100]; if (!dg::line(i, l, sizeof l, true)) continue;
    cut(l, F1, 314);
    drawT(l, 6, 238 - 9 * (shown + 1), TL_DATUM, RGB(180, 180, 180), F1); shown++;
  }
}

// ------------------------------------------------------------------ forget phones, detector picker
static void forgetScreen(const r8::DetSettings& d) {
  const uint16_t acc = u565(accentRGB(d));
  if (!chg(0, "forget")) return;
  tft.fillScreen(K_BLACK); pageTitle("FORGET PHONES?", acc); hitClear();
  const char* l[] = {"Every phone paired with this display", "is removed. To use a phone again, open",
                     "Pair Phone in this menu, then remove the", "\"@Display\" entry from the phone's Bluetooth",
                     "list and connect again.", "The detector stays paired."};
  for (int i = 0; i < 6; i++) drawT(l[i], 8, 36 + i * 20, TL_DATUM, K_WHITE, F2);
  drawTile(4, 180, 154, 50, "Forget", "", K_RED); hitAdd(4, 180, 154, 50, A_FORGET);
  drawTile(162, 180, 154, 50, "Cancel", "", acc); hitAdd(162, 180, 154, 50, A_BACK);
}
static void forgetNow() {
  gForgetReq = true;
#if DEMO_MODE
  gForgetReq = false; gPhoneBonds = 0;
#endif
  dlog("[ui] forget phones");
  page = PG_MENU;
}

static char pAddr[4][18]; static char pName[4][20]; static uint8_t pType[4];
static uint32_t pOpenMs = 0;
static void pickSlot(int k) {
#if !DEMO_MODE
  if (k < 0 || k > 3 || !pAddr[k][0]) return;
  { bool linked; { Guard gd; linked = g.connected; } if (linked && !strcasecmp(pAddr[k], gSavedAddr.c_str())) return; }
  { Guard gd;
    strlcpy(gPickAddr, pAddr[k], sizeof gPickAddr); strlcpy(gPickName, pName[k], sizeof gPickName); gPickType = pType[k];
    for (int i = 0; i < gPickN; i++) if (!strcasecmp(gPick[i].addr, pAddr[k])) {
      strlcpy(gPickAddr, gPick[i].addr, sizeof gPickAddr); strlcpy(gPickName, gPick[i].name, sizeof gPickName); gPickType = gPick[i].type; } }
  if (!gPickAddr[0]) return;
  if (!strchr(gPickName, '@')) { std::string rn = detNameFor(gPickAddr);   // takes the lock itself
    if (!rn.empty()) { Guard gd; strlcpy(gPickName, rn.c_str(), sizeof gPickName); } }
  if (!pickRequest()) return;                                      // cancels a connect or link setup to another detector
  dlog("[ui] picked detector %s", gPickName);
#else
  (void)k;
#endif
}
static void findDetScreen(const View& v, const r8::DetSettings& d) {
  const uint16_t acc = u565(accentRGB(d));
  if (pOpenMs == 0) { pOpenMs = millis(); resetKeys(); }
  char st[110] = "Demo build: no detector"; char rowT[4][24] = {}, rowV[4][40] = {}; int m = 0; bool cur[4] = {};
#if !DEMO_MODE
  PickDet l[7]; int n; bool linked;
  { Guard gd; n = gPickN; memcpy(l, gPick, sizeof gPick); linked = g.connected; }
  static char ord[4][18]; static char ordName[4][20]; static int no = 0; static uint32_t ordFor = 0;
  if (ordFor != pOpenMs) { ordFor = pOpenMs; no = 0;
    if (!gSavedAddr.empty()) { strlcpy(ordName[no], gModelTxt[0] ? gModelTxt : "Detector", 20); strlcpy(ord[no++], gSavedAddr.c_str(), 18); } }
  for (int i = 0; i < n && no < 4; i++) {
    bool have = false; for (int a = 0; a < no; a++) if (!strcasecmp(ord[a], l[i].addr)) have = true;
    if (!have && millis() - l[i].seen < 45000) strlcpy(ord[no++], l[i].addr, 18);
  }
  int idx[7];
  for (int a = 0; a < no; a++) {
    int f = -1; for (int i = 0; i < n; i++) if (!strcasecmp(l[i].addr, ord[a])) f = i;
    if (f < 0) {
      if (n >= 7) continue;
      PickDet& c = l[n]; memset(&c, 0, sizeof c);
      strlcpy(c.addr, ord[a], sizeof c.addr); strlcpy(c.name, ordName[a], sizeof c.name); c.type = gSavedType; c.seen = millis(); f = n++;
    }
    idx[m++] = f;
  }
  for (int k = 0; k < m; k++) {
    const PickDet& e = l[idx[k]];
    strlcpy(pAddr[k], e.addr, sizeof pAddr[k]); strlcpy(pName[k], e.name, sizeof pName[k]); pType[k] = e.type ? e.type : 1;
    strlcpy(rowT[k], e.name, sizeof rowT[k]); char* at = strchr(rowT[k], '@'); if (at) *at = 0;
    cur[k] = !strcasecmp(e.addr, gSavedAddr.c_str());
    bool known = false;
    for (int b = 0; b < NimBLEDevice::getNumBonds() && !known; b++) known = !strcasecmp(NimBLEDevice::getBondedAddress(b).toString().c_str(), e.addr);
    if (cur[k] && linked) strcpy(rowV[k], "connected");
    else if (cur[k]) strcpy(rowV[k], "selected, connecting");
    else if (millis() - e.seen > 45000) strcpy(rowV[k], "not seen lately");
    else if (v1Name(e.name)) strcpy(rowV[k], "Valentine One, tap to connect");
    else if (e.pairing) strcpy(rowV[k], "in pairing mode");
    else if (known) strcpy(rowV[k], "paired before");
    else strcpy(rowV[k], "needs BT pairing mode");
  }
  for (int k = m; k < 4; k++) pAddr[k][0] = 0;
  char nm[20]; strlcpy(nm, gPickName, sizeof nm); char* at = strchr(nm, '@'); if (at) *at = 0;
  if (gPickState == 1) snprintf(st, sizeof st, "Connecting to %s...", nm);
  else if (gPickState == 3) snprintf(st, sizeof st, "%s refused pairing: turn on BT Pairing on it", nm);
  else if (gPickState == 2) snprintf(st, sizeof st, "Connected to %s.", nm);
  else if (!m) snprintf(st, sizeof st, "Looking for detectors... (%us)", (unsigned)((millis() - pOpenMs) / 1000));
  else snprintf(st, sizeof st, "Tap a detector to switch to it");
#endif
  char key[400]; int kl = snprintf(key, sizeof key, "fd|%s|%d|%u|", st, m, (unsigned)acc);
  for (int k = 0; k < m; k++) kl += snprintf(key + kl, sizeof key - kl, "%s,%s,%d;", rowT[k], rowV[k], (int)cur[k]);
  if (!chg(0, key)) return;
  tft.fillScreen(K_BLACK); pageTitle("DETECTOR", acc); hitClear();
  textBox(6, 30, 308, 22, st, K_WHITE, L_TINY, 3, ML_DATUM);
  for (int k = 0; k < m; k++) {
    const int y = 56 + k * 33;
#if CYD_STRATA
    // Strata list treatment: flat black rows, selected accent rail and divider.
    tft.fillRect(4,y,312,30,K_BLACK);
    if(cur[k])tft.fillRect(4,y,3,30,acc);
    textBox(12,y+1,126,28,rowT[k],K_WHITE,L_MID,3,ML_DATUM,K_BLACK);
    textBox(142,y+1,166,28,rowV[k],cur[k]?acc:K_GREY,L_SM,3,MR_DATUM,K_BLACK);
    tft.fillRect(9,y+29,302,1,u565(strata::grey));
#else
    tile(4, y, 312, 30, acc, cur[k], 2);
    drawT(rowT[k], 12, y + 15, ML_DATUM, K_WHITE, FB9);
    drawT(rowV[k], 308, y + 15, MR_DATUM, cur[k] ? acc : K_GREY, F2);
#endif
    hitAdd(4, y, 312, 30, A_PICK, 100 + k);
  }
  drawTile(4, 192, 154, 42, "BACK", "", acc); hitAdd(4, 192, 154, 42, A_BACK);
  (void)v;
}


// ------------------------------------------------------------------ software update over Wi-Fi (no phone needed)
static char gUpLast[64] = "";        // last step of the previous update try, read from flash at start-up (shown on the Software Update page)
static char gResetWhy[20] = "";
static void upNote(const char* what) { prefs.putString("updstep", what); }   // survives a crash or restart, so the next start can show where it stopped
static void upSay(const char* m) {                                    // status line on the update progress screen
  Serial.printf("[update] %s\n", m);
  { char t[60]; snprintf(t, sizeof t, "%s [%uK free]", m, (unsigned)(ESP.getFreeHeap() / 1024)); upNote(t); }
  tft.fillRect(0, 70, 320, 50, K_BLACK); char t[100]; strlcpy(t, m, sizeof t);
  const Fnt& f = pick(t, 312, L_SM, 3); cut(t, f, 312); drawT(t, 160, 95, MC_DATUM, K_WHITE, f);
}
static void upProgress(int pct) { if (dg::updDraw) dg::updDraw(pct); }
static void runUpdateBody() {                                         // always ends with a restart
  panelRotation(TFT_ROT); tft.fillScreen(K_BLACK);
  const bool clockOnly =
#if CYD_STRATA
    gStrataClockSync;
#else
    false;
#endif
  drawT(clockOnly?"SYNC CLOCK":"SOFTWARE UPDATE", 160, 28, MC_DATUM, K_AMBER, FB12);
  drawT("BOOT button = cancel", 160, 222, MC_DATUM, K_GREY, F2);
  gLinkEnabled = false;
#if !DEMO_MODE
  linkStopNow("software update");   // a pairing under way must not hold the BLE task past the wait below
  relayStop();
#endif
  if (dg::wifiOn) dg::wifiStop();   // free the radio and the memory: Bluetooth is off until the restart
  upSay("Pausing Bluetooth...");
#if !DEMO_MODE
  // gLinkEnabled above only stops the BLE task from STARTING new work; a scan, connect or pairing already under way
  // (a connect alone can run up to 8 s) keeps touching the BLE stack until it finishes on its own, so wait for the
  // task to actually park (ble_task.h sets gBleStopped) before touching anything it owns; if it somehow never does,
  // go on anyway after a generous timeout rather than hang the update forever.
  { const uint32_t t0 = millis(); while (!gBleStopped && millis() - t0 < 9000) delay(50);
    if (!gBleStopped) Serial.println("[update] BLE task did not park in time; tearing down anyway"); }
  // deinit(true) additionally deletes our running GATT server (with its services, characteristics, advertising and
  // any phone connection/bond in progress) as part of the same call. That delete crashed on hardware even with no
  // scan running ("free() target pointer is outside heap areas", same spot every time) -- tearing down a live server
  // like that is a known fragile corner of this Bluetooth library. deinit(false) skips deleting our objects and only
  // shuts down the Bluetooth radio and host stack, which is most of the memory this is actually after; our server
  // object is left allocated but unused, which is fine since every path through this function ends in ESP.restart().
  NimBLEDevice::deinit(false);
#else
  delay(1500);
#endif
  String err; bool ok = false, newer = false; net::Manifest m;
  if (!wifiSsid[0]) err = "no Wi-Fi network set up";
  else if (!net::join(wifiSsid, wifiPass, upSay)) err = net::cancelled() ? String("cancelled") : String("could not join ") + wifiSsid + " (check the password)";
  else if (!net::syncClock(upSay,clockOnly)) err = "could not set the clock (no internet?)";
  else if(clockOnly){ok=true;}
  else if (net::fetchManifest(m, DEMO_MODE, upSay, err)) {
    if (m.build == FW_BUILD) { upSay("Already up to date"); }
    else {
      newer = true; char t[100]; snprintf(t, sizeof t, "Installing %s", m.build.c_str()); upSay(t);
      panelRotation(TFT_ROT);
      if (dg::updDraw) dg::updDraw(0);
      ok = net::install(m, upSay, upProgress, err);
    }
  }
  WiFi.disconnect(true); WiFi.mode(WIFI_OFF);
  tft.fillRect(0, 70, 320, 150, K_BLACK);
  if (ok) drawT(clockOnly?"Clock synced. Restarting...":"Updated. Restarting...", 160, 110, MC_DATUM, RGB(60, 230, 90), FB12);
  else if (!newer && !err.length()) drawT("You have the latest version", 160, 110, MC_DATUM, RGB(60, 230, 90), FB12);
  else { drawT(clockOnly?"Clock sync failed":"Update failed", 160, 90, MC_DATUM, K_RED, FB12); char t[110]; strlcpy(t, err.c_str(), sizeof t);
         const Fnt& f = pick(t, 312, L_TINY, 3); cut(t, f, 312); drawT(t, 160, 130, MC_DATUM, K_WHITE, f); }
  drawT("The display restarts in a moment", 160, 190, MC_DATUM, K_GREY, F2);
  Serial.printf("[update] %s\n", ok ? "installed" : (err.length() ? err.c_str() : "up to date"));
  upNote(ok ? (clockOnly?"clock synced":"installed OK") : err.length() ? (String("failed: ") + err).c_str() : "already up to date");
  delay(ok ? 1500 : 4500);
  ESP.restart();
}
// The whole update runs in its own task with a big stack: the TLS handshake needs far more stack than the Arduino loop task has,
// and an overflow there restarts the display with no message. The UI loop just waits.
static volatile bool gUpDone = false;
static void upTask(void*) { runUpdateBody(); gUpDone = true; vTaskDelete(nullptr); }
static void runUpdate() {
  upNote("starting");
  gUpDone = false;
  if (xTaskCreatePinnedToCore(upTask, "upd", 24576, nullptr, 2, nullptr, 1) != pdPASS) { upNote("no memory for the update task"); runUpdateBody(); return; }
  while (!gUpDone) delay(50);
}

static void updateScreen(const r8::DetSettings& d) {
  const uint16_t acc = u565(accentRGB(d));
  char key[240]; snprintf(key, sizeof key, "upd|%s|%s|%u|%s", wifiSsid, updMsg, (unsigned)acc, gUpLast);
  if (!chg(0, key)) return;
  tft.fillScreen(K_BLACK); pageTitle("SOFTWARE UPDATE", acc); hitClear();
  char b[100];
  snprintf(b, sizeof b, "Installed: %s (%s)", FW_BUILD, DEMO_MODE ? "demo" : "real"); drawT(b, 8, 36, TL_DATUM, K_WHITE, F2);
  snprintf(b, sizeof b, "Wi-Fi: %s", wifiSsid[0] ? wifiSsid : "not set up yet"); drawT(b, 8, 56, TL_DATUM, wifiSsid[0] ? K_WHITE : K_AMBER, F2);
  drawT("Downloads the newest version from GitHub.", 8, 76, TL_DATUM, K_GREY, F2);
  drawT("Bluetooth pauses, then the display restarts.", 8, 92, TL_DATUM, K_GREY, F2);
  if (updMsg[0]) drawT(updMsg, 8, 108, TL_DATUM, acc, F2);
  else if (gUpLast[0]) { char t[100]; snprintf(t, sizeof t, "Last try: %s", gUpLast); drawT(t, 8, 108, TL_DATUM, K_AMBER, F1); snprintf(t, sizeof t, "Last restart: %s", gResetWhy); drawT(t, 8, 124, TL_DATUM, K_GREY, F1); }
  drawTile(4, 146, 312, 42, "Install latest update", "", acc, false, wifiSsid[0] != 0); if (wifiSsid[0]) hitAdd(4, 146, 312, 42, A_UPDGO);
  drawTile(4, 194, 154, 42, "Wi-Fi network", "", acc); hitAdd(4, 194, 154, 42, A_NETS);
  drawTile(162, 194, 154, 42, "BACK", "", acc); hitAdd(162, 194, 154, 42, A_BACK);
}

// networks found by the scan (strongest first)
struct Net { char ssid[34]; int8_t rssi; bool open; };
static Net nets[6]; static int nNets = 0; static bool needScan = true;
static void scanNets() {
  tft.fillScreen(K_BLACK); drawT("Scanning for Wi-Fi networks...", 160, 120, MC_DATUM, K_WHITE, FB9);
  if (!dg::wifiOn) WiFi.mode(WIFI_STA);
  int n = WiFi.scanNetworks(false, false);
  nNets = 0;
  for (int pass = 0; pass < (n > 0 ? n : 0); pass++) {                // repeatedly take the strongest not yet listed
    int best = -1;
    for (int i = 0; i < n; i++) {
      String s = WiFi.SSID(i); if (!s.length()) continue;
      bool dup = false; for (int k = 0; k < nNets; k++) if (s == nets[k].ssid) dup = true;
      if (dup) continue;
      if (best < 0 || WiFi.RSSI(i) > WiFi.RSSI(best)) best = i;
    }
    if (best < 0 || nNets >= 6) break;
    strlcpy(nets[nNets].ssid, WiFi.SSID(best).c_str(), sizeof nets[nNets].ssid);
    nets[nNets].rssi = (int8_t)WiFi.RSSI(best); nets[nNets].open = WiFi.encryptionType(best) == WIFI_AUTH_OPEN; nNets++;
  }
  WiFi.scanDelete(); if (!dg::wifiOn) WiFi.mode(WIFI_OFF);
  needScan = false; resetKeys();
}
static void wifiScreen(const r8::DetSettings& d) {
  if (needScan) scanNets();
  // accent is captured once when the page opens: it follows the detector's settings, which are re-read every ~2 s
  static uint16_t accW; if (!ck[0][0]) accW = u565(accentRGB(d));
  const uint16_t acc = accW;
  char key[300]; int kl = snprintf(key, sizeof key, "wifi|%u|%d|", (unsigned)acc, nNets);
  for (int i = 0; i < nNets; i++) kl += snprintf(key + kl, sizeof key - kl, "%s;", nets[i].ssid);
  if (!chg(0, key)) return;
  tft.fillScreen(K_BLACK); pageTitle("CHOOSE YOUR WI-FI", acc); hitClear();
  if (!nNets) drawT("No networks found. Try Rescan.", 160, 100, MC_DATUM, K_GREY, FB9);
  for (int i = 0; i < nNets; i++) {
    const int y = 30 + i * 28;
    tile(4, y, 312, 26, acc, !strcmp(nets[i].ssid, wifiSsid), 1);
    char t[40]; strlcpy(t, nets[i].ssid, sizeof t); const Fnt& f = pick(t, 230, L_TINY, 3); cut(t, f, 230);
    drawT(t, 12, y + 13, ML_DATUM, K_WHITE, f);
    char r[24]; snprintf(r, sizeof r, "%s%d dBm", nets[i].open ? "open  " : "", nets[i].rssi); drawT(r, 308, y + 13, MR_DATUM, K_GREY, F1);
    hitAdd(4, y, 312, 26, A_PICK, 200 + i);
  }
  drawTile(4, 200, 100, 36, "Rescan", "", acc); hitAdd(4, 200, 100, 36, A_RESCAN);
  drawTile(110, 200, 100, 36, "Other...", "", acc); hitAdd(110, 200, 100, 36, A_OTHER);
  drawTile(216, 200, 100, 36, "BACK", "", acc); hitAdd(216, 200, 100, 36, A_BACK);
}

// touch keyboard: kbTarget 0 = network name (hidden networks), 1 = password
static char kbBuf[72]; static int kbLen = 0, kbMode = 0, kbTarget = 1; static bool kbShow = false; static char kbSsid[40];
static const char* const KB_ROWS[4][3] = {
  {"qwertyuiop", "asdfghjkl", "zxcvbnm"}, {"QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"},
  {"1234567890", "!@#$%^&*()", "-_=+.,/"}, {"[]{}<>\\|;:", "'\"~`?/", "-_=+.,"}};
enum { KS_SHIFT = 1001, KS_BKSP, KS_MODE, KS_SHOW, KS_OK, KS_CANCEL };
static void kbStart(int target, const char* ssid) {
  kbTarget = target; kbLen = 0; kbBuf[0] = 0; kbMode = 0; kbShow = false; strlcpy(kbSsid, ssid, sizeof kbSsid);
#if CYD_STRATA
  if(target==2){strlcpy(kbBuf,gStrataModel,sizeof kbBuf);kbLen=strlen(kbBuf);}
  if(target==3){kbMode=2;kbShow=true;}
#endif
  page = PG_KEYS; resetKeys();
}
static void kbKey(int x, int y, int w, int h, const char* label, int code, uint16_t acc, bool hi = false) {
  tft.fillRoundRect(x + 1, y + 1, w - 2, h - 2, 5, hi ? dim565(acc, 45) : RGB(40, 40, 40));
  tft.drawRoundRect(x + 1, y + 1, w - 2, h - 2, 5, hi ? acc : RGB(90, 90, 90));
  char t[8]; strlcpy(t, label, sizeof t); drawT(t, x + w / 2, y + h / 2, MC_DATUM, K_WHITE, strlen(t) > 2 ? F2 : FB12);
  hitAdd(x, y, w, h, A_KEY, code);
}
static void keysScreen(const r8::DetSettings& d) {
  const uint16_t acc = u565(accentRGB(d));
  char key[40]; snprintf(key, sizeof key, "kbl|%d|%d|%d|%u", kbMode, kbShow, kbTarget, (unsigned)acc);
  const bool layout = chg(0, key);
  if (layout) {
    tft.fillScreen(K_BLACK); hitClear();
    char t[60]; if (kbTarget == 3) strcpy(t,"Local YYYYMMDDHHMM"); else if (kbTarget == 2) strcpy(t,"Vehicle model"); else if (kbTarget == 0) strcpy(t, "Network name"); else snprintf(t, sizeof t, "Password for %s", kbSsid);
    char tt[60]; strlcpy(tt, t, sizeof tt); cut(tt, F2, 262); drawT(tt, 6, 12, ML_DATUM, acc, F2);
    kbKey(278, 2, 40, 22, "X", KS_CANCEL, acc);
    const int KH = 38;
    for (int r = 0; r < 3; r++) {
      const char* row = KB_ROWS[kbMode][r]; const int n = (int)strlen(row), y = 62 + r * 40;
      int x0 = r == 2 ? (320 - (n * 32 + 96)) / 2 : (320 - n * 32) / 2;
      if (r == 2) {
        kbKey(x0, y, 48, KH, kbMode >= 2 ? (kbMode == 2 ? "1/2" : "2/2") : (kbMode == 1 ? "abc" : "ABC"), KS_SHIFT, acc, kbMode == 1);
        x0 += 48;
      }
      for (int i = 0; i < n; i++) { char l[2] = {row[i], 0}; kbKey(x0 + i * 32, y, 32, KH, l, (unsigned char)row[i], acc); }
      if (r == 2) kbKey(x0 + n * 32, y, 48, KH, "DEL", KS_BKSP, acc);
    }
    kbKey(0, 182, 56, KH, kbMode >= 2 ? "abc" : "123", KS_MODE, acc);
    kbKey(56, 182, 136, KH, "space", ' ', acc);
    kbKey(192, 182, 56, KH, kbShow ? "hide" : "show", KS_SHOW, acc, kbShow);
    kbKey(248, 182, 72, KH, "OK", KS_OK, acc, true);
    ck[1][0] = 0;
  }
  char fk[100]; snprintf(fk, sizeof fk, "%s|%d|%d", kbBuf, kbShow, (int)(millis() / 500 & 1));
  if (chg(1, fk)) {
    tft.fillRect(0, 28, 320, 32, K_BLACK); tft.drawRoundRect(2, 28, 316, 30, 5, acc);
    char vis[72]; int n = kbLen;
    if (kbShow || kbTarget != 1) strlcpy(vis, kbBuf, sizeof vis); else { for (int i = 0; i < n; i++) vis[i] = i == n - 1 ? kbBuf[i] : '*'; vis[n] = 0; }
    if (n && !kbShow && kbTarget == 1 && (millis() / 500 & 1)) vis[n - 1] = '*';
    const char* p = vis; while (tw(p, FB12) > 296 && *p) p++;         // keep the end of a long entry in view
    drawT(p, 8, 43, ML_DATUM, K_WHITE, FB12);
  }
}
static void kbPress(int code) {
  const int maxLen = kbTarget == 3 ? 12 : kbTarget == 2 ? 23 : kbTarget == 0 ? 32 : 63;
  if (code == KS_SHIFT) { kbMode = kbMode == 0 ? 1 : kbMode == 1 ? 0 : kbMode == 2 ? 3 : 2; ck[0][0] = 0; }
  else if (code == KS_MODE) { kbMode = kbMode >= 2 ? 0 : 2; ck[0][0] = 0; }
  else if (code == KS_SHOW) { kbShow = !kbShow; ck[0][0] = 0; }
  else if (code == KS_BKSP) { if (kbLen) kbBuf[--kbLen] = 0; }
  else if (code == KS_CANCEL) { page = kbTarget==3?PG_STCLOCK:kbTarget==2?PG_STVEH:PG_UPDATE; resetKeys(); }
  else if (code == KS_OK) {
#if CYD_STRATA
    if(kbTarget==3){bool ok=strata::setLocalClock(kbBuf,gStrataZone);strlcpy(gStrataClockMsg,ok?"Clock set.":"Invalid date/time (YYYYMMDDHHMM).",sizeof gStrataClockMsg);page=PG_STCLOCK;resetKeys();return;}
    if(kbTarget==2){strlcpy(gStrataModel,kbBuf,sizeof gStrataModel);prefs.putString("stmodel",gStrataModel);page=PG_STVEH;resetKeys();return;}
#endif
    if (kbTarget == 0) { if (kbLen) kbStart(1, kbBuf); }                 // typed network name: now its password
    else {
      strlcpy(wifiSsid, kbSsid, sizeof wifiSsid); strlcpy(wifiPass, kbBuf, sizeof wifiPass);
      prefs.putString("ssid", wifiSsid); prefs.putString("pass", wifiPass);
      snprintf(updMsg, sizeof updMsg, "Saved. Tap Install to update."); page = PG_UPDATE; resetKeys();
    }
  }
  else if (code >= 32 && code < 127 && (kbTarget!=3||(code>='0'&&code<='9')) && kbLen < maxLen) { kbBuf[kbLen++] = (char)code; kbBuf[kbLen] = 0; if (kbMode == 1) { kbMode = 0; ck[0][0] = 0; } }
}

// ------------------------------------------------------------------ touch calibration
static void drawCross(int x, int y, uint16_t col) {
  tft.drawFastHLine(x - 14, y, 29, col); tft.drawFastVLine(x, y - 14, 29, col); tft.drawCircle(x, y, 8, col);
}
static void calMessage(const char* l1, const char* l2, uint16_t col) {
  tft.fillScreen(C_BG);
  drawT(l1, 160, 100, MC_DATUM, col, FB12);
  if (l2 && l2[0]) drawT(l2, 160, 140, MC_DATUM, K_WHITE, F2);
}
// Waits for a press, averages the raw readings while it is held, then waits for release. False on timeout (20 s) or BOOT.
static bool captureRaw(int& outRx, int& outRy) {
  int x, y, rx, ry; uint32_t t0 = millis();
  while (xt::read(x, y, &rx, &ry) && millis() - t0 < 5000) delay(10);
  delay(150); t0 = millis();
  while (!xt::read(x, y, &rx, &ry)) { if (digitalRead(BOARD_BOOT_PIN) == LOW) return false; if (millis() - t0 > 20000) return false; delay(10); }
  long sx = 0, sy = 0; int n = 0; uint32_t t1 = millis();
  while (millis() - t1 < 350) { if (xt::read(x, y, &rx, &ry)) { sx += rx; sy += ry; n++; } delay(8); }
  if (n < 5) return false;
  outRx = (int)(sx / n); outRy = (int)(sy / n);
  t0 = millis(); while (xt::read(x, y, &rx, &ry) && millis() - t0 < 5000) delay(10);
  return true;
}
// Menu > Calibrate Touch, or the PC tool's button: tap four crosses; the mapping is stored in flash. BOOT cancels.
static void calibrate() {
  uint32_t t = millis();
  while (digitalRead(BOARD_BOOT_PIN) == LOW && millis() - t < 3000) delay(10);
  panelRotation(TFT_ROT);
  const int px[4] = {xt::kTx0, xt::kTx1, xt::kTx1, xt::kTx0}, py[4] = {xt::kTy0, xt::kTy0, xt::kTy1, xt::kTy1};
  int rx[4], ry[4];
  for (int i = 0; i < 4; i++) {
    tft.fillScreen(C_BG); drawCross(px[i], py[i], C_AMBER);
    char msg[40]; snprintf(msg, sizeof msg, "Tap the + with a fingertip (%d of 4)", i + 1);
    drawT(msg, 160, 112, MC_DATUM, K_WHITE, F2); drawT("BOOT button = cancel", 160, 132, MC_DATUM, C_GRAY, F2);
    if (!captureRaw(rx[i], ry[i])) { calMessage("Calibration cancelled", "old settings kept", C_AMBER); delay(1200); return; }
    drawCross(px[i], py[i], C_GREEN); delay(250);
  }
  xt::Cal c;
  if (!xt::fitCal(rx, ry, c)) { calMessage("Calibration failed", "taps were too close together - try again", C_RED); delay(2000); return; }
  xt::cal() = c; xt::saveCal(prefs);
  Serial.printf("[touch] calibrated: swap=%d aL=%.0f aR=%.0f bT=%.0f bB=%.0f\n", c.swap, c.aL, c.aR, c.bT, c.bB);
  const int bx = 100, by = 98, bw = 120, bh = 44;                      // a dot follows the finger; tap Done (or press BOOT) to finish
  tft.fillScreen(C_BG);
  drawT("Saved", 160, 28, MC_DATUM, C_GREEN, FB12);
  drawT("Touch the screen to test: the dot follows your finger", 160, 56, MC_DATUM, K_WHITE, F2);
  tft.fillRoundRect(bx, by, bw, bh, 10, C_AMBER); drawT("Done", 160, by + bh / 2, MC_DATUM, K_BLACK, FB12);
  drawT("or press the BOOT button", 160, 224, MC_DATUM, C_GRAY, F2);
  { uint32_t t1 = millis();
    while (millis() - t1 < 120000 && digitalRead(BOARD_BOOT_PIN) != LOW) {
      int x, y;
      if (xt::read(x, y)) { if (x >= bx && x < bx + bw && y >= by && y < by + bh) break; tft.fillCircle(x, y, 5, TFT_MAGENTA); }
      delay(10);
    } }
  uint32_t t2 = millis();
  while (digitalRead(BOARD_BOOT_PIN) == LOW && millis() - t2 < 3000) delay(10);
  { int x, y; t2 = millis(); while (xt::read(x, y) && millis() - t2 < 3000) delay(10); }
}
static void calibrateAndRepaint() { calibrate(); drawn = (Page)255; needRepaint = true; }

// ------------------------------------------------------------------ touch handling
static void act(const Hit& h) {
  switch (h.id) {
#if CYD_STRATA
    case A_PIMARK: piManualMark(gPv); break;
    case A_STRATA: gStrataPanel=(gStrataPanel+1)%strata::PANEL_COUNT;prefs.putUChar("stpanel",gStrataPanel);break;
#endif
    case A_MENU:
#if CYD_STRATA
      stMenuPage=0;
#endif
      page = PG_MENU; break;
    case A_BACK: goBack(); break;
    case A_EXIT: page = PG_MAIN; break;
    case A_MUTE: sendCmd(0); break;
    case A_LOCK: sendCmd(1); break;
    case A_PIMUTE: piMute(gPv); needRepaint = true; break;               // quiet until the Pi stops sending it
    case A_PILOCK: piLockOut(gPv); needRepaint = true; break;            // NOT POLICE: quiet, and the Pi learns from it
    case A_MUTEANY: if (!strcmp(muteCmd, "BTreqMUTE:4") || !strcmp(muteCmd, "BTreqMUTE:1")) sendCmd(0); break;   // taps only ever mute
    case A_ITEM: menuItemTap(h.arg); break;
    case A_OPT:
      if (page == PG_LAYOUT) layoutPick(h.arg);
#if CYD_PANEL_COMPAT
      else if (page == PG_PANEL) panelPick(h.arg);
#endif
      else if (page == PG_INFO) infoPick(h.arg);
      else if (page == PG_COLORS) colorsPick(h.arg);
#if CYD_STRATA
      else if(page==PG_STVEH){
        if(h.arg==20){brandPage=0;openPage(PG_BRAND);}
        else if(h.arg==21)kbStart(2,"");
        else if(h.arg==22){gStrataLogo=(gStrataLogo+1)%strata::LOGO_STYLE_COUNT;prefs.putUChar("stlogo",gStrataLogo);resetKeys();}
      }else if(page==PG_STCLOCK){
        if(h.arg==30){gStrataZone=(gStrataZone+1)%strata::ZONE_COUNT;prefs.putUChar("stzone",gStrataZone);resetKeys();}
        else if(h.arg==31){gStrata12h=!gStrata12h;prefs.putUChar("st12h",gStrata12h);resetKeys();}
        else if(h.arg==32)kbStart(3,"");
        else if(h.arg==33){if(wifiSsid[0]){gStrataClockSync=true;runUpdate();gStrataClockSync=false;}else{strlcpy(gStrataClockMsg,"Set up Wi-Fi first.",sizeof gStrataClockMsg);resetKeys();}}
        else if(h.arg==34)openPage(PG_UPDATE);
      }
#endif
      break;
    case A_PGUP: if (brandPage > 0) brandPage--; resetKeys(); break;
    case A_PGDN: brandPage++; resetKeys(); break;
    case A_PICK:
      if (page == PG_BRAND) brandPick(h.arg);
      else if (page == PG_WIFI) { const int k = h.arg - 200; if (k >= 0 && k < nNets) { if (nets[k].open) { strlcpy(wifiSsid, nets[k].ssid, sizeof wifiSsid); wifiPass[0] = 0; prefs.putString("ssid", wifiSsid); prefs.putString("pass", ""); snprintf(updMsg, sizeof updMsg, "Saved (open network)."); page = PG_UPDATE; } else kbStart(1, nets[k].ssid); } }
      else pickSlot(h.arg - 100);
      break;
    case A_WIFI: if (dg::wifiOn) dg::wifiStop(); else dg::wifiStart(prefs); dSeq = 0xFFFFFFFF; ck[1][0] = 0; break;
    case A_FORGET: forgetNow(); break;
    case A_KEY: kbPress(h.arg); return;                                // keeps the keyboard's own redraw keys
    case A_UPDGO:
#if CYD_STRATA
      gStrataClockSync=false;
#endif
      runUpdate();break;
    case A_NETS: needScan = true; page = PG_WIFI; break;
    case A_RESCAN: needScan = true; break;
    case A_OTHER: kbStart(0, ""); return;
  }
  resetKeys();
}
static void pollTouch(const View& v) {
#if CROWPANEL_STRATA
  // Capacitive taps act on release, not on a transient absence of new frames.
  static crowtouch::Tap tap;
  int x=0,y=0;
  const bool sample=xt::read(x,y);
  if(!tap.update(sample,xt::pressed(),xt::invalid(),x,y,(int)page,drawnRot))return;
  x=tap.x;y=tap.y;
  toDrawn(drawnRot, x, y);
  if (nativeStrataDrawn) { x = crowstrata::logicalX(x); y = crowstrata::logicalY(y); }
  else if (x >= 320 || y >= 240) return;
  const Hit* h = hitAt(x, y);
  if (h) act(*h);
#else
  // Acts once per press (like the original firmware), so a flickery release or a slightly moving finger cannot swallow a tap.
  static bool wasDown = false; static uint32_t lastAct = 0, lastSeen = 0;
  int x, y;
  const bool down = xt::read(x, y);
  const uint32_t now = millis();
  if (down) lastSeen = now;
  if (!down) { if (now - lastSeen > 60) wasDown = false; return; }
  // first touch on a freshly flashed board (no saved calibration): go straight into calibration. Offered once per power-up,
  // so cancelling with BOOT does not trap the user in it.
  #if BOARD_TOUCH_CAL
  { static bool autoCalTried = false;
    if (!xt::calValid() && !autoCalTried && !wasDown) { autoCalTried = true; calibrateAndRepaint(); wasDown = true; lastAct = millis(); lastSeen = lastAct; return; } }
  #endif
  if (wasDown || now - lastAct < (page == PG_KEYS ? 110u : 250u)) return;
  wasDown = true; lastAct = now;
  toDrawn(drawnRot, x, y);
#if CROWPANEL_STRATA
  if(nativeStrataDrawn){x=crowstrata::logicalX(x);y=crowstrata::logicalY(y);}
  else if(x>=320||y>=240)return;
#endif
#if DEMO_MODE
  if (page == PG_MAIN && (v.mode == M_ALERT || v.mode == M_CAM) && !v1Look() && x >= 268 && y < 32) { page = PG_MENU; resetKeys(); return; }   // demo alerts never end: menu button
#endif
  const Hit* h = hitAt(x, y);
  if (h) { act(*h); return; }                                          // only the menu button opens the menu from the main screen; a tap elsewhere does nothing
#endif
}
// BOOT button: hold ~0.7 s opens the menu from the main screen, and closes it from the menu (touch is the main way).
static void pollButton() {
  static uint32_t downAt = 0; static bool fired = false;
  if (digitalRead(BOARD_BOOT_PIN) == LOW) {
    if (!downAt) { downAt = millis(); fired = false; }
    if (!fired && millis() - downAt > 700) { fired = true; page = page == PG_MAIN ? PG_MENU : PG_MAIN; resetKeys(); }
  } else downAt = 0;
}

// ------------------------------------------------------------------ public interface used by the core (docs/BOARDS.md)
static void setBrightness(uint8_t duty) {
#if CYD_STRATA && !CROWPANEL_STRATA
  // Keep PWM duty unchanged unless the user actually changes brightness.
  static int lastDuty = -1;
  if (lastDuty == duty) return;
  lastDuty = duty;
#endif
  ledcWrite(BL_CH, duty);
}
#define CYD_OPTS (CYD_STRATA || CYD_HORIZON || CYD_SCOPE || CYD_VALENTINE || CYD_REDLINE)
static void cfgExtra() {
  Serial.printf(" colsrc=%d frame=%d ibmatch=%d btns=%d", gColSrc, gFrameCol, gInfoMatch ? 1 : 0, gAlertBtns ? 1 : 0);
  if (CYD_OPTS) Serial.print(" opts=1");
}
static void begin() {
  buildPickList();
  xt::begin();
  xt::loadCal(prefs);
  gColSrc = prefs.getUChar("colsrc", 0) ? 1 : 0;
  { int f = prefs.getUChar("frame", 5); gFrameCol = (f >= 0 && f < 8) ? f : 5; }
  gInfoMatch = prefs.getBool("ibmatch", true);
#if CYD_STRATA
  gStAccent=strata::colorIndex(prefs.getUChar("staccent",gColSrc?1+(prefs.getUChar("frame",5)&7):0));gStPiMode=strata::piMode(prefs.getUChar("stpimode",0));gStBandMatch=prefs.getBool("stbandmatch",gColSrc!=0);
  gStrataPanel=strata::panel(prefs.getUChar("stpanel",0));gStrataBrand=strata::brand(prefs.getUChar("stbrand",0));
  strlcpy(gStrataModel,prefs.getString("stmodel","").c_str(),sizeof gStrataModel);
  gStrataLogo=strata::logoStyle(prefs.getUChar("stlogo",0)); gStrataZone=strata::zone(prefs.getUChar("stzone",0)); gStrata12h=prefs.getUChar("st12h",1)!=0;
#endif
  { uint8_t t[6]; if (prefs.getBytes("v1col", t, 6) == 6) for (int i = 0; i < 6; i++) gV1Col[i] = t[i] & 7; }
  { uint8_t t[6]; if (prefs.getBytes("rlcol", t, 6) == 6) for (int i = 0; i < 6; i++) gRlCol[i] = t[i] & 7; }
  gScPh = prefs.getUChar("scph", 0) & 3; gScMph = prefs.getBool("scmph", true); gScCmp = prefs.getBool("sccmp", true);
  gHzScene = prefs.getUChar("hzscene", 0) & 3;
  gAlertBtns = prefs.getBool("btns", true);
  strlcpy(gUpLast, prefs.getString("updstep", "").c_str(), sizeof gUpLast);
  { const char* r = "power on"; switch (esp_reset_reason()) { case ESP_RST_SW: r = "software"; break; case ESP_RST_PANIC: r = "CRASH"; break; case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: r = "watchdog"; break;
      case ESP_RST_BROWNOUT: r = "LOW POWER"; break; case ESP_RST_DEEPSLEEP: r = "sleep"; break; default: break; } strlcpy(gResetWhy, r, sizeof gResetWhy); }
  Serial.printf("[boot] reset reason: %s, last update step: %s\n", gResetWhy, gUpLast);
  strlcpy(wifiSsid, prefs.getString("ssid", "").c_str(), sizeof wifiSsid);
  strlcpy(wifiPass, prefs.getString("pass", "").c_str(), sizeof wifiPass);
  dg::updDraw = [](int pct) {                                          // progress screen while a Wi-Fi update is written
    if (pct < 0) { needRepaint = true; resetKeys(); return; }
    static int shown = -2;
    if (pct == 0 || shown == -2) { panelRotation(TFT_ROT); tft.fillScreen(K_BLACK); drawT("UPDATING", 160, 80, MC_DATUM, K_AMBER, FB18);
                                   drawT("Do not unplug the display", 160, 120, MC_DATUM, K_WHITE, F2); shown = 0; }
    if (pct >= 101) { tft.fillRect(0, 140, 320, 60, K_BLACK); drawT("Done: restarting", 160, 160, MC_DATUM, RGB(60, 230, 90), FB12); return; }
    tft.drawRoundRect(30, 150, 260, 22, 6, K_WHITE); tft.fillRoundRect(32, 152, 256 * pct / 100, 18, 4, K_AMBER);
  };
  tft.init();
  applyGamma();
#if CYD_PANEL_COMPAT
  panelColors.load(prefs); panelColors.apply(tftHW, layoutRotation());
#endif
  ledcSetup(BL_CH, 5000, 8);
  ledcAttachPin(BL_PIN, BL_CH);
  panelRotation(layoutRotation()); drawnRot = layoutRotation();
  tft.fillScreen(C_BG);
  applyBrightness();
}
static void setLayout(int) { needRepaint = true; }
static void requestRebuild() { needRepaint = true; resetKeys(); }
// A new screen (page, idle <-> alert <-> camera, theme) is drawn off-screen, 40 rows at a time, and each strip is pushed to the
// display in one go: the display never shows a cleared or half-drawn screen. The whole screen is drawn once per strip with
// `tft` pointed at the strip (origin shifted up), so every piece of the UI draws exactly as it does on the display. Parts
// that use their own sprite draw straight into the strip instead (gInStrip). Returns false when the memory for a strip
// can't be had, and the caller falls back to clear-then-draw.
// A new screen is drawn once, off-screen, into one full-size 16-bit buffer (320x240x2 = 150 KB, allocated only for that moment)
// and pushed to the display in one go: no blank, no half-drawn screen. No drawing origin is shifted (an earlier version drew in
// 40-row strips with a shifted origin and hung the display in the library's sprite code).
// If the memory for the buffer is not there (a large free block is needed), or the picture comes out blank, nothing is pushed and
// the caller draws the old way. Everything is logged as "[frame] ..." on the serial console. -DSTRIP_COMPOSE=0 turns it off.
#ifndef STRIP_COMPOSE
#define STRIP_COMPOSE 1
#endif
static bool gStripBad = false;
template <class F> static bool composeStrips(F draw) {
#if !defined(NO_TEXT_SPRITE) && STRIP_COMPOSE
  if (gStripBad) return false;
  const int W = tft.width(), H = tft.height();
  const uint32_t t0 = millis();
#if CROWPANEL_STRATA
  // Keep a full RGB565 transition buffer in PSRAM rather than allocating on every tap.
  if (gStrip.created() && (gStrip.width() != W || gStrip.height() != H)) gStrip.deleteSprite();
  if (!gStrip.created()) {
    gStrip.setColorDepth(16);
    gStrip.setAttribute(PSRAM_ENABLE, true);
  }
#else
  gStrip.setColorDepth(16);
#endif
  if (!gStrip.created() && !gStrip.createSprite(W, H)) {
    Serial.printf("[frame] no memory for %dx%d (free heap %u, largest block %u)\n", W, H, (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
    return false;
  }
#if CROWPANEL_STRATA
  const uint32_t composeStart = micros();
#endif
  gInStrip = true; tftP = &gStrip;
  gStrip.fillSprite(C_BG);
  resetKeys(); hitClear();
  draw();
  tftP = &tftHW; gInStrip = false;
  uint32_t ink = 0;
#if CROWPANEL_STRATA
  // Validate nonblank rendering without counting every sampled pixel.
  const uint32_t drawUs = micros();
  const uint32_t composeUs = drawUs - composeStart;
  for (int y = 0; y < H && !ink; y += 3)
    for (int x = 0; x < W; x += 3)
      if (gStrip.readPixel(x, y) != C_BG) { ink = 1; break; }
  const uint32_t scanUs = micros() - drawUs;
#else
  for (int y = 0; y < H; y += 3) for (int x = 0; x < W; x += 3) if (gStrip.readPixel(x, y) != C_BG) ink++;
#endif
  Serial.printf("[frame] ink=%u drawn in %ums, heap %u, largest block %u\n", (unsigned)ink, (unsigned)(millis() - t0), (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMaxAllocHeap());
  bool ok = ink > 0;                                      // every screen has something on it: blank means the drawing missed the buffer
#if CROWPANEL_STRATA
  const uint32_t transferStart = micros();
#endif
  if (ok) gStrip.pushSprite(0, 0); else { gStripBad = true; Serial.println("[frame] blank: off-screen drawing is off for this session"); }
#if CROWPANEL_STRATA
  Serial.printf("[frame] compose=%lu us validation=%lu us transfer=%lu us pixels=%lu total=%lu ms\n", (unsigned long)composeUs, (unsigned long)scanUs, (unsigned long)(micros()-transferStart), ok ? (unsigned long)W*H : 0ul, (unsigned long)(millis()-t0));
#endif
#if CROWPANEL_STRATA
  if (!ok) gStrip.deleteSprite();
#else
  gStrip.deleteSprite();
#endif
  return ok;
#else
  (void)draw; return false;
#endif
}
#if CYD_OPTS
// The look's own menu settings for the web installer (theme_opts.h). Same values and saved keys as the screen menus.
static void optList() {
#if CYD_STRATA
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
#elif CYD_HORIZON
  opts::pick("scene", "Scene", gHzScene & 3, HZ_SCENE_NAMES, 4);
#elif CYD_SCOPE
  opts::pick("phos", "Phosphor", gScPh & 3, SC_PH_NAMES, 4);
  opts::onOff("speed", "Speed", gScMph);
  opts::onOff("compass", "Compass", gScCmp);
#else
  for (int i = 0; i < 6; i++) {
    char k[4] = {'c', (char)('0' + i), 0};
#if CYD_VALENTINE
    opts::pick(k, V1_PART[i], gV1Col[i] & 7, V1_NAMES, 8);
#else
    opts::pick(k, RL_PART[i], gRlCol[i] & 7, V1_NAMES, 8);
#endif
  }
#endif
}
static bool optSet(const char* k, const char* v) {
  int n = 0;
#if CYD_STRATA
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
#elif CYD_HORIZON
  if (strcmp(k, "scene") || !opts::num(v, 4, n)) return false;
  hzColorsPick(n);
#elif CYD_SCOPE
  if (!strcmp(k, "phos") && opts::num(v, 4, n)) gScPh = n;
  else if (!strcmp(k, "speed") && opts::num(v, 2, n)) gScMph = n;
  else if (!strcmp(k, "compass") && opts::num(v, 2, n)) gScCmp = n;
  else return false;
  prefs.putUChar("scph", gScPh); prefs.putBool("scmph", gScMph); prefs.putBool("sccmp", gScCmp);
#else
  if (k[0] != 'c' || k[1] < '0' || k[1] > '5' || k[2] || !opts::num(v, 8, n)) return false;
#if CYD_VALENTINE
  gV1Col[k[1] - '0'] = n; prefs.putBytes("v1col", gV1Col, 6);
#else
  gRlCol[k[1] - '0'] = n; prefs.putBytes("rlcol", gRlCol, 6);
#endif
#endif
  needRepaint = true; resetKeys();
  return true;
}
#endif
static bool command(const char* c) {
#if CYD_OPTS
  if (opts::handle(c, optList, optSet)) return true;
#endif
#if CYD_PANEL_COMPAT
  if (!strcmp(c, "paneldefault")) { panelColors.defaults(); panelColors.save(prefs); panelColors.apply(tftHW, rotFor(page)); needRepaint=true; resetKeys(); Serial.println("@OK"); return true; }
#endif
  int x = 0;
  if (sscanf(c, "set colsrc %d", &x) == 1 && (x == 0 || x == 1)) { gColSrc = x; savePrefs(); needRepaint = true; Serial.println("@OK"); cfgReply(); return true; }
  if (sscanf(c, "set frame %d", &x) == 1 && x >= 0 && x < 8) { gFrameCol = x; savePrefs(); needRepaint = true; Serial.println("@OK"); cfgReply(); return true; }
  if (sscanf(c, "set btns %d", &x) == 1 && (x == 0 || x == 1)) { gAlertBtns = x; savePrefs(); Serial.println("@OK"); cfgReply(); return true; }
  if (sscanf(c, "set ibmatch %d", &x) == 1 && (x == 0 || x == 1)) { gInfoMatch = x; savePrefs(); needRepaint = true; Serial.println("@OK"); cfgReply(); return true; }
  return false;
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
static void loop(const View& v) {
  autoDimTick();
  static uint32_t lastTouch = 0, lastPi = 0;
  if (millis() - lastPi >= 250) { lastPi = millis(); gPv = piView(); }   // the Pi box's alert and link (spotter_link.h)
  const bool detAlert = v.mode == M_ALERT || v.mode == M_CAM;
  const bool piAlert = gPv.on && !detAlert;                              // your detector always wins the screen
#if CROWPANEL_STRATA
  constexpr uint32_t touchInterval = 10;
#else
  constexpr uint32_t touchInterval = 20;
#endif
  if (millis() - lastTouch >= touchInterval) { lastTouch = millis(); pollTouch(v); }
  pollButton();
  if (brightSaveAt && millis() > brightSaveAt) brightSaveAt = 0;
#if MENU_CLOSE_ON_ALERT
  {                                                                                                 // never hide a warning
    static size_t lastN = 0; const size_t nowN = v1Look() ? snap().alerts.alerts.size() : 0;
    const bool newer = nowN > lastN; lastN = nowN;
    // Valentine look: the menu may stay open over a steady alert (the V1 alerts for minutes in traffic); it closes when a new one arrives
    if (page != PG_MAIN && (v.mode == M_ALERT || v.mode == M_CAM) && (!v1Look() || v.mode == M_CAM || newer)) page = PG_MAIN;
    static char lastPiId[18] = "";                                                                   // a new Pi box alert closes the menu too
    if (piAlert && strcmp(lastPiId, gPv.id)) { strlcpy(lastPiId, gPv.id, sizeof lastPiId); page = PG_MAIN; }
    if (!gPv.on) lastPiId[0] = 0;
  }
#endif
  menuOpen = page != PG_MAIN;
  if (page != PG_FINDDET) pOpenMs = 0;
  // switching page or orientation: new rotation, repaint everything
  const int wantRot = rotFor(page);
  bool newScreen = false;                                  // a whole new screen: composed off-screen in strips (see composeStrips)
  if (page != drawn || wantRot != drawnRot || needRepaint || needFull) {
    Serial.printf("[ui] full repaint: page %d (drawn %d) rot %d (drawn %d) needRepaint %d needFull %d\n", (int)page, (int)drawn, wantRot, drawnRot, (int)needRepaint, (int)needFull);
    panelRotation(wantRot); drawnRot = wantRot;
    newScreen = true;
    drawn = page; needRepaint = false; needFull = false;
  }
  static uint8_t lastMode = 255;
  const Snap s = snap();
#if CYD_STRATA
  static bool lastStSimple=false;const bool stNow=stSimple(v,s);if(stNow!=lastStSimple){lastStSimple=stNow;newScreen=true;}
#endif
  static bool lastLook = false;
  if (page == PG_MAIN) {
    if (lastMode != (uint8_t)v.mode && ((lastMode == M_ALERT || lastMode == M_CAM) != (v.mode == M_ALERT || v.mode == M_CAM) || v.mode == M_CAM || lastMode == M_CAM)) newScreen = true;   // idle <-> alert <-> camera: a different screen
    lastMode = (uint8_t)v.mode;
    const bool look = v1Look() && v.mode != M_CAM;
    if (look != lastLook) { lastLook = look; newScreen = true; }                                     // theme changed: repaint
    static bool lastPiScr = false;
    if (piAlert != lastPiScr) { lastPiScr = piAlert; newScreen = true; }                            // Pi box alert screen on / off
  } else lastMode = 255;
#if CYD_STRATA && !CROWPANEL_STRATA
  // Only throttle steady home telemetry, never touch, menus, alerts or transitions.
  static strata::IdleRefresh idleRefresh;
  const bool steadyIdle = page == PG_MAIN && !detAlert && !piAlert;
  static int lastPanel = -1;
  const bool panelChanged = lastPanel != gStrataPanel;
  lastPanel = gStrataPanel;
  if (!idleRefresh.allow(millis(), steadyIdle, newScreen || panelChanged || !ck[3][0])) return;
#endif
  auto draw = [&]() {
#if CROWPANEL_STRATA
    nativeStrataDrawn=(page==PG_MAIN&&!piAlert&&(stSimple(v,s)||!detAlert))||page==PG_MENU||page==PG_INFO||page==PG_STVEH||page==PG_STCLOCK||page==PG_BRAND||page==PG_COLORS||page==PG_LAYOUT;
#endif
    if (page == PG_MAIN) {
      const bool look = v1Look() && v.mode != M_CAM;
#if CYD_VALENTINE
      if (look) v1Screen(v, s); else
#else
      if (piAlert) piScreen(v, s); else
#endif
#if CYD_CLASSIC
      if (v.mode == M_ALERT || v.mode == M_CAM) classicAlert(v, s);
      else { if (!nHits) { hitAdd(320 - 46, 1, 42, 28, A_MENU); } classicIdle(v, s); }
#elif CYD_REDLINE
      if (v.mode == M_ALERT || v.mode == M_CAM) redlineAlert(v, s);
      else redlineIdle(v, s);
#elif CYD_STRATA
      if (stSimple(v,s)) strataWarning(v,s);
      else if (v.mode == M_ALERT || v.mode == M_CAM) alertScreen(v,s);
      else strataIdle(v,s);
#elif CYD_NEXUS
      if (v.mode == M_ALERT || v.mode == M_CAM) alertScreen(v, s);
      else nexusIdle(v,s);                                             // a logo or car brand goes inside the Nexus gauge
#elif CYD_HORIZON
      if (v.mode == M_ALERT || v.mode == M_CAM) horizonAlert(v, s);
      else horizonIdle(v, s);
#elif CYD_SCOPE
      if (v.mode == M_ALERT || v.mode == M_CAM) scopeAlert(v, s);
      else scopeIdle(v, s);
#else
      if (v.mode == M_ALERT || v.mode == M_CAM) alertScreen(v, s);
      else { if (!nHits) { hitAdd(320 - 46, 1, 42, 28, A_MENU); } idleScreen(v, s); }
#endif
      (void)look;
    } else {
      switch (page) {
        case PG_MENU: menuScreen(v, s.det); break;
#if CYD_PANEL_COMPAT
        case PG_PANEL: panelScreen(s.det); break;
#endif
        case PG_LAYOUT: layoutScreen(s.det); break;
        case PG_INFO: infoScreen(s.det); break;
#if CYD_STRATA
        case PG_STVEH: strataVehicleScreen(s.det);break;
        case PG_STCLOCK: strataClockScreen(s.det);break;
#endif
        case PG_BRAND: brandScreen(s.det); break;
        case PG_COLORS: colorsScreen(s.det); break;
        case PG_DIAG: diagScreen(v, s.det); break;
        case PG_FORGET: forgetScreen(s.det); break;
        case PG_FINDDET: findDetScreen(v, s.det); break;
        case PG_UPDATE: updateScreen(s.det); break;
        case PG_WIFI: wifiScreen(s.det); break;
        case PG_KEYS: keysScreen(s.det); break;
        default: break;
      }
    }
  };
  if (newScreen) {
    if (!composeStrips(draw)) { tft.fillScreen(C_BG); resetKeys(); hitClear(); draw(); }       // no memory for a strip: the old way (clear, then draw)
  } else draw();
}

}  // namespace ui
