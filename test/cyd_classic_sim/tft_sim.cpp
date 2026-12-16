// tft_sim.cpp - the drawing half of the fake TFT_eSPI (see TFT_eSPI.h). Shapes follow TFT_eSPI / Adafruit GFX; text follows
// TFT_eSPI::drawString(), textWidth(), fontHeight() and drawChar() for Font 1 (GLCD 5x7), Font 2 and the GFX free fonts.
#include "TFT_eSPI.h"
#define TFTROOT TFT_ESPI_DIR
#define STR2(x) #x
#define STR(x) STR2(x)
#include STR(TFTROOT/Fonts/glcdfont.c)
#include STR(TFTROOT/Fonts/Font16.h)
#include STR(TFTROOT/Fonts/Font32rle.h)
#include STR(TFTROOT/Fonts/Font64rle.h)
// the three built-in bitmap/RLE fonts the screens use: Font 2 (16 px), Font 4 (26 px), Font 6 (48 px, digits only)
struct BFont { const unsigned char* wid; const unsigned char* const* chr; int hgt, base; };
static BFont bfont(int f) {
  if (f == 4) return {widtbl_f32, chrtbl_f32, chr_hgt_f32, baseline_f32};
  if (f == 6) return {widtbl_f64, chrtbl_f64, chr_hgt_f64, baseline_f64};
  return {widtbl_f16, chrtbl_f16, chr_hgt_f16, baseline_f16};
}

uint16_t simFb[320 * 240];
uint8_t simCls[320 * 240];
uint16_t simTid[320 * 240];
int simOverlaps = 0;
static uint16_t nextTid = 1;
// the class of what the public call draws (set by the outermost call only: fillRoundRect's inner fillRect stays a "fill")
struct ClsGuard { TFT_eSPI* t; uint8_t old; ClsGuard(TFT_eSPI* t_, uint8_t c) : t(t_), old(t_->cls) { if (!t->depth++) t->cls = c; } ~ClsGuard() { t->depth--; t->cls = old; } };
void TFT_eSPI::drawPixel(int32_t x, int32_t y, uint16_t c) {
  if (x < 0 || y < 0 || x >= 320 || y >= 240) return;
  const int i = y * 320 + x;
  simFb[i] = c;
  if (c == 0) { simCls[i] = 0; return; }                                 // black = clearing
  const uint8_t prev = simCls[i];
  if (cls == 1 && prev == 1 && simTid[i] != tid) simOverlaps++;
  else if ((cls == 1 && (prev == 2 || prev == 3)) || (prev == 1 && (cls == 2 || cls == 3))) simOverlaps++;
  simCls[i] = cls; if (cls == 1) simTid[i] = tid;
}
void TFT_eSPI::fillRect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) {
  ClsGuard g(this, 2);
  for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) drawPixel(i, j, c);
}
static inline int absi(int v) { return v < 0 ? -v : v; }
static inline void swapi(int32_t& a, int32_t& b) { int32_t t = a; a = b; b = t; }

void TFT_eSPI::drawLine(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c) { ClsGuard g(this, 3);
  bool steep = absi(y1 - y0) > absi(x1 - x0);
  if (steep) { swapi(x0, y0); swapi(x1, y1); }
  if (x0 > x1) { swapi(x0, x1); swapi(y0, y1); }
  int32_t dx = x1 - x0, dy = absi(y1 - y0), err = dx / 2, ystep = y0 < y1 ? 1 : -1;
  for (; x0 <= x1; x0++) { if (steep) drawPixel(y0, x0, c); else drawPixel(x0, y0, c); err -= dy; if (err < 0) { y0 += ystep; err += dx; } }
}
void TFT_eSPI::fillTriangle(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint16_t c) { ClsGuard g(this, 2);
  int32_t a, b, y, last;
  if (y0 > y1) { swapi(y0, y1); swapi(x0, x1); }
  if (y1 > y2) { swapi(y2, y1); swapi(x2, x1); }
  if (y0 > y1) { swapi(y0, y1); swapi(x0, x1); }
  if (y0 == y2) { a = b = x0; if (x1 < a) a = x1; else if (x1 > b) b = x1; if (x2 < a) a = x2; else if (x2 > b) b = x2; drawFastHLine(a, y0, b - a + 1, c); return; }
  int32_t dx01 = x1 - x0, dy01 = y1 - y0, dx02 = x2 - x0, dy02 = y2 - y0, dx12 = x2 - x1, dy12 = y2 - y1, sa = 0, sb = 0;
  last = (y1 == y2) ? y1 : y1 - 1;
  for (y = y0; y <= last; y++) {
    a = x0 + sa / dy01; b = x0 + sb / dy02; sa += dx01; sb += dx02;
    if (a > b) swapi(a, b);
    drawFastHLine(a, y, b - a + 1, c);
  }
  sa = dx12 * (y - y1); sb = dx02 * (y - y0);
  for (; y <= y2; y++) {
    a = x1 + sa / dy12; b = x0 + sb / dy02; sa += dx12; sb += dx02;
    if (a > b) swapi(a, b);
    drawFastHLine(a, y, b - a + 1, c);
  }
}
void TFT_eSPI::drawCircleHelper(int32_t x0, int32_t y0, int32_t rr, uint8_t cn, uint16_t color) {
  if (rr <= 0) return;
  int32_t f = 1 - rr, ddF_x = 1, ddF_y = -2 * rr, xe = 0, xs = 0, len = 0;
  do {
    while (f < 0) { ++xe; f += (ddF_x += 2); }
    f += (ddF_y += 2);
    if (xe - xs == 1) {
      if (cn & 0x1) { drawPixel(x0 - xe, y0 - rr, color); drawPixel(x0 - rr, y0 - xe, color); }
      if (cn & 0x2) { drawPixel(x0 + rr, y0 - xe, color); drawPixel(x0 + xs + 1, y0 - rr, color); }
      if (cn & 0x4) { drawPixel(x0 + xs + 1, y0 + rr, color); drawPixel(x0 + rr, y0 + xs + 1, color); }
      if (cn & 0x8) { drawPixel(x0 - rr, y0 + xs + 1, color); drawPixel(x0 - xe, y0 + rr, color); }
    } else {
      len = xe - xs++;
      if (cn & 0x1) { drawFastHLine(x0 - xe, y0 - rr, len, color); drawFastVLine(x0 - rr, y0 - xe, len, color); }
      if (cn & 0x2) { drawFastVLine(x0 + rr, y0 - xe, len, color); drawFastHLine(x0 + xs, y0 - rr, len, color); }
      if (cn & 0x4) { drawFastHLine(x0 + xs, y0 + rr, len, color); drawFastVLine(x0 + rr, y0 + xs, len, color); }
      if (cn & 0x8) { drawFastVLine(x0 - rr, y0 + xs, len, color); drawFastHLine(x0 - xe, y0 + rr, len, color); }
    }
    xs = xe;
  } while (xe < rr--);
}
void TFT_eSPI::fillCircleHelper(int32_t x0, int32_t y0, int32_t r, uint8_t cn, int32_t delta, uint16_t color) {
  int32_t f = 1 - r, ddF_x = 1, ddF_y = -r - r, y = 0;
  delta++;
  while (y < r) {
    if (f >= 0) {
      if (cn & 0x1) drawFastHLine(x0 - y, y0 + r, y + y + delta, color);
      if (cn & 0x2) drawFastHLine(x0 - y, y0 - r, y + y + delta, color);
      r--; ddF_y += 2; f += ddF_y;
    }
    y++; ddF_x += 2; f += ddF_x;
    if (cn & 0x1) drawFastHLine(x0 - r, y0 + y, r + r + delta, color);
    if (cn & 0x2) drawFastHLine(x0 - r, y0 - y, r + r + delta, color);
  }
}
void TFT_eSPI::fillCircle(int32_t x0, int32_t y0, int32_t r, uint16_t color) { ClsGuard g(this, 2);
  int32_t x = 0, dx = 1, dy = r + r, p = -(r >> 1);
  drawFastHLine(x0 - r, y0, dy + 1, color);
  while (x < r) {
    if (p >= 0) { drawFastHLine(x0 - x, y0 + r, dx, color); drawFastHLine(x0 - x, y0 - r, dx, color); dy -= 2; p -= dy; r--; }
    dx += 2; p += dx; x++;
    drawFastHLine(x0 - r, y0 + x, dy + 1, color); drawFastHLine(x0 - r, y0 - x, dy + 1, color);
  }
}
void TFT_eSPI::drawCircle(int32_t x0, int32_t y0, int32_t r, uint16_t color) { ClsGuard g(this, 3);
  if (r <= 0) return;
  int32_t f = 1 - r, ddF_y = -2 * r, ddF_x = 1, xs = -1, xe = 0, len = 0; bool first = true;
  do {
    while (f < 0) { ++xe; f += (ddF_x += 2); }
    f += (ddF_y += 2);
    if (xe - xs > 1) {
      if (first) {
        len = 2 * (xe - xs) - 1;
        drawFastHLine(x0 - xe, y0 + r, len, color); drawFastHLine(x0 - xe, y0 - r, len, color);
        drawFastVLine(x0 + r, y0 - xe, len, color); drawFastVLine(x0 - r, y0 - xe, len, color); first = false;
      } else {
        len = xe - xs++;
        drawFastHLine(x0 - xe, y0 + r, len, color); drawFastHLine(x0 - xe, y0 - r, len, color);
        drawFastHLine(x0 + xs, y0 - r, len, color); drawFastHLine(x0 + xs, y0 + r, len, color);
        drawFastVLine(x0 + r, y0 + xs, len, color); drawFastVLine(x0 + r, y0 - xe, len, color);
        drawFastVLine(x0 - r, y0 - xe, len, color); drawFastVLine(x0 - r, y0 + xs, len, color);
      }
    } else {
      ++xs;
      drawPixel(x0 - xe, y0 + r, color); drawPixel(x0 - xe, y0 - r, color); drawPixel(x0 + xs, y0 - r, color); drawPixel(x0 + xs, y0 + r, color);
      drawPixel(x0 + r, y0 + xs, color); drawPixel(x0 + r, y0 - xe, color); drawPixel(x0 - r, y0 - xe, color); drawPixel(x0 - r, y0 + xs, color);
    }
    xs = xe;
  } while (xe < --r);
}
void TFT_eSPI::drawRoundRect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint16_t c) { ClsGuard g(this, 3);
  drawFastHLine(x + r, y, w - r - r, c); drawFastHLine(x + r, y + h - 1, w - r - r, c);
  drawFastVLine(x, y + r, h - r - r, c); drawFastVLine(x + w - 1, y + r, h - r - r, c);
  drawCircleHelper(x + r, y + r, r, 1, c); drawCircleHelper(x + w - r - 1, y + r, r, 2, c);
  drawCircleHelper(x + w - r - 1, y + h - r - 1, r, 4, c); drawCircleHelper(x + r, y + h - r - 1, r, 8, c);
}
void TFT_eSPI::fillRoundRect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint16_t c) { ClsGuard g(this, 4);
  fillRect(x, y + r, w, h - r - r, c);
  fillCircleHelper(x + r, y + h - r - 1, r, 1, w - r - r - 1, c);
  fillCircleHelper(x + r, y + r, r, 2, w - r - r - 1, c);
}
void TFT_eSPI::pushImage(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t* d) {
  for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) { uint16_t v = d[j * w + i]; if (!swap) v = (uint16_t)((v >> 8) | (v << 8)); drawPixel(x + i, y + j, v); }
  // On the panel, setSwapBytes(true) is what makes a plain uint16_t RGB565 array show its own colours (the SPI bus sends the
  // high byte first), so here "swap" means "the values are already right"; without it the bytes arrive swapped.
}

// ---- text
void TFT_eSPI::setFreeFont(const GFXfont* f) {
  if (!f) { setTextFont(1); return; }
  fnt = 1; gfx = f; glyphAb = glyphBb = 0;
  int n = f->last - f->first;
  for (int c = 0; c < n; c++) {
    int ab = -f->glyph[c].yOffset; if (ab > glyphAb) glyphAb = ab;
    int bb = f->glyph[c].height - ab; if (bb > glyphBb) glyphBb = bb;
  }
}
int16_t TFT_eSPI::textWidth(const char* s) {
  int w = 0;
  if (fnt == 2 || fnt == 4 || fnt == 6) { BFont b = bfont(fnt); for (; *s; s++) { unsigned u = (unsigned char)*s; w += (u > 31 && u < 128) ? b.wid[u - 32] : b.wid[0]; } }
  else if (gfx) {
    for (; *s; s++) { unsigned u = (unsigned char)*s;
      if (u >= gfx->first && u <= gfx->last) { const GFXglyph& g = gfx->glyph[u - gfx->first]; if (s[1]) w += g.xAdvance; else w += g.xOffset + g.width; } }
  } else for (; *s; s++) w += 6;
  return w * size;
}
int16_t TFT_eSPI::fontHeight() { if (fnt == 1) return (gfx ? gfx->yAdvance : 8) * size; if (fnt == 2 || fnt == 4 || fnt == 6) return bfont(fnt).hgt * size; return 0; }

int TFT_eSPI::drawChar(uint16_t ch, int32_t x, int32_t y) {
  if (fnt == 4 || fnt == 6) {                         // RLE fonts, same decoding as TFT_eSPI::drawChar()
    if (ch < 32 || ch > 127) return 0;
    BFont b = bfont(fnt); int u = ch - 32, width = b.wid[u], total = width * b.hgt, pc = 0;
    const unsigned char* d = b.chr[u];
    while (pc < total) {
      int line = *d++; bool on = line & 0x80; line = (line & 0x7F) + 1;
      if (on) for (int k = 0; k < line; k++) { int q = pc + k; fillRect(x + (q % width) * size, y + (q / width) * size, size, size, fg); }
      pc += line;
    }
    return width * size;
  }
  if (fnt == 2) {
    if (ch < 32 || ch > 127) return 0;
    int u = ch - 32, width = widtbl_f16[u], w = (width + 6) / 8;
    const unsigned char* d = chrtbl_f16[u];
    for (int i = 0; i < chr_hgt_f16; i++) for (int k = 0; k < w; k++) { unsigned char line = d[w * i + k];
      for (int b = 0; b < 8; b++) if (line & (0x80 >> b)) fillRect(x + (k * 8 + b) * size, y + i * size, size, size, fg); }
    return width * size;
  }
  if (!gfx) {
    for (int i = 0; i < 5; i++) { uint8_t line = font[ch * 5 + i];
      for (int j = 0; j < 8; j++) if (line & (1 << j)) fillRect(x + i * size, y + j * size, size, size, fg); }
    return 6 * size;
  }
  if (ch < gfx->first || ch > gfx->last) return 0;
  const GFXglyph& g = gfx->glyph[ch - gfx->first];
  const uint8_t* bm = gfx->bitmap + g.bitmapOffset; uint8_t bits = 0, bit = 0; int bo = 0;
  for (int yy = 0; yy < g.height; yy++) for (int xx = 0; xx < g.width; xx++) {
    if (!(bit++ & 7)) bits = bm[bo++];
    if (bits & 0x80) fillRect(x + (g.xOffset + xx) * size, y + (g.yOffset + yy) * size, size, size, fg);
    bits <<= 1;
  }
  return g.xAdvance * size;
}
int16_t TFT_eSPI::drawString(const char* s, int32_t x, int32_t y) {
  ClsGuard g(this, 1); tid = nextTid++;
  int cw = textWidth(s), ch = 8 * size, baseline = 0; const bool freeFont = fnt == 1 && gfx;
  if (freeFont) { ch = glyphAb * size; y += ch; baseline = ch; if (datum == BL_DATUM || datum == BC_DATUM || datum == BR_DATUM) ch += glyphBb * size; }
  if (fnt != 1) { baseline = bfont(fnt).base * size; ch = fontHeight(); }
  switch (datum) {
    case TC_DATUM: x -= cw / 2; break;
    case TR_DATUM: x -= cw; break;
    case ML_DATUM: y -= ch / 2; break;
    case MC_DATUM: x -= cw / 2; y -= ch / 2; break;
    case MR_DATUM: x -= cw; y -= ch / 2; break;
    case BL_DATUM: y -= ch; break;
    case BC_DATUM: x -= cw / 2; y -= ch; break;
    case BR_DATUM: x -= cw; y -= ch; break;
    case L_BASELINE: y -= baseline; break;
    case C_BASELINE: x -= cw / 2; y -= baseline; break;
    case R_BASELINE: x -= cw; y -= baseline; break;
  }
  int sum = 0;
  for (; *s; s++) sum += drawChar((unsigned char)*s, x + sum, y);
  return sum;
}
