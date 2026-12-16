// sim.cpp - renders the T4-S3 LVGL screens (src/boards/t4s3/t4s3_ui.h, and t4s3_classic.h with -DTHEME_CLASSIC=1) on a PC with
// the real LVGL and the real fonts, to check layout without a board. It supplies just enough of the core's state (shared
// data, view model, settings, stubs; the same names and meaning as src/core/core.h) for the UI to compile, runs scenarios,
// and writes each screen as a PPM (build.sh turns them into PNGs). Host tool only; no firmware build uses it.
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
#define DETECTOR_V1 1
#define DETECTOR_ESCORT 1
#define MENU_CLOSE_ON_ALERT 1
#define BOARD_BOOT_PIN 0
#define TEST_HOOKS 0
#define FW_VERSION "sim"
#define FW_BUILD "Dec 15 2026 09:30:00"
#include "Arduino.h"
#include <lvgl.h>
#include "r8_protocol.h"
#include "mute_hold.h"
#include "ds1_protocol.h"
#include "v1_protocol.h"
#include "escort_protocol.h"
#include "uniden_settings.h"
#include "link_text.h"
#include "link_policy.h"
uint32_t simMs = 1000;
extern "C" uint32_t millis(void) { return simMs; }
int simBoot = 0;
SerialStub Serial;
EspStub ESP;

// ---- state the core owns (same names and meaning as src/core/core.h)
static volatile bool gV1Active = false;
static volatile uint8_t gV1Mode = 0;
static volatile uint16_t gV1Bogey = 0;
static volatile int gV1MuteReq = -1, gV1ModeReq = -1;
static bool v1Name(const std::string& n) { return v1::nameIsV1(n); }
static volatile bool gTrace = false;
static volatile bool gEscActive = false;
static volatile int gEscMuteReq = -1;
static volatile bool gEscToggle = false;
static volatile bool gEscCobra = false;
static volatile int gEscLockReq = -1;
static inline bool escAlertLocked(const r8::Alert& a) { return gEscActive && a.lockedOut; }
static volatile int gEscGps = -1;
static volatile bool gEscColorOk = true;
static inline bool escLockButton(const r8::Alert& a) { return gEscActive && gEscGps != 0 && (a.band == "X" || a.band == "K" || a.lockedOut); }
static volatile int gEscSens = -1, gEscSensReq = -1;
static uint8_t gEscSensList[8]; static volatile uint8_t gEscSensN = 0;
static volatile bool gEscLogin = false;
static volatile int gEscQuiet = -1, gEscQuietReq = -1, gEscAutoMute = -1, gEscColor = -1, gEscSetReq = -1;
static volatile int gEscBand0 = -1, gEscBand4 = -1, gEscBandReq = -1;
static bool escName(const std::string& n) { return esc::nameIsEscort(n); }

struct Shared { r8::Telemetry tel; r8::AlertSnapshot alerts; bool connected = false; uint32_t telMs = 0, upMs = 0;
  uint32_t pktOk = 0, pktBad = 0, notifyCount = 0; char lastRaw[48] = ""; r8::DetSettings det; uint32_t detSeq = 0; };
static Shared g;
struct Guard {};
static volatile bool gLinkEnabled = true;
static volatile bool gBleStopped = true;
static void dlog(const char* fmt, ...) { va_list ap; va_start(ap, fmt); vprintf(fmt, ap); va_end(ap); puts(""); }
static volatile int gPhone = 0;
static char gModelTxt[16] = "R8W";
static volatile uint8_t gLinkPhase = lt::SEARCH;
static const uint32_t PAIR_BOOT_MS = 180000, PAIR_MENU_MS = 120000;
static volatile int gPhoneBonds = 1;
static volatile bool gForgetReq = false, gFindDetReq = false;
static bool pairingActive() { return false; }
static int pairingSecsLeft() { return 0; }
static void pairingOpen(uint32_t, const char*) {}
static bool gShot = false;
static volatile uint32_t gPhoneUnmuteMs = 0;
static volatile int gMuteReq = -1;
static std::string gDetName;
static bool gDs1Probe = false;                      // the sim's DS1 switch (scenario 29)
static bool ds1Now() { return gDs1Probe; }

static const int NBRANDS = 0;
enum { IB_SPEED, IB_VOLT, IB_COMPASS, IB_LOGO1, IB_LOGO2, IB_N };
static const char* const IB_NAME[IB_N] = {"Speed", "Voltage", "Compass", "Dodge", "Dodge R/T"};
static const int IB_BASIC = IB_LOGO1;
static int gInfo = IB_SPEED;
enum Mode : uint8_t { M_SEARCH, M_NODATA, M_IDLE, M_CAM, M_ALERT };
struct View {
  Mode mode = M_SEARCH; bool connected = false; bool hasSpeed = false; int speed = 0; bool muted = false; int muteVal = -1;
  std::string band; bool hasFreq = false; float freq = 0; int strength = 0; char dir = 'F'; int laserId = -1;
  std::string camKind; int camDist = -1; int camLimit = -1; bool hasVolt = false; float volt = 0; std::string heading;
  int extraAlerts = 0; bool linkOn = true; uint32_t pktOk = 0, pktBad = 0; int dataAgeS = -1; int upAgeS = -1; char raw[48] = "";
};
static View buildView() {                                // core.h buildView, without the lock
  const Shared& s = g; View v; uint32_t now = millis();
  v.connected = s.connected; v.linkOn = gLinkEnabled; v.pktOk = s.pktOk; v.pktBad = s.pktBad; strlcpy(v.raw, s.lastRaw, sizeof v.raw);
  v.hasSpeed = s.tel.hasSpeed; v.speed = s.tel.speed; v.hasVolt = s.tel.hasVoltage; v.volt = s.tel.voltage;
  if (s.tel.hasHeading) v.heading = s.tel.heading;
  bool fresh = s.telMs != 0 && (now - s.telMs) < 5000;
  v.dataAgeS = s.telMs ? (int)((now - s.telMs) / 1000) : -1;
  v.upAgeS = s.connected && s.upMs ? (int)((now - s.upMs) / 1000) : -1;
  int p = r8::primaryAlert(s.alerts);
  if (!s.connected) v.mode = M_SEARCH;
  else if (p >= 0) {
    const r8::Alert& a = s.alerts.alerts[p];
    v.mode = M_ALERT; v.band = r8::prettyBand(a.band); v.hasFreq = a.hasFreq; v.freq = a.freqGhz;
    v.strength = a.strength; v.dir = a.dir; v.muted = a.muted; v.muteVal = a.muteVal; v.laserId = a.laserId;
    v.extraAlerts = (int)s.alerts.alerts.size() - 1;
  } else if (!fresh) v.mode = M_NODATA;
  else if (s.tel.camActive) { v.mode = M_CAM; v.camKind = s.tel.camKind; v.camDist = s.tel.camDistFt; v.camLimit = s.tel.camLimit; }
  else v.mode = M_IDLE;
  return v;
}
static bool needFull = true;
static Preferences prefs;
enum { LY_NORMAL, LY_FLIP, LY_HUD, LY_HUDFLIP, LY_N };
static const char* const LY_NAME[LY_N] = {"Normal", "Flip", "HUD", "HUD flip"};
static int gLayout = LY_NORMAL;
static const uint8_t BR_PCT[] = {5, 15, 30, 50, 75, 100};
static const int BR_N = sizeof(BR_PCT) / sizeof(BR_PCT[0]);
enum { AC_RED, AC_BLUE, AC_GREEN, AC_ORANGE, AC_YELLOW, AC_WHITE, AC_VIOLET, AC_N };
static const char* const AC_NAME[AC_N] = {"Red", "Blue", "Green", "Orange", "Yellow", "White", "Violet"};
enum { AB_X, AB_K, AB_KA, AB_MR, AB_CAM, AB_LASER, AB_CLEAR, AB_N };
static const char* const AB_NAME[AB_N] = {"X band", "K band", "Ka band", "MRCD / MRCT", "Gatso / camera", "Laser", "Clear text"};
static uint8_t gArrowCol[AB_N] = {AC_RED, AC_YELLOW, AC_BLUE, AC_RED, AC_RED, AC_RED, AC_GREEN};
static int gBright = BR_N - 1, gBrightPct = 100;
static void setLinkEnabled(bool on) { gLinkEnabled = on; }
static bool menuOpen = false, menuDirty = false;
static void gracefulRestart(const char*, bool) {}
static void applyBrightness() {}
static void cfgReply() {}
static std::vector<std::string> sentCmds;
static void queueDetectorCommand(const char* c) { sentCmds.push_back(c); printf("[cmd] %s\n", c); }
static void queueDetectorSetting(int, int) {}
namespace dg {
  static bool wifiOn = false; static char staIp[20] = ""; static uint32_t seq = 0; static uint16_t rBoot = 3;
  struct Counters { uint32_t detConnects = 4, detDrops = 1, pairFail = 0; } C;
  static void wifiStart(Preferences&) {} static void wifiStop() {}
  static void restartWhy(const char*) {}
  static int lineCount() { return 3; }
  static bool line(int i, char* b, size_t n, bool) { const char* t[3] = {"[ble] connected", "[ble] subscribed alerts", "[relay] phone connected"}; strlcpy(b, t[i], n); return true; }
}
#include "mute_service.h"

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
bool shotFreeze() { return false; }
void shotRows(int, int) {}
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
static bool start(const char*, const char*,bool=false) { return true; }
static void restart() {}
}
#include "spotter_link.h"  // what a Spotter reports (fed with sample lines for the diagnostics shot)
#include "t4s3_ui.h"

static void settle(int loops = 6) { for (int i = 0; i < loops; i++) { simMs += 60; g.telMs = simMs; View v = buildView(); ui::loop(v); } lv_refr_now(nullptr); }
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
// clears the alert (past the alert hold) so the next scenario builds a fresh alert screen: the alert screen reads the
// detector family (gV1Active / gEscActive) when it is built
static void clearAlert() { g.alerts = r8::AlertSnapshot(); ui::lastWarnMs = 0; simMs += 5000; settle(); ui::requestRebuild(); }
static r8::Alert mkAlert(const char* band, int strength, char dir, float f, bool muted = false) {
  r8::Alert a; a.band = band; a.strength = strength; a.dir = dir; a.hasFreq = f > 0; a.freqGhz = f;
  if (f > 0) { char b[16]; snprintf(b, sizeof b, "%.3f", f); a.freqStr = b; }
  a.muted = muted; a.muteVal = muted ? 2 : 1; return a;
}
static void setSnap(const std::vector<r8::Alert>& v) { r8::AlertSnapshot s; s.ok = true; s.alerts = v; g.alerts = s; g.connected = true; }

int main(int argc, char** argv) {
  const char* dir = argc > 1 ? argv[1] : ".";
  const bool por = argc > 2 && !strcmp(argv[2], "port");
  const char* th = THEME_CLASSIC ? "classic" : THEME_SCOPE ? "scope" : THEME_REDLINE ? "redline" : THEME_VALENTINE ? "valentine" : THEME_HORIZON ? "horizon" : THEME_STRATA ? "strata" : THEME_NEXUS ? "nexus" : "vortex";
  char nm[96];
  #define SHOT(n) do { snprintf(nm, sizeof nm, "%s-%s-%s", th, por ? "portrait" : "landscape", n); dump(dir, nm); } while (0)
  gShot = true;                                       // like the device screenshots: model + phone shown, steady speed
  prefs.putUChar("orient", por ? 2 : 0);
  ui::begin();
  setDet();
  setTel("62.0&0&NW,62,193,C&0&12&D&D"); g.tel.hasSpeed = true; g.tel.speed = 62; g.tel.hasHeading = true; g.tel.heading = "NW"; g.tel.hasVoltage = true; g.tel.voltage = 12.1f;
  g.upMs = simMs;
  settle(); SHOT("01_idle");
#if THEME_NEXUS || THEME_STRATA
  gShot = false; gPhone = 0; g.connected = false; settle(); SHOT("03_connecting");
  gShot = true; gPhone = 1; g.connected = true; g.telMs = simMs; settle();
#endif
#if THEME_STRATA
  ui::gStrataBrand=8;ui::gStrataZone=2;strcpy(ui::gStrataModel,"DURANGO");
  for(int i=0;i<strata::PANEL_COUNT;i++){ui::gStrataPanel=i;settle();char name[32];snprintf(name,sizeof name,"strata-panel-%d",i);SHOT(name);}
  ui::gStrataPanel=strata::SPEED;settle();
  ui::page=ui::PG_STRATA;settle();SHOT("strata-home-menu");
  ui::page=ui::PG_STVEH;settle();SHOT("strata-vehicle-menu");
  ui::page=ui::PG_STCLOCK;settle();SHOT("strata-clock-menu");
  ui::page=ui::PG_MAIN;settle();
#endif
  g.det.displayMode = r8::DM_SCAN; g.detSeq++; settle(); SHOT("02_idle_scan");
  g.det.displayMode = r8::DM_MODE; g.detSeq++;
  setAlerts("1,00,KA,5,33,34.7000,S,1&1,01,K,4,33,24.1500,F,1&1,02,X,2,33,10.5250,R,1&0&0"); settle(); SHOT("10_ka_multi");
  setAlerts("1,00,KA,4,33,34.7000,S,1&1,01,K,3,33,24.1500,F,1&1,02,X,2,33,10.5250,R,1&1,03,K,1,33,24.1990,F,1&0"); settle(); SHOT("11_ka_three_more");
  setAlerts("1,00,K,5,33,24.1520,F,1&0&0&0"); settle(); SHOT("12_k_lockout");
  setAlerts("1,00,X,8,33,10.5250,R,3&0&0&0"); settle(); SHOT("13_x_locked_out");
  setAlerts("1,00,K,5,33,24.1500,F,2&0&0&0"); settle(); SHOT("14_k_muted");
  setAlerts("1,01,LASER,8,0,15,0,1&0&0&0"); settle(); SHOT("15_laser");
  setAlerts("1,02,LASER,8,33,1,F,1,0&0&0&0"); settle(); SHOT("16_laser_jam");
  setAlerts("1,01,LASER,8,33,1,F,1,0&0&0&0"); settle(); SHOT("16b_laser_disarmed");
  setAlerts("1,01,LASER,8,33,1,F,1,30&0&0&0"); settle(); SHOT("16c_laser_receive_only");
  setAlerts("1,00,MRCT,5,33,24.1500,F,1&0&0&0"); settle(); SHOT("16d_photo_radar_mrct");
  g.alerts = r8::AlertSnapshot(); setTel("62.0&SPEEDCAM,1140,45&NW,62,193,C&0&12&D&D"); g.tel.hasSpeed = true; g.tel.speed = 62; g.tel.hasHeading = true; g.tel.heading = "NW";
  simMs += 5000; ui::lastWarnMs = 0; g.telMs = simMs; settle(); SHOT("17_speed_camera");
  g.tel.camActive = false; g.telMs = simMs; simMs += 5000; settle();

  // ---- laser scenarios: Uniden (real captures), Valentine 1, Escort, Cobra
  clearAlert(); strlcpy(gModelTxt, "R4W", sizeof gModelTxt);
  setAlerts("1,02,LASER,5,0,1,0,1,0&0&0&0"); settle(); SHOT("20_uniden_r4_laser_jam");
  clearAlert(); strlcpy(gModelTxt, "R8W", sizeof gModelTxt);
  setAlerts("1,01,LASER,5,0,1,F,1&0&0&0"); settle(); SHOT("21_uniden_laser_arrow");
  clearAlert(); setAlerts("1,00,KA,6,33,34.7000,F,1&1,01,LASER,5,0,1,F,1&0&0"); settle(); SHOT("22_uniden_ka_plus_laser_row");
  clearAlert(); setAlerts("1,01,LASER,8,0,1,F,1&1,00,K,4,33,24.1500,R,1&0&0"); settle(); SHOT("23_uniden_laser_plus_k_row");
  clearAlert(); setAlerts("1,00,K,5,33,24.1500,F,1&0&0&0"); settle(); SHOT("24_uniden_k_radar");
  // Valentine 1 (match-detector colours: gColSrc 0). The core names it "V1" and keeps the Uniden settings it had.
  // Bogey counter "L" (segments d e f) for the laser.
  gV1Active = true; strlcpy(gModelTxt, "V1", sizeof gModelTxt); gV1Bogey = 0x38 | (0x38 << 8); clearAlert();
  setSnap({mkAlert("LASER", 8, 'F', 0)}); settle(); SHOT("25_v1_laser");
  // r8::primaryAlert ranks strength first: a LASER at 8 beats the Ka at 6, so 26 shows LASER as the main alert with Ka
  // and K in the extras line; 26b drops the laser to 5 so the Ka is the main alert and the laser is in the extras line
  clearAlert(); setSnap({mkAlert("KA", 6, 'F', 34.700f), mkAlert("LASER", 8, 'F', 0), mkAlert("K", 3, 'R', 24.150f)}); settle(); SHOT("26_v1_ka_plus_laser");
  gV1Bogey = 0x06 | (0x06 << 8);                      // "1"
  clearAlert(); setSnap({mkAlert("KA", 6, 'F', 34.700f), mkAlert("LASER", 5, 'F', 0), mkAlert("K", 3, 'R', 24.150f)}); settle(); SHOT("26b_v1_ka_main_laser_row");
  // V1 set for the PR pictures: idle, K, Ka with other bogeys, a muted signal, photo radar
  gV1Mode = 2; gV1Bogey = 0x38 | (0x38 << 8); clearAlert(); settle(); SHOT("27a_v1_idle");
  gV1Bogey = 0x06 | (0x06 << 8);
  clearAlert(); setSnap({mkAlert("K", 5, 'F', 24.152f)}); settle(); SHOT("27b_v1_k");
  gV1Bogey = 0x5B | (0x5B << 8);
  clearAlert(); setSnap({mkAlert("KA", 4, 'S', 34.700f), mkAlert("K", 3, 'F', 24.150f), mkAlert("X", 2, 'R', 10.525f), mkAlert("K", 1, 'F', 24.199f)}); settle(); SHOT("27c_v1_ka_more");
  gV1Bogey = 0x06 | (0x06 << 8);
  clearAlert(); setSnap({mkAlert("X", 8, 'R', 10.525f, true)}); settle(); SHOT("27d_v1_x_muted");
  clearAlert(); setSnap({mkAlert("MRCT", 6, 'F', 0)}); settle(); SHOT("27e_v1_photo_mrct");
  clearAlert(); setSnap({mkAlert("DS3D HD", 6, 'F', 0)}); settle(); SHOT("27f_v1_photo_ds3d_hd");
  gV1Active = false; gV1Bogey = 0; strlcpy(gModelTxt, "R8W", sizeof gModelTxt); clearAlert();
  // Escort family: the core clears the Uniden settings and telemetry when one links (ble_task.h), so no Uniden colours
  // and no speed from before
  const r8::DetSettings detU = g.det; const r8::Telemetry telU = g.tel;
  g.det = r8::DetSettings(); g.tel = r8::Telemetry(); g.detSeq++;
  gEscActive = true; gEscCobra = false; gEscToggle = false; strlcpy(gModelTxt, "Redline 360c", sizeof gModelTxt); clearAlert();
  { r8::Alert a = mkAlert("LASER", 8, 'N', 0); a.laserRate = 0; setSnap({a}); } settle(); SHOT("27_escort_laser");
  // Redline 360c set for the PR pictures: idle, K, Ka with others, a muted signal
  gEscSens = 0; clearAlert(); settle(); SHOT("27g_esc_idle");
  clearAlert(); setSnap({mkAlert("K", 5, 'F', 24.152f)}); settle(); SHOT("27h_esc_k");
  gEscGps = 1; clearAlert(); setSnap({mkAlert("K", 5, 'F', 24.152f)}); settle(); SHOT("27l_esc_k_lockout");
  clearAlert(); { r8::Alert a = mkAlert("X", 8, 'R', 10.525f); a.lockedOut = true; setSnap({a}); } settle(); SHOT("27m_esc_x_locked_out");
  clearAlert(); setSnap({mkAlert("KA", 4, 'S', 34.700f), mkAlert("K", 3, 'F', 24.150f), mkAlert("X", 2, 'R', 10.525f), mkAlert("K", 1, 'F', 24.199f)}); settle(); SHOT("27i_esc_ka_more");
  clearAlert(); setSnap({mkAlert("X", 8, 'R', 10.525f, true)}); settle(); SHOT("27j_esc_x_muted");
  clearAlert(); { r8::Alert a = mkAlert("LASER", 8, 'N', 0); a.laserRate = 0; setSnap({a}); } settle(); SHOT("27k_esc_laser");

  gEscCobra = true; gEscToggle = true; strlcpy(gModelTxt, "RAD 700i", sizeof gModelTxt); clearAlert();
  { r8::Alert a = mkAlert("LASER", 4, 'N', 0); a.laserRate = 125; setSnap({a}); } settle(); SHOT("28_cobra_laser_pps");
  // a laser in the extra rows, and a Ka main alert, for the Escort family and a Cobra
  clearAlert(); { r8::Alert l = mkAlert("LASER", 4, 'N', 0); l.laserRate = 125; setSnap({mkAlert("KA", 6, 'F', 34.700f), l}); } settle(); SHOT("28b_cobra_ka_plus_laser_row");
  gEscCobra = false; gEscToggle = false; strlcpy(gModelTxt, "Redline 360c", sizeof gModelTxt); clearAlert();
  setSnap({mkAlert("KA", 6, 'F', 34.700f), mkAlert("LASER", 5, 'N', 0)}); settle(); SHOT("28c_escort_ka_plus_laser_row");
  gEscActive = false; gEscCobra = false; gEscToggle = false; strlcpy(gModelTxt, "R8W", sizeof gModelTxt);
  g.det = detU; g.tel = telU; g.detSeq++; clearAlert();
  // Radenso DS1 (identified from its firmware string): laser, then K radar for the radar check
  gDs1Probe = true; strlcpy(gModelTxt, "DS1", sizeof gModelTxt); clearAlert();
  setSnap({mkAlert("LASER", 8, 'F', 0)}); settle(); SHOT("29_ds1_laser");
  clearAlert(); setSnap({mkAlert("K", 5, 'F', 24.150f)}); settle(); SHOT("29b_ds1_k_radar");
  gDs1Probe = false; strlcpy(gModelTxt, "R8W", sizeof gModelTxt); clearAlert();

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
