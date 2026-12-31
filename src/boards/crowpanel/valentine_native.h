#pragma once
// Valentine One look for the CrowPanel (480 x 320), from the T4-S3 version: red seven-segment alert count, band list
// (L, Ka, K, X), signal bar stack, menu / phone / Bluetooth icons and three arrows. One screen for idle and alerts;
// unlit parts stay faintly visible. It draws the Classic data (crowclassic::Data) plus the extras the screen code feeds.
#include "classic_native.h"
#include "../valentine_style.h"

namespace crowvalentine {
using crownative::Rect;
using crowclassic::Action;
using crowclassic::Data;
using crowclassic::Mode;
using crowclassic::box;
using crowclassic::dim;
using crowclassic::text;

constexpr unsigned black=0, white=0xFFFFFF, grey=0xB0B0B0, red=0xFF1E14, purple=0xB066FF;
// Menu > Colors: the same parts, order and defaults as the T4-S3 Valentine One.
constexpr int PARTS=6;
static const char* const partNames[PARTS]={"Alert count","Band letters","Signal bars","Arrows","Icons","Frequency"};
static const unsigned char defaults[PARTS]={0,0,0,0,5,7};
static const unsigned pal[8]={0xFF1E14,0xFF8C00,0xFFDC00,0x2FD35A,0x00D2E6,0x1E78FF,0xA35BFF,0xFFFFFF};
static const char* const palNames[8]={"Red","Orange","Yellow","Green","Cyan","Blue","Violet","White"};
enum Band : unsigned { LASER=1, KA=2, K=4, X=8 };
// The lamp a detector's band name lights; 0 for bands with no lamp.
inline unsigned bandBit(const char* band){
 if(!band)return 0;
 if(!strcmp(band,"LASER"))return LASER;
 if(!strcmp(band,"KA")||!strcmp(band,"KA POP"))return KA;
 if(!strcmp(band,"K")||!strcmp(band,"K POP"))return K;
 if(!strcmp(band,"X"))return X;
 return 0;
}

constexpr Rect digit(){return {22,20,91,164};}
constexpr Rect letter(int i){return {121,18+i*46,58,36};}
constexpr Rect bar(int i){return {188,180-i*23,50,16};}            // 0 is the bottom bar
constexpr Rect icons(){return {246,40,42,146};}
constexpr Rect menu(){return {243,38,48,46};}
constexpr Rect line(){return {4,200,472,36};}
constexpr Rect mute(){return {4,240,196,78};}
constexpr Rect muteWide(){return {4,240,472,78};}
constexpr Rect lock(){return {280,240,196,78};}
constexpr Rect piButton(){return {386,4,90,48};}                   // log a police sighting to the Pi by hand

inline bool hasMute(const Data& d){return d.mode!=Mode::Idle&&d.actions&&d.mute[0];}
inline bool hasLock(const Data& d){return hasMute(d)&&d.lock[0];}
inline Action tapAt(const Data& d,int x,int y,bool pi=false){
 if(pi&&d.mode==Mode::Idle&&piButton().contains(x,y))return Action::ManualPi;
 if(d.mode==Mode::Idle)return menu().contains(x,y)?Action::Menu:Action::None;
 if(hasLock(d)&&lock().contains(x,y))return Action::Lock;
 if(!hasMute(d))return Action::None;
 if((hasLock(d)?mute():muteWide()).contains(x,y))return Action::Mute;
 // A tap anywhere on a radar or camera alert mutes. Not for Pi alerts, where the button marks police.
 if((d.mode==Mode::Detector||d.mode==Mode::Camera)&&y<236)return Action::Mute;
 return Action::None;
}

class Live {
 bool valid_=false;Mode last_=Mode::Idle;
 // A segment: a bar with pointed ends.
 template<class R> static void segment(R& g,bool across,int x,int y,int len,unsigned c){
  constexpr int r=9;
  if(across){
   g.nativeRect(x+r,y-r,len-2*r,2*r,c);
   g.nativeTriangle(x,y,x+r,y-r,x+r,y+r,c);
   g.nativeTriangle(x+len,y,x+len-r,y-r,x+len-r,y+r,c);
  }else{
   g.nativeRect(x-r,y+r,2*r,len-2*r,c);
   g.nativeTriangle(x,y,x-r,y+r,x+r,y+r,c);
   g.nativeTriangle(x,y+len,x-r,y+len-r,x+r,y+len-r,c);
  }
 }
 template<class R> static void seven(R& g,int n,unsigned on,unsigned off){
  const Rect d=digit();
  const unsigned char bits=(n>=0&&n<=9)?valentineStyle::PAT[n]:0;     // bits a..g = 6..0
  auto c=[&](int b){return (bits&(1<<b))?on:off;};
  const int xl=d.x+10,xr=d.right()-10,yt=d.y+10,ym=d.y+d.h/2,yb=d.bottom()-10,w=xr-xl-6,h=ym-yt-6;
  box(g,d,black);
  segment(g,true,xl+3,yt,w,c(6));   segment(g,false,xr,yt+3,h,c(5));  segment(g,false,xr,ym+3,h,c(4));
  segment(g,true,xl+3,yb,w,c(3));   segment(g,false,xl,ym+3,h,c(2));  segment(g,false,xl,yt+3,h,c(1));
  segment(g,true,xl+3,ym,w,c(0));
 }
public:
 unsigned char col[PARTS]={0,0,0,0,5,7};
 unsigned part(int i)const{return pal[col[i]&7];}
 bool piAvailable=false;
 char piLabel[12]="PI LOG";
 // Fed by the screen code.
 int alerts=0;                       // how many alerts the detector reports
 unsigned bands=0;                   // Band bits of all of them
 bool connected=false,phone=false;
 int piLink=0;                       // 0 none, 1 linked, 2 problem
 Action tap(const Data& d,int x,int y)const{return tapAt(d,x,y,piAvailable);}
 static constexpr unsigned menuTile=valentineStyle::menuTile,menuButton=0x2A2A34;
 static const char* title(){return "VALENTINE COLORS";}
 const char* summary()const{return "Valentine One";}
 unsigned accent()const{return red;}
 static int count(){return PARTS;}
 static const char* name(int i){return partNames[i];}
 static int choices(int,const char* const*& names){names=palNames;return 8;}
 int get(int i)const{return col[i]&7;}
 void set(int i,int v){col[i]=v&7;invalidate();}
 unsigned valueColor(int i)const{return part(i);}
 void reset(){for(int i=0;i<PARTS;i++)col[i]=defaults[i];invalidate();}
 // The same preference as the T4-S3 and CYD Valentine colors.
 template<class P> void load(P& p){unsigned char t[PARTS];if(p.getBytes("v1col",t,PARTS)==PARTS)for(int i=0;i<PARTS;i++)col[i]=t[i]&7;}
 template<class P> void save(P& p)const{p.putBytes("v1col",col,PARTS);}
 void invalidate(){valid_=false;}
 template<class R> void render(R& g,const Data& d,uint32_t){
  g.beginFrame();
  if(!valid_||last_!=d.mode){
   g.reset();g.nativeRect(0,0,crownative::width,crownative::height,black);
   last_=d.mode;valid_=true;
  }
  char key[200];
  const bool idle=d.mode==Mode::Idle,radar=d.mode==Mode::Detector;
  const bool quiet=!idle&&(d.locked||d.muted);
  auto tone=[&](int i){return quiet?dim(part(i),45):part(i);};
  const unsigned cD=tone(0),cL=tone(1),cB=tone(2),cA=tone(3);
  const int n=radar?(alerts>9?9:alerts<1?1:alerts):-1;
  snprintf(key,sizeof key,"%d|%u",n,cD);
  if(g.changed(0,key))seven(g,n,cD,dim(cD,17));
  static const char* const LBL[4]={"L","Ka","K","X"};
  const unsigned lit=radar?bands:0;
  snprintf(key,sizeof key,"%u|%u",lit,cL);
  if(g.changed(1,key))for(int i=0;i<4;i++)text(g,letter(i),LBL[i],(lit&(1u<<i))?cL:valentineStyle::unlitBand,1);
  const int str=radar&&d.meter?d.strength:0;
  snprintf(key,sizeof key,"%d|%u",str,cB);
  if(g.changed(2,key))for(int i=0;i<8;i++)box(g,bar(i),i<str?cB:dim(cB,17));
  const char dir=idle?'N':d.direction;
  snprintf(key,sizeof key,"%c|%u",dir,cA);
  if(g.changed(3,key)){
   const unsigned off=dim(cA,17),f=dir=='F'?cA:off,s=dir=='S'?cA:off,r=dir=='R'?cA:off;
   g.nativeTriangle(335,17,378,67,292,67,f);
   g.nativeTriangle(292,106,316,91,316,122,s);
   g.nativeTriangle(378,106,354,91,354,122,s);
   g.nativeRect(316,102,38,9,s);
   g.nativeTriangle(292,145,378,145,335,194,r);
  }
  // Menu button, phone (purple: the Pi is linked too, red: Pi problem) and Bluetooth (detector linked).
  const unsigned blue=part(4),ph=piLink==1?purple:piLink==2?0xFF3B30u:blue;
  snprintf(key,sizeof key,"%d|%d|%u|%u",(int)connected,(int)phone,blue,ph);
  if(g.changed(4,key)){
   box(g,icons(),black);
   g.nativeRect(251,44,32,36,blue);g.nativeRect(254,47,26,30,black);
   for(int i=0;i<3;i++)g.nativeRect(258,53+i*8,18,3,blue);
   if(phone){
    g.nativeRect(255,96,24,38,ph);g.nativeRect(258,101,18,26,black);
    g.nativeCircle(267,130,2,black);
   }
   if(connected){
    g.nativeRect(266,150,3,34,blue);
    g.nativeTriangle(269,150,278,159,269,167,blue);
    g.nativeTriangle(269,167,278,175,269,184,blue);
    g.nativeTriangle(257,158,266,165,266,169,blue);
    g.nativeTriangle(257,176,266,165,266,169,blue);
   }
  }
  // The line: detector mode while idle; band, frequency and state on an alert.
  char fq[128];
  if(idle)snprintf(fq,sizeof fq,"%s",d.state[0]?d.state:d.band);
  else snprintf(fq,sizeof fq,"%s%s%s%s%s%s%s",d.band,d.frequency[0]?"  ":"",d.frequency,
                d.units[0]?" ":"",d.units,d.state[0]?"  ":"",d.state);
  const unsigned ink=quiet?grey:part(5);
  snprintf(key,sizeof key,"%s|%u",fq,ink);
  if(g.changed(5,key))text(g,line(),fq,ink,strlen(fq)>24?0:1);
  snprintf(key,sizeof key,"%d%d%d|%s|%s|%d|%s|%s",(int)idle,(int)hasMute(d),(int)hasLock(d),d.mute,d.lock,(int)d.jamming,d.status,d.detail);
  if(g.changed(6,key)){
   box(g,{0,238,480,82},black);
   if(hasMute(d)){
    const Rect m=hasLock(d)?mute():muteWide();
    g.nativeFrame(m.x,m.y,m.w,m.h,red);
    text(g,{m.x+8,m.y+8,m.w-16,m.h-16},d.mute,white,1,d.jamming?0xD02020:black);
    if(hasLock(d)){
     g.nativeFrame(lock().x,lock().y,lock().w,lock().h,red);
     text(g,{lock().x+8,lock().y+8,lock().w-16,lock().h-16},d.lock,white,1);
    }
   }else if(idle){
    text(g,{8,266,232,28},d.status,grey,0);
    text(g,{240,266,232,28},d.detail,grey,0);
   }else text(g,{8,262,464,32},d.detail,grey,0);
  }
  snprintf(key,sizeof key,"%d|%s",(int)piAvailable,piLabel);
  if(g.changed(7,key)){
   box(g,piButton(),black);
   if(piAvailable&&d.mode==Mode::Idle){
    const Rect b=piButton();
    g.nativeFrame(b.x,b.y,b.w,b.h,0x448AFF);
    text(g,{b.x+5,b.y+5,b.w-10,b.h-10},piLabel,white,0);
   }
  }
  g.endFrame();
 }
};
}
