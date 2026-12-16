// mute_service.h - manual mute memory for every board's UI (the logic is in mute_hold.h). A MUTE tapped on the display
// survives Quiet Ride: while an alert is shown, the detector may report Quiet Ride (value 6) or unmute it a moment
// later; the display then keeps showing MUTED and sends MUTE again. Part of the core translation unit (see core.h).
//
// The UI calls muteObserve() once per frame for the alert on screen, and muteUser() when the user taps MUTE / UNMUTE.
#pragma once

static bool ds1Now();   // ble_link.h, same translation unit
static r8::MuteHold gMuteHold;
static std::string gCurBand; static bool gCurHasF = false; static float gCurF = 0;   // the alert on screen

// Returns whether the alert counts as muted (value 2, or Quiet Ride while a manual mute is held). jam = a jammer
// alert, which is never re-muted.
static bool muteObserve(const r8::Alert& a, bool jam) {
  gCurBand = a.band; gCurHasF = a.hasFreq; gCurF = a.freqGhz;
  if (gPhoneUnmuteMs) { gPhoneUnmuteMs = 0; gMuteHold.clear(); }      // a phone app unmuted it through the relay
#if DETECTOR_V1
  // A Valentine 1 has no Quiet Ride and one mute for all alerts: show its own mute state and never mute it again on
  // our own. Otherwise an unmute (from the V1's button or from the display) is undone right away.
  if (gV1Active) { gMuteHold.clear(); return a.muteVal == 2; }
#endif
  // A DS1 unmutes and re-mutes on its own (GPS low-speed muting and its own mute logic), so re-sending MUTE fights it
  // and looks like the DS1 muting by itself. Show its own state and never re-mute it until that's mapped.
  // DS1 mute field: 1 = audible, any other value = muted (Nexus DS1 library).
  if (ds1Now()) { gMuteHold.clear(); return a.muteVal >= 0 && a.muteVal != 1; }
  // An Escort / Cobra mute (9E 01) is a press of the detector's mute button, so sending it again could undo the mute.
  // Show the detector's own state and never re-send it.
  if (gEscActive) { gMuteHold.clear(); return a.muteVal == 2; }
  if (gMuteHold.observe(a.band, a.hasFreq, a.freqGhz, a.muteVal, millis()) && !jam) {
    dlog("[mute] %s %s unmuted by the detector after a manual mute: muting again", a.band.c_str(), a.freqStr.c_str());
    queueDetectorCommand("BTreqMUTE:1");
  }
  return a.muteVal == 2 || (a.muteVal == 6 && gMuteHold.held(a.band, a.hasFreq, a.freqGhz, millis()));
}
static void muteUser(bool mute) {                                       // the user tapped MUTE (true) or UNMUTE (false)
  if (mute) gMuteHold.userMute(gCurBand, gCurHasF, gCurF, millis());
  else gMuteHold.userUnmute(gCurBand, gCurHasF, gCurF, millis());
}
