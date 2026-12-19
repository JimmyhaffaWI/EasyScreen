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
 char clock[20]="";
 Secondary secondary[2]{};
 int rows=0,more=0;
 bool demoMenu=false,hideInfo=false,muteEnabled=true;
};
constexpr Rect header(){return {12,6,456,48};}
constexpr Rect menu(){return {360,6,108,48};}
constexpr Rect info(){return {12,68,196,240};}
constexpr Rect idleArea(bool wide){return wide?Rect{12,68,456,240}:Rect{224,68,244,240};}
constexpr Rect mute(bool lock){return lock?Rect{12,260,222,48}:Rect{12,260,456,48};}
constexpr Rect lock(){return {246,260,222,48};}
inline bool hasArrow(const Data& d){return d.mode==Mode::Detector&&(d.direction=='F'||d.direction=='R'||d.direction=='S');}
inline bool actionable(const Data& d){return d.mode!=Mode::Idle&&d.actions&&d.mute[0]&&d.rows==0;}
inline bool lockable(const Data& d){return actionable(d)&&d.lock[0];}
inline bool showMenu(const Data& d){return d.mode==Mode::Idle||d.demoMenu;}
inline int bodyBottom(const Data& d){return actionable(d)?248:300-d.rows*32;}
inline Rect panel(const Data& d){return hasArrow(d)?Rect{150,66,318,bodyBottom(d)-66}:Rect{12,66,456,bodyBottom(d)-66};}
inline Rect arrowBox(const Data& d){return {12,66,126,bodyBottom(d)-66};}
inline Rect row(int i,int n){return {12,308-n*32+i*32,456,28};}
inline Action hit(const Data& d,int x,int y){
 if(showMenu(d)&&menu().contains(x,y))return Action::Menu;
 if(!actionable(d))return Action::None;
 if(lockable(d)&&lock().contains(x,y))return Action::Lock;
 if(d.muteEnabled&&mute(lockable(d)).contains(x,y))return Action::Mute;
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
class Live {
 bool valid_=false;
 int shape_=-1;
public:
 void invalidate(){valid_=false;}
 template<class R> void render(R& g,const Data& d,uint32_t now){
  const int shape=int(d.mode)*128+int(hasArrow(d))*64+int(actionable(d))*32+int(lockable(d))*16+d.rows*2+int(d.hideInfo);
  g.beginFrame();
  if(!valid_||shape_!=shape){
   g.reset();box(g,{0,0,480,320},black);shape_=shape;valid_=true;
  }
  char key[256];
  snprintf(key,sizeof key,"%s|%s|%s|%u|%d",d.status,d.detail,d.clock,d.accent,showMenu(d));
  if(g.changed(0,key)){
   const int w=showMenu(d)?336:456;
   const int clockW=d.clock[0]?108:0;
   text(g,{12,6,w-clockW,23},d.status,white);
   if(clockW)text(g,{12+w-clockW,6,clockW,23},d.clock,d.accent);
   text(g,{12,29,w,25},d.detail,grey);
   if(showMenu(d))text(g,menu(),"MENU",white,0,dim(d.accent,50));
   box(g,{12,58,456,2},dim(d.accent,55));
  }
  if(d.mode==Mode::Idle){
   const auto a=idleArea(d.hideInfo);
   if(!d.hideInfo){
    const auto i=info();
    snprintf(key,sizeof key,"%u|%s|%s",d.accent,d.infoTop,d.unit);
    if(g.changed(1,key)){
     g.nativeFrame(i.x,i.y,i.w,i.h,d.accent);
     text(g,{i.x+12,i.y+15,i.w-24,38},d.infoTop,d.accent,1);
     text(g,{i.x+12,i.bottom()-55,i.w-24,36},d.unit,d.accent,1);
     g.changed(2,"");
    }
    if(g.changed(2,d.info))text(g,{i.x+12,i.y+62,i.w-24,112},d.info,white,2);
   }
   snprintf(key,sizeof key,"%s|%u|%d",d.band,d.bandColor,d.scanning);
   if(g.changed(3,key))text(g,{a.x,a.y+24,a.w,88},d.scanning?"":d.band,d.bandColor,2);
   const int phase=int(now/70%26),head=phase<14?phase:26-phase,dir=phase<14?1:-1;
   const int pitch=a.w/14;
   for(int i=0;i<14;i++){
    const int behind=(head-i)*dir;
    const unsigned c=!d.scanning?black:behind==0?d.accent:behind==1?dim(d.accent,65):behind==2?dim(d.accent,38):behind==3?dim(d.accent,20):unlit;
    snprintf(key,sizeof key,"%u",c);
    if(g.changed(10+i,key))box(g,{a.x+i*pitch+2,a.y+118,pitch-3,42},c);
   }
   if(g.changed(4,d.state))text(g,{a.x,a.y+174,a.w,52},d.state,grey,1);
  }else{
   const auto p=panel(d);
   const int bandH=p.h*34/100,stateH=26,barH=d.meter?26:0,unitH=d.units[0]?22:0;
   const int freqY=p.y+bandH+stateH,freqH=p.bottom()-freqY-barH-unitH-5;
   if(hasArrow(d)){
    snprintf(key,sizeof key,"%c|%u",d.direction,d.arrowColor);
    if(g.changed(1,key))drawArrow(g,arrowBox(d),d.direction,d.arrowColor);
   }
   snprintf(key,sizeof key,"%s|%u",d.band,d.bandColor);
   if(g.changed(2,key))text(g,{p.x,p.y,p.w,bandH},d.band,d.bandColor,2);
   snprintf(key,sizeof key,"%s|%d|%u",d.state,d.jamming,d.detailColor);
   if(g.changed(3,key))text(g,{p.x,p.y+bandH,p.w,stateH},d.state,d.jamming?0xFF3030:d.detailColor,0);
   snprintf(key,sizeof key,"%s|%s|%u|%d",d.frequency,d.units,d.frequencyColor,d.meter);
   if(g.changed(4,key)){
    box(g,{p.x,freqY,p.w,p.bottom()-freqY},black);
    text(g,{p.x,freqY,p.w,freqH},d.frequency,d.frequencyColor,2);
    if(unitH)text(g,{p.x,freqY+freqH,p.w,unitH},d.units,d.frequencyColor);
    g.changed(5,"");
   }
   if(d.meter){
    snprintf(key,sizeof key,"%d|%d|%d",d.strength,d.locked,d.muted);
    if(g.changed(5,key))meter(g,{p.x,p.bottom()-barH,p.w,barH},d.strength,d.locked,d.muted);
   }
   for(int i=0;i<d.rows;i++){
    const auto& a=d.secondary[i];const auto r=row(i,d.rows);
    snprintf(key,sizeof key,"%c|%s|%s|%d|%d|%d|%d|%d",a.direction,a.band,a.frequency,a.strength,a.locked,a.muted,a.meter,i==d.rows-1?d.more:0);
    if(g.changed(6+i,key)){
     box(g,r,0x151515);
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
    text(g,mute(lockable(d)),d.mute,d.muteEnabled?white:grey,1,!d.muteEnabled?0x242424:d.jamming?0xA81F1F:dim(d.accent,55));
    if(lockable(d))text(g,lock(),d.lock,white,1,0x303030);
   }
  }
  g.endFrame();
 }
};
}
