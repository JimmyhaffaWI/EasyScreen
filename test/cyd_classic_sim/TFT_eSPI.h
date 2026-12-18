// TFT_eSPI.h - a host stand-in for the TFT_eSPI calls src/boards/cyd/cyd_ui.h makes, drawing into a 320x240 RGB565
// frame buffer (see sim.cpp). Text uses the library's own font data (Font 2, the GLCD font and the FreeSans bold GFX
// faces, read from the TFT_eSPI package in .pio/libdeps) with the same width, height and datum rules as the real
// drawString(), so the pictures match the panel's glyphs. Host tool only, not used by any firmware build.
#pragma once
#include "Arduino.h"
#include <pgmspace.h>
typedef struct { uint16_t bitmapOffset; uint8_t width, height, xAdvance; int8_t xOffset, yOffset; } GFXglyph;
typedef struct { uint8_t* bitmap; GFXglyph* glyph; uint16_t first, last; uint8_t yAdvance; } GFXfont;

#include "Fonts/GFXFF/FreeSansBold9pt7b.h"
#include "Fonts/GFXFF/FreeSansBold12pt7b.h"
#include "Fonts/GFXFF/FreeSansBold18pt7b.h"
#include "Fonts/GFXFF/FreeSansBold24pt7b.h"
#include "Fonts/GFXFF/FreeSans9pt7b.h"
#include "Fonts/GFXFF/FreeSans12pt7b.h"
#include "Fonts/GFXFF/FreeSans18pt7b.h"
#include "Fonts/GFXFF/FreeSans24pt7b.h"

#define TFT_BLACK 0x0000
#define TFT_WHITE 0xFFFF
#define TFT_MAGENTA 0xF81F
#define TL_DATUM 0
#define TC_DATUM 1
#define TR_DATUM 2
#define ML_DATUM 3
#define CL_DATUM 3
#define MC_DATUM 4
#define CC_DATUM 4
#define MR_DATUM 5
#define CR_DATUM 5
#define BL_DATUM 6
#define BC_DATUM 7
#define BR_DATUM 8
#define L_BASELINE 9
#define C_BASELINE 10
#define R_BASELINE 11

extern uint16_t simFb[320 * 240];
// What each visible pixel is, for the gap check (see layers in sim.cpp / gapcheck.py): 0 background, 1 text, 2 solid shape
// (arrows, bars, scan segments, lines, needle), 3 outline (frames, circles), 4 fill under a label (button bodies).
extern uint8_t simCls[320 * 240];
extern uint16_t simTid[320 * 240];      // which drawString() call wrote a text pixel
extern int simOverlaps;                 // text drawn over a shape / a shape drawn over text / two texts on top of each other

class TFT_eSPI {
 public:
  void init() {}
  void writecommand(uint8_t) {}
  void writedata(uint8_t) {}
  void setRotation(uint8_t r) { rot = r; }
  void setSwapBytes(bool s) { swap = s; }
  void setTextSize(uint8_t s) { size = s ? s : 1; }
  void setTextColor(uint16_t c) { fg = c; }
  void setTextDatum(uint8_t d) { datum = d; }
  void setFreeFont(const GFXfont* f);
  void setTextFont(uint8_t f) { fnt = f ? f : 1; gfx = nullptr; }
  int16_t textWidth(const char* s);
  int16_t fontHeight();
  int16_t drawString(const char* s, int32_t x, int32_t y);
  void fillScreen(uint16_t c) { fillRect(0, 0, 320, 240, c); }
  void drawPixel(int32_t x, int32_t y, uint16_t c);
  void fillRect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c);
  void drawFastHLine(int32_t x, int32_t y, int32_t w, uint16_t c) { fillRect(x, y, w, 1, c); }
  void drawFastVLine(int32_t x, int32_t y, int32_t h, uint16_t c) { fillRect(x, y, 1, h, c); }
  void drawRect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) {
    if (w <= 0 || h <= 0) return;
    uint8_t old = cls; cls = 3;
    drawFastHLine(x, y, w, c);
    if (h > 1) drawFastHLine(x, y + h - 1, w, c);
    if (h > 2) {
      drawFastVLine(x, y + 1, h - 2, c);
      if (w > 1) drawFastVLine(x + w - 1, y + 1, h - 2, c);
    }
    cls = old;
  }
  void drawLine(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c);
  void fillTriangle(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint16_t c);
  void fillCircle(int32_t x, int32_t y, int32_t r, uint16_t c);
  void drawCircle(int32_t x, int32_t y, int32_t r, uint16_t c);
  void drawRoundRect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint16_t c);
  void fillRoundRect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint16_t c);
  void pushImage(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t* data);
 public:
  void drawCircleHelper(int32_t x0, int32_t y0, int32_t r, uint8_t corner, uint16_t c);
  void fillCircleHelper(int32_t x0, int32_t y0, int32_t r, uint8_t corners, int32_t delta, uint16_t c);
  int drawChar(uint16_t ch, int32_t x, int32_t y);
  uint8_t cls = 2, depth = 0; uint16_t tid = 0;
  uint8_t rot = 1, size = 1, datum = 0, fnt = 1; uint16_t fg = 0xFFFF; bool swap = false;
  const GFXfont* gfx = nullptr; int glyphAb = 0, glyphBb = 0;
};
