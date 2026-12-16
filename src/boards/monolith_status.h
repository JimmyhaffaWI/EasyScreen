// Shared, hardware-independent Monolith dashboard geometry and connection labels.
// No radio processing or detector commands belong here.
#pragma once
namespace monolith {
struct Rect { int x, y, w, h; };
struct Layout {
  Rect head, metric, unit, status, detail, gauge, display, data, phone, settings, divider, rule1, rule2;
};
inline Rect scaled(Rect r, int w, int h, int rw, int rh) {
  const int x = r.x*w/rw, y = r.y*h/rh;
  return {x, y, (r.x+r.w)*w/rw-x, (r.y+r.h)*h/rh-y};
}
inline Layout layout(int w, int h) {
  const bool portrait = h > w;
  const int rw = portrait ? 320 : 480, rh = portrait ? 480 : 320;
  Layout l = portrait
    ? Layout{{12,8,296,34},{18,70,284,140},{18,210,284,32},
             {12,260,296,38},{12,300,296,28},{30,341,260,12},
             {10,377,96,36},{112,377,96,36},{214,377,96,36},{12,424,296,44},
             {12,250,296,1},{12,49,296,1},{12,365,296,1}}
    : Layout{{12,6,456,32},{10,65,174,129},{10,198,174,32},
             {202,83,266,44},{202,130,266,30},{212,185,246,14},
             {8,263,92,44},{104,263,92,44},{200,263,92,44},{302,263,168,44},
             {192,48,1,202},{12,43,456,1},{12,253,456,1}};
  auto scale = [&](Rect& r) { r = scaled(r,w,h,rw,rh); };
  scale(l.head); scale(l.metric); scale(l.unit); scale(l.status); scale(l.detail); scale(l.gauge);
  scale(l.display); scale(l.data); scale(l.phone); scale(l.settings); scale(l.divider); scale(l.rule1); scale(l.rule2);
  // Hairline rules must remain visible when scaled down.
  if (l.divider.w == 0) l.divider.w = 1;
  if (l.divider.h == 0) l.divider.h = 1;
  if (l.rule1.h == 0) l.rule1.h = 1;
  if (l.rule2.h == 0) l.rule2.h = 1;
  return l;
}
enum Link { OFF, CONNECTING, WAITING, READY };
inline Link link(bool enabled, bool connected, bool fresh) {
  return !enabled ? OFF : !connected ? CONNECTING : !fresh ? WAITING : READY;
}
inline const char* title(Link state) {
  switch(state) {
  case OFF: return "LINK OFF";
  case CONNECTING: return "CONNECTING";
  case WAITING: return "NO DATA";
  default: return "SYSTEM READY";
  }
}
inline const char* detail(Link state) {
  switch(state) {
  case OFF: return "Enable link in settings";
  case CONNECTING: return "Searching for paired device";
  case WAITING: return "Waiting for device data";
  default: return "Device connected";
  }
}
inline int completed(Link state) { return state == READY ? 3 : state == WAITING ? 2 : 1; }
inline const char* phone(bool pairing, bool connected) { return pairing ? "PAIRING" : connected ? "PHONE OK" : "NO PHONE"; }
}
