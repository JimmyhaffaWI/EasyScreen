// "Rides along" (src/core/spotter_link.h): a device heard without a break for ~3 km at an in-car signal is ours.
// Build and run: test/spotter/run.sh
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <string>
#include <map>
#include <utility>
static uint32_t gNow = 0;
static uint32_t millis() { return gNow; }
struct Guard { Guard() {} };
#if !defined(__GLIBC__) || __GLIBC__ < 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ < 38)   // newer glibc has these
static size_t strlcpy(char* d, const char* s, size_t n) { size_t l = strlen(s); if (n) { size_t c = l < n - 1 ? l : n - 1; memcpy(d, s, c); d[c] = 0; } return l; }
static size_t strlcat(char* d, const char* s, size_t n) { size_t l = strlen(d); return l + strlcpy(d + l, s, n > l ? n - l : 0); }
#endif
static std::map<std::string, std::string> gNvs;        // Preferences stand-in
struct Preferences {
  std::string ns;
  bool begin(const char* n, bool) { ns = n; return true; }
  void end() {}
  size_t getString(const char* k, char* b, size_t n) { auto it = gNvs.find(ns + "/" + k); if (it == gNvs.end()) { if (n) b[0] = 0; return 0; } strlcpy(b, it->second.c_str(), n); return it->second.size(); }
  size_t putString(const char* k, const char* v) { gNvs[ns + "/" + k] = v; return strlen(v); }
};
struct Tel { bool hasSpeed = false; int speed = 0; };
static struct { bool connected = false; Tel tel; } g;
#include "../../src/core/spotter_link.h"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

// Drive at mph for secs, the Spotter repeating line every 10 s.
static void drive(int mph, int secs, const char* line) {
  g.connected = true; g.tel.hasSpeed = true; g.tel.speed = mph;
  for (int t = 0; t < secs * 5; t++) {           // relayPoll runs spotOdoTick every 200 ms
    gNow += 200; spotOdoTick();
    if (line && t % 50 == 0) spotLine(line);
  }
}
static bool rideOf(const char* id) {
  SpotState s; spotSnapshot(s);
  for (int i = 0; i < s.n; i++) if (!strcmp(s.hits[i].id, id)) return s.hits[i].ride;
  return false;
}

int main() {
  spotLine("I|0.1.2|Spotter|roof|25");
  // Our own car's Wi-Fi: strong, heard all along. 45 mph = 20 m/s: 3 km takes 150 s.
  const char* car = "H|w|02:11:22:33:44:55|F|60|60|-45|Cradlepoint (OUI)|IBR200-car";
  drive(45, 100, car);
  CHECK(!rideOf("02:11:22:33:44:55"));                 // 2 km: not yet
  drive(45, 60, car);
  CHECK(rideOf("02:11:22:33:44:55"));                  // 3.2 km: rides along
  { SpotState s; spotSnapshot(s); CHECK(spotShown(s) == 0); }
  CHECK(gNvs["spotride/ids"] == "02:11:22:33:44:55");  // remembered

  // A squad's Axon body cam (an alert) following us just as long: never hidden.
  const char* cam = "H|b|00:25:df:01:02:03|P|80|80|-40|Axon body cam (BWCDEVICE)|BWCDEVICE";
  drive(45, 200, cam);
  CHECK(!rideOf("00:25:df:01:02:03"));

  // A fleet router heard weakly the whole way (a work van ahead of us): not ours.
  const char* weak = "H|w|00:30:44:aa:bb:cc|F|60|60|-80|Cradlepoint (OUI)|IBR900";
  drive(45, 200, weak);
  CHECK(!rideOf("00:30:44:aa:bb:cc"));

  // Parked (speed 0) next to a strong router for 10 min: no distance, not ours.
  const char* park = "H|w|00:30:44:dd:ee:ff|F|60|60|-40|Cradlepoint (OUI)|IBR900";
  drive(0, 600, park);
  CHECK(!rideOf("00:30:44:dd:ee:ff"));

  // Heard in bursts with gaps over 30 s: each run starts over.
  const char* gappy = "H|w|00:30:44:12:12:12|F|60|60|-45|Cradlepoint (OUI)|x";
  for (int k = 0; k < 6; k++) { drive(45, 40, gappy); drive(45, 40, nullptr); }   // 40 s heard, 40 s silent (~0.8 km runs)
  CHECK(!rideOf("00:30:44:12:12:12"));

  // Our phone's Band 14 through a Pi box: +30 dB the whole way.
  const char* b14 = "H|r|sdr-band14_ul|L|50|50|-70|Band 14 uplink (FirstNet / AT&T)|+30 dB";
  drive(45, 160, b14);
  CHECK(rideOf("sdr-band14_ul"));

  // Next drive (power cycle): the car's Wi-Fi is quiet from its first line.
  delete gSpotP; gSpotP = nullptr; gRideLoaded = false; gRideN = 0;
  spotOdoTick();
  spotLine(car);
  CHECK(rideOf("02:11:22:33:44:55"));
  spotRideClear(); spotOdoTick();
  CHECK(!rideOf("02:11:22:33:44:55"));
  CHECK(gNvs["spotride/ids"] == "");

  printf(fails ? "%d FAILED\n" : "ride-along: all passed\n", fails);
  return fails ? 1 : 0;
}
