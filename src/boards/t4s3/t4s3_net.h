// t4s3_net.h - the T4-S3's Wi-Fi side of Menu > Software Update: the network scan for the Wi-Fi picker, and the update
// itself (join the home Wi-Fi, read the manifest, download and install, restart), done by core/net_update.h.
//
// The update runs in its own task with a big stack (the TLS handshake needs far more than the Arduino loop task has).
// That task never touches LVGL: it only writes a status line, a percentage and the result into the shared state below,
// and the UI loop (t4s3_ui.h, runUpdate) draws them and restarts the display at the end. Same steps as the CYD's
// runUpdateBody (src/boards/cyd/cyd_ui.h): pause Bluetooth, stop the relay and the Wi-Fi log page, free the BLE stack.
// Included by t4s3_ui.h at file scope (it needs the core's globals). The host simulator defines T4S3_NO_NET and
// supplies its own stand-in for namespace upd.
#pragma once
#include "net_update.h"

namespace upd {

struct Net { char ssid[34]; int8_t rssi; bool open; };

enum State : uint8_t { S_IDLE, S_RUN, S_OK, S_LATEST, S_FAIL };
struct Status { State state; int pct; char line[100]; char err[110]; uint32_t seq; };

static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static Status st = {S_IDLE, -1, "", "", 0};
static char ssid[40], pass[72];
static bool clockOnly=false;

static void get(Status& out) { portENTER_CRITICAL(&mux); out = st; portEXIT_CRITICAL(&mux); }

static void note(const char* what) { prefs.putString("updstep", what); }   // survives a crash, shown on the next start

static void say(const char* m) {
  Serial.printf("[update] %s\n", m);
  { char t[60]; snprintf(t, sizeof t, "%s [%uK free]", m, (unsigned)(ESP.getFreeHeap() / 1024)); note(t); }
  portENTER_CRITICAL(&mux); strlcpy(st.line, m, sizeof st.line); st.seq++; portEXIT_CRITICAL(&mux);
}
static void progress(int pct) { portENTER_CRITICAL(&mux); st.pct = pct; st.seq++; portEXIT_CRITICAL(&mux); }
static void finish(State s, const char* err) {
  portENTER_CRITICAL(&mux); st.state = s; strlcpy(st.err, err ? err : "", sizeof st.err); st.seq++; portEXIT_CRITICAL(&mux);
}

// Networks in range, strongest first, each name once. Blocking (about 2 to 4 s).
static int scan(Net* out, int max) {
  if (!dg::wifiOn) WiFi.mode(WIFI_STA);
  const int n = WiFi.scanNetworks(false, false);
  int k = 0;
  for (int pass = 0; pass < (n > 0 ? n : 0) && k < max; pass++) {     // repeatedly take the strongest not yet listed
    int best = -1;
    for (int i = 0; i < n; i++) {
      String s = WiFi.SSID(i); if (!s.length()) continue;
      bool dup = false; for (int j = 0; j < k; j++) if (s == out[j].ssid) dup = true;
      if (dup) continue;
      if (best < 0 || WiFi.RSSI(i) > WiFi.RSSI(best)) best = i;
    }
    if (best < 0) break;
    strlcpy(out[k].ssid, WiFi.SSID(best).c_str(), sizeof out[k].ssid);
    out[k].rssi = (int8_t)WiFi.RSSI(best); out[k].open = WiFi.encryptionType(best) == WIFI_AUTH_OPEN; k++;
  }
  WiFi.scanDelete();
  if (!dg::wifiOn) WiFi.mode(WIFI_OFF);
  return k;
}

static void body() {
  gLinkEnabled = false;             // the BLE task stops starting new work and parks
#if !DEMO_MODE && RELAY
  relayStop();
#endif
  if (dg::wifiOn) dg::wifiStop();   // free the radio and the memory: Bluetooth stays off until the restart
  say("Pausing Bluetooth...");
#if !DEMO_MODE
  // Wait for the BLE task to park (ble_task.h sets gBleStopped) before freeing the stack it uses; a connect under way
  // can take up to 8 s. deinit(false): only the radio and host stack, not our GATT server (deleting a live server
  // crashed on the CYD, see cyd_ui.h). Every path below ends in a restart, so nothing uses BLE again.
  { const uint32_t t0 = millis(); while (!gBleStopped && millis() - t0 < 9000) delay(50);
    if (!gBleStopped) Serial.println("[update] BLE task did not park in time; going on anyway"); }
  NimBLEDevice::deinit(false);
#else
  delay(1000);
#endif
  String err; bool ok = false, newer = false; net::Manifest m;
  if (!ssid[0]) err = "no Wi-Fi network set up";
  else if (!net::join(ssid, pass, say)) err = net::cancelled() ? String("cancelled") : String("could not join ") + ssid + " (check the password)";
  else if (!net::syncClock(say,clockOnly)) err = "could not set the clock (no internet?)";
  else if(clockOnly){ok=true;}
  else if (net::fetchManifest(m, DEMO_MODE, say, err)) {
    if (m.build == FW_BUILD) say("Already up to date");
    else {
      newer = true; char t[100]; snprintf(t, sizeof t, "Installing %s", m.build.c_str()); say(t);
      progress(0);
      ok = net::install(m, say, progress, err);
    }
  }
  WiFi.disconnect(true); WiFi.mode(WIFI_OFF);
  Serial.printf("[update] %s\n", ok ? "installed" : (err.length() ? err.c_str() : "up to date"));
  note(ok ? (clockOnly?"clock synced":"installed OK") : err.length() ? (String("failed: ") + err).c_str() : "already up to date");
  finish(ok ? S_OK : (!newer && !err.length()) ? S_LATEST : S_FAIL, err.c_str());
}
static void task(void*) { body(); vTaskDelete(nullptr); }

// Starts the update in the background; get() follows it. False if the task could not be made (then nothing changed).
static bool start(const char* s, const char* p,bool onlyClock=false) {
  clockOnly=onlyClock;
  strlcpy(ssid, s, sizeof ssid); strlcpy(pass, p, sizeof pass);
  portENTER_CRITICAL(&mux); st.state = S_RUN; st.pct = -1; st.line[0] = st.err[0] = 0; st.seq++; portEXIT_CRITICAL(&mux);
  note("starting");
  if (xTaskCreatePinnedToCore(task, "upd", 24576, nullptr, 2, nullptr, 1) != pdPASS) {
    note("no memory for the update task"); finish(S_IDLE, ""); return false;
  }
  return true;
}

static void restart() { ESP.restart(); }

}  // namespace upd
