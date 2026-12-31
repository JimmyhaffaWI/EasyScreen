// Host test for the Escort alert decoding in src/core/escort_protocol.h (records -> r8::Alert).
//   c++ -std=c++17 -Isrc/core test/esc_alert_test.cpp -o $TMPDIR/esc_alert_test && $TMPDIR/esc_alert_test
// The vectors are the public examples (a MAX 360 serial-link log on the Arduino forum, the qoq/esclib status examples,
// AGPL-3.0, LICENSES/AGPL-3.0.txt).
// None of them is from our own detectors yet: replace / extend with real captures once the REDLINE or MAXcam has paired.
#include <cmath>
#include <cstdio>
#include "r8_protocol.h"
#include "escort_protocol.h"
#include "uniden_settings.h"
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
static std::vector<esc::Packet> feed(const std::vector<uint8_t>& b) {
  esc::Parser ps; esc::Packet p; std::vector<esc::Packet> o; for (uint8_t x : b) if (ps.feed(x, p)) o.push_back(p); return o;
}
int main() {
  using namespace esc;
  // laser, as logged from a MAX 360: F5 06 A9 00 00 38 5F 20 -> LASER, full strength, no arrow (laser never gets one)
  { auto r = feed({0xF5, 0x06, 0xA9, 0x00, 0x00, 0x38, 0x5F, 0x20}); r8::AlertSnapshot s;
    CHECK(r.size() == 1 && alertsFrom(r[0], s) && s.alerts.size() == 1);
    CHECK(s.alerts[0].band == "LASER" && s.alerts[0].dir == 'N' && s.alerts[0].strength == 8 && !s.alerts[0].hasFreq); }   // laser: no frequency
  // status reply with an alert table inside: 0B A9 07 3C 29 23 00 -> K, front, strength 3/31
  { auto r = feed({0xF5, 0x08, 0x99, 0x0B, 0xA9, 0x07, 0x3C, 0x29, 0x23, 0x00}); r8::AlertSnapshot s;
    CHECK(r.size() == 1 && alertsFrom(r[0], s) && s.alerts.size() == 1);
    CHECK(s.alerts[0].band == "K" && s.alerts[0].dir == 'F' && s.alerts[0].strength == 1 && s.alerts[0].freqStr == "0x073c");
    CHECK(s.alerts[0].hasFreq && fabsf(s.alerts[0].freqGhz - 24.071f) < 0.0005f); }
  // F5 06 A9 09 3C 29 3E 00: K, front, strength 30/31
  { auto r = feed({0xF5, 0x06, 0xA9, 0x09, 0x3C, 0x29, 0x3E, 0x00}); r8::AlertSnapshot s;
    CHECK(alertsFrom(r[0], s) && s.alerts[0].band == "K" && s.alerts[0].dir == 'F' && s.alerts[0].strength == 7 && fabsf(s.alerts[0].freqGhz - 24.073f) < 0.0005f); }
  // status with X and no direction: 0B A9 2F 52 00 00 08
  { auto r = feed({0xF5, 0x08, 0x99, 0x0B, 0xA9, 0x2F, 0x52, 0x00, 0x00, 0x08}); r8::AlertSnapshot s;
    CHECK(alertsFrom(r[0], s) && s.alerts.size() == 1 && s.alerts[0].band == "X" && s.alerts[0].dir == 'N' && s.alerts[0].strength == 1 && fabsf(s.alerts[0].freqGhz - 10.543f) < 0.0005f); }
  // live from our MAXcam 360c on the bench (2026-12-13): F5 05 82 5A 0E 32 06, then F5 01 82 (all clear) 7 s later
  { auto r = feed({0xF5, 0x05, 0x82, 0x5A, 0x0E, 0x32, 0x06, 0xF5, 0x01, 0x82}); r8::AlertSnapshot s, c;
    CHECK(r.size() == 2 && alertsFrom(r[0], s) && s.alerts.size() == 1 && s.alerts[0].band == "KA" && s.alerts[0].dir == 'N' &&
          s.alerts[0].strength == 2 && s.alerts[0].hasFreq && fabsf(s.alerts[0].freqGhz - 34.650f) < 0.0005f);
    CHECK(alertsFrom(r[1], c) && c.alerts.empty()); }
  // a frequency outside the band's range is not shown
  { auto r = feed({0xF5, 0x06, 0xA9, 0x7F, 0x7F, 0x08, 0x30, 0x00}); r8::AlertSnapshot s; CHECK(alertsFrom(r[0], s) && s.alerts[0].band == "K" && !s.alerts[0].hasFreq); }
  // Sample records published with the Escort / Cobra protocol notes (radar-detector-protocols), on our decoder
  { auto r = feed({0xF5, 0x05, 0x82, 0x74, 0x0E, 0x32, 0x1E}); r8::AlertSnapshot s;            // Ka 34.676, strength 30/31
    CHECK(alertsFrom(r[0], s) && s.alerts.size() == 1 && s.alerts[0].band == "KA" && s.alerts[0].dir == 'N' && s.alerts[0].strength == 7 &&
          fabsf(s.alerts[0].freqGhz - 34.676f) < 0.0005f); }
  { auto r = feed({0xF5, 0x05, 0x82, 0x57, 0x3C, 0x29, 0x1F}); r8::AlertSnapshot s;            // Max 4: K 24.151, strength 31/31
    CHECK(alertsFrom(r[0], s) && s.alerts[0].band == "K" && s.alerts[0].strength == 8 && fabsf(s.alerts[0].freqGhz - 24.151f) < 0.0005f); }
  { auto r = feed({0xF5, 0x05, 0x82, 0x00, 0x01, 0x38, 0x06}); r8::AlertSnapshot s;            // Cobra laser, 128 pps
    CHECK(alertsFrom(r[0], s) && s.alerts[0].band == "LASER" && !s.alerts[0].hasFreq && s.alerts[0].laserRate == 128 && s.alerts[0].dir == 'N'); }
  { auto r = feed({0xF5, 0x06, 0xA9, 0x2C, 0x08, 0x32, 0x23, 0x00}); r8::AlertSnapshot s;      // Max 360c MKII: Ka, front arrow
    CHECK(alertsFrom(r[0], s) && s.alerts[0].band == "KA" && s.alerts[0].dir == 'F' && s.alerts[0].strength == 1); }
  { auto r = feed({0xF5, 0x06, 0xA9, 0x67, 0x07, 0x32, 0x40, 0x17}); r8::AlertSnapshot s;      // Max 360c MKII: Ka, rear arrow
    CHECK(alertsFrom(r[0], s) && s.alerts[0].band == "KA" && s.alerts[0].dir == 'R'); }
  { auto r = feed({0xF5, 0x0B, 0xA9, 0x02, 0x00, 0x38, 0x5F, 0x20, 0x72, 0x14, 0x32, 0x28, 0x00}); r8::AlertSnapshot s;   // Redline: laser + Ka
    CHECK(alertsFrom(r[0], s) && s.alerts.size() == 2 && s.alerts[0].band == "LASER" && s.alerts[1].band == "KA" &&
          fabsf(s.alerts[1].freqGhz - 35.442f) < 0.0005f); }
  { auto r = feed({0xF5, 0x05, 0x82, 0x59, 0x3C, 0x09, 0x1E, 0xF5, 0x05, 0x82, 0x59, 0x3C, 0x29, 0x1E}); r8::AlertSnapshot a, b;   // K locked out, then live
    CHECK(r.size() == 2 && alertsFrom(r[0], a) && alertsFrom(r[1], b) && a.alerts[0].lockedOut && !b.alerts[0].lockedOut); }
  // all clear: an empty alert table, and a status reply "0B A9" with no records
  { auto r = feed({0xF5, 0x01, 0xA9}); r8::AlertSnapshot s; s.alerts.resize(2);
    CHECK(r.size() == 1 && alertsFrom(r[0], s) && s.alerts.empty() && s.ok); }
  { auto r = feed({0xF5, 0x03, 0x99, 0x0B, 0xA9}); r8::AlertSnapshot s; CHECK(alertsFrom(r[0], s) && s.alerts.empty()); }
  // a plain status reply carries no table: the caller keeps what it shows
  { auto r = feed({0xF5, 0x02, 0x99, 0x0B}); r8::AlertSnapshot s; s.alerts.resize(1); CHECK(!alertsFrom(r[0], s) && s.alerts.size() == 1); }
  // several alerts in one packet (Ka front strong + K side weak), and the band tables
  { auto r = feed({0xF5, 0x0B, 0xA9, 0x10, 0x20, 0x10, 0x3F, 0x00, 0x08, 0x00, 0x08, 0x62, 0x01}); r8::AlertSnapshot s;
    CHECK(alertsFrom(r[0], s) && s.alerts.size() == 2 && s.alerts[0].band == "KA" && s.alerts[0].dir == 'F' && s.alerts[0].strength == 8 &&
          s.alerts[1].band == "K" && s.alerts[1].dir == 'S' && s.alerts[1].strength == 1); }
  CHECK(std::string(bandName(0x04)) == "KU" && std::string(bandName(0x14)) == "KA POP" && std::string(bandName(0x1C)) == "STRELKA");
  CHECK(std::string(bandName(0x40)) == "MRCD" && std::string(bandName(0x44)) == "MRCT" && std::string(bandName(0x48)) == "GATSO" &&
        std::string(bandName(0x4C)) == "VG2" && std::string(bandName(0x50)) == "ROBOT" && bandName(0x0C) == nullptr && bandName(0x54) == nullptr);
  // an unknown band code makes the snapshot "not ok" (logged) but still shows, by its raw code, with no frequency
  { auto r = feed({0xF5, 0x0B, 0xA9, 0, 0, 0x0C, 0x30, 0, 0, 0, 0x10, 0x30, 0}); r8::AlertSnapshot s;
    CHECK(alertsFrom(r[0], s) && !s.ok && s.alerts.size() == 2 && s.alerts[0].band == "0x0C" && !s.alerts[0].hasFreq && s.alerts[1].band == "KA"); }
  // photo radar: band byte bit 6 = second table. MRCD front, Gatso rear, MRCT, Robot, and the unnamed codes 0x54..0x5C
  { auto r = feed({0xF5, 0x10, 0xA9, 0x5A, 0x3C, 0x40, 0x3A, 0x00,  0x3D, 0x3C, 0x48, 0x50, 0x00,  0x60, 0x3C, 0x44, 0x08, 0x00}); r8::AlertSnapshot s;
    CHECK(alertsFrom(r[0], s) && s.ok && s.alerts.size() == 3);
    CHECK(s.alerts[0].band == "MRCD" && s.alerts[0].dir == 'F' && s.alerts[0].hasFreq && fabsf(s.alerts[0].freqGhz - 24.154f) < 0.0005f);
    CHECK(s.alerts[1].band == "GATSO" && s.alerts[1].dir == 'R' && fabsf(s.alerts[1].freqGhz - 24.125f) < 0.0005f && r8::bandLabel(s.alerts[1].band) == "GATSO");
    CHECK(s.alerts[2].band == "MRCT" && s.alerts[2].dir == 'N');
    CHECK(r8::bandGroup("MRCD") == r8::BG_MRCD && r8::bandGroup("GATSO") == r8::BG_GATSO && r8::isPhotoBand(s.alerts[0].band)); }
  { auto r = feed({0xF5, 0x06, 0xA9, 0x5A, 0x3C, 0x50, 0x30, 0x00}); r8::AlertSnapshot s; CHECK(alertsFrom(r[0], s) && s.ok && s.alerts[0].band == "ROBOT"); }
  for (uint8_t b : {0x54, 0x58, 0x5C}) { std::vector<uint8_t> f = {0xF5, 0x06, 0xA9, 0x5A, 0x3C, b, 0x30, 0x00}; auto r = feed(f); r8::AlertSnapshot s;
    char want[8]; snprintf(want, sizeof want, "0x%02X", b);
    CHECK(alertsFrom(r[0], s) && !s.ok && s.alerts.size() == 1 && s.alerts[0].band == want && !s.alerts[0].hasFreq && r8::bandGroup(s.alerts[0].band) == r8::BG_X); }
  // every band byte value decodes without crashing, in both record forms
  for (int b = 0; b < 256; b++) { std::vector<uint8_t> f = {0xF5, 0x06, 0xA9, 0x11, 0x22, (uint8_t)b, 0x7F, 0x7F}; auto r = feed(f); r8::AlertSnapshot s;
    CHECK(alertsFrom(r[0], s) && s.alerts.size() == 1 && !s.alerts[0].band.empty() && s.alerts[0].strength >= 1 && s.alerts[0].strength <= 8);
    std::vector<uint8_t> g4 = {0xF5, 0x05, 0x82, 0x11, 0x22, (uint8_t)b, 0xFF}; auto q = feed(g4); r8::AlertSnapshot t;
    CHECK(alertsFrom(q[0], t) && t.alerts.size() == 1 && t.alerts[0].dir == 'N'); }
  // Cobra RAD 700i (S22 capture 2026-12-13): opcode 82, 4-byte records [freq_lo freq_hi band strength], no direction
  { auto r = feed({0xF5, 0x05, 0x82, 0x58, 0x3C, 0x29, 0x1E}); r8::AlertSnapshot s;
    CHECK(alertsFrom(r[0], s) && s.ok && s.alerts.size() == 1 && s.alerts[0].band == "K" && s.alerts[0].dir == 'N' && s.alerts[0].strength == 7 &&
          s.alerts[0].hasFreq && fabsf(s.alerts[0].freqGhz - 24.152f) < 0.0005f); }
  { auto r = feed({0xF5, 0x05, 0x82, 0x73, 0x0E, 0x32, 0x06}); r8::AlertSnapshot s;
    CHECK(alertsFrom(r[0], s) && s.alerts[0].band == "KA" && fabsf(s.alerts[0].freqGhz - 34.675f) < 0.0005f && s.alerts[0].dir == 'N'); }
  { auto r = feed({0xF5, 0x05, 0x82, 0x7D, 0x00, 0x38, 0x10}); r8::AlertSnapshot s;
    CHECK(alertsFrom(r[0], s) && s.alerts[0].band == "LASER" && !s.alerts[0].hasFreq && s.alerts[0].dir == 'N'); }
  { auto r = feed({0xF5, 0x01, 0x82}); r8::AlertSnapshot s; s.alerts.resize(1); CHECK(alertsFrom(r[0], s) && s.alerts.empty()); }
  // an 82 record whose strength byte has bits 5-6 set still gets no arrow (that form has no direction)
  { auto r = feed({0xF5, 0x05, 0x82, 0x58, 0x3C, 0x29, 0x3E}); r8::AlertSnapshot s; CHECK(alertsFrom(r[0], s) && s.alerts[0].dir == 'N' && s.alerts[0].strength == 7); }
  // ---- S22 snoop 2026-12-13 18:12, Ka on all three detectors
  // Max 4: short 82 form, 74 0E 32 <s> = Ka 34.676 GHz (the Redline's main record at the same moment), strength 0..31
  // in single steps, no direction, no arrows
  { auto r = feed({0xF5, 0x05, 0x82, 0x74, 0x0E, 0x32, 0x16}); r8::AlertSnapshot s;
    CHECK(r.size() == 1 && alertsFrom(r[0], s) && s.ok && s.alerts.size() == 1 && s.alerts[0].band == "KA" && s.alerts[0].dir == 'N' &&
          s.alerts[0].hasFreq && fabsf(s.alerts[0].freqGhz - 34.676f) < 0.0005f && s.alerts[0].strength == 1 + 0x16 * 7 / 31 && !s.alerts[0].lockedOut);
    applyArrows(s, arrowsForModel("MAX 4")); CHECK(s.alerts[0].dir == 'N'); }
  { auto r = feed({0xF5, 0x05, 0x82, 0x74, 0x0E, 0x32, 0x00}); r8::AlertSnapshot s; CHECK(alertsFrom(r[0], s) && s.alerts.size() == 1 && s.alerts[0].strength == 1); }   // fading: 00
  // Max 4 every 80 s: status 03 plus the whole 82 list in one frame, after a plain 99 03 in the same notification
  { auto r = feed({0xF5, 0x02, 0x99, 0x03, 0xF5, 0x07, 0x99, 0x03, 0x82, 0x74, 0x0E, 0x32, 0x1E}); r8::AlertSnapshot s, t;
    CHECK(r.size() == 2 && !alertsFrom(r[0], t));
    CHECK(alertsFrom(r[1], s) && s.alerts.size() == 1 && s.alerts[0].band == "KA" && fabsf(s.alerts[0].freqGhz - 34.676f) < 0.0005f && s.alerts[0].strength == 7);
    MuteTrack mt; CHECK(!mt.feed(r[1], (int)s.alerts.size(), 0) && mt.inEpisode && !mt.muted); }
  // idle: F5 03 99 03 82, an empty list = the all-clear
  { auto r = feed({0xF5, 0x03, 0x99, 0x03, 0x82}); r8::AlertSnapshot s; s.alerts.resize(1); CHECK(r.size() == 1 && alertsFrom(r[0], s) && s.alerts.empty()); }
  // RAD 490i: 34678, 34672, 34681 MHz, strength in steps of 6, no direction
  { auto r = feed({0xF5, 0x05, 0x82, 0x76, 0x0E, 0x32, 0x18, 0xF5, 0x05, 0x82, 0x70, 0x0E, 0x32, 0x1E, 0xF5, 0x05, 0x82, 0x79, 0x0E, 0x32, 0x1E});
    const float want[3] = {34.678f, 34.672f, 34.681f}; CHECK(r.size() == 3);
    for (size_t i = 0; i < r.size() && i < 3; i++) { r8::AlertSnapshot s;
      CHECK(alertsFrom(r[i], s) && s.alerts.size() == 1 && s.alerts[0].band == "KA" && s.alerts[0].dir == 'N' && fabsf(s.alerts[0].freqGhz - want[i]) < 0.0005f); } }
  // RAD 490i status 03 -> 07 about 1 s into the alert (its own auto mute): a Cobra ignores 99, so not muted on screen
  { MuteTrack mt; mt.toggle = muteToggles(0, "RAD 490i"); auto a = feed({0xF5, 0x05, 0x82, 0x76, 0x0E, 0x32, 0x18}); r8::AlertSnapshot s;
    CHECK(mt.toggle && alertsFrom(a[0], s)); mt.feed(a[0], 1, 0);
    auto st = feed({0xF5, 0x02, 0x99, 0x07}); CHECK(!mt.feed(st[0], -1, 900) && !mt.muted); }
  // Cobra model reply: maker 3, "RAD 700i\"
  { auto r = feed({0xF5, 0x0A, 0x95, 0x03, 'R', 'A', 'D', ' ', '7', '0', '0', 'i'}); int mk = -1;
    CHECK(r.size() == 1 && modelName(r[0], &mk) == "RAD 700i" && mk == 3 && arrowsForModel("RAD 700i") == HAS_ARROWS_NO); }
  // arrows by model: the 360 family has them, the others never show one, unknown models follow the frame
  CHECK(arrowsForModel("MAX 360") == HAS_ARROWS_YES && arrowsForModel("MAX 360c") == HAS_ARROWS_YES && arrowsForModel("MAX 360 MKII") == HAS_ARROWS_YES);
  CHECK(arrowsForModel("REDLINE 360c") == HAS_ARROWS_YES && arrowsForModel("Redline Ci 360c") == HAS_ARROWS_YES && arrowsForModel("ESCORT MAXcam 360c") == HAS_ARROWS_YES);
  CHECK(arrowsForModel("MAX 4") == HAS_ARROWS_NO && arrowsForModel("MAX") == HAS_ARROWS_NO && arrowsForModel("Passport 8500") == HAS_ARROWS_NO);
  CHECK(arrowsForModel("REDLINE EX") == HAS_ARROWS_NO && arrowsForModel("Cobra RAD 700i") == HAS_ARROWS_NO && arrowsForModel("MAX II") == HAS_ARROWS_NO);
  CHECK(arrowsForModel("") == HAS_ARROWS_UNKNOWN && arrowsForModel("iX") == HAS_ARROWS_UNKNOWN && arrowsForModel("Escort 9500ix") == HAS_ARROWS_UNKNOWN);
  { auto r = feed({0xF5, 0x06, 0xA9, 0x09, 0x3C, 0x29, 0x3E, 0x00}); r8::AlertSnapshot s; CHECK(alertsFrom(r[0], s) && s.alerts[0].dir == 'F');
    r8::AlertSnapshot y = s, u = s, n = s; applyArrows(y, HAS_ARROWS_YES); applyArrows(u, HAS_ARROWS_UNKNOWN); applyArrows(n, HAS_ARROWS_NO);
    CHECK(y.alerts[0].dir == 'F' && u.alerts[0].dir == 'F' && n.alerts[0].dir == 'N'); }
  // a frame with no direction bits never becomes a front arrow (r8::Alert's default is 'F')
  { auto r = feed({0xF5, 0x06, 0xA9, 0x09, 0x3C, 0x29, 0x1E, 0x00}); r8::AlertSnapshot s; CHECK(alertsFrom(r[0], s) && s.alerts[0].dir == 'N'); }
  // names: one display name per model, never a generic one; our own relay is not a detector
  CHECK(displayName("REDLINE 360c") == "Redline 360c" && displayName("ESCORT MAXcam 360c") == "MaxCam 360c" && displayName("MAXcam360") == "MaxCam 360c");
  CHECK(displayName("MAX 360c") == "Max 360c" && displayName("ESCORT Redline Ci 360c") == "Redline Ci 360c" && displayName("MAX360") == "Max 360");
  CHECK(displayName("MAX 4") == "Max 4" && displayName("ESCORT MAX 4") == "Max 4" && displayName("REDLINE Ci") == "Redline Ci");
  CHECK(nameIsEscort("MAXcam360") && nameIsEscort("REDLINE 360c") && !nameIsEscort("REDLINE 360c@Display") && !nameIsEscort("R8W@xx") && !nameIsEscort("DS1@xx") && !nameIsEscort("V1G2ABCD"));
  // Cobra RAD 700i advertises "RAD 700i"; other names the picker builds from an advertised Escort / Cobra service
  CHECK(nameIsEscort("RAD 700i") && displayName("RAD 700i") == "RAD 700i" && nameIsEscort("Cobra RAD 700i") && displayName("Cobra RAD 700i") == "RAD 700i");
  CHECK(nameIsEscort("Cobra XR") && displayName("Cobra XR") == "Cobra XR" && !nameIsEscort("RAD 700i Display"));
  CHECK(nameIsEscort("MAX 4") && displayName("ESCORT MAX 4") == "Max 4" && nameIsEscort("Escort Foo") && displayName("Escort Foo") == "Escort Foo");
  CHECK(displayName("REDLINE EX") == "Redline EX" && displayName("ESCORT REDLINE 360c") == "Redline 360c");
  CHECK(arrowsForModel(displayName("REDLINE EX")) == HAS_ARROWS_NO && nameIsEscort(displayName("MAX 4")) && nameIsEscort(displayName("MAXcam360")));
  CHECK(std::string(UUID_COBRA_SERVICE) == "2a668fa4-2902-4468-8568-3ebe69a930a0");
  // ---- bench 2026-12-13 (Cobra RAD 700i, MaxCam 360c): frequency with 3 decimals, laser pulse rate, mute state
  // K 0x3C57 -> 24.151, 0x3C59 -> 24.153, Ka 0x0E73 -> 34.675 (82 form: [f_lo f_hi band strength])
  { auto r = feed({0xF5, 0x05, 0x82, 0x57, 0x3C, 0x29, 0x1E, 0xF5, 0x05, 0x82, 0x59, 0x3C, 0x29, 0x1E, 0xF5, 0x05, 0x82, 0x73, 0x0E, 0x32, 0x06});
    r8::AlertSnapshot a, b, c; char t[3][16];
    CHECK(r.size() == 3 && alertsFrom(r[0], a) && alertsFrom(r[1], b) && alertsFrom(r[2], c));
    snprintf(t[0], 16, "%.3f", a.alerts[0].freqGhz); snprintf(t[1], 16, "%.3f", b.alerts[0].freqGhz); snprintf(t[2], 16, "%.3f", c.alerts[0].freqGhz);
    CHECK(a.alerts[0].band == "K" && a.alerts[0].hasFreq && std::string(t[0]) == "24.151");
    CHECK(b.alerts[0].band == "K" && b.alerts[0].hasFreq && std::string(t[1]) == "24.153");
    CHECK(c.alerts[0].band == "KA" && c.alerts[0].hasFreq && std::string(t[2]) == "34.675"); }
  // laser: Cobra sends the gun's pulse rate in 7-bit groups (7D 00 = 125, 64 00 = 100, 39 01 = 185, 48 01 = 200, gun
  // settings confirmed on the bench), Redline / MaxCam send 0
  { auto r = feed({0xF5, 0x05, 0x82, 0x7D, 0x00, 0x38, 0x10, 0xF5, 0x05, 0x82, 0x64, 0x00, 0x38, 0x10, 0xF5, 0x05, 0x82, 0x39, 0x01, 0x38, 0x10,
                   0xF5, 0x05, 0x82, 0x48, 0x01, 0x38, 0x10});
    r8::AlertSnapshot a, b, c, d; CHECK(r.size() == 4 && alertsFrom(r[0], a) && alertsFrom(r[1], b) && alertsFrom(r[2], c) && alertsFrom(r[3], d));
    CHECK(a.alerts[0].band == "LASER" && a.alerts[0].laserRate == 125 && !a.alerts[0].hasFreq && r8::alertLabel(a.alerts[0]) == "LASER" && r8::laserRateText(a.alerts[0]) == "125 PPS");
    CHECK(b.alerts[0].laserRate == 100 && r8::laserRateText(b.alerts[0]) == "100 PPS" && r8::alertLabel(b.alerts[0], true) == "LASER 100");
    CHECK(c.alerts[0].laserRate == 185 && r8::laserRateText(c.alerts[0]) == "185 PPS");
    CHECK(d.alerts[0].laserRate == 200 && r8::laserRateText(d.alerts[0]) == "200 PPS" && r8::alertLabel(d.alerts[0], true) == "LASER 200"); }
  { auto r = feed({0xF5, 0x06, 0xA9, 0x00, 0x00, 0x38, 0x5F, 0x20, 0xF5, 0x05, 0x82, 0x00, 0x00, 0x38, 0x10}); r8::AlertSnapshot a, b;
    CHECK(r.size() == 2 && alertsFrom(r[0], a) && alertsFrom(r[1], b) && a.alerts[0].laserRate == 0 && b.alerts[0].laserRate == 0);
    CHECK(r8::alertLabel(a.alerts[0]) == "LASER" && r8::alertLabel(b.alerts[0]) == "LASER" && r8::laserRateText(a.alerts[0]).empty()); }
  { auto r = feed({0xF5, 0x05, 0x82, 0x57, 0x3C, 0x29, 0x1E}); r8::AlertSnapshot a; CHECK(alertsFrom(r[0], a) && a.alerts[0].laserRate == 0); }   // only laser
  // mute state: feeds a packet stream through MuteTrack the way the session does, returns the state after each packet
  // (packet i arrives at i * step ms)
  auto mutes = [](MuteTrack& m, const std::vector<uint8_t>& bytes, uint32_t step = 1000) {
    std::vector<int> o; uint32_t t = 0; for (const Packet& p : feed(bytes)) { r8::AlertSnapshot s; const bool tb = alertsFrom(p, s);
      m.feed(p, tb ? (int)s.alerts.size() : -1, t); t += step; o.push_back(m.muted); } return o; };
  const std::vector<uint8_t> K = {0xF5, 0x05, 0x82, 0x57, 0x3C, 0x29, 0x1E}, CLEAR = {0xF5, 0x01, 0x82};
  const std::vector<uint8_t> ST0B = {0xF5, 0x02, 0x99, 0x0B}, ST0F = {0xF5, 0x02, 0x99, 0x0F};
  const std::vector<uint8_t> ECHO = {0xF5, 0x02, 0x9E, 0x01}, BTN = {0xF5, 0x02, 0x80, 0x01};
  auto cat = [](std::initializer_list<std::vector<uint8_t>> l) { std::vector<uint8_t> o; for (auto& v : l) o.insert(o.end(), v.begin(), v.end()); return o; };
  // Cobra: unmuted alert (99 0B), our mute echoed (9E 01), a 99 0B that lags behind it, then 99 0F; all clear; 99 0F
  // for 20 to 30 s, then 99 0B; the next alert is not muted
  { MuteTrack m; auto o = mutes(m, cat({ST0B, K, ST0B, ECHO, ST0B, ST0F, K, CLEAR, ST0F, ST0B, K}));
    CHECK(o == (std::vector<int>{0, 0, 0, 1, 1, 1, 1, 1, 1, 0, 0})); }
  // a mute refused by a lapsed login is sent again once the login is renewed, and never later than that
  { const std::vector<uint8_t> A1 = {0xF5, 0x0B, 0xA1, 1, 2, 3, 4, 5, 6, 7, 0, 1, 1}, S1 = {0xF5, 0x02, 0xA3, 0x01}, S0 = {0xF5, 0x02, 0xA3, 0x00};
    const std::vector<uint8_t> UNECHO = {0xF5, 0x02, 0x9E, 0x00}, RENEW = cat({A1, S1, S0});
    auto run = [&](Resend& r, const std::vector<uint8_t>& b, uint32_t t0, uint32_t step = 100) { int n = 0;
      for (const Packet& p : feed(b)) { r8::AlertSnapshot s; const bool tb = alertsFrom(p, s); n += r.feed(p, tb ? (int)s.alerts.size() : -1, t0); t0 += step; } return n; };
    { Resend r; CHECK(run(r, RENEW, 0) == 0); }                                                        // nothing pending
    { Resend r; r.sent(buildMute(), true, 1000); CHECK(run(r, cat({K, RENEW}), 1100) == 1 && r.frame == ECHO); CHECK(run(r, cat({ECHO, RENEW}), 1600) == 0); }
    { Resend r; r.sent(buildMute(), true, 1000); CHECK(run(r, cat({A1, CLEAR, K, S0}), 1100) == 0); }   // the alert ended: never on the next one
    { Resend r; r.sent(buildMute(), false, 1000); CHECK(run(r, cat({A1, K, S0}), 1100) == 0); }         // tapped after the alert, a new one starts
    { Resend r; r.sent(buildMute(), true, 1000); CHECK(run(r, A1, 1100) == 0 && run(r, S0, 60000) == 0 && run(r, RENEW, 60100) == 0); }   // A3 00 a minute later
    { Resend r; CHECK(run(r, A1, 900) == 0); r.sent(buildMute(), true, 1000); CHECK(run(r, S0, 1100) == 1); }   // tapped while the login was open
    { Resend r; r.sent(buildMute(), true, 1000); CHECK(run(r, cat({A1, BTN, S0}), 1100) == 0); }        // the detector's own button wins
    { Resend r; r.sent(buildUnmute(), true, 1000); CHECK(run(r, cat({ECHO, RENEW}), 1100) == 1); CHECK(run(r, cat({UNECHO, RENEW}), 1600) == 0); }   // only its own echo counts
    { Resend r; r.sent(buildMute(), true, 1000); CHECK(run(r, cat({RENEW, RENEW, RENEW, RENEW}), 1100, 10) == 3); }   // 3 tries
    { Resend r; r.sent(buildSettingSet(1, 4), false, 1000); CHECK(run(r, cat({{0xF5, 0x03, 0x8A, 0x02, 0x04}, RENEW}), 1100) == 1);
      CHECK(run(r, cat({{0xF5, 0x05, 0x8A, 0x02, 0x04, 0x01, 0x04}, RENEW}), 1600) == 0); }
    { Resend r; r.sent(buildMute(), true, 0xFFFFFF00u); CHECK(run(r, cat({K, RENEW}), 0xFFFFFFC0u) == 1); } }        // millis() wraps
  // feed() reports the changes only
  { MuteTrack m; auto p = feed(cat({ST0B, K, ECHO, ECHO})); CHECK(!m.feed(p[0], -1) && !m.feed(p[1], 1) && m.feed(p[2], -1) && !m.feed(p[3], -1)); }
  // front-panel mute button (80 01) mutes the alert; 80 00 and 9E 00 never unmute it
  { MuteTrack m; auto o = mutes(m, cat({ST0B, K, BTN, {0xF5, 0x02, 0x80, 0x00}, {0xF5, 0x02, 0x9E, 0x00}, K}));
    CHECK(o == (std::vector<int>{0, 0, 1, 1, 1, 1})); }
  // a 99 with bit 2 set during an alert mutes it (status alone, no echo seen)
  { MuteTrack m; auto o = mutes(m, cat({ST0B, K, ST0F, K})); CHECK(o == (std::vector<int>{0, 0, 1, 1})); }
  // MaxCam: bit 2 can stay set across alerts, so an alert starting after 99 0F shows muted; once a 99 says 0B, the
  // next episode starts unmuted
  { MuteTrack m; auto o = mutes(m, cat({ST0F, K, CLEAR, ST0B, K})); CHECK(o == (std::vector<int>{1, 1, 1, 0, 0})); }
  // MaxCam 360c, bench 2026-12-30: K muted (echo, 99 07), all clear, laser 9 s later while 99 still says 07: audible, so
  // not muted. A new mute counts at once. After 99 03 everything starts over.
  { const std::vector<uint8_t> LS = {0xF5, 0x05, 0x82, 0x00, 0x00, 0x38, 0x1E}, S3 = {0xF5, 0x02, 0x99, 0x03}, S7 = {0xF5, 0x02, 0x99, 0x07};
    const std::vector<uint8_t> KA = {0xF5, 0x05, 0x82, 0x5A, 0x0E, 0x32, 0x06};
    { MuteTrack m; auto o = mutes(m, cat({S3, K, ECHO, S7, CLEAR, S7, LS, S7, LS, BTN, S7, LS, CLEAR, S7, S3, LS}));
      CHECK(o == (std::vector<int>{0, 0, 1, 1, 1, 1, 0, 0, 0, 1, 1, 1, 1, 1, 0, 0})); }
    { MuteTrack m; auto o = mutes(m, cat({S3, LS, ECHO, S7, CLEAR, S7, K, S7})); CHECK(o == (std::vector<int>{0, 0, 1, 1, 1, 1, 1, 1})); }   // a laser mute covers a K
    { MuteTrack m; auto o = mutes(m, cat({S3, K, ECHO, KA, S7})); CHECK(o == (std::vector<int>{0, 0, 1, 0, 0})); }                            // Ka joins a muted K
    { MuteTrack m; auto o = mutes(m, cat({S7, LS, S7})); CHECK(o == (std::vector<int>{1, 1, 1})); } }                                          // muted before we saw why: believed
  // mute from the previous episode never carries over when the latest 99 is clear
  { MuteTrack m; auto o = mutes(m, cat({ST0B, K, ECHO, CLEAR, K})); CHECK(o == (std::vector<int>{0, 0, 1, 1, 0})); }
  // a status reply with an alert table inside (99 0F A9 ...) is muted from its first packet
  { MuteTrack m; auto o = mutes(m, {0xF5, 0x08, 0x99, 0x0F, 0xA9, 0x07, 0x3C, 0x29, 0x23, 0x00}); CHECK(o == (std::vector<int>{1})); }
  { MuteTrack m; auto o = mutes(m, {0xF5, 0x08, 0x99, 0x0B, 0xA9, 0x07, 0x3C, 0x29, 0x23, 0x00}); CHECK(o == (std::vector<int>{0})); }
  // Cobra (toggle): 80 01 presses more than 3 s apart flip the state; 99 is ignored, so a 99 0F that lags behind the
  // unmute doesn't mute it again
  { MuteTrack m; m.toggle = true; auto o = mutes(m, cat({ST0B, K, BTN, ST0F, K, BTN, ST0F, K, BTN}), 4000);
    CHECK(o == (std::vector<int>{0, 0, 1, 1, 1, 0, 0, 0, 1})); }
  // Cobra: a new episode starts unmuted, even after 99 0F; an 80 01 between alerts changes nothing
  { MuteTrack m; m.toggle = true; auto o = mutes(m, cat({K, BTN, CLEAR, ST0F, BTN, K}));
    CHECK(o == (std::vector<int>{0, 1, 1, 1, 1, 0})); }
  // Cobra: a 9E 01 echo sets muted, and a second one keeps it muted (bench 13:30: a second 9E 01 did not unmute)
  { MuteTrack m; m.toggle = true; auto o = mutes(m, cat({K, ECHO, ECHO, ECHO})); CHECK(o == (std::vector<int>{0, 1, 1, 1})); }
  // Cobra: mute from the display, unmute on the detector's button more than 3 s later
  { MuteTrack m; m.toggle = true; auto p = feed(cat({K, ECHO, BTN})); m.feed(p[0], 1, 0); m.feed(p[1], -1, 100); CHECK(m.muted);
    m.feed(p[2], -1, 5000); CHECK(!m.muted && m.press == MuteTrack::PR_UNMUTE); }
  // Redline / MaxCam (no toggle): the echo and 80 01 still latch muted for the episode
  { MuteTrack m; auto o = mutes(m, cat({ST0B, K, BTN, BTN, ECHO})); CHECK(o == (std::vector<int>{0, 0, 1, 1, 1})); }
  // Cobra lock-out acks F5 02 84 6F / F5 02 86 6F are not proof (Drive Smarter 2026-12-13 16:50: 84 6F twice, no
  // lock-out): only the band byte locks or unlocks, on every model
  { const std::vector<uint8_t> LK = {0xF5, 0x02, 0x84, 0x6F}, UL = {0xF5, 0x02, 0x86, 0x6F};
    auto locks = [&](MuteTrack& m, const std::vector<uint8_t>& bytes) {
      std::vector<int> o; for (const Packet& p : feed(bytes)) { r8::AlertSnapshot s; const bool t = alertsFrom(p, s);
        m.feed(p, t ? (int)s.alerts.size() : -1); o.push_back(m.locked); } return o; };
    const std::vector<uint8_t> KL = {0xF5, 0x05, 0x82, 0x57, 0x3C, 0x09, 0x1E};   // the same K, locked out (bit 5 clear)
    { MuteTrack m; m.toggle = true; auto o = locks(m, cat({K, LK, KL, UL, K})); CHECK(o == (std::vector<int>{0, 0, 1, 1, 0})); }
    { MuteTrack m; m.toggle = true; auto o = locks(m, cat({K, LK, CLEAR, K})); CHECK(o == (std::vector<int>{0, 0, 0, 0})); }
    { MuteTrack m; m.toggle = true; auto o = locks(m, cat({LK, K, CLEAR, LK})); CHECK(o == (std::vector<int>{0, 0, 0, 0})); }
    { MuteTrack m; auto o = locks(m, cat({K, LK, K})); CHECK(o == (std::vector<int>{0, 0, 0})); }
    { MuteTrack m; m.toggle = true; auto o = mutes(m, cat({K, LK, UL})); CHECK(o == (std::vector<int>{0, 0, 0})); } }   // no mute change
  // ---- Cobra RAD 700i bench 2026-12-13 13:30 (notes/cobra-rad-700i.md), exact frames, times in ms
  {
    const std::vector<uint8_t> K29 = {0xF5, 0x05, 0x82, 0x58, 0x3C, 0x29, 0x1E}, K09 = {0xF5, 0x05, 0x82, 0x58, 0x3C, 0x09, 0x1E};
    const std::vector<uint8_t> KA = {0xF5, 0x05, 0x82, 0x73, 0x0E, 0x32, 0x06}, L18 = {0xF5, 0x05, 0x82, 0x64, 0x00, 0x18, 0x1E};
    const std::vector<uint8_t> L38 = {0xF5, 0x05, 0x82, 0x7D, 0x00, 0x38, 0x10}, CLR = {0xF5, 0x01, 0x82};
    const std::vector<uint8_t> B = {0xF5, 0x02, 0x80, 0x01}, M1 = {0xF5, 0x02, 0x9E, 0x01}, M0 = {0xF5, 0x02, 0x9E, 0x00};
    const std::vector<uint8_t> LK = {0xF5, 0x02, 0x84, 0x6F}, UL = {0xF5, 0x02, 0x86, 0x6F}, S0B = {0xF5, 0x02, 0x99, 0x0B};
    struct Ev { std::vector<uint8_t> f; uint32_t t; };
    // feeds frames at their times; returns muted*2 + locked after each
    auto run = [&](MuteTrack& m, const std::vector<Ev>& evs) {
      std::vector<int> o;
      for (const Ev& e : evs) for (const Packet& p : feed(e.f)) { r8::AlertSnapshot sn; const bool tb = alertsFrom(p, sn);
        m.feed(p, tb ? (int)sn.alerts.size() : -1, e.t); o.push_back(m.muted * 2 + m.locked); }
      return o; };
    // band byte bit 5: K 0x29 open, 0x09 locked out; Ka 0x32 open; laser 0x18 and 0x38 never read as locked
    { r8::AlertSnapshot a; auto r = feed(cat({K29, K09, KA, L18, L38}));
      CHECK(alertsFrom(r[0], a) && a.alerts[0].band == "K" && !a.alerts[0].lockedOut);
      CHECK(alertsFrom(r[1], a) && a.alerts[0].band == "K" && a.alerts[0].lockedOut && a.alerts[0].hasFreq);
      CHECK(alertsFrom(r[2], a) && a.alerts[0].band == "KA" && !a.alerts[0].lockedOut);
      CHECK(alertsFrom(r[3], a) && a.alerts[0].band == "LASER" && !a.alerts[0].lockedOut && a.alerts[0].laserRate == 100);
      CHECK(alertsFrom(r[4], a) && a.alerts[0].band == "LASER" && !a.alerts[0].lockedOut); }
    CHECK(bandLockedOut(0x09) && !bandLockedOut(0x29) && bandLockedOut(0x12) && !bandLockedOut(0x32) && !bandLockedOut(0x18));
    CHECK(bandIsXK(0x29) && bandIsXK(0x09) && !bandIsXK(0x32) && !bandIsXK(0x38));
    // K lock-out from the Cobra's button: press 1 mutes (307.5 s), press 2 is the prompt (308.6, stays muted), 84 6F
    // (309.8) then the band byte 0x09 (310.0) locks it out; unlock 86 6F (324.0) then 0x29 (324.2)
    { MuteTrack m; m.toggle = true;
      auto o = run(m, {{S0B, 306000}, {K29, 306500}, {B, 307500}, {K29, 308000}, {B, 308600}, {K29, 309000}, {LK, 309800}, {K09, 310000},
                       {K09, 320000}, {UL, 324000}, {K29, 324200}});
      CHECK(o == (std::vector<int>{0, 0, 2, 2, 2, 2, 2, 3, 3, 3, 2}));
      CHECK(m.press == MuteTrack::PR_NONE); }
    // the same with a third 80 01 before the 84 (the confirm press): still muted, not locked until a band byte says so
    { MuteTrack m; m.toggle = true; std::vector<MuteTrack::Press> pr;
      for (const Ev& e : std::vector<Ev>{{K29, 306500}, {B, 307500}, {B, 308600}, {B, 309700}, {LK, 309800}})
        for (const Packet& p : feed(e.f)) { r8::AlertSnapshot sn; const bool tb = alertsFrom(p, sn); m.feed(p, tb ? (int)sn.alerts.size() : -1, e.t); pr.push_back(m.press); }
      CHECK(pr == (std::vector<MuteTrack::Press>{MuteTrack::PR_NONE, MuteTrack::PR_MUTE, MuteTrack::PR_PROMPT, MuteTrack::PR_CONFIRM, MuteTrack::PR_NONE}));
      CHECK(m.muted && !m.locked); }
    // the band byte alone (no 84 seen) locks out, and a press on a locked-out alert changes nothing
    { MuteTrack m; m.toggle = true; auto o = run(m, {{K29, 0}, {K09, 1000}, {B, 2000}, {K09, 3000}}); CHECK(o == (std::vector<int>{0, 1, 1, 1})); }
    // muted, one press unmutes (more than 3 s after the mute)
    { MuteTrack m; m.toggle = true; auto o = run(m, {{K29, 0}, {B, 1000}, {K29, 2000}, {B, 6000}}); CHECK(o == (std::vector<int>{0, 2, 2, 0})); }
    // Ka has no lock-out prompt: a second press within 3 s unmutes
    { MuteTrack m; m.toggle = true; auto o = run(m, {{KA, 0}, {B, 1000}, {B, 2000}}); CHECK(o == (std::vector<int>{0, 2, 0})); }
    // laser neither: the 0x18 record isn't locked out and the second press unmutes
    { MuteTrack m; m.toggle = true; auto o = run(m, {{L18, 0}, {B, 500}, {B, 1500}}); CHECK(o == (std::vector<int>{0, 2, 0})); }
    // our display mute (9E 01 echo) then the Cobra's button within 3 s on K: the prompt, stays muted
    { MuteTrack m; m.toggle = true; auto o = run(m, {{K29, 0}, {M1, 100}, {B, 2000}}); CHECK(o == (std::vector<int>{0, 2, 2}) && m.press == MuteTrack::PR_PROMPT); }
    // a second 9E 01 does not unmute (verified), the 9E 00 echo does (Drive Smarter 16:49: Ka mute 9E 01 at 21.9 s,
    // unmute 9E 00 at 37.4 s, echo about 100 ms later), and a 9E 00 between alerts changes nothing
    { MuteTrack m; m.toggle = true; auto o = run(m, {{K29, 0}, {M1, 100}, {M1, 5000}}); CHECK(o == (std::vector<int>{0, 2, 2}));
      o = run(m, {{M0, 9000}}); CHECK(o == (std::vector<int>{0}));
      o = run(m, {{M1, 12000}, {M0, 13000}, {CLR, 14000}, {M1, 15000}, {M0, 16000}}); CHECK(o == (std::vector<int>{2, 0, 0, 0, 0})); }
    { MuteTrack m; m.toggle = true; auto o = run(m, {{KA, 21800}, {M1, 21900}, {KA, 30000}, {M0, 37500}, {KA, 38000}});
      CHECK(o == (std::vector<int>{0, 2, 2, 0, 0})); }
    { MuteTrack m; m.toggle = true; auto o = run(m, {{L18, 66000}, {M1, 66100}, {M0, 82100}}); CHECK(o == (std::vector<int>{0, 2, 0})); }
    // Redline / MaxCam: 9E 00 never unmutes
    { MuteTrack m; auto o = run(m, {{K29, 0}, {M1, 100}, {M0, 5000}}); CHECK(o == (std::vector<int>{0, 2, 2})); }
    // a button press with no alert changes nothing (bench +113.5 s: 80 01 with no alert)
    { MuteTrack m; m.toggle = true; auto o = run(m, {{S0B, 0}, {B, 1000}, {K29, 2000}}); CHECK(o == (std::vector<int>{0, 0, 0})); }
    // Redline / MaxCam: the band byte locks out too (bit 5 clear on K), 84 doesn't
    { MuteTrack m; auto o = run(m, {{K29, 0}, {LK, 500}, {K09, 1000}, {K29, 2000}}); CHECK(o == (std::vector<int>{0, 0, 1, 0})); }
    // Drive Smarter 2026-12-13 17:01 (GPS lock): F5 01 80 at 17:01:29 during a K alert, 84 6F back, the band byte stays
    // 0x29 while that alert lasts; the next encounter (17:01:50) alerts at 0x29, then 0x09 (17:01:56); unlock F5 01 81
    // (17:02:03), 86 6F back, 0x29 again by 17:02:10
    { MuteTrack m; m.toggle = true;
      auto o = run(m, {{K29, 0}, {LK, 70}, {K29, 1000}, {CLR, 5000}, {K29, 21000}, {K09, 27000}, {UL, 34070}, {K09, 35000}, {K29, 41000}});
      CHECK(o == (std::vector<int>{0, 0, 0, 0, 0, 1, 1, 1, 0})); }
    // the writes: unmute 9E 00, lock out F5 01 80, unlock F5 01 81
    CHECK(buildUnmute() == M0 && buildMute() == M1);
    CHECK(build(RQ_LOCK) == (std::vector<uint8_t>{0xF5, 0x01, 0x80}) && build(RQ_UNLOCK) == (std::vector<uint8_t>{0xF5, 0x01, 0x81}));
  }
  CHECK(muteToggles(3, "") && muteToggles(-1, "RAD 700i") && muteToggles(-1, "Cobra RAD 700i") && !muteToggles(0, "MAXcam 360c") && !muteToggles(-1, "REDLINE 360c"));
  { MuteTrack m; m.toggle = true; m.muted = true; m.reset(); CHECK(m.toggle && !m.muted); }
  // the mute write is 9E 01, the same bytes the detector echoes
  CHECK(buildMute() == ECHO);
  // hex() rebuilds the packet as sent
  { auto r = feed({0xF5, 0x02, 0x9E, 0x01}); CHECK(hex(r[0]) == "f5029e01"); }
  // review M4: alert and status frames of a length that can't be right are dropped; every real one on record fits
  { const std::vector<std::vector<uint8_t>> good = {
      {0xF5, 0x06, 0xA9, 0x00, 0x00, 0x38, 0x5F, 0x20}, {0xF5, 0x08, 0x99, 0x0B, 0xA9, 0x07, 0x3C, 0x29, 0x23, 0x00},
      {0xF5, 0x05, 0x82, 0x5A, 0x0E, 0x32, 0x06}, {0xF5, 0x01, 0x82}, {0xF5, 0x03, 0x99, 0x0B, 0xA9}, {0xF5, 0x02, 0x99, 0x0B},
      {0xF5, 0x07, 0x99, 0x03, 0x82, 0x74, 0x0E, 0x32, 0x1E}, {0xF5, 0x03, 0x99, 0x03, 0x82},
      {0xF5, 0x10, 0xA9, 0x5A, 0x3C, 0x40, 0x3A, 0x00, 0x3D, 0x3C, 0x48, 0x50, 0x00, 0x60, 0x3C, 0x44, 0x08, 0x00},
      {0xF5, 0x02, 0x9E, 0x01}, {0xF5, 0x02, 0x80, 0x01}, {0xF5, 0x02, 0x84, 0x6F} };
    for (const auto& f : good) { auto r = feed(f); CHECK(r.size() == 1 && frameValid(r[0])); }
    const std::vector<std::vector<uint8_t>> bad = {
      {0xF5, 0x05, 0xA9, 0x00, 0x00, 0x38, 0x5F}, {0xF5, 0x04, 0x82, 0x5A, 0x0E, 0x32},
      {0xF5, 0x07, 0x99, 0x0B, 0xA9, 0x07, 0x3C, 0x29, 0x23}, {0xF5, 0x06, 0x99, 0x03, 0x82, 0x74, 0x0E, 0x32} };
    for (const auto& f : bad) { auto r = feed(f); CHECK(r.size() == 1 && !frameValid(r[0])); } }
  printf(fails ? "%d FAILED\n" : "all escort alert tests passed\n", fails);
  return fails != 0;
}
