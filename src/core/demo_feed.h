// demo_feed.h - fake alerts for the _demo builds (no detector needed). Part of the core translation unit (see core.h).
#pragma once
#if DEMO_MODE
// Settings1 as read from an R8W (first 80 bytes, frame colour set to Red), so the demo
// shows the same colours and idle display as the real detector.
static const char* const kDemoSet1 =
    "010204040732ff010100013c00000100" "0101010101ffffffffffffff00010100" "010001ffff0102000100010101000100"
    "01000100010500040000010000000000" "01000100000001050608020003ff0201";
static void demoSettings() {
  std::string v;
  for (const char* h = kDemoSet1; h[0] && h[1]; h += 2) { char b[3] = {h[0], h[1], 0}; v.push_back((char)strtoul(b, nullptr, 16)); }
  r8::DetSettings d = r8::parseSettings1(v);
  d.laserGunId = true;                   // the detector's "Laser Gun ID" setting: on, so laser alerts name the gun
  Guard gd; g.det = d; g.detSeq++;
}
// Generates the same text the detector sends and runs it through the real parser.
static int gDemoPin = -1;                // "!demo <second>": hold the demo at one moment (screenshots); -1 = run
static char gDemoAlert[160] = "";        // "!alert <raw>": show this exact alert packet (demo build); "!alert" clears
static bool gEscDemo = false;            // "!escfeed <hex>": show this Escort alert table (decoded by the Escort parser)
static r8::AlertSnapshot gEscDemoSnap;
static void demoFeed() {
  static uint32_t last = 0;
  if (millis() - last < 250) return;
  last = millis();
  if (!gLinkEnabled) return;             // menu "Radar link: OFF" pauses the demo feed too

  uint32_t t = gDemoPin >= 0 ? (uint32_t)gDemoPin : (millis() / 1000) % 56;
  int speed = gShot ? 62 : 55 + (int)(t % 7);
  char poi[40] = "0";
  char al[160] = "0&0&0&0";

  if (t < 6) {
    // idle
  } else if (t < 14) {
    snprintf(al, sizeof al, "1,00,K,%d,40,24.1520,F,1&0&0&0", 1 + (int)(t - 6));
  } else if (t < 20) {
    snprintf(al, sizeof al, "1,00,KA,%d,50,34.7000,S,1&0&0&0", 2 + (int)(t - 14));
  } else if (t < 26) {
    snprintf(al, sizeof al, "1,00,X,%d,30,10.5250,R,3&0&0&0", 8 - (int)(t - 20));   // in mute memory: UNLOCK
  } else if (t < 34) {
    snprintf(poi, sizeof poi, "SPEEDCAM,%d,45", 1500 - (int)(t - 26) * 180);
  } else if (t < 40) {
    snprintf(al, sizeof al, "1,01,LASER,8,0,1,0,1&0&0&0");      // as a real R8W sends it (laser test)
  } else if (t < 48) {
    snprintf(al, sizeof al, "1,00,K,3,40,24.1500,F,2&1,00,KA,%d,60,34.7000,S,1&1,00,X,2,20,10.5250,R,1&1,00,K,1,12,24.1990,F,1",
             4 + (int)(t - 40) % 4);
  }

  char tel[120];
  snprintf(tel, sizeof tel, "12.4&%s&NW,%d,640,C&0&12&D&D", poi, speed);

  r8::Telemetry tt;
  r8::AlertSnapshot aa;
  bool okT = r8::parseTelemetry(tel, tt);
  if (gDemoAlert[0]) strlcpy(al, gDemoAlert, sizeof al);
  bool okA = r8::parseAlerts(al, aa, r8::nameIsR9W(gModelTxt));   // "!model R9W": the R9W merge
  if (gEscDemo) { aa = gEscDemoSnap; okA = true; }
  Guard gd;
  g.connected = true;
  if (okT) { g.tel = tt; g.telMs = millis(); }
  if (okA) g.alerts = aa;
}
#endif
