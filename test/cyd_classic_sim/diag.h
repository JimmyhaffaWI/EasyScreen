// diag.h - host stand-in for src/core/diag.h (event log, Wi-Fi log page, counters): only what the screens read.
#pragma once
#include "Arduino.h"
#ifndef portENTER_CRITICAL
#define portENTER_CRITICAL(m) (void)(m)
#define portEXIT_CRITICAL(m) (void)(m)
#endif
namespace dg {
static bool wifiOn = false; static char staIp[20] = ""; static char apPass[16] = "simpass1"; static uint32_t seq = 0; static uint16_t rBoot = 3;
struct Counters { uint32_t detConnects = 4, detDrops = 1; } C;
static void (*updDraw)(int) = nullptr;
static void log(const char* fmt, ...) { (void)fmt; }
static void restartWhy(const char*, bool = false) {}
static int mux = 0;                                   // core.h guards its diag lines with it (portENTER_CRITICAL)
static void wifiStart(Preferences&) {} static void wifiStop() {}
static int lineCount() { return 3; }
static bool line(int i, char* b, size_t n, bool) { const char* t[3] = {"[ble] connected", "[ble] subscribed alerts", "[relay] phone connected"}; strlcpy(b, t[i], n); return true; }
}
