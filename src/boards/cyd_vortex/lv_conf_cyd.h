/* lv_conf_cyd.h - LVGL 8.4 configuration for the CYD preview build (ESP32-2432S028R, 320x240, no PSRAM).
 * Selected with -DLV_CONF_PATH=lv_conf_cyd.h (the T4-S3 builds use src/lv_conf.h). Everything not listed here takes
 * LVGL's default from lv_conf_internal.h. The aim is a small footprint: only the widgets and fonts the UI uses, no
 * default theme, no examples or demos, a fixed 32 KB LVGL heap (the host simulator in test/cyd_ui_sim needs about 30 KB with 64 bit pointers; the ESP32 needs less). */
#if 1 /*Set it to "1" to enable content*/

#ifndef LV_CONF_H
#define LV_CONF_H

#include <stdint.h>

#define LV_COLOR_DEPTH 16
#define LV_COLOR_16_SWAP 0            /* TFT_eSPI pushColors(..., swap = true) sends the native 16 bit value high byte first */

/* LVGL's own heap: a fixed pool, so the cost is known at link time (shown in the build's RAM figure) */
#define LV_MEM_CUSTOM 0
#ifndef LV_MEM_SIZE                   /* (the host simulator overrides it to measure the peak) */
#define LV_MEM_SIZE (32U * 1024U)
#endif
#define LV_MEM_BUF_MAX_NUM 8

#define LV_DISP_DEF_REFR_PERIOD 33    /* ms; the SPI panel can't go faster than this anyway */
#define LV_INDEV_DEF_READ_PERIOD 30   /* ms; the resistive touch is polled at this rate (see cyd_lvgl.cpp) */

#define LV_TICK_CUSTOM 1
#define LV_TICK_CUSTOM_INCLUDE "Arduino.h"
#define LV_TICK_CUSTOM_SYS_TIME_EXPR (millis())

#define LV_DRAW_COMPLEX 1             /* rounded corners and borders need it */
#define LV_SHADOW_CACHE_SIZE 0
#define LV_IMG_CACHE_DEF_SIZE 0
#define LV_LAYER_SIMPLE_BUF_SIZE (8 * 1024)
#define LV_LAYER_SIMPLE_FALLBACK_BUF_SIZE (2 * 1024)
#define LV_GRADIENT_MAX_STOPS 2

#define LV_USE_LOG 0
#define LV_USE_ASSERT_NULL 1
#define LV_USE_ASSERT_MALLOC 1
#define LV_USE_ASSERT_STYLE 0
#define LV_USE_ASSERT_MEM_INTEGRITY 0
#define LV_USE_ASSERT_OBJ 0
#define LV_ASSERT_HANDLER while (1);
#define LV_USE_PERF_MONITOR 0
#define LV_USE_MEM_MONITOR 0
#define LV_USE_USER_DATA 1
#define LV_USE_FLEX 1                 /* menu tiles centre their text with it */
#define LV_USE_GRID 0

/* fonts: built-in Montserrat for the small text, the generated bold subsets for the big text (src/fonts/cyd_b*.c) */
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_16 1
#define LV_FONT_MONTSERRAT_20 1
#define LV_FONT_DEFAULT &lv_font_montserrat_14
#define LV_FONT_CUSTOM_DECLARE LV_FONT_DECLARE(cyd_b24) LV_FONT_DECLARE(cyd_b28) LV_FONT_DECLARE(cyd_b48) LV_FONT_DECLARE(cyd_b64)
#define LV_USE_FONT_PLACEHOLDER 1
#define LV_USE_FONT_COMPRESSED 1
#define LV_FONT_FMT_TXT_LARGE 0
#define LV_TXT_ENC LV_TXT_ENC_UTF8

/* widgets: label, button (and the base object) and image (the direction arrows are 1 bit images) */
#define LV_USE_ARC 0
#define LV_USE_BAR 0
#define LV_USE_BTN 1
#define LV_USE_BTNMATRIX 0
#define LV_USE_CANVAS 0
#define LV_USE_CHECKBOX 0
#define LV_USE_DROPDOWN 0
#define LV_USE_IMG 1
#define LV_USE_LABEL 1
#define LV_LABEL_TEXT_SELECTION 0
#define LV_LABEL_LONG_TXT_HINT 0
#define LV_USE_LINE 0
#define LV_USE_ROLLER 0
#define LV_USE_SLIDER 0
#define LV_USE_SWITCH 0
#define LV_USE_TEXTAREA 0
#define LV_USE_TABLE 0

#define LV_USE_ANIMIMG 0
#define LV_USE_CALENDAR 0
#define LV_USE_CHART 0
#define LV_USE_COLORWHEEL 0
#define LV_USE_IMGBTN 0
#define LV_USE_KEYBOARD 0
#define LV_USE_LED 0
#define LV_USE_LIST 0
#define LV_USE_MENU 0
#define LV_USE_METER 0
#define LV_USE_MSGBOX 0
#define LV_USE_SPAN 0
#define LV_USE_SPINBOX 0
#define LV_USE_SPINNER 0
#define LV_USE_TABVIEW 0
#define LV_USE_TILEVIEW 0
#define LV_USE_WIN 0

#define LV_USE_THEME_DEFAULT 0        /* every style is set explicitly in cyd_ui.h */
#define LV_USE_THEME_BASIC 0
#define LV_USE_THEME_MONO 0

#define LV_USE_FS_STDIO 0
#define LV_USE_FS_POSIX 0
#define LV_USE_FS_WIN32 0
#define LV_USE_FS_FATFS 0
#define LV_USE_PNG 0
#define LV_USE_BMP 0
#define LV_USE_SJPG 0
#define LV_USE_GIF 0
#define LV_USE_QRCODE 0
#define LV_USE_FREETYPE 0
#define LV_USE_RLOTTIE 0
#define LV_USE_FFMPEG 0
#define LV_USE_SNAPSHOT 0
#define LV_USE_MONKEY 0
#define LV_USE_GRIDNAV 0
#define LV_USE_FRAGMENT 0
#define LV_USE_IMGFONT 0
#define LV_USE_MSG 0
#define LV_USE_IME_PINYIN 0
#define LV_BUILD_EXAMPLES 0
#define LV_USE_DEMO_WIDGETS 0
#define LV_USE_DEMO_KEYPAD_AND_ENCODER 0
#define LV_USE_DEMO_BENCHMARK 0
#define LV_USE_DEMO_STRESS 0
#define LV_USE_DEMO_MUSIC 0

#endif /*LV_CONF_H*/
#endif /*End of "Content enable"*/
