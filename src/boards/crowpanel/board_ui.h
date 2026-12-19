// board_ui.h - the CrowPanel Advance 3.5" UI entry point for the core (see docs/BOARDS.md): TFT_eSPI ILI9488 panel over
// SPI, GT911 capacitive touch, and the shared CYD screens (cyd_ui.h, found via -Isrc/boards/cyd).
//
// v1 bring-up: the CYD screens are drawn at their native 320x240 in the top-left of the 480x320 panel. This proves the
// display driver, touch and BLE on the real board; a full 480x320 layout pass follows once it is confirmed on hardware.
#pragma once
#if defined(CROWPANEL_LVGL_EXPERIMENTAL) && CROWPANEL_LVGL_EXPERIMENTAL
#include "board_ui_lvgl.h"
#else
#include <TFT_eSPI.h>
#include "touch.h"

#define RGB(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))   // 8-bit RGB to RGB565
#define C_BG      0x0000
#define C_RED     RGB(255, 30, 20)
#define C_AMBER   RGB(255, 190, 0)
#define C_GREEN   RGB(60, 230, 90)
#define C_GRAY    RGB(130, 130, 130)
#define BL_PIN 38              // backlight (CrowPanel Advance 3.5")
#define BL_CH 0                // LEDC (PWM) channel for brightness

// Landscape orientation. TFT_eSPI rotation 1 (or 3, 180 apart) turns the ILI9488's native 320x480 into 480x320.
#ifndef TFT_ROT
#define TFT_ROT 1
#endif
#ifndef HUD_MIRROR_ROT
#define HUD_MIRROR_ROT ((TFT_ROT) == 1 ? 7 : 5)
#endif
#define FLIP_ROT ((TFT_ROT) == 1 ? 3 : 1)
#define HUD_FLIP_ROT ((HUD_MIRROR_ROT) == 7 ? 5 : 7)
static TFT_eSPI tftHW;                   // the CrowPanel's ILI9488 (pins and driver come from platformio.ini)
static TFT_eSPI* tftP = &tftHW;
#define tft (*tftP)

static int layoutRotation() {
  switch (gLayout) {
    case LY_FLIP:    return FLIP_ROT;
    case LY_HUD:     return HUD_MIRROR_ROT;
    case LY_HUDFLIP: return HUD_FLIP_ROT;
    default:         return TFT_ROT;
  }
}
static bool menuFlipped() { return gLayout == LY_FLIP || gLayout == LY_HUDFLIP; }
static int menuRotation() { return menuFlipped() ? FLIP_ROT : TFT_ROT; }

#include "cyd_ui.h"

#endif // experimental LVGL UI
