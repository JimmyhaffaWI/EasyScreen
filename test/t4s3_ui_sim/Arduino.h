// Arduino.h - a tiny host stand-in so src/boards/t4s3/t4s3_ui.h compiles on a PC (see sim.cpp). Not used by any firmware build.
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
#define LOW 0
#define HIGH 1
#define INPUT 0
#define OUTPUT 1
extern int simBoot;
static inline int digitalRead(int pin) { return pin == 0 ? (simBoot ? LOW : HIGH) : HIGH; }
#define MALLOC_CAP_SPIRAM 0
static inline void* heap_caps_malloc(size_t n, int) { return malloc(n); }
struct SerialStub {
  void flush() {}
  int printf(const char* f, ...) __attribute__((format(printf, 2, 3))) { va_list ap; va_start(ap, f); int n = vprintf(f, ap); va_end(ap); return n; }
  void println(const char* s = "") { puts(s); }
};
extern SerialStub Serial;
struct EspStub {
  uint32_t getFreeHeap() { return 123456; } uint32_t getMinFreeHeap() { return 100000; }
  uint32_t getFreePsram() { return 7000000; }
};
extern EspStub ESP;
class String {
  std::string s;
 public:
  String(const char* c = "") : s(c) {}
  String operator+(const char* c) const { String r(*this); r.s += c; return r; }
  const char* c_str() const { return s.c_str(); }
};
class Preferences {
 public:
  std::map<std::string, std::string> m;
  uint8_t getUChar(const char* k, uint8_t d) { auto i = m.find(k); return i == m.end() ? d : (uint8_t)i->second[0]; }
  void putUChar(const char* k, uint8_t v) { m[k] = std::string(1, (char)v); }
  bool getBool(const char* k, bool d) { return getUChar(k, d) != 0; }
  void putBool(const char* k, bool v) { putUChar(k, v); }
  size_t getBytes(const char* k, void* b, size_t n) { auto i = m.find(k); if (i == m.end()) return 0; n = std::min(n, i->second.size()); memcpy(b, i->second.data(), n); return n; }
  size_t putBytes(const char* k, const void* b, size_t n) { m[k] = std::string((const char*)b, n); return n; }
  String getString(const char* k, const char* d = "") { auto i = m.find(k); return String(i == m.end() ? d : i->second.c_str()); }
  size_t putString(const char* k, const char* v) { m[k] = v; return strlen(v); }
  bool begin(const char*, bool = false) { return true; } void end() {}
  size_t getString(const char* k, char* b, size_t n) { auto i = m.find(k); if (!n) return 0; if (i == m.end()) { b[0] = 0; return 0; } size_t c = std::min(n - 1, i->second.size()); memcpy(b, i->second.data(), c); b[c] = 0; return c; }
};
#endif
