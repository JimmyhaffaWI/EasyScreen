// Host test for src/core/escort_protocol.h:  g++ -std=c++17 -Isrc/core test/esc_test.cpp -o /tmp/esc_test && /tmp/esc_test
#include <cstdio>
#include "escort_protocol.h"
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
static std::vector<esc::Packet> feedAll(esc::Parser& ps, const std::vector<uint8_t>& b) {
  std::vector<esc::Packet> o; esc::Packet p; for (uint8_t x : b) if (ps.feed(x, p)) o.push_back(p); return o;
}
int main() {
  using namespace esc;
  // framing: the examples from the protocol notes
  { auto b = build(RQ_COMM_INIT, (const uint8_t[]){0x16}, 1); CHECK(b.size() == 4 && b[0] == 0xF5 && b[1] == 2 && b[2] == 0xC0 && b[3] == 0x16); }
  { auto b = buildMute(true); CHECK(b == (std::vector<uint8_t>{0xF5, 2, 0x9E, 1})); }
  { Parser ps; auto r = feedAll(ps, {0xF5, 0x03, 0x8A, 0x01, 0x05}); CHECK(r.size() == 1 && r[0].cmd == 0x8A && r[0].data.size() == 2 && r[0].data[1] == 5);
    int n = 0, last = -1; eachSetting(r[0], [&](uint8_t s, uint8_t v) { n++; last = s * 256 + v; }); CHECK(n == 1 && last == 0x0105); }
  { Parser ps; auto r = feedAll(ps, {0xF5, 0x02, 0x99, 0x0B}); CHECK(r.size() == 1 && r[0].cmd == 0x99 && r[0].data[0] == 0x0B); }   // status example
  { Parser ps; auto r = feedAll(ps, {0xF5, 0x09, 0x95, 0x00, 'M', 'a', 'x', ' ', '3', '6', '0'}); int fb = -1; CHECK(r.size() == 1 && modelName(r[0], &fb) == "Max 360" && fb == 0); }
  // Cobra RAD 490i sends family byte 0x00 (same as Escort), RAD 700i sends 0x03 -- the byte does not identify the brand
  { Parser ps; auto r = feedAll(ps, {0xF5, 0x09, 0x95, 0x03, 'R', 'A', 'D', ' ', '7', '0', '0'}); int fb = -1; CHECK(r.size() == 1 && modelName(r[0], &fb) == "RAD 700" && fb == 3); }

  // Alert decode (verified sample records from vortexopenclaw/radar-detector-protocols)
  { Parser ps; auto r = feedAll(ps, {0xF5, 0x05, 0x82, 0x74, 0x0E, 0x32, 0x1E}); CHECK(r.size() == 1);
    auto av = alerts(r[0]); CHECK(av.size() == 1);
    const Alert& a = av[0]; CHECK(a.band == BAND_KA && a.freqMHz == 34676 && a.strength == 30 && a.dir == DIR_NONE && !a.longForm && !a.suppressed); }
  { Parser ps; auto r = feedAll(ps, {0xF5, 0x05, 0x82, 0x57, 0x3C, 0x29, 0x1F}); auto a = alerts(r[0])[0];   // Max 4 K 24.151 GHz
    CHECK(a.band == BAND_K && a.freqMHz == 24151 && a.strength == 31); }
  { Parser ps; auto r = feedAll(ps, {0xF5, 0x05, 0x82, 0x00, 0x01, 0x38, 0x06}); auto a = alerts(r[0])[0];   // Cobra laser, 128 pps
    CHECK(a.band == BAND_LASER && a.freqMHz == 0 && a.laserField == 128 && a.strength == 6); }
  { Parser ps; auto r = feedAll(ps, {0xF5, 0x06, 0xA9, 0x2C, 0x08, 0x32, 0x23, 0x00}); auto a = alerts(r[0])[0];  // MKII Ka front arrow, strength in r3
    CHECK(a.band == BAND_KA && a.longForm && a.dir == DIR_FRONT && a.frontStr == 3 && a.rearStr == 0 && a.strength == 3); }
  { Parser ps; auto r = feedAll(ps, {0xF5, 0x06, 0xA9, 0x67, 0x07, 0x32, 0x40, 0x17}); auto a = alerts(r[0])[0];  // MKII Ka rear arrow, strength in r4
    CHECK(a.band == BAND_KA && a.dir == DIR_REAR && a.frontStr == 0 && a.rearStr == 0x17 && a.strength == 0x17); }
  { Parser ps; auto r = feedAll(ps, {0xF5, 0x0B, 0xA9, 0x02, 0x00, 0x38, 0x5F, 0x20, 0x72, 0x14, 0x32, 0x28, 0x00}); // Redline laser + Ka in one frame
    auto av = alerts(r[0]); CHECK(av.size() == 2 && av[0].band == BAND_LASER && av[1].band == BAND_KA && av[1].freqMHz == 35442); }
  { Parser ps; auto r = feedAll(ps, {0xF5, 0x01, 0x82}); CHECK(r.size() == 1 && isAllClear(r[0]) && alerts(r[0]).empty()); }   // all clear
  // band-byte bit 5: a locked-out/suppressed K record (0x09) vs a live one (0x29)
  { AlertRaw sup{{0x59, 0x3C, 0x09, 0x1E, 0}, 4}, live{{0x59, 0x3C, 0x29, 0x1E, 0}, 4};
    CHECK(decodeAlert(sup).band == BAND_K && decodeAlert(sup).suppressed && !decodeAlert(live).suppressed); }
  CHECK(!strcmp(bandName(BAND_KA), "Ka") && !strcmp(bandName(BAND_K), "K") && !strcmp(bandName(BAND_LASER), "Laser"));
  // stream handling: junk before, two packets in one go, one split in two, a bad length, a bad command byte
  { Parser ps; auto r = feedAll(ps, {0x00, 0x7F, 0xF5, 2, 0x9E, 1, 0xF5, 2, 0x99, 0x03});
    CHECK(r.size() == 2 && r[0].cmd == 0x9E && r[1].cmd == 0x99); }
  { Parser ps; auto a = feedAll(ps, {0xF5, 3, 0x8A, 1}); auto b = feedAll(ps, {5}); CHECK(a.empty() && b.size() == 1); }
  { Parser ps; auto r = feedAll(ps, {0xF5, 0, 0xF5, 2, 0x9E, 0}); CHECK(r.size() == 1 && r[0].cmd == 0x9E); }          // len 0 -> resync at the next F5
  { Parser ps; auto r = feedAll(ps, {0xF5, 3, 0x12, 0xF5, 2, 0x9E, 1}); CHECK(r.size() == 1 && r[0].cmd == 0x9E); }   // command without bit 7
  { Parser ps; auto r = feedAll(ps, {0xF5, 9, 0x82, 1, 2, 0xF5, 2, 0x9E, 1}); CHECK(r.size() == 0 || r.back().cmd != 0x82); }  // a truncated packet never comes out as itself
  // alert records
  { Packet p; p.cmd = RS_ALERTS; p.data = {1, 2, 3, 4, 5, 6, 7, 8}; auto a = alertRecords(p); CHECK(a.size() == 2 && a[1].b[0] == 5 && a[0].n == 4);
    p.cmd = RS_ALERTS_FR; p.data.assign(10, 9); CHECK(alertRecords(p).size() == 2); p.data.assign(4, 9); CHECK(alertRecords(p).empty()); }
  // 7-bit packing: every byte keeps bit 7 clear and the value round-trips, for all bit patterns tried
  for (uint64_t s = 1; s; s = s * 6364136223846793005ULL + 1442695040888963407ULL) {
    static int n = 0; if (++n > 20000) break;
    Pair v{(uint32_t)s, (uint32_t)(s >> 32)}; uint8_t b[10]; pack10(v, b);
    bool clean = true; for (int k = 0; k < 10; k++) if (b[k] & 0x80) clean = false;
    Pair w = unpack10(b); CHECK(clean && w.v0 == v.v0 && w.v1 == v.v1); if (fails) break;
  }
  { Pair v{0xFFFFFFFFu, 0xFFFFFFFFu}; uint8_t b[10]; pack10(v, b); CHECK(b[9] == 1 && b[4] == 0x7F && b[0] == 0x7F); }   // layout spot check
  // XTEA: decrypt undoes encrypt for both key sets
  for (int ble = 0; ble < 2; ble++) { const uint32_t* k = ble ? KEYS_BLE : KEYS_BT; Pair v{0x01234567u, 0x89ABCDEFu}; Pair e = xtea(v, k), d = xteaDecrypt(e, k);
    CHECK(d.v0 == v.v0 && d.v1 == v.v1 && (e.v0 != v.v0 || e.v1 != v.v1)); }
  // login: our side against a pretend detector that holds the same key
  for (int ble = 0; ble < 2; ble++) {
    Login me(ble);
    const uint32_t* dk = ble ? KEYS_BLE : KEYS_BT;
    // detector challenges us; we answer; the detector checks
    Pair chal{0x1234ABCDu & 0x7FFFFFFF, 0x0F0E0D0Cu & 0x7FFFFFFF}; uint8_t cb[10]; pack10(chal, cb);
    Packet req; req.cmd = RS_LOGIN_REQUEST; req.data.assign(cb, cb + 10);
    auto ans = me.answer(req); CHECK(ans.size() == 13 && ans[0] == SOP && ans[1] == 11 && ans[2] == RQ_LOGIN_ANSWER);
    Pair got = unpack10(&ans[3]), want = xtea(chal, dk); CHECK(got.v0 == want.v0 && got.v1 == want.v1);
    // we challenge the detector; it answers with the same key
    auto rq = me.request(0xDEADBEEF, 0xCAFEF00D); CHECK(rq.size() == 13 && rq[2] == RQ_LOGIN);
    Pair theirs = unpack10(&rq[3]); uint8_t ab[10]; pack10(xtea(theirs, dk), ab);
    Packet good; good.cmd = RS_LOGIN_ANSWER; good.data.assign(ab, ab + 10); CHECK(me.verify(good));
    Packet bad = good; bad.data[2] ^= 1; CHECK(!me.verify(bad));
    Login fresh(ble); CHECK(!fresh.verify(good));                                    // never asked, so nothing to trust
    CHECK(me.answer(Packet{RS_LOGIN_REQUEST, {1, 2, 3}}).empty());                  // short challenge: no answer
  }
  CHECK(nameLooksEscort("MAX 360c") && nameLooksEscort("Redline 360c") && nameLooksEscort("ESCORT Live") && !nameLooksEscort("R8W") && !nameLooksEscort("DS1"));
  CHECK(nameLooksCobra("Cobra RAD 480i") && nameLooksCobra("DualPro 360") && nameLooksCobra("Road Scout") && !nameLooksCobra("R8W") && !nameLooksCobra("MAX 360c"));
  // GATT ids: well-formed 128-bit UUID strings, the Escort characteristics share the service base, TX and RX differ by one nibble
  { auto wellFormed = [](const char* u) { if (strlen(u) != 36) return false; for (int i = 0; i < 36; i++) { char c = u[i];
      if (i == 8 || i == 13 || i == 18 || i == 23) { if (c != '-') return false; } else if (!isxdigit((unsigned char)c)) return false; } return true; };
    CHECK(wellFormed(uuid::ESCORT_SERVICE) && wellFormed(uuid::ESCORT_LIVE_TX) && wellFormed(uuid::ESCORT_LIVE_RX) && wellFormed(uuid::COBRA_IRADAR_SERVICE));
    CHECK(!strcmp(uuid::ESCORT_SERVICE + 8, uuid::ESCORT_LIVE_TX + 8) && !strcmp(uuid::ESCORT_LIVE_TX + 8, uuid::ESCORT_LIVE_RX + 8));   // same base after the first group
    CHECK(strcmp(uuid::ESCORT_LIVE_TX, uuid::ESCORT_LIVE_RX) && strcmp(uuid::ESCORT_SERVICE, uuid::ESCORT_LIVE_TX));
    CHECK(uuid::DEVICE_INFO_SERVICE == 0x180A && uuid::DI_MODEL == 0x2A24 && uuid::CCCD == 0x2902); }
  // Cobra RAD 490i settings/marker map (0.7.1): command ids distinct, marker builder frames correctly, bit values as published
  CHECK(RQ_MARKER_SET == 0x93 && RS_MARKERS == 0x97 && RS_BAND_MASK == 0x8F && RS_MARKER_MASK == 0x9B);
  CHECK(cobra::CST_DETAIL == 0x24 && cobra::CST_K_LOW_BAND == 0x2B && cobra::CST_CAUTION_AREA == 0x2C && cobra::CST_OVER_SPEED == 0x14);
  CHECK(cobra::MK_RED_LIGHT_CAM == 0x01 && cobra::MK_SPEED_CAM == 0x02 && cobra::MK_SPEED_TRAP == 0x08);        // bits 0,1,3
  CHECK((cobra::MK_RED_LIGHT_CAM | cobra::MK_SPEED_CAM | cobra::MK_SPEED_TRAP) == 0x0B);                        // == the 9B supported mask
  CHECK(cobra::BB_K == 0x02 && cobra::BB_KA_SUPERWIDE == 0x04);                                                // b0 bit1 is K, not Ka
  { auto m = buildMarkerSet(0x1B);          // echo every bit back incl. the undocumented bit 4; speed-trap off -> clear only its bit
    CHECK(m.size() == 5 && m[0] == SOP && m[1] == 3 && m[2] == RQ_MARKER_SET && m[3] == 0x1B && m[4] == 0x00);
    auto off = buildMarkerSet(0x1B & (uint8_t)~cobra::MK_SPEED_TRAP); CHECK(off[3] == 0x13); }
  printf(fails ? "%d FAILED\n" : "all escort tests passed\n", fails);
  return fails != 0;
}
