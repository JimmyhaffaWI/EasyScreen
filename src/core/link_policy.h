// link_policy.h - how the display gets (back) to its detector, and the bookkeeping that shows how well it does: retry
// cadence, pairing back-off, the supervision timeout we allow, error names, per-run timings ("[link] boot->connected
// 2.1s ->ready 3.0s") and the counters behind USB !linkstats. No Arduino code: test/host_test.cpp checks it on a PC.
//
// The rule the car sets: power goes away with no warning, for the display, the detector or both. Nothing here may
// depend on a clean disconnect. So: keep trying almost without a gap (a detector that comes back, or one that only
// advertises in short bursts right after it lost us, is caught at once), and keep the link's supervision timeout short
// so a detector notices a dead link within seconds instead of holding it.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstddef>

namespace lk {

// ---- reconnect cadence
// The first minute of a run of tries (after boot, a pick or a drop) the next try starts almost at once, so the
// initiator listens nearly all the time. After that a short pause between tries (still at least 80 % listening with a
// 5 s connect window): a detector switched off for hours is found within about a second of coming back.
static const uint32_t FAST_MS = 60000;
static const uint32_t FAST_WAIT_MS = 100, SLOW_WAIT_MS = 1000;
static const int DIRECT_TIMEOUT_S = 5;          // one connect try to a known address
inline uint32_t retryWaitMs(uint32_t sinceRunMs) { return sinceRunMs < FAST_MS ? FAST_WAIT_MS : SLOW_WAIT_MS; }

// ---- pairing back-off after a refused or failed pairing
// Uniden: the R8W answers retries every few seconds with SMP "repeated attempts", so 10 s doubling to 60 s.
// Escort family (Redline, MaxCam, Cobra): we pair anew on every connect, and a refusal right after a power cut is the
// detector still busy with the old link, so 2 s doubling to 8 s.
inline uint32_t pairBackoffMs(uint32_t prev, bool escort) {
  const uint32_t first = escort ? 2000 : 10000, cap = escort ? 8000 : 60000;
  if (!prev) return first;
  return prev * 2 > cap ? cap : prev * 2;
}

// A failed pairing shown as refused (REFUSED on screen, "Pairing refused" in the picker), or retried quietly first. The
// Escort family pairs anew on every connect, and a MaxCam 360c dropped the first pairing after 2 of 5 relinks (err 7,
// bench 2026-12-13 20:00 and 20:07) while the retry 2 s later worked: the screen flashed "Pairing refused" for nothing.
// So an Escort-family pairing shows refused only from the second failure in a row. Unidens as before (the first).
inline bool showRefused(bool escort, int failsInRow) { return !escort || failsInRow >= 2; }

// ---- link security after pairing
// What the Escort detectors ask for (S22 snoops 2026-12-13: Redline 360c 19:26:37, Max 360c MKII 19:00:20 and every
// MKII pairing after 22:00): LE Secure Connections, bonding, Just Works. The detector answers the pairing request as
// NoInputNoOutput, MITM 0, SC 1, keys ENC and ID both ways; the phone's MITM request doesn't change that (its key is
// unauthenticated). The account characteristic refuses a write with ATT 05 until the link is encrypted. The display
// pairs the same way (NoInputNoOutput, bonding, SC, no MITM). But NimBLE's secureConnection() also wakes on the MTU
// exchange's event with rc 0, so "pair: ok" could come before encryption. Nothing is written until the link says
// encrypted: one more wait for the pairing in progress, then the link is dropped.
enum SecNext : uint8_t { SEC_GO, SEC_AGAIN, SEC_FAIL };
inline SecNext secNext(bool paired, bool connected, bool encrypted, int waits) {
  if (!paired || !connected) return SEC_FAIL;
  if (encrypted) return SEC_GO;
  return waits < 1 ? SEC_AGAIN : SEC_FAIL;
}
// "encrypted, Just Works (no MITM), bonded, key 16" for the log.
inline void secDesc(char* out, size_t n, bool encrypted, bool authenticated, bool bonded, unsigned keySize) {
  snprintf(out, n, "%s, %s, %s, key %u", encrypted ? "encrypted" : "NOT encrypted",
           authenticated ? "authenticated (MITM)" : "Just Works (no MITM)", bonded ? "bonded" : "not bonded", keySize);
}

// ---- supervision timeout
// A detector that loses the display without a disconnect (power cut) holds the dead link until this runs out, and
// doesn't advertise meanwhile. NimBLE starts every link at 2.56 s. A detector may ask for longer: up to 4 s is
// accepted as asked, more is cut to about 3 s, never below what the spec allows (timeout > (1 + latency) x interval x 2)
// and never above what it asked for. A request under 2 s is raised to about 3 s: a Radenso DS1 asks for 10 to 20 ms
// with 1.25 s, and twice in 5 link-ups it dropped about 6 s after getting that (bench 2026-12-13 20:08, 20:14), with
// the display also scanning and advertising on the same radio. 3 s is still quick to notice a dead link. Units as on
// the air: interval 1.25 ms, timeout 10 ms.
static const uint32_t SUP_OK_MS = 4000, SUP_TARGET_MS = 3000, SUP_SHORT_MS = 2000;
inline uint32_t supMinMs(uint16_t itvl, uint16_t latency) { return (uint32_t)(1 + latency) * itvl * 5 / 2; }
inline uint16_t supervisionFor(uint16_t itvlMax, uint16_t latency, uint16_t requested) {
  const bool shortReq = (uint32_t)requested * 10 < SUP_SHORT_MS;
  if (!shortReq && (uint32_t)requested * 10 <= SUP_OK_MS) return requested;
  const uint32_t minMs = supMinMs(itvlMax, latency);
  uint32_t want = SUP_TARGET_MS;
  if (minMs * 3 / 2 > want) want = minMs * 3 / 2;
  uint32_t u = (want + 9) / 10;
  if (u > requested && !shortReq) u = requested;
  if (u > 3200) u = 3200;
  return (uint16_t)u;
}

inline const char* errName(int e);              // below (error names for the log)

// ---- scanning while a detector is linked (bench 2026-12-14b)
// The picker page (and USB !scan) scans while a link is up. It used a 97 ms window in a 97 ms interval: the radio
// listened all the time for 2 s out of every 6 s. With the picker left open the MaxCam 360c (-88 dBm) dropped with
// reason 520 after 133, 52, 61 and 37 s, a write got no reply in 5 s once (link closed by the display), and the R8
// missed a read reply. With the picker closed: 0 drops in a 27 min MaxCam link and a 5 min Max 4 idle. So a scan
// while linked listens LINKED_SCAN_WINDOW_MS of every SCAN_INTERVAL_MS. That cuts the overlap with the link's
// connection events (30 to 50 ms apart) to under a third of the time, it does not promise each one a free slot: the
// controller decides which wins an overlap. Unlinked scans keep their 37 ms window, and the picker's full-duty scans with
// no detector linked drop to LINKED_SCAN_WINDOW_MS too while a phone is linked to the relay (review 2026-12-14 L4).
static const uint16_t SCAN_INTERVAL_MS = 97, SCAN_WINDOW_MS = 37, LINKED_SCAN_WINDOW_MS = 30, PICK_SCAN_WINDOW_MS = 97;
inline uint16_t pickScanWindow(bool phoneLinked) { return phoneLinked ? LINKED_SCAN_WINDOW_MS : PICK_SCAN_WINDOW_MS; }
// Escort family: the supervision timeout the link opens with. NimBLE opens with 2.56 s and the MaxCam 360c asks for
// 4 s about 3 s after pairing. Twice it dropped with 520 about 5 s into pairing, still on 2.56 s (19:17:50, 19:34:22).
// It is the value it asks for anyway, and within SUP_OK_MS.
static const uint32_t ESC_CONNECT_SUP_MS = 4000;

// ---- calm relink after an Escort-family link ends (bench 2026-12-14 and 2026-12-14b, MaxCam 360c)
// After a close or a drop the MaxCam advertised only now and then: err 574 at 1.4 s, err 7 and err 13 pairings, relinks
// from 17 s to 8 min, while the display switched between two of its addresses every 25 s ("not seen 3 times"). A
// stranger address can't help a detector that answers once it advertises again, and each switch restarts its view of
// us. So after a link that answered ends: the first try after FIRST_MS, then tries from the same address with GAP_MS
// between them (each connect listens up to 5 s), no address switch, no host reset, for SPAN_MS. After that the usual
// rules come back (a burned address, the RAD 490i case, still gets a new one). The detector's first answer, a pick or
// the link switched off ends it.
struct Calm {
  static const uint32_t FIRST_MS = 4000, GAP_MS = 2000, SPAN_MS = 180000;
  uint32_t since = 0;                           // when the link ended (0 = not calm)
  uint16_t tries = 0;                           // failed tries in this calm stretch (for the log)
  void start(uint32_t now) { since = now ? now : 1; tries = 0; }
  void clear() { since = 0; tries = 0; }
  bool on(uint32_t now) const { return since && now - since < SPAN_MS; }
  uint32_t retryMs(uint32_t now, uint32_t usual) const { return on(now) ? GAP_MS : usual; }   // after a failed try
};
// "[link] calm try 3: err 13 timeout, not seen, seen -88 4s ago" (under 72 characters). seenAgoMs ~0u: not seen yet.
inline int calmTryText(char* out, size_t n, unsigned tryNo, int err, int rssi, uint32_t seenAgoMs) {
  const int k = snprintf(out, n, "[link] calm try %u: err %d %s", tryNo, err, errName(err));
  if (k < 0 || (size_t)k >= n) return k;
  if (seenAgoMs == ~0u) return k + snprintf(out + k, n - k, ", not seen yet");
  return k + snprintf(out + k, n - k, ", seen %d %us ago", rssi, (unsigned)(seenAgoMs / 1000));
}
// At a detector link loss: its last signal on the link and the last scan while linked, so a bench log tells a weak
// link from a busy radio. rssi 0 = never read. scanAgoMs ~0u = no scan on this link, 0 = a scan was running.
// "[link] at loss: rssi -88 2s before, linked scan 1.3s before"
inline int lostText(char* out, size_t n, int rssi, uint32_t rssiAgeMs, uint32_t scanAgoMs) {
  char r[24], s[32];
  if (rssi) snprintf(r, sizeof r, "rssi %d %us before", rssi, (unsigned)(rssiAgeMs / 1000)); else snprintf(r, sizeof r, "rssi not read");
  if (scanAgoMs == ~0u) snprintf(s, sizeof s, "no linked scan");
  else if (!scanAgoMs) snprintf(s, sizeof s, "linked scan running");
  else snprintf(s, sizeof s, "linked scan %u.%us before", (unsigned)(scanAgoMs / 1000), (unsigned)(scanAgoMs % 1000 / 100));
  return snprintf(out, n, "[link] at loss: %s, %s", r, s);
}

// ---- the display's other addresses (Escort family only)
// A detector can keep advertising and ignore every connect from an address it has paired with (seen as err 574 on every
// try). Bench 2026-12-13 20:39, Cobra RAD 490i: after a clean drop the address in use was refused and the second one
// worked, after the next drop both were refused for 35+ min (through a display restart) while a Mac connected at once.
// Inferred: Network Privacy mode. We used to hand the detector our identity key (IRK) when pairing, and a controller
// that holds a peer's IRK ignores that peer's identity address, the only address we connect from. The Escort family now
// pairs without it (ble_task.h), and an address that was already burned is left for a fresh one: ADDR_SLOTS random
// static addresses, the first one plus slot k with 2k xored into the third byte (e0:00:01 -> 03, 05, ... 0f).
// The Escort family pairs anew on every connect, so a new address costs nothing. Little-endian as NimBLE keeps it:
// byte 5 is the first one written.
static const int ADDR_SLOTS = 8;
inline void slotAddr(const uint8_t primary[6], int slot, uint8_t out[6]) {
  for (int i = 0; i < 6; i++) out[i] = primary[i];
  out[3] ^= (uint8_t)((slot % ADDR_SLOTS) << 1);
}
inline void altAddr(const uint8_t primary[6], uint8_t out[6]) { slotAddr(primary, 1, out); }   // the second one
// The address to switch to. why 1 (not answered or refused): a new one, never the one just refused. why 2 (not seen):
// back to the one the detector last answered on (it may call back only that one), or a new one from there.
inline int nextSlot(int cur, int why, int memo) {
  if (why == 2 && cur != memo) return memo;
  return (cur + 1) % ADDR_SLOTS;
}
inline const char* slotName(int slot) {
  static const char* const n[ADDR_SLOTS] = {"1st", "2nd", "3rd", "4th", "5th", "6th", "7th", "8th"};
  return n[((slot % ADDR_SLOTS) + ADDR_SLOTS) % ADDR_SLOTS];
}
static const int ALT_AFTER_574 = 2;             // this many 574s in a row: switch address for the next try
// "Not seen" counts too (soak 2026-12-13, Cobra RAD 700i, display-only cut, 1 round in 11: every connect for 3 min
// ended err 13, no advert from the saved address reached the initiator or a scan, until the Cobra was power cycled).
// A detector that calls back only the address it last linked with (directed advert), or takes connects only from it,
// is invisible from the other one. So after ALT_AFTER_NOT_SEEN tries that saw nothing (connect err 13, or a scan that
// didn't find it) the next try comes from another address (lk::nextSlot): about 15 s on each, so the one it last
// answered on gets a full window within 30 s. Busy and own-address errors count for neither (a host problem, not the detector).
static const int ALT_AFTER_NOT_SEEN = 3;
struct AltCount {
  uint8_t n574 = 0, nNotSeen = 0;
  void connectFailed(int err) {
    if (err == 574) { if (n574 < 255) n574++; }
    else if (err == 13) { if (nNotSeen < 255) nNotSeen++; }
  }
  void scanMissed() { if (nNotSeen < 255) nNotSeen++; }
  void refused() { if (n574 < 255) n574++; }   // a refused pairing: like a 574
  void noAnswer() { refused(); }                // linked and paired, but no answer to the first request: like a refusal
  // A connect that worked at the link level: it was seen, but a refusal or no answer may still follow, so the 574 /
  // refused count stays (cleared at a connect, two refusals in a row never added up to a switch). answered() clears.
  void linked() { nNotSeen = 0; }
  void answered() { clear(); }
  // 0 = stay, 1 = switch (connects not answered or refused), 2 = switch (not seen)
  int due() const { return n574 >= ALT_AFTER_574 ? 1 : nNotSeen >= ALT_AFTER_NOT_SEEN ? 2 : 0; }
  void clear() { n574 = nNotSeen = 0; }
};
// The address the Escort family last answered on, kept over a restart (NVS): a boot starts there, so the first try
// after a display power cut comes from the address the detector last knew, the case that reconnects in 6 to 9 s in the
// soak (boots always started on the first address, and a link made from the second came back as a stranger).
struct AddrMemo {
  uint8_t stored = 0;                           // the slot (0 = first address), NVS "alt2" (an older 1 = second)
  int startSlot() const { return stored < ADDR_SLOTS ? stored : 0; }
  bool save(int slot) { const uint8_t v = (uint8_t)slot; if (v == stored) return false; stored = v; return true; }   // true: write it
};
// "[link] not seen 3 times: 2nd display address next"
inline int altText(char* out, size_t n, int why, int toSlot) {
  return snprintf(out, n, "[link] %s %d times: %s display address next", why == 2 ? "not seen" : "not answered or refused",
                  why == 2 ? ALT_AFTER_NOT_SEEN : ALT_AFTER_574, slotName(toSlot));
}
// Direct connects to the saved address before one scan. A scan sees every advert a connect would take, plus the ones
// it wouldn't (not connectable, or under another address), and the advert window below counts them: the Escort family
// scans after 2 misses so a long outage shows what the detector sends. Several known detectors: after 1 (the scan
// finds any of them).
inline int directBeforeScan(bool escort, bool severalKnown) { return severalKnown ? 1 : escort ? 2 : 4; }

// ---- advert window (log only): what the scans saw while the link is down, one line per 10 s
// NimBLE reports each device once per scan (duplicates filtered), so the counts are scans in which the saved detector
// was seen, by the type of its first advert: i connectable (ADV_IND), d directed to us (DIRECT_IND), s scannable only
// (SCAN_IND), n not connectable (NONCONN_IND). "name elsewhere" = a device with the saved detector's name at another
// address. Every 10 s for the first 3 minutes of a run, then once a minute.
struct AdvWin {
  uint32_t t0 = 0, scanMs = 0, devs = 0, tries = 0;
  uint16_t saved[4] = {0, 0, 0, 0}, elsewhere = 0;
  char elseAddr[18] = "";
  // The saved detector's last signal, and how soon a scan heard it (the shortest wait in this window, ~0u none): with
  // duplicates filtered a scan reports it once, so that wait is the best view of how often it advertises.
  int rssi = 0; uint32_t firstMs = ~0u;
  void reset(uint32_t now) { t0 = now; scanMs = devs = tries = 0; for (int i = 0; i < 4; i++) saved[i] = 0; elsewhere = 0; elseAddr[0] = 0; rssi = 0; firstMs = ~0u; }
  // One scan report. advType: 0..3 as on the air (HCI legacy report types). isSaved: from the saved address.
  // sameName: another address with the saved detector's name. intoScanMs: how long the scan had run (~0u unknown).
  void feed(int advType, bool isSaved, bool sameName, const char* addr, int rssiNow = 0, uint32_t intoScanMs = ~0u) {
    devs++;
    if (isSaved) { if (advType >= 0 && advType < 4) saved[advType]++; if (rssiNow) rssi = rssiNow; if (intoScanMs < firstMs) firstMs = intoScanMs; }
    else if (sameName) { elsewhere++; snprintf(elseAddr, sizeof elseAddr, "%s", addr); }
  }
  bool savedSeen() const { return saved[0] || saved[1] || saved[2] || saved[3]; }
};
// "[link] adv det rssi -88, heard 1.4s into a scan" (only when the saved detector was seen in the window)
inline int advDetText(char* out, size_t n, const AdvWin& w) {
  if (w.firstMs == ~0u) return snprintf(out, n, "[link] adv det rssi %d", w.rssi);
  const unsigned d = (unsigned)(w.firstMs / 100);
  return snprintf(out, n, "[link] adv det rssi %d, heard %u.%us into a scan", w.rssi, d / 10, d % 10);
}
static const uint32_t ADVWIN_MS = 10000, ADVWIN_FAST_MS = 180000, ADVWIN_SLOW_MS = 60000;
inline bool advWinDue(uint32_t sinceRunMs, uint32_t sinceWinMs) {
  return sinceWinMs >= (sinceRunMs < ADVWIN_FAST_MS ? ADVWIN_MS : ADVWIN_SLOW_MS);
}
// "[link] adv 10s 1st 2 tries scan 6.0s 14 devs det i0 d0 s0 n0 else 0" (under 72 characters)
inline int advWinText(char* out, size_t n, const AdvWin& w, uint32_t now, int slot) {
  const unsigned s = (unsigned)((now - w.t0 + 500) / 1000), sc = (unsigned)(w.scanMs / 100);
  return snprintf(out, n, "[link] adv %us %s %u tries scan %u.%us %u devs det i%u d%u s%u n%u else %u", s, slotName(slot),
                  (unsigned)w.tries, sc / 10, sc % 10, (unsigned)w.devs, w.saved[0], w.saved[1], w.saved[2], w.saved[3], w.elsewhere);
}

// ---- silent detector (soak 2026-12-13): the saved detector sends no advert at all while the scans see other devices.
// A Cobra RAD 700i did that after a display power cut, about 1 round in 12 to 25, for 10+ min, until it was power cycled.
// Silent = no advert from it (at its address, or its name at another one) for SILENT_MS since the run of tries began
// or since its last advert, and some other device seen after that (a scan that sees nothing proves nothing). The
// display keeps trying as before and connects as soon as it advertises again: this only changes the words shown.
static const uint32_t SILENT_MS = 45000;
struct Silence {
  uint32_t lastDet = 0, lastOther = 0;   // millis of the last advert from the saved detector / from any other device (0 = none)
  bool logged = false;                   // "[link] detector silent 45s, asking for a power cycle" written for this stretch
  void feed(bool fromDetector, uint32_t now) {
    if (fromDetector) { lastDet = now | 1; logged = false; } else lastOther = now | 1;
  }
  // runStart: when this run of tries began (0 = linked, or not trying)
  bool silent(uint32_t runStart, uint32_t now) const {
    if (!runStart) return false;
    const uint32_t from = (lastDet && (int32_t)(lastDet - runStart) > 0) ? lastDet : runStart;
    return now - from >= SILENT_MS && lastOther && (int32_t)(lastOther - from) > 0;
  }
};

// ---- BLE task watchdog while no detector is linked (review 2026-12-13)
// The session watchdog (relay.h) needs a linked client, so a BLE task stuck in a connect, a pairing, a discovery or a
// client delete with no link up was seen by nobody (a 7 min hang of that kind is on record): no reconnect and no
// picker until a power cycle. The task now beats on every pass and in every wait; the longest legal block without a
// beat is a pairing wait (35 s), so no beat for 60 s with the link switched on means stuck: restart.
static const uint32_t DOWN_STUCK_MS = 60000;
inline bool downStuck(bool enabled, bool linked, uint32_t beat, uint32_t now) {
  return enabled && !linked && beat && now - beat > DOWN_STUCK_MS;
}

// ---- Uniden / DS1: no data on a link (review 2026-12-13)
// A linked Uniden or DS1 gives data at least every 2 s (telemetry notified or read once a second, alerts read every
// 2 s). A link where nothing came for DATA_SILENT_MS (subscribes refused, reads empty) is dropped and tried again,
// instead of showing connected with no data for as long as the detector keeps the link. V1: 8 s, Escort: 15 s.
static const uint32_t DATA_SILENT_MS = 15000;
// since: link up (or the end of a long blocking step); lastRx: millis of the last data from the detector (0 = none)
inline bool dataSilent(uint32_t now, uint32_t since, uint32_t lastRx) {
  const uint32_t from = (lastRx && (int32_t)(lastRx - since) > 0) ? lastRx : since;
  return now - from >= DATA_SILENT_MS;
}

// ---- a link the display closed (reason 534): why (bench 2026-12-14b 19:38:38, MaxCam 360c: "reason 534 closed by
// display" with nothing before it). Every close of ours names itself; a GATT wait that ran out (a write or read with no
// reply in 5 s, or a pairing with no end in 35 s) shows as a wait count that rose on this link; anything else is
// NimBLE's own (an ATT request unanswered for 30 s, a pairing timeout). "[ble] closed by display: no reply in time (step C)"
inline int closeText(char* out, size_t n, const char* why, bool waitHit, char stage) {
  if (why && why[0]) return snprintf(out, n, "[ble] closed by display: %s", why);
  if (waitHit) return snprintf(out, n, "[ble] closed by display: no reply in time (step %c)", stage ? stage : '?');
  return snprintf(out, n, "[ble] closed by display: by the BLE stack, no reason recorded");
}

// The reason a close of ours keeps (review 2026-12-14 M2). cur: the one set so far. sent: a terminate already went out
// for it (the disconnect is asynchronous, so the link can still look up). The first close sent keeps its reason: the
// "link switched off" close after the Uniden / DS1 loop overwrote "no reply to a poll in 8 s" and the others.
inline const char* closeReason(const char* cur, bool sent, const char* why) {
  if (sent && cur) return cur;
  return why ? why : cur ? cur : "session ended";
}

// ---- Uniden / DS1 polling reads: one more wait for a missed reply (bench 2026-12-14b, R8)
// The R8 doesn't notify, so the display reads telemetry and alerts once a second. At 195 s one alert read got no reply
// and the 5 s GATT bound ended the link ("didn't answer within 5 s (last step A)"). A request can't be sent again while
// it waits for its reply (ATT allows one at a time, and NimBLE ends the link 30 s after a request that never gets one),
// so the retry is a second wait for the same reply: POLL_REPLY_MS, a log line, POLL_REPLY_MS more, then the link ends.
static const uint32_t POLL_REPLY_MS = 4000;
enum PollNext : uint8_t { POLL_WAIT, POLL_AGAIN, POLL_END };
// waitedMs: since the read went out. again: the "waiting once more" step was taken already.
inline PollNext pollNext(uint32_t waitedMs, bool again) {
  if (waitedMs < POLL_REPLY_MS) return POLL_WAIT;
  if (!again) return POLL_AGAIN;
  return waitedMs < 2 * POLL_REPLY_MS ? POLL_WAIT : POLL_END;
}
// Bytes of a read fragment to keep: all of it, up to cap in all (review 2026-12-14 L3: fragments were cut at 128).
inline size_t fragTake(size_t have, size_t len, size_t cap) { return have >= cap ? 0 : (len < cap - have ? len : cap - have); }
// A polling read gives up at once (review 2026-12-14 M3): the link switched off in the menu, or a pick of another
// detector (a pick of the linked one keeps the link). Every other wait in the BLE task honours both. The request is
// still outstanding (ATT allows one at a time), so the caller ends the link.
inline bool pollStop(bool linkOn, bool pickGo, bool pickSameDet) { return !linkOn || (pickGo && !pickSameDet); }

// ---- a pick of the detector the link is to (up or being set up): keep that link, don't close it and pair again
// (review 2026-12-13). connTo: the address being connected or linked ("" = none). Addresses compare without case.
inline bool pickKeepsLink(const char* connTo, const char* pick) {
  if (!connTo || !pick || !connTo[0]) return false;
  for (; *connTo && *pick; connTo++, pick++) {
    char a = *connTo, b = *pick;
    if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
    if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
    if (a != b) return false;
  }
  return *connTo == *pick;
}

// ---- an address the display can connect to (bench 2026-12-14b): "aa:bb:cc:dd:ee:ff", not all zero. A bonded detector
// whose private address the stack resolves can reach the scan callback as 00:00:00:00:00:00. "!pick 00:00:00:00:00:00"
// then saved it, every connect failed with err 0, the host was reset and the display restarted every 25 s.
inline bool addrUsable(const char* a) {
  if (!a || strlen(a) != 17) return false;
  bool nonZero = false;
  for (int i = 0; i < 17; i++) {
    const char c = a[i];
    if (i % 3 == 2) { if (c != ':') return false; continue; }
    const bool hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    if (!hex) return false;
    if (c != '0') nonZero = true;
  }
  return nonZero;
}

// ---- own address lost (err 21, BLE_HS_ENOADDR) and not coming back (review 2026-12-13)
// After a host reset the random address can stay unset: every connect fails at once, and restoring it may keep failing.
// Those tries count for nothing else (not busy, not the detector), so after NOADDR_RESTART_MS of nothing but err 21
// the display restarts. Streak: since when a condition has held without a break (0 = not now).
static const uint32_t NOADDR_RESTART_MS = 10000;
struct Streak {
  uint32_t since = 0;
  bool hit(uint32_t now, uint32_t limit) { if (!since) since = now ? now : 1; return (int32_t)(now - since) >= (int32_t)limit; }
  void clear() { since = 0; }
};

// ---- error names for the log ("connect failed (err 13 timeout, not seen)")
inline const char* errName(int e) {
  switch (e) {
    case 0: return "no error";
    case 2: return "busy";
    case 7: return "not connected";
    case 13: return "timeout, not seen";
    case 14: return "pairing failed";
    case 21: return "no own address";
    case 517: return "auth failure";
    case 518: return "key missing";
    case 520: return "link lost";
    case 531: return "closed by detector";
    case 534: return "closed by display";
    case 546: return "no LL response";
    case 573: return "MIC failure";
    case 574: return "connect not answered";
    case 1289: return "repeated attempts";
    default: return "other";
  }
}

// ---- one run: from boot, a pick or a dropped link to "ready" (the detector's first answer)
enum Start : uint8_t { ST_BOOT = 0, ST_PICK = 1, ST_DROP = 2, ST_N = 3 };
inline const char* startName(uint8_t k) { return k == ST_PICK ? "picked" : k == ST_DROP ? "drop" : "boot"; }
struct Run {
  uint8_t kind = ST_BOOT;
  bool active = false;
  uint32_t t0 = 0, tConn = 0, tReady = 0;
  uint32_t tries = 0; int lastErr = 0;
  bool failLogged = false;                      // the "not ready after 20 s" line was written for this run
  // A failed try already counted as a failed connect (Stats::failConns) since the last start or ready. With no run
  // active (the link switched off and on in the menu) every try counted as a new failed connect (review 2026-12-14 L2).
  bool failCounted = false;
  void start(uint8_t k, uint32_t now) { kind = k; active = true; t0 = now; tConn = tReady = 0; tries = 0; lastErr = 0; failLogged = false; failCounted = false; }
  bool firstFail() { if (failCounted) return false; failCounted = true; return true; }   // for Stats::fail
  void fail(int err) { if (active) { tries++; lastErr = err; } }
  bool connected(uint32_t now) { if (!active || tConn) return false; tConn = now; return true; }
  // True once, when the run ends with the detector's first answer (the summary line is due).
  bool ready(uint32_t now) { if (!active || tReady) return false; if (!tConn) tConn = now; tReady = now; active = false; failCounted = false; return true; }
  uint32_t connMs() const { return tConn - t0; }
  uint32_t readyMs() const { return tReady - t0; }
};
// "[link] boot->connected 2.1s ->ready 3.0s" (tenths of a second)
inline int summary(char* out, size_t n, const Run& r) {
  const uint32_t c = r.connMs() / 100, d = r.readyMs() / 100;
  return snprintf(out, n, "[link] %s->connected %u.%us ->ready %u.%us", startName(r.kind), (unsigned)(c / 10), (unsigned)(c % 10),
                  (unsigned)(d / 10), (unsigned)(d % 10));
}
// "[link] boot: no link in 20s, 6 tries, err 13 timeout, not seen" (fits a 72-character log line)
inline int failText(char* out, size_t n, const Run& r, uint32_t now) {
  const unsigned s = (unsigned)((now - r.t0) / 1000);
  if (r.tConn) return snprintf(out, n, "[link] %s: linked, no answer in %us", startName(r.kind), s);
  return snprintf(out, n, "[link] %s: no link in %us, %u tries, err %d %s", startName(r.kind), s, (unsigned)r.tries, r.lastErr, errName(r.lastErr));
}

// ---- counters for !linkstats (kept across resets while the display has power)
struct Stats {
  static const int NERR = 8;
  uint32_t magic;
  // Failed tries (every connect or pairing that failed) and failed connects (runs from a boot, a pick or a drop that had
  // at least one failed try, counted once). Bench 2026-12-14: "fails" counted every try (5,824 after a day of looking
  // for an absent detector), which said nothing about how often getting a link failed.
  uint32_t boots, picks, connects, ready, drops, failConns, failTries;
  int32_t errCode[NERR]; uint32_t errN[NERR];
  uint32_t nRun[ST_N], sumConnMs[ST_N], sumReadyMs[ST_N];
  // Links the 5 s GATT bound ended (a detector that didn't answer a read or write), and restarts the display chose (a
  // BLE task stuck with a link up also counts as a drop). Bench 2026-12-13: a DS1 link ended that way, then a watchdog
  // restart, and !linkstats still said drops 0.
  uint32_t waitEnds, restarts;
  void clear() { memset(this, 0, sizeof *this); magic = 0x4C4B5333u; }
  bool valid() const { return magic == 0x4C4B5333u; }   // 3: fails split into failConns and failTries (an older layout is cleared)
  // firstInRun: no try of this run failed before (Run::tries was 0, or no run is active).
  void fail(int err, bool firstInRun) {
    failTries++;
    if (firstInRun) failConns++;
    for (int i = 0; i < NERR; i++) if (errN[i] && errCode[i] == err) { errN[i]++; return; }
    for (int i = 0; i < NERR; i++) if (!errN[i]) { errCode[i] = err; errN[i] = 1; return; }
    errN[NERR - 1]++;                           // more kinds than slots: counted with the last one
  }
  void addRun(const Run& r) {
    if (r.kind >= ST_N) return;
    nRun[r.kind]++; sumConnMs[r.kind] += r.connMs(); sumReadyMs[r.kind] += r.readyMs();
  }
  uint32_t avgConnMs(uint8_t k) const { return k < ST_N && nRun[k] ? sumConnMs[k] / nRun[k] : 0; }
  uint32_t avgReadyMs(uint8_t k) const { return k < ST_N && nRun[k] ? sumReadyMs[k] / nRun[k] : 0; }
};

// ---- Escort that needs Drive Smarter's account login (bench 2026-12-13: Redline 360c over 10 power cuts and 25 earlier
// tries, Max 360c MKII over 20+ tries): it pairs and subscribes, then sends not one byte to A3, the resent A3 or 94, and
// the display used to drop, re-pair and try again every 20 to 40 s forever. Both have the account characteristics
// (b5e22df1 / df2, the 9-characteristic layout), the three that work don't. After AFTER such links in a row the display
// shows NOT SUPPORTED and tries again only every RETRY_MS (a pick or the menu ends the wait). Any answer clears it.
struct NeedApp {
  static const int AFTER = 2;
  static const uint32_t RETRY_MS = 300000;
  uint8_t n = 0; bool on = false;
  // An Escort link ended. accountLayout: the detector has the account characteristics. answered: it sent anything.
  // True when this one turned the state on (log it once).
  bool linkEnded(bool accountLayout, bool answered) {
    if (answered || !accountLayout) { clear(); return false; }
    if (n < 255) n++;
    const bool was = on; on = n >= AFTER; return on && !was;
  }
  void clear() { n = 0; on = false; }
};

// ---- Escort service layout per detector, learned before pairing (bench 2026-12-14b, Redline 360c)
// The display paired the Redline 360c (pair: ok), which took the S22's bond, and only then found it never answers our
// login. The account layout (the Escort service with b5e22df1) is what such a detector has. So the layout is learned on
// a link with no pairing (service discovery needs none), kept per address (NVS r8relay "escl"), and decides the next
// connect: ACCOUNT is never connected or paired (NEEDAPP at once, the phone keeps its bond), PLAIN pairs as before,
// UNKNOWN connects, looks, and pairs only if it is PLAIN. A pick of that detector forgets its entry (looked at again,
// still without pairing). Names alone are not proof (a Redline 360c with other firmware may not need the app).
enum Layout : uint8_t { LAYOUT_UNKNOWN = 0, LAYOUT_PLAIN = 1, LAYOUT_ACCOUNT = 2 };
enum EscPlan : uint8_t { PLAN_LOOK_FIRST, PLAN_PAIR, PLAN_SKIP };
inline EscPlan escPlan(uint8_t layout) { return layout == LAYOUT_ACCOUNT ? PLAN_SKIP : layout == LAYOUT_PLAIN ? PLAN_PAIR : PLAN_LOOK_FIRST; }
// When our stored keys for an Escort go (it pairs anew on every connect). PLAN_PAIR: before the connect (removing a
// bond the usual way ends a link to that peer). PLAN_LOOK_FIRST: not before the look, which needs no keys and must not
// cost a bond that works, only once the look found a layout that pairs, from the store alone so the link stays up for
// the pairing. PLAN_SKIP: never connected, nothing removed. (Review 2026-12-14 H1.)
enum BondDrop : uint8_t { DROP_NONE, DROP_BEFORE_CONNECT, DROP_AFTER_LOOK };
inline BondDrop escBondDrop(EscPlan p) { return p == PLAN_PAIR ? DROP_BEFORE_CONNECT : p == PLAN_LOOK_FIRST ? DROP_AFTER_LOOK : DROP_NONE; }
// A detector's Security Request is held (ignored) from the connect on, not only from the look (second review pass,
// 2026-12-14): a peripheral often sends it right at connect, and a detector with no known name gets a service discovery
// before the look. Held when the connect leads to a look, or when the name is unknown (it may turn out an Escort). Held
// until our own pairing starts or the link is gone. esc: an Escort-family name. named: a name we know.
inline bool secHoldAtConnect(bool esc, bool named, EscPlan plan) { return !named || (esc && plan == PLAN_LOOK_FIRST); }
// A look that told nothing (review 2026-12-14 H2): an Escort or Cobra that drops an unencrypted client, or is slow to
// answer discovery so the 5 s bound ends the link, used to go on to pairing on the dead link (counted as a refused
// pairing, back-off) and to look again on every connect, with no end. Now a look on a link that is gone retries after
// a short wait with nothing counted, and after MAX such looks for one address (RAM only, a restart looks again) that
// detector pairs as it did before the look existed. A look on a live link that found neither service pairs at once and
// marks the address the same way, so it is not looked at again.
struct LookFails {
  static const int N = 4, MAX = 2;
  struct E { char addr[18]; uint8_t n; };
  E e[N]; int cnt = 0;
  LookFails() { memset(e, 0, sizeof e); }
  int find(const char* a) const { for (int i = 0; i < cnt; i++) if (same(e[i].addr, a)) return i; return -1; }
  void failed(const char* a, bool giveUp = false) {
    if (!a || strlen(a) != 17) return;
    int i = find(a);
    if (i < 0) { if (cnt == N) { memmove(&e[0], &e[1], sizeof(E) * (N - 1)); cnt--; } i = cnt++; snprintf(e[i].addr, sizeof e[i].addr, "%s", a); e[i].n = 0; }
    e[i].n = giveUp ? MAX : (e[i].n < MAX ? e[i].n + 1 : MAX);
  }
  bool exhausted(const char* a) const { const int i = find(a); return i >= 0 && e[i].n >= MAX; }
  void clear(const char* a) { const int i = find(a); if (i >= 0) { memmove(&e[i], &e[i + 1], sizeof(E) * (cnt - i - 1)); cnt--; } }
  static bool same(const char* a, const char* b) {
    for (; *a && *b; a++, b++) { char x = *a, y = *b; if (x >= 'A' && x <= 'Z') x += 32; if (y >= 'A' && y <= 'Z') y += 32; if (x != y) return false; }
    return *a == *b;
  }
};
// The plan for one connect: the stored layout, then whether looking has failed for good on this address. pairOnce: the
// user picked this detector while it was stored as the account layout (review 2026-12-14 M1): the layout is only a
// guess, so the pick pairs it once and the link decides (layoutAfter, then lk::NeedApp as before).
inline EscPlan escPlanFor(uint8_t layout, bool lookExhausted, bool pairOnce = false) {
  if (pairOnce) return PLAN_PAIR;
  const EscPlan p = escPlan(layout);
  return p == PLAN_LOOK_FIRST && lookExhausted ? PLAN_PAIR : p;
}
// The layout to store after a paired Escort link ended (M1). Any answer proves it works without the app: PLAIN, even
// with the account characteristics. The account layout with no answer: ACCOUNT (never connected again until a pick).
// No answer and no account characteristics: nothing learned (LAYOUT_UNKNOWN = leave the entry as it is).
inline uint8_t layoutAfter(bool accountLayout, bool answered) {
  return answered ? LAYOUT_PLAIN : accountLayout ? LAYOUT_ACCOUNT : LAYOUT_UNKNOWN;
}
// After the look. acct: the account layout was seen (closed unpaired, whatever the link does now). found: the Escort or
// Cobra service was seen. up: the link is still up. LOOK_GONE: no pairing on a dead link, try again (LookFails).
// LOOK_PAIR_BLIND: link up, neither service seen: pair as before, and don't look at this address again.
enum LookNext : uint8_t { LOOK_PAIR, LOOK_ACCOUNT, LOOK_GONE, LOOK_PAIR_BLIND };
inline LookNext lookNext(bool acct, bool found, bool up) {
  if (acct) return LOOK_ACCOUNT;
  if (!up) return LOOK_GONE;
  return found ? LOOK_PAIR : LOOK_PAIR_BLIND;
}
struct LayoutCache {
  static const int N = 6;
  struct E { char addr[18]; uint8_t layout; };
  E e[N]; int n = 0;
  LayoutCache() { memset(e, 0, sizeof e); }
  static bool same(const char* a, const char* b) {
    for (; *a && *b; a++, b++) { char x = *a, y = *b; if (x >= 'A' && x <= 'Z') x += 32; if (y >= 'A' && y <= 'Z') y += 32; if (x != y) return false; }
    return *a == *b;
  }
  uint8_t get(const char* a) const { for (int i = 0; i < n; i++) if (same(e[i].addr, a)) return e[i].layout; return LAYOUT_UNKNOWN; }
  // True if it changed (write it out). The oldest entry makes room.
  bool set(const char* a, uint8_t layout) {
    if (!a || strlen(a) != 17) return false;
    for (int i = 0; i < n; i++) if (same(e[i].addr, a)) { if (e[i].layout == layout) return false; e[i].layout = layout; return true; }
    if (n == N) { memmove(&e[0], &e[1], sizeof(E) * (N - 1)); n--; }
    snprintf(e[n].addr, sizeof e[n].addr, "%s", a); e[n].layout = layout; n++; return true;
  }
  bool forget(const char* a) {
    for (int i = 0; i < n; i++) if (same(e[i].addr, a)) { memmove(&e[i], &e[i + 1], sizeof(E) * (n - i - 1)); n--; return true; }
    return false;
  }
  // "aa:bb:cc:dd:ee:02=1,aa:bb:cc:dd:ee:01=2" (at most N x 20 characters)
  int save(char* out, size_t sz) const {
    size_t k = 0; if (sz) out[0] = 0;
    for (int i = 0; i < n && k + 21 < sz; i++) k += (size_t)snprintf(out + k, sz - k, "%s%s=%u", i ? "," : "", e[i].addr, (unsigned)e[i].layout);
    return (int)k;
  }
  void load(const char* s) {
    n = 0;
    while (s && *s && n < N) {
      const char* eq = strchr(s, '=');
      if (!eq || eq - s != 17 || (eq[1] != '1' && eq[1] != '2')) break;
      memcpy(e[n].addr, s, 17); e[n].addr[17] = 0; e[n].layout = (uint8_t)(eq[1] - '0'); n++;
      s = eq + 2; if (*s == ',') s++;
    }
  }
};

// ---- restart reason (boot line): a restart the display chose leaves its reason in RTC memory (diag.h), so the boot line
// says why even when the drive log lost the last lines (bench 2026-12-13 21:19: a host-busy restart, boot #96 with no
// reason anywhere). "software (host busy)", "software (no reason recorded)", or the reset reason alone.
inline int bootReason(char* out, size_t n, const char* reset, const char* why, bool software) {
  if (!software) return snprintf(out, n, "%s", reset);
  return snprintf(out, n, "%s (%s)", reset, why && why[0] ? why : "no reason recorded");
}

// ---- alert episodes (drive log: one line when alerts start, one when the last one ends)
struct Episode {
  bool on = false; uint32_t t0 = 0; int maxN = 0;
  // n = alerts showing now. 1 = an episode started, 2 = it ended, 0 = nothing to log.
  int feed(int n, uint32_t now) {
    if (n > 0 && !on) { on = true; t0 = now; maxN = n; return 1; }
    if (n > 0) { if (n > maxN) maxN = n; return 0; }
    if (on) { on = false; return 2; }
    return 0;
  }
};

}  // namespace lk
