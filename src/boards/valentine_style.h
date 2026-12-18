#pragma once
// Valentine One visual geometry and seven-segment artwork.
namespace valentineStyle {
static const uint8_t PAT[11] = {0x7E, 0x30, 0x6D, 0x79, 0x33, 0x5B, 0x5F, 0x70, 0x7F, 0x7B, 0x67};
template<class Geo> static void nativeGeometry(Geo& g) {
  if (!g.por) { g.k = 1.875f; g.ox = 0; g.oy = 0; g.fqX = 38; g.fqY = 312; g.fqW = 524; g.fqH = 52; g.btnY = 375; g.btnH = 71; }
  else { g.k = 450.0f / 320.0f; g.ox = 0; g.oy = 24; g.fqX = 16; g.fqY = 318; g.fqW = 418; g.fqH = 92; g.btnY = 470; g.btnH = 120; }
}
}

namespace valentineStyle {
static constexpr int digitX=12, digitY=20, digitW=76, digitH=136, digitThickness=16;
static constexpr unsigned unlitBand=0x4A3464;
}

namespace valentineStyle {
static constexpr int arrows[4][6]={{272,16,308,62,236,62},{236,98,256,84,256,112},{308,98,288,84,288,112},{236,134,308,134,272,180}};
static constexpr int sideX=256, sideY=94, sideW=32, sideH=8;
}

namespace valentineStyle {
static constexpr int cydMenuRadius=4, nativeMenuRadius=8;
static constexpr unsigned menuTile=0x101018;
}
