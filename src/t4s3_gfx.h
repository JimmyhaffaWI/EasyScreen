// t4s3_gfx.h - display + touch layer for the LilyGO T4-S3 (2.41" AMOLED, 600x450 landscape, CST226SE touch).
//
// The rest of the firmware draws a 320x240 picture with TFT_eSPI calls. Here that picture is drawn into an
// off-screen TFT_eSPI sprite and, whenever it changes, scaled up to the panel (600/320 = 450/240 = 1.875,
// exactly the same on both axes) with bilinear smoothing. HUD / flip layouts are applied during that copy.
#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <LilyGo_AMOLED.h>
#include <TFT_eSPI.h>
#include <esp_heap_caps.h>
#include "scale565.h"

inline LilyGo_Class& t4Panel() { static LilyGo_Class p; return p; }
inline TFT_eSPI& t4Base() { static TFT_eSPI t; return t; }

class T4Gfx : public TFT_eSprite {
 public:
  T4Gfx() : TFT_eSprite(&t4Base()) {}

  void init() {
    LilyGo_Class& p = t4Panel();
    if (!p.begin()) {
      for (;;) { Serial.println("[t4s3] AMOLED panel did not start"); delay(1000); }
    }
    p.setRotation(1);                        // landscape 600x450
    W = p.width(); H = p.height();
    setColorDepth(16);
    createSprite(320, 240);
    out = (uint16_t*)heap_caps_malloc((size_t)W * H * 2, MALLOC_CAP_SPIRAM);
    if (!out) out = (uint16_t*)malloc((size_t)W * H * 2);
    scaler.init(W, H);
    ready = (out && scaler.mapX && scaler.rowA && scaler.rowB && scaler.wgtX && getPointer());
    if (!ready) Serial.println("[t4s3] out of memory for the frame buffers");
  }

  // The firmware's TFT_eSPI rotation numbers: 1 normal, 3 upside-down, 7 / 5 = HUD (mirrored) versions.
  void setRotation(uint8_t r) {
    switch (r & 7) {
      case 3: fx = true;  fy = true;  break;
      case 7: fx = true;  fy = false; break;
      case 5: fx = false; fy = true;  break;
      default: fx = false; fy = false; break;
    }
    lastHash = 0;                                            // force a redraw
  }

  void setBacklight(uint8_t level) { t4Panel().setBrightness(level); }

  // Copy the sprite to the panel if it changed since the last call.
  void flush() {
    if (!ready) return;
    const uint32_t* s32 = (const uint32_t*)getPointer();
    uint32_t h = 2166136261u;
    for (int i = 0; i < 320 * 240 / 2; i++) h = (h ^ s32[i]) * 16777619u;
    h ^= (fx ? 1u : 0u) | (fy ? 2u : 0u) | 0x80000000u;
    if (h == lastHash) return;
    lastHash = h;
    scaler.run((const uint16_t*)getPointer(), out, fx, fy);
    t4Panel().pushColors(0, 0, W, H, out);
  }

  int panelW() const { return W; }
  int panelH() const { return H; }

 private:
  Scaler scaler; uint16_t* out = nullptr;
  int W = 600, H = 450; bool ready = false, fx = false, fy = false; uint32_t lastHash = 0;
};

// Touch: same interface as the CYD's touch.h, but returns the position on the normal-orientation 320x240 picture.
namespace xt {
inline void begin() {}
inline void loadCal(Preferences&) {}
inline bool read(int& sx, int& sy, int* rawx = nullptr, int* rawy = nullptr) {
  int16_t px[1], py[1];
  LilyGo_Class& p = t4Panel();
  if (p.getPoint(px, py, 1) == 0) return false;
  if (rawx) *rawx = px[0];
  if (rawy) *rawy = py[0];
  sx = (int)((int32_t)px[0] * 320 / p.width());
  sy = (int)((int32_t)py[0] * 240 / p.height());
  if (sx < 0) sx = 0; if (sx > 319) sx = 319;
  if (sy < 0) sy = 0; if (sy > 239) sy = 239;
  return true;
}
}  // namespace xt
