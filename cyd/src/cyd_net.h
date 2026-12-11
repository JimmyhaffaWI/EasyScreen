// cyd_net.h - join the home Wi-Fi and install a firmware update straight from GitHub (no phone, no PC).
// Flow: join Wi-Fi -> set the clock (needed to check the HTTPS certificate) -> read latest.json -> compare the build
// -> download the app image over HTTPS into the spare app slot -> the MD5 from latest.json is checked before the new
// slot is activated -> restart. If anything fails, the running firmware is left untouched.
#pragma once
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <Update.h>
#include <time.h>

extern const uint8_t rootca_crt_bundle_start[] asm("_binary_x509_crt_bundle_start");   // Mozilla root certificates (in the framework)

#ifndef UPDATE_BASE
#define UPDATE_BASE "https://raw.githubusercontent.com/JimmyhaffaWI/EasyScreen/main/cyd/dist/"
#endif

namespace net {

typedef void (*Say)(const char* msg);

struct Manifest { String build, file, md5; uint32_t size = 0; };

static bool cancelled() { return digitalRead(0) == LOW; }          // BOOT button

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

static bool syncClock(Say say) {
  say("Setting the clock...");
  configTime(0, 0, "pool.ntp.org", "time.google.com", "time.cloudflare.com");
  for (uint32_t t0 = millis(); millis() - t0 < 12000;) {
    if (time(nullptr) > 1700000000) return true;
    delay(200);
  }
  return false;
}

// the value of "key" in a flat JSON object: a quoted string or a bare number
static String jget(const String& j, const char* key) {
  String k = String("\"") + key + "\"";
  int i = j.indexOf(k);
  if (i < 0) return "";
  i = j.indexOf(':', i + k.length());
  if (i < 0) return "";
  i++;
  while (i < (int)j.length() && (j[i] == ' ' || j[i] == '\n' || j[i] == '\r' || j[i] == '\t')) i++;
  if (i >= (int)j.length()) return "";
  if (j[i] == '"') { int e = j.indexOf('"', i + 1); return e < 0 ? String("") : j.substring(i + 1, e); }
  int e = i; while (e < (int)j.length() && j[e] != ',' && j[e] != '}' && j[e] != '\n') e++;
  String v = j.substring(i, e); v.trim(); return v;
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
  HTTPClient http; WiFiClientSecure cli;
  if (!open(http, cli, String(UPDATE_BASE) + "latest.json")) { err = "could not start the download"; return false; }
  int code = http.GET();
  if (code != 200) { err = code > 0 ? String("update server answered ") + code + " (is the GitHub repo public?)" : String("could not reach GitHub: ") + http.errorToString(code); http.end(); return false; }
  String j = http.getString(); http.end();
  const char* sfx = demo ? "_demo" : "_real";
  m.build = jget(j, (String("build") + sfx).c_str());
  m.file = jget(j, (String("file") + sfx).c_str());
  m.md5 = jget(j, (String("md5") + sfx).c_str());
  m.size = (uint32_t)jget(j, (String("size") + sfx).c_str()).toInt();
  if (!m.build.length() || !m.file.length() || m.md5.length() != 32 || m.size < 100000 || m.size > 0x1F0000) { err = "the update list is not valid"; return false; }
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
  WiFiClient* st = http.getStreamPtr();
  uint8_t buf[1024]; int got = 0; uint32_t last = millis(); int shown = -1; bool first = true;
  while (got < len) {
    size_t av = st->available();
    if (av) {
      int n = st->readBytes(buf, av > sizeof buf ? sizeof buf : av);
      if (n <= 0) break;
      if (first) {                                                   // an app image: 0xE9 header, app descriptor magic at offset 32
        first = false;
        if (n < 40 || buf[0] != 0xE9 || buf[32] != 0x32 || buf[33] != 0x54 || buf[34] != 0xCD || buf[35] != 0xAB) { err = "the downloaded file is not an app image"; Update.abort(); http.end(); return false; }
      }
      if (Update.write(buf, n) != (size_t)n) { err = Update.errorString(); Update.abort(); http.end(); return false; }
      got += n; last = millis();
      int pct = (int)((int64_t)got * 100 / len); if (pct > 99) pct = 99;
      if (pct != shown) { shown = pct; progress(pct); }
    } else {
      if (!st->connected()) break;
      if (millis() - last > 20000) { err = "the download stalled"; Update.abort(); http.end(); return false; }
      if (cancelled()) { err = "cancelled"; Update.abort(); http.end(); return false; }
      delay(2);
    }
  }
  http.end();
  if (got != len) { err = "the download was cut short"; Update.abort(); return false; }
  if (!Update.end(true)) { err = Update.errorString(); return false; }       // checks the MD5 before the new slot is activated
  return true;
}

}  // namespace net
