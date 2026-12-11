// Minimal CYD display test. Build with: pio run -e cyd_test -t upload
//
// Cycles the whole screen RED, GREEN, BLUE, WHITE, BLACK every 1.5 s, labelled with its own
// name, and prints each step on the serial port (115200 baud).
// Press the BOOT button to toggle HUD mirror mode (left-right flip); the choice is remembered.
// Orientation markers: "TOP-LEFT" sits in the top-left corner and "RIGHT ->" in the bottom-right
// corner. With mirror ON, the whole picture should be flipped left-to-right (text reversed, the
// TOP-LEFT label in the top-RIGHT corner). If it is upside down instead, build with
// -DHUD_MIRROR_ROT=5 (see main.cpp).
#include <Arduino.h>
#include <Preferences.h>
#include <TFT_eSPI.h>
#include "touch.h"

#ifndef TFT_ROT
#define TFT_ROT 1
#endif
#ifndef HUD_MIRROR_DEFAULT
#define HUD_MIRROR_DEFAULT 0
#endif
#ifndef HUD_MIRROR_ROT
#define HUD_MIRROR_ROT ((TFT_ROT) == 1 ? 7 : 5)
#endif
#define BOOT_BUTTON_PIN 0

TFT_eSPI tft;
Preferences prefs;
bool gMirror = false;
int step = 0;
uint32_t lastStep = 0;

static const uint16_t cols[] = {TFT_RED, TFT_GREEN, TFT_BLUE, TFT_WHITE, TFT_BLACK};
static const char* names[] = {"RED", "GREEN", "BLUE", "WHITE", "BLACK"};

static void draw(int i) {
  uint16_t fg = (i == 3) ? TFT_BLACK : TFT_WHITE;
  tft.fillScreen(cols[i]);
  tft.setTextColor(fg, cols[i]);
  tft.setTextDatum(MC_DATUM);
  tft.drawString(names[i], 160, 110, 4);
  tft.drawString(gMirror ? "MIRROR ON" : "mirror off", 160, 150, 2);
  tft.drawString("press BOOT to toggle", 160, 172, 2);
  tft.setTextDatum(TL_DATUM);
  tft.drawString("TOP-LEFT", 6, 6, 2);
  tft.setTextDatum(BR_DATUM);
  tft.drawString("RIGHT ->", 314, 234, 2);
}

static void applyOrientation() {
  tft.setRotation(gMirror ? HUD_MIRROR_ROT : TFT_ROT);
  draw(step);
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("CYD display test: starting");
  pinMode(21, OUTPUT); digitalWrite(21, HIGH);
  pinMode(27, OUTPUT); digitalWrite(27, HIGH);
  pinMode(BOOT_BUTTON_PIN, INPUT_PULLUP);
  xt::begin();
  prefs.begin("r8cyd", false);
  xt::loadCal(prefs);                     // uses the calibration saved from the main firmware's menu
  gMirror = prefs.getBool("mirror", HUD_MIRROR_DEFAULT);
  tft.init();
  applyOrientation();
  Serial.printf("CYD display test: tft.init() done, mirror %s\n", gMirror ? "ON" : "off");
}

void loop() {
  static bool last = true;
  static uint32_t lastToggle = 0;
  bool now = digitalRead(BOOT_BUTTON_PIN);
  if (last && !now && millis() - lastToggle > 300) {
    lastToggle = millis();
    gMirror = !gMirror;
    prefs.putBool("mirror", gMirror);
    Serial.printf("mirror %s\n", gMirror ? "ON" : "off");
    applyOrientation();
  }
  last = now;

  // Touch test: a magenta dot should appear under your finger (turn mirror OFF for this check).
  // Serial shows raw and mapped values. If the dot is flipped or swapped, see touch.h for the flags.
  int tx, ty, rx, ry;
  static uint32_t lastTouchPrint = 0;
  if (xt::read(tx, ty, &rx, &ry)) {
    tft.fillCircle(tx, ty, 6, TFT_MAGENTA);
    if (millis() - lastTouchPrint > 200) {
      lastTouchPrint = millis();
      Serial.printf("touch raw %d,%d -> screen %d,%d\n", rx, ry, tx, ty);
    }
  }

  if (millis() - lastStep > 1500) {
    lastStep = millis();
    step = (step + 1) % 5;
    draw(step);
    Serial.printf("filled %s\n", names[step]);
  }
  delay(20);
}
