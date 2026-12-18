// touch.h - GT911 capacitive touch on the CrowPanel Advance 3.5" (ESP32-S3), over I2C.
//
// Exposes the same xt:: interface the shared UI (cyd_ui.h) expects as the CYD's resistive driver, so the screens are
// board-agnostic. Capacitive touch needs no calibration, so the Cal / fitCal / loadCal / saveCal members are kept only to
// satisfy that interface (BOARD_TOUCH_CAL is 0, so the calibration screen is never shown); read() maps the controller's
// own coordinates to screen pixels directly.
//
// Pins: SDA 15, SCL 16, INT 47, RST 48, I2C address 0x14 (selected by the reset sequence below). The GT911 reports in the
// panel's native portrait frame (x 0..319, y 0..479); read() rotates that to the landscape screen. The default rotation is
// a best guess for TFT_ROT 1 (480x320 landscape) -- confirm it on hardware and, if a touch lands in the wrong place, adjust
// with -DTOUCH_SWAP_XY / -DTOUCH_FLIP_X / -DTOUCH_FLIP_Y (same knobs as the CYD).
#pragma once
#include <Arduino.h>
#include <Wire.h>
#include <Preferences.h>
#include "touch_logic.h"

#ifndef TFT_ROT
#define TFT_ROT 1
#endif

namespace xt {

static const int kSda = 15, kScl = 16, kInt = 47, kRst = 48;
static uint8_t kAddr = 0x14;
static int rawW = 320, rawH = 480;
static bool contact = false, invalidFrame = false;
static const int kNativeW = 320, kNativeH = 480;   // GT911 reports in the panel's native portrait frame

// Kept only so the shared UI's calibration code compiles; capacitive touch does not use any of it.
static const int kTx0 = 20, kTx1 = 299, kTy0 = 20, kTy1 = 219;
struct Cal { uint8_t magic; uint8_t swap; float aL, aR, bT, bB; };
inline Cal& cal() { static Cal c = {0, 0, 0, 0, 0, 0}; return c; }
inline bool calValid() { return false; }
inline void loadCal(Preferences&) {}
inline void saveCal(Preferences&) {}
inline bool fitCal(const int[4], const int[4], Cal&) { return false; }

inline uint8_t reg8(uint16_t reg) {
  Wire.beginTransmission(kAddr); Wire.write((uint8_t)(reg >> 8)); Wire.write((uint8_t)reg); Wire.endTransmission(false);
  Wire.requestFrom((int)kAddr, 1); return Wire.available() ? Wire.read() : 0;
}
inline bool readRegs(uint16_t reg, uint8_t* buf, int n) {
  Wire.beginTransmission(kAddr); Wire.write((uint8_t)(reg >> 8)); Wire.write((uint8_t)reg); if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)kAddr, n) != n) return false;
  for (int i = 0; i < n; i++) buf[i] = Wire.read();
  return true;
}
inline void writeReg(uint16_t reg, uint8_t v) {
  Wire.beginTransmission(kAddr); Wire.write((uint8_t)(reg >> 8)); Wire.write((uint8_t)reg); Wire.write(v); Wire.endTransmission();
}

// Reset the GT911 so it answers at 0x14: INT high at the moment RST releases selects that address.
inline void reset() {
  pinMode(kInt, OUTPUT); pinMode(kRst, OUTPUT);
  digitalWrite(kRst, LOW); digitalWrite(kInt, LOW); delay(12);
  digitalWrite(kInt, HIGH); delayMicroseconds(120);
  digitalWrite(kRst, HIGH); delay(8);
  digitalWrite(kInt, LOW); delay(50);
  pinMode(kInt, INPUT);
  delay(50);
}

inline void begin() {
  Wire.begin(kSda, kScl, 400000);
  reset();
  uint8_t cfg[4] = {};
  if (!readRegs(0x8048, cfg, 4)) { kAddr = 0x5d; }
  if (readRegs(0x8048, cfg, 4)) {
    int w = cfg[0] | (cfg[1] << 8), h = cfg[2] | (cfg[3] << 8);
    if (w >= 200 && w <= 4096 && h >= 200 && h <= 4096) { rawW = w; rawH = h; }
  }
  Serial.printf("[touch] GT911 addr=%02x resolution=%dx%d\n", kAddr, rawW, rawH);
}

// GT911 status register 0x814E: bit 7 = a touch frame is ready, low nibble = number of points. Each point at 0x814F+ is
// 8 bytes: track id, x_lo, x_hi, y_lo, y_hi, size_lo, size_hi, reserved. The status byte must be cleared after reading.
inline bool read(int& sx, int& sy, int* rawx = nullptr, int* rawy = nullptr) {
  invalidFrame = false;
  uint8_t st = 0;
  if (!readRegs(0x814E, &st, 1)) { invalidFrame = true; return false; }
  if (!(st & 0x80)) return false;            // no new frame
  int n = st & 0x0F;
  if (n < 1) { writeReg(0x814E, 0); contact = false; return false; }
  uint8_t p[8] = {}; const bool valid = readRegs(crowtouch::pointRegister, p, 8);
  writeReg(0x814E, 0);                       // clear the ready flag so the next frame is fresh
  contact = true;
  int tx=0, ty=0;
  if (!valid || !crowtouch::decode(p,n,rawW,rawH,tx,ty)) { invalidFrame=true; return false; }
  if (rawx) *rawx = tx;
  if (rawy) *rawy = ty;
  // portrait (tx 0..319, ty 0..479) -> landscape screen (x 0..479, y 0..319) for TFT_ROT 1
  int lx, ly;
#ifdef TOUCH_SWAP_XY
  lx = tx; ly = ty;
#else
  crowtouch::map(tx,ty,rawW,rawH,BOARD_PANEL_W,BOARD_PANEL_H,lx,ly);
#endif
#ifdef TOUCH_FLIP_X
  lx = (BOARD_PANEL_W - 1) - lx;
#endif
#ifdef TOUCH_FLIP_Y
  ly = (BOARD_PANEL_H - 1) - ly;
#endif
#if TFT_ROT == 3
  lx = (BOARD_PANEL_W - 1) - lx;
  ly = (BOARD_PANEL_H - 1) - ly;
#endif
  // The UI canvas is the top-left BOARD_SCREEN_W x BOARD_SCREEN_H of the panel for now; clamp into it.
  if (lx < 0 || ly < 0 || lx >= BOARD_SCREEN_W || ly >= BOARD_SCREEN_H) {
    invalidFrame = true;
    Serial.printf("[touch] rejected raw=%d,%d mapped=%d,%d\n", tx, ty, lx, ly);
    return false;
  }
  sx = lx; sy = ly;
  static uint32_t lastLog = 0;
  if (millis() - lastLog >= 200) { lastLog = millis(); Serial.printf("[touch] raw=%d,%d mapped=%d,%d\n", tx, ty, sx, sy); }
  return true;
}

inline bool pressed() { return contact; }
inline bool invalid() { return invalidFrame; }

}  // namespace xt
