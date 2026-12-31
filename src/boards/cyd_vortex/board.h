// board.h - EasyScreen on the ESP32-2432S028R "Cheap Yellow Display" (CYD), Uniden theme: the same hardware as src/boards/cyd
// (2.8" ILI9341 320x240, XPT2046 touch) with the LVGL "Uniden" screens instead of the Classic TFT_eSPI ones.
// Per-board constants and capabilities. The core reads these; see docs/BOARDS.md for what each one means.
#pragma once
#define BOARD_NAME "cyd_vortex"                 // env prefix and release file prefix: cyd_vortex-full-0x0.bin, cyd_vortex-update.bin.
                                                // Also the Wi-Fi update folder (cyd_vortex/dist/), so a Vortex build never pulls the Classic image
#define BOARD_TITLE "CYD 2.8\" (ESP32-2432S028R), Uniden theme"
#define BOARD_SCREEN_W 320                      // landscape
#define BOARD_SCREEN_H 240
#define BOARD_PSRAM 0                           // no PSRAM: LVGL draws 28-line strips through a small partial buffer
#define BOARD_RANDOM_ADDR_SAFE 0                // off on a classic ESP32: RANDOM also turns on rotating private addresses (repo issue #2)
#define BOARD_BOOT_PIN 0                        // BOOT button (active low)
#define BOARD_USB_CDC 0
#define BOARD_BRIGHT_SLIDER 0                   // the six brightness steps (BR_PCT)
#define BOARD_AUTO_DIM 1                        // the light sensor on GPIO34
#define BOARD_TOUCH_CAL 1                       // the UI has a touch calibration (!calib, Menu > Calibrate touch)
#define BOARD_WEB_UPDATE 1                      // Wi-Fi log page also serves /update (upload the -update.bin)
#define BOARD_WIFI_AP_SSID "R8CYD-LOG"          // access point of the Wi-Fi log page
