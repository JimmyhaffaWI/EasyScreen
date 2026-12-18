#pragma once
// Classic visual geometry; hardware renderers retain their own drawing primitives.
namespace classicStyle {
static constexpr int arrowCenter=131, arrowTop=14, arrowBottom=178, arrowHalfWidth=24, arrowHead=56, arrowShaft=14;
static constexpr int nativeHeadPct=34, nativeHalfWidthPct=44, nativeShaftPct=26;
static constexpr int frameX=6, frameY=10, frameW=92, frameH=170, frameRadius=18, frameStroke=4;
template<class Geo> static void nativeGeometry(Geo& g, bool alert) {
  if (!g.por) {
    g.bx = 11; g.by = 19; g.bw = 172; g.bh = 319;
    g.ax = 195; g.ay = 26; g.aw = 102; g.ah = 308;
    g.px = 300; g.pw = 294; g.px2 = 200; g.pw2 = 394;
    g.bandY = 8; g.bandH = 76; g.stateY = 84; g.stateH = 36;
    g.freqY = 124; g.freqH = 118; g.unitY = 244; g.unitH = 36;
    g.barY = 300; g.barH = 50;
    g.divY = 358; g.stripY = 364; g.line1 = 364; g.rowY = 392; g.btnY = 372; g.btnH = 72;
    g.idleLabelY = 8; g.idleLabelH = 76; g.scanY = 172; g.scanH = 64; g.capY = 250;
  } else if (!alert) {
    g.bx = 65; g.by = 24; g.bw = 320; g.bh = 300;
    g.px = g.px2 = 20; g.pw = g.pw2 = 410;
    g.divY = 548; g.stripY = 554; g.line1 = 560;
    g.idleLabelY = 342; g.idleLabelH = 76; g.scanY = 436; g.scanH = 64; g.capY = 508;
  } else {
    g.ax = 16; g.ay = 16; g.aw = 120; g.ah = 170;
    g.px = 148; g.pw = 286; g.px2 = 16; g.pw2 = 418;
    g.bandY = 34; g.bandH = 76; g.stateY = 114; g.stateH = 40;
    g.freqY = 196; g.freqH = 118; g.unitY = 314; g.unitH = 34;
    g.barY = 352; g.barH = 50;
    g.divY = 412; g.stripY = 418; g.line1 = 418; g.rowY = 446; g.btnY = 512; g.btnH = 78;
  }
}
}

namespace classicStyle {
static constexpr unsigned cydAmber=0xFFBE00, cydDimAmber=0x966E00, cydLock=0x9A9A9A;
static constexpr unsigned nativeAmber=0xFFB000, nativeDimAmber=0x8C6A00, nativeGreenDim=0x146E28, nativeRed=0xFF1E14, nativeLock=0x6E6E6E;
static constexpr int meterX=162, meterY=162, meterPitch=18, meterW=16, meterH=24, meterSkew=6;
static constexpr int nativeSkewPct=24, nativeGap=4, segments=8;
static constexpr int cydMenuRadius=12, nativeMenuRadius=20;
static constexpr unsigned menuTile=0x101010;
}
