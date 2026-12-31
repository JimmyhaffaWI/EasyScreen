#pragma once
// Nexus look for the CrowPanel (480 x 320). Idle: the Nexus dot gauge with the info box in it, RADAR and VOLTAGE tiles,
// PI LOG, and a SETTINGS bar, on the shared Nexus 480 x 320 layout. Alerts: the Nexus four-way arrows beside the band,
// frequency and signal meter. It draws the Classic data (crowclassic::Data) plus the extras the screen code feeds.
#include "classic_native.h"
#include "../nexus_layout.h"

namespace crownexus {
using crownative::Rect;
using crowclassic::Action;
using crowclassic::Data;
using crowclassic::Mode;
using crowclassic::box;
using crowclassic::dim;
using crowclassic::text;

constexpr unsigned black=0, white=0xFFFFFF, off=0x4A4A4E;
// Menu > Colors.
constexpr int PARTS=5;
static const char* const partNames[PARTS]={"Accent","Reading","Arrows","Signal meter","Frequency"};
static const unsigned char defaults[PARTS]={0,7,5,0,7};
static const unsigned pal[8]={0xA855F7,0x2A7FFF,0x00D2E6,0x55E669,0xFFDC00,0xFF8C00,0xFF3B30,0xF4EFE3};
static const char* const palNames[8]={"Purple","Blue","Cyan","Green","Yellow","Orange","Red","White"};

inline Rect from(nexus::Rect r){return {r.x,r.y,r.w,r.h};}
inline nexus::Layout design(){return nexus::layout(480,320);}
constexpr Rect radarTile(){return {246,6,222,72};}       // the two Nexus tiles, moved up to make room for PI LOG
constexpr Rect voltTile(){return {246,84,222,72};}
constexpr Rect piButton(){return {246,162,222,62};}
constexpr Rect arrowBox(){return {8,10,180,180};}
constexpr Rect line(){return {8,200,464,34};}
constexpr Rect mute(){return {4,240,196,78};}
constexpr Rect muteWide(){return {4,240,472,78};}
constexpr Rect lock(){return {280,240,196,78};}
constexpr Rect piAlert(){return {374,2,102,36};}

inline bool hasMute(const Data& d){return d.mode!=Mode::Idle&&d.actions&&d.mute[0];}
inline bool hasLock(const Data& d){return hasMute(d)&&d.lock[0];}
inline Action tapAt(const Data& d,int x,int y,bool pi=false){
 if(d.mode==Mode::Idle){
  if(pi&&piButton().contains(x,y))return Action::ManualPi;
  return from(design().settings).contains(x,y)?Action::Menu:Action::None;
 }
 if(pi&&piAlert().contains(x,y))return Action::ManualPi;
 if(hasLock(d)&&lock().contains(x,y))return Action::Lock;
 if(!hasMute(d))return Action::None;
 if((hasLock(d)?mute():muteWide()).contains(x,y))return Action::Mute;
 if((d.mode==Mode::Detector||d.mode==Mode::Camera)&&y<236)return Action::Mute;
 return Action::None;
}

class Live {
 bool valid_=false;Mode last_=Mode::Idle;
 template<class R> static void tile(R& g,Rect r,unsigned edge){g.nativeFrame(r.x,r.y,r.w,r.h,edge);}
public:
 unsigned char col[PARTS]={0,7,5,0,7};
 unsigned part(int i)const{return pal[col[i]&7];}
 bool piAvailable=false;
 char piLabel[12]="PI LOG";
 // Fed by the screen code.
 bool connected=false,fresh=false,linkOn=true;
 char volts[12]="--",heading[8]="";
 char phone[24]="PHONE OFFLINE";
 Action tap(const Data& d,int x,int y)const{return tapAt(d,x,y,piAvailable);}
 static constexpr unsigned menuTile=nexus::style::tileColor,menuButton=0x2A2A36;
 static const char* title(){return "NEXUS COLORS";}
 const char* summary()const{return "Nexus";}
 unsigned accent()const{return part(0);}
 static int count(){return PARTS;}
 static const char* name(int i){return partNames[i];}
 static int choices(int,const char* const*& names){names=palNames;return 8;}
 int get(int i)const{return col[i]&7;}
 void set(int i,int v){col[i]=v&7;invalidate();}
 unsigned valueColor(int i)const{return part(i);}
 void reset(){for(int i=0;i<PARTS;i++)col[i]=defaults[i];invalidate();}
 template<class P> void load(P& p){unsigned char t[PARTS];if(p.getBytes("nxcol",t,PARTS)==PARTS)for(int i=0;i<PARTS;i++)col[i]=t[i]&7;}
 template<class P> void save(P& p)const{p.putBytes("nxcol",col,PARTS);}
 void invalidate(){valid_=false;}
 template<class R> void render(R& g,const Data& d,uint32_t){
  g.beginFrame();
  if(!valid_||last_!=d.mode){
   g.reset();g.nativeRect(0,0,crownative::width,crownative::height,black);
   last_=d.mode;valid_=true;
  }
  if(d.mode==Mode::Idle)idle(g,d);else alert(g,d);
  g.endFrame();
 }
private:
 template<class R> void piDraw(R& g,int slot,Rect b){
  char key[32];snprintf(key,sizeof key,"%d|%s",(int)piAvailable,piLabel);
  if(!g.changed(slot,key))return;
  box(g,b,black);
  if(!piAvailable)return;
  tile(g,b,0x448AFF);
  text(g,{b.x+6,b.y+5,b.w-12,b.h-10},piLabel,white,b.h>50?1:0);
 }
 template<class R> void idle(R& g,const Data& d){
  using namespace nexus;
  const auto l=design();
  const unsigned acc=accent(),ink=part(1),grey=style::mutedColor,green=style::connectedColor,amber=style::waitingColor;
  char key[96];
  auto ring=[&]{for(int i=0;i<=48;i++){const auto p=ringPoint(l.gauge,i);g.nativeCircle(p.x,p.y,ringDot(l.gauge),acc);}};
  snprintf(key,sizeof key,"%u",acc);
  if(g.changed(0,key)){
   ring();
   box(g,from(l.rule),acc);
   tile(g,radarTile(),acc);tile(g,voltTile(),acc);
   tile(g,from(l.settings),acc);
   const Rect s=from(l.settings);
   text(g,{s.x+8,s.y+5,s.w-16,s.h-10},"SETTINGS",white,0);
  }
  snprintf(key,sizeof key,"%s|%s|%d|%d|%u|%u",d.info,d.unit,d.logoMake,d.logoStyle,ink,acc);
  if(g.changed(1,key)){
   const Rect m={l.gauge.x+34,l.gauge.y+44,l.gauge.w-68,l.gauge.h-88};
   box(g,m,black);
   if(d.logoMake<0||!g.nativeLogo(m.x,m.y,m.w,m.h,d.logoMake,d.logoStyle)){
    text(g,from(l.metric),d.info,ink,2);
    text(g,from(l.unit),d.unit,acc,0);
   }
  }
  const auto state=link(linkOn,connected,fresh);
  const Rect r=radarTile(),v=voltTile();
  snprintf(key,sizeof key,"%d|%u",(int)state,acc);
  if(g.changed(2,key)){
   text(g,{r.x+8,r.y+8,r.w-16,28},"RADAR",white,1);
   text(g,{r.x+8,r.y+40,r.w-16,24},radar(state),state==Link::Connected?green:amber,0);
  }
  snprintf(key,sizeof key,"%s|%s|%u",volts,heading,acc);
  if(g.changed(3,key)){
   char b[32];snprintf(b,sizeof b,"%s V%s%s",volts,heading[0]?" / ":"",heading);
   text(g,{v.x+8,v.y+8,v.w-16,24},heading[0]?"VOLTAGE / HEADING":"VOLTAGE",grey,0);
   text(g,{v.x+8,v.y+34,v.w-16,30},b,white,1);
  }
  snprintf(key,sizeof key,"%d|%s",(int)state,phone);
  if(g.changed(4,key)){
   text(g,from(l.bt),bluetooth(state),connected?green:amber,0);
   text(g,from(l.phone),phone,grey,0);
  }
  piDraw(g,5,piButton());
 }
 template<class R> void alert(R& g,const Data& d){
  const bool quiet=d.locked||d.muted;
  auto tone=[&](unsigned c){return d.locked?0x6E6E6Eu:d.muted?dim(c,45):c;};
  const unsigned acc=accent(),arrows=tone(part(2));
  char key[200];
  snprintf(key,sizeof key,"%c|%u",d.direction,arrows);
  if(g.changed(10,key))for(int i=0;i<4;i++){
   const Rect b=arrowBox();
   const auto a=nexus::arrow({b.x,b.y,b.w,b.h},i);
   const unsigned c=nexus::active(d.direction,i)?arrows:off;
   g.nativeTriangle(a.a.x,a.a.y,a.b.x,a.b.y,a.c.x,a.c.y,c);
   g.nativeRect(a.tail.x,a.tail.y,a.tail.w,a.tail.h,c);
  }
  snprintf(key,sizeof key,"%s|%u",d.band,tone(acc));
  if(g.changed(11,key))text(g,{196,40,276,56},d.band,quiet?tone(acc):acc,2);
  const unsigned freq=quiet?0x9A9A9Au:part(4);
  snprintf(key,sizeof key,"%s|%u",d.frequency,freq);
  if(g.changed(12,key))text(g,{196,98,276,54},d.frequency,freq,2);
  snprintf(key,sizeof key,"%s",d.units);
  if(g.changed(13,key))text(g,{196,152,276,22},d.units,nexus::style::mutedColor,0);
  const int lit=d.meter?d.strength:0;
  const unsigned on=tone(part(3));
  snprintf(key,sizeof key,"%d|%d|%u",(int)d.meter,lit,on);
  if(g.changed(14,key))for(int i=0;i<8;i++)box(g,{204+i*33,178,27,18},!d.meter?black:i<lit?on:dim(on,18));
  snprintf(key,sizeof key,"%s|%s|%d",d.state,d.detail,(int)d.actions);
  if(g.changed(15,key)){
   const char* s=!d.actions&&d.detail[0]?d.detail:d.state;
   text(g,line(),s,nexus::style::textColor,strlen(s)>24?0:1);
  }
  snprintf(key,sizeof key,"%d%d|%s|%s|%d|%u",(int)hasMute(d),(int)hasLock(d),d.mute,d.lock,(int)d.jamming,acc);
  if(g.changed(16,key)){
   box(g,{0,238,480,82},black);
   if(hasMute(d)){
    const Rect m=hasLock(d)?mute():muteWide();
    tile(g,m,acc);
    text(g,{m.x+8,m.y+8,m.w-16,m.h-16},d.mute,white,1,d.jamming?0xD02020:black);
    if(hasLock(d)){tile(g,lock(),acc);text(g,{lock().x+8,lock().y+8,lock().w-16,lock().h-16},d.lock,white,1);}
   }
  }
  piDraw(g,17,piAlert());
 }
};
}
