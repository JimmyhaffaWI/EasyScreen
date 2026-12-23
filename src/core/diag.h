// Diagnostics: event log (survives soft resets / crashes), raw packet capture, counters, serial commands and an
// on-demand Wi-Fi log page. Everything here is passive: it only records what the firmware already does.
#pragma once
#include <Arduino.h>
#include <stdarg.h>
#include <string>
#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <esp_system.h>
#include <esp_core_dump.h>
#include "image_board.h"
#include "board.h"
#include "link_policy.h"       // lk::bootReason

#define FW_BUILD __DATE__ " " __TIME__
#ifndef FW_VERSION
#define FW_VERSION "1.5.0"   // fallback for standalone host tools; release version is fw_version.h
                              // (patch = small update, minor = big one); a push to main then publishes the release. FW_BUILD (compile date and time) is what the update manifest compares
#endif

namespace dg {

// ---- event log in RTC memory: kept across crashes and software resets (lost only when power is removed)
static const int LOG_N = 48, LOG_W = 72;
struct LogLine { uint32_t ms; uint16_t boot; char t[LOG_W]; };
RTC_NOINIT_ATTR static uint32_t rMagic;
RTC_NOINIT_ATTR static uint16_t rBoot;
RTC_NOINIT_ATTR static uint32_t rCount;            // total lines ever written
RTC_NOINIT_ATTR static LogLine rLog[LOG_N];
// Why the display restarted itself (gracefulRestart, an update): set just before the restart, logged on the boot line.
RTC_NOINIT_ATTR static uint32_t rWhyMagic;
RTC_NOINIT_ATTR static char rWhy[40];
static void restartWhy(const char* why, bool keep = false) {
  if (keep && rWhyMagic == 0x52535731u && rWhy[0]) return;   // a reason given earlier on this path stays
  snprintf(rWhy, sizeof rWhy, "%s", why ? why : ""); rWhyMagic = 0x52535731u;
}
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static volatile uint32_t seq = 0;                   // bumps on every new line (screens use it to redraw)

// ---- counters
struct Counters {
  volatile uint32_t detConnects = 0, detDrops = 0, pairFail = 0, connFail = 0, phoneConnects = 0, phoneDrops = 0;
  volatile uint32_t telBad = 0, alertBad = 0, writesFwd = 0;
  volatile uint32_t lastLinkSec = 0, longestLinkSec = 0;     // length of the previous / longest detector connection
} C;
static uint32_t linkUpMs = 0, phoneUpMs = 0, wifiMs = 0;

// ---- last raw packets (RAM only)
struct Raw { uint32_t ms; char tag; char s[56]; };
static const int RAW_N = 12;
static Raw raws[RAW_N]; static int rawHead = 0, rawCnt = 0;

static const char* resetName(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON: return "power-on";   case ESP_RST_SW: return "software";  case ESP_RST_PANIC: return "CRASH(panic)";
    case ESP_RST_INT_WDT: return "CRASH(int wdt)"; case ESP_RST_TASK_WDT: return "CRASH(task wdt)"; case ESP_RST_WDT: return "CRASH(wdt)";
    case ESP_RST_BROWNOUT: return "BROWNOUT(power dip)"; case ESP_RST_DEEPSLEEP: return "deep-sleep"; case ESP_RST_EXT: return "external";
    default: return "unknown";
  }
}

// ---- drive log (T4-S3 tester builds): every log line and raw packet also goes to the built-in flash ("spiffs"
// partition, LittleFS), so a drive can be read back later. Lines are buffered in RAM and written every 5 s.
// Two files of up to 1.4 MB each (drive.log, drive.old) = the newest ~2.8 MB.
#ifndef DRIVE_LOG
#define DRIVE_LOG 0
#endif
#if DRIVE_LOG
}  // namespace dg
#include <LittleFS.h>
namespace dg {
static const size_t DL_BUF = 8192, DL_MAX = 1400000;
static char dlBuf[DL_BUF]; static size_t dlLen = 0; static uint32_t dlDropped = 0;
static bool dlOn = false; static uint32_t dlSession = 0;
static volatile bool flushReq = false;   // any task: write the buffer out on the next loop pass (link summary lines)
static void dlAppend(char tag, const char* msg) {
  char l[200];
  int n = snprintf(l, sizeof l, "%lu.%01lu %c %s\n", (unsigned long)(millis() / 1000), (unsigned long)((millis() % 1000) / 100), tag, msg);
  if (n <= 0) return; if (n >= (int)sizeof l) n = sizeof l - 1;
  portENTER_CRITICAL(&mux);
  if (dlLen + n <= DL_BUF) { memcpy(dlBuf + dlLen, l, n); dlLen += n; } else dlDropped++;
  portEXIT_CRITICAL(&mux);
}
static void driveFlush(bool force = false) {
  static uint32_t last = 0;
  if (!dlOn) return;
  if (!force && !flushReq && millis() - last < 5000 && dlLen < DL_BUF * 3 / 4) return;
  last = millis(); flushReq = false;
  static char out[DL_BUF]; size_t n; uint32_t drop;
  portENTER_CRITICAL(&mux);
  n = dlLen; memcpy(out, dlBuf, n); dlLen = 0; drop = dlDropped; dlDropped = 0;
  portEXIT_CRITICAL(&mux);
  if (!n && !drop) return;
  File f = LittleFS.open("/drive.log", "a");
  if (!f) return;
  if (drop) f.printf("%lu ! %u lines dropped (buffer full)\n", (unsigned long)(millis() / 1000), (unsigned)drop);
  f.write((const uint8_t*)out, n);
  size_t sz = f.size(); f.close();
  if (sz > DL_MAX) { LittleFS.remove("/drive.old"); LittleFS.rename("/drive.log", "/drive.old"); }
}
static void driveBegin() {
  if (!LittleFS.begin(true, "/littlefs", 5, "spiffs")) { Serial.println("[drivelog] mount failed"); return; }
  Preferences p; p.begin("dlog", false); dlSession = p.getUInt("n", 0) + 1; p.putUInt("n", dlSession); p.end();
  dlOn = true;
  File f = LittleFS.open("/drive.log", "a");
  // The clock is only known here after a software restart (it survives one). UTC here: the time zone isn't loaded yet.
  char clk[40] = "clock not set yet";
  { time_t now = time(nullptr); struct tm t;
    if (now > 1700000000) { gmtime_r(&now, &t); strftime(clk, sizeof clk, "%Y-%m-%d %H:%M:%S UTC", &t); } }
  if (f) { f.printf("\n===== power-up session %u, build %s, %s =====\n", (unsigned)dlSession, FW_BUILD, clk); f.close(); }
}
static void driveDump() {   // print both files over USB (old first); paced so fewer bytes drop
  driveFlush(true);
  const char* names[2] = {"/drive.old", "/drive.log"};
  for (const char* nm : names) {
    File f = LittleFS.open(nm, "r"); if (!f) continue;
    Serial.printf("@FILE %s %u\n", nm, (unsigned)f.size());
    char b[256];
    while (f.available()) {
      size_t k = f.readBytes(b, sizeof b);
      uint32_t t0 = millis();
      while (Serial.availableForWrite() < (int)k && millis() - t0 < 200) delay(1);
      Serial.write((const uint8_t*)b, k); delay(2);
    }
    f.close();
  }
  Serial.println("\n@END");
}
#else
static volatile bool flushReq = false;
static inline void dlAppend(char, const char*) {}
static inline void driveFlush(bool = false) {}
#endif

static void add(const char* msg) {
  dlAppend('L', msg);
  portENTER_CRITICAL(&mux);
  LogLine& L = rLog[rCount % LOG_N];
  L.ms = millis(); L.boot = rBoot;
  strlcpy(L.t, msg, LOG_W);
  rCount++;
  seq = seq + 1;
  portEXIT_CRITICAL(&mux);
}
static void vlog(const char* fmt, va_list ap) {
  char b[LOG_W];
  vsnprintf(b, sizeof b, fmt, ap);
  Serial.printf("[%lu.%03lu] %s\n", (unsigned long)(millis() / 1000), (unsigned long)(millis() % 1000), b);
  add(b);
}
static void log(const char* fmt, ...) { va_list ap; va_start(ap, fmt); vlog(fmt, ap); va_end(ap); }

static int lineCount() { return rCount < LOG_N ? (int)rCount : LOG_N; }
// i = 0 is the oldest line still held
static bool line(int i, char* out, size_t n, bool withTime = true) {
  bool ok = false;
  portENTER_CRITICAL(&mux);
  if (i >= 0 && i < lineCount()) {
    const LogLine& L = rLog[(rCount - lineCount() + i) % LOG_N];
    if (withTime) snprintf(out, n, "b%u %lu.%01lu %s", L.boot, (unsigned long)(L.ms / 1000), (unsigned long)((L.ms % 1000) / 100), L.t);
    else strlcpy(out, L.t, n);
    ok = true;
  }
  portEXIT_CRITICAL(&mux);
  return ok;
}

// persist = false: kept in the RAM list below only, not written to the drive log (per-frame data while not tracing).
static void raw(char tag, const std::string& s, bool persist = true) {
#if DRIVE_LOG
  // Skip repeats (alerts repeat several times a second). A hash, not a kept string: two tasks call this, and copying
  // into a shared std::string from both can corrupt the heap.
  if (persist) { static uint32_t hA = 0, hT = 0, tA = 0, tT = 0;
    uint32_t h = 2166136261u; for (char c : s) h = (h ^ (uint8_t)c) * 16777619u;
    uint32_t& last = tag == 'A' ? hA : hT; uint32_t& t = tag == 'A' ? tA : tT;
    if (h != last || millis() - t > 10000) { last = h; t = millis(); dlAppend(tag, s.c_str()); } }
#else
  (void)persist;
#endif
  portENTER_CRITICAL(&mux);
  Raw& r = raws[rawHead]; r.ms = millis(); r.tag = tag; strlcpy(r.s, s.c_str(), sizeof r.s);
  for (char* p = r.s; *p; p++) if (*p < 32 || *p > 126) *p = '?';
  rawHead = (rawHead + 1) % RAW_N; if (rawCnt < RAW_N) rawCnt++;
  portEXIT_CRITICAL(&mux);
}

// ---- state shared with the page / screen (set from main.cpp)
static bool (*linkUpFn)() = nullptr;
static int  (*phonesFn)() = nullptr;
static void (*statsFn)(uint32_t& ok, uint32_t& bad) = nullptr;

static void statusLine(char* b, size_t n) {
  uint32_t ok = 0, bad = 0; if (statsFn) statsFn(ok, bad);
  snprintf(b, n, "up %lus heap %u min %u link %d phones %d pkt %u/%u",
           (unsigned long)(millis() / 1000), (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap(),
           linkUpFn ? (int)linkUpFn() : -1, phonesFn ? phonesFn() : -1, (unsigned)ok, (unsigned)bad);
}

static void dump(Print& p, bool full = true) {
  char b[128];
  p.printf("R8 CYD diagnostics   build %s   boot #%u\n", FW_BUILD, rBoot);
  statusLine(b, sizeof b); p.println(b);
  p.printf("detector: connects %u  drops %u  pair-fail %u  connect-fail %u  last link %us  longest %us\n",
           (unsigned)C.detConnects, (unsigned)C.detDrops, (unsigned)C.pairFail, (unsigned)C.connFail,
           (unsigned)C.lastLinkSec, (unsigned)C.longestLinkSec);
  p.printf("phone: connects %u  drops %u   bad packets: tel %u alert %u   writes forwarded %u\n",
           (unsigned)C.phoneConnects, (unsigned)C.phoneDrops, (unsigned)C.telBad, (unsigned)C.alertBad, (unsigned)C.writesFwd);
  p.println("\n--- event log (oldest first; b = boot number, then seconds since that boot) ---");
  for (int i = 0; i < lineCount(); i++) { if (line(i, b, sizeof b)) p.println(b); }
  if (full) {
    p.println("\n--- last raw packets (T = telemetry, A = alerts) ---");
    portENTER_CRITICAL(&mux);
    Raw cp[RAW_N]; int n = rawCnt, h = rawHead;
    for (int i = 0; i < n; i++) cp[i] = raws[(h - n + i + RAW_N) % RAW_N];
    portEXIT_CRITICAL(&mux);
    for (int i = 0; i < n; i++) p.printf("%lu.%01lu %c %s\n", (unsigned long)(cp[i].ms / 1000), (unsigned long)((cp[i].ms % 1000) / 100), cp[i].tag, cp[i].s);
  }
}

// ---- Wi-Fi log page (only while switched on in the menu)
static WebServer web(80);
static bool wifiOn = false;
static char apPass[9] = "";                    // the log page's Wi-Fi password: this display's own, made once (Preferences "appw")
static Preferences* wp = nullptr;
static char staIp[20] = "";

static String esc(const String& s) { String o; for (char c : s) { if (c == '<') o += "&lt;"; else if (c == '&') o += "&amp;"; else o += c; } return o; }

struct StrPrint : public Print {
  String s;
  size_t write(uint8_t c) override { s += (char)c; return 1; }
  size_t write(const uint8_t* b, size_t n) override { s.concat((const char*)b, n); return n; }
};

static void pageRoot() {
  StrPrint sp; dump(sp);
  String h = "<!doctype html><html><head><meta name=viewport content='width=device-width,initial-scale=1'><title>R8 CYD log</title>"
             "<style>body{font:14px sans-serif;margin:12px}pre{background:#111;color:#ddd;padding:8px;overflow:auto;font-size:12px}"
             "input,button{font-size:16px;margin:4px 0;padding:6px}</style></head><body><h3>R8 CYD diagnostics</h3>"
             "<p><a href='/'>Refresh</a> &nbsp; <a href='/log.txt'>Plain text (copy/download)</a> "
#if BOARD_WEB_UPDATE
             "&nbsp; <a href='/update'>Update firmware</a>"
#endif
             "</p><pre>";
  h += esc(sp.s);
  h += "</pre><h4>Home Wi-Fi (optional)</h4><p>Lets the display also join your home network (shows its address on the screen). "
       "Leave blank and Save to forget.</p><form method=post action=/wifi>SSID<br><input name=s><br>Password<br><input name=p type=password><br>"
       "<button>Save</button></form></body></html>";
  web.send(200, "text/html", h);
}
// ---- Wi-Fi firmware update: upload the <board>-update .bin (the app image, NOT the full 0x0 image) at /update
#if BOARD_WEB_UPDATE
static void (*updDraw)(int pct) = nullptr;     // set by the screen code: -1 = failed (repaint), 0..100 = progress, 101 = done
static String updErr; static bool updOk = false, updFirst = true; static ImageBoard updBoard; static size_t updGot = 0, updTotal = 0; static int updLast = -1;
static void pageUpdate() {
  String h = "<!doctype html><html><head><meta name=viewport content='width=device-width,initial-scale=1'><title>R8 CYD update</title>"
             "<style>body{font:15px sans-serif;margin:14px;max-width:560px}input,button{font-size:16px;margin:6px 0;padding:8px}"
             "#b{height:14px;background:#ddd;border-radius:7px;overflow:hidden}#p{height:100%;width:0;background:#2a7fff}</style></head><body>"
             "<h3>Update the display firmware</h3><p>Choose the <b>" BOARD_NAME "-update.bin</b> (or " BOARD_NAME "_demo-update.bin) file. "
             "Do not use the full <i>-full-0x0.bin</i> image here. The display restarts by itself when it is done; your settings are kept.</p>"
             "<input type=file id=f accept='.bin'><br><button id=g>Upload and update</button><div id=b><div id=p></div></div><p id=m></p>"
             "<script>g.onclick=function(){var x=f.files[0];if(!x){m.textContent='Choose the file first.';return}"
             "var r=new XMLHttpRequest(),d=new FormData();d.append('fw',x,x.name);r.open('POST','/update');"
             "r.upload.onprogress=function(e){if(e.lengthComputable)p.style.width=(100*e.loaded/e.total)+'%'};"
             "r.onload=function(){m.textContent=r.status==200?'Done. The display is restarting.':'Failed: '+r.responseText};"
             "r.onerror=function(){m.textContent='The connection dropped. If the display restarted, it worked.'};"
             "g.disabled=true;m.textContent='Uploading. Do not unplug the display.';r.send(d)}</script>"
             "<p><a href='/'>Back to the log</a></p></body></html>";
  web.send(200, "text/html", h);
}
static void updDone() {
  if (updErr.length() || !updOk) { web.send(500, "text/plain", updErr.length() ? updErr : String("update did not finish")); if (updDraw) updDraw(-1); return; }
  web.send(200, "text/plain", "OK");
  if (updDraw) updDraw(101);
  delay(600); ESP.restart();
}
static void updUpload() {
  HTTPUpload& u = web.upload();
  if (u.status == UPLOAD_FILE_START) {
    updErr = ""; updOk = false; updFirst = true; updBoard = ImageBoard(); updGot = 0; updLast = -1; wifiMs = millis();
    updTotal = (size_t)web.clientContentLength();
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) updErr = String("this display's flash layout has no update slot: flash the new full image with the PC tool once (") + Update.errorString() + ")";
    log("[upd] start %s (%u bytes)", u.filename.c_str(), (unsigned)updTotal);
    if (updDraw && !updErr.length()) updDraw(0);
  } else if (u.status == UPLOAD_FILE_WRITE) {
    if (updErr.length()) return;
    if (updFirst) {
      updFirst = false;
      // an app image starts with 0xE9 and has the app descriptor magic 0xABCD5432 at offset 32; the full 0x0 image does not
      if (u.currentSize < 40 || u.buf[0] != 0xE9 || u.buf[32] != 0x32 || u.buf[33] != 0x54 || u.buf[34] != 0xCD || u.buf[35] != 0xAB) {
        updErr = "this is not an app update file: use " BOARD_NAME "-update.bin, not the full 0x0 image"; Update.abort(); return;
      }
    }
    if (Update.write(u.buf, u.currentSize) != u.currentSize) { updErr = Update.errorString(); Update.abort(); return; }
    updBoard.feed(u.buf, u.currentSize);
    if (updBoard.foreign(BOARD_NAME)) { updErr = String("this file is for another board (") + updBoard.board + "): use " BOARD_NAME "-update.bin"; Update.abort(); return; }
    updGot += u.currentSize; wifiMs = millis();
    int pct = updTotal ? (int)(updGot * 100 / updTotal) : 0; if (pct > 99) pct = 99;
    if (pct != updLast && updDraw) { updLast = pct; updDraw(pct); }
  } else if (u.status == UPLOAD_FILE_END) {
    if (!updErr.length()) { if (Update.end(true)) updOk = true; else updErr = Update.errorString(); }
    log("[upd] %s", updOk ? "written, restarting" : updErr.c_str());
  } else if (u.status == UPLOAD_FILE_ABORTED) { Update.abort(); updErr = "upload interrupted"; }
}
#endif  // BOARD_WEB_UPDATE
static void pageText() { StrPrint sp; dump(sp); web.send(200, "text/plain", sp.s); }
static void pageWifi() {
  if (wp) { wp->putString("ssid", web.arg("s")); wp->putString("pass", web.arg("p")); }
  log("[wifi] home network %s", web.arg("s").length() ? "saved" : "cleared");
  web.sendHeader("Location", "/"); web.send(303);
}

static void wifiStart(Preferences& prefs) {
  if (wifiOn) return;
  wp = &prefs;
  WiFi.mode(WIFI_AP_STA);
  strlcpy(apPass, prefs.getString("appw", "").c_str(), sizeof apPass);
  if (strlen(apPass) != 8) { snprintf(apPass, sizeof apPass, "%08u", (unsigned)(esp_random() % 100000000u)); prefs.putString("appw", apPass); }
  WiFi.softAP(BOARD_WIFI_AP_SSID, apPass);
  String ss = prefs.getString("ssid", ""), pw = prefs.getString("pass", "");
  if (ss.length()) WiFi.begin(ss.c_str(), pw.c_str());
  web.on("/", pageRoot); web.on("/log.txt", pageText); web.on("/wifi", HTTP_POST, pageWifi);
#if BOARD_WEB_UPDATE
  web.on("/update", HTTP_GET, pageUpdate); web.on("/update", HTTP_POST, updDone, updUpload);
#endif
  web.begin();
  MDNS.begin("r8cyd");
  wifiOn = true; staIp[0] = 0; wifiMs = millis();
  log("[wifi] page ON: join " BOARD_WIFI_AP_SSID ", open 192.168.4.1");
}
static void wifiStop() {
  if (!wifiOn) return;
  web.stop(); MDNS.end();
  WiFi.disconnect(true); WiFi.mode(WIFI_OFF);
  wifiOn = false; staIp[0] = 0;
  log("[wifi] page OFF");
}
static void wifiPoll() {
  if (!wifiOn) return;
  web.handleClient();
  if (millis() - wifiMs > 20UL * 60UL * 1000UL) { wifiStop(); return; }   // never leave the radio on while driving
  if (!staIp[0] && WiFi.status() == WL_CONNECTED) {
    snprintf(staIp, sizeof staIp, "%s", WiFi.localIP().toString().c_str());
    log("[wifi] home network joined: %s", staIp);
  }
}

// ---- serial commands (115200 baud). Single keys: l = dump log, s = status, ? = help.
// Lines starting with "!" are handled by cmdFn (settings tool: !get, !set ..., !list, !ver, !reboot).
static bool (*cmdFn)(const char* line) = nullptr;
static void serialPoll() {
  static char buf[96]; static int n = 0; static bool inCmd = false;
  while (Serial.available()) {
    int c = Serial.read();
    if (!inCmd && n == 0) {
      if (c == '!') { inCmd = true; buf[n++] = (char)c; continue; }
      if (c == 'l' || c == 'L') { dump(Serial); continue; }
      if (c == 's' || c == 'S') { char b[128]; statusLine(b, sizeof b); Serial.println(b); continue; }
      if (c == '?') { Serial.println("commands: l = dump log + raw packets, s = status line"); continue; }
      continue;
    }
    if (c == '\n' || c == '\r') {
      if (n > 1) { buf[n] = 0; if (cmdFn) { if (!cmdFn(buf + 1)) Serial.println("@ERR unknown command"); } }
      n = 0; inCmd = false; continue;
    }
    if (n < (int)sizeof buf - 1) buf[n++] = (char)c; else { n = 0; inCmd = false; }
  }
  static uint32_t t = 0;
  if (millis() - t >= 30000) { t = millis(); char b[128]; statusLine(b, sizeof b); Serial.printf("[stat] %s\n", b); }
}

static void begin() {
  const bool fresh = (rMagic != 0xD1A60001u);
  if (fresh) { rMagic = 0xD1A60001u; rBoot = 0; rCount = 0; memset(rLog, 0, sizeof rLog); }
  rBoot++;
  char why[40] = "";
  if (!fresh && rWhyMagic == 0x52535731u) { memcpy(why, rWhy, sizeof why); why[sizeof why - 1] = 0; }
  rWhyMagic = 0; rWhy[0] = 0;
#if DRIVE_LOG
  driveBegin();
#endif
  const esp_reset_reason_t rr = esp_reset_reason();
  char rs[64]; lk::bootReason(rs, sizeof rs, resetName(rr), why, rr == ESP_RST_SW);
  log("=== boot #%u: reset=%s v%s build %s", rBoot, rs, FW_VERSION, FW_BUILD);
  if (fresh) log("(log was empty: power was removed)");
  // A crash leaves a core dump in flash. Log its summary (task, PC, backtrace) so the cause can be found from the log
  // alone, also after a drive with no USB: decode with xtensa-esp32s3-elf-addr2line -e firmware.elf <addresses>.
  // Then erase it, so each crash is reported once.
  if (esp_core_dump_image_check() == ESP_OK) {
    static esp_core_dump_summary_t s;
    if (esp_core_dump_get_summary(&s) == ESP_OK) {
      log("[crash] task %s pc 0x%08x cause %u%s", s.exc_task, (unsigned)s.exc_pc, (unsigned)s.ex_info.exc_cause, s.exc_bt_info.corrupted ? " (bt corrupt)" : "");
      for (uint32_t i = 0; i < s.exc_bt_info.depth && i < 16; i += 4) {   // log lines are short: 4 addresses per line
        char bt[48]; int n = 0; bt[0] = 0;
        for (uint32_t k = i; k < i + 4 && k < s.exc_bt_info.depth && k < 16; k++) n += snprintf(bt + n, sizeof bt - n, " %08x", (unsigned)s.exc_bt_info.bt[k]);
        log("[crash] bt%s", bt);
      }
    } else log("[crash] core dump present, no summary");
    esp_core_dump_image_erase();
  }
}

}  // namespace dg
