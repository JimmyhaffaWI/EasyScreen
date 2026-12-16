// sim.cpp - renders the T4-S3 LVGL screens (src/boards/t4s3/t4s3_ui.h, and t4s3_classic.h with -DTHEME_CLASSIC=1) on a PC with
// the real LVGL and the real fonts, to check layout without a board. It supplies just enough of the core's state (shared
// data, view model, settings, stubs) for the UI to compile, runs scenarios, and writes each screen as a PPM
// (build.sh turns them into PNGs). Host tool only; no firmware build uses it.
//   usage: sim <outdir> [land|port]      (PNG names carry the theme: classic or vortex)
#define T4S3 1
#ifndef DEMO_MODE
#define DEMO_MODE 1
#endif
#ifndef THEME_CLASSIC
#define THEME_CLASSIC 0
#endif
#ifndef THEME_SCOPE
#define THEME_SCOPE 0
#endif
#ifndef THEME_REDLINE
#define THEME_REDLINE 0
#endif
#ifndef THEME_VALENTINE
#define THEME_VALENTINE 0
#endif
#ifndef THEME_HORIZON
#define THEME_HORIZON 0
#endif
#define MENU_CLOSE_ON_ALERT 1
#define BOARD_BOOT_PIN 0
#define TEST_HOOKS 0
#include "Arduino.h"
#include <lvgl.h>
#include "r8_protocol.h"
#include "uniden_settings.h"
#include "mute_hold.h"
uint32_t simMs = 1000;
extern "C" uint32_t millis(void) { return simMs; }
int simBoot = 0;
SerialStub Serial;
EspStub ESP;

// ---- state the core owns (same names and meaning as src/core/core.h)
struct Shared { r8::Telemetry tel; r8::AlertSnapshot alerts; bool connected = false; uint32_t telMs = 0; uint32_t pktOk = 0, pktBad = 0;
  r8::DetSettings det; uint32_t detSeq = 0; };
static Shared g;
struct Guard {};
enum Mode : uint8_t { M_SEARCH, M_NODATA, M_IDLE, M_CAM, M_ALERT };
struct View {
  Mode mode = M_SEARCH; bool connected = false; bool hasVolt = false; float volt = 0; bool linkOn = true; std::string heading;
  std::string camKind; int camDist = -1; int camLimit = -1; uint32_t pktOk = 0, pktBad = 0;
};
static bool gLinkEnabled = true, gShot = false, gForgetReq = false, gFindDetReq = false;
static volatile int gPhone = 0, gPhoneBonds = 1;
static volatile uint32_t gPhoneUnmuteMs = 0;
static char gModelTxt[8] = "R8W";
static bool pairingActive() { return false; }
static int pairingSecsLeft() { return 0; }
static void pairingOpen(uint32_t, const char*) {}
static const uint32_t PAIR_MENU_MS = 120000;
static bool ds1Now() { return false; }
static bool gV1Active = false;                 // a Valentine 1 linked (core); never in the simulator
static void setLinkEnabled(bool on) { gLinkEnabled = on; }
static Preferences prefs;
static int gBright = 5, gBrightPct = 100;
static void applyBrightness() {}
static const uint8_t BR_PCT[] = {5, 15, 30, 50, 75, 100};
enum { LY_NORMAL, LY_FLIP, LY_HUD, LY_HUDFLIP, LY_N };
static int gLayout = LY_NORMAL;
enum { AC_RED, AC_BLUE, AC_GREEN, AC_ORANGE, AC_YELLOW, AC_WHITE, AC_VIOLET, AC_N };
enum { AB_X, AB_K, AB_KA, AB_MR, AB_CAM, AB_LASER, AB_CLEAR, AB_N };
static uint8_t gArrowCol[AB_N] = {AC_RED, AC_YELLOW, AC_BLUE, AC_RED, AC_RED, AC_RED, AC_GREEN};
enum { IB_SPEED, IB_VOLT, IB_COMPASS, IB_LOGO1, IB_LOGO2, IB_N };
static const char* const IB_NAME[IB_N] = {"Speed", "Voltage", "Compass", "Dodge", "Dodge R/T"};
static int gInfo = IB_SPEED;
static std::vector<std::string> sentCmds;
static void queueDetectorCommand(const char* c) { sentCmds.push_back(c); printf("[cmd] %s\n", c); }
static void queueDetectorSetting(int, int) {}
static void dlog(const char* fmt, ...) { va_list ap; va_start(ap, fmt); vprintf(fmt, ap); va_end(ap); puts(""); }
static bool menuOpen = false;
static void cfgReply() {}
namespace dg {
  static bool wifiOn = false; static char staIp[20] = ""; static uint32_t seq = 0; static uint16_t rBoot = 3;
  struct Counters { uint32_t detConnects = 4, detDrops = 1, pairFail = 0; } C;
  static void wifiStart(Preferences&) {} static void wifiStop() {}
  static int lineCount() { return 3; }
  static bool line(int i, char* b, size_t n, bool) { const char* t[3] = {"[ble] connected", "[ble] subscribed alerts", "[relay] phone connected"}; strlcpy(b, t[i], n); return true; }
}
#include "mute_service.h"
static View buildView() {
  View v; v.connected = g.connected; v.linkOn = gLinkEnabled; v.hasVolt = g.tel.hasVoltage; v.volt = g.tel.voltage;
  if (g.tel.hasHeading) v.heading = g.tel.heading;
  int p = r8::primaryAlert(g.alerts);
  if (!g.connected) v.mode = M_SEARCH;
  else if (p >= 0) v.mode = M_ALERT;
  else if (g.tel.camActive) { v.mode = M_CAM; v.camKind = g.tel.camKind; v.camDist = g.tel.camDistFt; v.camLimit = g.tel.camLimit; }
  else v.mode = M_IDLE;
  return v;
}

// ---- the board glue (t4s3_lvgl.cpp on the device): an LVGL display of the panel's size, drawn into a frame buffer
static uint16_t fb[600 * 450];
static int simW = 600, simH = 450;
static lv_disp_draw_buf_t drawBuf; static lv_color_t buf1[600 * 450]; static lv_disp_drv_t dd; static lv_indev_drv_t id;
static int touchX = 0, touchY = 0; static bool touchDown = false;
static void flushCb(lv_disp_drv_t* d, const lv_area_t* a, lv_color_t* px) {
  for (int y = a->y1; y <= a->y2; y++) for (int x = a->x1; x <= a->x2; x++) fb[y * simW + x] = px[(y - a->y1) * (a->x2 - a->x1 + 1) + (x - a->x1)].full;
  lv_disp_flush_ready(d);
}
static void touchCb(lv_indev_drv_t*, lv_indev_data_t* d) { d->state = touchDown ? LV_INDEV_STATE_PR : LV_INDEV_STATE_REL; d->point.x = touchX; d->point.y = touchY; }
#include "t4s3_lvgl.h"
namespace t4 {
volatile bool touchLog = false;
static bool port = false;
int width() { return simW; }
int height() { return simH; }
bool portrait() { return simH > simW; }
void setBrightness(uint8_t) {}
void setOrientation(Orient, bool) {}
bool begin(Orient o, bool) {
  port = o == O_PORT || o == O_PORT_FLIP; simW = port ? 450 : 600; simH = port ? 600 : 450;
  lv_init();
  lv_disp_draw_buf_init(&drawBuf, buf1, nullptr, 600 * 450);
  lv_disp_drv_init(&dd); dd.hor_res = simW; dd.ver_res = simH; dd.flush_cb = flushCb; dd.draw_buf = &drawBuf; lv_disp_drv_register(&dd);
  lv_indev_drv_init(&id); id.type = LV_INDEV_TYPE_POINTER; id.read_cb = touchCb; id.gesture_limit = 40; lv_indev_drv_register(&id);
  return true;
}
}
static bool wantPortrait = false;
// Menu > Software Update: the Wi-Fi side (t4s3_net.h on the device) as a stand-in with fixed networks and a fixed status
#define FW_BUILD "Dec 15 2026 09:30:00"
#define T4S3_NO_NET 1
namespace upd {
struct Net { char ssid[34]; int8_t rssi; bool open; };
enum State : uint8_t { S_IDLE, S_RUN, S_OK, S_LATEST, S_FAIL };
struct Status { State state; int pct; char line[100]; char err[110]; uint32_t seq; };
static Status simSt = {S_RUN, 62, "Downloading the update...", "", 1};
static void get(Status& o) { o = simSt; }
static int scan(Net* out, int max) {
  static const Net n[] = {{"HomeWiFi", -48, false}, {"Garage-2.4G", -61, false}, {"NETGEAR47", -70, false}, {"xfinitywifi", -78, true}};
  int k = 0; for (const Net& x : n) if (k < max) out[k++] = x; return k;
}
static bool start(const char*, const char*) { return true; }
static void restart() {}
}
#include "spotter_link.h"  // what a Spotter reports (fed with sample lines for the diagnostics shot)
#include "t4s3_ui.h"

static void settle(int loops = 6) { for (int i = 0; i < loops; i++) { simMs += 60; View v = buildView(); ui::loop(v); } lv_refr_now(nullptr); }
static void tap(int x, int y) {
  touchX = x; touchY = y; touchDown = true; for (int i = 0; i < 4; i++) { simMs += 40; lv_timer_handler(); }
  touchDown = false; for (int i = 0; i < 3; i++) { simMs += 40; lv_timer_handler(); }
}
static void dump(const char* dir, const char* name) {
  char fn[256]; snprintf(fn, sizeof fn, "%s/%s.ppm", dir, name);
  FILE* f = fopen(fn, "wb"); fprintf(f, "P6\n%d %d\n255\n", simW, simH);
  for (int i = 0; i < simW * simH; i++) {
    uint16_t c = (uint16_t)((fb[i] >> 8) | (fb[i] << 8));            // LV_COLOR_16_SWAP: stored big-endian
    uint8_t rgb[3] = {(uint8_t)(((c >> 11) & 31) * 255 / 31), (uint8_t)(((c >> 5) & 63) * 255 / 63), (uint8_t)((c & 31) * 255 / 31)}; fwrite(rgb, 1, 3, f);
  }
  fclose(f);
}
// the detector as in the device screenshots: R8W, frame colour Red, speed + compass, mode display, GPS, laser gun IDs
static void setDet() {
  std::string s(80, '\0'); g.det = r8::parseSettings1(s); g.det.valid = true; g.det.bgColor = 5; static const uint8_t ar[5] = {0, 4, 0, 0, 1}; for (int i = 0; i < 5; i++) { g.det.arrow[i] = ar[i]; g.det.bandCol[i] = 0; g.det.rearArrow[i] = 0xff; } g.det.leftDisplay = r8::LD_SPEED_COMPASS;
  g.det.displayMode = r8::DM_MODE; g.det.cityMode = 2; g.det.gps = true; g.det.laserGunId = true; g.detSeq++;
}
static void setAlerts(const char* raw) { r8::AlertSnapshot a; r8::parseAlerts(raw, a); g.alerts = a; g.connected = true; }
static void setTel(const char* raw) { r8::Telemetry t; r8::parseTelemetry(raw, t); g.tel = t; g.telMs = simMs; g.connected = true; }

int main(int argc, char** argv) {
  const char* dir = argc > 1 ? argv[1] : ".";
  const bool por = argc > 2 && !strcmp(argv[2], "port");
  const char* th = THEME_CLASSIC ? "classic" : THEME_SCOPE ? "scope" : THEME_REDLINE ? "redline" : THEME_VALENTINE ? "valentine" : THEME_HORIZON ? "horizon" : "vortex";
  char nm[96];
  #define SHOT(n) do { snprintf(nm, sizeof nm, "%s-%s-%s", th, por ? "portrait" : "landscape", n); dump(dir, nm); } while (0)
  gShot = true;                                       // like the device screenshots: model + phone shown, steady speed
  prefs.putUChar("orient", por ? 2 : 0);
  ui::begin();
  setDet();
  setTel("62.0&0&NW,62,193,C&0&12&D&D"); g.tel.hasSpeed = true; g.tel.speed = 62; g.tel.hasHeading = true; g.tel.heading = "NW"; g.tel.hasVoltage = true; g.tel.voltage = 12.1f;
  settle(); SHOT("01_idle");
  g.det.displayMode = r8::DM_SCAN; g.detSeq++; settle(); SHOT("02_idle_scan");
  g.det.displayMode = r8::DM_MODE; g.detSeq++;
  setAlerts("1,00,KA,5,33,34.7000,S,1&1,01,K,4,33,24.1500,F,1&1,02,X,2,33,10.5250,R,1&0&0"); settle(); SHOT("10_ka_multi");
  setAlerts("1,00,KA,4,33,34.7000,S,1&1,01,K,3,33,24.1500,F,1&1,02,X,2,33,10.5250,R,1&1,03,K,1,33,24.1990,F,1&0"); settle(); SHOT("11_ka_three_more");
  setAlerts("1,00,K,5,33,24.1520,F,1&0&0&0"); settle(); SHOT("12_k_lockout");
  setAlerts("1,00,X,8,33,10.5250,R,3&0&0&0"); settle(); SHOT("13_x_locked_out");
  setAlerts("1,00,K,5,33,24.1500,F,2&0&0&0"); settle(); SHOT("14_k_muted");
  setAlerts("1,01,LASER,8,0,15,0,1&0&0&0"); settle(); SHOT("15_laser");
  setAlerts("1,02,LASER,8,33,1,F,1,0&0&0&0"); settle(); SHOT("16_laser_jam");
  g.alerts = r8::AlertSnapshot(); setTel("62.0&SPEEDCAM,1140,45&NW,62,193,C&0&12&D&D"); g.tel.hasSpeed = true; g.tel.speed = 62; g.tel.hasHeading = true; g.tel.heading = "NW";
  simMs += 5000; ui::lastWarnMs = 0; g.telMs = simMs; settle(); SHOT("17_speed_camera");
  g.tel.camActive = false; g.telMs = simMs; simMs += 5000; settle();
  // taps: an alert, tap anywhere = MUTE; LOCK OUT and MUTE buttons
  setAlerts("1,00,K,5,33,24.1500,F,1&0&0&0"); settle(40); simMs += 400;
  sentCmds.clear(); tap(simW / 2, simH / 3); settle(); printf("tap anywhere on an alert: %zu cmds (1, or 2 when the manual-mute hold re-sends)\n", sentCmds.size());
  g.alerts = r8::AlertSnapshot(); ui::lastWarnMs = 0; simMs += 5000; settle();
  ui::page = ui::PG_MENU; settle(); SHOT("30_menu");
  ui::page = ui::PG_COLORS; settle(); SHOT("31_colors");
  spotLine("I|0.1.0|Spotter|roof|25");
  spotLine("H|b|5a:11:22:33:44:55|P|80|80|-67|Axon body cam (BWCDEVICE)|");
  spotLine("H|w|00:30:44:12:34:56|F|60|60|-58|Cradlepoint Router|IBR900-1a2");
  spotLine("H|b|00:1d:96:01:02:03|P|70|70|-81|WatchGuard Video camera|");
  spotLine("S|3600|212|38|3");
  ui::page = ui::PG_DIAG; settle(); SHOT("33_diag_spotter");
  // Pi box alerts (t4s3_pi.h): its hello and two hints (the +PI mark), alerts while the detector is quiet, and under a radar alert
  ui::page = ui::PG_MAIN; settle();
  spotLine("G|b|5a:11:22:33:44:55"); spotLine("G|b|00:1d:96:01:02:03");
  spotLine("I|pi0.3/0.3.0|Pi box|roof|25");
  spotLine("H|r|sdr-b14|L|60|60|-70|Band 14 (FirstNet) uplink|");
  simMs += 5000; g.telMs = simMs; settle(); SHOT("50_pi_hints");
  spotLine("H|b|5a:11:22:33:44:66|P|90|90|-58|Axon body cam (BWCDEVICE)||Body cam"); g.telMs = simMs; settle(); SHOT("51_pi_police");
  spotLine("H|r|combo|P|90|90|-55|Likely police vehicle approaching|radio+router|Radio + router"); g.telMs = simMs; settle(); SHOT("52_pi_combo");
  spotLine("G|r|combo"); spotLine("G|b|5a:11:22:33:44:66");
  spotLine("H|w|b4:1e:52:01:02:03|R|85|85|-66|Flock Safety MAC||Flock cam"); g.telMs = simMs; settle(); SHOT("53_pi_camera");
  spotLine("G|w|b4:1e:52:01:02:03");
  spotLine("H|r|combo|P|80|80|-60|Likely police vehicle|router+Ka/laser|Router + Ka");
  setAlerts("1,00,KA,6,33,34.7000,F,1&0&0&0"); g.telMs = simMs; settle(); SHOT("54_pi_under_radar");
  g.alerts = r8::AlertSnapshot(); ui::lastWarnMs = 0; simMs += 5000; spotLine("G|r|combo"); spotLine("G|w|00:30:44:12:34:56"); spotLine("G|r|sdr-b14"); settle();
  // Menu > Software Update: the page, the Wi-Fi picker, the keyboard, the progress screen and a failed result
  ui::page = ui::PG_UPDATE; settle(); SHOT("40_update_new");
  prefs.putString("ssid", "HomeWiFi"); strcpy(ui::gWifiSsid, "HomeWiFi"); strcpy(ui::gUpMsg, "Saved. Tap Install to update."); settle(); SHOT("41_update");
  ui::gNeedScan = true; ui::page = ui::PG_WIFI; settle(2); SHOT("42_wifi_scanning"); simMs += 400; settle(); SHOT("43_wifi");
  ui::kbStart(1, "HomeWiFi"); settle(); SHOT("44_keyboard");
  ui::page = ui::PG_UPDATE; settle();
  { auto refresh = [] { for (int i = 0; i < 3; i++) { simMs += 30; lv_timer_handler(); } lv_refr_now(nullptr); };   // the update screen is
    ui::Snap s = ui::snap(); ui::build(ui::K_UPRUN, s); ui::upRunShow(upd::simSt); refresh(); SHOT("45_updating");      // drawn by runUpdate, not loop
    upd::Status f = upd::simSt; f.state = upd::S_FAIL; strcpy(f.err, "could not join HomeWiFi (check the password)"); ui::upRunShow(f); refresh(); SHOT("46_update_failed");
    f.state = upd::S_OK; f.err[0] = 0; ui::upRunShow(f); refresh(); SHOT("47_update_ok"); }
  ui::page = ui::PG_MAIN; settle();
  printf("fit misses: %u\n", (unsigned)ui::fitMisses);
  return 0;
}
