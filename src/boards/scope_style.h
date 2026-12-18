#pragma once
// Shared Scope phosphor artwork; included only by Scope renderers.
struct ScPal { uint32_t hi, mid, ring, grid, face, bg, t2, t3, off; };
static const ScPal SC_PAL[4] = {
  {0x39FF6A, 0x2FA858, 0x1F7A3E, 0x0F3D1F, 0x03120A, 0x020A05, 0x1C8F43, 0x0F4D24, 0x0B2614},   // green
  {0x3DE8FF, 0x2AA6B8, 0x1C6E7A, 0x0E363D, 0x030F12, 0x02080A, 0x1E8C9C, 0x0E4750, 0x0A2328},   // cyan
  {0xE8F0F2, 0xA3AEB2, 0x5E686C, 0x2A3033, 0x0B0D0E, 0x060708, 0x8A9498, 0x41484B, 0x1C2022},   // white
  {0x1FA84A, 0x17803A, 0x10532A, 0x0A2A16, 0x020904, 0x010502, 0x146E33, 0x0B3A1C, 0x071A0D},   // night: dim green
};

namespace scopeStyle {
static constexpr int cydCenterX=120, cydCenterY=120, cydRadius=108;
template<class Geo> static void nativeGeometry(Geo& g) {
  if (!g.por) {
    g.cx = 225; g.cy = 225; g.r = 202;
    g.frontY = 11; g.rearY = 439;
    g.speed = {6, 4, 86, 50}; g.unit = {8, 54, 76, 26};
    g.corner = {352, 4, 94, 28}; g.menu = {8, 403, 40, 40}; g.menuHit = {0, 360, 92, 90};
    g.px = 461; g.pw = 135;
    g.cmp = {461, 4, 90, 56}; g.hdg = {551, 18, 45, 28};
    g.head = {461, 70, 135, 28}; g.band = {461, 100, 135, 66}; g.freq = {461, 168, 135, 32};
    g.barX = 469; g.barY = 360;
    g.extra = {461, 376, 135, 28}; g.btn = {461, 406, 135, 40}; g.word = {461, 412, 92, 32}; g.phone = {553, 412, 43, 32};
  } else {
    g.cx = 225; g.cy = 214; g.r = 190;
    g.frontY = 11; g.rearY = 416;
    g.speed = {6, 4, 84, 50}; g.unit = {8, 54, 76, 26};
    g.cmp = {360, 4, 84, 50}; g.hdg = {370, 54, 74, 26};
    g.corner = {346, 386, 98, 28}; g.menu = {10, 376, 40, 40}; g.menuHit = {0, 340, 96, 92};
    g.head = {16, 434, 210, 28}; g.extra = {226, 434, 208, 28};
    g.band = {16, 464, 150, 66}; g.freq = {176, 464, 258, 66};
    g.barX = 16; g.barY = 560;
    g.word = {16, 566, 240, 32}; g.phone = {370, 566, 64, 32}; g.btn = {270, 560, 164, 38};
  }
}
}

namespace scopeStyle {
static constexpr int menuRadius=2;
static constexpr uint32_t menuTile=0x03120A;
}
