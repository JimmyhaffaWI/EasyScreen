#pragma once
// EasyScreen Uniden look (formerly Vortex), preserving Vortex Radar attribution.
// LilyGO is the feature reference; the geometry below targets CrowPanel directly.
#include "classic_native.h"
namespace crowuniden {
using crownative::Rect;
using crowclassic::Mode;
using crowclassic::Action;
using crowclassic::box;
using crowclassic::text;
using crowclassic::dim;
constexpr unsigned black=0,white=0xFFFFFF,grey=0xA8A8A8,amber=0xFFB000,unlit=0x242424;
struct Secondary {
 char direction='N',band[24]="",frequency[16]="";
 int strength=0;
 bool locked=false,muted=false,meter=false;
};
struct Data : crowclassic::Data {
 char clock[20]="",phoneStatus[24]="Phone",piStatus[20]="+PI";
 unsigned piColor=0x448AFF;
 bool radarConnected=false,phoneConnected=false,piAvailable=false,piPolice=false;
 Secondary secondary[3]{};
 int rows=0,more=0;
 bool demoMenu=false,hideInfo=false,muteEnabled=true,v1=false,bogeyVisible=false;
 uint8_t bogey=0;
};
constexpr Rect header(){return {12,6,456,48};}
constexpr Rect menu(){return {382,6,86,48};}
constexpr Rect piButton(){return {332,260,136,48};}
constexpr Rect info(){return {12,84,208,208};}
constexpr Rect idleArea(bool wide){return wide?Rect{12,68,456,240}:Rect{232,68,236,240};}
constexpr Rect mute(bool lock){return lock?Rect{12,260,222,48}:Rect{12,260,456,48};}
constexpr Rect lock(){return {246,260,222,48};}
inline bool hasArrow(const Data& d){return d.mode==Mode::Detector&&(d.direction=='F'||d.direction=='R'||d.direction=='S');}
inline bool actionable(const Data& d){return d.mode!=Mode::Idle&&d.actions&&d.mute[0]&&d.rows==0;}
inline bool lockable(const Data& d){return actionable(d)&&d.lock[0];}
inline bool showMenu(const Data& d){return d.mode==Mode::Idle||d.demoMenu;}
// Manual logging is independent of a detector command but not offered in the
// read-only combined-alert layout. A degraded or stale Pi never gets a target.
inline bool piUsable(unsigned link,unsigned down){return link==1&&down==0;}
inline bool showPi(const Data& d){return d.piAvailable&&d.rows==0&&(d.mode==Mode::Idle||d.mode==Mode::Pi);}
inline Rect mute(const Data& d){
 return !showPi(d)?mute(lockable(d)):lockable(d)?Rect{12,260,148,48}:Rect{12,260,308,48};
}
inline Rect lock(const Data& d){return showPi(d)?Rect{172,260,148,48}:lock();}
inline int bodyBottom(const Data& d){return actionable(d)||showPi(d)?248:d.v1&&d.rows?230:300-d.rows*32;}
inline Rect idleArea(const Data& d){
 auto r=idleArea(d.hideInfo);
 if(showPi(d))r.h=180;
 return r;
}
constexpr unsigned v1Red=0xFF2A1E;
constexpr Rect v1Card(int i){return {12+i*154,240,148,68};}
inline uint8_t bogeyImage(uint16_t images,uint32_t now){return uint8_t((now/160)%2?images>>8:images);}
inline bool sensitivityHold(int x,int y,uint32_t started,uint32_t now){return x>=12&&x<468&&y>=68&&y<308&&now-started>=650;}
inline bool sensitivityHold(const Data& d,int x,int y,uint32_t started,uint32_t now){return !(showPi(d)&&piButton().contains(x,y))&&sensitivityHold(x,y,started,now);}
inline const char* muteState(int v){
 switch(v){case 2:return "MUTED";case 3:return "MUTE MEMORY";case 4:return "AUTO MUTE MEMORY";case 5:return "BLOCKED";case 6:return "QUIET RIDE";default:return "";}
}
// Only smooth the visual lock status. Actual commands always use current telemetry.
class LockMemory {
 struct Entry {int band=-1,khz=0;uint32_t since=0;bool opening=false;};
 Entry entries_[8]{};unsigned next_=0;
 Entry* find(int band,int khz){
  for(auto& e:entries_)if(e.band==band&&abs(e.khz-khz)<2500)return &e;
  return nullptr;
 }
public:
 void reset(){for(auto& e:entries_)e=Entry{};next_=0;}
 void forget(int band,int khz){auto* e=find(band,khz);if(e)*e=Entry{};}
 bool observe(int band,int khz,int muteVal,uint32_t now){
  auto* e=find(band,khz);
  if(muteVal==3||muteVal==4){
   if(!e)e=&entries_[next_++%8];
   e->band=band;e->khz=khz;e->opening=false;return true;
  }
  if(e&&muteVal==1){
   if(!e->opening){e->opening=true;e->since=now;}
   if(now-e->since<1200)return true;
   *e=Entry{};
  }
  return false;
 }
};
// Stable V1 secondary slots by band and frequency; unused slots stay empty.
struct SignalKey {int band=-1,khz=0;SignalKey()=default;SignalKey(int b,int f):band(b),khz(f){}};
class StableSlots {
 SignalKey keys_[3]{};
public:
 void reset(){for(auto& k:keys_)k=SignalKey{};}
 void assign(const SignalKey* incoming,int n,int (&out)[3]){
  bool used[8]={};if(n>8)n=8;
  for(int i=0;i<3;i++){
   out[i]=-1;
   if(keys_[i].band<0)continue;
   for(int j=0;j<n;j++){
    if(!used[j]&&incoming[j].band==keys_[i].band&&abs(incoming[j].khz-keys_[i].khz)<=5000){
     out[i]=j;used[j]=true;keys_[i]=incoming[j];break;
    }
   }
   if(out[i]<0)keys_[i]=SignalKey{};
  }
  for(int j=0;j<n;j++)if(!used[j])for(int i=0;i<3;i++)if(out[i]<0){
   out[i]=j;keys_[i]=incoming[j];break;
  }
 }
};
template<class R> void bogeyDigit(R& g,Rect r,uint8_t bits,unsigned color){
 box(g,r,black);
 const int t=r.w/7,gap=2,dw=r.w-t-gap*2,vh=(r.h-3*t)/2;
 const int x=r.x,y=r.y;
 const Rect segs[]={{x+t,y,dw-2*t,t},{x+dw-t,y+t+gap,t,vh-gap},
 {x+dw-t,y+r.h/2+t/2+gap,t,vh-gap},{x+t,y+r.h-t,dw-2*t,t},
 {x,y+r.h/2+t/2+gap,t,vh-gap},{x,y+t+gap,t,vh-gap},
 {x+t,y+(r.h-t)/2,dw-2*t,t},{r.right()-t,r.bottom()-t,t,t}};
 for(int i=0;i<8;i++)box(g,segs[i],bits&(1<<i)?color:0x241010);
}
inline Rect panel(const Data& d){return hasArrow(d)?Rect{150,66,318,bodyBottom(d)-66}:Rect{12,66,456,bodyBottom(d)-66};}
inline Rect arrowBox(const Data& d){return {12,66,126,bodyBottom(d)-66};}
inline Rect row(int i,int n){return {12,308-n*32+i*32,456,28};}
inline Action hit(const Data& d,int x,int y){
 if(showMenu(d)&&menu().contains(x,y))return Action::Menu;
 if(showPi(d)&&piButton().contains(x,y))return Action::ManualPi;
 if(!actionable(d))return Action::None;
 if(lockable(d)&&lock(d).contains(x,y))return Action::Lock;
 if(d.muteEnabled&&mute(d).contains(x,y))return Action::Mute;
 return Action::None;
}
template<class R> void drawArrow(R& g,Rect r,char dir,unsigned color){
 box(g,r,black);
 const int cx=r.x+r.w/2,cy=r.y+r.h/2,t=r.y+3,b=r.bottom()-4;
 const int hw=r.w*42/100,head=(b-t)*40/100,shaft=r.w*23/100;
 if(dir=='F'){
  g.nativeTriangle(cx,t,cx-hw,t+head,cx+hw,t+head,color);
  g.nativeRect(cx-shaft/2,t+head-1,shaft,b-t-head+2,color);
 }else if(dir=='R'){
  g.nativeTriangle(cx,b,cx-hw,b-head,cx+hw,b-head,color);
  g.nativeRect(cx-shaft/2,t,shaft,b-head-t+1,color);
 }else if(dir=='S'){
  const int l=r.x+3,rr=r.right()-4,h=r.w*26/100,headW=r.w*30/100;
  g.nativeTriangle(l,cy,l+headW,cy-h,l+headW,cy+h,color);
  g.nativeTriangle(rr,cy,rr-headW,cy-h,rr-headW,cy+h,color);
  g.nativeRect(l+headW-1,cy-9,rr-l-2*headW+2,18,color);
 }
}
inline unsigned strengthColor(int i,bool locked,bool muted){
 return locked?0x555555:muted?dim(crowclassic::segment(i),45):crowclassic::segment(i);
}
template<class R> void meter(R& g,Rect r,int strength,bool locked,bool muted){
 const int pitch=r.w/8;
 for(int i=0;i<8;i++)box(g,{r.x+i*pitch,r.y,pitch-3,r.h},i<strength?strengthColor(i,locked,muted):unlit);
}
template<class R> void headerBar(R& g,const Data& d){
 box(g,header(),black);
 g.nativeCircle(20,21,5,d.radarConnected?0x3CE65A:grey);
 text(g,{30,6,128,30},d.status,d.radarConnected?white:grey);
 text(g,{160,6,108,30},d.clock,d.accent);
 const unsigned phone=d.phoneConnected?0x448AFF:grey;
 // Small outlined handset and label, matched to the Uniden reference.
 box(g,{276,12,12,18},phone);box(g,{278,14,8,12},black);box(g,{280,27,4,1},black);
 text(g,{290,6,84,30},d.phoneStatus,phone);
 text(g,{12,33,362,21},d.detail,grey);
 if(showMenu(d)){
  const auto r=menu();g.nativeFrame(r.x,r.y,r.w,r.h,d.accent);
  // Three rows of square bullets + bars make the original menu icon.
  for(int i=0;i<3;i++){
   box(g,{r.x+29,r.y+11+i*9,7,7},white);
   box(g,{r.x+39,r.y+11+i*9,18,7},white);
  }
 }
}
template<class R> void drawPiButton(R& g,const Data& d){
 const auto r=piButton();
 g.nativeFrame(r.x,r.y,r.w,r.h,d.piColor);
 text(g,{r.x+8,r.y+5,r.w-16,r.h-10},d.piStatus,d.piColor,0);
}
class Live {
 bool valid_=false;
 int shape_=-1;
public:
 void invalidate(){valid_=false;}
 template<class R> void render(R& g,const Data& d,uint32_t now){
  const int shape=int(d.mode==Mode::Idle&&d.scanning)*16384+int(showPi(d))*8192+int(!d.frequency[0])*4096+int(d.meter)*2048+int(d.v1)*1024+int(d.bogeyVisible)*512+int(d.mode)*128+int(hasArrow(d))*64+int(actionable(d))*32+int(lockable(d))*16+d.rows*2+int(d.hideInfo);
  g.beginFrame();
  if(!valid_||shape_!=shape){
   g.reset();box(g,{0,0,480,320},black);shape_=shape;valid_=true;
  }
  char key[256];
  snprintf(key,sizeof key,"%s|%s|%s|%s|%u|%d|%d|%d",d.status,d.detail,d.clock,d.phoneStatus,d.accent,showMenu(d),d.radarConnected,d.phoneConnected);
  if(g.changed(0,key))headerBar(g,d);
  if(showPi(d)){
   snprintf(key,sizeof key,"%s|%u",d.piStatus,d.piColor);
   if(g.changed(25,key))drawPiButton(g,d);
  }
  if(d.mode==Mode::Idle){
   const auto a=idleArea(d);
   if(d.bogeyVisible){
    snprintf(key,sizeof key,"%u|%u",d.bogey,d.accent);
    if(g.changed(24,key))bogeyDigit(g,{181,80,118,156},d.bogey,d.accent);
    if(g.changed(4,d.state))text(g,showPi(d)?Rect{12,238,456,22}:Rect{12,248,456,52},d.state,grey,1);
   }else{
   if(!d.hideInfo){
    const auto i=info();
    snprintf(key,sizeof key,"%u|%s|%s|%d|%d",d.accent,d.infoTop,d.unit,d.logoMake,d.logoStyle);
    if(g.changed(1,key)){
     g.nativeFrame(i.x,i.y,i.w,i.h,d.accent);
     if(d.logoMake<0){
      text(g,{i.x+10,i.y+10,i.w-20,34},d.infoTop,d.accent,1);
      text(g,{i.x+10,i.bottom()-43,i.w-20,34},d.unit,d.accent,1);
     }
     g.changed(2,"");
    }
    if(g.changed(2,d.info)){
     if(d.logoMake>=0){
      box(g,{i.x+10,i.y+10,i.w-20,i.h-20},black);
      if(!g.nativeLogo(i.x+10,i.y+10,i.w-20,i.h-20,d.logoMake,d.logoStyle))
       text(g,{i.x+10,i.y+10,i.w-20,i.h-20},d.info,white,1);
     }else{
      text(g,{i.x+10,i.y+(d.infoTop[0]?44:18),i.w-20,d.infoTop[0]?i.h-90:i.h-64},d.info,white,3);
     }
    }
   }
   snprintf(key,sizeof key,"%s|%u|%d",d.band,d.bandColor,d.scanning);
   if(g.changed(3,key))text(g,{a.x,d.scanning?a.y+(showPi(d)?8:24):a.y+(a.h-88)/2,a.w,d.scanning?78:88},d.band,d.bandColor,2);
   const int phase=int(now/70%26),head=phase<14?phase:26-phase,dir=phase<14?1:-1;
   const int pitch=a.w/14;
   if(d.scanning)for(int i=0;i<14;i++){
    const int behind=(head-i)*dir;
    const unsigned c=!d.scanning?black:behind==0?d.accent:behind==1?dim(d.accent,65):behind==2?dim(d.accent,38):behind==3?dim(d.accent,20):unlit;
    snprintf(key,sizeof key,"%u",c);
    if(g.changed(10+i,key))box(g,{a.x+i*pitch+2,a.y+(showPi(d)?94:118),pitch-3,34},c);
   }
   if(g.changed(4,d.state))text(g,{a.x,a.y+(showPi(d)?139:174),a.w,showPi(d)?38:52},d.state,grey,1);
   }
  }else{
   const auto p=panel(d);
   const int stateH=d.meter?26:36,barH=d.meter?26:0,unitH=d.units[0]?22:0;
   const int bandH=!d.frequency[0]?p.h-stateH-barH-5:p.h*34/100;
   const int bandW=d.bogeyVisible?p.w-64:p.w;
   const int freqY=p.y+bandH+stateH,freqH=p.bottom()-freqY-barH-unitH-5;
   if(hasArrow(d)){
    snprintf(key,sizeof key,"%c|%u",d.direction,d.arrowColor);
    if(g.changed(1,key))drawArrow(g,arrowBox(d),d.direction,d.arrowColor);
   }
   snprintf(key,sizeof key,"%s|%u",d.band,d.bandColor);
   if(g.changed(2,key))text(g,{p.x,p.y,bandW,bandH},d.band,d.bandColor,2);
   if(d.bogeyVisible){snprintf(key,sizeof key,"%u|%u",d.bogey,d.accent);if(g.changed(24,key))bogeyDigit(g,{p.right()-60,p.y,60,bandH>98?98:bandH},d.bogey,d.accent);}
   snprintf(key,sizeof key,"%s|%d|%u",d.state,d.jamming,d.detailColor);
   if(g.changed(3,key))text(g,{p.x,p.y+bandH,p.w,stateH},d.state,d.jamming?0xFF3030:d.detailColor,0);
   snprintf(key,sizeof key,"%s|%s|%u|%d",d.frequency,d.units,d.frequencyColor,d.meter);
   if(g.changed(4,key)){
    if(freqY<p.bottom())box(g,{p.x,freqY,p.w,p.bottom()-freqY},black);
    if(freqH>0&&d.frequency[0])text(g,{p.x,freqY,p.w,freqH},d.frequency,d.frequencyColor,2);
    if(unitH)text(g,{p.x,freqY+freqH,p.w,unitH},d.units,d.frequencyColor);
    g.changed(5,"");
   }
   if(d.meter){
    snprintf(key,sizeof key,"%d|%d|%d",d.strength,d.locked,d.muted);
    if(g.changed(5,key)){
     const Rect bar={p.x,p.bottom()-barH,p.w,barH};
     if(d.mode==Mode::Pi){
      const int pitch=bar.w/8;
      for(int i=0;i<8;i++)box(g,{bar.x+i*pitch,bar.y,pitch-3,bar.h},i<d.strength?d.bandColor:unlit);
     }else meter(g,bar,d.strength,d.locked,d.muted);
    }
   }
   for(int i=0;i<d.rows;i++){
    const auto& a=d.secondary[i];const auto r=d.v1?v1Card(i):row(i,d.rows);
    snprintf(key,sizeof key,"%c|%s|%s|%d|%d|%d|%d|%d",a.direction,a.band,a.frequency,a.strength,a.locked,a.muted,a.meter,i==d.rows-1?d.more:0);
    if(g.changed(6+i,key)){
     box(g,r,0x151515);
     if(d.v1){
      char info[56];snprintf(info,sizeof info,"%s%s%s",a.band,a.frequency[0]?" ":"",a.frequency);
      text(g,{r.x,r.y,r.w,30},info,a.muted?grey:d.accent,0,0x151515);
      if(a.meter)meter(g,{r.x+8,r.y+34,r.w-16,15},a.strength,a.locked,a.muted);
      if(i==2&&d.more){char more[12];snprintf(more,sizeof more,"+%d",d.more);text(g,{r.x,r.y+50,r.w,18},more,grey,0,0x151515);}
      continue;
     }
     char dir[2]={a.direction=='F'?'^':a.direction=='R'?'v':a.direction=='S'?'<':'-',0};
     const unsigned c=a.locked?grey:white;
     text(g,{r.x,r.y,36,r.h},dir,c,0,0x151515);
     text(g,{r.x+38,r.y,114,r.h},a.band,c,0,0x151515);
     text(g,{r.x+156,r.y,126,r.h},a.frequency,c,0,0x151515);
     if(a.meter)meter(g,{r.x+288,r.y+7,112,14},a.strength,a.locked,a.muted);
     if(i==d.rows-1&&d.more){char more[12];snprintf(more,sizeof more,"+%d",d.more);text(g,{r.x+404,r.y,52,r.h},more,grey,0,0x151515);}
    }
   }
   snprintf(key,sizeof key,"%s|%s|%u|%d|%d",d.mute,d.lock,d.accent,d.jamming,d.muteEnabled);
   if(g.changed(9,key)&&actionable(d)){
    text(g,mute(d),d.mute,d.muteEnabled?white:grey,1,!d.muteEnabled?0x242424:d.jamming?0xA81F1F:dim(d.accent,55));
    if(lockable(d))text(g,lock(d),d.lock,white,1,0x303030);
   }
  }
  g.endFrame();
 }
};
}
