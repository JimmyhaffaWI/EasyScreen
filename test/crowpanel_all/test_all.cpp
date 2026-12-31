// g++ -std=c++17 -DSCOPE_HOST_TEST -I src/boards/crowpanel test/crowpanel_all/test_all.cpp -o /tmp/all && /tmp/all
#include <cstdint>
#include "look_switch.h"
#include <cassert>
#include <cstdio>
#include <string>

struct Svg {
 void nativeFrame(int x,int y,int w,int h,unsigned c){nativeRect(x,y,w,h,c);}
 bool nativeLogo(int,int,int,int,int,int){return false;}
 std::string s;
 void beginFrame(){} void endFrame(){} void reset(){}
 bool changed(int,const char*){return true;}
 template<class... A> void add(const char* f,A... a){char t[300];snprintf(t,sizeof t,f,a...);s+=t;}
 static void inside(int x,int y,int w,int h){assert(x>=0&&y>=0&&w>0&&h>0&&x+w<=480&&y+h<=320);}
 void nativeRect(int x,int y,int w,int h,unsigned c){inside(x,y,w,h);add("<rect x='%d' y='%d' width='%d' height='%d' fill='#%06x'/>",x,y,w,h,c);}
 void nativeCircle(int x,int y,int r,unsigned c){add("<circle cx='%d' cy='%d' r='%d' fill='#%06x'/>",x,y,r,c);}
 void nativeRing(int x,int y,int r,int w,unsigned c,bool=true){add("<circle cx='%d' cy='%d' r='%d' fill='none' stroke-width='%d' stroke='#%06x'/>",x,y,r-w/2,w,c);}
 void nativeLine(int a,int b,int c,int d,int w,unsigned col,bool=true){add("<line x1='%d' y1='%d' x2='%d' y2='%d' stroke-width='%d' stroke='#%06x'/>",a,b,c,d,w,col);}
 void nativeTriangle(int x,int y,int a,int b,int c,int d,unsigned col){add("<path d='M%d %dL%d %dL%d %dZ' fill='#%06x'/>",x,y,a,b,c,d,col);}
 void nativeText(int x,int y,int w,int h,const char* v,unsigned c,int size,unsigned bg){
  inside(x,y,w,h);nativeRect(x,y,w,h,bg);
  int px=size>=3?44:size==2?30:size==1?24:18;if(px>h)px=h;
  const int n=(int)strlen(v);if(n&&n*px*6/10>w)px=w*10/(n*6);
  add("<text x='%d' y='%d' font-family='Courier' font-weight='bold' font-size='%d' dominant-baseline='central' fill='#%06x'>%s</text>",x,y+h/2,px,c,v);
 }
};

#include <cstring>
#include <cstdint>
struct Prefs {
 uint8_t look=0;
 bool getBool(const char*,bool d){return d;}
 void putBool(const char*,bool){}
 uint8_t getUChar(const char* k,uint8_t d){return strcmp(k,"cwlook")?d:look;}
 void putUChar(const char* k,uint8_t v){if(!strcmp(k,"cwlook"))look=v;}
 size_t getBytes(const char*,void*,size_t){return 0;}
 size_t putBytes(const char*,const void*,size_t n){return n;}
};

int main(){
 using namespace crowswitch;
 Prefs p;p.look=200;Live live;live.load(p);assert(live.look()==Strata&&live.count()==0);
 assert(lookSaved(8,COUNT)==8&&lookSaved(9,COUNT)==0&&lookSaved(-1,COUNT)==0);
 const int family[COUNT]={0,1,1,2,1,1,1,1,1};
 for(int v=0;v<COUNT;v++){assert(lookFamily(v)==family[v]);assert(alertButtonsOn(v,false)==(v==Uniden));assert(alertButtonsOn(v,true));}
 assert(lookFamily(COUNT)==0&&lookFamily(-1)==0);
 Data a;a.mode=crowclassic::Mode::Detector;a.actions=true;a.meter=true;a.strength=5;a.direction='F';
 snprintf(a.band,sizeof a.band,"Ka");snprintf(a.mute,sizeof a.mute,"MUTE");
 Data idle;
 for(int v=0;v<COUNT;v++){
  live.pick(p,v);assert(p.look==v&&live.look()==v&&strlen(lookNames[v]));
  Prefs again=p;Live next;next.load(again);assert(next.look()==v);
  if(v==Strata||v==Uniden||v==Horizon){assert(live.count()==0);continue;}   // drawn by their own screen code
  Svg g;live.render(g,idle,0);assert(!g.s.empty());
  g.s.clear();live.render(g,a,100);assert(!g.s.empty());
  assert(live.hasInfoBox()==(v!=Scope&&v!=Valentine));
  if(v!=Classic){
   assert(live.count()>0);
   const char* const* names=nullptr;const int n=live.choices(0,names);
   live.set(0,(live.get(0)+1)%n);assert(strlen(names[live.get(0)]));live.reset();
  }
 }
 puts("crowpanel all-in-one tests passed");
}
