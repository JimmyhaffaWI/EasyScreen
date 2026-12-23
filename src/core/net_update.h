// net_update.h - join the home Wi-Fi and install a firmware update straight from GitHub (no phone, no PC). Any board can
// use it; a board's UI only supplies the Wi-Fi credentials and shows the progress (see cyd_ui.h for one).
//
// Flow: join Wi-Fi -> set the clock (needed to check the HTTPS certificate) -> read latest.json -> compare the build
// -> download the app image over HTTPS (Mozilla root certificate bundle) into the spare app slot -> check size, MD5
// (and SHA-256 when the manifest has it) before the new slot is activated -> restart. If anything fails, the running
// firmware is left untouched: the update only writes the other app slot and switches to it after every check passed.
// Needs a partition table with two app slots (otadata + ota_0 + ota_1); a board without one reports it and updates over USB only.
//
// Where it looks: <UPDATE_BASE>latest.json and the file the manifest names, next to it. The default is
// the board's own folder on the main branch, https://raw.githubusercontent.com/<owner>/EasyScreen/main/<board>/dist/
// (the CYD folder is the one CYDs in the field already read, so its path and format must not change).
#pragma once
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <Update.h>
#include <esp_ota_ops.h>
#include <mbedtls/sha256.h>
#include <time.h>
#include <esp_sntp.h>
#include "board.h"
#include "manifest.h"

extern const uint8_t rootca_crt_bundle_start[] asm("_binary_x509_crt_bundle_start");   // Mozilla root certificates (in the framework)

#ifndef UPDATE_BRANCH
#ifdef EASYSCREEN_MERGE_TEST
#define UPDATE_BRANCH "merge-test"
#elif defined(EASYSCREEN_TEST_BRANCH)
#define UPDATE_BRANCH "test-branch"
#else
#define UPDATE_BRANCH "main"
#endif
#endif
#ifndef UPDATE_BASE
#define UPDATE_BASE "https://raw.githubusercontent.com/JimmyhaffaWI/EasyScreen/" UPDATE_BRANCH "/" BOARD_NAME "/dist/"
#endif
#ifndef UPDATE_MANIFEST
#define UPDATE_MANIFEST "latest.json"
#endif

namespace net {

typedef void (*Say)(const char* msg);

struct Manifest { String build, file, md5, sha256; uint32_t size = 0; };

static bool cancelled() { return digitalRead(BOARD_BOOT_PIN) == LOW; }          // BOOT button

// Room for an update: the app slot that is not running. null / the running slot itself = no OTA layout.
static uint32_t maxApp() {
  const esp_partition_t* next = esp_ota_get_next_update_partition(nullptr);
  const esp_partition_t* run = esp_ota_get_running_partition();
  return (next && run && next != run) ? next->size : 0;
}

static bool join(const char* ssid, const char* pass, Say say) {
  if (!ssid[0]) return false;
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, pass);
  char m[80]; snprintf(m, sizeof m, "Joining %s...", ssid); say(m);
  for (uint32_t t0 = millis(); millis() - t0 < 25000;) {
    if (WiFi.status() == WL_CONNECTED) return true;
    if (cancelled()) return false;
    delay(200);
  }
  return false;
}

static bool syncClock(Say say, bool fresh=false) {
  say("Setting the clock...");
  if(fresh)(void)sntp_get_sync_status();
  configTime(0, 0, "pool.ntp.org", "time.google.com", "time.cloudflare.com");
  for (uint32_t t0 = millis(); millis() - t0 < 12000;) {
    if (time(nullptr) > 1700000000 && (!fresh || sntp_get_sync_status()==SNTP_SYNC_STATUS_COMPLETED)) return true;
    if(cancelled()) return false;
    delay(200);
  }
  return false;
}

static bool open(HTTPClient& http, WiFiClientSecure& cli, const String& url) {
  cli.setCACertBundle(rootca_crt_bundle_start);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setTimeout(15000);
  http.useHTTP10(true);
  return http.begin(cli, url);
}

static bool fetchManifest(Manifest& m, bool demo, Say say, String& err) {
  say("Looking for updates...");
  if (!maxApp()) { err = "this display has no second app slot: flash the full image over USB once"; return false; }
  HTTPClient http; WiFiClientSecure cli;
  if (!open(http, cli, String(UPDATE_BASE) + UPDATE_MANIFEST)) { err = "could not start the download"; return false; }
  int code = http.GET();
  if (code == 404) { err = "no update is published for " BOARD_NAME " yet"; http.end(); return false; }   // e.g. a theme before its first release
  if (code != 200) { err = code > 0 ? String("update server answered ") + code + " (is the GitHub repo public?)" : String("could not reach GitHub: ") + http.errorToString(code); http.end(); return false; }
  String j = http.getString(); http.end();
  manifest::Entry e; std::string why;
  if (!manifest::parse(j.c_str(), demo, maxApp(), e, why)) { err = why.c_str(); return false; }
#if defined(CROWPANEL_LVGL_EXPERIMENTAL) && CROWPANEL_LVGL_EXPERIMENTAL
  // Experimental backend must never consume a legacy or cross-board image.
  const std::string suffix = demo ? "_demo" : "_real";
  const std::string expected = std::string(BOARD_NAME) + (demo ? "_demo-update.bin" : "-update.bin");
  if (manifest::jget(j.c_str(), "board" + suffix) != BOARD_NAME ||
      e.file != expected || !manifest::isHex(e.sha256, 64)) {
    err = "incompatible LVGL update manifest"; return false;
  }
#endif
  m.build = e.build.c_str(); m.file = e.file.c_str(); m.md5 = e.md5.c_str(); m.sha256 = e.sha256.c_str(); m.size = e.size;
  return true;
}

static bool install(const Manifest& m, Say say, void (*progress)(int), String& err) {
  say("Downloading the update...");
  HTTPClient http; WiFiClientSecure cli;
  if (!open(http, cli, String(UPDATE_BASE) + m.file)) { err = "could not start the download"; return false; }
  int code = http.GET();
  if (code != 200) { err = String("download failed (") + code + ")"; http.end(); return false; }
  const int len = http.getSize();
  if (len <= 0 || (uint32_t)len != m.size) { err = "the file size does not match the update list"; http.end(); return false; }
  if (!Update.begin(len)) { err = String("no room for the update: ") + Update.errorString() + ". Flash the full image over USB once."; http.end(); return false; }
  Update.setMD5(m.md5.c_str());
  mbedtls_sha256_context sha; mbedtls_sha256_init(&sha); mbedtls_sha256_starts_ret(&sha, 0);
  const bool checkSha = m.sha256.length() == 64;
  WiFiClient* st = http.getStreamPtr();
  uint8_t buf[1024]; int got = 0; uint32_t last = millis(); int shown = -1; bool first = true;
  while (got < len) {
    size_t av = st->available();
    if (av) {
      if (first && av < 64) av = 64;                                 // a small first piece: wait for the whole app header
      int n = st->readBytes(buf, av > sizeof buf ? sizeof buf : av);
      if (n <= 0) break;
      if (first) {                                                   // an app image: 0xE9 header, app descriptor magic at offset 32
        first = false;
        if (n < 40 || buf[0] != 0xE9 || buf[32] != 0x32 || buf[33] != 0x54 || buf[34] != 0xCD || buf[35] != 0xAB) { err = "the downloaded file is not an app image"; Update.abort(); http.end(); mbedtls_sha256_free(&sha); return false; }
      }
      if (Update.write(buf, n) != (size_t)n) { err = Update.errorString(); Update.abort(); http.end(); mbedtls_sha256_free(&sha); return false; }
      if (checkSha) mbedtls_sha256_update_ret(&sha, buf, n);
      got += n; last = millis();
      int pct = (int)((int64_t)got * 100 / len); if (pct > 99) pct = 99;
      if (pct != shown) { shown = pct; progress(pct); }
    } else {
      if (!st->connected()) break;
      if (millis() - last > 20000) { err = "the download stalled"; Update.abort(); http.end(); mbedtls_sha256_free(&sha); return false; }
      if (cancelled()) { err = "cancelled"; Update.abort(); http.end(); mbedtls_sha256_free(&sha); return false; }
      delay(2);
    }
  }
  http.end();
  if (got != len) { err = "the download was cut short"; Update.abort(); mbedtls_sha256_free(&sha); return false; }
  if (checkSha) {                                                    // before the new slot is activated
    uint8_t d[32]; mbedtls_sha256_finish_ret(&sha, d);
    char hex[65]; for (int i = 0; i < 32; i++) snprintf(hex + 2 * i, 3, "%02x", d[i]);
    if (strcasecmp(hex, m.sha256.c_str()) != 0) { err = "the SHA-256 check failed"; Update.abort(); mbedtls_sha256_free(&sha); return false; }
  }
  mbedtls_sha256_free(&sha);
  if (!Update.end(true)) { err = Update.errorString(); return false; }       // checks the MD5 before the new slot is activated
  return true;
}

}  // namespace net
