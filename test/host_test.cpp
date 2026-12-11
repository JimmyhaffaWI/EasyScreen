// Host-side tests for the protocol parser.
//   g++ -std=c++11 -Wall -Wextra -I src test/host_test.cpp -o /tmp/r8test && /tmp/r8test
#include <cassert>
#include <cmath>
#include <cstdio>
#include "r8_protocol.h"
#include "uniden_settings.h"
#include "ds1_protocol.h"

static int checks = 0;
#define CHECK(x) do { checks++; if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); return 1; } } while (0)

int main() {
  using namespace r8;

  // --- telemetry: documented example
  { Telemetry t; CHECK(parseTelemetry("12.1&0&W,0,193,C&0&12&D&D", t));
    CHECK(t.hasVoltage && fabsf(t.voltage - 12.1f) < 0.001f);
    CHECK(!t.camActive); CHECK(t.hasHeading && t.heading == "W");
    CHECK(t.hasSpeed && t.speed == 0); CHECK(t.gpsLocked); }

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
  { AlertSnapshot a; CHECK(!parseAlerts("1,00,ZZ,3,33,33.7850,R,1&0&0&0", a)); CHECK(!a.ok); }
  { AlertSnapshot a; CHECK(!parseAlerts("1,00,K,9,33,24.1500,R,1&0&0&0", a)); }   // strength 9
  // unknown direction: alert still shown, no arrow (a real R8W laser alert sends "0" there)
  { AlertSnapshot a; CHECK(parseAlerts("1,00,K,3,33,24.1500,Q,1&0&0&0", a)); CHECK(a.alerts[0].dir == 'N'); }
  { AlertSnapshot a; CHECK(parseAlerts("1,01,LASER,8,0,1,0,1&0&0&0", a)); CHECK(a.alerts[0].dir == 'N' && a.alerts[0].laserId == 1); }
  // laser with jammers connected (R4W captures): field 8 = receive mode, alert id 02 = jamming
  { AlertSnapshot a; CHECK(parseAlerts("1,01,LASER,8,0,1,0,1&0&0&0", a)); CHECK(!a.alerts[0].hasRcv && a.alerts[0].alertId == 1); }
  { AlertSnapshot a; CHECK(parseAlerts("1,02,LASER,5,0,16,0,1,0&0&0&0", a)); CHECK(a.alerts[0].hasRcv && a.alerts[0].rcv == 0 && a.alerts[0].alertId == 2 && a.alerts[0].laserId == 16); }
  { AlertSnapshot a; CHECK(parseAlerts("1,01,LASER,5,0,1,0,2,-1&0&0&0", a)); CHECK(a.alerts[0].rcv == -1 && a.alerts[0].muteVal == 2); }
  // R9W: eight slots, the same signal repeated across them -> one alert, strongest copy, lock-out kept
  { AlertSnapshot a; CHECK(parseAlerts("1,00,KA,1,22,34.6740,R,1,&1,00,KA,1,22,34.6740,R,1&0&0&1,00,KA,1,49,34.6750,R,1,&0&0&0", a));
    CHECK(a.alerts.size() == 1 && a.alerts[0].strength == 1 && a.alerts[0].dir == 'R'); }
  { AlertSnapshot a; CHECK(parseAlerts("1,00,KA,3,91,34.6750,F,3,&1,00,K,2,91,24.1410,F,1&0&0&1,00,KA,4,57,34.6750,F,1,&1,00,KA,2,57,34.6750,F,1&0&0", a));
    CHECK(a.alerts.size() == 2 && a.alerts[0].band == "KA" && a.alerts[0].strength == 4 && a.alerts[0].muteVal == 3 && a.alerts[1].band == "K"); }
  { AlertSnapshot a; CHECK(parseAlerts("1,00,KA,1,22,34.6740,F,1&1,00,KA,3,60,34.7000,F,1&0&0", a)); CHECK(a.alerts.size() == 2); }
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
  CHECK(ds1::nameIsDs1("DS1") && ds1::nameIsDs1("ds1@3D") && !ds1::nameIsDs1("R8W@3D") && !ds1::nameIsDs1("DS"));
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
  { AlertSnapshot a; CHECK(ds1::parseAlerts("1,00,MRCD,4,20,3,F,1\r\n", a)); CHECK(a.alerts[0].band == "MRCD" && !a.alerts[0].hasFreq); }
  { AlertSnapshot a; CHECK(!ds1::parseAlerts("1,00,WAT,3,40,24.1500,F,1", a)); CHECK(hasActiveSlot("1,00,WAT,3,40,24.1500,F,1")); }
  { AlertSnapshot a; CHECK(!ds1::parseAlerts("1,00", a)); }
  { Telemetry t; CHECK(ds1::parseTelemetry("134&0,0,0&N,27,364,C&0&5", t));          // 10 tokens (integer-voltage variant), no POI
    CHECK(t.hasVoltage && fabsf(t.voltage - 13.4f) < 0.001f && !t.camActive && t.hasHeading && t.heading == "N");
    CHECK(t.hasSpeed && t.speed == 27 && t.hasAltitude && t.altitude == 364 && t.gpsLocked); }
  { Telemetry t; CHECK(ds1::parseTelemetry("134&SPEEDCAM,450,45&NW,35,364,C&OVERSPEED&5", t));
    CHECK(t.camActive && t.camKind == "SPEEDCAM" && t.camDistFt == 450 && t.camLimit == 45 && t.heading == "NW" && t.speed == 35); }
  { Telemetry t; CHECK(ds1::parseTelemetry("134&0&E,12,100,C&0&5", t)); CHECK(!t.camActive && t.heading == "E" && t.speed == 12); }   // shortened
  { Telemetry t; CHECK(ds1::parseTelemetry("134&0&0,0,0,D&0&5", t)); CHECK(!t.gpsLocked && !t.hasSpeed && !t.hasHeading && t.hasVoltage); }
  { Telemetry t; CHECK(ds1::parseTelemetry("13.4&0&W,27,364,C&0&19&C&D", t)); CHECK(t.hasVoltage && t.speed == 27 && t.heading == "W"); }   // Uniden form
  { Telemetry t; CHECK(!ds1::parseTelemetry("", t)); }
  { Telemetry t; CHECK(!ds1::parseTelemetry("abc", t)); }
  printf("all %d checks passed\n", checks);
  return 0;
}
