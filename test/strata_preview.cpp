#include "../src/boards/strata_layout.h"
#include <iostream>
struct Render {
  bool changed(int,const char*){return true;}
  void rect(int x,int y,int w,int h,unsigned c){printf("R %d %d %d %d %u\n",x,y,w,h,c);}
  void triangle(int x,int y,int a,int b,int c,int d,unsigned col){printf("T %d %d %d %d %d %d %u\n",x,y,a,b,c,d,col);}
  void dot(int x,int y,int r,unsigned c){printf("D %d %d %d %u\n",x,y,r,c);}
  void text(int x,int y,int w,int h,const char* s,unsigned c,int size){printf("F %d %d %d %d %u %d %s\n",x,y,w,h,c,size,s);}
};
int main(int argc,char** argv) {
  strata::Data d;d.panel=argc>1?strata::panel(atoi(argv[1])):0;d.brand=8;d.fresh=d.radar=d.phone=d.bt=d.gps=d.voltageValid=d.speedValid=true;d.voltage=13.8;d.speed=64;d.heading=7;
  strcpy(d.model,"DURANGO");strcpy(d.clock,"10:42");strcpy(d.date,"WED, DEC 16 UTC");
  if(argc>2){d.fresh=d.radar=d.phone=d.gps=d.voltageValid=d.speedValid=false;d.heading=-1;}
  Render r;strata::draw(r,d,strata::lime);
}
