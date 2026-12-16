// board.h - EasyScreen on the ESP32-2432S028R "Cheap Yellow Display" (CYD): 2.8" ILI9341 320x240, resistive touch (XPT2046).
// Per-board constants and capabilities. The core reads these; see docs/BOARDS.md for what each one means.
#pragma once
#if CYD_NEXUS
#define BOARD_NAME "cyd_nexus"
#define BOARD_TITLE "CYD 2.8\" (ESP32-2432S028R), Nexus theme"
#elif CYD_MONOLITH
#define BOARD_NAME "cyd_monolith"
#define BOARD_TITLE "CYD 2.8\" (ESP32-2432S028R), Monolith theme"
#elif CYD_VALENTINE
#define BOARD_NAME "cyd_valentine"              // own Wi-Fi update folder (cyd_valentine/dist/): a Valentine-look display never pulls another look's image
#define BOARD_TITLE "CYD 2.8\" (ESP32-2432S028R), Valentine One theme"
#elif CYD_HORIZON
#define BOARD_NAME "cyd_horizon"                // own Wi-Fi update folder (cyd_horizon/dist/): a Horizon-look display never pulls another look's image
#define BOARD_TITLE "CYD 2.8\" (ESP32-2432S028R), Horizon theme"
#elif CYD_SCOPE
#define BOARD_NAME "cyd_scope"                  // own Wi-Fi update folder (cyd_scope/dist/): a Scope-look display never pulls another look's image
#define BOARD_TITLE "CYD 2.8\" (ESP32-2432S028R), Scope theme"
#elif CYD_REDLINE
#define BOARD_NAME "cyd_redline"                // own Wi-Fi update folder (cyd_redline/dist/): a Redline-look display never pulls another look's image
#define BOARD_TITLE "CYD 2.8\" (ESP32-2432S028R), Redline theme"
#elif CYD_CLASSIC
#define BOARD_NAME "cyd_classic"                // release file prefix and Wi-Fi update folder (cyd_classic/dist/): a Classic display never pulls the Vortex image
#define BOARD_TITLE "CYD 2.8\" (ESP32-2432S028R), Classic theme"
#else
#define BOARD_NAME "cyd"                        // env prefix and release file prefix: cyd-full-0x0.bin, cyd-update.bin
#define BOARD_TITLE "CYD 2.8\" (ESP32-2432S028R)"
#endif
#define BOARD_SCREEN_W 320                      // landscape
#define BOARD_SCREEN_H 240
#define BOARD_PSRAM 0                           // no PSRAM: the UI is drawn directly with TFT_eSPI, no frame buffer
#define BOARD_RANDOM_ADDR_SAFE 0                // 1 = may use a RANDOM own BLE address (DETECTOR_STYLE_ADDR). Off on a classic ESP32:
                                                // RANDOM there also turns on rotating private addresses (repo issue #2)
#define BOARD_BOOT_PIN 0                        // BOOT button (active low)
#define BOARD_USB_CDC 0                         // 1 = native USB serial (ESP32-S3), needs the larger TX buffer and no TX timeout
#define BOARD_BRIGHT_SLIDER 0                   // 0 = six brightness steps (BR_PCT), 1 = a percent slider ("bpct")
#define BOARD_TOUCH_CAL 1                       // the UI has a touch calibration (!calib, Menu > Calibrate touch)
#define BOARD_WEB_UPDATE 1                      // Wi-Fi log page also serves /update (upload the -update.bin)
#define BOARD_WIFI_AP_SSID "R8CYD-LOG"          // access point of the Wi-Fi log page
#define BOARD_WIFI_AP_PASS "update123"

// Pictures for the Info Box (the CYD's own: made by tools/make_logo.py and tools/make_brands.py)
// The Redline, Scope, Horizon and Monolith looks never show logos or car brands (no Info Box pictures), so they leave
// them out: about 160 KB of flash back on those builds.
#if (defined(CYD_REDLINE) && CYD_REDLINE) || (defined(CYD_SCOPE) && CYD_SCOPE) || (defined(CYD_HORIZON) && CYD_HORIZON) || \
    (defined(CYD_MONOLITH) && CYD_MONOLITH)
#define BOARD_NO_LOGOS 1
#endif
#if !defined(BOARD_NO_LOGOS) && __has_include("custom_logo1.h")
#include "custom_logo1.h"      // LOGO1_W, LOGO1_H, LOGO1_DATA (RGB565)
#define HAVE_LOGO1 1
#endif
#if !defined(BOARD_NO_LOGOS) && __has_include("brands.h")
#include "brands.h"            // BRANDS[] (name, w, h, zlib-compressed RGB565), BRAND_COUNT
#define HAVE_BRANDS 1
#endif
#if !defined(BOARD_NO_LOGOS) && __has_include("custom_logo2.h")
#include "custom_logo2.h"
#define HAVE_LOGO2 1
#endif
