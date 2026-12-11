// Host-side tests for the protocol parser.
//   g++ -std=c++11 -Wall -Wextra -I src test/host_test.cpp -o /tmp/r8test && /tmp/r8test
#include <cassert>
#include <cmath>
#include <cstdio>
#include "r8_protocol.h"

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
  { AlertSnapshot a; CHECK(!parseAlerts("1,00,K,3,33,24.1500,Q,1&0&0&0", a)); }   // direction Q
  { AlertSnapshot a; CHECK(!parseAlerts("1,00,K,3&0&0&0", a)); }                     // too few fields
  { AlertSnapshot a; CHECK(!parseAlerts("", a)); }

  // --- alerts: optional 9th field accepted
  { AlertSnapshot a; CHECK(parseAlerts("1,00,X,2,10,10.5250,F,1,7&0&0&0", a)); CHECK(a.alerts.size() == 1); }
  // models without direction/mute fields (e.g. R4): alert accepted, direction N (no arrow)
  { AlertSnapshot a; CHECK(parseAlerts("1,00,K,4,40,24.1500&0&0&0", a)); CHECK(a.alerts[0].dir == 'N' && a.alerts[0].hasFreq); }
  { AlertSnapshot a; CHECK(parseAlerts("1,00,K,4,40,24.1500,,1&0&0&0", a)); CHECK(a.alerts[0].dir == 'N'); }
  CHECK(hasActiveSlot("1,00,ZZ,3&0&0&0")); CHECK(!hasActiveSlot("0&0&0&0")); CHECK(!hasActiveSlot(""));

  printf("all %d checks passed\n", checks);
  return 0;
}
