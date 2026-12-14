// core.h - the EasyScreen core: everything that is not display or touch code.
// Shared state, the view model the screens read, the settings every board has, and the declarations of the few
// functions the board layer implements (the ui:: functions, from board_ui.h in the board's folder). It is one
// translation unit: app.cpp includes this, then the BLE link, the relay, the BLE task, the board UI, and the USB
// console, in that order. The contract between the core and a board's UI is written down in docs/BOARDS.md.
#pragma once
#include <Arduino.h>
#include <stdarg.h>
#include <Preferences.h>
#include <string>

#include "board.h"             // per-board constants (screen, pins, capabilities); the board's folder is on the include path
#include "r8_protocol.h"
#include "mute_hold.h"
#include "ds1_protocol.h"
#include "v1_protocol.h"
#ifndef DETECTOR_ESCORT
#define DETECTOR_ESCORT 0
#endif
#if DETECTOR_ESCORT
#include "escort_protocol.h"
#endif
#include "uniden_settings.h"
#include "diag.h"

#ifndef DEMO_MODE
#define DEMO_MODE 0
#endif

// Auto-switch between detectors linked before (CYD builds: -DAUTOSWITCH=1). Off elsewhere: the T4-S3 has its own switching.
#ifndef AUTOSWITCH
#define AUTOSWITCH 0
#endif
// Valentine One Gen2 (built-in Bluetooth) support (-DDETECTOR_V1=1): display only, own binary protocol (v1_protocol.h).
// The phone relay is Uniden-only, so with a V1 linked it is not advertised. Mute works; lock-out and settings do not.
#ifndef DETECTOR_V1
#define DETECTOR_V1 0
#endif
static volatile bool gV1Active = false;     // linked detector is a Valentine One
#if TEST_HOOKS
static char gV1Inject[200]; static volatile bool gV1InjectReq = false;   // "!v1feed <hex frames>" (screenshots)
#endif
static volatile uint8_t gV1Mode = 0;       // V1 sweep mode (v1::modeName), for the idle screen
static volatile int gV1MuteReq = -1;        // -1 none, 0 unmute, 1 mute (UI -> BLE task)

// Escort / Beltronics / Cobra (-DDETECTOR_ESCORT=1): display only, F5 binary protocol (escort_protocol.h). Scoped to the
// models that log in from a third-party client without the withheld pre-login step (MaxCam 360c, Max 4, Cobra RAD 700i /
// 490i); a Redline 360c or MAX 360c MKII connects but will not finish the login. UNTESTED on our hardware. The phone relay
// is Uniden/V1-only, so it is not advertised while an Escort/Cobra is linked.
static volatile bool gEscActive = false;    // linked detector is an Escort/Beltronics/Cobra
static volatile int gEscMuteReq = -1;       // -1 none, 0 unmute, 1 mute (UI -> BLE task)
#if DETECTOR_V1
static bool v1Name(const std::string& n) { return v1::nameIsV1(n); }
#else
static bool v1Name(const std::string&) { return false; }
#endif
// Real build: the menu closes itself when an alert/camera warning arrives, so it can't hide one.
// Demo build: fake alerts never stop, so the menu is allowed to stay open.
#ifndef MENU_CLOSE_ON_ALERT
#if DEMO_MODE
#define MENU_CLOSE_ON_ALERT 0
#else
#define MENU_CLOSE_ON_ALERT 1
#endif
#endif
#ifndef HUD_MIRROR_DEFAULT
#define HUD_MIRROR_DEFAULT 0   // starting layout HUD on a board that never stored a choice (the old "mirror" setting)
#endif
#ifndef R8_ADDRESS
#define R8_ADDRESS ""          // empty = match by name (contains "R8" or "Uniden")
#endif

#if !DEMO_MODE
#include <NimBLEDevice.h>
#endif

// ------------------------------------------------------------------ shared state
struct Shared {
  r8::Telemetry tel;
  r8::AlertSnapshot alerts;
  bool connected = false;
  uint32_t telMs = 0;
  uint32_t pktOk = 0, pktBad = 0, notifyCount = 0;   // telemetry packets decoded / not decodable / via notification
  char lastRaw[48] = "";                             // last raw telemetry text, for on-screen diagnostics
  r8::DetSettings det;                               // the detector's display settings (Settings1), defaults until read
  uint32_t detSeq = 0;                               // bumps whenever det changes
};
static Shared g;
static SemaphoreHandle_t gLock;

// Radar link on/off (menu). Off = scan/connect stops and any open connection is dropped, which
// frees the detector for another app (e.g. HighwayRadar on the phone). Always ON at power-up.
static volatile bool gLinkEnabled = true;
// True once the BLE task has actually parked after gLinkEnabled was turned off: no scan, connect or pairing left in
// flight. Those are blocking calls (a connect alone can run up to 8 s), so turning gLinkEnabled off does not mean the
// task has stopped touching the BLE stack yet. ble_task.h sets this; default true so a build with no BLE task (demo,
// or a board that never checks it) never waits on it. Anything that tears the BLE stack down (NimBLEDevice::deinit)
// must wait for this to go true first, or it can free memory the task is still using mid-operation.
static volatile bool gBleStopped = true;

struct Guard {
  Guard() { xSemaphoreTake(gLock, portMAX_DELAY); }
  ~Guard() { xSemaphoreGive(gLock); }
};


// Short on-screen trace of the connect steps (shown while linked but no data), also echoed to serial.
static char gDiag[12][46];
static volatile uint32_t gDiagSeq = 0;
static void dlog(const char* fmt, ...) {
  char b[72];
  va_list ap; va_start(ap, fmt); vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
  dg::log("%s", b);                                   // event log (Diagnostics menu, Wi-Fi page, serial)
  uint32_t i = gDiagSeq;
  if (i < 12) { strlcpy(gDiag[i], b, sizeof gDiag[0]); }
  else { for (int k = 1; k < 12; k++) memcpy(gDiag[k-1], gDiag[k], sizeof gDiag[0]); strlcpy(gDiag[11], b, sizeof gDiag[0]); }
  gDiagSeq = i + 1;
}

// Relay mode: the display also acts as a Bluetooth copy of the detector so a phone app (HighwayRadar) can
// connect to the display while it holds the real detector's single connection.
#ifndef RELAY
#define RELAY 1
#endif
// Forward writes from the phone app (mute, lockouts, settings) to the real detector. 0 = data flows one way only.
#ifndef RELAY_FORWARD_WRITES
#define RELAY_FORWARD_WRITES 1
#endif
static volatile int gPhone = 0;   // phones connected to the relay over an encrypted link with a bond (the only ones served)
static char gModelTxt[8] = "";    // detector model for the status line ("R8W"), set by the BLE task

// Phone pairing works like the detector's own BT Pairing mode: a phone can only pair (bond) while the display is in
// pairing mode. The window opens for PAIR_BOOT_MS at power-up when no phone is paired yet, and for PAIR_MENU_MS from the
// menu ("Pair phone") or USB "!pair". Bonded phones reconnect any time. Phones that aren't bonded never get data and are
// disconnected (see the relay below).
static const uint32_t PAIR_BOOT_MS = 180000, PAIR_MENU_MS = 120000;
static const int MAX_PHONE_BONDS = 4;           // oldest phone bond goes when a fifth phone pairs; detector bonds never do
static volatile bool gPairOn = false;
static volatile uint32_t gPairUntil = 0;
static volatile int gPhoneBonds = -1;           // phones paired with the display (-1 = not known yet)
static volatile bool gForgetReq = false;        // menu / "!forgetphones": delete every phone bond (BLE task / loop does it)
static volatile bool gFindDetReq = false;       // menu "Detector > Find new" / "!finddet": forget the saved detector, reboot, scan
static bool pairingActive() { return gPairOn && (int32_t)(gPairUntil - millis()) > 0; }
static int pairingSecsLeft() { return pairingActive() ? (int)((gPairUntil - millis() + 999) / 1000) : 0; }
static void pairingClose(const char* why);
static void pairingOpen(uint32_t ms, const char* why);
// Screenshot / presentation mode ("!set shot 1", not saved): the demo build looks like real use (detector model and a
// connected phone in the status bar instead of the DEMO text, a steady speed).
static bool gShot = false;

// On-screen MUTE button during an alert. It writes "BTreqMUTE:1" / "BTreqMUTE:0" to the detector's command
// characteristic (commands taken from the public protocol notes; UNVERIFIED on a real R8W). Needs the relay build
// (it owns the command characteristic). -DMUTE_BUTTON=0 removes the button.
#ifndef MUTE_BUTTON
#define MUTE_BUTTON 0
#endif
static volatile uint32_t gPhoneUnmuteMs = 0;          // a phone app sent BTreqMUTE:0 through the relay (clears the manual-mute hold)
static volatile int gMuteReq = -1;                 // -1 none, 0 unmute, 1 mute: set by the touch UI, sent by the BLE task
static volatile bool gBtnVisible = false, gBtnMuted = false;
static char gRespTxt[24] = "";
static volatile uint32_t gCmdMs = 0, gRespMs = 0;  // when the last command was sent / acknowledged


// ------------------------------------------------------------------ phone pairing mode
static void pairingOpen(uint32_t ms, const char* why) {
  gPairUntil = millis() + ms;
  gPairOn = true;
  dlog("[pair] pairing mode ON for %us (%s)", (unsigned)(ms / 1000), why);
}
static void pairingClose(const char* why) {
  if (!gPairOn) return;
  gPairOn = false;
  dlog("[pair] pairing mode OFF (%s)", why);
}

// ------------------------------------------------------------------ view model
// What the screens read: buildView() turns the shared state (g) into one snapshot.
// gInfo: 0..IB_N-1 are the built-in choices, IB_N + k is car brand k (menu > Info box > Car brands)
#ifdef HAVE_BRANDS                         // the board's picture data (board.h): the CYD's car-brand logos
static const int NBRANDS = BRAND_COUNT;
#else
static const int NBRANDS = 0;
#endif
// gInfo: 0..IB_N-1 are the built-in choices, IB_N + k is car brand k (menu > Info box > Car brands)
enum { IB_SPEED, IB_VOLT, IB_COMPASS, IB_LOGO1, IB_LOGO2, IB_N };      // what the left box shows (menu > Info box)
static const char* const IB_NAME[IB_N] = {"Speed", "Voltage", "Compass", "Dodge", "Dodge R/T"};
static const int IB_BASIC = IB_LOGO1;      // Info box list rows that are picked directly (Speed, Voltage, Compass); logos live in Car brands
static int gInfo = IB_SPEED;


// ------------------------------------------------------------------ view model
enum Mode : uint8_t { M_SEARCH, M_NODATA, M_IDLE, M_CAM, M_ALERT };

struct View {
  Mode mode = M_SEARCH;
  bool connected = false;
  bool hasSpeed = false; int speed = 0;
  bool muted = false; int muteVal = -1;
  std::string band; bool hasFreq = false; float freq = 0; int strength = 0; char dir = 'F'; int laserId = -1;
  std::string camKind; int camDist = -1; int camLimit = -1;
  bool hasVolt = false; float volt = 0;
  std::string heading;
  int extraAlerts = 0;
  bool linkOn = true;
  uint32_t pktOk = 0, pktBad = 0;     // diagnostics, shown while connected but no telemetry yet
  char raw[48] = "";
};

static View buildView() {
  Shared s;
  { Guard gd; s = g; }
  View v;
  uint32_t now = millis();
  v.connected = s.connected;
  v.linkOn = gLinkEnabled;
  v.pktOk = s.pktOk; v.pktBad = s.pktBad;
  strlcpy(v.raw, s.lastRaw, sizeof v.raw);
  v.hasSpeed = s.tel.hasSpeed; v.speed = s.tel.speed;
  v.hasVolt = s.tel.hasVoltage; v.volt = s.tel.voltage;
  if (s.tel.hasHeading) v.heading = s.tel.heading;

  bool fresh = s.telMs != 0 && (now - s.telMs) < 5000;
  int p = r8::primaryAlert(s.alerts);

  if (!s.connected) {
    v.mode = M_SEARCH;
  } else if (p >= 0) {
    // NOTE: the alert characteristic only notifies on change, so there's no staleness
    // timeout here; the alert clears when the detector sends an all-clear snapshot or
    // the link drops.
    const r8::Alert& a = s.alerts.alerts[p];
    v.mode = M_ALERT;
    v.band = r8::prettyBand(a.band);
    v.hasFreq = a.hasFreq; v.freq = a.freqGhz;
    v.strength = a.strength; v.dir = a.dir; v.muted = a.muted; v.muteVal = a.muteVal; v.laserId = a.laserId;
    v.extraAlerts = (int)s.alerts.alerts.size() - 1;
  } else if (!fresh) {
    v.mode = M_NODATA;
  } else if (s.tel.camActive) {
    v.mode = M_CAM;
    v.camKind = s.tel.camKind; v.camDist = s.tel.camDistFt; v.camLimit = s.tel.camLimit;
  } else {
    v.mode = M_IDLE;
  }
  return v;
}

static bool needFull = true;

// ------------------------------------------------------------------ settings shared by every board
static Preferences prefs;                // namespace "r8cyd" (display settings; the board's UI keeps its own keys here too)
enum { LY_NORMAL, LY_FLIP, LY_HUD, LY_HUDFLIP, LY_N };    // menu > Screen layout
static const char* const LY_NAME[LY_N] = {"Normal", "Flip", "HUD", "HUD flip"};
static int gLayout = LY_NORMAL;

// Brightness: the CYD steps through BR_PCT, the T4-S3 has a slider (gBrightPct, 5..100 %, Preferences "bpct").
static const uint8_t BR_PCT[] = {5, 15, 30, 50, 75, 100};
static const int BR_N = sizeof(BR_PCT) / sizeof(BR_PCT[0]);
// Arrow colors (menu > Arrow colors): one setting per band group.
enum { AC_RED, AC_BLUE, AC_GREEN, AC_ORANGE, AC_YELLOW, AC_WHITE, AC_VIOLET, AC_N };
static const char* const AC_NAME[AC_N] = {"Red", "Blue", "Green", "Orange", "Yellow", "White", "Violet"};
enum { AB_X, AB_K, AB_KA, AB_MR, AB_CAM, AB_LASER, AB_CLEAR, AB_N };   // AB_CLEAR: the idle "CLEAR" text; value AC_N = hidden
static const char* const AB_NAME[AB_N] = {"X band", "K band", "Ka band", "MRCD / MRCT", "Gatso / camera", "Laser", "Clear text"};
static uint8_t gArrowCol[AB_N] = {AC_RED, AC_YELLOW, AC_BLUE, AC_RED, AC_RED, AC_RED, AC_GREEN};   // defaults
static int gBright = BR_N - 1;           // index into BR_PCT; default 100%
static int gBrightPct = 100;             // T4-S3: menu slider, 5..100 % (Preferences "bpct")

static void setLinkEnabled(bool on) {
  gLinkEnabled = on;
  if (!on) {                              // drop what's on screen right away
    Guard gd;
    g.connected = false;
    g.alerts = r8::AlertSnapshot();
    g.telMs = 0;
  }
  Serial.printf("[link] radar link %s\n", on ? "ON" : "OFF");
}

// UI state mirrored for the USB console ("!ver") and the settings tool
static bool menuOpen = false;            // the board UI sets this while a menu page is showing
static bool menuDirty = false;

// Implemented in commands.h (after the board UI is included), used by the UI
static void applyBrightness();
static void cfgReply();
static void queueDetectorCommand(const char* c);     // BTreq... command to the detector (mute, lock-out)
static void queueDetectorSetting(int idx, int val);  // BTreqSETC:<idx>=<val>

#include "mute_service.h"
