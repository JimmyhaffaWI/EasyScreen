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
  char clock[20]="--:--", date[32]="CLOCK NOT SET";
};
inline void clockText(Data& d,time_t now,int z=0,bool twelve=false){
 struct tm t={};if(!localDate(now,z,t))return;
 strftime(d.clock,sizeof d.clock,twelve?"%I:%M %p":"%H:%M",&t);
 if(twelve&&d.clock[0]=='0')memmove(d.clock,d.clock+1,strlen(d.clock));
 strftime(d.date,sizeof d.date,"%a, %b %d %Z",&t);
}
static constexpr unsigned white=0xF4EFE3, grey=0x777F86, lime=0xB4FF20, bg=0x0B1117;
inline const char* cardinal(int h) {
  static const char* const n[]={"N","NE","E","SE","S","SW","W","NW"};
  return h>=0&&h<8?n[h]:"--";
}
// D implements normalized 320x240 filled rect, triangle, text, dot, logo and keyed invalidation.
template<class D> void draw(D& g,const Data& d,unsigned acc) {
  char key[128],v[24],n[24];
  snprintf(key,sizeof key,"%d%d%d%d|%u",d.radar,d.phone,d.bt,d.fresh,acc);
  if(g.changed(1,key)) {
    g.rect(0,0,320,32,bg);
    const char* names[]={"RADAR","PHONE","BT"};
    const bool active[]={d.radar&&d.fresh,d.phone,d.bt};
    const int xs[]={6,100,198};
    for(int i=0;i<3;i++){g.text(xs[i],3,i==2?44:70,26,names[i],white,0);g.dot(xs[i]+(i==2?49:77),16,4,active[i]?lime:grey);}
    for(int i=0;i<3;i++)g.rect(286,9+i*6,24,2,white);
    g.rect(5,31,310,1,white);
  }
  snprintf(v,sizeof v,d.voltageValid?"%.1f V":"-- V",d.voltage);
  snprintf(key,sizeof key,"%s|%d|%d",v,d.heading,d.gps);
  if(g.changed(2,key)) {
    g.rect(0,206,320,34,bg);g.rect(5,206,310,1,white);
    g.text(5,209,70,28,cardinal(d.heading),white,0);
    g.text(80,209,160,28,v,white,0);
    g.dot(298,222,6,d.gps?lime:grey);
    g.text(256,209,30,28,"GPS",white,0);
  }
  const int p=panel(d.panel);
  snprintf(key,sizeof key,"%d|%d|%d|%d|%d|%d|%d%d%d%d%d|%s|%s|%s|%u",p,d.brand,d.logo,d.speed,d.heading,d.speedValid,d.radar,d.phone,d.bt,d.fresh,d.kmh,p==CLOCK?d.clock:"",p==CLOCK?d.date:"",p>=BRAND_COMPASS?d.model:"",acc);
  if(!g.changed(3,key))return;
  g.rect(0,32,320,174,bg);
  if(p==SPEED){
    // Sixteen segments across the upper half of the arc; no textures or frames.
    const int lit=segments(d.speed,d.speedValid,d.kmh);
    for(int i=0;i<16;i++) {
      const float a=3.14159265f*(1.f-(i+.08f)/16.f),b=3.14159265f*(1.f-(i+.92f)/16.f);
      int x1=160+(int)(118*cosf(a)),y1=179-(int)(118*sinf(a)),x2=160+(int)(118*cosf(b)),y2=179-(int)(118*sinf(b));
      int x3=160+(int)(103*cosf(b)),y3=179-(int)(103*sinf(b)),x4=160+(int)(103*cosf(a)),y4=179-(int)(103*sinf(a));
      unsigned c=i<lit?acc:grey;g.triangle(x1,y1,x2,y2,x3,y3,c);g.triangle(x1,y1,x3,y3,x4,y4,c);
    }
    if(d.speedValid)snprintf(n,sizeof n,"%d",d.speed);else strcpy(n,"--");
    g.text(85,103,150,65,n,white,2);g.text(100,170,120,26,d.kmh?"KM/H":"MPH",white,0);
  }else if(p==CLOCK){g.text(8,63,304,87,d.clock,white,2);g.text(8,151,304,32,d.date,white,0);}
  else if(p==BRAND_ONLY){
    if(g.logo(45,36,230,110,d.brand,d.logo)){g.text(8,148,304,25,brands[brand(d.brand)],white,1);if(d.model[0])g.text(8,174,304,27,d.model,white,0);}
    else{g.text(8,70,304,d.model[0]?73:103,brands[brand(d.brand)],white,2);if(d.model[0])g.text(8,148,304,34,d.model,white,0);}
  }
  else if(p==BRAND_LINKS){
    bool has=g.logo(8,35,69,42,d.brand,d.logo);
    g.text(has?78:8,35,has?234:304,d.model[0]?22:38,brands[brand(d.brand)],white,1);
    if(d.model[0])g.text(has?78:8,57,has?234:304,19,d.model,white,0);
    const char* ns[]={"Radar","Phone","Bluetooth"};const bool bs[]={d.radar&&d.fresh,d.phone,d.bt};
    for(int i=0;i<3;i++){g.text(10,80+i*37,135,32,ns[i],white,0);g.dot(152,96+i*37,4,bs[i]?lime:grey);g.text(164,80+i*37,147,32,i==2?(bs[i]?"Enabled":"Disabled"):(bs[i]?"Connected":"Disconnected"),white,0);}
  }else{
    const bool withBrand=p==BRAND_HEADING, logo=p==BRAND_COMPASS;
    if(withBrand){bool has=g.logo(8,34,65,34,d.brand,d.logo);
      g.text(has?75:8,33,has?237:304,d.model[0]?19:34,brands[brand(d.brand)],white,1);
      if(d.model[0])g.text(has?75:8,52,has?237:304,17,d.model,white,0);}
    int y=withBrand?69:47;
    g.rect(22,y+31,276,1,white);
    for(int i=0;i<5;i++){
      const int x=40+i*60;
      g.rect(x,y+27,1,9,white);
      if(d.heading>=0)g.text(x-27,y,54,25,cardinal((d.heading+i+6)%8),white,0);
    }
    if(d.heading>=0)g.triangle(160,y+23,153,y+36,167,y+36,acc);
    if(logo){if(g.logo(48,85,224,69,d.brand,d.logo)){g.text(8,155,304,23,brands[brand(d.brand)],white,1);if(d.model[0])g.text(8,180,304,23,d.model,white,0);}
      else{g.text(8,95,304,d.model[0]?65:92,brands[brand(d.brand)],white,2);if(d.model[0])g.text(8,164,304,28,d.model,white,0);}}
    else {if(d.heading>=0)snprintf(n,sizeof n,"~%d DEG",d.heading*45);else strcpy(n,"--");g.text(8,y+42,304,82,n,white,2);}
  }
}
}
