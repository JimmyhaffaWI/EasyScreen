// Keeps a manual mute in force.
//
// A Uniden's Quiet Ride unmutes an alert when the speed goes back above its threshold, even one the driver muted by
// hand (seen on an R8W: mute value 2, then 1 about 2.5 s later with no tap). A mute tapped while Quiet Ride already
// holds the alert (value 6) is refused by the detector. The display remembers every manual mute per signal (band and
// frequency) and sends MUTE again when the detector reports that signal unmuted. The memory lasts 10 s after the
// signal was last seen, like the detector's own latch, so a signal that drops out briefly comes back muted.
//
// Manual mute = value 2 from any source (the display, the detector's button, or a phone app). The memory is cleared by
// UNMUTE on the display, an unmute from a phone app through the relay, or 10 s without the signal.
// Pure logic (no Arduino), covered by test/host_test.cpp.
#pragma once
#include <cmath>
#include <cstdint>
#include <string>

namespace r8 {

struct MuteHold {
  static const uint32_t KEEP_MS = 10000;   // forget a signal this long after it was last seen
  static const uint32_t RETRY_MS = 1500;   // space re-sent MUTEs so the detector can answer
  static const int MAX_TRIES = 3;          // per unmute; a detector that keeps refusing isn't fought forever

  struct Sig { std::string band; bool hasF = false; float f = 0; uint32_t seen = 0, sent = 0; int tries = 0; bool used = false; };
  Sig s[4];
  static const uint32_t UNMUTE_QUIET_MS = 4000;   // after UNMUTE, a stale "muted" frame must not re-arm the hold
  std::string ub; bool uhasF = false; float uf = 0; uint32_t uAt = 0;

  static bool same(const Sig& x, const std::string& band, bool hasF, float f) {
    if (x.band != band || x.hasF != hasF) return false;
    return !hasF || std::fabs(x.f - f) <= 0.003f;             // same signal within 3 MHz, like parseAlerts
  }
  Sig* find(const std::string& band, bool hasF, float f, uint32_t now) {
    for (Sig& x : s) {
      if (x.used && now - x.seen > KEEP_MS) x.used = false;   // expired
      if (x.used && same(x, band, hasF, f)) return &x;
    }
    return nullptr;
  }
  Sig* add(const std::string& band, bool hasF, float f, uint32_t now) {
    Sig* x = find(band, hasF, f, now);
    if (!x) {
      Sig* oldest = &s[0];
      for (Sig& y : s) { if (!y.used) { oldest = &y; break; } if (y.seen < oldest->seen) oldest = &y; }
      x = oldest; *x = Sig(); x->used = true; x->band = band; x->hasF = hasF; x->f = f;
    }
    x->seen = now; x->tries = 0;
    return x;
  }

  bool held(const std::string& band, bool hasF, float f, uint32_t now) { return find(band, hasF, f, now) != nullptr; }
  void userMute(const std::string& band, bool hasF, float f, uint32_t now) { add(band, hasF, f, now); }
  void userUnmute(const std::string& band, bool hasF, float f, uint32_t now) {
    Sig* x = find(band, hasF, f, now); if (x) x->used = false;
    ub = band; uhasF = hasF; uf = f; uAt = now ? now : 1;
  }
  void clear() { for (Sig& x : s) x.used = false; }

  // Call on every update with the alert on screen and its mute value. Returns true when MUTE should be sent again.
  bool observe(const std::string& band, bool hasF, float f, int muteVal, uint32_t now) {
    Sig* x = find(band, hasF, f, now);
    if (muteVal == 2) {                                              // muted (any source): remember it
      Sig t; t.band = ub; t.hasF = uhasF; t.f = uf;
      if (uAt && now - uAt < UNMUTE_QUIET_MS && same(t, band, hasF, f)) return false;   // detector hasn't caught up with UNMUTE yet
      add(band, hasF, f, now); return false;
    }
    if (!x) return false;
    x->seen = now;
    if (muteVal != 1) return false;          // 6 Quiet Ride (muted anyway), 3/4 locked out: nothing to do
    if (x->tries >= MAX_TRIES || (x->sent && now - x->sent < RETRY_MS)) return false;
    x->tries++; x->sent = now ? now : 1;
    return true;
  }
};

}  // namespace r8
