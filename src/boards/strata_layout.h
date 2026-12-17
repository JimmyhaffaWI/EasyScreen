// Strata: shared layout, optional vehicle logos, no detector protocol changes.
#pragma once
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <cstdint>
#include "strata_clock.h"
namespace strata {
enum Panel { SPEED, COMPASS, CLOCK, BRAND_COMPASS, BRAND_HEADING, BRAND_LINKS, BRAND_ONLY, PANEL_COUNT };
static const char* const panels[]={"Arc speedometer","Compass","Clock","Brand + compass","Brand + heading","Brand + connections","Brand only"};
// Same make index as the original Strata release; persisted values remain compatible.
static const char* const brands[]={"None","Acura","Audi","BMW","Buick","Cadillac","Chevrolet","Chrysler","Dodge","Ferrari","Ford","Honda","Hyundai","Infiniti","Jaguar","Jeep","Kia","Lamborghini","Land Rover","Lexus","Lincoln","Mazda","Mercedes-Benz","Mitsubishi","Nissan","Porsche","Ram","Subaru","Tesla","Toyota","Volkswagen","Volvo"};
enum { MAKE_COUNT=sizeof brands/sizeof brands[0] };
enum LogoStyle { MAKE_LOGO,TEXT_ONLY,CUSTOM_1,CUSTOM_2,LOGO_STYLE_COUNT };
static const char* const logoStyles[]={"Make logo","Text only","Dodge logo","Dodge R/T logo"};
inline int logoStyle(int n){return n>=0&&n<LOGO_STYLE_COUNT?n:MAKE_LOGO;}
inline int panel(int n) { return n>=0&&n<PANEL_COUNT?n:SPEED; }
inline int brand(int n) { return n>=0&&n<MAKE_COUNT?n:0; }
inline int heading(const char* s) {
  static const char* const names[]={"N","NE","E","SE","S","SW","W","NW"};
  for(int i=0;i<8;i++) if(!strcmp(s,names[i])) return i;
  return -1;
}
inline int segments(int speed, bool valid, bool kmh) {
  if(!valid || speed<=0) return 0;
  int cap=kmh?200:120;
  return speed>=cap?16:(speed*16+cap-1)/cap;
}
struct Data {
  int panel=0, brand=0, logo=MAKE_LOGO, speed=0, heading=-1;
  bool speedValid=false, kmh=false, fresh=false, radar=false, phone=false, bt=false, gps=false, voltageValid=false;
  float voltage=0;
  char model[24]="";
  char pi[12]="", hint[22]=""; unsigned piColor=0x8FB6FF;
  char clock[20]="--:--", date[32]="CLOCK NOT SET";
};
inline void clockText(Data& d,time_t now,int z=0,bool twelve=false){
 struct tm t={};if(!localDate(now,z,t))return;
 strftime(d.clock,sizeof d.clock,twelve?"%I:%M %p":"%H:%M",&t);
 if(twelve&&d.clock[0]=='0')memmove(d.clock,d.clock+1,strlen(d.clock));
 strftime(d.date,sizeof d.date,"%a, %b %d %Z",&t);
}
static constexpr unsigned white=0xFFFFFF, grey=0x777F86, lime=0xB3FF18, bg=0x000000;
enum PiMode { STANDARD, DETAILED, MINIMAL };
static const char* const piModes[]={"Standard","Detailed","Minimal"};
static constexpr unsigned palette[]={lime,0x2A7FFF,0xFFB000,0x2FD35A,0xFF5FB4,0xA8A8A8,0xFF2A1E,0xFFFFFF,0xA35BFF,0x00D2E6};
static const char* const colorNames[]={"Lime","Blue","Amber","Green","Pink","Gray","Red","White","Violet","Cyan"};
enum { COLOR_COUNT=sizeof palette/sizeof palette[0] };
inline int colorIndex(int n){return n>=0&&n<COLOR_COUNT?n:0;}
inline int piMode(int n){return n>=0&&n<3?n:STANDARD;}
inline unsigned contrast(unsigned c){return (((c>>16)&255)*299+((c>>8)&255)*587+(c&255)*114)>145000?bg:white;}

inline const char* cardinal(int h) {
  static const char* const n[]={"N","NE","E","SE","S","SW","W","NW"};
  return h>=0&&h<8?n[h]:"--";
}
// D implements normalized 320x240 filled rect, triangle, text, dot, logo and keyed invalidation.
// Coordinates in a 260 x 32 wordmark. Use the board's native triangles.
template<class D> void dodgeMark(D& g,int cy,int width){
  auto quad=[&](int left,int top,int right,int bottom,unsigned color){
    auto X=[&](int x,int y){return 160+((x-130)*2+16-y)*width/520;};
    auto Y=[&](int y){return cy+(y-16)*width/260;};
    int a=X(left,top),b=X(right,top),c=X(right,bottom),e=X(left,bottom);
    int t=Y(top),u=Y(bottom);
    g.triangle(a,t,b,t,c,u,color);
    g.triangle(a,t,c,u,e,u,color);
  };
  for(int i=0;i<5;i++){
    int x=8+41*i;
    bool round=i==1||i==3;
    quad(x+(round?7:0),5,x+(i==4?36:30),10,white);
    quad(x+(round?7:0),22,x+(i==4?36:32),27,white);
    quad(x,round?10:5,x+9,round?22:27,white);
    if(round){
      quad(x+3,7,x+10,12,white);
      quad(x+3,20,x+10,25,white);
    }
    if(i<4)quad(x+28,i==3?15:9,x+36,23,white);
    if(i<4){
      quad(x+26,7,x+34,10,white);
      quad(x+26,22,x+34,25,white);
    }
    if(i>=3)quad(x+(i==3?17:6),14,x+(i==3?36:31),18,white);
  }
  quad(215,0,230,32,0xFF2018);
  quad(235,0,250,32,0xFF2018);
}
// Maximum badge boxes in brand order. Board adapters preserve the image ratio.
// The compass column leaves room below the tape for one aligned model line.
struct BadgeSize { unsigned char w,h,compassW,compassH; };
static constexpr BadgeSize badges[]={
  {192,96,150,62}, // None
  {138,104,88,66}, // Acura
  {216,84,150,56}, // Audi
  {104,104,66,66}, // BMW
  {126,104,82,66}, // Buick
  {178,90,124,62}, // Cadillac
  {220,78,154,54}, // Chevrolet
  {240,60,184,42}, // Chrysler
  {248,40,198,32}, // Dodge
  {96,114,58,68}, // Ferrari
  {196,86,132,58}, // Ford
  {126,102,82,66}, // Honda
  {172,94,116,62}, // Hyundai
  {154,104,96,66}, // Infiniti
  {204,86,144,60}, // Jaguar
  {190,82,134,58}, // Jeep
  {212,60,152,44}, // Kia
  {110,110,68,68}, // Lamborghini
  {168,92,114,62}, // Land Rover
  {146,104,92,66}, // Lexus
  {64,124,36,68}, // Lincoln
  {134,104,84,66}, // Mazda
  {110,106,68,66}, // Mercedes-Benz
  {126,108,78,66}, // Mitsubishi
  {128,104,82,66}, // Nissan
  {94,112,56,68}, // Porsche
  {110,108,68,68}, // Ram
  {172,94,114,62}, // Subaru
  {116,108,72,66}, // Tesla
  {154,100,100,66}, // Toyota
  {106,106,66,66}, // Volkswagen
  {112,106,70,66}  // Volvo
};
static_assert(sizeof badges/sizeof badges[0]==MAKE_COUNT,"Update Strata badge sizes");
template<class D> void vehicle(D& g,const Data& d,int panelId){
  const int make=brand(d.brand);
  const bool full=panelId==BRAND_ONLY, compass=panelId==BRAND_COMPASS;
  const bool showModel=compass && d.model[0];
  const int cy=full?119:compass?(showModel?133:151):panelId==BRAND_LINKS?57:54;
  const BadgeSize box=d.logo==CUSTOM_2?BadgeSize{210,104,144,64}:badges[make];
  const int w=full?box.w:compass?box.compassW:box.compassW*3/4;
  const int h=full?box.h:compass?box.compassH:34;
  if((make==8 && d.logo==MAKE_LOGO)||d.logo==CUSTOM_1)
    dodgeMark(g,cy,full?260:compass?198:156);
  else if(!g.logo(160-w/2,cy-h/2,w,h,make,d.logo)){
    const int line=full?80:compass?48:32;
    g.text(10,cy-line/2,300,line,brands[make],white,full?2:1);
  }
  if(showModel)g.text(12,172,296,24,d.model,white,0);
}
// CYD idle refresh gate; unsigned subtraction handles millis() rollover.
struct IdleRefresh {
  uint32_t last=0;
  bool active=false;
  bool allow(uint32_t now,bool idle,bool invalidated){
    if(!idle){active=false;return true;}
    if(!active||invalidated||uint32_t(now-last)>=100){active=true;last=now;return true;}
    return false;
  }
};
template<class D> void header(D& g,const Data& d,unsigned acc,bool split=false) {
  if(split){
    // CYD only: labels/menu stay on screen; overwrite each dot in place.
    const bool frame=g.changed(1,"header");
    const char* names[]={"RADAR","PHONE","BT"};
    const bool active[]={d.radar&&d.fresh,d.phone,d.bt};
    const int xs[]={6,100,198}, keys[]={22,23,0};
    if(frame){
      g.rect(0,0,320,32,bg);
      for(int i=0;i<3;i++)g.text(xs[i],6,i==2?44:70,19,names[i],white,0);
      for(int i=0;i<3;i++)g.rect(286,9+i*6,24,2,white);
      g.rect(5,31,310,1,white);
    }
    for(int i=0;i<3;i++){
      const unsigned color=active[i]?acc:grey;
      char dotKey[16];snprintf(dotKey,sizeof dotKey,"%u",color);
      if(g.changed(keys[i],dotKey)||frame)g.dot(xs[i]+(i==2?49:77),16,4,color);
    }
    return;
  }
  char key[48]; snprintf(key,sizeof key,"%d%d%d%d|%u",d.radar,d.phone,d.bt,d.fresh,acc);
  if(g.changed(1,key)) {
    g.rect(0,0,320,32,bg);
    const char* names[]={"RADAR","PHONE","BT"};
    const bool active[]={d.radar&&d.fresh,d.phone,d.bt};
    const int xs[]={6,100,198};
    for(int i=0;i<3;i++){g.text(xs[i],6,i==2?44:70,19,names[i],white,0);g.dot(xs[i]+(i==2?49:77),16,4,active[i]?acc:grey);}
    for(int i=0;i<3;i++)g.rect(286,9+i*6,24,2,white);
    g.rect(5,31,310,1,white);
  }
}
// Six readable full-width menu rows; the second and third pages preserve the existing utilities.
template<class D> void menuRow(D& g,int i,const char* title,const char* value,unsigned acc){
  const int y=33+i*34;
  g.rect(0,y,320,34,bg);
  g.rowText(12,y+1,186,31,title,white,1);
  g.text(198,y+1,91,31,value,acc,0);
  g.triangle(298,y+10,305,y+17,298,y+24,white);
  g.rect(5,y+33,310,1,grey);
}
// Full-width alert layout from the approved mockup. Each region has its own dirty key.
struct Warning {
  char title[48]="", note[48]="";
  char dir='N'; int strength=0;
  unsigned color=lime; bool bar=true;
  const char* mute="MUTE"; const char* lock="";
};
template<class D> void warning(D& g,const Data& d,const Warning& w,unsigned acc,bool splitHeader=false){
  header(g,d,acc,splitHeader);
  char k[96];
  snprintf(k,sizeof k,"%s|%u",w.title,w.color);
  if(g.changed(4,k)){g.rect(4,39,312,36,w.color);g.textBg(8,39,304,36,w.title,contrast(w.color),1,w.color);}
  snprintf(k,sizeof k,"%c|%u",w.dir,w.color);
  if(g.changed(5,k)){
    g.rect(0,79,320,81,bg);
    const unsigned f=w.dir=='F'?w.color:grey, r=w.dir=='R'?w.color:grey, s=w.dir=='S'?w.color:grey;
    g.triangle(20,117,55,82,90,117,f);g.rect(42,117,26,39,f);
    g.triangle(111,119,133,99,133,139,s);g.rect(133,110,18,18,s);
    g.triangle(209,119,187,99,187,139,s);g.rect(169,110,18,18,s);
    g.rect(252,82,26,39,r);g.triangle(230,121,300,121,265,156,r);
  }
  snprintf(k,sizeof k,"%d|%d|%u",w.strength,w.bar,w.color);
  if(g.changed(6,k)){
    g.rect(0,160,320,23,bg);
    if(w.bar)for(int i=0;i<16;i++)g.rect(10+i*19,163,16,18,i<w.strength*2?w.color:grey);
  }
  snprintf(k,sizeof k,"%s|%s|%u",w.note,d.pi,d.piColor);
  if(g.changed(8,k)){
    g.rect(0,183,320,18,bg);
    if(w.note[0])g.text(4,183,d.pi[0]?208:312,18,w.note,white,0);
    if(d.pi[0])g.text(216,183,100,18,d.pi,d.piColor,0);
  }
  snprintf(k,sizeof k,"%s|%s",w.mute,w.lock);
  if(g.changed(7,k)){
    g.rect(0,202,320,38,bg);g.rect(5,202,310,1,white);
    if(w.lock[0]){g.rect(159,203,1,37,white);g.text(4,204,151,36,w.mute,white,1);g.text(165,204,151,36,w.lock,white,1);}
    else g.text(4,204,312,36,w.mute,white,1);
  }
}
template<class D> void draw(D& g,const Data& d,unsigned acc,bool splitHeader=false) {
  char key[96],v[24],n[24];
  header(g,d,acc,splitHeader);
  // Keep independent dirty keys for visible fields. Raw telemetry must never
  // invalidate the vehicle logo or a panel that does not display that value.
  const bool footer=g.changed(2,"footer");
  if(footer){g.rect(0,206,320,34,bg);g.rect(5,206,310,1,white);}
  if(g.changed(14,cardinal(d.heading))||footer)g.text(5,213,55,20,cardinal(d.heading),white,0);
  const int info=d.hint[0]?2:d.pi[0]?1:0;
  snprintf(key,sizeof key,"%d",info);
  const bool footerLayout=g.changed(15,key);
  if(footerLayout&&!footer)g.rect(60,213,184,20,bg);
  snprintf(v,sizeof v,d.voltageValid?"%.1f V":"-- V",d.voltage);
  if(g.changed(16,v)||footer||footerLayout)g.text(60,213,info==2?60:info==1?104:180,20,v,white,0);
  snprintf(key,sizeof key,"%s|%u",info==2?d.hint:info==1?d.pi:"",info?d.piColor:0);
  if(g.changed(17,key)||footer||footerLayout){
    if(info==2)g.text(121,213,120,20,d.hint,d.piColor,0);
    if(info==1)g.text(166,213,76,20,d.pi,d.piColor,0);
  }
  snprintf(key,sizeof key,"%u",d.gps?acc:grey);
  if(g.changed(18,key)||footer){g.dot(298,222,4,d.gps?acc:grey);g.text(249,213,39,20,"GPS",white,0);}

  const int p=panel(d.panel);
  snprintf(key,sizeof key,"%d",p);
  const bool frame=g.changed(3,key);
  if(frame)g.rect(0,32,320,174,bg); // only entering a different panel or an invalidated screen
  if(p==SPEED){
    const int lit=segments(d.speed,d.speedValid,d.kmh);
    snprintf(key,sizeof key,"%d|%u",lit,acc);
    if(g.changed(10,key)||frame){
      // Identical opaque triangles overwrite the old segments without a black
      // intermediate frame; the tick marks do not need to be repainted.
      for(int i=0;i<16;i++) {
        const float a=3.14159265f*(1.f-i/16.f),b=3.14159265f*(1.f-(i+1.f)/16.f);
        int x1=160+(int)(118*cosf(a)),y1=179-(int)(118*sinf(a)),x2=160+(int)(118*cosf(b)),y2=179-(int)(118*sinf(b));
        int x3=160+(int)(111*cosf(b)),y3=179-(int)(111*sinf(b)),x4=160+(int)(111*cosf(a)),y4=179-(int)(111*sinf(a));
        unsigned c=i<lit?acc:0x293037;g.triangle(x1,y1,x2,y2,x3,y3,c);g.triangle(x1,y1,x3,y3,x4,y4,c);
      }
    }
    if(frame)for(int i=0;i<=48;i++){
      float a=3.14159265f*i/48.f;
      int r=i%4?101:94;
      int x=160+(int)(106*cosf(a)),y=179-(int)(106*sinf(a));
      g.triangle(x,y,x+1,y+1,160+(int)(r*cosf(a)),179-(int)(r*sinf(a)),i%4?grey:white);
    }
    if(d.speedValid)snprintf(n,sizeof n,"%d",d.speed);else strcpy(n,"--");
    if(g.changed(11,n)||frame)g.text(85,103,150,65,n,white,2);
    if(g.changed(12,d.kmh?"KM/H":"MPH")||frame)g.text(100,170,120,26,d.kmh?"KM/H":"MPH",white,0);
    return;
  }
  if(p==CLOCK){
    if(g.changed(10,d.clock)||frame)g.text(8,63,304,87,d.clock,white,2);
    if(g.changed(11,d.date)||frame)g.text(8,151,304,32,d.date,white,0);
    return;
  }
  if(p>=BRAND_COMPASS){
    snprintf(key,sizeof key,"%d|%d|%s",d.brand,d.logo,p==BRAND_COMPASS?d.model:"");
    if(g.changed(13,key)||frame){
      if(!frame){
        const int y=p==BRAND_COMPASS?96:32;
        const int end=p==BRAND_HEADING||p==BRAND_LINKS?77:206;
        g.rect(0,y,320,end-y,bg);
      }
      vehicle(g,d,p);
    }
  }
  if(p==BRAND_ONLY)return;
  if(p==BRAND_LINKS){
    const char* ns[]={"Radar","Phone","Bluetooth"};const bool bs[]={d.radar&&d.fresh,d.phone,d.bt};
    for(int i=0;i<3;i++)if(g.changed(19+i,bs[i]?"1":"0")||frame){
      if(frame)g.text(10,80+i*37,135,32,ns[i],white,0);
      g.dot(152,96+i*37,4,bs[i]?lime:grey);
      g.text(164,80+i*37,147,32,i==2?(bs[i]?"Enabled":"Disabled"):(bs[i]?"Connected":"Disconnected"),white,0);
    }
    return;
  }
  const bool withBrand=p==BRAND_HEADING, logo=p==BRAND_COMPASS;
  const int y=withBrand?77:47;
  if(frame){
    for(int i=-22;i<=22;i++)if(i%10)g.rect(160+i*6,y+30,1,i%5?5:8,grey);
    for(int i=0;i<5;i++)g.rect(40+i*60,y+26,2,12,white);
  }
  snprintf(key,sizeof key,"%d",d.heading);
  const bool headingChanged=g.changed(10,key);
  if(headingChanged||frame)for(int i=0;i<5;i++)
    g.text(40+i*60-27,y,54,25,d.heading>=0?cardinal((d.heading+i+6)%8):"",white,0);
  snprintf(key,sizeof key,"%d|%u",d.heading>=0,d.heading>=0?acc:0);
  if(g.changed(11,key)||frame){
    if(d.heading>=0)g.triangle(160,y+36,153,y+48,167,y+48,acc);
    else if(!frame){g.rect(153,y+36,15,13,bg);g.rect(160,y+26,2,12,white);}
  }
  if(!logo&&(headingChanged||frame)){
    if(d.heading>=0)snprintf(n,sizeof n,"~%d DEG",d.heading*45);else strcpy(n,"--");
    g.text(8,y+51,304,74,n,white,2);
  }
}
}
