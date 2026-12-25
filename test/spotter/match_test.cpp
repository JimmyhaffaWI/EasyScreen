// Host test of the Spotter's matcher (src/spotter/spotter_match.h). Build and run: test/spotter/run.sh
#include "../../src/spotter/spotter_match.h"
#include <assert.h>
#include <vector>
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
static SpotResult ble(std::vector<uint8_t> p, std::vector<uint8_t> addr /*display order*/, int type) {
  uint8_t le[6]; for (int i = 0; i < 6; i++) le[i] = addr[5 - i];
  static std::vector<uint8_t> keep; keep = p;
  SpotAdv a; spotParseAdv(keep.data(), keep.size(), le, type, a);
  return spotMatchBle(a);
}
static std::vector<uint8_t> adName(const char* n) { std::vector<uint8_t> v = {(uint8_t)(strlen(n) + 1), 0x09}; for (const char* c = n; *c; c++) v.push_back(*c); return v; }
int main() {
  // 1. Axon OUI 00:25:df on a public address: alerts (rule weight 70), police.
  SpotResult r = ble({0x02, 0x01, 0x06}, {0x00, 0x25, 0xdf, 0x11, 0x22, 0x33}, 0);
  CHECK(r.alert() && r.cat == SC_POLICE);
  // ... the same prefix on a resolvable private address means nothing.
  r = ble({0x02, 0x01, 0x06}, {0x40, 0x25, 0xdf, 0x11, 0x22, 0x33}, 1);
  CHECK(!r.listed());
  // 2. BWCDEVICE tag, reversed inside a 128-bit UUID, random address: alerts at 80.
  std::vector<uint8_t> p = {0x11, 0x07}; const char* tag = "ECIVEDCWB"; for (int i = 0; i < 16; i++) p.push_back(i < 9 ? tag[i] : 0x00);
  r = ble(p, {0x5a, 0x11, 0x22, 0x33, 0x44, 0x55}, 1);
  CHECK(r.alert() && r.best == 80 && r.cat == SC_POLICE);
  // 3. TASER company ID 0x034D from a real Axon device: alerts. From an IDO watch (own address in the payload + "ID205"): nothing.
  r = ble({0x05, 0xFF, 0x4D, 0x03, 0x01, 0x02}, {0x5a, 0x11, 0x22, 0x33, 0x44, 0x55}, 1);
  CHECK(r.alert());
  std::vector<uint8_t> w = {0x09, 0xFF, 0x4D, 0x03, 0xF4, 0xFD, 0x16, 0x01, 0x02, 0x03};
  std::vector<uint8_t> nm = adName("ID205"); w.insert(w.end(), nm.begin(), nm.end());
  r = ble(w, {0xF4, 0xFD, 0x16, 0x01, 0x02, 0x03}, 1);
  CHECK(!r.alert());
  // 4. Fleet router OUI (Cradlepoint 00:30:44) on Wi-Fi: alerts alone so it can be marked.
  uint8_t b1[6] = {0x00, 0x30, 0x44, 0x01, 0x02, 0x03};
  r = spotMatchWifi(b1, "");
  CHECK(r.alert() && r.best == 70 && r.cat == SC_FLEET);
  uint8_t mo[6] = {0x00, 0x04, 0x7d, 0x01, 0x02, 0x03};
  r = spotMatchWifi(mo, "");
  CHECK(r.alert() && r.cat == SC_POLICE);
  uint8_t pv[6] = {0x9c, 0x83, 0xbf, 0x01, 0x02, 0x03};
  r = spotMatchWifi(pv, "");
  CHECK(r.alert() && r.cat == SC_POLICE);
  // 5. Axon body cam pairing hotspot "AB3-1234": Wi-Fi SSID rule, 80.
  uint8_t b2[6] = {0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc};
  r = spotMatchWifi(b2, "AB3-1234");
  CHECK(r.alert() && r.cat == SC_POLICE);
  // 6. Flock "Penguin-0123456789": road camera, alerts. A plain phone name: nothing.
  r = ble(adName("Penguin-0123456789"), {0x5a, 1, 2, 3, 4, 5}, 1);
  CHECK(r.alert() && r.cat == SC_ROAD);
  r = ble(adName("Jimmy's iPhone"), {0x5a, 1, 2, 3, 4, 5}, 1);
  CHECK(r.score == 0);
  // 7. Axon Signal: fe6c service data with a serial alerts; AxonCadabra's replay does not.
  std::vector<uint8_t> sd = {0x0D, 0x16, 0x6C, 0xFE}; const char* ser = "X12345AB9X"; for (int i = 0; i < 10; i++) sd.push_back(ser[i]);
  r = ble(sd, {0x5a, 1, 2, 3, 4, 5}, 1);
  CHECK(r.alert() && r.cat == SC_POLICE);
  std::vector<uint8_t> cad = {0x0C, 0x16, 0x6C, 0xFE}; const char* cs = "X87002FP4"; for (int i = 0; i < 9; i++) cad.push_back(cs[i]);
  r = ble(cad, {0x5a, 1, 2, 3, 4, 5}, 1);
  CHECK(!r.alert());
  // 8. Re-sighting: a stronger identifying signal replaces a label made of weak hints, even with a lower total.
  SpotResult seen, later;
  seen.add(45, SC_FLEET, "maker id"); seen.add(30, SC_FLEET, "prefix");
  later.add(70, SC_POLICE, "police name");
  CHECK(spotMerge(seen, later) && seen.alert() && seen.cat == SC_POLICE && seen.score == 75);
  SpotResult weak; weak.add(30, SC_FLEET, "prefix");
  CHECK(!spotMerge(seen, weak) && seen.cat == SC_POLICE && seen.best == 70 && seen.score == 75);
  printf("%d signatures, %s\n", SPOT_SIG_N, fails ? "FAILED" : "all passed");
  return fails ? 1 : 0;
}
