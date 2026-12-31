// Arduino.h - a tiny host stand-in so src/boards/cyd/cyd_ui.h and the core headers compile on a PC (see sim.cpp). Not used by any firmware build.
#pragma once
#include <stdint.h>
#ifdef __cplusplus
#include <cstdio>
#include <cstdarg>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <strings.h>

extern uint32_t simMs;
#endif
#ifdef __cplusplus
extern "C" {
#endif
uint32_t millis(void);
#ifdef __cplusplus
}
#endif
#ifdef __cplusplus
static inline void delay(uint32_t ms) { simMs += ms; }
static inline long map(long x, long a, long b, long c, long d) { return (x - a) * (d - c) / (b - a) + c; }
#define constrain(a, lo, hi) ((a) < (lo) ? (lo) : ((a) > (hi) ? (hi) : (a)))
#define LOW 0
#define HIGH 1
#define INPUT 0
#define OUTPUT 1
#define OUTPUT_OPEN_DRAIN 2
#define RTC_NOINIT_ATTR
#define IRAM_ATTR
extern int simBoot;
static inline int digitalRead(int pin) { return pin == 0 ? (simBoot ? LOW : HIGH) : HIGH; }
static inline void digitalWrite(int, int) {}
static inline void pinMode(int, int) {}
#define ADC_0db 0
struct SerialStub {
  template<class T> void print(const T&){}
  int printf(const char* f, ...) __attribute__((format(printf, 2, 3))) { va_list ap; va_start(ap, f); int n = vprintf(f, ap); va_end(ap); return n; }
  void println(const char* s = "") { puts(s); }
};
extern SerialStub Serial;
struct EspStub {
  void restart() {} uint32_t getFreeHeap() { return 123456; } uint32_t getMinFreeHeap() { return 100000; } uint32_t getMaxAllocHeap() { return 60000; }
};
extern EspStub ESP;
typedef int SemaphoreHandle_t;
#define portMAX_DELAY 0xFFFFFFFFu
static inline void xSemaphoreTake(SemaphoreHandle_t, uint32_t) {}
static inline void xSemaphoreGive(SemaphoreHandle_t) {}
static inline void ledcSetup(int, int, int) {}
static inline void ledcAttachPin(int, int) {}
static inline void ledcWrite(int, int) {}
static inline void delayMicroseconds(unsigned) {}
static inline int analogRead(int) { return 0; }
static inline void analogSetPinAttenuation(int,int){}
// Arduino String: just what the UI uses
class String {
 public:
  std::string s;
  String() {} String(const char* c) : s(c) {} String(const std::string& c) : s(c) {}
  const char* c_str() const { return s.c_str(); } size_t length() const { return s.size(); }
  String operator+(const char* o) const { return String(s + o); } String operator+(const String& o) const { return String(s + o.s); }
  String& operator+=(const char* o) { s += o; return *this; } bool operator==(const char* o) const { return s == o; }
  operator const char*() const { return s.c_str(); }
};
class Preferences {
 public:
  std::map<std::string, std::string> m;
  uint8_t getUChar(const char* k, uint8_t d) { auto i = m.find(k); return i == m.end() ? d : (uint8_t)i->second[0]; }
  void putUChar(const char* k, uint8_t v) { m[k] = std::string(1, (char)v); }
  void putBool(const char* k, bool v) { putUChar(k, v); }
  String getString(const char* k, const char* d = "") { auto i = m.find(k); return i == m.end() ? String(d) : String(i->second); }
  size_t putString(const char* k, const char* v) { m[k] = v; return strlen(v); } size_t putString(const char* k, const String& v) { m[k] = v.s; return v.s.size(); }
  bool begin(const char*, bool = false) { return true; } void end() {}
  bool isKey(const char* k) { return m.count(k) != 0; }
  int getInt(const char* k, int d) { auto i = m.find(k); return i == m.end() ? d : (int)i->second[0]; } void putInt(const char* k, int v) { m[k] = std::string(1, (char)v); }
  bool getBool(const char* k, bool d) { return getUChar(k, d) != 0; }
  size_t getBytes(const char* k, void* b, size_t n) { auto i = m.find(k); if (i == m.end()) return 0; n = std::min(n, i->second.size()); memcpy(b, i->second.data(), n); return n; }
  size_t putBytes(const char* k, const void* b, size_t n) { m[k] = std::string((const char*)b, n); return n; }
  size_t getString(const char* k, char* b, size_t n) { auto i = m.find(k); if (!n) return 0; if (i == m.end()) { b[0] = 0; return 0; } size_t c = std::min(n - 1, i->second.size()); memcpy(b, i->second.data(), c); b[c] = 0; return c; }
};
#endif

#ifdef __cplusplus
// WiFi: the UI only reaches these from menu pages the sim never opens; they exist so the headers compile
#define WIFI_STA 1
#define WIFI_OFF 0
struct WiFiStub { void mode(int) {} int RSSI(int = 0) { return 0; } String SSID(int = 0) { return String(""); } int scanNetworks(bool = false, bool = false) { return 0; }
  void scanDelete() {} int encryptionType(int) { return 0; } void disconnect(bool = false, bool = false) {} };
static WiFiStub WiFi;
#define WIFI_AUTH_OPEN 0
// FreeRTOS task and reset-reason calls of the Software Update page (never reached by the sim)
typedef void* TaskHandle_t; typedef void (*TaskFunction_t)(void*);
#define pdPASS 1
static inline void vTaskDelete(TaskHandle_t) {}
static inline int xTaskCreatePinnedToCore(TaskFunction_t, const char*, unsigned, void*, int, TaskHandle_t*, int) { return pdPASS; }
enum { ESP_RST_SW, ESP_RST_PANIC, ESP_RST_INT_WDT, ESP_RST_TASK_WDT, ESP_RST_WDT, ESP_RST_BROWNOUT, ESP_RST_DEEPSLEEP, ESP_RST_POWERON };
static inline int esp_reset_reason() { return ESP_RST_POWERON; }
#endif
