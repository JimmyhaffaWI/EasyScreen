#include "../src/boards/strata_layout.h"
#include <cassert>
#include <cstdio>
#include <string>
struct Sink {
  bool changed(int,const char*){return true;}
  void rect(int x,int y,int w,int h,unsigned){assert(x>=0&&y>=0&&w>0&&h>0&&x+w<=320&&y+h<=240);}
  void dot(int x,int y,int r,unsigned){assert(x-r>=0&&x+r<320&&y-r>=0&&y+r<240);}
  void triangle(int x,int y,int a,int b,int c,int d,unsigned){assert(x>=0&&x<320&&y>=0&&y<240&&a>=0&&a<320&&b>=0&&b<240&&c>=0&&c<320&&d>=0&&d<240);}
  void text(int x,int y,int w,int h,const char* s,unsigned,int){rect(x,y,w,h,0);assert(s&&strlen(s)<64);}
};
int main(){
  assert(strata::panel(-1)==0&&strata::panel(99)==0);
  assert(strata::brand(-1)==0&&strata::brand(99)==0);
  assert(strata::heading("NW")==7&&strata::heading("")==-1);
  assert(strata::segments(0,true,false)==0);
  assert(strata::segments(64,false,false)==0);
  assert(strata::segments(120,true,false)==16);
  assert(strata::segments(200,true,true)==16);
  strata::Data d;strata::clockText(d,0);assert(!strcmp(d.clock,"--:--"));
  strata::clockText(d,1797417600);assert(strstr(d.date,"UTC"));
  Sink s;
  for(int p=0;p<strata::PANEL_COUNT;p++){d.panel=p;for(int b=0;b<strata::MAKE_COUNT;b++){d.brand=b;for(int h=-1;h<8;h++){d.heading=h;strata::draw(s,d,strata::lime);}}}
  puts("Strata layout tests passed");
}
