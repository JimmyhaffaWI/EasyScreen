// cyd_lvgl.cpp - see cyd_lvgl.h.
#if defined(CYD_LV) && CYD_LV
#include "cyd_lvgl.h"
#include <TFT_eSPI.h>
#include "touch.h"
#include "../cyd/cyd_panel_colors.h"

#ifndef BL_PIN
#define BL_PIN 21                    // CYD backlight
#endif
#ifndef BL_CH
#define BL_CH 0                      // LEDC channel
#endif

namespace cy {

static TFT_eSPI tft;
static cydpanel::Colors panelColors;
static lv_disp_draw_buf_t drawBuf;
static lv_disp_drv_t dispDrv;
static lv_indev_drv_t indevDrv;
static lv_disp_t* disp = nullptr;
static int curRot = 1;
volatile bool touchLog = false;
volatile bool touchSuspend = false;

// One partial buffer of 320 x 28 pixels (17.5 KB). The panel is written over blocking SPI, so a second buffer would
// not make drawing any faster.
static const int BUF_LINES = 28;
static lv_color_t buf1[W * BUF_LINES];

static void flushCb(lv_disp_drv_t* d, const lv_area_t* a, lv_color_t* px) {
  const uint32_t w = a->x2 - a->x1 + 1, h = a->y2 - a->y1 + 1;
  tft.startWrite();
  tft.setAddrWindow(a->x1, a->y1, w, h);
  tft.pushColors((uint16_t*)px, w * h, true);   // native 16 bit values, high byte first
  tft.endWrite();
  lv_disp_flush_ready(d);
}

// The touch reader returns pixels of the panel in its normal landscape orientation (rotation 1), which is what the
// calibration measures. The picture is drawn in `curRot`, so map the touch into the picture's own coordinates:
// 1: as is. 3: turned 180 degrees. 7: mirrored left-right. 5: flipped top-bottom (mirror of 3).
static void toLogical(int& x, int& y) {
  switch (curRot) {
    case 3: x = W - 1 - x; y = H - 1 - y; break;
    case 7: x = W - 1 - x; break;
    case 5: y = H - 1 - y; break;
    default: break;
  }
}

// Resistive panels bounce at first contact, drop out under vibration and drift under a finger, so:
//  * a press is reported only after PRESS_CONFIRM reads in a row (about 60 ms) that agree on the position,
//  * the first read of a press is discarded (the contact has not settled), later ones are low-pass filtered,
//  * a single read that jumps a long way is ignored as a glitch,
//  * a release is reported only after RELEASE_CONFIRM empty reads in a row (about 120 ms), so a bump that lifts the
//    finger for an instant does not end the press and start a second one.
static const int PRESS_CONFIRM = 2, RELEASE_CONFIRM = 4, JUMP_PX = 60;
static void touchCb(lv_indev_drv_t*, lv_indev_data_t* data) {
  static int fx = 0, fy = 0, downN = 0, upN = 0;
  static bool pressed = false;
  static int16_t lx = 0, ly = 0;
  if (touchSuspend) { downN = upN = 0; pressed = false; data->state = LV_INDEV_STATE_REL; return; }
  int sx, sy;
  if (xt::read(sx, sy)) {
    upN = 0;
    if (downN == 0) { downN = 1; fx = sx; fy = sy; }                        // settle read: remembered, not used yet
    else {
      int dx = sx - fx, dy = sy - fy;
      if (dx * dx + dy * dy > JUMP_PX * JUMP_PX && !pressed) { fx = sx; fy = sy; downN = 1; }   // restart: a different spot
      else if (dx * dx + dy * dy <= JUMP_PX * JUMP_PX) { fx = (fx + sx) / 2; fy = (fy + sy) / 2; if (downN < 100) downN++; }
      // else: a glitch while pressed, ignored
    }
    if (downN > PRESS_CONFIRM) {
      int x = fx, y = fy;
      toLogical(x, y);
      lx = (int16_t)constrain(x, 0, W - 1); ly = (int16_t)constrain(y, 0, H - 1);
      if (touchLog && !pressed) Serial.printf("[touch] DOWN screen=(%d,%d) logical=(%d,%d) rot=%d\n", fx, fy, lx, ly, curRot);
      pressed = true;
    }
  } else {
    downN = 0;
    if (pressed && ++upN >= RELEASE_CONFIRM) {
      pressed = false; upN = 0;
      if (touchLog) Serial.printf("[touch] UP at logical=(%d,%d)\n", lx, ly);
    }
  }
  data->state = pressed ? LV_INDEV_STATE_PR : LV_INDEV_STATE_REL;
  data->point.x = lx;
  data->point.y = ly;
}

bool begin(int rotation, bool invert, bool rgb) {
  pinMode(BL_PIN, OUTPUT);
  digitalWrite(BL_PIN, HIGH);
  tft.init();
  curRot = rotation;
  panelColors.invert=invert; panelColors.rgb=rgb;
  panelColors.apply(tft,curRot);
  tft.fillScreen(TFT_BLACK);
  ledcSetup(BL_CH, 5000, 8);                    // PWM the backlight pin for brightness control
  ledcAttachPin(BL_PIN, BL_CH);
  lv_init();
  lv_disp_draw_buf_init(&drawBuf, buf1, nullptr, W * BUF_LINES);
  lv_disp_drv_init(&dispDrv);
  dispDrv.hor_res = W;
  dispDrv.ver_res = H;
  dispDrv.flush_cb = flushCb;
  dispDrv.draw_buf = &drawBuf;
  disp = lv_disp_drv_register(&dispDrv);

  lv_indev_drv_init(&indevDrv);
  indevDrv.type = LV_INDEV_TYPE_POINTER;
  indevDrv.read_cb = touchCb;
  indevDrv.long_press_time = 2000;              // nothing uses long presses
  indevDrv.scroll_limit = 100;                  // nothing scrolls: a finger that slides never turns into a drag
  indevDrv.gesture_limit = 200;                 // and no swipe gesture is ever recognized
  lv_indev_drv_register(&indevDrv);
  Serial.printf("[cyd] LVGL %d.%d.%d, rotation %d, draw buffer %d bytes\n", LVGL_VERSION_MAJOR, LVGL_VERSION_MINOR,
                LVGL_VERSION_PATCH, curRot, (int)sizeof buf1);
  return disp != nullptr;
}

void setRotation(int rot) {
  if (rot == curRot) return;
  curRot = rot;
  panelColors.rotate(tft,rot);
  if (disp) lv_obj_invalidate(lv_scr_act());
}
void setPanelColors(bool invert, bool rgb) {
  panelColors.invert=invert; panelColors.rgb=rgb;
  panelColors.apply(tft,curRot);
  if(disp) lv_obj_invalidate(lv_scr_act());
}
int rotation() { return curRot; }
void setBrightness(uint8_t level) { ledcWrite(BL_CH, level); }

}  // namespace cy
#endif
