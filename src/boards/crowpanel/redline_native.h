#pragma once
// Redline look for the CrowPanel (480 x 320), laid out like the T4-S3 version: speed box, frequency box, round band
// badge and a rising 8-bar meter with four direction arrows around them. It draws the same data as the Classic look
// (crowclassic::Data), so detectors, menus and settings behave as they do there; only the drawing and touch areas differ.
#include "classic_native.h"
#include "../redline_style.h"

namespace crowredline {
using crownative::Rect;
using crowclassic::Action;
using crowclassic::Data;
using crowclassic::Mode;
using crowclassic::box;
using crowclassic::dim;
using crowclassic::text;

constexpr unsigned red=redlineStyle::statusBright, offArrow=0x2F0606, boxRed=0x5C0B0B, black=0, white=0xFFFFFF, grey=0xB0B0B0;
constexpr Rect model(){return {26,4,170,34};}
constexpr Rect phone(){return {278,4,120,34};}
constexpr Rect menu(){return {404,2,74,40};}
constexpr Rect speed(){return {34,70,116,120};}
constexpr Rect number(){return {158,70,152,120};}
constexpr Rect line(){return {8,196,464,40};}
constexpr Rect mute(){return {4,240,196,78};}
constexpr Rect lock(){return {280,240,196,78};}
constexpr int badgeX=344,badgeY=130,badgeR=30;
constexpr Rect meter(){return {382,70,62,120};}        // 8 bars, 6 px wide, 2 px apart

inline bool hasMute(const Data& d){return d.mode!=Mode::Idle&&d.actions&&d.mute[0];}
inline bool hasLock(const Data& d){return hasMute(d)&&d.lock[0];}
inline Action tapAt(const Data& d,int x,int y){
 if(d.mode==Mode::Idle)return menu().contains(x,y)?Action::Menu:Action::None;
 if(hasLock(d)&&lock().contains(x,y))return Action::Lock;
 if(!hasMute(d))return Action::None;
 if(mute().contains(x,y))return Action::Mute;
 // As on the other Redline screens, a tap anywhere on a radar or camera alert mutes. Not for Pi alerts, where the
 // button marks police.
 if((d.mode==Mode::Detector||d.mode==Mode::Camera)&&y>=44&&y<236)return Action::Mute;
 return Action::None;
}

class Live {
 bool valid_=false;Mode last_=Mode::Idle;
 template<class R> static void arrows(R& g,char dir,unsigned on){
  g.nativeTriangle(240,3,210,40,270,40,dir=='F'?on:offArrow);          // front
  g.nativeTriangle(240,316,210,252,270,252,dir=='R'?on:offArrow);      // rear
  g.nativeTriangle(2,130,28,96,28,164,dir=='S'?on:offArrow);           // side lights both
  g.nativeTriangle(478,130,452,96,452,164,dir=='S'?on:offArrow);
 }
public:
 bool showArrows=true;                                                 // false: a detector with no arrows
 void invalidate(){valid_=false;}
 template<class R> void render(R& g,const Data& d,uint32_t){
  g.beginFrame();
  if(!valid_||last_!=d.mode){
   g.reset();g.nativeRect(0,0,crownative::width,crownative::height,black);
   last_=d.mode;valid_=true;
  }
  char key[200];
  const bool idle=d.mode==Mode::Idle;
  snprintf(key,sizeof key,"%c|%u|%d",idle?'N':d.direction,d.arrowColor,(int)showArrows);
  if(g.changed(0,key)){
   if(showArrows)arrows(g,idle?'N':d.direction,d.arrowColor);
   else{box(g,{210,3,61,38},black);box(g,{210,252,61,65},black);box(g,{2,96,27,69},black);box(g,{452,96,27,69},black);}
  }
  snprintf(key,sizeof key,"%s",d.status);
  if(g.changed(1,key)){
   g.nativeCircle(12,21,7,red);
   text(g,model(),d.status,red,0);
  }
  if(g.changed(2,d.detail))text(g,phone(),d.mode==Mode::Idle||!d.actions?d.detail:"",red,0);
  if(g.changed(3,idle?"menu":"nomenu")){
   box(g,menu(),black);
   if(idle){
    g.nativeFrame(menu().x,menu().y,menu().w,menu().h,red);
    for(int i=0;i<3;i++)g.nativeRect(menu().x+22,menu().y+11+i*8,30,3,white);
   }
  }
  // Speed box (or clock, volts, compass heading, altitude, car logo: the same choices as Classic).
  snprintf(key,sizeof key,"%s|%s|%s|%d|%d",d.info,d.unit,d.infoTop,d.logoMake,d.logoStyle);
  if(g.changed(4,key)){
   const Rect b=speed();
   g.nativeRect(b.x,b.y,b.w,b.h,boxRed);
   if(d.logoMake<0||!g.nativeLogo(b.x+6,b.y+6,b.w-12,b.h-12,d.logoMake,d.logoStyle)){
    if(d.infoTop[0])text(g,{b.x+6,b.y+6,b.w-12,24},d.infoTop,white,0,boxRed);
    text(g,{b.x+4,b.y+32,b.w-8,56},d.info,white,2,boxRed);
    text(g,{b.x+6,b.bottom()-30,b.w-12,24},d.unit,white,0,boxRed);
   }
  }
  // Frequency box: the alert's frequency, or the detector's mode while idle.
  const char* big=idle?d.state:d.frequency;
  snprintf(key,sizeof key,"%s|%s|%d|%d",big,d.units,(int)d.locked,(int)d.muted);
  if(g.changed(5,key)){
   const Rect b=number();
   const unsigned fill=d.locked?0x2D2D2D:d.muted?dim(boxRed,60):boxRed, ink=d.locked||d.muted?0xAAAAAA:white;
   g.nativeRect(b.x,b.y,b.w,b.h,fill);
   text(g,{b.x+4,b.y+32,b.w-8,56},big,ink,2,fill);
   text(g,{b.x+6,b.bottom()-30,b.w-12,24},idle?"":d.units,ink,0,fill);
  }
  // Round badge with the band's first word ("Ka", "K", "Laser").
  char band[8]="";
  if(!idle){size_t n=0;while(d.band[n]&&d.band[n]!=' '&&n<5){band[n]=d.band[n];n++;}band[n]=0;}
  snprintf(key,sizeof key,"%s|%u",band,idle?offArrow:d.bandColor);
  if(g.changed(6,key)){
   g.nativeCircle(badgeX,badgeY,badgeR,idle?offArrow:d.bandColor);
   g.nativeCircle(badgeX,badgeY,badgeR-5,black);
   if(band[0])text(g,{badgeX-22,badgeY-14,44,28},band,white,1);
  }
  const int lit=!idle&&d.meter?d.strength:0;
  snprintf(key,sizeof key,"%d|%d|%d",lit,(int)d.locked,(int)d.muted);
  if(g.changed(7,key)){
   const Rect m=meter();
   const unsigned on=d.locked?0x6E6E6E:d.muted?dim(red,45):red;
   for(int i=0;i<8;i++){
    const int h=m.h*(3+i)/10;
    g.nativeRect(m.x+i*8,m.bottom()-h,6,h,i<lit?on:offArrow);
   }
  }
  // Status line: band and state for an alert, CLEAR / SEARCHING while idle.
  char status[120];
  if(idle)snprintf(status,sizeof status,"%s",d.band);
  else if(d.state[0])snprintf(status,sizeof status,"%s  -  %s",d.band,d.state);
  else snprintf(status,sizeof status,"%s",d.band);
  // With no buttons (several alerts), the other alerts are listed here instead.
  if(!idle&&!d.actions&&d.detail[0])snprintf(status,sizeof status,"%s",d.detail);
  snprintf(key,sizeof key,"%s|%u",status,d.detailColor);
  if(g.changed(8,key))text(g,line(),status,d.locked?0x6E6E6E:grey,1);
  snprintf(key,sizeof key,"%d%d|%s|%s|%d",(int)hasMute(d),(int)hasLock(d),d.mute,d.lock,(int)d.jamming);
  if(g.changed(9,key)){
   box(g,mute(),black);box(g,lock(),black);
   if(hasMute(d)){
    g.nativeFrame(mute().x,mute().y,mute().w,mute().h,red);
    text(g,{mute().x+8,mute().y+8,mute().w-16,mute().h-16},d.mute,white,1,d.jamming?0xD02020:black);
   }
   if(hasLock(d)){
    g.nativeFrame(lock().x,lock().y,lock().w,lock().h,red);
    text(g,{lock().x+8,lock().y+8,lock().w-16,lock().h-16},d.lock,white,1);
   }
  }
  g.endFrame();
 }
};
}
