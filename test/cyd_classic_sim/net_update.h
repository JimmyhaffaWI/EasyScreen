// net_update.h - host stand-in for src/core/net_update.h (the Wi-Fi updater); the sim never opens the update page.
#pragma once
#include "Arduino.h"
namespace net {
typedef void (*Say)(const char*);
struct Manifest { String build, file, md5, sha256; uint32_t size = 0; };
static bool cancelled() { return false; }
static bool join(const char*, const char*, Say) { return false; }
static bool syncClock(Say,bool=false) { return false; }
static bool fetchManifest(Manifest&, int, Say, String&) { return false; }
static bool install(Manifest&, Say, void (*)(int), String&) { return false; }
}
