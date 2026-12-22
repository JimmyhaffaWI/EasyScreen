// Host tests for v1_protocol.h:  g++ -std=c++17 -I../src v1_test.cpp -o v1_test && ./v1_test
#include <cstdio>
#include "v1_protocol.h"
#include "uniden_settings.h"
static int fails = 0, total = 0;
#define CHECK(c) do { total++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
using namespace v1;
typedef std::vector<uint8_t> B;
static B alertRow(int idx, int cnt, int mhz, int fr, int rr, int ba, int aux) {
  return buildFrame(PK_ALERT, B{(uint8_t)((idx << 4) | cnt), (uint8_t)(mhz >> 8), (uint8_t)mhz, (uint8_t)fr, (uint8_t)rr, (uint8_t)ba, (uint8_t)aux}, 0xD0, 0xEA);
}
static B display(int d3, int d4, int aux0) {
  return buildFrame(PK_DISPLAY, B{0x77, 0x00, 0x0F, (uint8_t)d3, (uint8_t)d4, (uint8_t)aux0, 0, 0}, 0xD0, 0xEA);
}
int main() {
  // framing
  B f = buildFrame(PK_REQ_VERSION);
  CHECK(f.size() == 7 && f[0] == 0xAA && f[4] == 1 && f[6] == 0xAB && f[5] == checksum(f.data(), 5));
  B m = buildFrame(PK_MUTE_ON);
  CHECK(m[1] == 0xDA && m[2] == 0xE4 && m[3] == 0x34);
  Decoder d;
  std::vector<Frame> o = d.feed(f.data(), f.size());
  CHECK(o.size() == 1 && o[0].id == PK_REQ_VERSION && o[0].payload.empty());
  // split across notifications, and two frames in one
  B a = alertRow(1, 1, 24150, 200, 10, B_K | A_FRONT, 0x80), b2 = display(0, 0, 0);
  B both = a; both.insert(both.end(), b2.begin(), b2.end());
  o = d.feed(both.data(), 7); CHECK(o.empty());
  o = d.feed(both.data() + 7, both.size() - 7); CHECK(o.size() == 2 && o[0].id == PK_ALERT && o[1].id == PK_DISPLAY);
  // payload containing 0xAA (frequency 0xAA00 = 43520 MHz is silly but legal bytes) must not break framing
  B aa = alertRow(1, 1, 0xAAAA, 0xAA, 0xAA, B_KA | A_SIDE, 0);
  o = d.feed(aa.data(), aa.size()); CHECK(o.size() == 1 && o[0].payload[1] == 0xAA && o[0].payload[2] == 0xAA);
  // garbage, bad checksum, bad length
  B junk = {0x01, 0x02, 0xAA, 0xFF, 0xFF};
  o = d.feed(junk.data(), junk.size()); CHECK(o.empty());
  B bad = a; bad[bad.size() - 2] ^= 0x55;
  B seq = bad; seq.insert(seq.end(), a.begin(), a.end());
  o = d.feed(seq.data(), seq.size()); CHECK(o.size() == 1);
  // rawToBars
  CHECK(rawToBars(0) == 0 && rawToBars(1) == 1 && rawToBars(255) == 8 && rawToBars(128) == 4);
  // alert row parse
  Row r; CHECK(parseAlertRow(o[0].payload, r));
  CHECK(r.index == 1 && r.count == 1 && r.mhz == 24150 && r.band == B_K && r.dir == 'F' && r.priority && !r.junked && r.front == 6);
  // state: multi-row table, only replaced when complete
  State st;
  auto feed = [&](const B& x) { Decoder dd; bool ch = false; for (auto& fr : dd.feed(x.data(), x.size())) ch |= st.onFrame(fr); return ch; };
  CHECK(!feed(alertRow(1, 2, 34700, 255, 0, B_KA | A_FRONT, 0x80)));
  CHECK(st.snapshot().alerts.empty());                       // incomplete: nothing shown yet
  CHECK(feed(alertRow(2, 2, 24150, 100, 0, B_K | A_REAR, 0)));
  r8::AlertSnapshot s = st.snapshot();
  CHECK(s.ok && s.alerts.size() == 2);
  CHECK(s.alerts[0].band == "KA" && s.alerts[0].strength == 8 && s.alerts[0].dir == 'F' && s.alerts[0].hasFreq);
  CHECK(s.alerts[0].freqGhz > 34.69f && s.alerts[0].freqGhz < 34.71f && s.alerts[0].freqStr == "34.7000");
  CHECK(s.alerts[1].band == "K" && s.alerts[1].dir == 'R' && !s.alerts[1].muted && s.alerts[1].muteVal == 1);
  CHECK(r8::primaryAlert(s) == 0);
  // mute from display data
  CHECK(feed(display(0, 0, 1)));
  s = st.snapshot(); CHECK(s.alerts[0].muted && s.alerts[0].muteVal == 2 && s.alerts[1].muted);
  CHECK(!feed(display(0, 0, 1)));                            // unchanged display: no UI refresh
  // junked row (K-Verifier retraction) is not shown
  CHECK(feed(alertRow(1, 1, 24150, 100, 0, B_K | A_FRONT, 0x40)));
  CHECK(st.snapshot().alerts.empty());
  // laser from display data, with and without a table row
  CHECK(feed(display(B_LASER | A_FRONT, 0, 0)));
  s = st.snapshot(); CHECK(s.alerts.size() == 1 && s.alerts[0].band == "LASER" && s.alerts[0].strength == 8 && s.alerts[0].dir == 'F' && !s.alerts[0].muted);
  CHECK(feed(alertRow(1, 1, 0, 255, 255, B_LASER | A_REAR, 0x80)));
  s = st.snapshot(); CHECK(s.alerts.size() == 1 && s.alerts[0].band == "LASER");
  // all clear
  CHECK(feed(display(0, 0, 0)));
  CHECK(feed(alertRow(0, 0, 0, 0, 0, 0, 0)));
  CHECK(st.snapshot().alerts.empty());
  // priority first, X and Ku
  CHECK(!feed(alertRow(1, 2, 10525, 80, 0, B_X | A_FRONT, 0)));
  CHECK(feed(alertRow(2, 2, 24150, 80, 0, B_K | A_FRONT, 0x80)));
  CHECK(!feed(alertRow(1, 3, 24150, 80, 0, B_K | A_FRONT, 0x80)));
  CHECK(!feed(alertRow(3, 3, 24150, 80, 0, B_K | A_FRONT, 0)));    // row 2 missed: the last complete table stays
  s = st.snapshot(); CHECK(s.alerts.size() == 2 && s.alerts[0].band == "K" && s.alerts[1].band == "X");
  // version
  { Frame v; v.id = PK_RESP_VERSION; v.payload = B{'V', '4', '.', '1', '0', '2', '8', 0}; st.onFrame(v); CHECK(st.version == "V4.1028"); }
  // battery voltage (0x63: whole volts, hundredths) and the sweep mode (aux1 bits 2-3), from a real V1 Gen2 capture
  { Frame v; v.id = PK_RESP_BATTERY; v.payload = B{0x0B, 0x3C}; CHECK(st.onFrame(v)); CHECK(st.volts > 11.59f && st.volts < 11.61f); }
  { Decoder dd; B cap = {0xaa,0xd8,0xea,0x31,0x09,0x98,0x98,0x00,0x00,0x00,0x2c,0xc8,0x33,0xfd,0xab};
    std::vector<Frame> fr = dd.feed(cap.data(), cap.size()); CHECK(fr.size() == 1);
    Display dp; CHECK(parseDisplay(fr[0].payload, dp)); CHECK(dp.mode == 2); CHECK(std::string(modeName(dp.mode)) == "LOGIC"); CHECK(!dp.muted); }
  // V1 auto mute (rear mute, K muting): only the MUTE LED (band/arrow image bit 4) is lit, soft mute stays 0
  { Display dp; CHECK(parseDisplay(B{0x06,0x06,0x0F,0x84,0x84,0x00,0x08,0x00}, dp)); CHECK(!dp.muted && !dp.muteLed && !dp.softMute); }
  { Display dp; CHECK(parseDisplay(B{0x06,0x06,0x0F,0x94,0x94,0x00,0x08,0x00}, dp)); CHECK(dp.muted && dp.muteLed && !dp.softMute && dp.laserDir == 'R'); }
  { Display dp; CHECK(parseDisplay(B{0x06,0x06,0x0F,0x84,0x84,0x01,0x08,0x00}, dp)); CHECK(dp.muted && dp.softMute && !dp.muteLed); }
  { Display dp; CHECK(parseDisplay(B{0x06,0x06,0x0F,0x81,0x81,0x00,0x08,0x00}, dp)); CHECK(!dp.muted && dp.laser && dp.laserDir == 'R'); }
  { State m; Frame f; f.id = PK_DISPLAY; f.payload = B{0x06,0x06,0x0F,0x91,0x91,0x00,0x08,0x00}; m.onFrame(f);   // rear laser, V1 muted it
    r8::AlertSnapshot sn = m.snapshot(); CHECK(sn.alerts.size() == 1 && sn.alerts[0].band == "LASER" && sn.alerts[0].muted && sn.alerts[0].muteVal == 2); }
  // photo radar (V1 4.1037+, alert byte 6 bits 0-3): named types, an unnamed type shown by its number, older firmware ignores it
  { State m; Frame v; v.id = PK_RESP_VERSION; v.payload = B{'V', '4', '.', '1', '0', '3', '7', 0}; m.onFrame(v);
    Decoder dd;
    auto push = [&](const B& b) { for (const Frame& f : dd.feed(b.data(), b.size())) m.onFrame(f); };
    push(alertRow(1, 3, 24160, 200, 0, B_K | A_FRONT, 0x80 | 1));       // MRCT, priority
    push(alertRow(2, 3, 24125, 120, 0, B_K | A_REAR, 7));               // Gatso RT4
    push(alertRow(3, 3, 24125, 90, 0, B_K | A_FRONT, 0x0B));            // type 11: no name known
    r8::AlertSnapshot s = m.snapshot();
    CHECK(s.alerts.size() == 3 && s.alerts[0].band == "MRCT" && s.alerts[0].hasFreq && s.alerts[0].dir == 'F');
    CHECK(s.alerts[1].band == "RT4" && r8::bandLabel(s.alerts[1].band) == "GATSO RT4" && s.alerts[2].band == "PHOTO 11");
    CHECK(r8::bandGroup(s.alerts[0].band) == r8::BG_MRCD && r8::bandGroup(s.alerts[1].band) == r8::BG_GATSO && r8::bandGroup(s.alerts[2].band) == r8::BG_MRCD);
    push(display(B_K | A_FRONT, 0, 1));                                 // muted on the V1: photo alerts show muted too
    s = m.snapshot(); CHECK(s.alerts[0].muted && s.alerts[2].muted);
    Frame o; o.id = PK_RESP_VERSION; o.payload = B{'V', '4', '.', '1', '0', '2', '8', 0}; m.onFrame(o);
    s = m.snapshot(); CHECK(s.alerts[0].band == "K" && s.alerts[2].band == "K"); }   // before 4.1037 the bits mean nothing
  // names
  CHECK(nameIsV1("V1connection LE") && nameIsV1("V1C-1234") && nameIsV1("Valentine One") && nameIsV1("V1") && nameIsV1("V1 Gen2"));
  CHECK(!nameIsV1("R8W@3A") && !nameIsV1("DS1@D3") && !nameIsV1("") && !nameIsV1("V10"));
  printf("%d checks, %d failed\n", total, fails);
  return fails ? 1 : 0;
}
