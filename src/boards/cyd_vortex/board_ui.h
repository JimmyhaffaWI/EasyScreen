// board_ui.h - the CYD Vortex-theme UI entry point for the core (see docs/BOARDS.md): panel and touch glue in cyd_lvgl.cpp,
// the LVGL screens in cyd_ui.h.
#pragma once
#include "touch.h"

// Landscape orientation (TFT_eSPI rotation 1 or 3, 180 degrees apart); HUD = mirrored for a windshield reflection.
#ifndef TFT_ROT
#define TFT_ROT 1
#endif
// TFT_eSPI's mirrored landscape orientations are 7 (mirror of 1) and 5 (mirror of 3). If mirror mode shows the picture
// upside down instead of left-right flipped, build with -DHUD_MIRROR_ROT=5 (when TFT_ROT is 1) or 7 (when TFT_ROT is 3).
#ifndef HUD_MIRROR_ROT
#define HUD_MIRROR_ROT ((TFT_ROT) == 1 ? 7 : 5)
#endif
#define FLIP_ROT ((TFT_ROT) == 1 ? 3 : 1)                    // upside-down version of the normal landscape
#define HUD_FLIP_ROT ((HUD_MIRROR_ROT) == 7 ? 5 : 7)        // mirrored AND upside down
static int layoutRotation() {
  switch (gLayout) {
    case LY_FLIP:    return FLIP_ROT;
    case LY_HUD:     return HUD_MIRROR_ROT;
    case LY_HUDFLIP: return HUD_FLIP_ROT;
    default:         return TFT_ROT;
  }
}
// The menu is never mirrored; in the Flip layouts it is drawn upside down too so it reads the right way up.
static int menuRotation() { return (gLayout == LY_FLIP || gLayout == LY_HUDFLIP) ? FLIP_ROT : TFT_ROT; }

#include "cyd_ui.h"
