#include "../src/boards/strata_layout.h"
#include <cassert>
#include <chrono>
#include <string>
#include <array>
#include <cstdio>
template<int Tag> struct Renderer {
 std::array<std::string,32> keys{};
 unsigned triangles=0;
 std::array<unsigned,320*240> pixels{};
 bool changed(int i,const char* k){if(keys.at(i)==k)return false;keys.at(i)=k;return true;}
 void pixel(int x,int y,unsigned c){if(x>=0&&x<320&&y>=0&&y<240)pixels[y*320+x]=c;}
 void rect(int x,int y,int w,int h,unsigned c){for(int j=y;j<y+h;++j)for(int i=x;i<x+w;++i)pixel(i,j,c);}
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
 puts("CrowPanel rendering workload and geometry equivalence passed");
}
