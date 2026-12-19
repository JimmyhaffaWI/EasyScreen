#include "../src/boards/strata_layout.h"
#include <cassert>
#include <chrono>
#include <string>
#include <array>
#include <cstdio>
template<int Tag> struct Renderer {
 std::array<std::string,32> keys{};
 unsigned triangles=0, meterRects=0;
 void reset(){keys.fill("");pixels.fill(strata::bg);}
 std::array<unsigned,320*240> pixels{};
 bool changed(int i,const char* k){if(keys.at(i)==k)return false;keys.at(i)=k;return true;}
 void pixel(int x,int y,unsigned c){if(x>=0&&x<320&&y>=0&&y<240)pixels[y*320+x]=c;}
 void rect(int x,int y,int w,int h,unsigned c){if(y==163&&w==16&&h==18)++meterRects;for(int j=y;j<y+h;++j)for(int i=x;i<x+w;++i)pixel(i,j,c);}
 static int edge(int ax,int ay,int bx,int by,int x,int y){return (bx-ax)*(y-ay)-(by-ay)*(x-ax);}
 void triangle(int a,int b,int c,int d,int e,int f,unsigned col){
 ++triangles;
 for(int y=std::min(b,std::min(d,f));y<=std::max(b,std::max(d,f));++y)
 for(int x=std::min(a,std::min(c,e));x<=std::max(a,std::max(c,e));++x){
 int u=edge(a,b,c,d,x,y),v=edge(c,d,e,f,x,y),w=edge(e,f,a,b,x,y);
 if((u>=0&&v>=0&&w>=0)||(u<=0&&v<=0&&w<=0))pixel(x,y,col);
 }}
 void dot(int,int,int,unsigned){}
 void text(int,int,int,int,const char*,unsigned,int){}
 void textBg(int x,int y,int w,int h,const char*,unsigned,int,unsigned bg){rect(x,y,w,h,bg);}
 void rowText(int,int,int,int,const char*,unsigned,int){}
 bool logo(int,int,int,int,int,int){return false;}
};
int main(){
 Renderer<0> old;Renderer<1> opt;strata::Data d;d.speedValid=true;
 unsigned acc=0x00ff00;
 auto check=[&](int speed,unsigned color,unsigned expectedOld,unsigned expectedOpt){
 d.speed=speed;old.triangles=opt.triangles=0;
 strata::draw(old,d,color,true,false);strata::draw(opt,d,color,true,true);
 assert(old.triangles==expectedOld);assert(opt.triangles==expectedOpt);
 assert(old.pixels==opt.pixels);
 printf("speed=%d baseline=%u optimized=%u triangles\n",speed,old.triangles,opt.triangles);
 };
 strata::draw(old,d,acc,true,false);strata::draw(opt,d,acc,true,true);
 assert(old.pixels==opt.pixels);
 check(1,acc,32,4);check(8,acc,32,4);check(8,acc,0,0);
 check(0,acc,32,6);
 // Accent change must repaint every segment.
 check(0,0xff0000,32,32);
 old.reset();opt.reset();
 strata::Warning w;
 auto alert=[&](int strength,bool visible,unsigned color,unsigned expected){
 w.strength=strength;w.bar=visible;w.color=color;
 old.meterRects=opt.meterRects=0;
 strata::warning(old,d,w,acc,true,false);
 strata::warning(opt,d,w,acc,true,true);
 assert(old.pixels==opt.pixels);
 assert(opt.meterRects==expected);
 };
 alert(0,true,acc,16);
 for(int i=1;i<=8;i++)alert(i,true,acc,2);
 for(int i=7;i>=0;i--)alert(i,true,acc,2);
 alert(0,true,acc,0);
 alert(4,true,0xff0000,16);
 alert(4,false,0xff0000,0);
 alert(4,true,0xff0000,16);
 for(int i=0;i<20;i++){
 old.reset();opt.reset();
 strata::draw(old,d,acc,true,false);strata::draw(opt,d,acc,true,true);
 assert(old.pixels==opt.pixels);
 old.reset();opt.reset();
 alert(i%9,true,acc,16);
 }
 puts("CrowPanel rendering workload and geometry equivalence passed");
}
