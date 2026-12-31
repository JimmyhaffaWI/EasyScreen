// board.h - EasyScreen on the Elecrow CrowPanel Advance 3.5" HMI (ESP32-S3, ILI9488 480x320 over SPI, GT911 capacitive
// touch). Per-board constants and capabilities; the core reads these (see docs/BOARDS.md).
//
// Pins (from Elecrow's own LovyanGFX driver, github Elecrow-RD/CrowPanel-Advance-3.5-...-480x320):
//   display ILI9488 SPI: SCLK 42, MOSI 39, MISO -, DC 41, CS 40, RST 2, backlight 38 ; native 320x480 -> landscape 480x320, inverted
//   touch   GT911 I2C:   SDA 15, SCL 16, INT 47, RST 48, addr 0x14
//
// v1 bring-up: the shared CYD screens (cyd_ui.h) are drawn at 320x240 in the top-left of the 480x320 panel, to prove the
// display, touch and BLE come up. A full 480x320 layout pass is the next step (needs the hardware in hand). UNTESTED.
#pragma once
#include "native_layout.h"
#if defined(CROWPANEL_UNIDEN) && CROWPANEL_UNIDEN
#define BOARD_NAME "crowpanel_uniden"
#elif defined(CROWPANEL_HORIZON) && CROWPANEL_HORIZON
#define BOARD_NAME "crowpanel_horizon"
#elif defined(CROWPANEL_ALL) && CROWPANEL_ALL           // every Classic-based look in one build, picked in the menu
#define BOARD_NAME "crowpanel_all"
#elif defined(CROWPANEL_REDLINE) && CROWPANEL_REDLINE   // built on the Classic flag, so it is tested first
#define BOARD_NAME "crowpanel_redline"
#elif defined(CROWPANEL_SCOPE) && CROWPANEL_SCOPE
#define BOARD_NAME "crowpanel_scope"
#elif defined(CROWPANEL_VALENTINE) && CROWPANEL_VALENTINE
#define BOARD_NAME "crowpanel_valentine"
#elif defined(CROWPANEL_NEXUS) && CROWPANEL_NEXUS
#define BOARD_NAME "crowpanel_nexus"
#elif defined(CROWPANEL_CLASSIC) && CROWPANEL_CLASSIC
#define BOARD_NAME "crowpanel_classic"
#elif defined(CROWPANEL_LVGL_EXPERIMENTAL) && CROWPANEL_LVGL_EXPERIMENTAL && !defined(CROWPANEL_LVGL_PRODUCTION)
#define BOARD_NAME "crowpanel_strata_lvgl"
#elif defined(CROWPANEL_STRATA) && CROWPANEL_STRATA
#define BOARD_NAME "crowpanel_strata"
#elif defined(CYD_HORIZON) && CYD_HORIZON
#define BOARD_NAME "crowpanel_horizon"          // the Horizon look: its own Wi-Fi update folder (crowpanel_horizon/dist/)
#else
#define BOARD_NAME "crowpanel"                  // env prefix and Wi-Fi update folder (crowpanel/dist/)
#endif
#define BOARD_TITLE "CrowPanel Advance 3.5\" (ESP32-S3, ILI9488 480x320)"
#if (defined(CROWPANEL_STRATA) && CROWPANEL_STRATA) || (defined(CROWPANEL_CLASSIC) && CROWPANEL_CLASSIC) || (defined(CROWPANEL_UNIDEN) && CROWPANEL_UNIDEN) || (defined(CROWPANEL_HORIZON) && CROWPANEL_HORIZON)
#define BOARD_SCREEN_W CROWPANEL_NATIVE_W
#define BOARD_SCREEN_H CROWPANEL_NATIVE_H
#else
#define BOARD_SCREEN_W 320                      // legacy UI canvas
#define BOARD_SCREEN_H 240
#endif
#define BOARD_PANEL_W CROWPANEL_NATIVE_W                       // the physical panel (landscape)
#define BOARD_PANEL_H CROWPANEL_NATIVE_H
#define BOARD_PSRAM 1                           // 8 MB octal PSRAM: the full-frame compose buffer fits (unlike the CYD)
#define BOARD_RANDOM_ADDR_SAFE 1                // ESP32-S3: a RANDOM own BLE address does not force rotating private addresses here
#define BOARD_BOOT_PIN 0                        // BOOT button (active low)
#define BOARD_USB_CDC 1                         // native USB serial on the S3 (needs the larger TX buffer, no TX timeout)
#define BOARD_BRIGHT_SLIDER 0                   // six brightness steps (BR_PCT), like the CYD
#define BOARD_AUTO_DIM 2                        // no light sensor: dim by time of day
#define BOARD_TOUCH_CAL 0                       // capacitive GT911: no calibration needed
#define BOARD_WEB_UPDATE 1                      // Wi-Fi log page also serves /update (upload the -update.bin)
#define BOARD_WIFI_AP_SSID "CROWPANEL-LOG"      // access point of the Wi-Fi log page

// Info Box pictures: reuse the CYD's (same tools). -Isrc/boards/cyd on the include path finds these.
// The Redline, Scope and Horizon looks never show logos or car brands (no Info Box pictures), so they leave them out:
// about 160 KB of flash back on those builds.
#if (defined(CYD_REDLINE) && CYD_REDLINE) || (defined(CYD_SCOPE) && CYD_SCOPE) || (defined(CYD_HORIZON) && CYD_HORIZON)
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

