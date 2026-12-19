// cyd_lvgl.h - CYD (ESP32-2432S028R, ILI9341 320x240, XPT2046 resistive touch) <-> LVGL 8.4 glue, for the CYD preview
// build (-DCYD_LV=1). The display goes through TFT_eSPI with partial draw buffers (no PSRAM on this board), the touch
// through the existing bit-banged XPT2046 reader in touch.h with its stored calibration (Menu > Calibrate touch).
#pragma once
#if defined(CYD_LV) && CYD_LV
#include <Arduino.h>
#include <lvgl.h>

namespace cy {

bool begin(int rotation, bool invert, bool rgb);                    // TFT_eSPI + backlight PWM + LVGL display and touch drivers
void setPanelColors(bool invert, bool rgb);
void setRotation(int rot);                   // TFT_eSPI rotation 1 / 3 (landscape, flipped) or 7 / 5 (mirrored for a HUD)
int rotation();
void setBrightness(uint8_t level);           // 0..255, PWM on the backlight pin
constexpr int W = 320, H = 240;              // logical size, always landscape

extern volatile bool touchLog;               // "!touchlog 1": print touch points
extern volatile bool touchSuspend;           // calibration reads the raw touch itself: LVGL sees no touch meanwhile

}  // namespace cy
#endif
