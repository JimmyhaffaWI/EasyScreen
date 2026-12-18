#pragma once
// Shared Horizon scene artwork; included only by Horizon renderers.
static const uint32_t HZ_ENV[4][4] = {{0x122037, 0x405E83, 0x6E97CA, 0xD5E8FF}, {0x291B19, 0x765044, 0xCE9267, 0xFFE1BC},
                                      {0x102622, 0x315F54, 0x6EAC94, 0xD7F9E7}, {0x080B14, 0x232746, 0x535EAB, 0xDFE3FF}};
static const int16_t HZ_FAR[] = {0, 164, 75, 96, 121, 138, 194, 83, 270, 153, 349, 103, 427, 148, 480, 122};
static const int16_t HZ_MID[] = {0, 194, 89, 151, 154, 182, 247, 126, 341, 192, 420, 151, 480, 180};

// Native landscape and portrait geometry, independent of board orientation logic.
template<class Geo> static void hzStyleGeometry(Geo& g) {
  if (!g.por) {                                            // 600 x 450: the design x 1.25, y x 1.4
    g.title = {0, 0, 420, 64}; g.volt = {420, 8, 168, 44};
    g.speed = {150, 78, 300, 200};
    g.left = {19, 117, 118, 128}; g.right = {464, 117, 118, 128};
    g.pill = {145, 298, 310, 49}; g.bar = {15, 377, 570, 56};
    g.panel = {18, 67, 565, 288};
    g.phead = {36, 78, 528, 70}; g.pband = {36, 150, 320, 140}; g.pdisc = {354, 142, 124, 124}; g.discR = 62;
    g.pbars = {35, 309, 530, 22};
  } else {                                                 // 450 x 600: speed on top, the cards below it
    g.title = {0, 0, 300, 64}; g.volt = {300, 8, 138, 44};
    g.speed = {60, 72, 330, 228};
    g.left = {20, 312, 200, 112}; g.right = {230, 312, 200, 112};
    g.pill = {40, 440, 370, 50}; g.bar = {12, 516, 426, 70};
    g.panel = {14, 70, 422, 426};
    g.phead = {32, 82, 386, 70}; g.pband = {32, 158, 386, 150}; g.pdisc = {161, 304, 128, 128}; g.discR = 62;   // badge under the band
    g.pbars = {32, 446, 386, 26};
  }
}

// CYD design-space panel geometry (also used by compatible renderers).
#define HZ_STYLE_BAR {12, 268, 456, 40, 12, 0x080E18, 100}
#define HZ_STYLE_IDLE_PANELS {{15, 83, 94, 91, 15, 0x07101B, 65}, {371, 83, 94, 91, 15, 0x07101B, 65}, {116, 212, 248, 35, 17, 0x08111C, 80}, HZ_BAR}

namespace hzStyle {
static constexpr uint32_t menuTile=0x122037, menuText=0xF0F6FF;
static constexpr int cydMenuRadius=10, nativeMenuRadius=18;
}
