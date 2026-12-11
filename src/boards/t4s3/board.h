// board.h - EasyScreen on the LilyGO T4-S3: ESP32-S3, 2.41" AMOLED 600x450 (landscape), CST226SE touch, 16 MB flash, PSRAM.
// Per-board constants and capabilities. The core reads these; see docs/BOARDS.md for what each one means.
#pragma once
#define BOARD_NAME "t4s3"                       // env prefix and release file prefix: t4s3-full-0x0.bin, t4s3-update.bin
#define BOARD_TITLE "LilyGO T4-S3 (2.41\" AMOLED)"
#define BOARD_SCREEN_W 600                      // landscape (the UI also runs portrait, 450x600)
#define BOARD_SCREEN_H 450
#define BOARD_PSRAM 1                           // LVGL draws into a full-screen buffer in PSRAM
#define BOARD_RANDOM_ADDR_SAFE 1                // 1 = may use a RANDOM own BLE address (DETECTOR_STYLE_ADDR)
#define BOARD_BOOT_PIN 0                        // BOOT button (active low)
#define BOARD_USB_CDC 1                         // native USB serial (ESP32-S3): larger TX buffer, no TX timeout
#define BOARD_BRIGHT_SLIDER 1                   // brightness is a 5..100 % slider ("bpct")
#define BOARD_TOUCH_CAL 0                       // factory-calibrated capacitive touch
#define BOARD_WEB_UPDATE 0                      // the Wi-Fi log page has no /update yet (flip to 1 to enable it; untested here)
#define BOARD_WIFI_AP_SSID "R8CYD-LOG"          // access point of the Wi-Fi log page
#define BOARD_WIFI_AP_PASS "r8cyd-diag"
