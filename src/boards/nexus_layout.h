// Hardware-independent Nexus display geometry and connection text.
// This is presentation only: it does not interpret RF samples or issue commands.
#pragma once
#include <cmath>
namespace nexus {
struct Rect { int x,y,w,h; };
struct Point { int x,y; };
struct Layout { Rect gauge,metric,unit,side1,side2,bt,phone,settings,rule; };
inline Rect scale(Rect r,int w,int h,int rw,int rh) {
  const int x=r.x*w/rw,y=r.y*h/rh;
  return {x,y,(r.x+r.w)*w/rw-x,(r.y+r.h)*h/rh-y};
}
inline Layout layout(int w,int h) {
  bool por=h>w; int rw=por?320:480,rh=por?480:320;
  Layout l=por ? Layout{{35,10,250,240},{70,75,180,100},{70,175,180,35},
                        {16,260,288,50},{16,317,288,50},{10,378,148,36},{162,378,148,36},{12,427,296,43},{12,370,296,1}}
                : Layout{{10,6,224,224},{52,73,140,78},{66,151,112,28},
                        {246,26,222,84},{246,124,222,84},{8,235,232,32},{242,235,230,32},{12,272,456,40},{12,230,456,1}};
  auto fit=[&](Rect& r){r=scale(r,w,h,rw,rh);};
  fit(l.gauge);fit(l.metric);fit(l.unit);fit(l.side1);fit(l.side2);fit(l.bt);fit(l.phone);fit(l.settings);fit(l.rule);
  if(!l.rule.h)l.rule.h=1;
  return l;
}
inline int minimum(int a,int b){return a<b?a:b;}
inline int ringDot(Rect g) { return minimum(g.w,g.h)/34; }
inline Point ringPoint(Rect g,int i) {
  const double angle=(140.0+260.0*i/48.0)*3.141592653589793/180.0;
  const int r=minimum(g.w,g.h)/2-ringDot(g)-1;
  return {g.x+g.w/2+(int)std::lround(r*std::cos(angle)),g.y+g.h/2+(int)std::lround(r*std::sin(angle))};
}
enum class Link { Off, Searching, Waiting, Connected };
inline Link link(bool enabled,bool connected,bool fresh) {
  return !enabled?Link::Off:!connected?Link::Searching:!fresh?Link::Waiting:Link::Connected;
}
inline const char* radar(Link s) {
  switch(s){case Link::Off:return "LINK OFF";case Link::Searching:return "SEARCHING";case Link::Waiting:return "NO DATA";default:return "CONNECTED";}
}
inline const char* bluetooth(Link s) { return s==Link::Connected||s==Link::Waiting?"BT CONNECTED":s==Link::Searching?"BT SEARCHING":"BT OFF"; }
inline const char* phone(bool pairing,bool connected) { return pairing?"PHONE PAIRING":connected?"PHONE CONNECTED":"PHONE OFFLINE"; }
// Only display the direction code already reported by the existing device; S
// is undifferentiated and activates both existing side indicators.
inline bool active(char dir,int i) { return (dir=='F'&&i==0)||(dir=='R'&&i==2)||(dir=='S'&&(i==1||i==3)); }
struct Arrow { Point a,b,c; Rect tail; };
inline Arrow arrow(Rect r,int i) {
  const int cx=r.x+r.w/2,cy=r.y+r.h/2;
  const int n=minimum(r.w,r.h)/3, radius=n*2/3, hw=n/2-1, stem=n/5;
  int dx=0,dy=0;
  if(i==0)dy=-1;else if(i==1)dx=1;else if(i==2)dy=1;else dx=-1;
  const int x=cx+dx*radius,y=cy+dy*radius;
  const int px=-dy,py=dx;
  Arrow a={{x+dx*hw,y+dy*hw},{x+px*hw,y+py*hw},{x-px*hw,y-py*hw},{0,0,0,0}};
  if(dx) a.tail={x+(dx>0?-stem:0),y-stem/2,stem,stem};
  else a.tail={x-stem/2,y+(dy>0?-stem:0),stem,stem};
  return a;
}
}
