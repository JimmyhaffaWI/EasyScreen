// t4s3_gfx.h - a small drawing layer for the T4-S3 looks that came from the CYD (Scope, Redline, Valentine One). Those looks
// are drawn shape by shape (circles, triangles, bars, text) rather than built from LVGL widgets, so they draw into ONE
// full-screen LVGL canvas in PSRAM. Every call writes the pixels straight into the canvas buffer and grows a dirty
// rectangle; gxFlush() (once per frame) tells LVGL to send only that rectangle to the panel. A frame that changes nothing
// sends nothing, and an animation (the Scope sweep) only sends the few lines it moved.
// Text uses the LVGL fonts (antialiased, blended onto what is under it). Touch areas are transparent LVGL objects over the
// canvas, so they get the same tap handling (slop, swipes, screen-change guard) as every other button of the T4-S3 UI.
// Included by t4s3_ui.h inside namespace ui when one of THEME_SCOPE / THEME_REDLINE / THEME_VALENTINE is set.
#pragma once
// (no namespace here: the including file is already inside namespace ui)

static lv_obj_t* gxCv = nullptr;          // the canvas of the screen on show
static lv_obj_t* gxScr = nullptr;
static lv_color_t* gxBuf = nullptr;       // 600 x 450 x 2 bytes, PSRAM, allocated once
static int gxW = 0, gxH = 0;
static int gxX0, gxY0, gxX1, gxY1;        // dirty rectangle (inclusive), empty when gxX0 > gxX1
static char gxKey[32][96];                // change keys: a part repaints only when its key changes

static bool gxChg(int i, const char* k) {
  if (!strncmp(gxKey[i], k, sizeof gxKey[i] - 1)) return false;
  strlcpy(gxKey[i], k, sizeof gxKey[i]);
  return true;
}
static void gxResetKeys() { for (auto& k : gxKey) k[0] = 0; }
static void gxMark(int x0, int y0, int x1, int y1) {
  if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 >= gxW) x1 = gxW - 1; if (y1 >= gxH) y1 = gxH - 1;
  if (x0 > x1 || y0 > y1) return;
  if (gxX0 > gxX1) { gxX0 = x0; gxY0 = y0; gxX1 = x1; gxY1 = y1; return; }
  if (x0 < gxX0) gxX0 = x0; if (y0 < gxY0) gxY0 = y0; if (x1 > gxX1) gxX1 = x1; if (y1 > gxY1) gxY1 = y1;
}
static void gxFlush() {
  if (!gxCv || gxX0 > gxX1) return;
  lv_area_t a = {(lv_coord_t)gxX0, (lv_coord_t)gxY0, (lv_coord_t)gxX1, (lv_coord_t)gxY1};
  lv_obj_invalidate_area(gxCv, &a);
  gxX0 = 1; gxX1 = 0;
}
// A new screen: the canvas fills it, black, every part repaints.
static void gxBegin(lv_obj_t* scr) {
  gxScr = scr;
  gxW = t4::width(); gxH = t4::height();
  if (!gxBuf) gxBuf = (lv_color_t*)heap_caps_malloc(600 * 450 * sizeof(lv_color_t), MALLOC_CAP_SPIRAM);
  gxCv = nullptr;
  if (!gxBuf) return;
  gxCv = lv_canvas_create(scr);
  lv_canvas_set_buffer(gxCv, gxBuf, gxW, gxH, LV_IMG_CF_TRUE_COLOR);
  lv_obj_set_pos(gxCv, 0, 0);
  lv_obj_clear_flag(gxCv, LV_OBJ_FLAG_CLICKABLE);
  memset(gxBuf, 0, gxW * gxH * sizeof(lv_color_t));
  gxResetKeys();
  gxX0 = 1; gxX1 = 0;
  gxMark(0, 0, gxW - 1, gxH - 1);
}

// ------------------------------------------------------------------ shapes (colours are 0xRRGGBB)
static inline void gxSpan(int x0, int x1, int y, lv_color_t c) {           // one row, x0..x1 inclusive
  if (y < 0 || y >= gxH) return;
  if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
  if (x0 < 0) x0 = 0; if (x1 >= gxW) x1 = gxW - 1;
  if (x0 > x1) return;
  lv_color_t* p = gxBuf + y * gxW + x0;
  for (int x = x0; x <= x1; x++) *p++ = c;
}
static void gxFillRect(int x, int y, int w, int h, uint32_t rgb) {
  if (!gxBuf || w <= 0 || h <= 0) return;
  const lv_color_t c = lv_color_hex(rgb);
  for (int r = y; r < y + h; r++) gxSpan(x, x + w - 1, r, c);
  gxMark(x, y, x + w - 1, y + h - 1);
}
static void gxFillScreen(uint32_t rgb) { gxFillRect(0, 0, gxW, gxH, rgb); }
static void gxRect(int x, int y, int w, int h, int t, uint32_t rgb) {      // outline, t px thick, inside the box
  gxFillRect(x, y, w, t, rgb); gxFillRect(x, y + h - t, w, t, rgb);
  gxFillRect(x, y + t, t, h - 2 * t, rgb); gxFillRect(x + w - t, y + t, t, h - 2 * t, rgb);
}
// Filled circle, or a ring t px thick (t <= 0: filled).
static void gxCircle(int cx, int cy, int r, uint32_t rgb, int t = 0) {
  if (!gxBuf || r <= 0) return;
  const lv_color_t c = lv_color_hex(rgb);
  const int ri = (t > 0 && t < r) ? r - t : -1;
  const float ro2 = (r + 0.5f) * (r + 0.5f), ri2 = (ri + 0.5f) * (ri + 0.5f);
  for (int dy = -r; dy <= r; dy++) {
    const int xo = (int)sqrtf(ro2 - dy * dy);
    if (ri >= 0 && abs(dy) <= ri) {
      const int xi = (int)sqrtf(ri2 - dy * dy);
      gxSpan(cx - xo, cx - xi - 1, cy + dy, c); gxSpan(cx + xi + 1, cx + xo, cy + dy, c);
    } else gxSpan(cx - xo, cx + xo, cy + dy, c);
  }
  gxMark(cx - r, cy - r, cx + r, cy + r);
}
static void gxTriangle(int x0, int y0, int x1, int y1, int x2, int y2, uint32_t rgb) {
  if (!gxBuf) return;
  const lv_color_t c = lv_color_hex(rgb);
  if (y0 > y1) { std::swap(y0, y1); std::swap(x0, x1); }
  if (y1 > y2) { std::swap(y1, y2); std::swap(x1, x2); }
  if (y0 > y1) { std::swap(y0, y1); std::swap(x0, x1); }
  if (y0 == y2) { gxSpan(std::min({x0, x1, x2}), std::max({x0, x1, x2}), y0, c); gxMark(std::min({x0, x1, x2}), y0, std::max({x0, x1, x2}), y0); return; }
  for (int y = y0; y <= y2; y++) {
    const float xa = x0 + (float)(x2 - x0) * (y - y0) / (y2 - y0);
    float xb;
    if (y < y1) xb = (y1 == y0) ? x1 : x0 + (float)(x1 - x0) * (y - y0) / (y1 - y0);
    else xb = (y2 == y1) ? x1 : x1 + (float)(x2 - x1) * (y - y1) / (y2 - y1);
    gxSpan((int)lroundf(xa), (int)lroundf(xb), y, c);
  }
  gxMark(std::min({x0, x1, x2}), y0, std::max({x0, x1, x2}), y2);
}
static void gxQuad(int x0, int y0, int x1, int y1, int x2, int y2, int x3, int y3, uint32_t rgb) {   // convex, in order
  gxTriangle(x0, y0, x1, y1, x2, y2, rgb); gxTriangle(x0, y0, x2, y2, x3, y3, rgb);
}
// A line t px wide (a thin quad; t = 1 is a plain one-pixel line).
static void gxLine(int x0, int y0, int x1, int y1, uint32_t rgb, int t = 1) {
  if (!gxBuf) return;
  if (t <= 1) {
    const lv_color_t c = lv_color_hex(rgb);
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1, err = dx + dy, x = x0, y = y0;
    for (;;) {
      if (x >= 0 && y >= 0 && x < gxW && y < gxH) gxBuf[y * gxW + x] = c;
      if (x == x1 && y == y1) break;
      const int e2 = 2 * err;
      if (e2 >= dy) { err += dy; x += sx; }
      if (e2 <= dx) { err += dx; y += sy; }
    }
    gxMark(std::min(x0, x1), std::min(y0, y1), std::max(x0, x1), std::max(y0, y1));
    return;
  }
  const float len = sqrtf((float)(x1 - x0) * (x1 - x0) + (float)(y1 - y0) * (y1 - y0));
  if (len < 0.5f) { gxCircle(x0, y0, t / 2, rgb); return; }
  const float nx = -(y1 - y0) / len * t / 2.0f, ny = (x1 - x0) / len * t / 2.0f;
  gxQuad((int)lroundf(x0 + nx), (int)lroundf(y0 + ny), (int)lroundf(x1 + nx), (int)lroundf(y1 + ny),
         (int)lroundf(x1 - nx), (int)lroundf(y1 - ny), (int)lroundf(x0 - nx), (int)lroundf(y0 - ny), rgb);
}
// Rounded box, filled.
static void gxRound(int x, int y, int w, int h, int r, uint32_t rgb) {
  if (!gxBuf || w <= 0 || h <= 0) return;
  if (r * 2 > w) r = w / 2;
  if (r * 2 > h) r = h / 2;
  const lv_color_t c = lv_color_hex(rgb);
  const float ro2 = (r + 0.5f) * (r + 0.5f);
  for (int row = 0; row < h; row++) {
    const int dy = row < r ? r - row : row >= h - r ? row - (h - r - 1) : 0;
    const int xo = dy ? (int)sqrtf(ro2 - dy * dy) : r;
    gxSpan(x + r - xo, x + w - 1 - r + xo, y + row, c);
  }
  gxMark(x, y, x + w - 1, y + h - 1);
}
// Rounded frame t px thick around a fill (the inside is painted too).
static void gxRoundFrame(int x, int y, int w, int h, int r, int t, uint32_t frame, uint32_t fill) {
  gxRound(x, y, w, h, r, frame);
  gxRound(x + t, y + t, w - 2 * t, h - 2 * t, r > t ? r - t : 0, fill);
}

// ------------------------------------------------------------------ text
enum GxDatum : uint8_t { GX_TL, GX_TC, GX_TR, GX_ML, GX_MC, GX_MR };
static int gxTextW(const char* s, const lv_font_t* f) {
  int w = 0;
  for (const char* p = s; *p; p++) {
    lv_font_glyph_dsc_t g;
    if (lv_font_get_glyph_dsc(f, &g, (uint8_t)*p, (uint8_t)p[1])) w += g.adv_w;
  }
  return w;
}
// Text with its top-left at (x, y); glyphs are blended onto what is under them.
static void gxTextAt(const char* s, int x, int y, uint32_t rgb, const lv_font_t* f) {
  if (!gxBuf) return;
  const lv_color_t fg = lv_color_hex(rgb);
  const int base = y + f->line_height - f->base_line;
  int x0 = x;
  for (const char* p = s; *p; p++) {
    lv_font_glyph_dsc_t g;
    if (!lv_font_get_glyph_dsc(f, &g, (uint8_t)*p, (uint8_t)p[1])) continue;
    const lv_font_t* rf = g.resolved_font ? g.resolved_font : f;
    const uint8_t* bm = g.box_w && g.box_h ? lv_font_get_glyph_bitmap(rf, (uint8_t)*p) : nullptr;
    if (bm) {
      const int gx = x + g.ofs_x, gy = base - g.box_h - g.ofs_y, bpp = g.bpp ? g.bpp : 4, mx = (1 << bpp) - 1;
      uint32_t bit = 0;
      for (int r = 0; r < g.box_h; r++) {
        const int yy = gy + r;
        for (int c = 0; c < g.box_w; c++, bit += bpp) {
          const int xx = gx + c;
          if (yy < 0 || yy >= gxH || xx < 0 || xx >= gxW) continue;
          const uint8_t byte = bm[bit >> 3];
          const int v = (byte >> (8 - bpp - (bit & 7))) & mx;
          if (!v) continue;
          lv_color_t* d = gxBuf + yy * gxW + xx;
          *d = v == mx ? fg : lv_color_mix(fg, *d, (lv_opa_t)(v * 255 / mx));
        }
      }
    }
    x += g.adv_w;
  }
  gxMark(x0, y, x, y + f->line_height);
}
static void gxText(const char* s, int x, int y, GxDatum d, uint32_t rgb, const lv_font_t* f) {
  const int w = gxTextW(s, f), h = f->line_height;
  const int ax = (d == GX_TC || d == GX_MC) ? x - w / 2 : (d == GX_TR || d == GX_MR) ? x - w : x;
  const int ay = d >= GX_ML ? y - h / 2 : y;
  gxTextAt(s, ax, ay, rgb, f);
}
// Shortens s until it fits w px (no ellipsis: these are short labels).
static void gxCut(char* s, const lv_font_t* f, int w) { size_t n = strlen(s); while (n && gxTextW(s, f) > w) s[--n] = 0; }
// The first font of the list the text fits in (width, and height of the box), else the last one, cut.
static const lv_font_t* gxPick(char* s, int w, int h, const lv_font_t* const* fs, int n) {
  for (int i = 0; i < n; i++) if (gxTextW(s, fs[i]) <= w && (h <= 0 || fs[i]->line_height <= h + h / 4)) return fs[i];
  gxCut(s, fs[n - 1], w);
  return fs[n - 1];
}
// Clears the box to bg and draws s in it (left, centre or right, vertically centred) in the largest font that fits.
static void gxTextBox(int x, int y, int w, int h, const char* str, uint32_t rgb, const lv_font_t* const* fs, int n, GxDatum d, uint32_t bg) {
  gxFillRect(x, y, w, h, bg);
  if (!str || !str[0]) return;
  char s[64]; strlcpy(s, str, sizeof s);
  const lv_font_t* f = gxPick(s, w, h, fs, n);
  const int cy = y + h / 2;
  if (d == GX_MC || d == GX_TC) gxText(s, x + w / 2, cy, GX_MC, rgb, f);
  else if (d == GX_MR || d == GX_TR) gxText(s, x + w, cy, GX_MR, rgb, f);
  else gxText(s, x, cy, GX_ML, rgb, f);
}

// ------------------------------------------------------------------ touch areas
static lv_obj_t* gxHits[12]; static int gxNHit = 0;
static void gxHitClear() { for (int i = 0; i < gxNHit; i++) if (gxHits[i]) lv_obj_del(gxHits[i]); gxNHit = 0; }
// Later areas are on top of earlier ones: add the big "anywhere" area first.
static void gxHit(int x, int y, int w, int h, Action fn, intptr_t arg, const char* name) {
  if (!gxScr || gxNHit >= 12) return;
  lv_obj_t* o = lv_obj_create(gxScr);
  lv_obj_remove_style_all(o);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
  onTap(o, name, fn, arg);
  gxHits[gxNHit++] = o;
}
static void gxNewScreen(lv_obj_t* scr) { gxNHit = 0; gxBegin(scr); }   // the old screen's touch areas went with it

// ------------------------------------------------------------------ shared by the looks
// Mute state on screen: what the detector reports, or the tap just sent until the detector agrees (8 s at most).
static bool gxMutedNow(const r8::Alert& a) {
  bool m = muteObserve(a, false);
  if (gMutePend >= 0) { if ((gMutePend == 1) == m || millis() - gMutePendMs > 8000) gMutePend = -1; else m = gMutePend == 1; }
  return m;
}
// MUTE / LOCK OUT commands for the primary alert into A.muteCmd / A.lockCmd. Returns true when LOCK OUT / UNLOCK applies.
static bool gxCommands(const r8::DetSettings& d, const r8::Alert& a, bool isMuted) {
  strcpy(A.muteCmd, isMuted ? "BTreqMUTE:0" : "BTreqMUTE:1");
  const bool locked = a.muteVal == 3 || a.muteVal == 4;
  const bool lockable = r8::canLockOut(d, a.band) || locked;
  std::string code = lockable ? r8::lockoutCode(a.band, a.freqStr) : std::string();
  if (!code.empty()) snprintf(A.lockCmd, sizeof A.lockCmd, "BTreqMMEM:%d,%s", locked ? 0 : 1, code.c_str()); else A.lockCmd[0] = 0;
  return !code.empty();
}
static const char* const GX_GUNS[20] = {"Generic laser", "LTI 20/20", "Stalker", "RIEGL", "Laser Ally", "Kustom", "Atlanta",
    "Laveg", "SL700", "SCS-102", "TraffiPat", "Truspeed S", "Stealth", "TruCam", "XLR", "DragonEye",
    "DragonEye", "PoliScan", "Traffistar S350", "Vitronic PoliScan"};
// The eight colours the CYD looks offer for their parts (same names and order as the CYD's V1_PAL).
static const uint32_t GX_PAL[8] = {0xFF1E14, 0xFF8C00, 0xFFDC00, 0x2FD35A, 0x00D2E6, 0x1E78FF, 0xA35BFF, 0xFFFFFF};
static const char* const GX_PAL_NAMES[8] = {"Red", "Orange", "Yellow", "Green", "Cyan", "Blue", "Violet", "White"};

// ------------------------------------------------------------------ settings page of a look (Menu > Colors)
// A grid of tiles; tapping one steps its value (thTap), BACK returns to the menu.
static Tile thT[8]; static int thN = 0;
static void thBuildPage(lv_obj_t* scr, uint32_t acc, const char* title, const char* const* names, int n, Action tap) {
  pageTitle(scr, title, acc, t4::width() - 32);
  const bool por = t4::portrait();
  const int cols = por ? 2 : 3, rows = (n + 1 + cols - 1) / cols, y0 = 66;
  thN = n;
  for (int i = 0; i < n; i++) {
    const Cell c = cell(i % cols, i / cols, cols, rows, y0);
    thT[i] = tile(scr, c.x, c.y, c.w, c.h, names[i], acc);
    onTap(thT[i].btn, names[i], tap, i);
  }
  Tile* ts[8]; for (int i = 0; i < n; i++) ts[i] = &thT[i];
  uniformTitles(ts, n);
  backTile(scr, cell(n % cols, n / cols, cols, rows, y0, cols - n % cols), "BACK", acc, PG_MENU);
}
static void thValue(int i, const char* v, uint32_t col) { if (i < thN) { tileValue(thT[i], v); setColor(thT[i].value, col); } }
