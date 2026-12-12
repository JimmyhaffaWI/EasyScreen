// Host tests for v1_protocol.h:  g++ -std=c++17 -I../src v1_test.cpp -o v1_test && ./v1_test
#include <cstdio>
#include "v1_protocol.h"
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
  s = st.snapshot(); CHECK(s.alerts.size() == 2 && s.alerts[0].band == "K" && s.alerts[1].band == "X");
  // version
  { Frame v; v.id = PK_RESP_VERSION; v.payload = B{'V', '4', '.', '1', '0', '2', '8', 0}; st.onFrame(v); CHECK(st.version == "V4.1028"); }
  // battery voltage (0x63: whole volts, hundredths) and the sweep mode (aux1 bits 2-3), from a real V1 Gen2 capture
  { Frame v; v.id = PK_RESP_BATTERY; v.payload = B{0x0B, 0x3C}; CHECK(st.onFrame(v)); CHECK(st.volts > 11.59f && st.volts < 11.61f); }
  { Decoder dd; B cap = {0xaa,0xd8,0xea,0x31,0x09,0x98,0x98,0x00,0x00,0x00,0x2c,0xc8,0x33,0xfd,0xab};
    std::vector<Frame> fr = dd.feed(cap.data(), cap.size()); CHECK(fr.size() == 1);
    Display dp; CHECK(parseDisplay(fr[0].payload, dp)); CHECK(dp.mode == 2); CHECK(std::string(modeName(dp.mode)) == "LOGIC"); CHECK(!dp.muted); }
  // names
  CHECK(nameIsV1("V1connection LE") && nameIsV1("V1C-1234") && nameIsV1("Valentine One") && nameIsV1("V1") && nameIsV1("V1 Gen2"));
  CHECK(!nameIsV1("R8W@3A") && !nameIsV1("DS1@D3") && !nameIsV1("") && !nameIsV1("V10"));
  printf("%d checks, %d failed\n", total, fails);
  return fails ? 1 : 0;
}
