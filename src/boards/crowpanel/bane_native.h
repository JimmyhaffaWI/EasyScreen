#pragma once
// Bane look for the CrowPanel (480 x 320): a hooded figure whose eyes take the band colour, a signal ring around it on
// alerts, and a top bar of connection badges. It draws the Classic data (crowclassic::Data) plus the extras the screen
// code feeds, using only the shared native drawing calls.
#include "classic_native.h"

namespace crowbane {
using crownative::Rect;
using crowclassic::Action;
using crowclassic::Data;
using crowclassic::Mode;
using crowclassic::box;
using crowclassic::dim;
using crowclassic::text;

constexpr unsigned black=0, white=0xFFFFFF, muted=0x8D98BD, cloth=0x0E1428, cloak=0x0B1020,
                   edgeOff=0x2A3A6E, iconOff=0x39415F, barBg=0x05070F, quietInk=0x59648C;
// Menu > Colors.
constexpr int PARTS=5;
static const char* const partNames[PARTS]={"Accent","Trim","Ka and laser","K band","X band"};
static const unsigned char defaults[PARTS]={0,1,0,1,2};
static const unsigned pal[8]={0xFF1F33,0x18B4FF,0x3DFF6A,0xB35CFF,0xFF8A1F,0xFFDC00,0xF4EFE3,0x00D2E6};
static const char* const palNames[8]={"Sith red","Void blue","Toxic","Violet","Ember","Gold","Bone","Cyan"};

constexpr Rect menuButtonRect(){return {360,262,106,48};}
constexpr Rect piButton(){return {14,262,106,48};}
constexpr Rect muteRect(){return {10,266,92,48};}
constexpr Rect lockRect(){return {106,266,92,48};}
constexpr Rect muteWide(){return {10,266,170,48};}
constexpr Rect policeRect(){return {14,210,176,48};}      // Pi box alert: the two answers are stacked
constexpr Rect notPoliceRect(){return {14,266,176,48};}

inline bool hasMute(const Data& d){return d.mode!=Mode::Idle&&d.actions&&d.mute[0];}
inline bool hasLock(const Data& d){return hasMute(d)&&d.lock[0];}
inline Rect muteAt(const Data& d){return !hasLock(d)?muteWide():d.mode==Mode::Pi?policeRect():muteRect();}
inline Rect lockAt(const Data& d){return d.mode==Mode::Pi?notPoliceRect():lockRect();}
inline Action tapAt(const Data& d,int x,int y,bool pi=false){
 if(d.mode==Mode::Idle){
  if(pi&&piButton().contains(x,y))return Action::ManualPi;
  return menuButtonRect().contains(x,y)?Action::Menu:Action::None;
 }
 if(!hasMute(d))return Action::None;
 if(hasLock(d)&&lockAt(d).contains(x,y))return Action::Lock;
 if(muteAt(d).contains(x,y))return Action::Mute;
 if((d.mode==Mode::Detector||d.mode==Mode::Camera)&&y>=40&&y<236)return Action::Mute;
 return Action::None;
}

// Another alert shown under the main one.
struct Other{char band[8];char freq[12];};
constexpr int OTHERS=2;

struct Point{int x,y;};
// Fills a convex shape row by row, so no seams show between pieces.
template<class R> static void fill(R& g,const Point* p,int n,unsigned color){
 int top=p[0].y,bottom=p[0].y;
 for(int i=1;i<n;i++){if(p[i].y<top)top=p[i].y;if(p[i].y>bottom)bottom=p[i].y;}
 if(top<0)top=0;
 if(bottom>319)bottom=319;
 for(int y=top;y<=bottom;y++){
  int l=1000,r=-1000;
  for(int i=0;i<n;i++){
   const Point a=p[i],b=p[(i+1)%n];
   if(a.y==b.y||y<(a.y<b.y?a.y:b.y)||y>(a.y<b.y?b.y:a.y))continue;
   const int x=a.x+(b.x-a.x)*(y-a.y)/(b.y-a.y);
   if(x<l)l=x;
   if(x>r)r=x;
  }
  if(r>=l)g.nativeRect(l,y,r-l+1,1,color);
 }
}
template<class R> static void outline(R& g,const Point* p,int n,int width,unsigned color){
 for(int i=0;i<n;i++)g.nativeLine(p[i].x,p[i].y,p[(i+1)%n].x,p[(i+1)%n].y,width,color);
}
// The figure, drawn from a 1920 x 1080 drawing centred on its head, at scale pct/100.
template<class R> static void figure(R& g,int cx,int cy,int pct,unsigned edge,unsigned trim,unsigned eye,bool flare){
 auto at=[&](int x,int y){Point q={cx+(x-1380)*pct/100,cy+(y-450)*pct/100};return q;};
 const Point body[]={at(950,1080),at(1065,750),at(1200,678),at(1560,678),at(1695,750),at(1810,1080)};
 const Point hood[]={at(1380,210),at(1550,350),at(1595,565),at(1560,710),at(1380,820),at(1200,710),at(1165,565),at(1210,350)};
 const Point face[]={at(1380,320),at(1490,415),at(1505,570),at(1450,665),at(1380,705),at(1310,665),at(1255,570),at(1270,415)};
 fill(g,body,6,cloak);outline(g,body,6,2,trim);
 fill(g,hood,8,cloth);outline(g,hood,8,2,edge);
 fill(g,face,8,black);
 // Eyes: narrow while idle, wide open on an alert.
 const int up=flare?-10:0,down=flare?10:0;
 const Point left[]={at(1288,506+up),at(1355,527+up),at(1350,542+down),at(1291,525+down)};
 const Point right[]={at(1472,506+up),at(1405,527+up),at(1410,542+down),at(1469,525+down)};
 fill(g,left,4,eye);fill(g,right,4,eye);
}
template<class R> static void glow(R& g,int cx,int cy,int radius,unsigned color){
 for(int i=0;i<7;i++)g.nativeCircle(cx,cy,radius-i*radius/8,dim(color,6+i*5));
}
// A button with two cut corners.
template<class R> static void button(R& g,Rect r,const char* label,unsigned edge,unsigned back=barBg){
 constexpr int cut=9;
 const Point p[]={{r.x+cut,r.y},{r.x+r.w-1,r.y},{r.x+r.w-1,r.y+r.h-1-cut},{r.x+r.w-1-cut,r.y+r.h-1},{r.x,r.y+r.h-1},{r.x,r.y+cut}};
 fill(g,p,6,back);outline(g,p,6,2,edge);
 text(g,{r.x+5,r.y+11,r.w-10,r.h-22},label,white,1,back);
}

enum Badge{Detector,Phone,Pi,Gps,Wifi};
template<class R> static void badge(R& g,int x,Badge kind,bool on,unsigned color){
 const unsigned c=on?color:iconOff;
 const Point hex[]={{x+7,4},{x+33,4},{x+40,17},{x+33,30},{x+7,30},{x,17}};
 fill(g,hex,6,on?cloth:barBg);outline(g,hex,6,2,c);
 const int cx=x+20,cy=17;
 auto line=[&](int a,int b,int d,int e){g.nativeLine(cx+a,cy+b,cx+d,cy+e,2,c);};
 switch(kind){
  case Detector: g.nativeTriangle(cx-4,cy+3,cx+4,cy+3,cx,cy+9,c);
   line(-6,-1,0,-5);line(0,-5,6,-1);line(-10,-4,0,-10);line(0,-10,10,-4);break;
  case Phone: line(-6,-9,6,-9);line(6,-9,6,9);line(6,9,-6,9);line(-6,9,-6,-9);line(-2,5,2,5);break;
  case Pi: line(-13,0,0,-9);line(0,-9,13,0);line(13,0,0,9);line(0,9,-13,0);
   line(0,-4,0,1);line(0,4,0,5);break;
  case Gps: g.nativeTriangle(cx,cy-10,cx+7,cy+8,cx,cy+3,c);g.nativeTriangle(cx,cy-10,cx,cy+3,cx-7,cy+8,c);break;
  case Wifi: line(-11,-3,0,-10);line(0,-10,11,-3);line(-6,2,0,-2);line(0,-2,6,2);
   g.nativeTriangle(cx-4,cy+7,cx,cy+3,cx+4,cy+7,c);break;
 }
}

class Live {
 bool valid_=false;Mode last_=Mode::Idle;
public:
 unsigned char col[PARTS]={0,1,0,1,2};
 unsigned part(int i)const{return pal[col[i]&7];}
 bool piAvailable=false;
 char piLabel[12]="PI LOG";
 // Fed by the screen code.
 bool connected=false,fresh=false,linkOn=true,pairing=false,phone=false,gps=false,wifi=false;
 char volts[12]="--",heading[8]="",clock[12]="";
 Other other[OTHERS]={};
 int others=0;
 Action tap(const Data& d,int x,int y)const{return tapAt(d,x,y,piAvailable);}
 static constexpr unsigned menuTile=0x0E1428,menuButton=0x1B2344;
 static const char* title(){return "BANE COLORS";}
 const char* summary()const{return "Bane";}
 unsigned accent()const{return part(0);}
 static int count(){return PARTS;}
 static const char* name(int i){return partNames[i];}
 static int choices(int,const char* const*& names){names=palNames;return 8;}
 int get(int i)const{return col[i]&7;}
 void set(int i,int v){col[i]=v&7;invalidate();}
 unsigned valueColor(int i)const{return part(i);}
 void reset(){for(int i=0;i<PARTS;i++)col[i]=defaults[i];invalidate();}
 template<class P> void load(P& p){unsigned char t[PARTS];if(p.getBytes("bncol",t,PARTS)==PARTS)for(int i=0;i<PARTS;i++)col[i]=t[i]&7;}
 template<class P> void save(P& p)const{p.putBytes("bncol",col,PARTS);}
 void invalidate(){valid_=false;}
 // The colour of an alert: by band, else what the data says (camera, Pi box).
 unsigned bandColor(const Data& d)const{
  if(d.mode!=Mode::Detector)return d.bandColor;
  if(!strncmp(d.band,"Ka",2)||!strncmp(d.band,"La",2)||!strncmp(d.band,"LA",2))return part(2);
  if(d.band[0]=='K')return part(3);
  if(d.band[0]=='X')return part(4);
  return d.bandColor;
 }
 template<class R> void render(R& g,const Data& d,uint32_t){
  g.beginFrame();
  if(!valid_||last_!=d.mode){
   g.reset();g.nativeRect(0,0,crownative::width,crownative::height,black);
   last_=d.mode;valid_=true;
  }
  bar(g,d);
  if(d.mode==Mode::Idle)idle(g,d);else alert(g,d);
  g.endFrame();
 }
private:
 template<class R> void bar(R& g,const Data&){
  char key[64];
  snprintf(key,sizeof key,"%d%d%d%d%d|%s|%u|%u",(int)(connected&&fresh),(int)phone,(int)piAvailable,(int)gps,(int)wifi,clock,part(0),part(1));
  if(!g.changed(0,key))return;
  box(g,{0,0,480,40},black);box(g,{0,0,480,35},barBg);
  box(g,{0,35,480,2},part(0));box(g,{0,38,130,1},part(1));
  int x=8;
  badge(g,x,Detector,connected&&fresh,part(0));x+=48;
  badge(g,x,Phone,phone,part(1));x+=48;
  if(piAvailable){badge(g,x,Pi,true,part(0));x+=48;}
  badge(g,x,Gps,gps,part(1));x+=48;
  if(wifi)badge(g,x,Wifi,true,part(1));
  text(g,{384,5,88,26},clock,white,1,barBg);
 }
 template<class R> void idle(R& g,const Data& d){
  const bool linked=connected&&fresh;
  const unsigned acc=part(0),trim=part(1),ring=linked?acc:edgeOff;
  char key[96];
  snprintf(key,sizeof key,"%d|%u|%u|%d",(int)linked,acc,trim,(int)piAvailable);
  if(g.changed(1,key)){
   box(g,{124,72,232,248},black);box(g,piButton(),black);
   g.nativeRing(240,190,116,1,edgeOff);
   glow(g,240,190,108,ring);
   g.nativeRing(240,190,108,2,ring);
   figure(g,240,190,36,acc,trim,linked?acc:edgeOff,false);
   // The cloak runs under the buttons, so they are drawn again.
   button(g,menuButtonRect(),"MENU",edgeOff);
   g.changed(5,"");
  }
  const char* status=!linkOn?"RADAR LINK OFF":pairing?"PAIRING: OPEN YOUR PHONE APP":!linked?"SEARCHING FOR DETECTOR":"WATCHING";
  if(g.changed(2,status))text(g,{20,44,440,26},status,trim,1);
  snprintf(key,sizeof key,"%s|%s|%d|%d|%u",d.info,d.unit,d.logoMake,d.logoStyle,acc);
  if(g.changed(3,key)){
   const Rect m={4,100,118,80};
   box(g,m,black);
   if(d.logoMake<0||!g.nativeLogo(m.x,m.y,m.w,m.h,d.logoMake,d.logoStyle)){
    text(g,{m.x,m.y,m.w,54},d.info,white,2);
    text(g,{m.x,m.y+54,m.w,22},d.unit,muted,0);
   }
  }
  snprintf(key,sizeof key,"%s|%s",volts,heading);
  if(g.changed(4,key)){
   text(g,{358,100,118,54},volts,white,2);
   text(g,{358,154,118,22},"VOLTS",muted,0);
   text(g,{358,180,118,26},heading,muted,1);
  }
  snprintf(key,sizeof key,"%d|%s|%u",(int)piAvailable,piLabel,trim);
  if(g.changed(5,key)){
   if(piAvailable)button(g,piButton(),piLabel,trim);
  }
 }
 template<class R> void alert(R& g,const Data& d){
  const bool quiet=d.locked||d.muted;
  const unsigned acc=part(0),trim=part(1);
  const unsigned tone=quiet?quietInk:bandColor(d);
  char key[200];
  snprintf(key,sizeof key,"%u|%u|%u|%d",tone,acc,trim,(int)quiet);
  if(g.changed(10,key)){
   box(g,{198,40,282,280},black);
   glow(g,340,180,108,tone);
   figure(g,340,196,33,acc,trim,tone,!quiet);
   g.changed(11,"");
  }
  const int lit=d.meter?d.strength:0;
  snprintf(key,sizeof key,"%d|%d|%u",(int)d.meter,lit,tone);
  if(g.changed(11,key)){
   // Eight segments over the top of the head: cosine and sine (x1000) of each segment's two ends.
   static const short c[8][4]={{-875,485,-999,35},{-1000,-17,-891,-454},{-866,-500,-545,-839},{-500,-866,-52,-999},
                              {52,-999,500,-866},{545,-839,866,-500},{891,-454,1000,-17},{999,35,875,485}};
   for(int i=0;i<8;i++){
    const unsigned color=!d.meter?black:i<lit?tone:0x1B2344;
    g.nativeLine(340+c[i][0]*122/1000,180+c[i][1]*122/1000,340+c[i][2]*122/1000,180+c[i][3]*122/1000,9,color);
   }
  }
  snprintf(key,sizeof key,"%s|%u",d.band,tone);
  if(g.changed(12,key))text(g,{10,46,186,48},d.band,tone,2);
  snprintf(key,sizeof key,"%s|%d",d.frequency,(int)quiet);
  if(g.changed(13,key))text(g,{10,96,186,54},d.frequency,quiet?muted:white,2);
  snprintf(key,sizeof key,"%s|%c|%u|%d",d.units,d.direction,tone,others);
  if(g.changed(14,key)){
   box(g,{10,150,186,24},black);
   const char* way=d.direction=='F'?"AHEAD":d.direction=='R'?"BEHIND":d.direction=='S'?"SIDE":"";
   if(d.direction=='F')g.nativeTriangle(26,153,38,171,14,171,tone);
   else if(d.direction=='R')g.nativeTriangle(26,171,38,153,14,153,tone);
   else if(d.direction=='S'){g.nativeTriangle(12,162,24,153,24,171,tone);g.nativeTriangle(40,162,28,153,28,171,tone);}
   char line[40];snprintf(line,sizeof line,"%s%s%s",way,way[0]&&d.units[0]?"  ":"",d.units);
   text(g,{44,151,152,22},line,muted,1);
  }
  const bool stacked=d.mode==Mode::Pi&&hasLock(d);
  char rows[64]="";
  for(int i=0;i<others&&i<OTHERS;i++){const size_t n=strlen(rows);snprintf(rows+n,sizeof rows-n,"%s %s|",other[i].band,other[i].freq);}
  const char* note=!d.actions&&d.detail[0]?d.detail:d.state;
  snprintf(key,sizeof key,"%d|%d|%s|%s",(int)stacked,others,rows,note);
  if(g.changed(15,key)&&!stacked){
   box(g,{10,176,186,86},black);
   text(g,{10,178,186,24},note,trim,0);
   for(int i=0;i<others&&i<OTHERS;i++){
    char line[24];snprintf(line,sizeof line,"%s  %s",other[i].band,other[i].freq);
    const Rect r={14,204+i*29,176,26};
    box(g,r,cloth);
    text(g,{r.x+4,r.y+2,r.w-8,r.h-4},line,white,1,cloth);
   }
  }
  snprintf(key,sizeof key,"%d%d|%s|%s|%d|%u",(int)hasMute(d),(int)hasLock(d),d.mute,d.lock,(int)d.jamming,tone);
  if(g.changed(16,key)){
   box(g,stacked?Rect{10,206,188,110}:Rect{10,264,188,52},black);
   if(hasMute(d)){
    button(g,muteAt(d),d.mute,d.jamming?0xD02020u:acc,d.jamming?0x5A0A10u:barBg);
    if(hasLock(d))button(g,lockAt(d),d.lock,trim);
   }
  }
 }
};
}
