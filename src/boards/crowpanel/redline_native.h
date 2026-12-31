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

constexpr unsigned red=redlineStyle::statusBright, black=0, white=0xFFFFFF, grey=0xB0B0B0;
// Menu > Colors: the same parts, order, palette and defaults as the T4-S3 Redline.
constexpr int PARTS=6;                     // arrows, info box, frequency box, band badge, signal meter, text
static const char* const partNames[PARTS]={"Arrows","Info box","Frequency","Band badge","Signal meter","Text"};
static const unsigned char defaults[PARTS]={0,0,0,0,0,7};
static const unsigned pal[8]={0xFF1E14,0xFF8C00,0xFFDC00,0x2FD35A,0x00D2E6,0x1E78FF,0xA35BFF,0xFFFFFF};
static const char* const palNames[8]={"Red","Orange","Yellow","Green","Cyan","Blue","Violet","White"};
constexpr Rect model(){return {26,1,170,22};}
constexpr Rect phone(){return {26,23,170,21};}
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
constexpr Rect piButton(){return {282,2,116,42};}   // log a police sighting to the Pi by hand
inline Action tapAt(const Data& d,int x,int y,bool pi=false){
 if(pi&&d.mode==Mode::Idle&&piButton().contains(x,y))return Action::ManualPi;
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
 template<class R> static void arrows(R& g,char dir,unsigned on,unsigned off){
  g.nativeTriangle(240,3,210,40,270,40,dir=='F'?on:off);          // front
  g.nativeTriangle(240,316,210,252,270,252,dir=='R'?on:off);      // rear
  g.nativeTriangle(2,130,28,96,28,164,dir=='S'?on:off);           // side lights both
  g.nativeTriangle(478,130,452,96,452,164,dir=='S'?on:off);
 }
public:
 unsigned char col[PARTS]={0,0,0,0,0,7};
 unsigned part(int i)const{return pal[col[i]&7];}
 bool showArrows=true;                                                 // false: a detector with no arrows
 bool piAvailable=false;                                               // a healthy Pi is linked: show the PI button
 char piLabel[12]="PI LOG";                                            // LOGGING / LOGGED / NOT SAVED after a tap
 Action tap(const Data& d,int x,int y)const{return tapAt(d,x,y,piAvailable);}
 // Menu colors and the settings page (the same calls every CrowPanel own look offers).
 static constexpr unsigned menuTile=redlineStyle::menuTile,menuButton=0x3A0E0E;
 static const char* title(){return "REDLINE COLORS";}
 const char* summary()const{return "Redline";}
 unsigned accent()const{return red;}
 static int count(){return PARTS;}
 static const char* name(int i){return partNames[i];}
 static int choices(int,const char* const*& names){names=palNames;return 8;}
 int get(int i)const{return col[i]&7;}
 void set(int i,int v){col[i]=v&7;invalidate();}
 unsigned valueColor(int i)const{return part(i);}
 void reset(){for(int i=0;i<PARTS;i++)col[i]=defaults[i];invalidate();}
 // The same preference as the T4-S3 and CYD Redline colors.
 template<class P> void load(P& p){unsigned char t[PARTS];if(p.getBytes("rlcol",t,PARTS)==PARTS)for(int i=0;i<PARTS;i++)col[i]=t[i]&7;}
 template<class P> void save(P& p)const{p.putBytes("rlcol",col,PARTS);}
 void invalidate(){valid_=false;}
 template<class R> void render(R& g,const Data& d,uint32_t){
  g.beginFrame();
  if(!valid_||last_!=d.mode){
   g.reset();g.nativeRect(0,0,crownative::width,crownative::height,black);
   last_=d.mode;valid_=true;
  }
  char key[200];
  const bool idle=d.mode==Mode::Idle;
  // Locked out turns the parts grey, muted dims them, as on the other Redline screens.
  auto tone=[&](unsigned c){return idle?c:d.locked?0x6E6E6Eu:d.muted?dim(c,45):c;};
  const unsigned arrowOn=tone(part(0)),arrowOff=dim(part(0),20);
  const unsigned ink=!idle&&(d.locked||d.muted)?0xAAAAAAu:part(5);
  snprintf(key,sizeof key,"%c|%u|%d",idle?'N':d.direction,arrowOn,(int)showArrows);
  if(g.changed(0,key)){
   if(showArrows)arrows(g,idle?'N':d.direction,arrowOn,arrowOff);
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
  const unsigned boxFill=tone(part(1));
  snprintf(key,sizeof key,"%s|%s|%s|%d|%d|%u|%u",d.info,d.unit,d.infoTop,d.logoMake,d.logoStyle,boxFill,ink);
  if(g.changed(4,key)){
   const Rect b=speed();
   g.nativeRect(b.x,b.y,b.w,b.h,boxFill);
   if(d.logoMake<0||!g.nativeLogo(b.x+6,b.y+6,b.w-12,b.h-12,d.logoMake,d.logoStyle)){
    if(d.infoTop[0])text(g,{b.x+6,b.y+6,b.w-12,24},d.infoTop,ink,0,boxFill);
    text(g,{b.x+4,b.y+32,b.w-8,56},d.info,ink,2,boxFill);
    text(g,{b.x+6,b.bottom()-30,b.w-12,24},d.unit,ink,0,boxFill);
   }
  }
  // Frequency box: the alert's frequency, or the detector's mode while idle.
  const char* big=idle?d.state:d.frequency;
  snprintf(key,sizeof key,"%s|%s|%d|%d",big,d.units,(int)d.locked,(int)d.muted);
  if(g.changed(5,key)){
   const Rect b=number();
   const unsigned dark=dim(part(2),39),fill=idle?dark:d.locked?0x2D2D2D:d.muted?dim(dark,60):dark;
   g.nativeRect(b.x,b.y,b.w,b.h,fill);
   text(g,{b.x+4,b.y+32,b.w-8,56},big,ink,2,fill);
   text(g,{b.x+6,b.bottom()-30,b.w-12,24},idle?"":d.units,ink,0,fill);
  }
  // Round badge: the band's first word ("Ka", "K"), or L for laser, CAM / RLC for a camera, PI for a Pi alert.
  char band[8]="";
  if(d.mode==Mode::Camera)snprintf(band,sizeof band,"%s",strncmp(d.band,"RED",3)?"CAM":"RLC");
  else if(d.mode==Mode::Pi)snprintf(band,sizeof band,"PI");
  else if(!idle){
   size_t n=0;while(d.band[n]&&d.band[n]!=' '&&n<5){band[n]=d.band[n];n++;}band[n]=0;
   if(!strncmp(d.band,"LASER",5)||!strncmp(d.band,"Laser",5))snprintf(band,sizeof band,"L");
  }
  const unsigned ring=idle?dim(part(3),20):tone(part(3));
  snprintf(key,sizeof key,"%s|%u|%u",band,ring,ink);
  if(g.changed(6,key)){
   g.nativeCircle(badgeX,badgeY,badgeR,ring);
   g.nativeCircle(badgeX,badgeY,badgeR-5,black);
   if(band[0])text(g,{badgeX-22,badgeY-14,44,28},band,ink,1);
  }
  const int lit=!idle&&d.meter?d.strength:0;
  const unsigned on=tone(part(4)),off=dim(part(4),20);
  snprintf(key,sizeof key,"%d|%u|%u",lit,on,off);
  if(g.changed(7,key)){
   const Rect m=meter();
   for(int i=0;i<8;i++){
    const int h=m.h*(3+i)/10;
    g.nativeRect(m.x+i*8,m.bottom()-h,6,h,i<lit?on:off);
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
  snprintf(key,sizeof key,"%d|%s",(int)piAvailable,piLabel);
  if(g.changed(10,key)){
   box(g,piButton(),black);
   if(piAvailable&&d.mode==Mode::Idle){
    const Rect b=piButton();
    g.nativeFrame(b.x,b.y,b.w,b.h,0x448AFF);
    text(g,{b.x+6,b.y+6,b.w-12,b.h-12},piLabel,white,0);
   }
  }
  g.endFrame();
 }
};
}
