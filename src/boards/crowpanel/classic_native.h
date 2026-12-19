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
enum class Action { None, Menu, Mute, Lock };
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
inline bool twoButtons(const Data& d){return d.mode!=Mode::Idle&&d.actions&&d.mute[0]&&d.lock[0];}
inline bool oneButton(const Data& d){return d.mode==Mode::Idle||(d.actions&&d.mute[0]);}
inline Rect statusBox(const Data& d){
 return twoButtons(d)?geo::status():oneButton(d)?Rect{12,260,336,48}:Rect{12,260,456,48};
}
inline Action hit(const Data& d,int x,int y){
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
template<class R> static void bar(R& g,int i,unsigned color){
 auto r=geo::signal();const int pitch=28,skew=6,w=19;
 const int x=r.x+i*pitch,y=r.y,b=r.bottom()-1;
 g.nativeTriangle(x+skew,y,x+skew+w,y,x+w,b,color);
 g.nativeTriangle(x+skew,y,x+w,b,x,b,color);
}
// Renderer only consumes a presentation snapshot; no detector commands here.
class Live {
 bool valid_=false;Mode last_=Mode::Idle;
public:
 void invalidate(){valid_=false;}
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
  snprintf(key,sizeof key,"%c|%u",d.direction,d.arrowColor);
  if(g.changed(2,key))arrow(g,d.direction,d.arrowColor);
  snprintf(key,sizeof key,"%s|%u",d.band,d.bandColor);
  if(g.changed(3,key))text(g,geo::band(),d.band,d.bandColor,2);
  const unsigned stateColor=d.jamming?0xFF3030:d.detailColor;
  snprintf(key,sizeof key,"%s|%u",d.state,stateColor);
  if(g.changed(4,key))text(g,geo::state(),d.state,stateColor);
  snprintf(key,sizeof key,"%s|%u",d.frequency,d.frequencyColor);
  if(g.changed(5,key))text(g,geo::frequency(),d.frequency,d.frequencyColor,2);
  snprintf(key,sizeof key,"%s|%u",d.units,d.frequencyColor);
  if(g.changed(6,key))text(g,geo::units(),d.units,d.frequencyColor);
  if(d.mode==Mode::Idle&&d.scanning){
   const int phase=int(now/80%14),head=phase<8?phase:14-phase;
   for(int i=0;i<8;i++){
    const int distance=i>head?i-head:head-i;
    const unsigned color=distance==0?amber:distance==1?dim(amber,45):unlit;
    snprintf(key,sizeof key,"%u",color);if(g.changed(10+i,key))bar(g,i,color);
   }
  }else if(d.meter){
   for(int i=0;i<8;i++){
    const unsigned color=i>=d.strength?unlit:d.locked?0x555555:d.muted?dim(segment(i),45):segment(i);
    snprintf(key,sizeof key,"%u",color);if(g.changed(10+i,key))bar(g,i,color);
   }
  }else{
   if(g.changed(18,"no meter"))box(g,geo::signal(),black);
   for(int i=0;i<8;i++)g.changed(10+i,"");
  }
  if(d.scanning||d.meter)g.changed(18,"meter");
  const bool two=twoButtons(d),one=oneButton(d);
  snprintf(key,sizeof key,"%d%d%d|%s|%s|%s|%s|%u|%u",one,two,d.jamming,d.status,d.detail,d.mute,d.lock,d.accent,d.detailColor);
  if(g.changed(7,key)){
   g.nativeRect(0,254,480,2,unlit);
   g.nativeRect(0,258,480,62,black);
   const auto status=statusBox(d);
   text(g,{status.x,status.y,status.w,24},d.status,white,0);
   text(g,{status.x,status.y+24,status.w,24},d.detail,d.detailColor,0);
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
