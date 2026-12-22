// Documentation-only host fixture. Draw calls are the shipped shared Strata layout,
// not a separately drawn dashboard. Only synthetic telemetry is used.
#include "../../src/boards/strata_layout.h"
#include <cstdlib>
struct Trace {
  bool changed(int,const char*) { return true; }
  void rect(int x,int y,int w,int h,unsigned c) { printf("R %d %d %d %d %u\n",x,y,w,h,c); }
  void triangle(int x,int y,int a,int b,int c,int d,unsigned col) { printf("T %d %d %d %d %d %d %u\n",x,y,a,b,c,d,col); }
  void dot(int x,int y,int r,unsigned c) { printf("D %d %d %d %u\n",x,y,r,c); }
  // All fixture brand panels use the actual shared Dodge wordmark geometry.
  // An unexpected raster logo request must fail rather than substitute artwork.
  bool logo(int,int,int,int,int,int) { std::abort(); }
  void textBg(int x,int y,int w,int h,const char* s,unsigned c,int size,unsigned back,bool left=false) {
    printf("F %d %d %d %d %u %d %u %d %s\n",x,y,w,h,c,size,back,int(left),s);
  }
  void text(int x,int y,int w,int h,const char* s,unsigned c,int size) { textBg(x,y,w,h,s,c,size,strata::bg); }
  void rowText(int x,int y,int w,int h,const char* s,unsigned c,int size) { textBg(x,y,w,h,s,c,size,strata::bg,true); }
};
int main(int argc,char** argv) {
  if(argc!=3)return 2;
  const int board=std::atoi(argv[1]), scene=std::atoi(argv[2]);
  strata::Data d;
  d.panel=strata::panel(scene); d.brand=8;
  d.fresh=d.radar=d.phone=d.bt=d.gps=d.voltageValid=d.speedValid=true;
  d.voltage=13.8; d.speed=64; d.heading=7;
  std::strcpy(d.model,"DURANGO"); std::strcpy(d.clock,"10:42"); std::strcpy(d.date,"Mon, Dec 21 CST");
  if(scene==7){d.panel=0; d.fresh=d.radar=d.phone=d.gps=d.voltageValid=d.speedValid=false;d.heading=-1;}
  if(scene==9){d.panel=0;std::strcpy(d.pi,"+PI");}
  Trace g;
  if(scene==8||scene==10){
    strata::Warning w;
    std::strcpy(w.title,"Ka  34.700 GHz"); w.dir='F';w.strength=6;w.color=strata::lime;
    w.mute="MUTE"; w.lock="";
    if(scene==10){std::strcpy(w.title,"LASER"); std::strcpy(w.note,"LASER DETECTED"); w.dir='N';w.color=0xFF3B30;w.bar=false;w.mute="";}
    strata::warning(g,d,w,strata::lime,board!=1,board==2);
  } else strata::draw(g,d,strata::lime,board!=1,board==2);
}
