// app.cpp - EasyScreen firmware entry point: one shared core, one thin board layer (src/boards/<board>/).
// Connects to the detector over BLE, reads telemetry and alerts, and hands them to the board's UI as a View.
// Optional relay: also presents itself to a phone app as a copy of the detector (relay.h). The board layer draws, reads
// the touch panel, and sets the backlight; everything else is shared. See docs/BOARDS.md.
#include "core.h"
#include "spotter_link.h"     // what a Spotter (src/spotter/) reports; fed by the relay
#include "ble_link.h"
#include "relay.h"
#include "ble_task.h"
#include "demo_feed.h"
#include "board_ui.h"          // the board's screens (namespace ui); found through the board folder on the include path
#include "commands.h"

static bool diagLinkUp() { Guard gd; return g.connected; }
static int diagPhones() { return (int)gPhone; }
static void diagStats(uint32_t& ok, uint32_t& bad) { Guard gd; ok = g.pktOk; bad = g.pktBad; }

#if T4S3
SET_LOOP_TASK_STACK_SIZE(16 * 1024);   // the UI loop with a Spotter snapshot overflows the default 8 KB and restarts at boot
#endif
void setup() {
#if BOARD_USB_CDC
  Serial.setTxBufferSize(4096);   // HWCDC default 256 B ring drops bytes on dumps
#endif
  Serial.begin(115200);
#if BOARD_USB_CDC
  Serial.setTxTimeoutMs(0);               // USB serial: never stall when no computer is attached
#endif
  gLock = xSemaphoreCreateMutex();
  dg::begin();
  dg::cmdFn = serialCommand; dg::linkUpFn = diagLinkUp; dg::phonesFn = diagPhones; dg::statsFn = diagStats;


  pinMode(BOARD_BOOT_PIN, INPUT_PULLUP);
  prefs.begin("r8cyd", false);
  {
    int ly = prefs.getUChar("layout", 255);                          // new setting; older firmware stored "mirror"
    if (ly >= LY_N) ly = prefs.getBool("mirror", HUD_MIRROR_DEFAULT) ? LY_HUD : LY_NORMAL;
    gLayout = ly;
  }
  { int ib = prefs.getUChar("ibox", IB_SPEED); gInfo = (ib >= 0 && ib < IB_N + NBRANDS) ? ib : IB_SPEED; }
  {
    uint8_t ac[AB_N];
    const size_t got = prefs.getBytes("acol", ac, AB_N);          // older firmware saved 6 values: keep them, Clear text stays default
    if (got == AB_N || got == AB_N - 1) {
      bool okc = true;
      for (size_t i = 0; i < got; i++) if (ac[i] > (i == AB_CLEAR ? AC_N : AC_N - 1)) okc = false;
      if (okc) memcpy(gArrowCol, ac, got);
    }
  }

  int b = prefs.getUChar("bright", (uint8_t)(BR_N - 1));
  gBright = (b >= 0 && b < BR_N) ? b : BR_N - 1;
  gBrightAuto = BOARD_AUTO_DIM && prefs.getBool("bauto", false);
#if BOARD_BRIGHT_SLIDER
  { int bp = prefs.getUChar("bpct", BR_PCT[gBright]); gBrightPct = (bp >= 5 && bp <= 100) ? bp : 100; }
#else
  gBrightPct = BR_PCT[gBright];
#endif
  {                                       // the detector's display settings as last read, until it is read again
    uint8_t b1[256];
    size_t n = prefs.getBytes("set1", b1, sizeof b1);
    if (n > 0 && n <= sizeof b1) {
      r8::DetSettings d = r8::parseSettings1(std::string((const char*)b1, n));
      if (d.valid) { Guard gd; g.det = d; g.detSeq++; }
    }
  }
  ui::begin();                            // panel, touch, backlight, first screen
#if DEMO_MODE
  demoSettings();
#endif
  applyBrightness();

#if !DEMO_MODE
  xTaskCreatePinnedToCore(bleTask, "ble", 8192, nullptr, 1, nullptr, 0);
#endif
}

#if CROWPANEL_ALL
// Every look in one build needs more stack than Arduino's 8 KB: the all-in-one crashed at startup without this.
SET_LOOP_TASK_STACK_SIZE(16 * 1024);
#endif

void loop() {
#if DEMO_MODE
  demoFeed();
#endif
  dg::serialPoll();
  dg::wifiPoll();
  dg::driveFlush();
#if !DEMO_MODE && RELAY
  relayPoll();
#endif
  View v = buildView();
  ui::loop(v);                // screen switching, live values, lv_timer_handler()
  delay(5);
}

