#pragma once
// Redline visual geometry only; included by Redline renderers.
namespace redlineStyle {
static const int RL_MBX = 276, RL_MBY = 1, RL_MBW = 42, RL_MBH = 27;   // menu button
static const int RL_PX = 20, RL_PY = 58, RL_PW = 280, RL_PH = 98;   // the area the panel clears (no frame drawn)
static const int RL_BY = 66, RL_BH = 80;                  // box tops / heights: the two boxes are 80 x 80 squares
static const int RL_SX = 22, RL_SW = 80;                  // speed box
static const int RL_NX = 106, RL_NW = 80;                 // frequency box
static const int RL_BCX = 210, RL_BCY = 106, RL_BR = 20;  // band badge
static const int RL_GX = 234, RL_GW = 6, RL_GG = 2;       // signal meter: 8 bars, 6 px wide, 2 px apart, rising left to right
template<class Geo> static void nativeGeometry(Geo& g) {
  if (!g.por) {
    const int P[4][6] = {{300, 4, 255, 49, 345, 49}, {300, 443, 255, 379, 345, 379}, {0, 189, 34, 144, 34, 234}, {599, 189, 565, 144, 565, 234}};
    memcpy(g.pts, P, sizeof P);
    g.menu = {518, 2, 79, 51};
    g.dotX = 17; g.dotY = 26; g.dotR = 9; g.modelX = 36; g.modelW = 210; g.phoneR = 506;
    g.panel = {38, 108, 524, 184};
    g.sbox = {41, 124, 150, 150}; g.nbox = {199, 124, 150, 150};
    g.bcx = 394; g.bcy = 199; g.br = 38; g.bth = 5;
    g.gx = 439; g.gy = 274; g.gh = 150; g.gw = 11; g.gg = 4;
    g.line = {49, 304, 502, 45};
    g.bMute = {4, 375, 240, 71}; g.bLock = {356, 375, 240, 71}; g.tap = {0, 0, 600, 371};
    g.radius = 12;
  } else {
    const int P[4][6] = {{225, 4, 185, 48, 265, 48}, {225, 596, 190, 540, 260, 540}, {0, 156, 28, 112, 28, 200}, {449, 156, 421, 112, 421, 200}};
    memcpy(g.pts, P, sizeof P);
    g.menu = {368, 2, 79, 51};
    g.dotX = 17; g.dotY = 26; g.dotR = 9; g.modelX = 36; g.modelW = 140; g.phoneR = 356;
    g.panel = {30, 62, 390, 340};
    g.sbox = {36, 66, 182, 182}; g.nbox = {232, 66, 182, 182};
    g.bcx = 127; g.bcy = 330; g.br = 64; g.bth = 7;
    g.gx = 234; g.gy = 396; g.gh = 128; g.gw = 18; g.gg = 5;
    g.line = {20, 416, 410, 48};
    g.bMute = {8, 486, 172, 104}; g.bLock = {270, 486, 172, 104}; g.tap = {0, 0, 450, 480};
    g.radius = 14;
  }
}
}

namespace redlineStyle {
static constexpr int cydArrows[4][6] = {
  {160, 2, 136, 26, 184, 26},
  {160, 236, 136, 202, 184, 202},
  {0, 101, 18, 77, 18, 125},
  {319, 101, 301, 77, 301, 125}
};
static constexpr unsigned statusBright=0xEB1C1C, statusDim=0x781818;
}

namespace redlineStyle {
static constexpr int cydMenuRadius=6, nativeMenuRadius=10;
static constexpr unsigned menuTile=0x210808;
}
