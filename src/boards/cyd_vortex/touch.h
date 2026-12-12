// touch.h - XPT2046 resistive touch on the CYD (ESP32-2432S028R), bit-banged.
//
// The touch controller sits on its own pins, separate from the display's SPI bus, so it is read
// here with plain GPIO instead of hardware SPI. That cannot clash with TFT_eSPI, and touches are
// rare enough that speed doesn't matter.
//
// Pins (standard CYD): CLK 25, MISO 39, MOSI 32, CS 33, IRQ 36 (low while the screen is pressed).
//
// Mapping raw readings to screen pixels:
//  * After the on-device calibration (menu > Calibrate touch) the measured values are used. They are
//    stored in flash and shared by every build of this project.
//  * Before that, a default mapping for the landscape orientation (TFT_ROT 1 or 3) is used; the build
//    flags -DTOUCH_FLIP_X -DTOUCH_FLIP_Y -DTOUCH_SWAP_XY adjust the default.
#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include <math.h>

#ifndef TFT_ROT
#define TFT_ROT 1
#endif

namespace xt {

static const int kClk = 25, kMiso = 39, kMosi = 32, kCs = 33, kIrq = 36;

// Calibration targets (screen pixels, normal landscape orientation): TL, TR, BR, BL.
static const int kTx0 = 20, kTx1 = 299, kTy0 = 20, kTy1 = 219;

struct Cal {
  uint8_t magic;   // 0xA5 when valid
  uint8_t swap;    // 1 if the raw Y channel tracks screen X
  float aL, aR;    // raw value of the channel that tracks screen X at x = kTx0 / kTx1
  float bT, bB;    // raw value of the channel that tracks screen Y at y = kTy0 / kTy1
};

inline Cal& cal() { static Cal c = {0, 0, 0, 0, 0, 0}; return c; }
inline bool calValid() { return cal().magic == 0xA5; }

inline void loadCal(Preferences& p) {
  Cal c;
  if (p.getBytes("tcal", &c, sizeof c) == sizeof c && c.magic == 0xA5) cal() = c;
}
inline void saveCal(Preferences& p) { p.putBytes("tcal", &cal(), sizeof(Cal)); }

inline void begin() {
  pinMode(kCs, OUTPUT);   digitalWrite(kCs, HIGH);
  pinMode(kClk, OUTPUT);  digitalWrite(kClk, LOW);
  pinMode(kMosi, OUTPUT); digitalWrite(kMosi, LOW);
  pinMode(kMiso, INPUT);
  pinMode(kIrq, INPUT);
}

// One 12-bit conversion. cmd 0xD0 = X channel, 0x90 = Y channel. SPI mode 0, MSB first.
inline uint16_t readChannel(uint8_t cmd) {
  digitalWrite(kCs, LOW);
  for (int i = 7; i >= 0; i--) {
    digitalWrite(kMosi, (cmd >> i) & 1);
    digitalWrite(kClk, HIGH);
    digitalWrite(kClk, LOW);
  }
  uint16_t v = 0;
  for (int i = 0; i < 16; i++) {
    digitalWrite(kClk, HIGH);
    v = (uint16_t)((v << 1) | (digitalRead(kMiso) ? 1 : 0));
    digitalWrite(kClk, LOW);
  }
  digitalWrite(kCs, HIGH);
  return (v >> 3) & 0x0FFF;
}

// Raw (0..4095) -> screen pixels (0..319, 0..239).
inline void toScreen(int rx, int ry, int& x, int& y) {
  if (calValid()) {
    const Cal& c = cal();
    float A = (float)(c.swap ? ry : rx);
    float B = (float)(c.swap ? rx : ry);
    float px = kTx0 + (A - c.aL) * (float)(kTx1 - kTx0) / (c.aR - c.aL);
    float py = kTy0 + (B - c.bT) * (float)(kTy1 - kTy0) / (c.bB - c.bT);
    x = (int)constrain((long)lroundf(px), 0L, 319L);
    y = (int)constrain((long)lroundf(py), 0L, 239L);
    return;
  }
#ifdef TOUCH_SWAP_XY
  { int t = rx; rx = ry; ry = t; }
#endif
  long px = map(rx, 200, 3700, 0, 319);
  long py = map(4095 - ry, 240, 3800, 0, 239);
#ifdef TOUCH_FLIP_X
  px = 319 - px;
#endif
#ifdef TOUCH_FLIP_Y
  py = 239 - py;
#endif
#if TFT_ROT == 3
  px = 319 - px;
  py = 239 - py;
#endif
  x = (int)constrain(px, 0L, 319L);
  y = (int)constrain(py, 0L, 239L);
}

// True while the screen is pressed. sx, sy = screen pixels; rawx, rawy (optional) = raw readings.
inline bool read(int& sx, int& sy, int* rawx = nullptr, int* rawy = nullptr) {
  if (digitalRead(kIrq) != LOW) return false;
  uint32_t sumX = 0, sumY = 0;
  int n = 0;
  for (int i = 0; i < 4; i++) {
    uint16_t rx = readChannel(0xD0);
    uint16_t ry = readChannel(0x90);
    if (rx < 100 || rx > 4000 || ry < 100 || ry > 4000) continue;   // edge/noise: not a real touch
    sumX += rx; sumY += ry; n++;
  }
  if (n < 3) return false;
  int rx = (int)(sumX / n), ry = (int)(sumY / n);
  if (rawx) *rawx = rx;
  if (rawy) *rawy = ry;
  toScreen(rx, ry, sx, sy);
  return true;
}

// Fit a calibration from raw readings taken at the four targets, in the order TL, TR, BR, BL.
// Works out whether the axes are swapped and/or flipped, plus scale and offset. False if the
// readings don't look like four distinct corners.
inline bool fitCal(const int rx[4], const int ry[4], Cal& out) {
  float xLeft = (rx[0] + rx[3]) / 2.0f, xRight = (rx[1] + rx[2]) / 2.0f;
  float xTop  = (rx[0] + rx[1]) / 2.0f, xBot   = (rx[2] + rx[3]) / 2.0f;
  float yLeft = (ry[0] + ry[3]) / 2.0f, yRight = (ry[1] + ry[2]) / 2.0f;
  float yTop  = (ry[0] + ry[1]) / 2.0f, yBot   = (ry[2] + ry[3]) / 2.0f;
  bool swapped = fabsf(yRight - yLeft) > fabsf(xRight - xLeft);
  float aL = swapped ? yLeft : xLeft,  aR = swapped ? yRight : xRight;   // channel tracking screen X
  float bT = swapped ? xTop : yTop,    bB = swapped ? xBot : yBot;       // channel tracking screen Y
  if (fabsf(aR - aL) < 1000.0f || fabsf(bB - bT) < 800.0f) return false;
  out.magic = 0xA5;
  out.swap = swapped ? 1 : 0;
  out.aL = aL; out.aR = aR; out.bT = bT; out.bB = bB;
  return true;
}

}  // namespace xt
