// Host-side tests for the shared core: protocol parsers, manual mute hold, the Wi-Fi update manifest.
//   g++ -std=c++11 -Wall -Wextra -I src/core test/host_test.cpp -o /tmp/r8test && /tmp/r8test
#include <cassert>
#include <cmath>
#include <cstdio>
#include "r8_protocol.h"
#include "uniden_settings.h"
#include "ds1_protocol.h"
#include "mute_hold.h"
#include "manifest.h"
#include "image_board.h"
#include "link_text.h"
#include "link_policy.h"

static int checks = 0;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)

int main() {
  using namespace r8;

  // --- telemetry: documented example
  { Telemetry t; CHECK(parseTelemetry("12.1&0&W,0,193,C&0&12&D&D", t));
    CHECK(t.hasVoltage && fabsf(t.voltage - 12.1f) < 0.001f);
    CHECK(!t.camActive); CHECK(t.hasHeading && t.heading == "W");
    CHECK(t.hasSpeed && t.speed == 0); CHECK(t.gpsLocked); }

  // Speed formatting from a real-shaped R8 telemetry packet and Settings1 units.
  // 62 mph rounds to 100 km/h; the parsed speed must remain untouched.
  { Telemetry t; CHECK(parseTelemetry("12.1&0&W,62,193,C&0&12&D&D", t));
    std::string settings(70, '\xff');
    settings[S_SPEED_UNIT] = 0; DetSettings mph = parseSettings1(settings);
    settings[S_SPEED_UNIT] = 1; DetSettings kmh = parseSettings1(settings);
    CHECK(mph.valid && mph.speedUnitKnown && !mph.kmh);
    CHECK(kmh.valid && kmh.speedUnitKnown && kmh.kmh);
    CHECK(t.hasSpeed && displaySpeed(t.speed, mph.kmh) == 62);
    CHECK(displaySpeed(t.speed, kmh.kmh) == 100 && t.speed == 62);
    CHECK(displaySpeed(t.speed, mph.kmh) == 62);
    settings[S_SPEED_UNIT] = '\xff'; CHECK(!parseSettings1(settings).speedUnitKnown);
    settings[S_SPEED_UNIT] = 2; CHECK(!parseSettings1(settings).speedUnitKnown);
    CHECK(!parseSettings1(settings.substr(0, 68)).speedUnitKnown); }
  { const int mph[] = {0, 1, 25, 35, 45, 55, 60, 70, 100, 299};
    const int kmh[] = {0, 2, 40, 56, 72, 89, 97, 113, 161, 481};
    for (unsigned i = 0; i < sizeof mph / sizeof mph[0]; ++i) {
      CHECK(displaySpeed(mph[i], false) == mph[i]);
      CHECK(displaySpeed(mph[i], true) == kmh[i]);
    } }
  { Telemetry t; CHECK(parseTelemetry("12.1&0&0,0,0,D&0&12&D&D", t)); CHECK(!t.hasSpeed); }
  { Telemetry t; CHECK(parseTelemetry("12.1&0&W,299,193,C&0&12&D&D", t)); CHECK(t.hasSpeed); }
  { Telemetry t; CHECK(parseTelemetry("12.1&0&W,300,193,C&0&12&D&D", t)); CHECK(!t.hasSpeed); }

  // R8 photographic report: raw 62 in metric mode previously rendered 100.
  // This fixture models that hypothesis; a real BLE capture is still required.
  { Telemetry t; CHECK(parseTelemetry("12.1&0&W,62,193,C&0&12&D&D", t));
    std::string settings(70, '\xff');
    settings[S_SPEED_UNIT] = 1; DetSettings d = parseSettings1(settings);
    DetSettings session; beginSpeedSession(session, true); applySettingsForSession(session, d); d = session;
    CHECK(d.speedUsesDetectorUnit && d.speedUnitKnown && speedAvailable(t.hasSpeed, d));
    CHECK(wireSpeedKmh(d) && displaySpeed(t.speed, d) == 62);
    CHECK(relaySpeedMph(t.speed, t.hasSpeed, d) == 39);
    CHECK(t.speed == 62); // the raw BLE telemetry is not changed
    settings[S_SPEED_UNIT] = 0; applySettingsForSession(d, parseSettings1(settings));
    CHECK(!wireSpeedKmh(d) && displaySpeed(t.speed, d) == 62 && relaySpeedMph(t.speed, true, d) == 62);
    settings[S_SPEED_UNIT] = 1; beginSpeedSession(d, false); applySettingsForSession(d, parseSettings1(settings));
    CHECK(!d.speedUsesDetectorUnit && displaySpeed(t.speed, d) == 100 && relaySpeedMph(t.speed, true, d) == 62);
    d.speedUsesDetectorUnit = true; d.speedUnitKnown = false;
    CHECK(!speedAvailable(true, d) && relaySpeedMph(t.speed, true, d) == -1);
    d.speedUnitKnown = true;
    CHECK(!speedAvailable(false, d) && relaySpeedMph(t.speed, false, d) == -1);
    CHECK(displaySpeed(0, d) == 0 && relaySpeedMph(0, true, d) == 0);
    CHECK(displaySpeed(100, d) == 100 && relaySpeedMph(100, true, d) == 62);
    CHECK(displaySpeed(299, d) == 299 && relaySpeedMph(299, true, d) == 186);
    CHECK(relaySpeedMph(-1, true, d) == -1 && relaySpeedMph(300, true, d) == -1); }
  // All supported Uniden models enter the same native protocol session;
  // replay both unit settings for each family member, without model-name inference.
  { struct SpeedFixture { int raw, mph; };
    const SpeedFixture cases[] = {{0,0}, {30,19}, {62,39}, {100,62}, {120,75}, {299,186}};
    for (const auto& sample : cases) {
      DetSettings d; std::string s(70, '\xff');
      beginSpeedSession(d, true);
      CHECK(!d.speedUnitKnown && !speedAvailable(true, d));
      s[S_SPEED_UNIT] = 1; applySettingsForSession(d, parseSettings1(s));
      CHECK(d.speedUsesDetectorUnit && d.speedUnitKnown && d.kmh);
      CHECK(displaySpeed(sample.raw, d) == sample.raw && relaySpeedMph(sample.raw, true, d) == sample.mph);
      s[S_SPEED_UNIT] = 0; applySettingsForSession(d, parseSettings1(s));
      CHECK(displaySpeed(sample.raw, d) == sample.raw && relaySpeedMph(sample.raw, true, d) == sample.raw);
      beginSpeedSession(d, true); CHECK(!speedAvailable(true, d));
      s[S_SPEED_UNIT] = '\xff'; applySettingsForSession(d, parseSettings1(s));
      CHECK(!speedAvailable(true, d) && relaySpeedMph(62, true, d) == -1);
    }
    // DS1, Escort and V1 sessions do not inherit the Uniden speed policy,
    // even after switching from a connected Uniden.
    {
      DetSettings d; std::string s(70, '\xff'); s[S_SPEED_UNIT] = 1;
      beginSpeedSession(d, true); applySettingsForSession(d, parseSettings1(s));
      beginSpeedSession(d, false); applySettingsForSession(d, parseSettings1(s));
      CHECK(!d.speedUsesDetectorUnit && displaySpeed(62, d) == 100);
      CHECK(relaySpeedMph(62, true, d) == 62);
    }
  }
  // --- telemetry: speed camera warning (observed form), trailing CRLF/NUL tolerated
  { Telemetry t; std::string s = "13.6&SPEEDCAM,450,45&NW,35,193,C&0&12&D&D\r\n"; s.push_back('\0');
    CHECK(parseTelemetry(s, t)); CHECK(t.camActive && t.camKind == "SPEEDCAM");
    CHECK(t.camDistFt == 450 && t.camLimit == 45); CHECK(t.speed == 35); }

  // --- telemetry: unknown warning shape still flags a warning, but decodes nothing
  { Telemetry t; CHECK(parseTelemetry("13.6&weird&N,1,2,C&0&12&D&D", t));
    CHECK(t.camActive && t.camKind.empty() && t.camDistFt == -1); }

  // --- telemetry: no GPS, short packet, garbage
  { Telemetry t; CHECK(parseTelemetry("12.1&0&0&0&12&D&D", t)); CHECK(!t.hasHeading && !t.hasSpeed && !t.gpsLocked); }
  { Telemetry t; CHECK(!parseTelemetry("12.1&0", t)); }   // too short
  // Test strings from Radar-Auto (Nygman212, GPL-3.0): three slots without a direction field, and a GPS telemetry line.
  { AlertSnapshot a; CHECK(parseAlerts("1,00,Ka,6,85,34.7120&1,00,K,4,50,24.1500&1,00,X,2,25,10.5250&0", a));
    CHECK(a.ok && a.alerts.size() == 3); CHECK(a.alerts[0].band == "KA" && a.alerts[0].strength == 6 && a.alerts[0].dir == 'N');
    CHECK(a.alerts[2].band == "X" && a.alerts[2].hasFreq && a.alerts[2].freqGhz > 10.52f && a.alerts[2].freqGhz < 10.53f); }
  { Telemetry t; CHECK(parseTelemetry("12.7&1&SE,67,124,C&0&4&N&D", t));
    CHECK(t.heading == "SE" && t.speed == 67 && t.altitude == 124 && t.gpsLocked); }
  { Telemetry t; CHECK(parseTelemetry("12.1&0&W", t)); CHECK(t.hasVoltage && !t.hasHeading); }   // shorter packets (other models) accepted
  { Telemetry t; CHECK(!parseTelemetry("", t)); }
  { Telemetry t; CHECK(parseTelemetry("nan&0&XX,9,9,C&0&0&D&D", t)); CHECK(!t.hasVoltage && !t.hasHeading); }

  // --- alerts: documented Ka example
  { AlertSnapshot a; CHECK(parseAlerts("1,00,KA,3,33,33.7850,R,1&0&0&0", a));
    CHECK(a.alerts.size() == 1); const Alert& x = a.alerts[0];
    CHECK(x.band == "KA" && x.strength == 3 && x.hasFreq && fabsf(x.freqGhz - 33.785f) < 0.0005f);
    CHECK(x.dir == 'R' && !x.muted); CHECK(prettyBand(x.band) == "Ka"); }

  // --- alerts: all clear is a positive, readable statement
  { AlertSnapshot a; CHECK(parseAlerts("0&0&0&0", a)); CHECK(a.alerts.empty()); CHECK(primaryAlert(a) == -1); }

  // --- alerts: K POP (space in band), muted
  { AlertSnapshot a; CHECK(parseAlerts("1,00,K POP,5,40,24.1520,F,2&0&0&0", a));
    CHECK(a.alerts[0].band == "K POP" && a.alerts[0].muted); }

  // --- alerts: photo-radar band must NOT invent a frequency from field 5
  { AlertSnapshot a; CHECK(parseAlerts("1,00,MRCD,4,20,3,F,1&0&0&0", a)); CHECK(!a.alerts[0].hasFreq); }

  // --- alerts: laser id is not a frequency
  { AlertSnapshot a; CHECK(parseAlerts("1,00,LASER,8,90,5,F,1&0&0&0", a));
    CHECK(!a.alerts[0].hasFreq && a.alerts[0].laserId == 5); }

  // --- alerts: two slots, strongest wins
  { AlertSnapshot a; CHECK(parseAlerts("1,00,K,3,40,24.1500,F,1&1,00,KA,6,60,34.7000,S,1&0&0", a));
    CHECK(a.alerts.size() == 2); CHECK(primaryAlert(a) == 1); }

  // --- alerts: bad slots make the whole snapshot unreadable (caller keeps old state)
  { AlertSnapshot a; CHECK(!parseAlerts("1,00,%%,3,33,33.7850,R,1&0&0&0", a)); CHECK(!a.ok); }   // not a band code at all
  { AlertSnapshot a; CHECK(!parseAlerts("1,00,,3,33,33.7850,R,1&0&0&0", a)); }
  { AlertSnapshot a; CHECK(!parseAlerts("1,00,K,9,33,24.1500,R,1&0&0&0", a)); }   // strength 9
  // unknown direction: alert still shown, no arrow (a real R8W laser alert sends "0" there)
  { AlertSnapshot a; CHECK(parseAlerts("1,00,K,3,33,24.1500,Q,1&0&0&0", a)); CHECK(a.alerts[0].dir == 'N'); }
  { AlertSnapshot a; CHECK(parseAlerts("1,01,LASER,8,0,1,0,1&0&0&0", a)); CHECK(a.alerts[0].dir == 'N' && a.alerts[0].laserId == 1); }
  // laser with jammers connected (R4W captures): field 8 = receive mode, alert id 02 = jamming
  { AlertSnapshot a; CHECK(parseAlerts("1,01,LASER,8,0,1,0,1&0&0&0", a)); CHECK(!a.alerts[0].hasRcv && a.alerts[0].alertId == 1); }
  { AlertSnapshot a; CHECK(parseAlerts("1,02,LASER,5,0,16,0,1,0&0&0&0", a)); CHECK(a.alerts[0].hasRcv && a.alerts[0].rcv == 0 && a.alerts[0].alertId == 2 && a.alerts[0].laserId == 16); }
  { AlertSnapshot a; CHECK(parseAlerts("1,01,LASER,5,0,1,0,2,-1&0&0&0", a)); CHECK(a.alerts[0].rcv == -1 && a.alerts[0].muteVal == 2); }
  // R9W (parseAlerts(..., true)): eight slots, front group 0-3, rear 4-7; one signal repeated across them -> one alert,
  // strongest copy, lock-out kept
  { AlertSnapshot a; CHECK(parseAlerts("1,00,KA,1,22,34.6740,R,1,&1,00,KA,1,22,34.6740,R,1&0&0&1,00,KA,1,49,34.6750,R,1,&0&0&0", a, true));
    CHECK(a.alerts.size() == 1 && a.alerts[0].strength == 1 && a.alerts[0].dir == 'R' && a.merged == 2); }
  { AlertSnapshot a; CHECK(parseAlerts("1,00,KA,3,91,34.6750,F,3,&1,00,K,2,91,24.1410,F,1&0&0&1,00,KA,4,57,34.6750,F,1,&1,00,KA,2,57,34.6750,F,1&0&0", a, true));
    CHECK(a.alerts.size() == 2 && a.alerts[0].band == "KA" && a.alerts[0].strength == 4 && a.alerts[0].muteVal == 3 && a.alerts[1].band == "K"); }
  { AlertSnapshot a; CHECK(parseAlerts("1,00,KA,1,22,34.6740,F,1&1,00,KA,3,60,34.7000,F,1&0&0", a, true)); CHECK(a.alerts.size() == 2); }
  // the R9W drive frame: one K in the rear group, trailing empty 9th field = not jammer data
  { AlertSnapshot a; CHECK(parseAlerts("0&0&0&0&1,00,K,1,54,24.1410,R,1,&0&0&0", a, true));
    CHECK(a.ok && a.alerts.size() == 1 && a.merged == 0); const Alert& x = a.alerts[0];
    CHECK(x.band == "K" && x.slot == 4 && x.strength == 1 && x.dir == 'R' && x.muteVal == 1 && x.muteRaw == 1 && !x.muted);
    CHECK(fabsf(x.freqGhz - 24.141f) < 0.0005f && !x.hasRcv && x.rcv == 0); }
  // front / rear pair 0.6 MHz apart, mute 1 (front, stronger) and 5 (rear, Mute Memory): one K, front's strength and
  // direction, shown locked out (3), raw 5 kept for the log
  { const char* p = "1,00,K,4,80,24.1250,F,1,&0&0&0&1,00,K,2,40,24.1256,R,5,&0&0&0";
    AlertSnapshot a; CHECK(parseAlerts(p, a, true));
    CHECK(a.alerts.size() == 1 && a.merged == 1); const Alert& x = a.alerts[0];
    CHECK(x.strength == 4 && x.dir == 'F' && x.slot == 0 && x.muteVal == 3 && x.muteRaw == 5 && x.muted && !x.hasRcv);
    // the same packet from an R8-series model (no flag): no merge, 5 stays 5
    AlertSnapshot b; CHECK(parseAlerts(p, b)); CHECK(b.alerts.size() == 2 && b.merged == 0 && b.alerts[1].muteVal == 5); }
  // muted (2) beats not muted (1), locked out beats muted; front / rear just over 1 MHz apart stay two
  { AlertSnapshot a; CHECK(parseAlerts("1,00,KA,5,80,34.7000,F,1&0&0&0&1,00,KA,3,40,34.7004,F,2&0&0&0", a, true));
    CHECK(a.alerts.size() == 1 && a.alerts[0].strength == 5 && a.alerts[0].muteVal == 2); }
  { AlertSnapshot a; CHECK(parseAlerts("1,00,KA,5,80,34.7000,F,2&0&0&0&1,00,KA,3,40,34.7004,F,4&0&0&0", a, true));
    CHECK(a.alerts.size() == 1 && a.alerts[0].muteVal == 4 && a.alerts[0].strength == 5); }
  { AlertSnapshot a; CHECK(parseAlerts("1,00,K,5,80,24.1500,F,1&0&0&0&1,00,K,3,40,24.1512,F,1&0&0&0", a, true)); CHECK(a.alerts.size() == 2); }
  // same group: only the exact same frequency is a copy (0.4 MHz apart in one group: two)
  { AlertSnapshot a; CHECK(parseAlerts("1,00,K,5,80,24.1500,F,1&1,00,K,3,40,24.1504,F,5&0&0&0&0&0&0", a, true)); CHECK(a.alerts.size() == 2); }
  { AlertSnapshot a; CHECK(parseAlerts("1,00,K,3,80,24.1500,F,1&1,00,K,5,40,24.1500,R,5&0&0&0&0&0&0", a, true));
    CHECK(a.alerts.size() == 1 && a.alerts[0].strength == 5 && a.alerts[0].dir == 'R' && a.alerts[0].muteVal == 3); }
  // three door openers in one group at 24.145 / 24.147 / 24.160 stay three, also with their copies in the rear group
  { AlertSnapshot a; CHECK(parseAlerts("1,00,K,3,60,24.1450,F,1&1,00,K,2,50,24.1470,F,1&1,00,K,4,70,24.1600,F,1&0&0&0&0&0", a, true));
    CHECK(a.alerts.size() == 3 && a.merged == 0); }
  { AlertSnapshot a; CHECK(parseAlerts("1,00,K,3,60,24.1450,F,1&1,00,K,2,50,24.1470,F,1&1,00,K,4,70,24.1600,F,1&0&"
                                       "1,00,K,1,30,24.1460,R,1&1,00,K,3,50,24.1468,R,1&1,00,K,2,40,24.1601,R,5&0", a, true));
    CHECK(a.alerts.size() == 3 && a.merged == 3);
    CHECK(fabsf(a.alerts[0].freqGhz - 24.145f) < 0.0001f && fabsf(a.alerts[1].freqGhz - 24.1468f) < 0.0001f && fabsf(a.alerts[2].freqGhz - 24.160f) < 0.0001f);
    CHECK(a.alerts[1].strength == 3 && a.alerts[1].dir == 'R' && a.alerts[2].muteVal == 3 && a.alerts[2].strength == 4); }
  // laser: same gun id merges (any group), another id stays separate; jamming kept from any copy
  { AlertSnapshot a; CHECK(parseAlerts("1,01,LASER,6,0,16,F,1&0&0&0&1,02,LASER,8,0,16,R,1,0&1,01,LASER,5,0,3,R,1&0&0", a, true));
    CHECK(a.alerts.size() == 2 && a.alerts[0].laserId == 16 && a.alerts[0].strength == 8 && a.alerts[0].alertId == 2 && a.alerts[0].hasRcv);
    CHECK(a.alerts[1].laserId == 3); }
  { AlertSnapshot a; CHECK(parseAlerts("1,02,LASER,8,0,16,F,1,0&0&0&0&1,01,LASER,5,0,16,R,1&0&0&0", a, true));
    CHECK(a.alerts.size() == 1 && a.alerts[0].alertId == 2 && a.alerts[0].hasRcv && a.alerts[0].dir == 'F'); }
  // R8 series: no merge at all (two K door openers 1 MHz apart stay two, as before the R9W code merged them)
  { AlertSnapshot a; CHECK(parseAlerts("1,00,K,4,40,24.1500,F,1&1,00,K,3,30,24.1510,F,1&0&0", a)); CHECK(a.alerts.size() == 2); }
  CHECK(nameIsR9W("R9W") && nameIsR9W("r9w@x") && !nameIsR9W("R9") && !nameIsR9W("R8W") && !nameIsR9W(""));
  { AlertSnapshot a; CHECK(parseAlerts("1,00,KA,5,122,34.6760,0,1&0&0&0", a)); CHECK(a.alerts[0].dir == 'N' && !a.alerts[0].hasRcv); }
  { AlertSnapshot a; CHECK(!parseAlerts("1,00,K,3&0&0&0", a)); }                     // too few fields
  { AlertSnapshot a; CHECK(!parseAlerts("", a)); }

  // --- alerts: optional 9th field accepted
  { AlertSnapshot a; CHECK(parseAlerts("1,00,X,2,10,10.5250,F,1,7&0&0&0", a)); CHECK(a.alerts.size() == 1); }
  // models without direction/mute fields (e.g. R4): alert accepted, direction N (no arrow)
  { AlertSnapshot a; CHECK(parseAlerts("1,00,K,4,40,24.1500&0&0&0", a)); CHECK(a.alerts[0].dir == 'N' && a.alerts[0].hasFreq); }
  { AlertSnapshot a; CHECK(parseAlerts("1,00,K,4,40,24.1500,,1&0&0&0", a)); CHECK(a.alerts[0].dir == 'N'); }
  CHECK(hasActiveSlot("1,00,ZZ,3&0&0&0")); CHECK(!hasActiveSlot("0&0&0&0")); CHECK(!hasActiveSlot(""));

  // --- settings: short reads keep defaults, out-of-range bytes are ignored
  { DetSettings d = parseSettings1(std::string(40, '\x01')); CHECK(!d.valid); }
  { std::string v(240, '\xff'); v[S_BG_COLOR] = 2; v[S_CITY_MODE] = 9; DetSettings d = parseSettings1(v);
    CHECK(d.valid && d.bgColor == 2 && d.cityMode == 2); }
  { std::string v(70, '\x00'); DetSettings d = parseSettings1(v); CHECK(d.valid && d.rearArrow[0] == 0xff); }  // offsets past the end
  // --- lock-out code: format, MRCD offset, junk and over-long input rejected
  CHECK(lockoutCode("K", "24.1500") == "24150");
  CHECK(lockoutCode("MRCD", "24.1500") == "29150");
  CHECK(lockoutCode("K", "24,1500").empty());
  CHECK(lockoutCode("MRCD", "99999999999999999999.9").empty());

  // --- Radenso DS1 (laser and idle samples match our captures; the rest are expected forms, not yet seen live)
  CHECK(ds1::nameIsDs1("DS1") && ds1::nameIsDs1("ds1@xx") && !ds1::nameIsDs1("R8W@xx") && !ds1::nameIsDs1("DS"));
  { AlertSnapshot a; CHECK(ds1::parseAlerts("1,00,KA,3,33,33.7850,R,1&0&0&0", a));
    CHECK(a.alerts.size() == 1); const Alert& x = a.alerts[0];
    CHECK(x.band == "KA" && x.strength == 3 && x.hasFreq && fabsf(x.freqGhz - 33.785f) < 0.0005f && x.dir == 'R' && !x.muted); }
  { AlertSnapshot a; CHECK(ds1::parseAlerts("0", a)); CHECK(a.alerts.empty()); }
  { AlertSnapshot a; CHECK(ds1::parseAlerts("0&0&0&0", a)); CHECK(a.alerts.empty()); }
  { AlertSnapshot a; CHECK(ds1::parseAlerts("1,02,Laser,8,90,5,F,1&0", a));          // mixed-case "Laser", decimal id
    CHECK(a.alerts[0].band == "LASER" && a.alerts[0].laserId == 5 && !a.alerts[0].hasFreq && a.alerts[0].alertId == 2); }
  { AlertSnapshot a; CHECK(ds1::parseAlerts("1,10,POP,5,40,24.1520,F,1", a));        // POP -> K POP, id 10 decimal = 0x0a
    CHECK(a.alerts[0].band == "K POP" && a.alerts[0].alertId == 10); }
  { AlertSnapshot a; CHECK(ds1::parseAlerts("1,00,POP,5,40,34.7000,F,1", a)); CHECK(a.alerts[0].band == "KA POP"); }
  { AlertSnapshot a; CHECK(ds1::parseAlerts("1,00,GT3,4,20,0,F,1&1,00,GT4,4,20,0,F,1", a));
    CHECK(a.alerts.size() == 2 && a.alerts[0].band == "RT3" && a.alerts[1].band == "RT4"); }
  { AlertSnapshot a; CHECK(ds1::parseAlerts("1,00,K,0,40,24.1500,F,1", a)); CHECK(a.alerts[0].strength == 1); }   // rssi 0 -> 1
  { AlertSnapshot a; CHECK(ds1::parseAlerts("1,00,K,9,40,24.1500,F,1", a)); CHECK(a.alerts[0].strength == 8); }
  { AlertSnapshot a; CHECK(ds1::parseAlerts("1,00,K,3,40,24.1500,F,0", a)); CHECK(a.alerts[0].muted); }          // not "1" = muted
  { AlertSnapshot a; CHECK(ds1::parseAlerts("1,00,K,3,40,24.1500,F,2", a)); CHECK(a.alerts[0].muted); }
  // DS1 mute field (Nexus library): 1 = audible, any other value = muted, so 3..6 are not Uniden lock-out / Quiet Ride
  for (const char* m : {"3", "4", "5", "6", "9", "X"}) {
    AlertSnapshot a; CHECK(ds1::parseAlerts(std::string("1,00,K,3,40,24.1500,F,") + m, a));
    CHECK(a.alerts.size() == 1 && a.alerts[0].muted && a.alerts[0].muteVal == 2); }
  { AlertSnapshot a; CHECK(ds1::parseAlerts("1,00,K,3,40,24.1500,F,1", a)); CHECK(!a.alerts[0].muted && a.alerts[0].muteVal == 1); }
  CHECK(ds1::normalizeSlot("1,07,KA,3,33,34.7000,F,4") == "1,07,KA,3,33,34.7000,F,2");
  // DS1 Setting1 (Nexus layout): the bytes behind self-muting, as in our snoop (low speed mute 40, MRCD 40, Ka 0, auto
  // mute on / start 3 / volume 40 stored as 1,2,4, K notch mute all, mph)
  { std::string v(81, '\0'); v[3] = 40; v[72] = 40; v[79] = 0; v[61] = 1; v[62] = 2; v[63] = 4; v[67] = 3; v[59] = 0;
    CHECK(ds1::settingsLine(v) == "lsm=40 mrcd_lsm=40 ka_lsm=0 automute=1,2,4 knotch=3 units=0");
    CHECK(ds1::settingsLine(v.substr(0, 66)) == "lsm=40 mrcd_lsm=- ka_lsm=- automute=1,2,4 knotch=- units=0");
    CHECK(ds1::settingsLine("") == "lsm=- mrcd_lsm=- ka_lsm=- automute=-,-,- knotch=- units=-"); }
  CHECK(std::string(ds1::LSM_OFF[0]) == "BTreqSETC:3=0" && std::string(ds1::LSM_OFF[1]) == "BTreqSETC:72=0" && std::string(ds1::LSM_OFF[2]) == "BTreqSETC:79=0");
  CHECK(std::string(ds1::AUTOMUTE_OFF[0]) == "BTreqSETC:61=0");
  { AlertSnapshot a; CHECK(ds1::parseAlerts("1,00,MRCD,4,20,3,F,1\r\n", a)); CHECK(a.alerts[0].band == "MRCD" && !a.alerts[0].hasFreq); }
  { AlertSnapshot a; CHECK(ds1::parseAlerts("1,00,WAT,3,40,24.1500,F,1", a)); CHECK(a.alerts[0].band == "WAT" && !a.alerts[0].hasFreq); }   // unknown: raw code
  { AlertSnapshot a; CHECK(!ds1::parseAlerts("1,00,?!,3,40,24.1500,F,1", a)); CHECK(hasActiveSlot("1,00,?!,3,40,24.1500,F,1")); }
  { AlertSnapshot a; CHECK(!ds1::parseAlerts("1,00", a)); }
  { Telemetry t; CHECK(ds1::parseTelemetry("134&0,0,0&N,27,364,C&0&5", t));          // 10 tokens (integer-voltage variant), no POI
    CHECK(t.hasVoltage && fabsf(t.voltage - 13.4f) < 0.001f && !t.camActive && t.hasHeading && t.heading == "N");
    CHECK(t.hasSpeed && t.speed == 27 && t.hasAltitude && t.altitude == 364 && t.gpsLocked); }
  { Telemetry t; CHECK(ds1::parseTelemetry("134&SPEEDCAM,450,45&NW,35,364,C&OVERSPEED&5", t));
    CHECK(t.camActive && t.camKind == "SPEEDCAM" && t.camDistFt == 450 && t.camLimit == 45 && t.heading == "NW" && t.speed == 35); }
  { Telemetry t; CHECK(ds1::parseTelemetry("134&0&E,12,100,C&0&5", t)); CHECK(!t.camActive && t.heading == "E" && t.speed == 12); }   // shortened
  { Telemetry t; CHECK(ds1::parseTelemetry("134&0&0,0,0,D&0&5", t)); CHECK(!t.gpsLocked && !t.hasSpeed && !t.hasHeading && t.hasVoltage); }
  // tokens 8 and 9 (Nexus DS1 library): warning OVERSPEED / LOWBATT and scan count; same slots in the shortened form
  { Telemetry t; CHECK(ds1::parseTelemetry("134&SPEEDCAM,450,45&NW,35,364,C&OVERSPEED&5", t)); CHECK(t.warn == 1 && t.scanCount == 5); }
  { Telemetry t; CHECK(ds1::parseTelemetry("118&0,0,0&N,27,364,C&LOWBATT&123", t)); CHECK(t.warn == 2 && t.scanCount == 123 && t.speed == 27); }
  { Telemetry t; CHECK(ds1::parseTelemetry("134&0,0,0&N,27,364,C&0&19", t)); CHECK(t.warn == 0 && t.scanCount == 19); }
  { Telemetry t; CHECK(ds1::parseTelemetry("134&0&E,12,100,C&OVERSPEED&7", t)); CHECK(t.warn == 1 && t.scanCount == 7 && t.speed == 12); }   // shortened
  { Telemetry t; CHECK(ds1::parseTelemetry("13.4&0&W,27,364,C&0&19&C&D", t)); CHECK(t.warn == 0 && t.scanCount == -1); }   // Uniden form: not these tokens
  { Telemetry t; CHECK(ds1::parseTelemetry("13.4&0&W,27,364,C&0&19&C&D", t)); CHECK(t.hasVoltage && t.speed == 27 && t.heading == "W"); }   // Uniden form
  { Telemetry t; CHECK(!ds1::parseTelemetry("", t)); }
  { Telemetry t; CHECK(!ds1::parseTelemetry("abc", t)); }
  // --- manual mute survives Quiet Ride (R8W drive: MRCD 24.0820 muted by hand, value 2, then 1 with no tap)
  { MuteHold h; const std::string b = "MRCD"; const float f = 24.082f;
    CHECK(!h.observe(b, true, f, 1, 1000));           // unmuted, nothing remembered: leave it
    CHECK(!h.observe(b, true, f, 6, 1500));           // Quiet Ride: not a manual mute
    CHECK(!h.held(b, true, f, 1600));
    CHECK(!h.observe(b, true, f, 2, 156500));         // manual mute seen
    CHECK(h.observe(b, true, f, 1, 159100));          // detector unmuted it: mute again
    CHECK(!h.observe(b, true, f, 1, 159600));         // spaced retries
    CHECK(h.observe(b, true, 24.0835f, 1, 160700));   // same signal within 3 MHz
    CHECK(!h.observe("K", true, 24.082f, 1, 160800)); // another band: not held
    CHECK(h.held(b, true, f, 165000) && !h.held(b, true, f, 160700 + 10001));   // 10 s latch after last seen
    // a tap while Quiet Ride holds it (value 6, detector refuses MUTE) still counts once Quiet Ride lets go
    MuteHold q; q.userMute(b, true, f, 2000); CHECK(!q.observe(b, true, f, 6, 2500)); CHECK(q.observe(b, true, f, 1, 4000));
    // UNMUTE on the display clears it
    q.userUnmute(b, true, f, 4100); CHECK(!q.observe(b, true, f, 1, 6000));
    // gives up after 3 tries for one unmute
    MuteHold g; g.userMute("K", true, 24.15f, 0); int n = 0;
    for (uint32_t t2 = 100; t2 < 9000; t2 += 1600) n += g.observe("K", true, 24.15f, 1, t2);
    CHECK(n == 3);
    // laser has no frequency
    MuteHold l; CHECK(!l.observe("LASER", false, 0, 2, 100)); CHECK(l.observe("LASER", false, 0, 1, 300)); }
  { // UNMUTE then a stale "muted" frame must not re-arm the hold and re-mute
    MuteHold u; CHECK(!u.observe("LASER", false, 0, 2, 100)); u.userUnmute("LASER", false, 0, 200);
    CHECK(!u.observe("LASER", false, 0, 2, 300)); CHECK(!u.observe("LASER", false, 0, 1, 900));
    CHECK(!u.observe("KA", true, 34.675f, 2, 1000)); CHECK(u.observe("KA", true, 34.675f, 1, 1200)); }

  // --- Wi-Fi update manifest (cyd/dist/latest.json is the format displays in the field already read)
  { const std::string md5 = "fc1809e7079018486cc90f0ecc626e83", sha = std::string(64, 'a');
    const std::string j = "{\n \"build_real\": \"Dec 11 2026 07:52:31\",\n \"file_real\": \"cyd-update.bin\",\n \"size_real\": 1830896,\n \"md5_real\": \"" + md5 +
        "\",\n \"build_demo\": \"Dec 11 2026 07:53:06\",\n \"file_demo\": \"cyd_demo-update.bin\",\n \"size_demo\": 1551232,\n \"md5_demo\": \"5def39f02a8362c0f4d866c71e51d4fc\"}";
    manifest::Entry e; std::string err;
    CHECK(manifest::jget(j, "size_real") == "1830896" && manifest::jget(j, "nope").empty());
    CHECK(manifest::parse(j, false, 0x1F0000, e, err) && e.file == "cyd-update.bin" && e.size == 1830896 && e.md5 == md5 && e.sha256.empty());
    CHECK(manifest::parse(j, true, 0x1F0000, e, err) && e.file == "cyd_demo-update.bin" && e.build == "Dec 11 2026 07:53:06");
    CHECK(!manifest::parse(j, false, 1000000, e, err) && !err.empty());                                  // larger than the app slot
    std::string k = j; k.replace(k.find("1830896"), 7, "99999");  CHECK(!manifest::parse(k, false, 0x1F0000, e, err));      // implausibly small
    k = j; k.replace(k.find(md5), 32, "zz" + md5.substr(2));      CHECK(!manifest::parse(k, false, 0x1F0000, e, err));      // md5 not hex
    k = j; k.replace(k.find("cyd-update.bin"), 14, "../x/y.bin");  CHECK(!manifest::parse(k, false, 0x1F0000, e, err));      // not a file next to the manifest
    k = j.substr(0, j.size() - 1) + ", \"sha256_real\": \"" + sha + "\"}";
    CHECK(manifest::parse(k, false, 0x1F0000, e, err) && e.sha256 == sha);                              // optional sha256, ignored by older displays
    k = j.substr(0, j.size() - 1) + ", \"sha256_real\": \"abc\"}";  CHECK(!manifest::parse(k, false, 0x1F0000, e, err));
    CHECK(!manifest::parse("", false, 0x1F0000, e, err) && !manifest::parse("{}", true, 0x1F0000, e, err));
    CHECK(manifest::parse(j, false, 1830896, e, err) && !manifest::parse(j, false, 1830895, e, err)); }   // image must fit the slot

  // --- detector clock zone (Settings1 bytes 91/92; the R8W baseline capture has GMT index 4 = -8 and DST on)
  { std::string v(240, '\xff'); v[S_GMT] = 4; v[S_DST] = 1; DetSettings d = parseSettings1(v); CHECK(d.gmt == 4 && d.dst == 1); }
  { std::string v(240, '\xff'); v[S_GMT] = 30; DetSettings d = parseSettings1(v); CHECK(d.gmt == -1 && d.dst == -1); }
  { std::string v(80, '\x00'); DetSettings d = parseSettings1(v); CHECK(d.gmt == -1); }                    // short read
  // Escort needing the app's account login: two silent links in a row with the account layout, then NOT SUPPORTED and a
  // try every 5 min; the short layout (MaxCam, Max 4, RAD 490i) or any answer never gets there
  { lk::NeedApp a; CHECK(!a.linkEnded(true, false) && !a.on && a.linkEnded(true, false) && a.on && !a.linkEnded(true, false) && a.on);
    CHECK(!a.linkEnded(true, true) && !a.on && a.n == 0);
    lk::NeedApp b; b.linkEnded(false, false); b.linkEnded(false, false); b.linkEnded(false, false); CHECK(!b.on);
    lk::NeedApp c; c.linkEnded(true, false); c.linkEnded(false, false); c.linkEnded(true, false); CHECK(!c.on);
    CHECK(lk::NeedApp::RETRY_MS == 300000); }
  // Boot line: a restart the display chose says why, one with no reason says so, other resets as before
  { char b[64]; lk::bootReason(b, sizeof b, "software", "host busy", true); CHECK(!strcmp(b, "software (host busy)"));
    lk::bootReason(b, sizeof b, "software", "", true); CHECK(!strcmp(b, "software (no reason recorded)"));
    lk::bootReason(b, sizeof b, "power-on", "host busy", false); CHECK(!strcmp(b, "power-on")); }

  // --- short link status words (status line and idle screen, both themes)
  { char o[40], big[24], sub[48], m[16];
    lt::model(m, sizeof m, "R8W@xx"); CHECK(!strcmp(m, "R8W")); lt::model(m, sizeof m, "V1"); CHECK(!strcmp(m, "V1")); lt::model(m, sizeof m, ""); CHECK(!m[0]);
    lt::firstWord(m, sizeof m, "MaxCam 360c"); CHECK(!strcmp(m, "MaxCam"));
    lt::bar(o, sizeof o, true, lt::SEARCH, "V1"); CHECK(!strcmp(o, "Searching for V1"));
    lt::bar(o, sizeof o, true, lt::SEARCH, ""); CHECK(!strcmp(o, "Searching"));
    lt::bar(o, sizeof o, true, lt::CONNECT, "R8W"); CHECK(!strcmp(o, "Connecting to R8W"));
    lt::bar(o, sizeof o, true, lt::REFUSED, "R8W"); CHECK(!strcmp(o, "Pairing refused"));
    lt::bar(o, sizeof o, false, lt::CONNECT, "R8W"); CHECK(!strcmp(o, "Link off"));
    lt::idle(big, sizeof big, sub, sizeof sub, true, false, false, lt::SEARCH, "V1", -1); CHECK(!strcmp(big, "SEARCHING") && !strcmp(sub, "Looking for V1"));
    lt::idle(big, sizeof big, sub, sizeof sub, true, false, false, lt::SEARCH, "", -1); CHECK(!strcmp(sub, "Is it on?"));
    lt::idle(big, sizeof big, sub, sizeof sub, true, false, false, lt::CONNECT, "R8W", -1); CHECK(!strcmp(big, "CONNECTING") && !strcmp(sub, "Linking to R8W"));
    lt::idle(big, sizeof big, sub, sizeof sub, true, false, false, lt::REFUSED, "R8W", -1); CHECK(!strcmp(big, "REFUSED") && !strcmp(sub, "Pairing refused"));
    lt::idle(big, sizeof big, sub, sizeof sub, false, false, false, lt::SEARCH, "R8W", -1); CHECK(!strcmp(big, "LINK OFF") && !strcmp(sub, "Off in the menu"));
    lt::idle(big, sizeof big, sub, sizeof sub, true, true, true, lt::SEARCH, "R8W", -1); CHECK(!strcmp(big, "NO DATA") && !strcmp(sub, "Waiting for data"));
    lt::idle(big, sizeof big, sub, sizeof sub, true, true, true, lt::SEARCH, "R8W", 12); CHECK(!strcmp(sub, "No data for 12 s"));
    lt::idle(big, sizeof big, sub, sizeof sub, true, true, true, lt::SEARCH, "R8W", 720); CHECK(!strcmp(sub, "No data for 12 min"));
    lt::idle(big, sizeof big, sub, sizeof sub, true, true, false, lt::SEARCH, "R8W", 0); CHECK(!big[0] && !sub[0]);          // data flowing: nothing
    lt::bar(o, sizeof o, true, lt::FULL, "R8W"); CHECK(!strcmp(o, "Memory full"));
    lt::idle(big, sizeof big, sub, sizeof sub, true, false, false, lt::FULL, "R8W", -1); CHECK(!strcmp(big, "MEMORY FULL") && !strcmp(sub, "Forget a detector"));
    // the address type to connect with: a public Escort stays public (0), the older Uniden / DS1 saves without a type are random
    CHECK(lt::savedAddrType("e0:00:00:00:00:71", 0) == 1 && lt::savedAddrType("e0:00:01:aa:bb:cc", 0) == 1);
    CHECK(lt::savedAddrType("c8:a0:30:12:34:56", 0) == 0 && lt::savedAddrType("c8:a0:30:12:34:56", 1) == 1 && lt::savedAddrType("e0:00:00:00:00:71", 2) == 2);
    // every text is short: at most 3 words plus a model of up to 15 characters, no semicolons, no em dash
    // a saved detector not connected for 20 s: NOT FOUND, not CONNECTING forever
    lt::idle(big, sizeof big, sub, sizeof sub, true, false, false, lt::NOTFOUND, "R8W", -1); CHECK(!strcmp(big, "NOT FOUND") && !strcmp(sub, "Is it on? Linked to a phone?"));
    lt::bar(o, sizeof o, true, lt::NOTFOUND, "R8W"); CHECK(!strcmp(o, "R8W not found"));
    lt::bar(o, sizeof o, true, lt::NOTFOUND, ""); CHECK(!strcmp(o, "Not found"));
    // no advert from it for 45 s while others are seen: NOT ADVERTISING, asking for a power cycle
    lt::idle(big, sizeof big, sub, sizeof sub, true, false, false, lt::NOTADV, "RAD 700i", -1); CHECK(!strcmp(big, "NOT ADVERTISING") && !strcmp(sub, "Turn the detector off and on"));
    lt::bar(o, sizeof o, true, lt::NOTADV, "RAD 700i"); CHECK(!strcmp(o, "RAD 700i not advertising"));
    lt::bar(o, sizeof o, true, lt::NOTADV, ""); CHECK(!strcmp(o, "Not advertising"));
    // linked and paired, nothing ever received: waiting at first, NOT ANSWERING after 10 s; a link that went quiet keeps "No data for N s"
    lt::idle(big, sizeof big, sub, sizeof sub, true, true, true, lt::SEARCH, "Redline", -1, 3); CHECK(!strcmp(big, "NO DATA") && !strcmp(sub, "Waiting for data"));
    lt::idle(big, sizeof big, sub, sizeof sub, true, true, true, lt::SEARCH, "Redline", -1, 10); CHECK(!strcmp(big, "NOT ANSWERING") && !strcmp(sub, "Power cycle it"));
    lt::idle(big, sizeof big, sub, sizeof sub, true, true, true, lt::SEARCH, "Redline", 15, 60); CHECK(!strcmp(big, "NO DATA") && !strcmp(sub, "No data for 15 s"));
    // an Escort that needs Drive Smarter's account login (Redline 360c, Max 360c MKII): said plainly, no retry loop on screen
    lt::idle(big, sizeof big, sub, sizeof sub, true, false, false, lt::NEEDAPP, "Redline 360c", -1); CHECK(!strcmp(big, "NOT SUPPORTED") && !strcmp(sub, "Needs Escort app login"));
    lt::bar(o, sizeof o, true, lt::NEEDAPP, "Redline 360c"); CHECK(!strcmp(o, "Needs Escort app login"));
    const int ph[] = {lt::SEARCH, lt::CONNECT, lt::REFUSED, lt::FULL, lt::NOTFOUND, lt::NOTADV, lt::NEEDAPP};
    for (int i = 0; i < 7; i++) for (int on = 0; on < 2; on++) {
      lt::bar(o, sizeof o, on, ph[i], "Redline 360c"); CHECK(strlen(o) <= 28 && !strchr(o, ';') && !strstr(o, "\xe2\x80\x94"));
      lt::idle(big, sizeof big, sub, sizeof sub, on, false, false, ph[i], "Redline 360c", -1);
      CHECK(strlen(sub) <= 28 && strlen(big) <= (ph[i] == lt::NOTADV || ph[i] == lt::NEEDAPP ? 15u : 11u) && !strchr(sub, ';') && !strstr(sub, "\xe2\x80\x94")); } }

  // --- photo enforcement (synthetic frames in each detector's documented form)
  // Uniden: MRCD / MRCT / Gatso (GATSO, RT3 / RT4, GT3 / GT4), POP alone
  { AlertSnapshot a; CHECK(parseAlerts("1,00,MRCT,5,40,24.1600,F,1&1,00,GATSO,3,20,24.1250,R,2&1,00,RT4,2,10,24.1250,F,1&0", a));
    CHECK(a.ok && a.alerts.size() == 3 && a.alerts[0].band == "MRCT" && a.alerts[1].band == "GATSO" && a.alerts[1].muted && a.alerts[2].band == "RT4");
    CHECK(bandGroup("MRCT") == BG_MRCD && bandGroup("GATSO") == BG_GATSO && bandGroup("RT4") == BG_GATSO);
    CHECK(bandLabel("RT4") == "GATSO RT4" && bandLabel("RT3") == "GATSO RT3" && bandLabel("GATSO") == "GATSO" && bandLabel("MRCD") == "MRCD" && bandLabel("KA") == "Ka"); }
  // laser pulse rate (Cobra RAD 700i): the big label is LASER with "125 PPS" on the line below, a row keeps "LASER 125";
  // none without a rate; RT4 rows keep the short name
  { Alert l; l.band = "LASER"; CHECK(alertLabel(l) == "LASER" && laserRateText(l).empty()); l.laserRate = 125;
    CHECK(alertLabel(l) == "LASER" && alertLabel(l, true) == "LASER 125" && laserRateText(l) == "125 PPS");
    Alert k; k.band = "KA"; k.laserRate = 5; CHECK(alertLabel(k) == "Ka" && laserRateText(k).empty());
    Alert g; g.band = "RT4"; CHECK(alertLabel(g) == "GATSO RT4" && alertLabel(g, true) == "RT4"); }
  { AlertSnapshot a; CHECK(parseAlerts("1,00,GT3,4,20,0,F,1&0", a)); CHECK(a.alerts[0].band == "RT3"); }
  // laser log: once per episode, the first nonzero rate; a new episode after a snapshot without laser logs again
  { LaserLog ll; AlertSnapshot l0, l1, l2, k, none; Alert a; a.band = "LASER"; l0.alerts.push_back(a);
    a.laserRate = 100; l1.alerts.push_back(a); a.laserRate = 125; l2.alerts.push_back(a); Alert ka; ka.band = "KA"; k.alerts.push_back(ka);
    CHECK(ll.feed(l0) == 0 && ll.feed(l1) == 100 && ll.feed(l1) == 0 && ll.feed(l2) == 0 && ll.feed(k) == 0 && ll.feed(l2) == 125 && ll.feed(none) == 0 && ll.feed(l1) == 100); }
  { AlertSnapshot a; CHECK(parseAlerts("1,00,POP,5,40,24.1520,F,1&1,00,pop,5,40,34.7000,F,1&0", a));
    CHECK(a.alerts.size() == 2 && a.alerts[0].band == "K POP" && a.alerts[1].band == "KA POP"); }
  // a band code nobody documented: shown as sent, X colours, never locked out, no frequency guessed
  { AlertSnapshot a; CHECK(parseAlerts("1,00,REDFLEX,4,20,24.1250,F,1&0&0&0", a)); CHECK(a.ok && a.alerts[0].band == "REDFLEX" && !a.alerts[0].hasFreq);
    DetSettings d; d.gps = true; d.lockKa = true; CHECK(!canLockOut(d, "REDFLEX") && canLockOut(d, "X") && canLockOut(d, "K") && !canLockOut(d, "KU"));
    CHECK(!canLockOut(d, "GATSO") && !canLockOut(d, "RT4") && !canLockOut(d, "MRCT") && canLockOut(d, "MRCD") && !canLockOut(d, "LASER")); }
  // photo radar wins a tie with an ordinary band; laser wins over both; a stronger K still wins
  { AlertSnapshot a; CHECK(parseAlerts("1,00,K,4,40,24.1500,F,1&1,00,MRCD,4,20,24.1600,F,1&0&0", a)); CHECK(primaryAlert(a) == 1); }
  { AlertSnapshot a; CHECK(parseAlerts("1,00,MRCD,8,20,24.1600,F,1&1,00,LASER,8,90,5,F,1&0&0", a)); CHECK(primaryAlert(a) == 1); }
  { AlertSnapshot a; CHECK(parseAlerts("1,00,K,6,40,24.1500,F,1&1,00,MRCD,4,20,24.1600,F,1&0&0", a)); CHECK(primaryAlert(a) == 0); }
  CHECK(isPhotoBand("MRCD") && isPhotoBand("RT4") && isPhotoBand("GATSO") && isPhotoBand("DS3D HD") && isPhotoBand("PHOTO 9") && !isPhotoBand("K") && !isPhotoBand("VG2"));
  CHECK(bandGroup("PHOTO 9") == BG_MRCD && bandGroup("ROBOT") == BG_GATSO && bandGroup("STRELKA") == BG_GATSO);
  // Uniden telemetry camera field: speed camera, red light camera, other kinds shown as sent, partial fields
  { Telemetry t; CHECK(parseTelemetry("13.6&REDLIGHT,500,0&NW,35,193,C&0&12&D&D", t));
    CHECK(t.camActive && t.camKind == "REDLIGHT" && t.camDistFt == 500 && t.camLimit == -1 && camLabel(t.camKind) == "RED LIGHT"); }
  { Telemetry t; CHECK(parseTelemetry("13.6&SPEEDCAM,500,45&NW,35,193,C&0&12&D&D", t)); CHECK(camLabel(t.camKind) == "SPEED CAM" && t.camDistFt == 500); }
  { Telemetry t; CHECK(parseTelemetry("13.6&RLCAM2,120&NW,35,193,C&0&12&D&D", t)); CHECK(t.camKind == "RLCAM2" && t.camDistFt == 120 && camLabel(t.camKind) == "RLCAM2"); }
  { Telemetry t; CHECK(parseTelemetry("13.6&AVGSPEED&NW,35,193,C&0&12&D&D", t)); CHECK(t.camKind == "AVGSPEED" && t.camDistFt == -1 && camLabel(t.camKind) == "AVGSPEED"); }
  { Telemetry t; CHECK(parseTelemetry("13.6&SPEEDCAM,x,y&NW,35,193,C&0&12&D&D", t)); CHECK(t.camKind == "SPEEDCAM" && t.camDistFt == -1 && t.camLimit == -1); }
  CHECK(camLabel("") == "CAMERA");
  // Radenso DS1: MRCD / MRCT / Gatso, muted photo alert, red light camera in its telemetry
  { AlertSnapshot a; CHECK(ds1::parseAlerts("1,00,MRCT,6,30,24.1600,F,0&1,00,Gatso,3,10,24.1250,R,1", a));
    CHECK(a.alerts.size() == 2 && a.alerts[0].band == "MRCT" && a.alerts[0].muted && a.alerts[1].band == "GATSO" && !a.alerts[1].muted && bandLabel(a.alerts[1].band) == "GATSO"); }
  { Telemetry t; CHECK(ds1::parseTelemetry("134&REDLIGHT,300,0&NW,35,364,C&0&5", t)); CHECK(t.camActive && camLabel(t.camKind) == "RED LIGHT" && t.camDistFt == 300); }

  // --- link policy (link_policy.h): reconnect cadence, pairing back-off, supervision timeout, timings, counters
  CHECK(lk::retryWaitMs(0) == 100 && lk::retryWaitMs(59999) == 100 && lk::retryWaitMs(60000) == 1000 && lk::retryWaitMs(3600000) == 1000);
  CHECK(lk::pairBackoffMs(0, false) == 10000 && lk::pairBackoffMs(10000, false) == 20000 && lk::pairBackoffMs(40000, false) == 60000 && lk::pairBackoffMs(60000, false) == 60000);
  CHECK(lk::pairBackoffMs(0, true) == 2000 && lk::pairBackoffMs(2000, true) == 4000 && lk::pairBackoffMs(4000, true) == 8000 && lk::pairBackoffMs(8000, true) == 8000);
  CHECK(lk::pairBackoffMs(2500, true) == 5000 && lk::pairBackoffMs(10000, true) == 8000);   // a Uniden-length wait left over: cut to the Escort cap
  // a refused pairing on screen: Uniden at once, Escort family only from the second failure in a row (MaxCam err 7)
  CHECK(lk::showRefused(false, 1) && !lk::showRefused(true, 1) && lk::showRefused(true, 2) && lk::showRefused(true, 5) && !lk::showRefused(true, 0));
  // after pairing: nothing written until the link is encrypted (secureConnection() can wake on the MTU event first)
  CHECK(lk::secNext(true, true, true, 0) == lk::SEC_GO && lk::secNext(true, true, true, 1) == lk::SEC_GO);
  CHECK(lk::secNext(true, true, false, 0) == lk::SEC_AGAIN && lk::secNext(true, true, false, 1) == lk::SEC_FAIL);
  CHECK(lk::secNext(false, true, true, 0) == lk::SEC_FAIL && lk::secNext(true, false, true, 0) == lk::SEC_FAIL);
  { char s[80]; lk::secDesc(s, sizeof s, true, false, true, 16); CHECK(!strcmp(s, "encrypted, Just Works (no MITM), bonded, key 16"));
    lk::secDesc(s, sizeof s, false, false, false, 0); CHECK(!strcmp(s, "NOT encrypted, Just Works (no MITM), not bonded, key 0")); }
  // asked for 2 to 4 s: kept as asked
  CHECK(lk::supervisionFor(24, 0, 256) == 256 && lk::supervisionFor(40, 0, 400) == 400 && lk::supervisionFor(6, 0, 200) == 200);
  // under 2 s: raised to about 3 s (DS1 bench 2026-12-13: asks 10-20 ms lat 0 sup 1250 ms, dropped twice about 6 s later)
  CHECK(lk::supervisionFor(16, 0, 125) == 300 && lk::supervisionFor(6, 0, 100) == 300 && lk::supervisionFor(8, 0, 10) == 300);
  // longer: about 3 s
  CHECK(lk::supervisionFor(24, 0, 600) == 300 && lk::supervisionFor(80, 0, 3200) == 300);
  // a long interval with latency needs more: 1.5 x the spec minimum (100 ms x 5 x 2 = 1 s min -> 1.5 s, under 3 s: 3 s)
  CHECK(lk::supMinMs(80, 4) == 1000 && lk::supervisionFor(80, 4, 3200) == 300);
  // 400 ms interval, latency 4: min 4 s -> 6 s, and never more than asked
  CHECK(lk::supMinMs(320, 4) == 4000 && lk::supervisionFor(320, 4, 3200) == 600 && lk::supervisionFor(320, 4, 500) == 500);
  CHECK(lk::supervisionFor(80, 4, 150) == 300);   // short and with latency: raised past the spec minimum (1 s)
  // whatever is chosen stays valid (timeout > (1 + latency) x interval x 2) whenever the request was
  { bool allOk = true;
    for (uint16_t it = 6; it <= 800; it += 17) for (uint16_t la = 0; la <= 8; la++) for (uint16_t rq = 10; rq <= 3200; rq += 97) {
      if ((uint32_t)rq * 10 <= lk::supMinMs(it, la)) continue;      // an invalid request: not ours to fix
      const uint16_t s = lk::supervisionFor(it, la, rq);
      const bool shortRq = rq < 200;
      if (!((uint32_t)s * 10 > lk::supMinMs(it, la) && (shortRq ? (s > rq && s >= 300) : s <= rq) && (rq > 400 || shortRq || s == rq))) allOk = false;
    }
    CHECK(allOk); }
  { const uint8_t p[6] = {0x3d, 0x3f, 0x28, 0x01, 0x00, 0xe0}; uint8_t a[6]; lk::altAddr(p, a);
    CHECK(a[0] == 0x3d && a[1] == 0x3f && a[2] == 0x28 && a[3] == 0x03 && a[4] == 0x00 && a[5] == 0xe0 && (a[5] & 0xc0) == 0xc0); }   // still random static
  // Second address: 574s and refusals after 2, tries that saw nothing (err 13, a scan without it) after 3; busy and
  // own-address errors count for neither; the detector's answer clears both.
  { lk::AltCount c; CHECK(c.due() == 0);
    c.connectFailed(574); CHECK(c.due() == 0); c.refused(); CHECK(c.due() == 1); c.clear(); CHECK(c.due() == 0);
    c.connectFailed(13); c.connectFailed(13); CHECK(c.due() == 0); c.scanMissed(); CHECK(c.due() == 2); c.clear();
    c.connectFailed(2); c.connectFailed(0); c.connectFailed(21); c.connectFailed(2); c.connectFailed(2); CHECK(c.due() == 0);
    c.connectFailed(13); c.connectFailed(574); c.connectFailed(13); c.connectFailed(574); CHECK(c.due() == 1);   // 574 first
    char b[96]; lk::altText(b, sizeof b, 2, 1); CHECK(!strcmp(b, "[link] not seen 3 times: 2nd display address next") && strlen(b) < 72);
    lk::altText(b, sizeof b, 1, 0); CHECK(!strcmp(b, "[link] not answered or refused 2 times: 1st display address next") && strlen(b) < 72);
    lk::altText(b, sizeof b, 1, 7); CHECK(!strcmp(b, "[link] not answered or refused 2 times: 8th display address next") && strlen(b) < 72); }
  // Address slots (RAD 490i bench 2026-12-13 20:39: both of the two addresses refused for 35+ min): 8 distinct random
  // static addresses, slot 0 the first one, slot 1 the old second one (e0:00:03).
  { const uint8_t p[6] = {0x3d, 0x3f, 0x28, 0x01, 0x00, 0xe0}; uint8_t a[lk::ADDR_SLOTS][6]; bool ok = true;
    for (int k = 0; k < lk::ADDR_SLOTS; k++) { lk::slotAddr(p, k, a[k]); if ((a[k][5] & 0xc0) != 0xc0 || a[k][0] != 0x3d || a[k][5] != 0xe0) ok = false;
      for (int j = 0; j < k; j++) if (!memcmp(a[j], a[k], 6)) ok = false; }
    CHECK(ok && !memcmp(a[0], p, 6) && a[1][3] == 0x03 && a[7][3] == 0x0f);
    uint8_t u[6]; const uint8_t q[6] = {0x3d, 0x3f, 0x00, 0x00, 0x00, 0xe0};   // Uniden-style first address: still distinct
    bool d = true; for (int k = 1; k < lk::ADDR_SLOTS; k++) { lk::slotAddr(q, k, u); if (!memcmp(u, q, 6)) d = false; } CHECK(d); }
  // Which address next: refused / not answered -> a new one (never the refused one), not seen -> back to the one that last
  // answered, or a new one when that is the one not seeing it. The RAD 490i case: slots 0 and 1 refused, slot 2 is tried.
  CHECK(lk::nextSlot(0, 1, 0) == 1 && lk::nextSlot(1, 1, 0) == 2 && lk::nextSlot(1, 1, 1) == 2 && lk::nextSlot(7, 1, 0) == 0);
  CHECK(lk::nextSlot(3, 2, 1) == 1 && lk::nextSlot(1, 2, 1) == 2);
  { int slot = 1, tried = 0; bool refused[lk::ADDR_SLOTS] = {true, true};   // replay: boot on slot 1 (memo), 0 and 1 burned
    for (int i = 0; i < 6 && refused[slot]; i++) { lk::AltCount c; c.connectFailed(574); c.connectFailed(574); if (c.due()) { slot = lk::nextSlot(slot, c.due(), 1); tried++; } }
    CHECK(slot == 2 && tried == 1); }
  CHECK(!strcmp(lk::slotName(0), "1st") && !strcmp(lk::slotName(2), "3rd") && !strcmp(lk::slotName(9), "2nd"));
  CHECK(lk::directBeforeScan(true, false) == 2 && lk::directBeforeScan(false, false) == 4 && lk::directBeforeScan(true, true) == 1 && lk::directBeforeScan(false, true) == 1);
  // The soak's failed round, replayed: display-only cut, the Cobra never seen. First try 2.6 s after boot, a direct
  // connect takes 5.15 s, a scan 6 s, 100 ms between. Escort: 2 direct, 1 scan, and the address switches after 3 tries
  // that saw nothing, so both addresses get a full listening window within 30 s of boot (the round failed with 22
  // tries from the first address only), and they keep alternating.
  { lk::AltCount c; bool second = false; uint32_t t = 2600, firstSecondMs = 0; int direct = 0, switches = 0;
    for (int i = 0; i < 40; i++) {
      if (c.due()) { c.clear(); second = !second; switches++; if (second && !firstSecondMs) firstSecondMs = t; }
      if (direct < lk::directBeforeScan(true, false)) { t += 5150; direct++; c.connectFailed(13); }
      else { t += 6000; direct = 0; c.scanMissed(); }
      t += lk::retryWaitMs(t);
    }
    CHECK(firstSecondMs > 0 && firstSecondMs + 5150 < 30000 && switches >= 8); }
  // Refused pairings (review 2026-12-13): connect ok at the link level, pairing refused, again. The connect used to clear
  // the count, so it never reached 2 and the display stayed on the first address. Now the switch comes before try 3.
  { lk::AltCount c; int tries = 0, switchedAt = 0;
    for (int i = 0; i < 5 && !switchedAt; i++) {
      if (c.due()) { c.clear(); switchedAt = tries + 1; break; }
      tries++; c.linked(); c.refused();
    }
    CHECK(switchedAt == 3);
    c.connectFailed(13); c.connectFailed(13); c.linked(); c.connectFailed(13); CHECK(c.due() == 0);   // a link-level connect: it was seen
    c.refused(); c.linked(); c.answered(); c.refused(); CHECK(c.due() == 0); }
  // An address switch the controller refused (advertising or scanning): the count is not cleared, so the next pass
  // tries the switch again instead of 3 more tries from the same address
  { lk::AltCount c; c.scanMissed(); c.scanMissed(); c.scanMissed(); const bool switched = false;
    if (switched) c.clear();
    c.connectFailed(2); CHECK(c.due() == 2); }
  // Boot address: the one the Escort family last answered on; written only when it changes
  { lk::AddrMemo m; CHECK(m.startSlot() == 0 && !m.save(0) && m.save(1) && m.startSlot() == 1 && !m.save(1) && m.save(5) && m.startSlot() == 5 && m.save(0) && m.startSlot() == 0);
    m.stored = 200; CHECK(m.startSlot() == 0); }   // a stored value from nowhere: the first address
  // Escort linked, no answer, link dropped at 9 s, again (review 2026-12-13): the second one switches the address
  { lk::AltCount c; c.linked(); c.noAnswer(); CHECK(c.due() == 0); c.linked(); c.noAnswer(); CHECK(c.due() == 1);
    c.clear(); c.linked(); c.refused(); c.linked(); c.noAnswer(); CHECK(c.due() == 1); }   // a refusal then a silent link: also                       // an answer ends the count
  // Advert window: counts by type for the saved detector, its name elsewhere, the line fits the log.
  { lk::AdvWin w; w.reset(1000); w.feed(0, true, false, "x"); w.feed(1, true, false, "x"); w.feed(3, true, false, "x"); w.feed(7, true, false, "x");
    w.feed(0, false, false, "aa"); w.feed(0, false, true, "e0:11:22:33:44:55"); w.tries = 2; w.scanMs = 6040;
    CHECK(w.devs == 6 && w.saved[0] == 1 && w.saved[1] == 1 && w.saved[2] == 0 && w.saved[3] == 1 && w.elsewhere == 1 && !strcmp(w.elseAddr, "e0:11:22:33:44:55"));
    char b[96]; lk::advWinText(b, sizeof b, w, 11000, 0);
    CHECK(!strcmp(b, "[link] adv 10s 1st 2 tries scan 6.0s 6 devs det i1 d1 s0 n1 else 1") && strlen(b) < 72);
    w.reset(0); w.tries = 12; w.scanMs = 18000; w.devs = 123; w.saved[0] = 3; w.elsewhere = 3;   // a slow (60 s) window, worst case
    lk::advWinText(b, sizeof b, w, 60000, 7); CHECK(strlen(b) < 72);
    w.reset(5); CHECK(w.devs == 0 && w.saved[0] == 0 && w.elsewhere == 0 && !w.elseAddr[0] && w.t0 == 5); }
  // Silent detector: no advert from it for 45 s while others are seen (soak 2026-12-13, Cobra i0 d0 s0 n0 for 10+ min)
  CHECK(lk::SILENT_MS == (uint32_t)lt::NOT_ADV_S * 1000);
  { lk::Silence z; const uint32_t run = 1001;
    CHECK(!z.silent(0, 100000) && !z.silent(run, 200000));                  // not trying, or the scans saw nothing at all: NOT FOUND
    z.feed(false, 7000); CHECK(!z.silent(run, run + 44999) && z.silent(run, run + 45000));   // others seen, the detector never
    z.feed(true, 30000); CHECK(!z.silent(run, 74999));                       // its advert restarts the 45 s
    CHECK(!z.silent(run, 80000));                                           // and nothing else seen since: still NOT FOUND
    z.feed(false, 31000); CHECK(!z.silent(run, 75000 - 1) && z.silent(run, 75001));
    z.logged = true; z.feed(true, 90000); CHECK(!z.logged && !z.silent(run, 100000));   // adverts back: log again next time
    // a new run (a drop or a pick) counts from its own start, not an advert from the run before
    z = lk::Silence(); z.feed(true, 5000); z.feed(false, 6000); const uint32_t run2 = 10001;
    CHECK(!z.silent(run2, run2 + 44999)); z.feed(false, 20000); CHECK(z.silent(run2, run2 + 45000));
    // the soak round replayed: Escort tries (2 direct 5 s, then a 6 s scan seeing 14 others, never the Cobra) from boot
    z = lk::Silence(); uint32_t t = 2600, firstSilent = 0; const uint32_t boot = t; int direct = 0;
    for (int i = 0; i < 60 && !firstSilent; i++) {
      if (direct < lk::directBeforeScan(true, false)) { t += 5150; direct++; }
      else { for (int k = 0; k < 14; k++) z.feed(false, t + 400 * k); t += 6000; direct = 0; }
      t += lk::retryWaitMs(t - boot);
      if (z.silent(boot, t)) firstSilent = t;
    }
    CHECK(firstSilent >= boot + 45000 && firstSilent < boot + 60000); }
  // BLE task watchdog while not linked: 60 s with no beat and the link on (a pairing wait is 35 s at most)
  CHECK(!lk::downStuck(true, false, 1000, 61000) && lk::downStuck(true, false, 1000, 61001));
  CHECK(!lk::downStuck(false, false, 1000, 500000) && !lk::downStuck(true, true, 1000, 500000) && !lk::downStuck(true, false, 0, 500000));
  CHECK(!lk::downStuck(true, false, 1000, 1000 + 35000 + 5000 + 1000));      // a pairing timeout plus a connect window: no restart
  // Uniden / DS1 no-data drop: 15 s from link-up (or a blocking step) or from the last data, whichever is later
  CHECK(!lk::dataSilent(14999, 0, 0) && lk::dataSilent(15000, 0, 0));
  CHECK(!lk::dataSilent(20000, 1000, 6000) && lk::dataSilent(21000, 1000, 6000));
  CHECK(!lk::dataSilent(15500, 1000, 900) && lk::dataSilent(16000, 1000, 900));   // data from before the link doesn't count
  { uint32_t last = 0; bool dropped = false;                                       // healthy: alerts read every 2 s for 10 min
    for (uint32_t t = 2000; t < 600000 && !dropped; t += 50) { if (t % 2000 == 0) last = t; dropped = lk::dataSilent(t, 2000, last); }
    CHECK(!dropped); }
  // A detector that links but never answers (Escort, dropped at 9 s, tried again): the run clock is not reset at the
  // connect, and each connect counts as an advert, so the screen goes to NOT FOUND, never NOT ADVERTISING
  { lk::Silence z; const uint32_t run = 1001; for (uint32_t t = run; t < run + 120000; t += 10000) { z.feed(false, t + 50); z.feed(true, t + 100); }
    CHECK(!z.silent(run, run + 120000)); }
  // A tap on the detector being connected keeps that link; another one, or nothing being connected, does not
  CHECK(lk::pickKeepsLink("e0:00:01:aa:bb:cc", "E0:00:01:AA:BB:CC") && !lk::pickKeepsLink("e0:00:01:aa:bb:cc", "e0:00:01:aa:bb:cd"));
  CHECK(!lk::pickKeepsLink("", "e0:00:01:aa:bb:cc") && !lk::pickKeepsLink("e0:00:01:aa:bb:cc", "e0:00:01:aa:bb") && !lk::pickKeepsLink(nullptr, "x"));
  // Own address lost: err 21 for 10 s without a break restarts; any other result starts the count again
  { lk::Streak z; bool hit = false; uint32_t t = 5000, at = 0;
    for (; t < 30000 && !hit; t += 100) { hit = z.hit(t, lk::NOADDR_RESTART_MS); if (hit) at = t; }
    CHECK(hit && at == 15000);
    z.clear(); CHECK(!z.hit(40000, lk::NOADDR_RESTART_MS) && !z.hit(49999, lk::NOADDR_RESTART_MS)); z.clear(); CHECK(!z.hit(50500, lk::NOADDR_RESTART_MS) && z.hit(60500, lk::NOADDR_RESTART_MS)); }
  CHECK(!lk::advWinDue(0, 9999) && lk::advWinDue(0, 10000) && lk::advWinDue(179999, 10000) && !lk::advWinDue(180000, 59999) && lk::advWinDue(180000, 60000));
  CHECK(!strcmp(lk::errName(13), "timeout, not seen") && !strcmp(lk::errName(574), "connect not answered") && !strcmp(lk::errName(12345), "other"));
  { lk::Run r; char b[96];
    CHECK(!r.connected(5) && !r.ready(6));                         // no run started: nothing to report
    r.start(lk::ST_BOOT, 1000); r.fail(13); r.fail(574);
    CHECK(r.tries == 2 && r.lastErr == 574);
    lk::failText(b, sizeof b, r, 21500); CHECK(!strcmp(b, "[link] boot: no link in 20s, 2 tries, err 574 connect not answered") && strlen(b) < 72);
    CHECK(r.connected(3150) && !r.connected(3300));
    lk::failText(b, sizeof b, r, 21500); CHECK(!strcmp(b, "[link] boot: linked, no answer in 20s"));
    CHECK(r.ready(4049) && !r.ready(5000) && !r.active);
    lk::summary(b, sizeof b, r); CHECK(!strcmp(b, "[link] boot->connected 2.1s ->ready 3.0s"));
    r.start(lk::ST_PICK, 10000); CHECK(r.ready(10950));              // first answer with no separate connect step: both times the same
    lk::summary(b, sizeof b, r); CHECK(!strcmp(b, "[link] picked->connected 0.9s ->ready 0.9s"));
    r.start(lk::ST_DROP, 0); r.connected(12000); r.ready(61000); lk::summary(b, sizeof b, r); CHECK(!strcmp(b, "[link] drop->connected 12.0s ->ready 61.0s")); }
  { lk::Stats s; s.clear(); CHECK(s.valid() && s.failTries == 0 && s.failConns == 0 && s.avgConnMs(lk::ST_BOOT) == 0 && s.waitEnds == 0 && s.restarts == 0);
    { lk::Stats o; memset(&o, 0, sizeof o); o.magic = 0x4C4B5332u; CHECK(!o.valid()); }   // the layout with one "fails": cleared at boot
    { lk::Stats o; memset(&o, 0, sizeof o); o.magic = 0x4C4B5331u; CHECK(!o.valid()); }   // the layout before waitEnds: cleared at boot
    s.fail(13, true); s.fail(13, false); s.fail(574, false); CHECK(s.failTries == 3 && s.failConns == 1 && s.errCode[0] == 13 && s.errN[0] == 2 && s.errCode[1] == 574 && s.errN[1] == 1);
    for (int e = 100; e < 110; e++) s.fail(e, e == 100);            // more kinds than slots: the rest go to the last slot
    CHECK(s.failTries == 13 && s.failConns == 2 && s.errN[lk::Stats::NERR - 1] == 5);
    // as the BLE task counts: a run of 48 timeouts is 1 failed connect and 48 failed tries; a drop's run that links at
    // once adds nothing
    { lk::Stats t; t.clear(); lk::Run r; r.start(lk::ST_DROP, 0);
      for (int i = 0; i < 48; i++) { t.fail(13, r.firstFail()); r.fail(13); }
      r.connected(5000); r.ready(6000); r.start(lk::ST_DROP, 7000); r.connected(7100); r.ready(7200);
      r.start(lk::ST_PICK, 8000); t.fail(574, r.firstFail()); r.fail(574); t.fail(7, r.firstFail()); r.fail(7);
      CHECK(t.failTries == 50 && t.failConns == 2); }
    // review L2: linked, then the link switched off (no run active) and on: 30 failed tries are 1 failed connect
    { lk::Stats t; t.clear(); lk::Run r; r.start(lk::ST_BOOT, 0); r.connected(100); r.ready(200); r.active = false;
      for (int i = 0; i < 30; i++) { t.fail(13, r.firstFail()); r.fail(13); }
      CHECK(t.failTries == 30 && t.failConns == 1);
      r.start(lk::ST_DROP, 9000); t.fail(13, r.firstFail()); CHECK(t.failConns == 2); }   // a new run counts again
    lk::Run r; r.start(lk::ST_BOOT, 0); r.connected(2000); r.ready(3000); s.addRun(r);
    r.start(lk::ST_BOOT, 0); r.connected(4000); r.ready(5000); s.addRun(r);
    CHECK(s.nRun[lk::ST_BOOT] == 2 && s.avgConnMs(lk::ST_BOOT) == 3000 && s.avgReadyMs(lk::ST_BOOT) == 4000 && s.avgReadyMs(lk::ST_PICK) == 0); }
  { lk::Episode e; CHECK(e.feed(0, 0) == 0 && e.feed(1, 100) == 1 && e.feed(2, 200) == 0 && e.feed(1, 300) == 0 && e.maxN == 2 && e.feed(0, 900) == 2 && e.feed(0, 950) == 0 && e.feed(3, 1000) == 1 && e.maxN == 3); }

  // --- MaxCam 360c relink (bench 2026-12-14b)
  // A scan while linked leaves the radio free most of each interval; unlinked scans keep their window
  CHECK(lk::LINKED_SCAN_WINDOW_MS < lk::SCAN_INTERVAL_MS / 2 && lk::LINKED_SCAN_WINDOW_MS <= lk::SCAN_WINDOW_MS && lk::SCAN_WINDOW_MS < lk::SCAN_INTERVAL_MS);
  // The Escort link opens with the 4 s it asks for: accepted as is, never cut, never asked down by lkParamsTick
  CHECK(lk::ESC_CONNECT_SUP_MS == 4000 && lk::supervisionFor(40, 0, lk::ESC_CONNECT_SUP_MS / 10) == lk::ESC_CONNECT_SUP_MS / 10);
  CHECK(lk::supervisionFor(40, 0, 400) == 400);                    // what the MaxCam asks (30-50 ms, 4000 ms): given, no request of ours
  // Calm relink: off until a link ends, then GAP_MS between tries for SPAN_MS, then the usual cadence
  { lk::Calm c; CHECK(!c.on(5000) && c.retryMs(5000, 100) == 100);
    c.start(10000); CHECK(c.on(10000) && c.on(10000 + lk::Calm::SPAN_MS - 1) && !c.on(10000 + lk::Calm::SPAN_MS));
    CHECK(c.retryMs(20000, 100) == lk::Calm::GAP_MS && c.retryMs(10000 + lk::Calm::SPAN_MS, 1000) == 1000);
    CHECK(lk::Calm::FIRST_MS > 1000 && lk::Calm::GAP_MS >= 1000);   // calmer than the old 1 s / 100 ms
    c.start(0); CHECK(c.on(10) && c.since == 1);                     // a link that ended at millis 0 still counts
    c.tries = 7; c.clear(); CHECK(!c.on(20) && c.tries == 0);
    { const uint32_t t = 0xFFFFF000u; c.start(t); CHECK(c.on(t + 5000) && !c.on(t + lk::Calm::SPAN_MS)); } }   // millis wrap
  { char b[96];
    lk::calmTryText(b, sizeof b, 3, 13, -88, 4200); CHECK(!strcmp(b, "[link] calm try 3: err 13 timeout, not seen, seen -88 4s ago"));
    lk::calmTryText(b, sizeof b, 1, 574, 0, ~0u); CHECK(!strcmp(b, "[link] calm try 1: err 574 connect not answered, not seen yet"));
    lk::calmTryText(b, sizeof b, 999, 574, -100, 999000); CHECK(strlen(b) < 72);
    lk::lostText(b, sizeof b, -88, 1500, 1300); CHECK(!strcmp(b, "[link] at loss: rssi -88 1s before, linked scan 1.3s before") && strlen(b) < 72);
    lk::lostText(b, sizeof b, -88, 0, 0); CHECK(!strcmp(b, "[link] at loss: rssi -88 0s before, linked scan running"));
    lk::lostText(b, sizeof b, 0, 0, ~0u); CHECK(!strcmp(b, "[link] at loss: rssi not read, no linked scan"));
    lk::lostText(b, sizeof b, -100, 99000, 999999); CHECK(strlen(b) < 72); }
  // The advert window keeps the saved detector's signal and the shortest wait for it in a scan
  { lk::AdvWin w; w.reset(1); char b[96];
    w.feed(0, false, false, "aa", -60, 200); CHECK(!w.savedSeen() && w.rssi == 0);
    w.feed(0, true, false, "f0", -90, 3100); w.feed(0, true, false, "f0", -88, 1400); w.feed(0, true, false, "f0", -87, ~0u);
    CHECK(w.savedSeen() && w.rssi == -87 && w.firstMs == 1400);
    lk::advDetText(b, sizeof b, w); CHECK(!strcmp(b, "[link] adv det rssi -87, heard 1.4s into a scan"));
    w.reset(2); CHECK(w.firstMs == ~0u && w.rssi == 0 && !w.savedSeen());
    w.feed(0, true, false, "f0", -80); lk::advDetText(b, sizeof b, w); CHECK(!strcmp(b, "[link] adv det rssi -80")); }

  // --- Hidden addresses (bench 2026-12-14b: "!pick 00:00:00:00:00:00" wedged the BLE host)
  CHECK(!lk::addrUsable("00:00:00:00:00:00") && !lk::addrUsable("") && !lk::addrUsable(nullptr) && !lk::addrUsable("e0:00:00:00:2d"));
  CHECK(!lk::addrUsable("e0:00:00:00:12:3g") && !lk::addrUsable("e0-00-00-00-12-34") && !lk::addrUsable("e0:00:00:00:12:34 "));
  CHECK(lk::addrUsable("e0:00:00:00:12:34") && lk::addrUsable("AA:BB:CC:DD:EE:02") && lk::addrUsable("00:00:00:00:00:01"));

  // --- Escort layout before pairing (bench 2026-12-14b: the Redline 360c was paired, taking the phone's bond, then never answered)
  CHECK(lk::escPlan(lk::LAYOUT_UNKNOWN) == lk::PLAN_LOOK_FIRST && lk::escPlan(lk::LAYOUT_PLAIN) == lk::PLAN_PAIR && lk::escPlan(lk::LAYOUT_ACCOUNT) == lk::PLAN_SKIP);
  // review H1: a detector looked at first keeps our keys through the look (they go only once it pairs), a known plain
  // one loses them before the connect, an account one is never touched
  CHECK(lk::escBondDrop(lk::PLAN_LOOK_FIRST) == lk::DROP_AFTER_LOOK && lk::escBondDrop(lk::PLAN_PAIR) == lk::DROP_BEFORE_CONNECT);
  CHECK(lk::escBondDrop(lk::PLAN_SKIP) == lk::DROP_NONE);
  CHECK(lk::escBondDrop(lk::escPlan(lk::LAYOUT_UNKNOWN)) != lk::DROP_BEFORE_CONNECT);
  // second pass: the Security Request is held from the connect when a look may follow or the name is unknown
  CHECK(lk::secHoldAtConnect(true, true, lk::PLAN_LOOK_FIRST) && lk::secHoldAtConnect(false, false, lk::PLAN_PAIR));
  CHECK(!lk::secHoldAtConnect(true, true, lk::PLAN_PAIR) && !lk::secHoldAtConnect(false, true, lk::PLAN_LOOK_FIRST));
  // review H2: a look on a dead link never pairs, retries, and after LookFails::MAX the detector pairs as before
  CHECK(lk::lookNext(false, true, false) == lk::LOOK_GONE && lk::lookNext(false, false, false) == lk::LOOK_GONE);
  CHECK(lk::lookNext(true, true, false) == lk::LOOK_ACCOUNT && lk::lookNext(true, true, true) == lk::LOOK_ACCOUNT);   // never paired
  CHECK(lk::lookNext(false, true, true) == lk::LOOK_PAIR && lk::lookNext(false, false, true) == lk::LOOK_PAIR_BLIND);
  { lk::LookFails f; const char* a = "AA:BB:CC:DD:EE:01";
    CHECK(!f.exhausted(a) && lk::escPlanFor(lk::LAYOUT_UNKNOWN, f.exhausted(a)) == lk::PLAN_LOOK_FIRST);
    f.failed(a); CHECK(!f.exhausted("aa:bb:cc:dd:ee:01"));
    f.failed("aa:bb:cc:dd:ee:01"); CHECK(f.exhausted(a) && lk::escPlanFor(lk::LAYOUT_UNKNOWN, f.exhausted(a)) == lk::PLAN_PAIR);
    f.failed(a); CHECK(f.cnt == 1 && f.e[0].n == lk::LookFails::MAX);
    CHECK(lk::escPlanFor(lk::LAYOUT_ACCOUNT, true) == lk::PLAN_SKIP && lk::escPlanFor(lk::LAYOUT_PLAIN, false) == lk::PLAN_PAIR);
    f.clear(a); CHECK(!f.exhausted(a) && f.cnt == 0);
    f.failed("aa:bb:cc:dd:ee:01", true); CHECK(f.exhausted("aa:bb:cc:dd:ee:01"));   // a blind look: no second one
    f.failed("junk"); f.failed(nullptr); CHECK(f.cnt == 1);
    char ad[18]; for (int i = 2; i < 8; i++) { snprintf(ad, sizeof ad, "aa:bb:cc:dd:ee:%02x", i); f.failed(ad, true); }
    CHECK(f.cnt == lk::LookFails::N && !f.exhausted("aa:bb:cc:dd:ee:01") && f.exhausted("aa:bb:cc:dd:ee:07"));   // oldest out
    // a detector whose look always dies: 2 looks, then the plan pairs (no endless loop)
    lk::LookFails g; int looks = 0; for (int i = 0; i < 10 && lk::escPlanFor(lk::LAYOUT_UNKNOWN, g.exhausted(a)) == lk::PLAN_LOOK_FIRST; i++) { looks++; g.failed(a); }
    CHECK(looks == lk::LookFails::MAX); }
  // review M1: an answer stores PLAIN even with the account characteristics, only no answer stores ACCOUNT, and a pick
  // of an ACCOUNT entry pairs it once
  CHECK(lk::layoutAfter(true, true) == lk::LAYOUT_PLAIN && lk::layoutAfter(false, true) == lk::LAYOUT_PLAIN);
  CHECK(lk::layoutAfter(true, false) == lk::LAYOUT_ACCOUNT && lk::layoutAfter(false, false) == lk::LAYOUT_UNKNOWN);
  CHECK(lk::escPlanFor(lk::LAYOUT_ACCOUNT, false, true) == lk::PLAN_PAIR && lk::escPlanFor(lk::LAYOUT_UNKNOWN, false, true) == lk::PLAN_PAIR);
  CHECK(lk::escPlanFor(lk::LAYOUT_ACCOUNT, false, false) == lk::PLAN_SKIP);
  { lk::LayoutCache c; const char* a = "aa:bb:cc:dd:ee:01";             // a Redline that answers: once PLAIN, never skipped
    c.set(a, lk::LAYOUT_ACCOUNT); c.set(a, lk::layoutAfter(true, true)); CHECK(lk::escPlan(c.get(a)) == lk::PLAN_PAIR);
    c.set(a, lk::layoutAfter(true, false)); CHECK(lk::escPlan(c.get(a)) == lk::PLAN_SKIP); }
  { lk::LayoutCache c; char b[200];
    CHECK(c.get("aa:bb:cc:dd:ee:01") == lk::LAYOUT_UNKNOWN);
    CHECK(c.set("aa:bb:cc:dd:ee:01", lk::LAYOUT_ACCOUNT) && !c.set("AA:BB:CC:DD:EE:01", lk::LAYOUT_ACCOUNT));   // same address, any case
    CHECK(c.set("aa:bb:cc:dd:ee:02", lk::LAYOUT_PLAIN) && c.get("AA:BB:CC:DD:EE:02") == lk::LAYOUT_PLAIN && c.get("aa:bb:cc:dd:ee:01") == lk::LAYOUT_ACCOUNT);
    CHECK(!c.set("bad", lk::LAYOUT_PLAIN) && c.n == 2);
    c.save(b, sizeof b); CHECK(!strcmp(b, "aa:bb:cc:dd:ee:01=2,aa:bb:cc:dd:ee:02=1"));
    lk::LayoutCache d; d.load(b); CHECK(d.n == 2 && d.get("aa:bb:cc:dd:ee:01") == lk::LAYOUT_ACCOUNT && d.get("aa:bb:cc:dd:ee:02") == lk::LAYOUT_PLAIN);
    CHECK(d.forget("AA:BB:CC:DD:EE:01") && !d.forget("aa:bb:cc:dd:ee:01") && d.n == 1 && d.get("aa:bb:cc:dd:ee:01") == lk::LAYOUT_UNKNOWN && d.get("aa:bb:cc:dd:ee:02") == lk::LAYOUT_PLAIN);
    lk::LayoutCache e; e.load("junk"); CHECK(e.n == 0); e.load(""); CHECK(e.n == 0); e.load(nullptr); CHECK(e.n == 0);
    e.load("aa:bb:cc:dd:ee:01=7"); CHECK(e.n == 0);                 // a layout we don't know: nothing taken
    char a[18]; for (int i = 0; i < 8; i++) { snprintf(a, sizeof a, "aa:bb:cc:dd:ee:%02x", i); e.set(a, lk::LAYOUT_PLAIN); }
    CHECK(e.n == lk::LayoutCache::N && e.get("aa:bb:cc:dd:ee:00") == lk::LAYOUT_UNKNOWN && e.get("aa:bb:cc:dd:ee:07") == lk::LAYOUT_PLAIN);   // oldest out
    char big[lk::LayoutCache::N * 21 + 1]; e.save(big, sizeof big); lk::LayoutCache f; f.load(big); CHECK(f.n == lk::LayoutCache::N && f.get("aa:bb:cc:dd:ee:02") == lk::LAYOUT_PLAIN); }

  // --- R8 polling read (bench 2026-12-14b: an alert read with no reply ended the link at 5 s): a second wait first
  CHECK(lk::pollNext(0, false) == lk::POLL_WAIT && lk::pollNext(lk::POLL_REPLY_MS - 1, false) == lk::POLL_WAIT);
  CHECK(lk::pollNext(lk::POLL_REPLY_MS, false) == lk::POLL_AGAIN);
  CHECK(lk::pollNext(lk::POLL_REPLY_MS, true) == lk::POLL_WAIT && lk::pollNext(2 * lk::POLL_REPLY_MS - 1, true) == lk::POLL_WAIT);
  CHECK(lk::pollNext(2 * lk::POLL_REPLY_MS, true) == lk::POLL_END && lk::pollNext(60000, true) == lk::POLL_END);
  { int agains = 0, ends = 0; bool again = false; uint32_t t = 0;   // walked as pollRead does: one "once more", then the end
    for (; t < 20000 && !ends; t += 10) { const lk::PollNext n = lk::pollNext(t, again); if (n == lk::POLL_AGAIN) { agains++; again = true; } if (n == lk::POLL_END) ends++; }
    CHECK(agains == 1 && ends == 1 && t == 2 * lk::POLL_REPLY_MS + 10); }
  CHECK(2 * lk::POLL_REPLY_MS < 30000);
  // review L4: picker scans with a phone linked listen as little as scans with a detector linked
  CHECK(lk::pickScanWindow(true) == lk::LINKED_SCAN_WINDOW_MS && lk::pickScanWindow(false) == lk::SCAN_INTERVAL_MS);
  CHECK(lk::LINKED_SCAN_WINDOW_MS < lk::SCAN_INTERVAL_MS / 3 + 1);
  // review L3: a read fragment is kept whole (a 250-byte fragment at MTU 255 lost everything past 128), 512 at most
  CHECK(lk::fragTake(0, 250, 512) == 250 && lk::fragTake(250, 250, 512) == 250 && lk::fragTake(500, 250, 512) == 12);
  CHECK(lk::fragTake(512, 10, 512) == 0 && lk::fragTake(600, 10, 512) == 0 && lk::fragTake(0, 0, 512) == 0);
  // review M3: a poll wait ends at once for the menu or a pick of another detector, not for a pick of the linked one
  CHECK(lk::pollStop(false, false, false) && lk::pollStop(true, true, false) && lk::pollStop(false, true, true));
  CHECK(!lk::pollStop(true, false, false) && !lk::pollStop(true, true, true));                            // ends before NimBLE's own 30 s ATT timeout would

  // --- every close of the display's names its reason (bench 2026-12-14b 19:38:38: a 534 with no line before it)
  { char b[96];
    lk::closeText(b, sizeof b, "!drop", true, 'C'); CHECK(!strcmp(b, "[ble] closed by display: !drop"));   // a named close wins
    lk::closeText(b, sizeof b, nullptr, true, 'C'); CHECK(!strcmp(b, "[ble] closed by display: no reply in time (step C)"));
    lk::closeText(b, sizeof b, "", true, 0); CHECK(!strcmp(b, "[ble] closed by display: no reply in time (step ?)"));
    lk::closeText(b, sizeof b, nullptr, false, 'L'); CHECK(!strcmp(b, "[ble] closed by display: by the BLE stack, no reason recorded"));
    lk::closeText(b, sizeof b, "needs the Escort app, not paired", false, 'N'); CHECK(strlen(b) < 72); }
  // review M2: once a close went out, a later close keeps the first reason
  CHECK(!strcmp(lk::closeReason(nullptr, false, "no reply to a poll in 8 s"), "no reply to a poll in 8 s"));
  CHECK(!strcmp(lk::closeReason("no reply to a poll in 8 s", true, "link switched off"), "no reply to a poll in 8 s"));
  CHECK(!strcmp(lk::closeReason("detector silent 15 s", false, nullptr), "detector silent 15 s"));   // set before a break, then closed
  CHECK(!strcmp(lk::closeReason(nullptr, false, nullptr), "session ended"));
  CHECK(!strcmp(lk::closeReason("pairing failed", false, "bond store full"), "bond store full"));   // not sent yet: the newer one

  // the board an update image names, whatever pieces it arrives in
  {
    const std::string img = std::string("/x//EasyScreen/ no/EasyScreen/main/crowpanel_uniden/dist/") + '\0' + "/EasyScreen/main/cyd/dist/";
    for (size_t piece = 1; piece < 60; piece += 7) {
      ImageBoard b;
      for (size_t i = 0; i < img.size(); i += piece) b.feed((const uint8_t*)img.data() + i, std::min(piece, img.size() - i));
      CHECK(!strcmp(b.board, "crowpanel_uniden"));
      CHECK(b.foreign("t4s3")); CHECK(b.foreign("cyd_scope")); CHECK(b.foreign("crow")); CHECK(!b.foreign("crowpanel"));
    }
    ImageBoard none; none.feed((const uint8_t*)"/EasyScreen/releases and more", 29);
    CHECK(!none.board[0] && !none.foreign("cyd"));
  }

  printf("all %d checks passed\n", checks);
  return 0;
}
