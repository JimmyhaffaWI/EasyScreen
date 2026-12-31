#pragma once
#include "native_layout.h"
#include "../classic_style.h"
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cmath>
namespace crowclassic {
using crownative::Rect;
namespace geo=crownative::classic;
constexpr unsigned black=0,white=0xFFFFFF,grey=0xB0B0B0,unlit=0x242424,amber=classicStyle::nativeAmber;
enum class Mode { Idle, Detector, Camera, Pi };
enum class Action { None, Menu, Mute, Lock, ManualPi };
struct Data {
 Mode mode=Mode::Idle;
 char info[32]="--",unit[16]="",infoTop[24]="";
 char band[40]="",state[64]="",frequency[40]="",units[16]="";
 char status[64]="",detail[64]="";
 char mute[12]="",lock[16]="";
 char direction='N';
 int strength=0,logoMake=-1,logoStyle=0,heading=-1;
 bool compass=false,jamming=false;
 bool meter=false,scanning=false,actions=false,locked=false,muted=false;
 unsigned accent=0x2A7FFF,bandColor=amber,arrowColor=amber,frequencyColor=amber,detailColor=grey;
};
inline bool activeJamming(bool telemetry,int alertId,bool disarmPending){
 return telemetry&&alertId==2&&!disarmPending;
}
inline void laserState(char* out,size_t count,bool telemetry,bool jamming,int rcv,bool muted){
 if(!telemetry)snprintf(out,count,"%s",muted?"MUTED":"LASER DETECTED");
 else if(jamming)snprintf(out,count,"JAMMING%s",muted?" - MUTED":"");
 else if(rcv>0)snprintf(out,count,"RECEIVE ONLY %ds%s",rcv,muted?" - MUTED":"");
 else snprintf(out,count,"%s%s",rcv==-1?"RECEIVE ONLY":"DISARMED",muted?" - MUTED":"");
}
inline const char* laserName(int id){
 static const char* const names[]={"Generic laser","LTI 20/20","Stalker","RIEGL","Laser Ally","Kustom","Atlanta",
 "Laveg","SL700","SCS-102","TraffiPat","Truspeed S","Stealth","TruCam","XLR","DragonEye",
 "DragonEye","PoliScan","Traffistar S350","Vitronic PoliScan"};
 return id>=0&&id<20?names[id]:nullptr;
}
inline unsigned dim(unsigned c,int p){
 return ((c>>16&255)*p/100<<16)|((c>>8&255)*p/100<<8)|((c&255)*p/100);
}
inline unsigned segment(int i){return i==0?0x3CE65A:i<=4?0xFFD700:i==5?0xFF8C00:0xFF1E14;}
inline bool hasDirection(const Data& d){
 return d.mode==Mode::Detector&&(d.direction=='F'||d.direction=='R'||d.direction=='S');
}
inline Rect panel(const Data& d){return hasDirection(d)?Rect{244,12,224,236}:Rect{156,12,312,236};}
inline Rect panelRow(const Data& d,Rect r){const auto p=panel(d);return {p.x,r.y,p.w,r.h};}
inline Rect idleBand(const Data& d){return panelRow(d,{0,22,0,82});}
inline Rect idleScan(const Data& d){return panelRow(d,{0,128,0,42});}
inline Rect idleCaption(const Data& d){return panelRow(d,{0,188,0,48});}
inline bool twoButtons(const Data& d){return d.mode!=Mode::Idle&&d.actions&&d.mute[0]&&d.lock[0];}
inline bool oneButton(const Data& d){return d.mode==Mode::Idle||(d.actions&&d.mute[0]);}
// The PI LOG button takes a free button slot; with both alert buttons up it shares the status strip.
inline Rect piButton(const Data& d){
 return twoButtons(d)?Rect{148,260,84,48}:oneButton(d)?geo::mute():geo::lockout();
}
inline Rect statusBox(const Data& d,bool pi=false){
 if(pi)return twoButtons(d)?Rect{12,260,132,48}:oneButton(d)?geo::status():Rect{12,260,336,48};
 return twoButtons(d)?geo::status():oneButton(d)?Rect{12,260,336,48}:Rect{12,260,456,48};
}
inline Action hit(const Data& d,int x,int y,bool pi=false){
 if(pi&&piButton(d).contains(x,y))return Action::ManualPi;
 if(d.mode==Mode::Idle)return geo::lockout().contains(x,y)?Action::Menu:Action::None;
 if(!d.actions)return Action::None;
 if(twoButtons(d)&&geo::lockout().contains(x,y))return Action::Lock;
 if(d.mute[0]&&(twoButtons(d)?geo::mute():geo::lockout()).contains(x,y))return Action::Mute;
 return Action::None;
}
template<class R> static void box(R& g,Rect r,unsigned color){
 g.nativeRect(r.x,r.y,r.w,r.h,color);
}
template<class R> static void text(R& g,Rect r,const char* s,unsigned color,int size=0,unsigned bg=black){
 g.nativeText(r.x,r.y,r.w,r.h,s,color,size,bg);
}
// Match the legacy detector's cardinal heading convention.
inline int headingIndex(const char* h){
 const char* names[]={"N","NNE","NE","ENE","E","ESE","SE","SSE","S","SSW","SW","WSW","W","WNW","NW","NNW"};
 for(int i=0;i<16;i++)if(!strcmp(h,names[i]))return i;
 return -1;
}
template<class R> static void compassRose(R& g,int heading){
 const int cx=78,cy=110,r=47;
 g.nativeCircle(cx,cy,r,0x666666);g.nativeCircle(cx,cy,r-2,black);
 for(int i=0;i<8;i++){
  const float a=i*0.7853981634f;
  const int x=cx+(int)lroundf(sinf(a)*39),y=cy-(int)lroundf(cosf(a)*39);
  g.nativeCircle(x,y,i%2?1:2,grey);
 }
 text(g,{cx-15,cy-r-24,30,22},"N",grey);
 if(heading>=0&&heading<16){
  const float a=heading*0.3926990817f;
  const float dx=sinf(a),dy=-cosf(a);
  const int wx=(int)lroundf(-dy*9),wy=(int)lroundf(dx*9);
  g.nativeTriangle(cx+(int)lroundf(dx*31),cy+(int)lroundf(dy*31),cx+wx,cy+wy,cx-wx,cy-wy,0xFF3030);
  g.nativeTriangle(cx-(int)lroundf(dx*24),cy-(int)lroundf(dy*24),cx+wx,cy+wy,cx-wx,cy-wy,grey);
 }
 g.nativeCircle(cx,cy,3,white);
}
template<class R> static void arrow(R& g,char dir,unsigned color){
 auto r=geo::direction();box(g,r,black);
 const int cx=r.x+r.w/2,cy=r.y+r.h/2,top=r.y+14,bot=r.bottom()-14;
 const int half=32,head=62,shaft=23;
 if(dir=='F'){
  g.nativeTriangle(cx,top,cx-half,top+head,cx+half,top+head,color);
  g.nativeRect(cx-shaft/2,top+head-1,shaft,bot-top-head+1,color);
 }else if(dir=='R'){
  g.nativeTriangle(cx,bot,cx-half,bot-head,cx+half,bot-head,color);
  g.nativeRect(cx-shaft/2,top,shaft,bot-head-top+1,color);
 }else if(dir=='S'){
  const int l=r.x+3,rr=r.right()-4;
  g.nativeTriangle(l,cy,l+30,cy-36,l+30,cy+36,color);
  g.nativeTriangle(rr,cy,rr-30,cy-36,rr-30,cy+36,color);
  g.nativeRect(l+28,cy-9,rr-l-56,18,color);
 }
}
template<class R> static void bar(R& g,Rect r,int i,unsigned color){
 const int pitch=r.w/8,skew=6,w=pitch-skew-3;
 const int x=r.x+i*pitch,y=r.y,b=r.bottom()-1;
 g.nativeTriangle(x+skew,y,x+skew+w,y,x+w,b,color);
 g.nativeTriangle(x+skew,y,x+w,b,x,b,color);
}
// Renderer only consumes a presentation snapshot; no detector commands here.
class Live {
 bool valid_=false;Mode last_=Mode::Idle;
public:
 bool piAvailable=false;char piLabel[12]="PI LOG";   // set by the screen code while a Pi is connected
 void invalidate(){valid_=false;}
 Action tap(const Data& d,int x,int y)const{return hit(d,x,y,piAvailable);}
 template<class R> void render(R& g,const Data& d,uint32_t now){
  g.beginFrame();
  if(!valid_||last_!=d.mode){
   g.reset();g.nativeRect(0,0,crownative::width,crownative::height,black);
   last_=d.mode;valid_=true;
  }
  char key[200];
  const auto info=geo::info();
  snprintf(key,sizeof key,"%u|%d|%d|%d|%s|%s|%d",d.accent,(int)d.mode,d.logoMake,d.logoStyle,d.infoTop,d.unit,d.compass);
  if(g.changed(0,key)){
   g.nativeFrame(info.x,info.y,info.w,info.h,d.mode==Mode::Idle?dim(d.accent,55):d.accent);
   if(d.logoMake>=0){
    if(!g.nativeLogo(info.x+8,info.y+28,info.w-16,info.h-56,d.logoMake,d.logoStyle))
     text(g,{info.x+7,info.y+30,info.w-14,info.h-60},d.info,white,1);
   }else if(!d.compass){
    text(g,{info.x+8,info.y+20,info.w-16,38},d.infoTop,grey);
    text(g,{info.x+8,info.bottom()-62,info.w-16,40},d.unit,white,0);
   }
   g.changed(1,"");
  }
  if(d.logoMake<0&&d.compass){
   snprintf(key,sizeof key,"%d|%s",d.heading,d.info);
   if(g.changed(1,key)){
    box(g,{info.x+8,info.y+12,info.w-16,info.h-24},black);
    compassRose(g,d.heading);
    text(g,{info.x+8,info.y+158,info.w-16,40},d.info,white,1);
    text(g,{info.x+8,info.y+202,info.w-16,20},"HEADING",grey);
   }
  }else if(d.logoMake<0&&g.changed(1,d.info))text(g,{info.x+8,info.y+68,info.w-16,94},d.info,white,2);
  const bool geometryChanged=g.changed(25,hasDirection(d)?"arrow":"wide");
  if(geometryChanged)box(g,{156,12,312,236},black);
  if(d.mode==Mode::Idle){
   snprintf(key,sizeof key,"%s|%u",d.band,d.bandColor);
   if(g.changed(3,key)||geometryChanged)text(g,idleBand(d),d.band,d.bandColor,2);
   if(g.changed(4,d.state)||geometryChanged)text(g,idleCaption(d),d.state,d.detailColor,1);
   const int phase=int(now/80%26),head=phase<14?phase:26-phase;
   const auto r=idleScan(d);const int pitch=r.w/14;
   for(int i=0;i<14;i++){
    const int distance=i>head?i-head:head-i;
    const unsigned color=!d.scanning?black:distance==0?amber:distance==1?dim(amber,55):distance==2?dim(amber,25):unlit;
    snprintf(key,sizeof key,"%u",color);
    if(g.changed(10+i,key)||geometryChanged)box(g,{r.x+i*pitch,r.y,pitch-4,r.h},color);
   }
  }else{
  snprintf(key,sizeof key,"%c|%u",d.direction,d.arrowColor);
  if((g.changed(2,key)||geometryChanged)&&hasDirection(d))arrow(g,d.direction,d.arrowColor);
  const bool noMeter=!d.meter;
  const bool meterChanged=g.changed(24,noMeter?"no meter":"meter");
  if(meterChanged) {
   box(g,panelRow(d,geo::state()),black);
   box(g,panelRow(d,geo::signal()),black);
  }
  snprintf(key,sizeof key,"%s|%u",d.band,d.bandColor);
  if(g.changed(3,key)||geometryChanged)text(g,panelRow(d,geo::band()),d.band,d.bandColor,2);
  const unsigned stateColor=d.jamming?0xFF3030:d.detailColor;
  snprintf(key,sizeof key,"%s|%u",d.state,stateColor);
  if(g.changed(4,key)||geometryChanged||meterChanged)text(g,panelRow(d,noMeter?geo::signal():geo::state()),d.state,stateColor,noMeter?1:0);
  snprintf(key,sizeof key,"%s|%u",d.frequency,d.frequencyColor);
  if(g.changed(5,key)||geometryChanged)text(g,panelRow(d,geo::frequency()),d.frequency,d.frequencyColor,2);
  snprintf(key,sizeof key,"%s|%u",d.units,d.frequencyColor);
  if(g.changed(6,key)||geometryChanged)text(g,panelRow(d,geo::units()),d.units,d.frequencyColor);
  if(d.meter){
   for(int i=0;i<8;i++){
    const unsigned color=i>=d.strength?unlit:d.locked?0x555555:d.muted?dim(segment(i),45):segment(i);
    snprintf(key,sizeof key,"%u",color);
    if(g.changed(10+i,key)||geometryChanged||meterChanged)bar(g,panelRow(d,geo::signal()),i,color);
   }
  }
  }
  const bool two=twoButtons(d),one=oneButton(d);
  snprintf(key,sizeof key,"%d%d%d|%s|%s|%s|%s|%u|%u|%s",one,two,d.jamming,d.status,d.detail,d.mute,d.lock,d.accent,d.detailColor,piAvailable?piLabel:"");
  if(g.changed(7,key)){
   g.nativeRect(0,254,480,2,unlit);
   g.nativeRect(0,258,480,62,black);
   const auto status=statusBox(d,piAvailable);
   text(g,{status.x,status.y,status.w,24},d.status,white,0);
   text(g,{status.x,status.y+24,status.w,24},d.detail,d.detailColor,0);
   if(piAvailable)text(g,piButton(d),piLabel,white,0,0x303030);
   if(d.mode==Mode::Idle)text(g,geo::lockout(),"MENU",white,0,dim(d.accent,45));
   else if(one){
    text(g,two?geo::mute():geo::lockout(),d.mute,d.jamming?white:black,0,d.jamming?0xD02020:amber);
    if(two)text(g,geo::lockout(),d.lock,white,0,0x303030);
   }
  }
  g.endFrame();
 }
};
}

