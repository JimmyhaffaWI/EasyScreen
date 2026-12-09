// scale565.h - bilinear upscale of a 320x240 RGB565 picture (stored big-endian, as TFT_eSPI sprites do)
// to the T4-S3 panel size, with optional left-right / top-bottom flips. Pure C++, no hardware: unit tested on the PC.
#pragma once
#include <stdint.h>
#include <stdlib.h>

struct Scaler {
  int W = 0, H = 0, SW = 320, SH = 240;
  uint16_t* mapX = nullptr; uint8_t* wgtX = nullptr; uint32_t *rowA = nullptr, *rowB = nullptr;

  bool init(int w, int h, int sw = 320, int sh = 240) {
    W = w; H = h; SW = sw; SH = sh;
    rowA = (uint32_t*)malloc(sizeof(uint32_t) * W); rowB = (uint32_t*)malloc(sizeof(uint32_t) * W);
    mapX = (uint16_t*)malloc(sizeof(uint16_t) * W * 2); wgtX = (uint8_t*)malloc(W);
    if (!rowA || !rowB || !mapX || !wgtX) return false;
    for (int x = 0; x < W; x++) {
      float f = (x + 0.5f) * SW / W - 0.5f; if (f < 0) f = 0;
      int i0 = (int)f; if (i0 > SW - 2) i0 = SW - 2;
      mapX[x * 2] = (uint16_t)i0; mapX[x * 2 + 1] = (uint16_t)(i0 + 1);
      float fr = f - i0; if (fr > 1) fr = 1;
      wgtX[x] = (uint8_t)(fr * 32.0f + 0.5f);
    }
    return true;
  }

  // src: SWxSH big-endian RGB565 (as in sprite memory). out: WxH big-endian RGB565 (panel order).
  void run(const uint16_t* src, uint16_t* out, bool fx, bool fy) {
    int a = -1, b = -1; uint32_t *ra = rowA, *rb = rowB;
    for (int y = 0; y < H; y++) {
      float f = (y + 0.5f) * SH / H - 0.5f; if (f < 0) f = 0;
      int s0 = (int)f; if (s0 > SH - 2) s0 = SH - 2;
      int s1 = s0 + 1;
      float fr = f - s0; if (fr > 1) fr = 1;
      uint32_t wy = (uint32_t)(fr * 32.0f + 0.5f);
      if (s0 != a) { if (s0 == b) { uint32_t* t = ra; ra = rb; rb = t; int ti = a; a = b; b = ti; } else { hrow(src, s0, ra); a = s0; } }
      if (s1 != b) { hrow(src, s1, rb); b = s1; }
      uint16_t* o = out + (size_t)(fy ? (H - 1 - y) : y) * W;
      for (int x = 0; x < W; x++) {
        uint32_t m = ((ra[x] * (32 - wy) + rb[x] * wy) >> 5) & 0x07E0F81F;
        uint16_t v = (uint16_t)((m | (m >> 16)) & 0xFFFF);
        o[fx ? (W - 1 - x) : x] = (uint16_t)((v >> 8) | (v << 8));
      }
    }
  }

 private:
  void hrow(const uint16_t* src, int row, uint32_t* dst) {
    const uint16_t* r = src + (size_t)row * SW;
    for (int x = 0; x < W; x++) {
      uint16_t p0 = r[mapX[x * 2]], p1 = r[mapX[x * 2 + 1]];
      p0 = (uint16_t)((p0 >> 8) | (p0 << 8)); p1 = (uint16_t)((p1 >> 8) | (p1 << 8));
      uint32_t c0 = (p0 | ((uint32_t)p0 << 16)) & 0x07E0F81F;
      uint32_t c1 = (p1 | ((uint32_t)p1 << 16)) & 0x07E0F81F;
      uint32_t w = wgtX[x];
      dst[x] = ((c0 * (32 - w) + c1 * w) >> 5) & 0x07E0F81F;
    }
  }
};
