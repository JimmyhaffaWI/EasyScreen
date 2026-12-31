#pragma once
// Native CrowPanel Horizon composition. LilyGO is the visual reference;
// all geometry below is physical 480x320, with no legacy canvas scaling.
#include "native_layout.h"
#include <cstdint>
#include "../horizon_style.h"
#include <cstdio>
#include <cstring>
#include <cmath>

namespace crowhorizon {
using crownative::Rect;
constexpr unsigned ink=0xF0F6FF, grey=0xAAB2BA, green=0x7CF1B8, amber=0xFFB45C;
constexpr unsigned cardColor=0x07101B, footerColor=0x080E18;
static const char* const sceneNames[]={"Twilight","Desert","Forest","Midnight"};
enum class Mode { Idle, Radar, Laser, Camera, Pi };
enum class Action { None, Menu, Mute, Lock, ManualPi };
struct Data {
 Mode mode=Mode::Idle;
 unsigned scene=0;
 char clock[20]="", voltage[16]="", speed[12]="--", unit[8]="MPH", heading[12]="";
 char detector[24]="--", detectorState[24]="Searching", phone[24]="None", phoneState[24]="Not linked";
 char status[64]="Looking for detector", sensitivity[20]="SCAN", gps[16]="NO FIX";
 bool linked=false, phoneLinked=false, gpsActive=false;
 bool piAvailable=false, piPolice=false, multi=false;
 char piStatus[20]="+PI"; unsigned piColor=0x8FB6FF;
 char title[40]="RADAR ALERT", band[24]="", detail[64]="", secondary[48]="";
 char mute[16]="", lock[16]="", direction='N';
 int strength=0;
 bool meter=true, muted=false, locked=false, actions=false;
};
constexpr Rect clockBox(){return {12,6,190,34};}
constexpr Rect voltageBox(){return {328,6,140,34};}
constexpr Rect detectorCard(){return {12,88,128,112};}
constexpr Rect phoneCard(){return {340,88,128,112};}
constexpr Rect speedBox(){return {150,50,180,158};}
constexpr Rect pill(){return {12,216,456,40};}
constexpr Rect idlePi(){return {332,216,136,40};}
constexpr Rect idlePill(bool pi){return pi?Rect{12,216,308,40}:pill();}
constexpr Rect alertPi(){return {332,262,136,48};}
constexpr Rect footer(){return {12,262,456,48};}
constexpr Rect menu(){return {380,262,88,48};}
constexpr Rect alertPanel(){return {12,46,456,208};}
constexpr Rect alertTitle(){return {26,56,290,34};}
constexpr Rect alertSpeed(){return {336,54,116,46};}
constexpr Rect alertBand(){return {26,94,262,72};}
constexpr Rect alertDetail(){return {26,168,262,26};}
constexpr Rect badge(){return {322,106,120,102};}
constexpr Rect signal(){return {26,222,428,20};}
constexpr Rect mute(bool lock){return lock?Rect{12,262,222,48}:footer();}
constexpr Rect lock(){return {246,262,222,48};}
inline bool actionable(const Data& d){return d.mode!=Mode::Idle&&d.actions&&d.mute[0]&&!d.multi;}
inline bool lockable(const Data& d){return actionable(d)&&d.lock[0];}
inline bool piUsable(unsigned link,unsigned down){return link==1&&down==0;}
inline bool showPi(const Data& d){return d.piAvailable&&!d.multi&&(d.mode==Mode::Idle||d.mode==Mode::Pi);}
inline Rect piButton(const Data& d){return d.mode==Mode::Idle?idlePi():alertPi();}
inline Rect mute(const Data& d){return !showPi(d)?mute(lockable(d)):lockable(d)?Rect{12,262,148,48}:Rect{12,262,308,48};}
inline Rect lock(const Data& d){return showPi(d)?Rect{172,262,148,48}:lock();}
inline Action hit(const Data& d,int x,int y){
 if(showPi(d)&&piButton(d).contains(x,y))return Action::ManualPi;
 if(d.mode==Mode::Idle)return menu().contains(x,y)?Action::Menu:Action::None;
 if(!actionable(d))return Action::None;
 if(lockable(d)&&lock(d).contains(x,y))return Action::Lock;
 if(mute(d).contains(x,y))return Action::Mute;
 return Action::None;
}
inline unsigned mix(unsigned a,unsigned b,float t){
 if(t<=0)return a;
 if(t>=1)return b;
 unsigned c=0;
 for(int k=0;k<3;k++){int v=(a>>(k*8))&255,w=(b>>(k*8))&255;c|=unsigned(v+int((w-v)*t))<<(k*8);}
 return c;
}
inline float ridge(const int16_t* points,int n,float x){
 for(int i=1;i<n;i++)if(x<=points[2*i]){
  float t=(x-points[2*i-2])/float(points[2*i]-points[2*i-2]);
  return points[2*i-1]+(points[2*i+1]-points[2*i-1])*t;
 }
 return points[2*n-1];
}
// Sample the shared Horizon art at its native 480x320 design size.
// The near ridge uses the same control points as the LilyGO reference.
inline float nearRidge(int x){
 static float table[480];
 static bool initialized=false;
 if(!initialized){
  for(int i=0;i<480;i++){
   const float target=i+0.5f;float lo=0,hi=1;
   for(int j=0;j<14;j++){
    float t=(lo+hi)*.5f,u=1-t;
    float xx=target<=211?2*u*t*115+t*t*211:u*u*211+2*u*t*307+t*t*480;
    if(xx<target)lo=t;else hi=t;
   }
   float t=(lo+hi)*.5f,u=1-t;
   table[i]=target<=211?u*u*218+2*u*t*170+t*t*204:u*u*204+2*u*t*238+t*t*194;
  }
  initialized=true;
 }
 return table[x<0?0:x>=480?479:x];
}
inline unsigned scenePixel(unsigned scene,bool road,int x,int y){
 const auto& e=HZ_ENV[scene&3];float fx=x+.5f,fy=y+.5f;
 unsigned c=mix(e[0],e[1],fy/320);
 if((fx-360)*(fx-360)+(fy-99)*(fy-99)<=35*35)c=mix(c,e[3],.12f);
 if(fy>=ridge(HZ_FAR,8,fx))c=mix(c,e[2],.12f);
 if(fy>=ridge(HZ_MID,7,fx))c=mix(c,e[0],.5f);
 if(fy>=nearRidge(x))c=e[0];
 if(road&&fy>=199){
  float u=(fy-199)/121, l=226+(91-226)*u,r=254+(389-254)*u;
  if(fx>=l&&fx<=r)c=mix(c,mix(e[2],0x050912,u),.08f+.82f*u);
  if(fabsf(fx-240)<=1.2f&&((fy>=205&&fy<=217)||(fy>=230&&fy<=247)||(fy>=264&&fy<=290)))c=mix(c,e[3],.18f);
 }
 return c;
}
struct Colors {unsigned accent,panel,disc,sub,off;};
inline Colors colors(const Data& d){
 if(d.muted||d.locked)return {0x9AA3AD,0x1C2026,0x2A3038,0xB8C0C8,0x30353C};
 if(d.mode==Mode::Laser)return {0xFF6B6B,0x2A1616,0x401E1E,0xF6C9C9,0x3D3932};
 if(d.mode==Mode::Pi)return {0x8FB6FF,0x152337,0x1C3350,0xD5E8FF,0x30353C};
 return {amber,0x271B1A,0x3D2317,0xF4D6B9,0x3D3932};
}
// Renderer contract: horizonScene restores just the requested native area;
// horizonPanel is rounded with optional border; horizonText draws transparently.
template<class R> void scene(R& g,Rect r,const Data& d){g.horizonScene(r.x,r.y,r.w,r.h,d.scene&3,d.mode==Mode::Idle);}
template<class R> void panel(R& g,Rect r,unsigned c,int radius=12,unsigned border=0){
 g.horizonPanel(r.x,r.y,r.w,r.h,radius,c,border);
}
template<class R> void label(R& g,Rect r,const char* s,unsigned c,int size=0){
 g.horizonText(r.x,r.y,r.w,r.h,s,c,size);
}
template<class R> void box(R& g,Rect r,unsigned c){g.nativeRect(r.x,r.y,r.w,r.h,c);}
template<class R> void card(R& g,Rect r,const char* title,const char* value,const char* state,bool active,unsigned accent){
 panel(g,r,cardColor);
 label(g,{r.x+6,r.y+8,r.w-12,25},title,accent);
 label(g,{r.x+6,r.y+38,r.w-12,35},value,ink,1);
 g.nativeCircle(r.x+12,r.y+91,4,active?green:grey);
 label(g,{r.x+22,r.y+77,r.w-28,28},state,active?green:grey);
}
template<class R> void direction(R& g,char dir,Colors c){
 const int cx=382,cy=157;
 g.nativeCircle(cx,cy,48,c.accent);g.nativeCircle(cx,cy,46,c.disc);
 if(dir=='F'){
  g.nativeTriangle(cx,cy-32,cx-29,cy-2,cx+29,cy-2,c.accent);
  box(g,{cx-14,cy-2,28,25},c.accent);
 }else if(dir=='R'){
  g.nativeTriangle(cx,cy+32,cx-29,cy+2,cx+29,cy+2,c.accent);
  box(g,{cx-14,cy-23,28,25},c.accent);
 }else if(dir=='S'){
  g.nativeTriangle(cx-35,cy,cx-12,cy-21,cx-12,cy+21,c.accent);
  g.nativeTriangle(cx+35,cy,cx+12,cy-21,cx+12,cy+21,c.accent);
  box(g,{cx-12,cy-7,24,14},c.accent);
 }else{
  g.nativeCircle(cx,cy,14,c.accent);g.nativeCircle(cx,cy,11,c.disc);g.nativeCircle(cx,cy,5,c.accent);
 }
}
class Live {
 bool valid_=false;
 Mode previous_=Mode::Idle;
 bool lastPi_=false;
 unsigned lastScene_=0,lastAccent_=0;
public:
 void invalidate(){valid_=false;}
 template<class R> void render(R& g,const Data& d){
  const unsigned accent=HZ_ENV[d.scene&3][3];
  const Colors c=colors(d);
  const bool full=!valid_||previous_!=d.mode||lastScene_!=(d.scene&3)||lastAccent_!=c.accent||lastPi_!=showPi(d);
  g.beginFrame();
  if(full){
   g.reset();scene(g,{0,0,480,320},d);
   if(d.mode!=Mode::Idle)panel(g,alertPanel(),c.panel,18,c.accent);
   valid_=true;previous_=d.mode;lastScene_=d.scene&3;lastAccent_=c.accent;lastPi_=showPi(d);
  }
  char key[256];bool footerChanged=false;
  snprintf(key,sizeof key,"%s|%s",d.clock,d.voltage);
  if(g.changed(0,key)){
   scene(g,clockBox(),d);scene(g,voltageBox(),d);
   label(g,clockBox(),d.clock,ink);label(g,voltageBox(),d.voltage,ink);
  }
  if(d.mode==Mode::Idle){
   snprintf(key,sizeof key,"%s|%s|%s",d.speed,d.unit,d.heading);
   if(g.changed(1,key)){
    scene(g,speedBox(),d);
    label(g,{150,50,180,30},d.heading,accent);
    label(g,{150,82,180,92},d.speed,ink,3);
    label(g,{150,178,180,30},d.unit,accent,1);
   }
   snprintf(key,sizeof key,"%s|%s|%d",d.detector,d.detectorState,d.linked);
   if(g.changed(2,key))card(g,detectorCard(),"DETECTOR",d.detector,d.detectorState,d.linked,accent);
   snprintf(key,sizeof key,"%s|%s|%d",d.phone,d.phoneState,d.phoneLinked);
   if(g.changed(3,key))card(g,phoneCard(),"PHONE",d.phone,d.phoneState,d.phoneLinked,accent);
   snprintf(key,sizeof key,"%s|%d",d.status,d.linked);
   if(g.changed(4,key)){const auto r=idlePill(showPi(d));panel(g,r,cardColor,18);label(g,{r.x+8,r.y+4,r.w-16,r.h-8},d.status,d.linked?green:amber);}
   snprintf(key,sizeof key,"%s|%s|%s|%d|%d|%d",d.detectorState,d.sensitivity,d.gps,d.linked,d.phoneLinked,d.gpsActive);
   if(g.changed(5,key)){
    panel(g,footer(),footerColor);
    const char* titles[]={"RADAR","PHONE","GPS","MODE","MENU"};
    const char* values[]={d.linked?"LINKED":d.detectorState,d.phoneLinked?"LINKED":"NONE",d.gps,d.sensitivity,"SETTINGS"};
    for(int i=0;i<5;i++){
     const int x=12+i*92;
     if(i)box(g,{x,270,1,32},0x1E2634);
     const int w=i==4?88:90;
     label(g,{x+2,264,w-2,21},titles[i],ink);
     label(g,{x+2,285,w-2,23},values[i],accent);
    }
   }
  }else{
   snprintf(key,sizeof key,"%s|%s|%s",d.title,d.speed,d.unit);
   if(g.changed(6,key)){
    box(g,alertTitle(),c.panel);box(g,alertSpeed(),c.panel);
    label(g,alertTitle(),d.title,c.accent,1);
    label(g,{336,54,116,28},d.speed,ink,1);
    label(g,{336,82,116,22},d.unit,c.sub);
   }
   snprintf(key,sizeof key,"%s|%s",d.band,d.detail);
   if(g.changed(7,key)){
    box(g,alertBand(),c.panel);box(g,alertDetail(),c.panel);
    label(g,alertBand(),d.band,c.accent,3);
    label(g,alertDetail(),d.detail,c.sub,1);
   }
   snprintf(key,sizeof key,"%c|%d",d.direction,int(d.mode));
   if(g.changed(8,key)){
    box(g,badge(),c.panel);
    if(d.mode==Mode::Pi){g.nativeCircle(382,157,48,c.accent);g.nativeCircle(382,157,46,c.disc);label(g,{338,132,88,50},"PI",c.accent,2);}
    else direction(g,d.direction,c);
   }
   snprintf(key,sizeof key,"%d|%d",d.meter,d.strength);
   if(g.changed(9,key)){
    box(g,signal(),c.panel);
    if(d.meter)for(int i=0;i<8;i++)box(g,{26+i*54,222,50,20},i<d.strength?c.accent:c.off);
   }
   snprintf(key,sizeof key,"%d|%d|%s|%s|%s|%s|%s|%u",d.actions,d.multi,d.mute,d.lock,d.secondary,d.detectorState,d.piStatus,d.piColor);
   if(g.changed(10,key)){
    footerChanged=true;
    scene(g,footer(),d);
    if(actionable(d)){
     panel(g,mute(d),footerColor,12);label(g,mute(d),d.mute,c.accent,1);
     if(lockable(d)){panel(g,lock(d),footerColor,12);label(g,lock(d),d.lock,ink,1);}
    }else{const auto r=showPi(d)?Rect{12,262,308,48}:footer();panel(g,r,footerColor,12);label(g,r,d.secondary[0]?d.secondary:d.detectorState,c.sub);}
   }
  }
  if(showPi(d)){
   snprintf(key,sizeof key,"%s|%u",d.piStatus,d.piColor);
   const bool changed=g.changed(11,key);
   // Alert footer may have been restored after action/state changes.
   if(changed|| (d.mode!=Mode::Idle&&footerChanged)){
    const auto r=piButton(d);panel(g,r,footerColor,12,d.piColor);label(g,{r.x+5,r.y+4,r.w-10,r.h-8},d.piStatus,d.piColor,1);
   }
  }
  g.endFrame();
 }
};
}
