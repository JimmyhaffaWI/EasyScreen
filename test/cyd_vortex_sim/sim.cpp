// sim.cpp - renders the CYD preview UI (src/boards/cyd_vortex/cyd_ui.h) on a PC with the real LVGL, to check layout and fonts without a
// board. It supplies just enough of main.cpp's state (shared data, view, settings, stubs) for cyd_ui.h to compile, runs
// scenarios, and writes each screen as a 320x240 PPM (build.sh turns them into PNGs). Host tool only.
#define CYD_LV 1
#define T4S3 0
#ifndef DEMO_MODE
#define DEMO_MODE 0
#endif
#define MENU_CLOSE_ON_ALERT 1
#define TFT_ROT 1
#define BOARD_BOOT_PIN 0
#define BOARD_SCREEN_W 320
#define BOARD_SCREEN_H 240
#define BOARD_WIFI_AP_SSID "EasyScreen"
#include "Arduino.h"
#include <lvgl.h>
#include "r8_protocol.h"
#include "uniden_settings.h"
uint32_t simMs = 1000;
extern "C" uint32_t millis(void) { return simMs; }
int simBoot = 0;
SerialStub Serial;
EspStub ESP;

// ---- state main.cpp owns
struct Shared { r8::Telemetry tel; r8::AlertSnapshot alerts; bool connected = false; uint32_t telMs = 0; uint32_t pktOk = 0, pktBad = 0;
  r8::DetSettings det; uint32_t detSeq = 0; };
static Shared g;
struct Guard {};
enum Mode : uint8_t { M_SEARCH, M_NODATA, M_IDLE, M_CAM, M_ALERT };
struct View {
  Mode mode = M_SEARCH; bool connected = false; bool hasVolt = false; float volt = 0; bool linkOn = true;
  std::string camKind; int camDist = -1; int camLimit = -1; uint32_t pktOk = 0, pktBad = 0;
};
static bool gLinkEnabled = true, gShot = false, gForgetReq = false;
static volatile int gPhone = 0, gPhoneBonds = 1;
static char gModelTxt[8] = "R8W";
static bool pairingActive() { return false; }
static int pairingSecsLeft() { return 0; }
static void pairingOpen(uint32_t, const char*) {}
static const uint32_t PAIR_MENU_MS = 120000;
static void setLinkEnabled(bool on) { gLinkEnabled = on; }
static Preferences prefs;
static int gBright = 5, gBrightPct = 100;
// state core.h and ble_task.h own, which this sim does not include
static bool gBrightAuto = false; static int gAutoPct = 100, gLightRaw = -1;
static volatile bool gEscActive = false;
static inline uint32_t alertHoldMs(const r8::AlertSnapshot&) { return 0; }
static bool pickRequest() { return true; }
static bool ds1Now() { return false; }
static const uint8_t BR_PCT[] = {5, 15, 30, 50, 75, 100};
static const int BR_N = 6;
static void applyBrightness() {}
enum { LY_NORMAL, LY_FLIP, LY_HUD, LY_HUDFLIP, LY_N };
static const char* const LY_NAME[LY_N] = {"Normal", "Flip", "HUD", "HUD flip"};
static int gLayout = LY_NORMAL;
static int layoutRotation() { return 1; }
static int menuRotation() { return 1; }
enum { AC_RED, AC_BLUE, AC_GREEN, AC_ORANGE, AC_YELLOW, AC_WHITE, AC_VIOLET, AC_N };
enum { AB_X, AB_K, AB_KA, AB_MR, AB_CAM, AB_LASER, AB_CLEAR, AB_N };
static uint8_t gArrowCol[AB_N] = {AC_RED, AC_YELLOW, AC_BLUE, AC_RED, AC_RED, AC_RED, AC_GREEN};
static std::vector<std::string> sentCmds;
static void queueDetectorCommand(const char* c) { sentCmds.push_back(c); printf("[cmd] %s\n", c); }
static void queueDetectorSetting(int, int) {}
static void dlog(const char* fmt, ...) { va_list ap; va_start(ap, fmt); vprintf(fmt, ap); va_end(ap); puts(""); }
enum { IB_SPEED, IB_VOLT, IB_COMPASS, IB_LOGO1, IB_LOGO2, IB_N };
static const char* const IB_NAME[IB_N] = {"Speed", "Voltage", "Compass", "Dodge", "Dodge R/T"};
static bool menuOpen = false;
static uint32_t gPhoneUnmuteMs = 0;
// ---- detector picker state (ble_link.h)
struct PickDet { char addr[18]; char name[20]; uint8_t type; int rssi; bool pairing; uint32_t seen; };
static PickDet gPick[6]; static int gPickN = 0;
static volatile bool gPickOpen = false, gPickGo = false; static char gPickAddr[18] = "", gPickName[20] = ""; static uint8_t gPickType = 0;
static volatile int gPickState = 0; static std::string gSavedAddr = "AA:00:00:00:00:01", gDetName = "R8W@01"; static uint8_t gSavedType = 1;
static std::string detNameFor(const char*) { return ""; }
static void detNameRemember(const char*, const char*) {}
static int detRecency(const char*) { return 0; }
struct NimBLEAddrStub { std::string a; std::string toString() const { return a; } };
struct NimBLEDevice { static int getNumBonds() { return 1; } static NimBLEAddrStub getBondedAddress(int) { return {"AA:00:00:00:00:02"}; } };
#include "mute_hold.h"
#include "mute_service.h"       // the real core mute service (needs dlog, queueDetectorCommand, gPhoneUnmuteMs from above)
static void cfgReply() {}
namespace dg {
  static bool wifiOn = false; static char staIp[20] = ""; static char apPass[16] = "simpass1"; static uint32_t seq = 0; static uint16_t rBoot = 3;
  struct Counters { uint32_t detConnects = 4, detDrops = 1; } C;
  static void wifiStart(Preferences&) {} static void wifiStop() {}
  static int lineCount() { return 3; }
  static bool line(int i, char* b, size_t n, bool) { const char* t[3] = {"[ble] connected", "[ble] subscribed alerts", "[relay] phone connected"}; strlcpy(b, t[i], n); return true; }
}
#include "touch.h"   // the real calibration math (xt::fitCal), host-safe with the stub above
static View buildView() {
  View v; v.connected = g.connected; v.linkOn = gLinkEnabled; v.hasVolt = g.tel.hasVoltage; v.volt = g.tel.voltage;
  int p = r8::primaryAlert(g.alerts);
  if (!g.connected) v.mode = M_SEARCH;
  else if (p >= 0) v.mode = M_ALERT;
  else if (g.tel.camActive) { v.mode = M_CAM; v.camKind = g.tel.camKind; v.camDist = g.tel.camDistFt; v.camLimit = g.tel.camLimit; }
  else v.mode = M_IDLE;
  return v;
}

#include "spotter_link.h"
#include "cyd_ui.h"

// ---- the host display driver: LVGL renders into a 320x240 frame buffer
static uint16_t fb[320 * 240];
namespace cy {
volatile bool touchLog = false, touchSuspend = false;
static int curRot = 1;
void setRotation(int r) { curRot = r; }
int rotation() { return curRot; }
void setBrightness(uint8_t) {}
static void simInit();
bool begin(int, bool, bool) { simInit(); return true; }
void setPanelColors(bool, bool) {}
}
static lv_disp_draw_buf_t drawBuf; static lv_color_t buf1[320 * 28]; static lv_disp_drv_t dd; static lv_indev_drv_t id;
static int touchX = 0, touchY = 0; static bool touchDown = false;
static void flushCb(lv_disp_drv_t* d, const lv_area_t* a, lv_color_t* px) {
  for (int y = a->y1; y <= a->y2; y++) for (int x = a->x1; x <= a->x2; x++) fb[y * 320 + x] = px[(y - a->y1) * (a->x2 - a->x1 + 1) + (x - a->x1)].full;
  lv_disp_flush_ready(d);
}
static void touchCb(lv_indev_drv_t*, lv_indev_data_t* d) { d->state = touchDown ? LV_INDEV_STATE_PR : LV_INDEV_STATE_REL; d->point.x = touchX; d->point.y = touchY; }
namespace cy { static void simInit() {
  lv_init();
  lv_disp_draw_buf_init(&drawBuf, buf1, nullptr, 320 * 28);
  lv_disp_drv_init(&dd); dd.hor_res = 320; dd.ver_res = 240; dd.flush_cb = flushCb; dd.draw_buf = &drawBuf; lv_disp_drv_register(&dd);
  lv_indev_drv_init(&id); id.type = LV_INDEV_TYPE_POINTER; id.read_cb = touchCb; lv_indev_drv_register(&id);
}
}
static void settle(int loops = 6) { for (int i = 0; i < loops; i++) { simMs += 60; View v = buildView(); ui::loop(v); } lv_refr_now(nullptr); }
static void tap(int x, int y) {
  touchX = x; touchY = y; touchDown = true; for (int i = 0; i < 4; i++) { simMs += 40; lv_timer_handler(); }
  touchDown = false; for (int i = 0; i < 3; i++) { simMs += 40; lv_timer_handler(); }
}
static void dump(const char* name) {
  char fn[128]; snprintf(fn, sizeof fn, "%s/%s.ppm", getenv("SIM_OUT") ? getenv("SIM_OUT") : ".", name);
  FILE* f = fopen(fn, "wb"); fprintf(f, "P6\n320 240\n255\n");
  for (int i = 0; i < 320 * 240; i++) { uint16_t c = fb[i]; uint8_t rgb[3] = {(uint8_t)(((c >> 11) & 31) * 255 / 31), (uint8_t)(((c >> 5) & 63) * 255 / 63), (uint8_t)((c & 31) * 255 / 31)}; fwrite(rgb, 1, 3, f); }
  fclose(f);
}
static void setDet() {
  std::string s(80, '\0'); g.det = r8::parseSettings1(s); g.det.valid = true; g.det.bgColor = 5; g.det.leftDisplay = r8::LD_SPEED; g.det.displayMode = r8::DM_MODE; g.det.gps = true; g.det.laserGunId = true;
  g.detSeq++;
}
static void setAlerts(const char* raw) { r8::AlertSnapshot a; r8::parseAlerts(raw, a); g.alerts = a; g.connected = true; }
static void setTel(const char* raw) { r8::Telemetry t; r8::parseTelemetry(raw, t); g.tel = t; g.telMs = simMs; g.connected = true; }

int main() {
  ui::gColSrc = 0;
  ui::begin();
  setDet();
  // ---- the four screens for docs/images/cyd-vortex-theme/ (demo data like real use: detector name, a phone connected)
  gPhone = 1;
  setTel("12.1&0&NE,62,193,C&0&12&D&D");
  g.det.leftDisplay = r8::LD_SPEED_COMPASS; g.det.displayMode = r8::DM_MODE; g.detSeq++; settle(); dump("idle");
  setAlerts("1,00,KA,6,33,34.7000,F,1&1,01,K,3,33,24.1500,R,1&1,02,X,2,33,10.5250,S,1&0&0"); settle(); dump("ka-multi-alert");
  setAlerts("1,00,LASER,8,0,15,0,1&0&0&0"); settle(); dump("laser");
  setAlerts("1,00,X,8,33,10.5250,F,4&0&0&0"); settle(); dump("locked-out");
  g.alerts = r8::AlertSnapshot(); simMs += 5000; ui::lastWarnMs = 0; settle(); gPhone = 0;
  if (!getenv("SIM_ALL")) return 0;
  { auto add = [&](int i, const char* a, const char* n, bool pm, int age) { strcpy(gPick[i].addr, a); strcpy(gPick[i].name, n); gPick[i].type = 1; gPick[i].pairing = pm; gPick[i].seen = simMs - age; };
    for (int m = 1; m <= 6; m++) {          // picker with 1..6 detectors (the first is the saved, linked one)
      add(0, "AA:00:00:00:00:02", "R8W@02", false, 1000); add(1, "AA:00:00:00:00:03", "R9@03", true, 1000); add(2, "AA:00:00:00:00:04", "DFR9@04", false, 2000);
      add(3, "AA:00:00:00:00:05", "R4@05", false, 3000); add(4, "AA:00:00:00:00:06", "LRD950@06", true, 4000); add(5, "AA:00:00:00:00:07", "R8W@07", false, 50000);
      gPickN = m - 1; ui::page = ui::PG_FINDDET; ui::pOpenMs = simMs - 4000; ui::pLayN = -1; ui::rebuild = true; settle(8);
      char nm[32]; snprintf(nm, sizeof nm, "40_picker_%d", m); dump(nm); }
    ui::page = ui::PG_MAIN; ui::rebuild = true; settle(); }
  g.det.leftDisplay = r8::LD_SPEED; g.detSeq++;
  setTel("12.1&0&NE,62,193,C&0&12&D&D"); settle(); dump("01_idle_speed");
  g.det.displayMode = r8::DM_SCAN; g.detSeq++; settle(); dump("02_idle_scan");
  g.det.leftDisplay = r8::LD_SPEED_COMPASS; g.detSeq++; settle(); dump("03_idle_speed_compass");
  g.det.leftDisplay = r8::LD_SPEED; g.det.displayMode = r8::DM_MODE; g.detSeq++;
  setAlerts("1,00,KA,6,33,34.7000,F,1&0&0&0"); settle(); dump("10_alert_ka_single");
  setAlerts("1,00,K,5,33,24.1500,R,1&1,01,KA,3,33,34.7000,F,1&0&0"); settle(); dump("11_alert_k_plus_ka");
  setAlerts("1,00,K,5,33,24.1500,F,1&1,01,KA,3,33,34.7000,S,1&1,02,X,2,33,10.5250,F,1&1,03,K,1,33,24.2000,F,1"); settle(); dump("12_alert_four");
  setAlerts("1,00,X,8,33,10.5250,F,2&0&0&0"); settle(); dump("13_alert_muted");
  setAlerts("1,00,K,5,33,24.1500,F,4&0&0&0"); settle(); dump("14_alert_locked");
  setAlerts("1,00,LASER,8,33,1,F,1&0&0&0"); settle(); dump("15_alert_laser");
  setAlerts("1,02,LASER,8,33,1,F,1,0&0&0&0"); settle(); dump("16_alert_jam");
  setAlerts("1,00,MRCD,4,33,0,F,1&0&0&0"); settle(); dump("17_alert_mrcd");
  g.alerts = r8::AlertSnapshot(); setTel("12.1&SPEEDCAM,820,55&NE,62,193,C&0&12&D&D"); simMs += 5000; settle(); dump("18_camera");
  g.tel.camActive = false; g.telMs = simMs; simMs += 5000; settle(); dump("19_idle_after");
  // taps: alert, tap anywhere = MUTE; unmuted -> command queued; a second tap must not unmute
  setAlerts("1,00,KA,6,33,34.7000,F,1&0&0&0"); settle();
  sentCmds.clear(); tap(200, 100); settle(); printf("after tap anywhere: %zu cmds\n", sentCmds.size());
  setAlerts("1,00,KA,6,33,34.7000,F,2&0&0&0"); settle(); sentCmds.clear(); tap(200, 100); settle(); printf("tap on muted: %zu cmds (must be 0)\n", sentCmds.size()); dump("20_alert_muted_after_tap");
  ui::page = ui::PG_MENU; g.alerts = r8::AlertSnapshot(); simMs += 5000; ui::lastWarnMs = 0; settle(); dump("30_menu");
  ui::page = ui::PG_COLORS; settle(); dump("31_colors");
  ui::page = ui::PG_FORGET; settle(); dump("32_forget");
  ui::page = ui::PG_DIAG; settle(); dump("33_diag");
  ui::page = ui::PG_PANEL; settle(); dump("34_panel");
  { lv_mem_monitor_t m; lv_mem_monitor(&m); printf("LVGL pool: %u bytes total, peak used %u (host, 64 bit pointers)\n", (unsigned)m.total_size, (unsigned)m.max_used); }
  // ---- touch rules: buttons, tap anywhere, swipes
  auto swipe = [&](int x0, int y0, int x1, int y1) {
    touchX = x0; touchY = y0; touchDown = true; for (int i = 0; i < 3; i++) { simMs += 40; lv_timer_handler(); }
    for (int i = 1; i <= 4; i++) { touchX = x0 + (x1 - x0) * i / 4; touchY = y0 + (y1 - y0) * i / 4; simMs += 40; lv_timer_handler(); }
    touchDown = false; for (int i = 0; i < 3; i++) { simMs += 40; lv_timer_handler(); } };
  auto expect = [&](const char* what, size_t want) { printf("%s: %zu cmds (expect %zu) %s\n", what, sentCmds.size(), want, sentCmds.size() == want ? "ok" : "FAIL"); for (auto& c : sentCmds) printf("   %s\n", c.c_str()); };
  ui::page = ui::PG_MAIN; ui::rebuild = true; ui::lastWarnMs = 0;
  setAlerts("1,00,K,5,33,24.1500,F,1&0&0&0"); settle(40); simMs += 400;
  sentCmds.clear(); tap(250, 205); settle(); expect("tap LOCK OUT", 1);
  setAlerts("1,00,K,5,33,24.1500,F,1&0&0&0"); settle();
  sentCmds.clear(); swipe(60, 120, 260, 120); settle(); expect("swipe across the alert", 0);
  sentCmds.clear(); swipe(60, 205, 260, 215); settle(); expect("swipe starting on MUTE, ending elsewhere", 0);
  sentCmds.clear(); tap(70, 205); settle(); expect("tap MUTE (the sim detector keeps saying unmuted, so the core re-sends it once)", 2);
  setAlerts("1,00,K,5,33,24.1500,F,2&0&0&0"); settle(); ui::gMutePend = -1; settle();
  sentCmds.clear(); tap(200, 120); settle(); expect("tap anywhere while muted (no unmute, no lock out)", 0);
  sentCmds.clear(); tap(250, 205); settle(); expect("tap LOCK OUT while muted", 1);
  setAlerts("1,02,LASER,8,33,1,F,1,0&0&0&0"); settle(); sentCmds.clear(); tap(200, 100); settle(); expect("tap anywhere on jamming laser = DISARM", 1);
  g.alerts = r8::AlertSnapshot(); ui::lastWarnMs = 0; simMs += 5000; ui::page = ui::PG_MENU; settle(); simMs += 400;
  { tap(50, 40); settle(); printf("menu Brightness tile: from 100%% to Auto %s\n", gBrightAuto ? "ok" : "FAIL"); gBrightAuto = false; }
  { int l0 = gLayout; tap(160, 40); settle(); printf("menu Layout tile: %d -> %d\n", l0, gLayout); gLayout = 0; ui::applyLayout(); }
  tap(160, 145); settle(); printf("menu Diagnostics tile: page %d (expect %d) %s\n", (int)ui::page, (int)ui::PG_DIAG, ui::page == ui::PG_DIAG ? "ok" : "FAIL");
  return 0;
}
