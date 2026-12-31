// sim.cpp - renders the CYD screens (src/boards/cyd/cyd_ui.h; with -DCYD_CLASSIC=1 the Classic ones of cyd_classic.h) on a PC, to check them without a board.
// It compiles the real core.h (demo configuration), the real board_ui.h and cyd_ui.h against the fake TFT_eSPI in this
// folder, which draws into a 320x240 RGB565 frame buffer, feeds demo packets through the real parsers, and writes each
// screen as a PPM (build.sh turns them into PNGs). Host tool only.
#define DEMO_MODE 1
#define MENU_CLOSE_ON_ALERT 0
#define UI_DETECTOR_WRITES 0
#define DETECTOR_DS1 0
#define FW_BUILD "sim"
#include "Arduino.h"
uint32_t simMs = 1000;
extern "C" uint32_t millis(void) { return simMs; }
int simBoot = 0;
SerialStub Serial;
EspStub ESP;

#include "core.h"          // the real shared state and view model (with the sim's diag.h)
#include "ble_link.h"      // empty in the demo configuration
#include "spotter_link.h"  // what a Spotter reports (fed with sample lines for the diagnostics shot)
static void applyBrightness() {}
static void cfgReply() {}
static std::vector<std::string> sentCmds;
static void queueDetectorCommand(const char* c) { sentCmds.push_back(c); }
static void queueDetectorSetting(int, int) {}
#include "board_ui.h"      // the real CYD board_ui.h: TFT_eSPI (fake), touch.h, cyd_ui.h

static void setDet(int leftDisplay) {
  std::string s;
  for (const char* h = "010204040732ff010100013c00000100" "0101010101ffffffffffffff00010100" "010001ffff0102000100010101000100"
                       "01000100010500040000010000000000" "01000100000001050608020003ff0201"; h[0] && h[1]; h += 2) { char b[3] = {h[0], h[1], 0}; s.push_back((char)strtoul(b, nullptr, 16)); }
  r8::DetSettings d = r8::parseSettings1(s);        // an R8W's Settings1 with the frame colour set to Red, as the demo build uses
  d.laserGunId = true; d.leftDisplay = leftDisplay;
  g.det = d; g.detSeq++;
}
static void setAlerts(const char* raw) { r8::AlertSnapshot a; r8::parseAlerts(raw, a); g.alerts = a; g.connected = true; }
static void setTel(const char* raw) { r8::Telemetry t; r8::parseTelemetry(raw, t); g.tel = t; g.telMs = simMs; g.connected = true; }
static void settle(int loops = 4) { for (int i = 0; i < loops; i++) { simMs += 60; View v = buildView(); ui::loop(v); } }
static void dump(const char* name) {
  char fn[128]; snprintf(fn, sizeof fn, "%s/%s.ppm", getenv("SIM_OUT") ? getenv("SIM_OUT") : ".", name);
  FILE* f = fopen(fn, "wb"); fprintf(f, "P6\n320 240\n255\n");
  for (int i = 0; i < 320 * 240; i++) { uint16_t c = simFb[i]; uint8_t rgb[3] = {(uint8_t)(((c >> 11) & 31) * 255 / 31), (uint8_t)(((c >> 5) & 63) * 255 / 63), (uint8_t)((c & 31) * 255 / 31)}; fwrite(rgb, 1, 3, f); }
  fclose(f);
  // what every pixel is (text / shape / outline / label fill) and which string wrote it: input of gapcheck.py
  snprintf(fn, sizeof fn, "%s/%s.layers", getenv("SIM_OUT") ? getenv("SIM_OUT") : ".", name);
  f = fopen(fn, "wb"); fwrite(simCls, 1, sizeof simCls, f); fwrite(simTid, sizeof simTid[0], 320 * 240, f); fclose(f);
  printf("%-16s overlaps (text over shape, shape over text, text over text): %d\n", name, simOverlaps); simOverlaps = 0;
}

// Every menu page as a PPM (menu-<name>), and its touch areas checked: on screen, not overlapping, one way back.
static int menuProblems = 0;
static void menuCheck(const char* n) {
  int backs = 0;
  for (int i = 0; i < ui::nHits; i++) {
    const auto& a = ui::hits[i];
    if (a.id == ui::A_BACK || (a.id == ui::A_ITEM && a.arg == 24)) backs++;
    if (a.x < 0 || a.y < 0 || a.x + a.w > 320 || a.y + a.h > 240) { printf("MENU FAIL %s: touch area %d off screen\n", n, i); menuProblems++; }
    for (int j = i + 1; j < ui::nHits; j++) {
      const auto& b = ui::hits[j];
      if (a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h) { printf("MENU FAIL %s: touch areas %d and %d overlap\n", n, i, j); menuProblems++; }
    }
  }
  if (backs > 1) { printf("MENU FAIL %s: %d back controls\n", n, backs); menuProblems++; }
  if (!ui::nHits) { printf("MENU FAIL %s: nothing to touch\n", n); menuProblems++; }
}
static void menuPage(int p, const char* n) {
  ui::page = (ui::Page)p; ui::resetKeys(); settle();
  char name[32]; snprintf(name, sizeof name, "menu-%s", n); dump(name); menuCheck(name);
}
static void menuPages() {
  menuPage(ui::PG_LAYOUT, "layout"); menuPage(ui::PG_COLORS, "colors"); menuPage(ui::PG_DIAG, "diag"); menuPage(ui::PG_FORGET, "forget");
  menuPage(ui::PG_FINDDET, "detector"); menuPage(ui::PG_UPDATE, "update"); menuPage(ui::PG_WIFI, "wifi"); menuPage(ui::PG_KEYS, "keyboard");
#if CYD_PANEL_COMPAT
  menuPage(ui::PG_PANEL, "panel");
#endif
#if !CYD_SCOPE && !CYD_HORIZON
  menuPage(ui::PG_INFO, "info");
#endif
#if CYD_STRATA
  menuPage(ui::PG_STVEH, "vehicle"); menuPage(ui::PG_STCLOCK, "clock"); menuPage(ui::PG_BRAND, "brand");
  for (int i = 0; i < 4; i++) { if (i == 3 && !CYD_PANEL_COMPAT) break; ui::stMenuPage = i; char n[8]; snprintf(n, sizeof n, "main%d", i); menuPage(ui::PG_MENU, n); }
  ui::stMenuPage = 0;
#else
  menuPage(ui::PG_MENU, "main");
#endif
  ui::page = ui::PG_MAIN; ui::resetKeys(); settle();
  printf("menu pages: %d problems\n", menuProblems);
}

int main() {
  ui::begin();
  gShot = true;                                     // "!set shot 1": the detector model and a connected phone in the status bar, a steady speed
  gPhone = 1; strcpy(gModelTxt, "R8W");
  setDet(r8::LD_SPEED_COMPASS);
  setTel("12.1&0&NE,62,193,C&0&12&D&D");
  settle(); dump("idle");
#if CYD_NEXUS || CYD_STRATA
  gShot = false; gPhone = 0; g.connected = false; settle(); dump("connecting");
  gShot = true; gPhone = 1; g.connected = true; g.telMs = simMs; settle();
#endif
#if CYD_STRATA
  ui::gStrataBrand=8;ui::gStrataZone=2;strcpy(ui::gStrataModel,"DURANGO");
  for(int i=0;i<strata::PANEL_COUNT;i++){ui::gStrataPanel=i;settle();char name[32];snprintf(name,sizeof name,"strata-panel-%d",i);dump(name);}
  ui::gStrataPanel=strata::SPEED;settle();
  ui::page=ui::PG_INFO;ui::resetKeys();settle();dump("strata-home-menu");
  ui::page=ui::PG_STVEH;ui::resetKeys();settle();dump("strata-vehicle-menu");
  ui::page=ui::PG_STCLOCK;ui::resetKeys();settle();dump("strata-clock-menu");
  ui::page=ui::PG_MAIN;ui::resetKeys();settle();
  setAlerts("1,00,K,5,33,24.1500,F,1&0&0&0");settle();dump("strata-alert");
#endif
  setAlerts("1,00,KA,6,33,34.7000,F,1&1,01,K,3,33,24.1500,R,1&1,02,X,2,33,10.5250,S,1&0&0"); settle(); dump("ka-multi-alert");
  setAlerts("1,00,LASER,8,0,15,0,1&0&0&0"); settle(); dump("laser");
  setAlerts("1,00,X,8,33,10.5250,F,4&0&0&0"); settle(); dump("locked-out");
#if CYD_REDLINE
  setAlerts("1,00,K,5,33,24.1500,R,1&0&0&0"); settle(); dump("rear");           // the bottom arrow
  setAlerts("1,00,KA,7,33,35.5000,S,1&0&0&0"); settle(); dump("side");         // both side arrows
  g.alerts = r8::AlertSnapshot(); strcpy(gModelTxt, "R4W"); settle();
  setAlerts("1,00,K,4,33,24.1250,0,1&0&0&0"); settle(); dump("front-only");      // a detector with no direction in its alerts
  strcpy(gModelTxt, "R8W");
  ui::page = ui::PG_COLORS; settle(); dump("colors");                              // Menu > Colors: the Redline parts
  { const uint8_t c[6] = {4, 1, 5, 3, 2, 7}; memcpy(ui::gRlCol, c, 6); ui::resetKeys(); }
  ui::page = ui::PG_MAIN; settle();
  setAlerts("1,00,KA,6,33,34.7000,F,1&0&0&0"); settle(); dump("custom-colors");
  memcpy(ui::gRlCol, ui::RL_DEF, 6); ui::resetKeys();
  // Menu > Info Box choices in the left square
  g.alerts = r8::AlertSnapshot(); ui::gInfoMatch = false;
  gInfo = IB_VOLT; ui::resetKeys(); settle(); dump("info-volt");
  gInfo = IB_COMPASS; ui::resetKeys(); settle(); dump("info-compass");
  gInfo = IB_N + 1; ui::resetKeys(); settle(); dump("info-brand");                 // a car brand left over from another look: speed
  ui::page = ui::PG_INFO; ui::resetKeys(); settle(); dump("info-menu"); ui::page = ui::PG_MAIN; ui::resetKeys(); settle();
  gInfo = IB_SPEED; ui::gInfoMatch = true; ui::resetKeys();
#endif
#if !CYD_REDLINE && !CYD_SCOPE && !CYD_HORIZON && !CYD_STRATA
  // car-brand logos in the Info Box (stored compressed in brands.h, unpacked when shown)
  g.alerts = r8::AlertSnapshot(); ui::gInfoMatch = false;
  gInfo = IB_N + 2; ui::resetKeys(); settle(); dump("brand-2");
  gInfo = IB_N + 29; ui::resetKeys(); settle(); dump("brand-29");
  gInfo = IB_SPEED; settle(); dump("brand-off");                                     // back to a reading: the logo is cleared
  ui::gInfoMatch = true; ui::resetKeys(); settle();
#endif
#if CYD_SCOPE
  setAlerts("1,00,K,3,33,24.1250,F,1&0&0&0"); settle(); dump("k-ahead");
  setAlerts("1,00,KA,7,33,35.5000,S,1&0&0&0"); settle(); dump("side");                // both sides
  setAlerts("1,00,K,3,33,24.1250,F,2&0&0&0"); settle(); dump("muted");
  g.alerts = r8::AlertSnapshot(); setTel("12.1&SPEEDCAM,820,55&NE,62,193,C&0&12&D&D"); settle(); dump("camera");
  g.tel.camActive = false; setTel("12.1&0&NE,62,193,C&0&12&D&D"); settle();
  ui::page = ui::PG_COLORS; settle(); dump("settings");                               // Menu > Color Settings: the Scope settings
  ui::page = ui::PG_MENU; ui::resetKeys(); settle(); dump("menu");
  ui::page = ui::PG_MAIN; ui::resetKeys(); settle();
  for (int ph = 1; ph < 4; ph++) {                                                    // the other phosphor colours
    static const char* const nm[4] = {"", "phosphor-cyan", "phosphor-white", "phosphor-night"};
    ui::gScPh = ph; ui::resetKeys();
    setAlerts("1,00,KA,6,33,34.7000,R,1&1,01,K,3,33,24.1500,F,1&0&0"); settle(); dump(nm[ph]);
  }
  ui::gScPh = 0; ui::gScMph = false; ui::gScCmp = false; ui::resetKeys(); settle(); dump("speed-compass-off");
  ui::gScMph = ui::gScCmp = true; ui::resetKeys(); g.alerts = r8::AlertSnapshot(); settle();
#endif
  spotLine("I|0.1.0|Spotter|roof|25");
  spotLine("H|b|5a:11:22:33:44:55|P|80|80|-67|Axon body cam (BWCDEVICE)|");
  spotLine("H|w|00:30:44:12:34:56|F|60|60|-58|Cradlepoint Router|IBR900-1a2");
  spotLine("H|b|00:1d:96:01:02:03|P|70|70|-81|WatchGuard Video camera|");
  spotLine("S|3600|212|38|3");
  ui::page = ui::PG_DIAG; ui::resetKeys(); settle(); dump("diag-spotter");
  ui::page = ui::PG_MAIN; ui::resetKeys(); settle();
  // Pi box alerts (cyd_pi.h): its hello, two hints (the +PI mark), then alerts while the detector is quiet, and under a radar alert
  g.alerts = r8::AlertSnapshot();
  spotLine("G|b|5a:11:22:33:44:55"); spotLine("G|b|00:1d:96:01:02:03");
  spotLine("I|pi0.3/0.3.0|Pi box|roof|25");
  spotLine("H|r|sdr-b14|L|60|60|-70|Band 14 (FirstNet) uplink|");
  setTel("12.1&0&NE,62,193,C&0&12&D&D"); settle(8); dump("pi-hints");
  spotLine("W|2|SDR2,USB drive"); setTel("12.1&0&NE,62,193,C&0&12&D&D"); settle(8); dump("pi-down");   // "+PI ?": an input is down
  ui::page = ui::PG_DIAG; ui::resetKeys(); settle(); dump("pi-diag"); ui::page = ui::PG_MAIN; ui::resetKeys(); settle();
  spotLine("W|0|");
  spotLine("H|b|5a:11:22:33:44:66|P|90|90|-58|Axon body cam (BWCDEVICE)||Body cam"); setTel("12.1&0&NE,62,193,C&0&12&D&D"); settle(8); dump("pi-police");
  spotLine("H|r|combo|P|90|90|-55|Likely police vehicle approaching|radio+router|Radio + router"); setTel("12.1&0&NE,62,193,C&0&12&D&D"); settle(8); dump("pi-combo");
  spotLine("G|r|combo"); spotLine("G|b|5a:11:22:33:44:66");
  spotLine("H|w|b4:1e:52:01:02:03|R|85|85|-66|Flock Safety MAC||Flock cam"); setTel("12.1&0&NE,62,193,C&0&12&D&D"); settle(8); dump("pi-camera");
  spotLine("G|w|b4:1e:52:01:02:03");
  spotLine("H|r|combo|P|80|80|-60|Likely police vehicle|router+Ka/laser|Router + Ka");
  setTel("12.1&0&NE,62,193,C&0&12&D&D"); setAlerts("1,00,KA,6,33,34.7000,F,1&0&0&0"); settle(8); dump("pi-under-radar");
  g.alerts = r8::AlertSnapshot(); spotLine("G|r|combo"); spotLine("G|w|00:30:44:12:34:56"); spotLine("G|r|sdr-b14"); settle();
  if (!getenv("SIM_ALL")) return 0;
  g.alerts = r8::AlertSnapshot(); settle(); setDet(r8::LD_SPEED); settle(); dump("01_idle_speed");
  setAlerts("1,00,K,5,33,24.1500,F,1&0&0&0"); settle(); dump("10_alert_k");
  setAlerts("1,00,X,8,33,10.5250,F,2&0&0&0"); settle(); dump("11_alert_muted");
  setAlerts("1,02,LASER,8,33,1,F,1,0&0&0&0"); settle(); dump("12_alert_jam");
  g.alerts = r8::AlertSnapshot(); setTel("12.1&SPEEDCAM,820,55&NE,62,193,C&0&12&D&D"); settle(); dump("13_camera");
  g.tel.camActive = false; settle();
  ui::page = ui::PG_MENU; settle(); dump("20_menu");
  menuPages();
  return menuProblems ? 1 : 0;
}
