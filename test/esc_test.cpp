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
  { auto b = buildMute(); CHECK(b == (std::vector<uint8_t>{0xF5, 2, 0x9E, 1})); }   // mute = 9E 01 (bench 2026-12-13), no unmute command
  { Parser ps; auto r = feedAll(ps, {0xF5, 0x03, 0x8A, 0x01, 0x05}); CHECK(r.size() == 1 && r[0].cmd == 0x8A && r[0].data.size() == 2 && r[0].data[1] == 5);
    int n = 0, last = -1; eachSetting(r[0], [&](uint8_t s, uint8_t v) { n++; last = s * 256 + v; }); CHECK(n == 1 && last == 0x0105); }
  { Parser ps; auto r = feedAll(ps, {0xF5, 0x02, 0x99, 0x0B}); CHECK(r.size() == 1 && r[0].cmd == 0x99 && r[0].data[0] == 0x0B); }   // status example
  { Parser ps; auto r = feedAll(ps, {0xF5, 0x09, 0x95, 0x00, 'M', 'a', 'x', ' ', '3', '6', '0'}); int mk = -1; CHECK(r.size() == 1 && modelName(r[0], &mk) == "Max 360" && mk == 0); }
  // the model reply's first byte: Cobra RAD 700i sends 0x03, the RAD 490i 0x00 like the Escorts (name or service decides)
  { Parser ps; auto r = feedAll(ps, {0xF5, 0x09, 0x95, 0x03, 'R', 'A', 'D', ' ', '7', '0', '0'}); int mk = -1; CHECK(r.size() == 1 && modelName(r[0], &mk) == "RAD 700" && mk == 3); }
  // idle speed box: an Escort-family detector shows it only after a speed on this link, others always
  { SpeedSeen s; CHECK(!s.update(true, false)); CHECK(!showSpeedBox(true, s.seen)); CHECK(showSpeedBox(false, s.seen));
    CHECK(s.update(true, true)); CHECK(s.update(true, false)); CHECK(showSpeedBox(true, s.seen));   // stays once seen
    CHECK(!s.update(false, false)); CHECK(!showSpeedBox(true, s.seen));                              // link dropped: forgotten
    CHECK(!s.update(false, true)); CHECK(!s.update(true, false)); }                                  // speed while down doesn't count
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
    Pair theirs = unpack10(&rq[3]); uint8_t ab[10]; pack10(xtea(theirs, ble ? KEYS_BLE_DETECTOR : KEYS_BT), ab);   // a detector answers with its own set
    Packet good; good.cmd = RS_LOGIN_ANSWER; good.data.assign(ab, ab + 10); CHECK(me.verify(good));
    Packet bad = good; bad.data[2] ^= 1; CHECK(!me.verify(bad));
    Login fresh(ble); CHECK(!fresh.verify(good));                                    // never asked, so nothing to trust
    CHECK(me.answer(Packet{RS_LOGIN_REQUEST, {1, 2, 3}}).empty());                  // short challenge: no answer
  }
  // real exchange with our MAXcam 360c (2026-12-13): our challenge and the detector's answer, as sent and received
  { const uint8_t ch[10] = {0x5e, 0x66, 0x23, 0x00, 0x51, 0x20, 0x36, 0x5f, 0x71, 0x00}, an[10] = {0x46, 0x6e, 0x07, 0x45, 0x4e, 0x0a, 0x42, 0x10, 0x74, 0x00};
    Pair got = xtea(unpack10(ch), KEYS_BLE_DETECTOR), want = unpack10(an); CHECK(got.v0 == want.v0 && got.v1 == want.v1);
    uint8_t b[10]; pack10(got, b); CHECK(memcmp(b, an, 10) == 0); }
  // Drive Smarter's login order (esc::LoginSeq), with the exact frames from the S22 snoops of 2026-12-13
  { auto hb = [](const char* h) { std::vector<uint8_t> v; for (; h[0] && h[1]; h += 2) { unsigned x; sscanf(h, "%2x", &x); v.push_back((uint8_t)x); } return v; };
    auto pk = [&](const char* h) { Parser ps; auto r = feedAll(ps, hb(h)); return r; };
    auto mine = [&](const char* a3) { auto b = hb(a3); return unpack10(&b[3]); };   // the app's challenge, to replay it
    // Redline 360c 17:09:01: A3 -> A1 -> A4 -> A2 -> A5 00 -> A1 + A3 01 -> A4 -> A3 00, 94 at 17:09:05
    { LoginSeq q; const Pair m = mine("f50ba349781e373662591a0a00");
      CHECK(q.start(m.v0, m.v1, 1103) == hb("f50ba349781e373662591a0a00"));
      std::vector<std::vector<uint8_t>> out;
      auto r = pk("f50ba1370276135c571b4d3900"); CHECK(r.size() == 1 && q.feed(r[0], 1864, out));
      CHECK(out.size() == 1 && out[0] == hb("f50ba45c663a696c371a345700")); out.clear();
      CHECK(!q.gotA2() && !q.a5Sent() && !q.statusDue(9000));
      r = pk("f50ba2775a4b4e1f4430145201"); CHECK(r.size() == 1 && q.feed(r[0], 1948, out));
      CHECK(q.verified() && out.size() == 1 && out[0] == hb("f502a500")); out.clear();
      r = pk("f50ba16808792b590a4f3b4d00f502a301"); CHECK(r.size() == 2);
      for (auto& x : r) CHECK(q.feed(x, 2103, out));
      CHECK(out.size() == 1 && out[0] == hb("f50ba428072e4f007051652f01") && q.status() == 1 && q.a1Count() == 2); out.clear();
      r = pk("f502a300f501a9"); CHECK(r.size() == 2 && q.feed(r[0], 2250, out) && !q.feed(r[1], 2250, out) && out.empty() && q.status() == 0);
      CHECK(!q.statusDue(1948 + 2999) && q.statusDue(1948 + 3000) && !q.statusDue(1948 + 9000));   // once, 3 s after A5 00
      Packet a2 = pk("f50ba2775a4b4e1f4430145201")[0]; q.feed(a2, 6000, out); CHECK(out.empty()); }   // A5 00 only once
    // Cobra RAD 700i (11:27:24, 16:41:54, 16:42:56): A3 -> A2 -> A5 00, its A1 seconds later -> A4
    const char* cob[3][4] = {{"f50ba3465d6242730551314101", "f50ba203502316236912187b01", "f50ba1416a3f69065f79093f01", "f50ba416617d4911112a756201"},
                             {"f50ba3740e470148533d137001", "f50ba22a5a5a077e577d2b3f00", "f50ba13c4342362d7e4c4c3700", "f50ba40007512f564656632a01"},
                             {"f50ba31062791e573944725e00", "f50ba21b507f0a755c2d542000", "f50ba17c745b64021a18191001", "f50ba4625c6128637359405a01"}};
    for (auto& c : cob) {
      LoginSeq q; const Pair m = mine(c[0]); CHECK(q.start(m.v0, m.v1, 0) == hb(c[0]));
      std::vector<std::vector<uint8_t>> out;
      q.feed(pk(c[1])[0], 130, out); CHECK(q.verified() && out.size() == 1 && out[0] == hb("f502a500")); out.clear();
      q.feed(pk(c[2])[0], 7000, out); CHECK(out.size() == 1 && out[0] == hb(c[3]));
    }
    // a wrong A2 is reported, A5 00 still goes out (the app's order); A2 before any A3 sends nothing
    { LoginSeq q; q.start(1, 2, 0); std::vector<std::vector<uint8_t>> out; Packet b = pk("f50ba2775a4b4e1f4430145201")[0];
      q.feed(b, 10, out); CHECK(q.gotA2() && !q.verified() && out.size() == 1); }
    { LoginSeq q; std::vector<std::vector<uint8_t>> out; q.feed(pk("f50ba2775a4b4e1f4430145201")[0], 10, out); CHECK(out.empty() && !q.statusDue(99999)); }
    CHECK(LoginSeq::buildLoginStatus() == hb("f502a500") && hexBytes(hb("f502a500")) == "f502a500"); }
  // Max 4 re-login every 7.5 s (bench 2026-12-13 20:20, 41_max4_soak): every A1 answered with its A4, the first
  // re-challenge after the login logged in full, the rest counted (a line every 10 min, one at link end)
  { auto hb = [](const char* h) { std::vector<uint8_t> v; for (; h[0] && h[1]; h += 2) { unsigned x; sscanf(h, "%2x", &x); v.push_back((uint8_t)x); } return v; };
    auto pk = [&](const char* h) { Parser ps; return feedAll(ps, hb(h)); };
    LoginSeq q; ReLogin rl; std::vector<std::vector<uint8_t>> out;
    q.start(1, 2, 0); q.feed(pk("f50ba2775a4b4e1f4430145201")[0], 50, out); out.clear();
    CHECK(rl.logIt(q.done(), RS_LOGIN_REQUEST, 100) && rl.n == 0);   // during the login: always logged, not counted
    CHECK(q.statusDue(3050) && q.done());
    const char* a1[3] = {"f50ba12212443a4c01132f1b01", "f50ba11e7b6808413e5a093900", "f50ba13f737a513e6c6e272800"};
    const char* a4[3] = {"f50ba434670f55520006391300", "f50ba4570412183808215d7e00", "f50ba44a5b2945605f66716101"};   // the display's answers on the bench
    int logged = 0, answered = 0; uint32_t t = 700254;
    for (int i = 0; i < 32; i++, t += 7500) {
      auto r = pk(i < 3 ? a1[i] : a1[i % 3]);
      const bool full = rl.logIt(q.done(), r[0].cmd, t); q.feed(r[0], t, out);
      if (i < 3) CHECK(out.size() == 1 && out[0] == hb(a4[i]));
      answered += (int)out.size(); out.clear();
      for (const char* s : {"f502a301", "f502a300"}) { auto st = pk(s); const bool f2 = rl.logIt(q.done(), st[0].cmd, t + 100); q.feed(st[0], t + 100, out); if (f2) logged++; }
      if (full) logged++;
    }
    CHECK(answered == 32 && rl.n == 32 && logged == 3);              // the first A1 and its two A3s, nothing more
    CHECK(rl.reportDue(700254 + 599999) == 0 && rl.reportDue(700254 + 600000) == 32 && rl.reportDue(700254 + 1300000) == 0);
    ReLogin one; one.logIt(true, RS_LOGIN_REQUEST, 0); CHECK(one.reportDue(999999) == 0); }   // a single one: logged already, no count
  // ---- new models, S22 snoop of Drive Smarter 2026-12-13 18:09 to 18:22, notifications as received
  { auto hb = [](const char* h) { std::vector<uint8_t> v; for (; h[0] && h[1]; h += 2) { unsigned x; sscanf(h, "%2x", &x); v.push_back((uint8_t)x); } return v; };
    // notifications through esc::feedNotify, as escRx does; returns the packets, counts the dropped notifications
    auto notes = [&](Parser& ps, std::initializer_list<const char*> ns, int* dropped = nullptr) {
      std::vector<Packet> o; for (const char* n : ns) { auto b = hb(n);
        if (!feedNotify(ps, b.data(), b.size(), [&](const Packet& p) { o.push_back(p); }) && dropped) (*dropped)++; }
      return o; };
    auto mine = [&](const char* a3) { auto b = hb(a3); return unpack10(&b[3]); };
    // Max 4 (..56:83, 18:10:53): the first A3 got no answer, the app sent it again 2.4 s later, A1 and A2 came together
    // split over two notifications, A4 went out, then A3 00 before any A5, A6 01, A7 and non-F5 notifications.
    { LoginSeq q; Parser ps; const char* A3 = "f50ba373442b297e440b237d01"; const Pair m = mine(A3);
      CHECK(q.start(m.v0, m.v1, 53976) == hb(A3));
      CHECK(q.resendDue(53976 + 2399).empty() && q.resendDue(56384) == hb(A3) && q.resent() && q.resendDue(60000).empty());   // once
      std::vector<std::vector<uint8_t>> out;
      auto r = notes(ps, {"f50ba10360261e6f282b715300f50ba26c416344", "1d7964521a01"}); CHECK(r.size() == 2);
      for (auto& x : r) CHECK(q.feed(x, 56625, out));
      // the A4 is the app's byte for byte (it sent it at 18:10:58.130), A2 checks out, A5 00 goes out after it
      CHECK(q.verified() && out.size() == 2 && out[0] == hb("f50ba4752b782e4e6f43775000") && out[1] == hb("f502a500")); out.clear();
      int dropped = 0;
      r = notes(ps, {"f502a300f50182f5038a0100f502a601f501a7", "abe4fc09c91eb0b45e654564995a92a024eb42", "ded21f6ebacd325efd4e000000000000000000",
                     "00000000000000000000000000000000000000", "00000000000000000000000000000000000000"}, &dropped);
      CHECK(dropped == 4 && r.size() == 5 && r[0].cmd == RS_LOGIN_STATUS && r[1].cmd == RS_ALERTS && r[2].cmd == RS_SETTINGS && r[3].cmd == 0xA6 && r[4].cmd == 0xA7);
      for (auto& x : r) q.feed(x, 58243, out);
      CHECK(out.empty() && q.status() == 0 && q.a1Count() == 1);
      // an A2 for a challenge we never sent (the app's third A3) changes nothing
      r = notes(ps, {"f50ba20d774047495768487f00"}); CHECK(r.size() == 1 && q.feed(r[0], 62090, out) && out.empty() && q.verified());
      CHECK(!q.statusDue(56625 + 2999) && q.statusDue(56625 + 3000)); }
    // ---- Max 4 garbage settings (bench 2026-12-14b 18:58:43): setting 02: 3 -> 166, 01: 0 -> 45, 0d: 4 -> 107, 02: 166 -> 153,
    // 01: 45 -> 130, then 1b=243 03=245, all in one packet 30 s after a relink, nothing written. The raw bytes weren't
    // captured (trace off), so the frame is rebuilt from those pairs.
    { // the Max 4's real dump that link (20 pairs, f5 29 8a ...), the MaxCam's, a Cobra's and the one-pair echo are taken
      const char* max4 = "f5298a01000203040006020703080309030a000d040e000f011001132314001500160317011a0123012a01";
      Parser ps; auto r = notes(ps, {max4}); CHECK(r.size() == 1 && r[0].cmd == RS_SETTINGS && r[0].data.size() == 40 && settingsValid(r[0]));
      Parser p2; r = notes(p2, {"f52b8a01000204040006060703080309040a000d000e000f01100113001400150016031701", "1a011b011c002300"});
      CHECK(r.size() == 1 && settingsValid(r[0]));
      Parser p3; r = notes(p3, {"f5158a010a020307000a000e00100113001400150016"}); CHECK(r.size() == 0);   // still open (21 bytes of 21+2)
      r = notes(p3, {"07"}); CHECK(r.size() == 1 && settingsValid(r[0]));                                  // Cobra 01=10 .. 16=7
      Parser p4; r = notes(p4, {"f5038a0105"}); CHECK(r.size() == 1 && settingsValid(r[0]));
      // a Redline 360c's dump (bench 2026-12-30): 1b (arrow mode) comes between 06 and 07, so the order is free
      Parser p5; r = notes(p5, {"f52b8a01000204040006071b020703080309030a", "000d000e000f011001132814001500160117011a", "011c002301"});
      CHECK(r.size() == 1 && r[0].data.size() == 42 && settingsValid(r[0]) && r[0].data[8] == ST_ARROW_MODE && r[0].data[9] == 2);
      Packet w = r[0]; w.data[10] = ST_ARROW_MODE; CHECK(!settingsValid(w)); }                                // the same number twice
    { // the garbage pairs: numbers sent twice, and values past what the display knows
      Packet g; g.cmd = RS_SETTINGS; g.data = hb("02a6012d0d6b029901821bf303f5"); CHECK(!settingsValid(g));
      g.data = hb("02a6012d0d6b02990182"); CHECK(!settingsValid(g));
      g.data = hb("1bf303f5"); CHECK(!settingsValid(g));                                                  // arrow mode 243 (no number twice here)
      g.data = hb("01800205"); CHECK(!settingsValid(g));                                                  // sensitivity 128
      g.data = hb("1b05"); CHECK(!settingsValid(g)); g.data = hb("160803"); CHECK(!settingsValid(g));     // arrow mode 5, odd length
      g.data = hb("01020101"); CHECK(!settingsValid(g)); g.data = hb("4001"); CHECK(!settingsValid(g)); g.data.clear(); CHECK(!settingsValid(g));
      g.data = hb("0100132a14ff"); CHECK(settingsValid(g));                                               // unknown ranges: any value
      g.cmd = RS_STATUS; g.data = hb("0105"); CHECK(!settingsValid(g)); }
    { // a stray F5 after a frame in the same notification no longer opens a packet, and a junk 8A that opens anyway
      // (a notification that happens to start with F5) and swallows the next junk notification is refused whole
      Parser ps; auto r = notes(ps, {"f50799038274" "0e321e" "12f51d8a02a6012d0d6b02990182"}); CHECK(r.size() == 1 && r[0].cmd == RS_STATUS && ps.idle());
      Parser p2; r = notes(p2, {"f5119900f5", "1d"}); CHECK(r.empty());                                  // F5 11 99 00 F5 1D: still open
      Parser p3; r = notes(p3, {"f5038a01", "05f5" "0d"}); CHECK(r.size() == 1 && settingsValid(r[0]) && !p3.idle());   // F5 right after: kept
      Parser p4; r = notes(p4, {"f50f8a02a6012d0d6b02990182", "1bf303f5ab"}); CHECK(r.size() == 1 && r[0].cmd == RS_SETTINGS && !settingsValid(r[0]));
      Parser p5; r = notes(p5, {"f5ff8a0100", "f502990b"}); CHECK(r.size() == 1 && r[0].cmd == RS_STATUS);   // bad length: the rest of that one dropped
      Parser p6; r = notes(p6, {"f503128a0101f5029e01"}); CHECK(r.empty() && p6.idle()); }                  // bad command byte: rest dropped
    // the app's second Max 4 A3 / A2 pair checks out with the same keys
    { Login l(true); const Pair m = mine("f50ba3754b65775654230f2c01"); auto a3 = l.request(m.v0, m.v1); CHECK(a3 == hb("f50ba3754b65775654230f2c01"));
      Parser ps; auto r = notes(ps, {"f50ba255426f51294041592d01"}); CHECK(r.size() == 1 && l.verify(r[0])); }
    // an answered A3 is never resent
    { LoginSeq q; q.start(1, 2, 0); std::vector<std::vector<uint8_t>> out; Parser ps;
      q.feed(notes(ps, {"f50ba10360261e6f282b715300"})[0], 500, out); CHECK(q.resendDue(5000).empty() && !q.resent()); }
    // Cobra RAD 490i (..c0:8e, 18:09:55): A3, A2, A5 00, A1 1 s later, A4, A3 00, then A6 03 (harmless)
    { LoginSeq q; Parser ps; const char* A3 = "f50ba3501a0762527e510c6c00"; const Pair m = mine(A3);
      CHECK(q.start(m.v0, m.v1, 55798) == hb(A3));
      std::vector<std::vector<uint8_t>> out;
      auto r = notes(ps, {"f50ba21a020e5b5a74634c0e01"}); CHECK(r.size() == 1 && q.feed(r[0], 55893, out));
      CHECK(q.verified() && out.size() == 1 && out[0] == hb("f502a500")); out.clear();
      r = notes(ps, {"f50ba12f69723f333859220601"}); CHECK(r.size() == 1 && q.feed(r[0], 56914, out));
      CHECK(out.size() == 1 && out[0] == hb("f50ba471436841165a4f060400")); out.clear();
      r = notes(ps, {"f502a300", "f502a603"}); CHECK(r.size() == 2 && q.feed(r[0], 56983, out) && !q.feed(r[1], 57004, out) && out.empty() && q.status() == 0);
      CHECK(q.resendDue(60000).empty() && q.statusDue(55893 + 3000)); }
    // a non-F5 notification is dropped whole, even with an F5 inside; one that continues an open packet is kept
    { Parser ps; int d = 0; auto r = notes(ps, {"12f50582740e3216", "f50582740e3216"}, &d); CHECK(d == 1 && r.size() == 1 && r[0].cmd == RS_ALERTS);
      r = notes(ps, {"f5298a0100020304", "0006020703"}, &d); CHECK(d == 1 && r.empty() && !ps.idle()); }
    // Max 4 info replies: model (maker 00), version with no closing 00 (and the next packet in the same notification),
    // GPS fitted, the 84 00 dump over three notifications (20 pairs), sensitivity values 00 01 05 06 (the MaxCam's)
    { Parser ps; auto r = notes(ps, {"f50895004d4158203400"}); int mk = -1;
      CHECK(r.size() == 1 && modelName(r[0], &mk) == "MAX 4" && mk == 0 && !muteToggles(mk, "MAX 4") && arrowsForModel("MAX 4") == HAS_ARROWS_NO);
      CHECK(!nameIsCobra("MAX 4") && gpsFitted("MAX 4") == -1 && cobraHasColor("MAX 4"));
      r = notes(ps, {"f50e924031302e3035305c332e303036f50182"}); CHECK(r.size() == 2 && versionText(r[0]) == "10.050\\3.006" && r[1].cmd == RS_ALERTS);
      r = notes(ps, {"f5028101"}); CHECK(r.size() == 1 && r[0].cmd == RS_GPS_EQUIPPED && gpsFitted("MAX 4", r[0].data[0]) == 1);
      r = notes(ps, {"f5298a01000203040006020703080309030a000d", "040e000f011001132314001500160317011a0123", "012a01"});
      int n = 0, sens = -1, col = -1, arrows = -1; CHECK(r.size() == 1);
      if (r.size() == 1) eachSetting(r[0], [&](uint8_t s, uint8_t v) { n++; if (s == ST_SENSITIVITY) sens = v; if (s == ST_COLOR) col = v; if (s == ST_ARROW_MODE) arrows = v; });
      CHECK(n == 20 && sens == 0 && !strcmp(sensName(sens), "Auto") && col == COL_BLUE && arrows == -1);
      r = notes(ps, {"f5068b0100010506"}); CHECK(r.size() == 1 && r[0].cmd == RS_SETTING_INFO);
      for (size_t i = 1; i < r[0].data.size(); i++) CHECK(sensName(r[0].data[i]) != nullptr);
      r = notes(ps, {"f502f0d1"}); CHECK(r.size() == 1 && r[0].cmd == RS_UNSUPPORTED && r[0].data[0] == 0xD1); }   // D1 00 -> F0 D1 (we never send D1)
    // RAD 490i info replies: maker 00 (not 03), still a Cobra by name; version with 00; no GPS; 82 01 -> 8B and an 8A
    // with the current value; band block 5 bytes, MultaRadar off
    { Parser ps; auto r = notes(ps, {"f50b9500524144203439306900"}); int mk = -1;
      CHECK(r.size() == 1 && modelName(r[0], &mk) == "RAD 490i" && mk == 0);
      CHECK(muteToggles(mk, "RAD 490i") && nameIsCobra("RAD 490i") && nameIsRad490("RAD 490i") && arrowsForModel("RAD 490i") == HAS_ARROWS_NO);
      CHECK(nameIsEscort("RAD 490i") && displayName("RAD 490i") == "RAD 490i" && displayName("Cobra RAD 490i") == "RAD 490i");
      CHECK(!cobraHasColor("RAD 490i") && cobraHasColor("RAD 700i") && gpsFitted("RAD 490i") == 0 && gpsFitted("RAD 700i") == -1);
      CHECK(!cobraSettingOk(ST_COBRA_COLOR, 1, false) && cobraSettingOk(ST_COBRA_COLOR, 1, true) && cobraSettingOk(ST_COBRA_QUIET_DRIVE, 1, false));
      r = notes(ps, {"f50c92404d302e312e312e313000"}); CHECK(r.size() == 1 && versionText(r[0]) == "M0.1.1.10");
      r = notes(ps, {"f5028100"}); CHECK(r.size() == 1 && r[0].cmd == RS_GPS_EQUIPPED && gpsFitted("RAD 490i", r[0].data[0]) == 0 && gpsFitted("Cobra X", 0) == 0);
      r = notes(ps, {"f5078b01000708090a", "f5038a0108"}); int sens = -1; CHECK(r.size() == 2 && r[0].cmd == RS_SETTING_INFO && r[1].cmd == RS_SETTINGS);
      for (size_t i = 1; i < r[0].data.size(); i++) CHECK(cobraSensName(r[0].data[i]) != nullptr);
      eachSetting(r[1], [&](uint8_t s, uint8_t v) { if (s == ST_SENSITIVITY) sens = v; }); CHECK(!strcmp(cobraSensName(sens), "Medium"));
      r = notes(ps, {"f51b8a0108020307010a010e001319140015002401250029002b002c00"}); int am = -1, qd = -1, c16 = -1, n = 0; CHECK(r.size() == 1);
      eachSetting(r[0], [&](uint8_t s, uint8_t v) { n++; if (s == ST_COBRA_AUTO_MUTE) am = v; if (s == ST_COBRA_QUIET_DRIVE) qd = v; if (s == ST_COBRA_COLOR) c16 = v; });
      CHECK(n == 13 && am == 1 && qd == 0 && c16 == -1);
      r = notes(ps, {"f5068c2600000000"}); CobraBands c; CHECK(r.size() == 1 && cobraBandsFrom(r[0], c));
      CHECK(cobraBandOn(c, CB_LASER) == 1 && cobraBandOn(c, CB_K) == 1 && cobraBandOn(c, CB_KA_SW) == 1 && cobraBandOn(c, CB_MULTI) == 0);
      CHECK(buildBandsSet(cobraBandsWith(c, CB_MULTI, true)) == hb("f506852600000006")); }
    // the Max 4's 6-byte band block is not a Cobra block
    { Parser ps; auto r = notes(ps, {"f5078c22023a790000"}); CobraBands c; CHECK(r.size() == 1 && !cobraBandsFrom(r[0], c)); }
    // adverts as captured (AD structures): M2 rejected, Max 4 / RAD 490i / MaxCam kept
    { struct Adv { std::string name; bool esc = false, cobra = false, cam = false; };
      auto adv = [&](std::initializer_list<const char*> parts) {   // ADV_IND + scan response, merged like NimBLE does
        Adv a; for (const char* h : parts) { auto b = hb(h);
          for (size_t i = 0; i + 1 < b.size() && b[i]; i += b[i] + 1) {
            const uint8_t L = b[i], t = b[i + 1]; if (i + 1 + L > b.size()) break;
            if (t == 0x08 || t == 0x09) a.name.assign((const char*)&b[i + 2], L - 1);
            if (t == 0x06 || t == 0x07) for (size_t u = i + 2; u + 16 <= i + 1 + L; u += 16) {
              char s[37]; const uint8_t* x = &b[u];                    // little-endian on air
              snprintf(s, sizeof s, "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x", x[15], x[14], x[13], x[12], x[11], x[10],
                       x[9], x[8], x[7], x[6], x[5], x[4], x[3], x[2], x[1], x[0]);
              if (!strcmp(s, UUID_SERVICE)) a.esc = true;
              if (!strcmp(s, UUID_COBRA_SERVICE)) a.cobra = true;
              if (!strcmp(s, UUID_MAXCAM_SERVICE)) a.cam = true; } } }
        return a; };
      Adv m2 = adv({"0201061106a030a969be3e688568440229a48f662a051224003c00", "03084d32110660dd0deab6d091a9a846bb8d8b556bc4"});
      CHECK(m2.name == "M2" && m2.cobra && m2.cam && !m2.esc);
      CHECK(advIsCamera(m2.name, m2.esc, m2.cam) && !nameIsEscort(m2.name) && !nameIsEscort("Cobra M2") && !nameIsEscort("Escort M2") && nameIsCamera("ESCORT M2"));
      Adv m2a = adv({"0201061106a030a969be3e688568440229a48f662a051224003c00"}); CHECK(m2a.name.empty() && !advIsCamera(m2a.name, m2a.esc, m2a.cam) && !nameIsEscort(m2a.name));   // no name yet: not listed either
      Adv m2s = adv({"03084d32110660dd0deab6d091a9a846bb8d8b556bc4"}); CHECK(advIsCamera(m2s.name, m2s.esc, m2s.cam));
      Adv mx4 = adv({"020106110744a37a83e09b6abeab42ee31e92de2b5", "06094d41582034020a00051250006800"});
      CHECK(mx4.name == "MAX 4" && mx4.esc && !advIsCamera(mx4.name, mx4.esc, mx4.cam) && nameIsEscort(mx4.name) && displayName(mx4.name) == "Max 4");
      Adv r49 = adv({"090952414420343930690201061106a030a969be3e688568440229a48f662a", "1106a030a969be3e688568440229a48f662a020a00051250006800"});
      CHECK(r49.name == "RAD 490i" && r49.cobra && !advIsCamera(r49.name, r49.esc, r49.cam) && nameIsEscort(r49.name));
      CHECK(!advIsCamera("MAXcam360", true, true) && !advIsCamera("ESCORT MAXcam 360c", true, false) && !advIsCamera("MAXcam360", false, true));
      CHECK(!advIsCamera("REDLINE 360c", true, false) && !advIsCamera("RAD 700i", false, false) && advIsCamera("", false, true)); }
    // picker label "initial support": Max 4 and RAD 490i only
    CHECK(initialSupport("MAX 4") && initialSupport("Max 4") && initialSupport("RAD 490i") && !initialSupport("REDLINE 360c") && !initialSupport("RAD 700i") && !initialSupport("MAXcam360")); }
  CHECK(nameIsEscort("RAD 480i") && nameIsCobra("RAD 480i") && nameIsRad490("RAD 480i") && displayName("RAD 480i") == "RAD 480i");
  CHECK(nameIsEscort("DualPro 360") && !nameIsCobra("DualPro 360") && nameIsDualPro("DualPro 360") && displayName("DualPro 360") == "DualPro 360");
  CHECK(!muteToggles(2, "DualPro 360") && arrowsForModel("DualPro 360") == HAS_ARROWS_YES && arrowsForModel("RAD 480i") == HAS_ARROWS_NO);
  CHECK(nameIsEscort("MAX 360 MKII") && nameIsEscort("MAX 3") && nameIsEscort("REDLINE Ci 360c"));
  CHECK(nameLooksEscort("MAX 360c") && nameLooksEscort("Redline 360c") && nameLooksEscort("ESCORT Live") && !nameLooksEscort("R8W") && !nameLooksEscort("DS1"));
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
  // Cobra RAD 700i mode names (setting 01), verified from Drive Smarter's writes: Auto 0, Low 7, Medium 8, High 9, Extreme 10
  CHECK(!strcmp(cobraSensName(10), "Extreme") && !strcmp(cobraSensName(9), "High") && !strcmp(cobraSensName(8), "Medium") &&
        !strcmp(cobraSensName(7), "Low") && !strcmp(cobraSensName(0), "Auto") && !cobraSensName(6) && !cobraSensName(11) && !cobraSensName(1));
  CHECK(!strcmp(sensNameFor(10, true), "Extreme") && !sensNameFor(10, false) && !strcmp(sensNameFor(6, false), "AutoLoK") && !sensNameFor(6, true));
  CHECK(!strcmp(sensNameFor(0, true), "Auto") && !strcmp(sensNameFor(0, false), "Auto"));
  // Cobra mode write (Drive Smarter snoop 16:43): F5 03 83 01 <val>, the long press steps Auto, Low, Medium, High, Extreme
  CHECK(buildSettingSet(ST_SENSITIVITY, 0) == (std::vector<uint8_t>{0xF5, 0x03, 0x83, 0x01, 0x00}));
  CHECK(buildSettingSet(ST_SENSITIVITY, 7) == (std::vector<uint8_t>{0xF5, 0x03, 0x83, 0x01, 0x07}));
  CHECK(buildSettingSet(ST_SENSITIVITY, 8) == (std::vector<uint8_t>{0xF5, 0x03, 0x83, 0x01, 0x08}));
  CHECK(buildSettingSet(ST_SENSITIVITY, 9) == (std::vector<uint8_t>{0xF5, 0x03, 0x83, 0x01, 0x09}));
  CHECK(buildSettingSet(ST_SENSITIVITY, 10) == (std::vector<uint8_t>{0xF5, 0x03, 0x83, 0x01, 0x0A}));
  CHECK(cobraSensNext(0) == 7 && cobraSensNext(7) == 8 && cobraSensNext(8) == 9 && cobraSensNext(9) == 10 && cobraSensNext(10) == 0);
  CHECK(cobraSensNext(-1) == -1 && cobraSensNext(6) == 0 && cobraSensNext(200) == 0);   // not read: nothing; unknown: start at Auto
  // the screen follows the detector's report: 8A 01 09 after the write names High
  { Parser ps; auto r = feedAll(ps, {0xF5, 0x05, 0x8A, 0x01, 0x09, 0x29, 0x01}); int sv = -1; CHECK(r.size() == 1);
    if (r.size() == 1) eachSetting(r[0], [&](uint8_t s, uint8_t v) { if (s == ST_SENSITIVITY) sv = v; });
    CHECK(sv == 9 && !strcmp(sensNameFor(sv, true), "High")); }
  // Cobra Quiet Drive (setting 29, Drive Smarter snoop 16:43): F5 03 83 29 01 on, F5 03 83 29 00 off; read back in 8A
  CHECK(ST_COBRA_QUIET_DRIVE == 0x29);
  CHECK(buildSettingSet(ST_COBRA_QUIET_DRIVE, 1) == (std::vector<uint8_t>{0xF5, 0x03, 0x83, 0x29, 0x01}));
  CHECK(buildSettingSet(ST_COBRA_QUIET_DRIVE, 0) == (std::vector<uint8_t>{0xF5, 0x03, 0x83, 0x29, 0x00}));
  { Parser ps; auto r = feedAll(ps, {0xF5, 0x05, 0x8A, 0x01, 0x0A, 0x29, 0x00}); int q = -1; CHECK(r.size() == 1);
    if (r.size() == 1) eachSetting(r[0], [&](uint8_t s, uint8_t v) { if (s == ST_COBRA_QUIET_DRIVE) q = v; });
    CHECK(q == 0); }
  // Cobra settings page (Drive Smarter 2026-12-13 16:43): auto mute 07, display color 16, only verified values go out
  CHECK(buildSettingSet(ST_COBRA_AUTO_MUTE, 1) == (std::vector<uint8_t>{0xF5, 0x03, 0x83, 0x07, 0x01}));
  CHECK(buildSettingSet(ST_COBRA_AUTO_MUTE, 0) == (std::vector<uint8_t>{0xF5, 0x03, 0x83, 0x07, 0x00}));
  CHECK(buildSettingSet(ST_COBRA_COLOR, 6) == (std::vector<uint8_t>{0xF5, 0x03, 0x83, 0x16, 0x06}));
  CHECK(!strcmp(cobraColorName(1), "Red") && !strcmp(cobraColorName(2), "Green") && !strcmp(cobraColorName(3), "Blue") &&
        !strcmp(cobraColorName(6), "Yellow") && !strcmp(cobraColorName(7), "White") && !cobraColorName(0) && !cobraColorName(4));
  CHECK(cobraColorNext(1) == 2 && cobraColorNext(3) == 6 && cobraColorNext(6) == 7 && cobraColorNext(7) == 1 && cobraColorNext(-1) == -1 && cobraColorNext(4) == 1);
  CHECK(cobraSettingOk(0x01, 10) && cobraSettingOk(0x01, 0) && !cobraSettingOk(0x01, 6) && cobraSettingOk(0x07, 1) && !cobraSettingOk(0x07, 2) &&
        cobraSettingOk(0x29, 0) && cobraSettingOk(0x16, 7) && !cobraSettingOk(0x16, 0) && !cobraSettingOk(0x13, 45) && !cobraSettingOk(0x25, 1));
  // the start of the 16:56 8A dump F5 23 8A 01 0A 02 03 07 00 0A 00 0E 00 10 01 13 00 14 00 ..., shortened to its first 8 pairs
  { Parser ps; auto r = feedAll(ps, {0xF5, 0x11, 0x8A, 0x01, 0x0A, 0x02, 0x03, 0x07, 0x00, 0x0A, 0x00, 0x0E, 0x00, 0x10, 0x01, 0x13, 0x00, 0x14, 0x00});
    int sens = -1, am = -1, n = 0; CHECK(r.size() == 1);
    if (r.size() == 1) eachSetting(r[0], [&](uint8_t s, uint8_t v) { n++; if (s == ST_SENSITIVITY) sens = v; if (s == ST_COBRA_AUTO_MUTE) am = v; });
    CHECK(n == 8 && sens == 10 && am == 0); }
  // band block: read F5 01 86, reply F5 06 8C b0 00 00 00 b4, write F5 06 85 b0 00 00 00 b4 (read-modify-write)
  CHECK(build(RQ_BANDS) == (std::vector<uint8_t>{0xF5, 0x01, 0x86}));
  { Parser ps; auto r = feedAll(ps, {0xF5, 0x06, 0x8C, 0x26, 0x00, 0x00, 0x00, 0x06}); CobraBands c; CHECK(r.size() == 1 && cobraBandsFrom(r[0], c));
    CHECK(c.b[0] == 0x26 && c.b[4] == 0x06);
    CHECK(cobraBandOn(c, CB_LASER) == 1 && cobraBandOn(c, CB_K) == 1 && cobraBandOn(c, CB_KA_SW) == 1 && cobraBandOn(c, CB_MULTI) == 1);
    // the app's verified writes from the default 0x26: laser off 0x06, Ka Super Wide off 0x22, Ka off 0x24
    CHECK(buildBandsSet(cobraBandsWith(c, CB_LASER, false)) == (std::vector<uint8_t>{0xF5, 0x06, 0x85, 0x06, 0x00, 0x00, 0x00, 0x06}));
    CHECK(buildBandsSet(cobraBandsWith(c, CB_KA_SW, false)) == (std::vector<uint8_t>{0xF5, 0x06, 0x85, 0x22, 0x00, 0x00, 0x00, 0x06}));
    CHECK(buildBandsSet(cobraBandsWith(c, CB_K, false)) == (std::vector<uint8_t>{0xF5, 0x06, 0x85, 0x24, 0x00, 0x00, 0x00, 0x06}));
    CHECK(buildBandsSet(cobraBandsWith(c, CB_MULTI, false)) == (std::vector<uint8_t>{0xF5, 0x06, 0x85, 0x26, 0x00, 0x00, 0x00, 0x00}));
    CHECK(cobraBandsWith(c, CB_LASER, true).b[0] == 0x26);                                         // already on: unchanged
    CobraBands e = c; e.b[0] = 0x27;                                                                 // bit 0 ("expand", inferred) kept
    CHECK(buildBandsSet(cobraBandsWith(e, CB_LASER, false)) == (std::vector<uint8_t>{0xF5, 0x06, 0x85, 0x07, 0x00, 0x00, 0x00, 0x06}));
    CHECK(buildBandsSet(cobraBandsWith(cobraBandsWith(c, CB_LASER, false), CB_LASER, true)) == (std::vector<uint8_t>{0xF5, 0x06, 0x85, 0x26, 0x00, 0x00, 0x00, 0x06})); }
  // MultaRadar turned off in the Cobra's own menu (17:03:02): b4 06 -> 00. The app's MRCD / MRCT writes 02 and 04: shown as 2.
  { Parser ps; auto r = feedAll(ps, {0xF5, 0x06, 0x8C, 0x26, 0x00, 0x00, 0x00, 0x00}); CobraBands c; CHECK(r.size() == 1 && cobraBandsFrom(r[0], c));
    CHECK(cobraBandOn(c, CB_MULTI) == 0 && cobraBandOn(c, CB_LASER) == 1);
    CHECK(buildBandsSet(cobraBandsWith(c, CB_MULTI, true)) == (std::vector<uint8_t>{0xF5, 0x06, 0x85, 0x26, 0x00, 0x00, 0x00, 0x06}));
    c.b[4] = 0x02; CHECK(cobraBandOn(c, CB_MULTI) == 2); c.b[4] = 0x04; CHECK(cobraBandOn(c, CB_MULTI) == 2); }
  { Parser ps; auto r = feedAll(ps, {0xF5, 0x05, 0x8C, 0x26, 0x00, 0x00, 0x00}); CobraBands c; CHECK(r.size() == 1 && !cobraBandsFrom(r[0], c)); }   // short: ignored
  // review M4: a packet left open by junk that started with F5 is dropped once STALE_MS have passed, so it can't take in
  // the next real notification; a real packet split over notifications 40 ms apart still comes through
  { auto hb = [](const char* h) { std::vector<uint8_t> v; for (; h[0] && h[1]; h += 2) { unsigned x; sscanf(h, "%2x", &x); v.push_back((uint8_t)x); } return v; };
    auto tn = [&](Parser& ps, const char* h, uint32_t t, std::vector<Packet>& o) { auto b = hb(h); return feedNotify(ps, b.data(), b.size(), [&](const Packet& p) { o.push_back(p); }, t); };
    { Parser ps; std::vector<Packet> o;                             // Max 4 A1 + A2 split over two notifications, 40 ms apart
      tn(ps, "f50ba10360261e6f282b715300f50ba26c416344", 1000, o); tn(ps, "1d7964521a01", 1040, o);
      CHECK(o.size() == 2 && o[1].cmd == RS_LOGIN_ANSWER); }
    { Parser ps; std::vector<Packet> o;                             // junk F5 30 99 ... leaves a packet open
      tn(ps, "f53099a1b2c3", 5000, o); CHECK(o.empty() && !ps.idle());
      CHECK(tn(ps, "f502990b", 5000 + Parser::STALE_MS + 1, o) && o.size() == 1 && o[0].cmd == RS_STATUS && o[0].data.size() == 1);
      Parser p2; std::vector<Packet> o2; tn(p2, "f53099a1b2c3", 5000, o2);
      CHECK(!tn(p2, "1122f502990b", 5000 + Parser::STALE_MS + 1, o2) && o2.empty() && p2.idle());   // stale, then not F5: dropped whole
      Parser p3; std::vector<Packet> o3; tn(p3, "f53099a1b2c3", 5000, o3); tn(p3, "f502990b", 5050, o3);
      CHECK(o3.empty() && !p3.idle()); }                            // within STALE_MS: still taken as the open packet's bytes
    { Parser ps; std::vector<Packet> o; tn(ps, "f502990b", 0xFFFFFFF0u, o); tn(ps, "f502990f", 0x10, o); CHECK(o.size() == 2); } }   // millis wrap
  printf(fails ? "%d FAILED\n" : "all escort tests passed\n", fails);
  return fails != 0;
}
