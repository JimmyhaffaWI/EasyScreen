// Strata: shared layout, optional vehicle logos, no detector protocol changes.
#pragma once
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <cstdint>
#include "strata_clock.h"
namespace strata {
// The idle screen's "+PI" mark (and the Pi hint in the same spot) is the manual POLICE tag. 320x240 coordinates;
// wider than the text so it can be hit in a moving car, and below the panel-cycling area (y < 206).
inline bool piTagHit(int x,int y){return x>=112&&x<264&&y>=206&&y<240;}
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
#include "strata_style.h"
static constexpr unsigned white=style::white, grey=style::grey, lime=style::lime, bg=style::bg;
enum PiMode { STANDARD, DETAILED, MINIMAL };
static const char* const piModes[]={"Standard","Detailed","Minimal"};
static constexpr auto& palette=style::accentPalette;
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
template<class D> void vehicle(D& g,const Data& d,int panelId){
  const int make=brand(d.brand);
  const bool full=panelId==BRAND_ONLY, compass=panelId==BRAND_COMPASS;
  const bool showModel=compass && d.model[0];
  const int cy=full?style::brandOnlyY:compass?(showModel?style::compassModelY:style::compassY):panelId==BRAND_LINKS?style::linksY:style::headingY;
  const BadgeSize box=d.logo==CUSTOM_2?style::customBadge:badges[make];
  const int w=full?box.w:compass?box.compassW:box.compassW*3/4;
  const int h=full?box.h:compass?box.compassH:34;
  if((make==8 && d.logo==MAKE_LOGO)||d.logo==CUSTOM_1)
    dodgeMark(g,cy,full?style::wordmarkFull:compass?style::wordmarkCompass:style::wordmarkSmall);
  else if(!g.logo(160-w/2,cy-h/2,w,h,make,d.logo)){
    const int line=full?80:compass?48:32;
    g.text(10,cy-line/2,300,line,brands[make],white,full?2:1);
  }
  if(showModel)g.text(style::modelX,style::modelY,style::modelW,style::modelH,d.model,white,0);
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
  const int y=style::menuY(i);
  g.rect(0,y,style::menuWidth,style::menuHeight,bg);
  g.rowText(style::menuTitleX,y+style::menuTextY,style::menuTitleW,style::menuTextH,title,white,1);
  g.text(style::menuValueX,y+style::menuTextY,style::menuValueW,style::menuTextH,value,acc,0);
  g.triangle(style::menuArrowX,y+style::menuArrowTop,style::menuArrowTipX,y+style::menuArrowMid,style::menuArrowX,y+style::menuArrowBottom,white);
  g.rect(style::menuDividerX,y+style::menuHeight-1,style::menuDividerW,1,grey);
}
// Full-width alert layout from the approved mockup. Each region has its own dirty key.
struct Warning {
  char title[48]="", note[48]="";
  char dir='N'; int strength=0;
  unsigned color=lime; bool bar=true;
  const char* mute="MUTE"; const char* lock="";
};
template<class D> void warning(D& g,const Data& d,const Warning& w,unsigned acc,bool splitHeader=false,bool incrementalMeter=false){
  header(g,d,acc,splitHeader);
  char k[96];
  snprintf(k,sizeof k,"%s|%u",w.title,w.color);
  if(g.changed(4,k)){style::alertBanner(g,w.title,w.color,contrast(w.color));}
  snprintf(k,sizeof k,"%c|%u",w.dir,w.color);
  if(g.changed(5,k)){
    g.rect(0,79,320,81,bg);
    const unsigned f=w.dir=='F'?w.color:grey, r=w.dir=='R'?w.color:grey, s=w.dir=='S'?w.color:grey;
    style::alertArrows(g,f,r,s);
  }
  snprintf(k,sizeof k,"%d|%d|%u",w.strength,w.bar,w.color);
  const bool meterFrame=incrementalMeter&&g.changed(31,"alert-meter");
  static int previousLit=0;
  static bool previousVisible=false;
  static unsigned previousColor=0;
  if(g.changed(6,k)||meterFrame){
    const int lit=w.strength<0?0:w.strength>8?16:w.strength*2;
    if(!incrementalMeter||meterFrame||previousVisible!=w.bar||previousColor!=w.color)
      style::alertMeter(g,w.bar,lit,w.color);
    else if(w.bar)for(int i=0;i<16;i++)
      if((i<lit)!=(i<previousLit))g.rect(10+i*19,163,16,18,i<lit?w.color:grey);
    if(incrementalMeter){previousLit=lit;previousVisible=w.bar;previousColor=w.color;}
  }
  snprintf(k,sizeof k,"%s|%s|%u",w.note,d.pi,d.piColor);
  if(g.changed(8,k)){
    style::alertNote(g,w.note,d.pi,d.piColor);
  }
  snprintf(k,sizeof k,"%s|%s",w.mute,w.lock);
  if(g.changed(7,k)){
    style::alertButtons(g,w.mute,w.lock);
  }
}
template<class D> void draw(D& g,const Data& d,unsigned acc,bool splitHeader=false,bool incrementalArc=false) {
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
    static int previousLit=-1;
    static unsigned previousAccent=0;
    if(g.changed(10,key)||frame){
      // Identical opaque triangles overwrite the old segments without a black
      // intermediate frame; the tick marks do not need to be repainted.
      for(int i=0;i<16;i++) {
        // Adjacent triangles share rasterized edges: repaint the next segment in original draw order.
        if(incrementalArc&&!frame&&previousLit>=0&&previousAccent==acc&&((i<lit)==(i<previousLit))&&i!=(lit>previousLit?lit:previousLit))continue;
        const float a=3.14159265f*(1.f-i/16.f),b=3.14159265f*(1.f-(i+1.f)/16.f);
        int x1=160+(int)(118*cosf(a)),y1=179-(int)(118*sinf(a)),x2=160+(int)(118*cosf(b)),y2=179-(int)(118*sinf(b));
        int x3=160+(int)(111*cosf(b)),y3=179-(int)(111*sinf(b)),x4=160+(int)(111*cosf(a)),y4=179-(int)(111*sinf(a));
        unsigned c=i<lit?acc:0x293037;g.triangle(x1,y1,x2,y2,x3,y3,c);g.triangle(x1,y1,x3,y3,x4,y4,c);
      }
    }
    previousLit=lit;previousAccent=acc;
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
