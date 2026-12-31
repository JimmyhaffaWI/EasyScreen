#pragma once
// Scope look for the CrowPanel (480 x 320), after the T4-S3 version: a radar scope with a turning sweep and your car in
// the middle, every alert a blip (where it sits is its direction, how close is its strength, its color is the band), and
// a panel on the right with compass, band, frequency, signal bars, the PI button and the alert buttons. Alert data and
// commands are the Classic look's (crowclassic::Data); only drawing and touch areas differ.
#include "classic_native.h"
#include "../scope_style.h"
#include <cmath>
#ifndef SCOPE_HOST_TEST
#include <lvgl.h>
LV_FONT_DECLARE(font_stm20) LV_FONT_DECLARE(font_stm26) LV_FONT_DECLARE(font_stm34) LV_FONT_DECLARE(font_stm44)
#endif

namespace crowscope {
using crownative::Rect;
using crowclassic::Action;
using crowclassic::Data;
using crowclassic::Mode;
using crowclassic::dim;

constexpr unsigned amber=0xFFB020, red=0xFF4040, grey=0x6E6E6E, piBlue=0x8FB6FF;
constexpr int cx=156, cy=160, radius=140;
constexpr Rect menu(){return {4,268,48,48};}
constexpr Rect scope(){return {cx-radius,cy-radius,2*radius,2*radius};}
constexpr Rect piButton(){return {392,4,84,44};}
constexpr Rect button(){return {316,248,160,68};}        // radar and camera: LOCK OUT where possible, else MUTE
constexpr Rect police(){return {316,244,160,36};}        // Pi alerts have two
constexpr Rect notPolice(){return {316,282,160,36};}

inline Action tapAt(const Data& d,int x,int y,bool pi){
 if(pi&&d.mode==Mode::Idle&&piButton().contains(x,y))return Action::ManualPi;
 if(menu().contains(x,y))return d.mode==Mode::Idle?Action::Menu:Action::None;
 if(d.mode==Mode::Idle||!d.actions||!d.mute[0])return Action::None;
 if(d.mode==Mode::Pi){
  if(police().contains(x,y))return Action::Mute;
  if(d.lock[0]&&notPolice().contains(x,y))return Action::Lock;
  return Action::None;
 }
 if(button().contains(x,y))return d.lock[0]?Action::Lock:Action::Mute;
 if(scope().contains(x,y))return Action::Mute;
 return Action::None;
}

struct Other {char dir;int strength;bool hot;};          // hot: Ka or laser

static const char* const phosphorNames[4]={"Green","Cyan","White","Night"};
static const char* const onOffNames[2]={"Off","On"};

class Live {
 bool valid_=false;Mode last_=Mode::Idle;
 int trail_[3]={300,294,288};bool trailOn_=false;uint32_t sweepMs_=0;
 struct Blip{int x,y;unsigned color;bool big;};
 Blip blips_[9];int count_=0;
 int phosphor_=0;bool showSpeed_=true,showCompass_=true;

 const ScPal& pal()const{return SC_PAL[phosphor_&3];}
 static void point(int deg,int r,int& x,int& y){
  const float a=deg*0.0174533f;x=cx+(int)lroundf(r*sinf(a));y=cy-(int)lroundf(r*cosf(a));
 }
 void add(char dir,int strength,unsigned color,bool big){
  const int s=strength<1?1:strength>8?8:strength;
  const int r=21+(8-s)*14;                              // stronger sits closer to the car
  auto one=[&](int deg){if(count_>=9)return;int x,y;point(deg,r,x,y);blips_[count_++]={x,y,color,big};};
  if(dir=='S'){one(90);one(270);}else one(dir=='R'?180:0);
 }
 template<class R> void grid(R& g,bool repaint)const{
  const ScPal& p=pal();
  g.nativeRing(cx,cy,47,2,p.grid,repaint);g.nativeRing(cx,cy,93,2,p.grid,repaint);
  g.nativeLine(cx,cy-137,cx,cy+137,2,p.grid,repaint);g.nativeLine(cx-137,cy,cx+137,cy,2,p.grid,repaint);
  for(int i=0;i<12;i++){int x0,y0,x1,y1;point(i*30,130,x0,y0);point(i*30,137,x1,y1);g.nativeLine(x0,y0,x1,y1,3,p.mid,repaint);}
 }
 template<class R> void targets(R& g)const{
  for(int i=0;i<count_;i++){
   const Blip& b=blips_[i];
   g.nativeRing(b.x,b.y,b.big?13:10,3,dim(b.color,55));
   g.nativeCircle(b.x,b.y,b.big?7:5,b.color);
  }
  g.nativeTriangle(cx,cy-13,cx+9,cy+10,cx,cy+4,pal().hi);
  g.nativeTriangle(cx,cy-13,cx-9,cy+10,cx,cy+4,pal().hi);
 }
 template<class R> void ray(R& g,int deg,unsigned color,int width)const{
  int x0,y0,x1,y1;point(deg,17,x0,y0);point(deg,128,x1,y1);g.nativeLine(x0,y0,x1,y1,width,color);
 }
 // One sweep step every 50 ms (one turn in 3 s).
 template<class R> void sweep(R& g,uint32_t now){
  if(trailOn_&&now-sweepMs_<50)return;
  sweepMs_=now;
  const ScPal& p=pal();
  if(trailOn_){
   ray(g,trail_[2],p.face,5);
   trail_[2]=trail_[1];trail_[1]=trail_[0];trail_[0]=(trail_[0]+6)%360;
   grid(g,false);
  }
  ray(g,trail_[2],p.t3,3);ray(g,trail_[1],p.t2,3);ray(g,trail_[0],p.hi,4);
  trailOn_=true;
  targets(g);
 }
 // Text in Share Tech Mono; size 0 small (20) up to 3 big (44).
 template<class R> void label(R& g,Rect r,const char* s,unsigned color,int size,int align,unsigned back)const{
#ifdef SCOPE_HOST_TEST
  g.nativeText(r.x,r.y,r.w,r.h,s,color,size,back);(void)align;
#else
  static const lv_font_t* const fonts[]={&font_stm44,&font_stm34,&font_stm26,&font_stm20};
  const int first=3-(size<0?0:size>3?3:size);
  g.nativeFontText(r.x,r.y,r.w,r.h,s,color,fonts+first,4-first,align,back);
#endif
 }
 template<class R> void framed(R& g,Rect r,const char* s,unsigned edge,unsigned ink)const{
  g.nativeRect(r.x,r.y,r.w,r.h,edge);
  g.nativeRect(r.x+3,r.y+3,r.w-6,r.h-6,pal().face);
  label(g,{r.x+6,r.y+4,r.w-12,r.h-8},s,ink,2,0,pal().face);
 }
public:
 // Fed by the screen code each frame.
 bool piAvailable=false;
 char piLabel[12]="PI LOG";
 char speed[8]="--",unit[8]="MPH",heading[8]="--",phone[20]="";
 Other other[6]{};int others=0,cameraStrength=4;
 void invalidate(){valid_=false;}
 Action tap(const Data& d,int x,int y)const{return tapAt(d,x,y,piAvailable);}

 // Settings: the same three, names and preference keys as the T4-S3 and CYD Scope.
 unsigned menuTile=scopeStyle::menuTile,menuButton=0x0F3D1F;
 static const char* title(){return "SCOPE SETTINGS";}
 const char* summary()const{return phosphorNames[phosphor_&3];}
 unsigned accent()const{return pal().hi;}
 static int count(){return 3;}
 static const char* name(int i){return i==0?"Phosphor":i==1?"Speed":"Compass";}
 static int choices(int i,const char* const*& names){names=i==0?phosphorNames:onOffNames;return i==0?4:2;}
 int get(int i)const{return i==0?phosphor_&3:i==1?showSpeed_:showCompass_;}
 void set(int i,int v){
  if(i==0)phosphor_=v&3;else if(i==1)showSpeed_=v;else showCompass_=v;
  menuTile=pal().face;menuButton=pal().grid;invalidate();
 }
 unsigned valueColor(int i)const{return i==0||get(i)?pal().hi:grey;}
 void reset(){set(0,0);set(1,1);set(2,1);}
 template<class P> void load(P& p){
  set(0,p.getUChar("scph",0));set(1,p.getBool("scmph",true));set(2,p.getBool("sccmp",true));
 }
 template<class P> void save(P& p)const{p.putUChar("scph",(unsigned char)phosphor_);p.putBool("scmph",showSpeed_);p.putBool("sccmp",showCompass_);}

 template<class R> void render(R& g,const Data& d,uint32_t now){
  const ScPal& p=pal();
  g.beginFrame();
  const bool full=!valid_||last_!=d.mode;
  if(full){
   g.reset();g.nativeRect(0,0,crownative::width,crownative::height,p.bg);
   label(g,{cx-30,0,60,19},"FRONT",p.mid,0,0,p.bg);
   label(g,{cx-30,301,60,19},"REAR",p.ring,0,0,p.bg);
   last_=d.mode;valid_=true;
  }
  char key[200];
  const bool idle=d.mode==Mode::Idle;
  auto tone=[&](unsigned c){return d.locked?grey:d.muted?dim(c,45):c;};
  const bool laser=d.mode==Mode::Detector&&!d.meter&&!d.locked;
  const bool hot=!strncmp(d.band,"Ka",2)||!d.meter;
  const unsigned color=d.mode==Mode::Camera?amber:d.mode==Mode::Pi?piBlue:tone(hot?red:amber);
  // The scope face: redrawn when the blips change.
  count_=0;
  if(d.mode==Mode::Detector){
   for(int i=0;i<others&&i<6;i++)add(other[i].dir,other[i].strength,tone(other[i].hot?red:amber),false);
   add(d.direction,d.strength,color,true);
  }else if(d.mode==Mode::Camera)add('F',cameraStrength,amber,true);
  else if(d.mode==Mode::Pi)add('F',d.strength,piBlue,true);
  int used=snprintf(key,sizeof key,"%d|%d|",(int)laser,phosphor_);
  for(int i=0;i<count_&&used<(int)sizeof key-24;i++)used+=snprintf(key+used,sizeof key-used,"%d,%d,%u;",blips_[i].x,blips_[i].y,blips_[i].color);
  if(g.changed(0,key)){
   g.nativeCircle(cx,cy,radius,p.face);
   g.nativeRing(cx,cy,radius,laser?6:3,laser?red:p.ring);
   grid(g,true);targets(g);trailOn_=false;
  }
  if(!laser)sweep(g,now);                               // laser stops the sweep
  snprintf(key,sizeof key,"%s|%s|%d|%d",speed,unit,(int)showSpeed_,phosphor_);
  if(g.changed(1,key)){
   label(g,{4,2,68,32},showSpeed_?speed:"",p.hi,2,-1,p.bg);
   label(g,{4,34,56,18},showSpeed_?unit:"",p.mid,0,-1,p.bg);
  }
  snprintf(key,sizeof key,"%s|%d|%d",heading,(int)showCompass_,phosphor_);
  if(g.changed(2,key)){
   label(g,{316,4,72,28},showCompass_?heading:"",p.hi,2,-1,p.bg);
   label(g,{316,32,72,16},showCompass_?"HDG":"",p.mid,0,-1,p.bg);
  }
  snprintf(key,sizeof key,"%d|%s|%d",(int)piAvailable,piLabel,phosphor_);
  if(g.changed(3,key)){
   if(piAvailable&&d.mode==Mode::Idle)framed(g,piButton(),piLabel,0x448AFF,piBlue);
   else g.nativeRect(piButton().x,piButton().y,piButton().w,piButton().h,p.bg);
  }
  const char* corner=d.locked?"LOCKED":d.muted?"MUTED":"";
  if(g.changed(4,corner))label(g,{236,2,76,22},corner,d.locked?grey:amber,0,1,p.bg);
  // Panel: head line, band, frequency, signal bars, extra line.
  const char* head=idle?d.status:d.mode==Mode::Camera?"CAMERA":d.mode==Mode::Pi?"PI BOX":others?"ALERTS":"ALERT";
  const char* band=idle?"SCAN":d.mode==Mode::Camera?(strncmp(d.band,"RED",3)?"CAM":"RLC"):laser?"LSR":d.band;
  char freq[48];
  if(idle)snprintf(freq,sizeof freq,"--.---");
  else if(d.mode==Mode::Camera&&d.frequency[0])snprintf(freq,sizeof freq,"%s %s",d.frequency,d.units);
  else snprintf(freq,sizeof freq,"%s",d.frequency);
  snprintf(key,sizeof key,"%s|%s|%s|%u|%d",head,band,freq,color,phosphor_);
  if(g.changed(5,key)){
   label(g,{316,52,160,24},head,p.mid,1,-1,p.bg);
   label(g,{316,76,160,58},band,idle?p.hi:color,3,-1,p.bg);
   label(g,{316,136,160,34},freq,idle?p.mid:color,2,-1,p.bg);
  }
  const int lit=idle?0:d.mode==Mode::Camera?cameraStrength:d.meter?d.strength:0;
  snprintf(key,sizeof key,"%d|%u|%d",lit,color,phosphor_);
  if(g.changed(6,key))for(int i=0;i<8;i++){
   const int h=10+i*4;
   g.nativeRect(318+i*20,214-h,16,h,i<lit?color:p.off);
  }
  // Extra line: the camera's limit, laser state, or the other alerts.
  const char* extra=idle?"":d.state[0]?d.state:!d.actions?d.detail:"";
  snprintf(key,sizeof key,"%s|%d",extra,phosphor_);
  if(g.changed(7,key))label(g,{316,218,160,24},extra,p.mid,0,-1,p.bg);
  // Bottom: mode and phone while idle, the buttons on an alert.
  snprintf(key,sizeof key,"%d|%s|%s|%s|%s|%d",(int)d.actions,d.mute,d.lock,idle?d.state:"",idle?phone:"",phosphor_);
  if(g.changed(8,key)){
   g.nativeRect(316,244,160,76,p.bg);
   if(idle){
    label(g,{316,250,160,30},d.state,p.mid,1,-1,p.bg);
    label(g,{316,284,160,30},phone,p.hi,1,-1,p.bg);
   }else if(d.actions&&d.mute[0]){
    if(d.mode==Mode::Pi){
     framed(g,police(),d.mute,p.ring,p.hi);
     if(d.lock[0])framed(g,notPolice(),d.lock,p.ring,p.hi);
    }else framed(g,button(),d.lock[0]?d.lock:d.mute,p.ring,p.hi);
   }
  }
  snprintf(key,sizeof key,"%d|%d",(int)idle,phosphor_);
  if(g.changed(9,key)){
   const Rect m=menu();
   g.nativeRect(m.x,m.y,m.w,m.h,p.bg);
   if(idle){
    g.nativeRect(m.x,m.y,m.w,m.h,p.ring);g.nativeRect(m.x+2,m.y+2,m.w-4,m.h-4,p.face);
    for(int i=0;i<3;i++)g.nativeRect(m.x+11,m.y+13+i*10,m.w-22,3,p.hi);
   }
  }
  g.endFrame();
 }
};
}
