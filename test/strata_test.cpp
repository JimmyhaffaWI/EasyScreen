#include "../src/boards/strata_layout.h"
#include <cassert>
#include "../src/boards/crowpanel/strata_geometry.h"
#include <cstdio>
#include <string>
struct Sink {
  bool changed(int,const char*){return true;}
  void rect(int x,int y,int w,int h,unsigned){assert(x>=0&&y>=0&&w>0&&h>0&&x+w<=320&&y+h<=240);}
  void dot(int x,int y,int r,unsigned){assert(x-r>=0&&x+r<320&&y-r>=0&&y+r<240);}
  void triangle(int x,int y,int a,int b,int c,int d,unsigned){assert(x>=0&&x<320&&y>=0&&y<240&&a>=0&&a<320&&b>=0&&b<240&&c>=0&&c<320&&d>=0&&d<240);}
  bool logo(int x,int y,int w,int h,int,int style){rect(x,y,w,h,0);return style!=strata::TEXT_ONLY;}
  void textBg(int x,int y,int w,int h,const char* s,unsigned c,int size,unsigned){text(x,y,w,h,s,c,size);}
  void rowText(int x,int y,int w,int h,const char* s,unsigned c,int size){text(x,y,w,h,s,c,size);}
  void text(int x,int y,int w,int h,const char* s,unsigned,int){rect(x,y,w,h,0);assert(s&&strlen(s)<64);}
};
int main(){
  assert(crowstrata::x(320)==480 && crowstrata::y(240)==320);
  for(int x=0;x<320;x++)for(int p=crowstrata::x(x);p<crowstrata::x(x+1);p++)assert(crowstrata::logicalX(p)==x);
  for(int y=0;y<240;y++)for(int p=crowstrata::y(y);p<crowstrata::y(y+1);p++)assert(crowstrata::logicalY(p)==y);
  assert(strata::panel(-1)==0&&strata::panel(99)==0);
  assert(strata::brand(-1)==0&&strata::brand(99)==0);
  assert(strata::heading("NW")==7&&strata::heading("")==-1);
  assert(strata::segments(0,true,false)==0);
  assert(strata::segments(64,false,false)==0);
  assert(strata::segments(120,true,false)==16);
  assert(strata::segments(200,true,true)==16);
  strata::Data d;strata::clockText(d,0);assert(!strcmp(d.clock,"--:--"));
  strata::clockText(d,1797417600);assert(strstr(d.date,"UTC"));
  time_t winter=0,summer=0;
  assert(strata::parseLocal("202612161230",2,winter));
  assert(strata::parseLocal("202607161230",2,summer));
  strata::Data w,su;
  strata::clockText(w,winter,2,true);strata::clockText(su,summer,2,false);
  assert(!strcmp(w.clock,"12:30 PM")&&strstr(w.date,"CST"));
  assert(!strcmp(su.clock,"12:30")&&strstr(su.date,"CDT"));
  strata::Data utc;strata::clockText(utc,winter);assert(!strcmp(utc.clock,"18:30"));
  assert(!strata::parseLocal("202602301200",2,winter));
  assert(!strata::parseLocal("202603080230",2,winter)); // nonexistent DST spring-forward time
  assert(!strata::parseLocal("202612162460",2,winter));
  assert(!strata::parseLocal("bad",2,winter));
  assert(strata::logoStyle(99)==strata::MAKE_LOGO);
  Sink s;
  for(int p=0;p<strata::PANEL_COUNT;p++){d.panel=p;for(int b=0;b<strata::MAKE_COUNT;b++){d.brand=b;for(int style=0;style<strata::LOGO_STYLE_COUNT;style++){d.logo=style;for(int h=-1;h<8;h++){d.heading=h;strata::draw(s,d,strata::lime);}}}}
  strcpy(d.pi,"+PI ?"); strata::draw(s,d,strata::lime);
  d.pi[0]=0;strata::draw(s,d,strata::lime);
  assert(strata::piMode(99)==strata::STANDARD&&strata::colorIndex(99)==0);
  assert(strata::contrast(strata::lime)==strata::bg);
  strata::Warning warn;strcpy(warn.title,"Ka 34.700 GHz");
  for(char dir:std::string("FRSN"))for(int level=0;level<=8;level++){warn.dir=dir;warn.strength=level;strata::warning(s,d,warn,strata::lime);}
  warn.lock="LOCK OUT";strcpy(warn.note,"MUTED");strata::warning(s,d,warn,strata::lime);
  for(int r=0;r<6;r++)strata::menuRow(s,r,"Settings","Value",strata::lime);
  puts("Strata layout tests passed");
}
