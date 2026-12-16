// Strata: shared layout, optional vehicle logos, no detector protocol changes.
#pragma once
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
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
  char pi[12]=""; unsigned piColor=0x8FB6FF;
  char clock[20]="--:--", date[32]="CLOCK NOT SET";
};
inline void clockText(Data& d,time_t now,int z=0,bool twelve=false){
 struct tm t={};if(!localDate(now,z,t))return;
 strftime(d.clock,sizeof d.clock,twelve?"%I:%M %p":"%H:%M",&t);
 if(twelve&&d.clock[0]=='0')memmove(d.clock,d.clock+1,strlen(d.clock));
 strftime(d.date,sizeof d.date,"%a, %b %d %Z",&t);
}
static constexpr unsigned white=0xFFFFFF, grey=0x777F86, lime=0x40FF40, bg=0x000000;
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
template<class D> void draw(D& g,const Data& d,unsigned acc) {
  char key[128],v[24],n[24];
  snprintf(key,sizeof key,"%d%d%d%d|%u",d.radar,d.phone,d.bt,d.fresh,acc);
  if(g.changed(1,key)) {
    g.rect(0,0,320,32,bg);
    const char* names[]={"RADAR","PHONE","BT"};
    const bool active[]={d.radar&&d.fresh,d.phone,d.bt};
    const int xs[]={6,100,198};
    for(int i=0;i<3;i++){g.text(xs[i],6,i==2?44:70,19,names[i],white,0);g.dot(xs[i]+(i==2?49:77),16,3,active[i]?lime:grey);}
    for(int i=0;i<3;i++)g.rect(286,9+i*6,24,2,white);
    g.rect(5,31,310,1,white);
  }
  snprintf(v,sizeof v,d.voltageValid?"%.1f V":"-- V",d.voltage);
  snprintf(key,sizeof key,"%s|%d|%d|%s|%u",v,d.heading,d.gps,d.pi,d.piColor);
  if(g.changed(2,key)) {
    g.rect(0,206,320,34,bg);g.rect(5,206,310,1,white);
    g.text(5,213,70,20,cardinal(d.heading),white,0);
    g.text(80,213,d.pi[0]?84:160,20,v,white,0);
    if(d.pi[0])g.text(166,213,76,20,d.pi,d.piColor,0);
    g.dot(298,222,4,d.gps?lime:grey);
    g.text(249,213,39,20,"GPS",white,0);
  }
  const int p=panel(d.panel);
  snprintf(key,sizeof key,"%d|%d|%d|%d|%d|%d|%d%d%d%d%d|%s|%s|%s|%u",p,d.brand,d.logo,d.speed,d.heading,d.speedValid,d.radar,d.phone,d.bt,d.fresh,d.kmh,p==CLOCK?d.clock:"",p==CLOCK?d.date:"",p>=BRAND_COMPASS?d.model:"",acc);
  if(!g.changed(3,key))return;
  g.rect(0,32,320,174,bg);
  if(p==SPEED){
    // Sixteen segments across the upper half of the arc; no textures or frames.
    const int lit=segments(d.speed,d.speedValid,d.kmh);
    for(int i=0;i<16;i++) {
      const float a=3.14159265f*(1.f-(i)/16.f),b=3.14159265f*(1.f-(i+1.f)/16.f);
      int x1=160+(int)(118*cosf(a)),y1=179-(int)(118*sinf(a)),x2=160+(int)(118*cosf(b)),y2=179-(int)(118*sinf(b));
      int x3=160+(int)(111*cosf(b)),y3=179-(int)(111*sinf(b)),x4=160+(int)(111*cosf(a)),y4=179-(int)(111*sinf(a));
      unsigned c=i<lit?acc:0x293037;g.triangle(x1,y1,x2,y2,x3,y3,c);g.triangle(x1,y1,x3,y3,x4,y4,c);
    }
    for(int i=0;i<=48;i++){
      float a=3.14159265f*i/48.f;
      int r=i%4?101:94;
      int x=160+(int)(106*cosf(a)),y=179-(int)(106*sinf(a));
      g.triangle(x,y,x+1,y+1,160+(int)(r*cosf(a)),179-(int)(r*sinf(a)),i%4?grey:white);
    }
    if(d.speedValid)snprintf(n,sizeof n,"%d",d.speed);else strcpy(n,"--");
    g.text(85,103,150,65,n,white,2);g.text(100,170,120,26,d.kmh?"KM/H":"MPH",white,0);
  }else if(p==CLOCK){g.text(8,63,304,87,d.clock,white,2);g.text(8,151,304,32,d.date,white,0);}
  else if(p==BRAND_ONLY){
    vehicle(g,d,p);
  }
  else if(p==BRAND_LINKS){
    vehicle(g,d,p);
    const char* ns[]={"Radar","Phone","Bluetooth"};const bool bs[]={d.radar&&d.fresh,d.phone,d.bt};
    for(int i=0;i<3;i++){g.text(10,80+i*37,135,32,ns[i],white,0);g.dot(152,96+i*37,4,bs[i]?lime:grey);g.text(164,80+i*37,147,32,i==2?(bs[i]?"Enabled":"Disabled"):(bs[i]?"Connected":"Disconnected"),white,0);}
  }else{
    const bool withBrand=p==BRAND_HEADING, logo=p==BRAND_COMPASS;
    if(withBrand)vehicle(g,d,p);
    int y=withBrand?77:47;
    for(int i=-22;i<=22;i++)if(i%10)g.rect(160+i*6,y+30,1,i%5?5:8,grey);
    for(int i=0;i<5;i++){
      const int x=40+i*60;
      g.rect(x,y+26,2,12,white);
      if(d.heading>=0)g.text(x-27,y,54,25,cardinal((d.heading+i+6)%8),white,0);
    }
    if(d.heading>=0)g.triangle(160,y+36,153,y+48,167,y+48,acc);
    if(logo)vehicle(g,d,p);
    else {if(d.heading>=0)snprintf(n,sizeof n,"~%d DEG",d.heading*45);else strcpy(n,"--");g.text(8,y+51,304,74,n,white,2);}
  }
}
}
