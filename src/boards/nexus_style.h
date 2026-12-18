#pragma once
// Nexus visual geometry; included inside namespace nexus after Layout.
namespace style {
inline Layout referenceLayout(bool por){
  return por ? Layout{{35,10,250,240},{70,75,180,100},{70,175,180,35},
                        {16,260,288,50},{16,317,288,50},{10,378,148,36},{162,378,148,36},{12,427,296,43},{12,370,296,1}}
                : Layout{{10,6,224,224},{52,73,140,78},{66,151,112,28},
                        {246,26,222,84},{246,124,222,84},{8,235,232,32},{242,235,230,32},{12,272,456,40},{12,230,456,1}};
}
}

namespace style { inline int visualMinimum(int a,int b){return a<b?a:b;} }

namespace style {
inline int ringDot(Rect g) { return visualMinimum(g.w,g.h)/34; }
inline Point ringPoint(Rect g,int i) {
  const double angle=(140.0+260.0*i/48.0)*3.141592653589793/180.0;
  const int r=visualMinimum(g.w,g.h)/2-ringDot(g)-1;
  return {g.x+g.w/2+(int)std::lround(r*std::cos(angle)),g.y+g.h/2+(int)std::lround(r*std::sin(angle))};
}
inline Arrow arrow(Rect r,int i) {
  const int cx=r.x+r.w/2,cy=r.y+r.h/2;
  const int n=visualMinimum(r.w,r.h)/3, radius=n*2/3, hw=n/2-1, stem=n/5;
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

namespace style {
static constexpr unsigned textColor=0xF4EFE3, mutedColor=0xA0A4AE, connectedColor=0x55E669, waitingColor=0xFFB020;
static constexpr unsigned panelColor=0x111119, tileColor=0x15151C;
static constexpr int panelRadius=12, panelBorder=2, cydTileRadius=5, lvglTileRadius=8;
}

namespace style {
static constexpr int cydAlertColumn=116, cydAlertArrowWidth=102;
static constexpr int lvglAlertArrowWidth=180, lvglAlertArrowHeight=180;
}
