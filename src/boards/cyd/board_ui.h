// board_ui.h - the CYD UI entry point for the core (see docs/BOARDS.md): TFT_eSPI panel, resistive touch, the screens in cyd_ui.h.
#pragma once
#include <TFT_eSPI.h>
#include "touch.h"

#define RGB(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))   // 8-bit RGB to RGB565
#define C_BG      0x0000
#define C_RED     RGB(255, 30, 20)
#define C_AMBER   RGB(255, 190, 0)
#define C_GREEN   RGB(60, 230, 90)
#define C_GRAY    RGB(130, 130, 130)
#define BL_PIN 21              // backlight
#define BL_CH 0                // LEDC (PWM) channel for brightness

// Landscape orientation (TFT_eSPI rotation 1 or 3, 180 degrees apart); HUD = mirrored for a windshield reflection.
#ifndef TFT_ROT
#define TFT_ROT 1
#endif
// TFT_eSPI's mirrored landscape orientations are 7 (mirror of 1) and 5 (mirror of 3).
// If mirror mode shows the picture UPSIDE DOWN instead of left-right flipped, build with
// -DHUD_MIRROR_ROT=5 (when TFT_ROT is 1) or -DHUD_MIRROR_ROT=7 (when TFT_ROT is 3).
#ifndef HUD_MIRROR_ROT
#define HUD_MIRROR_ROT ((TFT_ROT) == 1 ? 7 : 5)
#endif
#define FLIP_ROT ((TFT_ROT) == 1 ? 3 : 1)                    // upside-down version of the normal landscape
#define HUD_FLIP_ROT ((HUD_MIRROR_ROT) == 7 ? 5 : 7)        // mirrored AND upside down
static TFT_eSPI tftHW;                   // the CYD's ILI9341 (pins and driver come from platformio.ini)
// All drawing goes through `tft`. It is the display itself, except while a whole new screen is composed off-screen in strips
// (composeStrips in cyd_ui.h): then it points at a strip-sized sprite and the screen is pushed whole, strip by strip.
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
// The menu is never mirrored; in the Flip layouts it is drawn upside down too so it reads the right way up.
static bool menuFlipped() { return gLayout == LY_FLIP || gLayout == LY_HUDFLIP; }
static int menuRotation() { return menuFlipped() ? FLIP_ROT : TFT_ROT; }

#include "cyd_ui.h"
