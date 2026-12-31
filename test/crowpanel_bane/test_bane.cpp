// g++ -std=c++11 test/crowpanel_bane/test_bane.cpp -o /tmp/bane && /tmp/bane
#include <cstdint>
#include "../../src/boards/crowpanel/bane_native.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

struct Screen {
 int draws=0;bool fresh=true;std::string texts;
 void beginFrame(){draws=0;texts.clear();} void endFrame(){} void reset(){}
 bool changed(int,const char*){return fresh;}
 static void inside(int x,int y,int w,int h){assert(x>=0&&y>=0&&w>0&&h>0&&x+w<=480&&y+h<=320);}
 void nativeRect(int x,int y,int w,int h,unsigned){inside(x,y,w,h);draws++;}
 void nativeCircle(int,int,int,unsigned){draws++;}
 void nativeRing(int,int,int,int,unsigned,bool=true){draws++;}
 void nativeLine(int,int,int,int,int,unsigned,bool=true){draws++;}
 void nativeTriangle(int,int,int,int,int,int,unsigned){draws++;}
 bool nativeLogo(int,int,int,int,int,int){return false;}
 void nativeText(int x,int y,int w,int h,const char* s,unsigned,int,unsigned){
  inside(x,y,w,h);texts+=s;texts+="|";
 }
};

int main(){
 using namespace crowbane;
 Data idle;snprintf(idle.info,sizeof idle.info,"47");
 assert(tapAt(idle,400,285)==Action::Menu&&tapAt(idle,240,150)==Action::None);
 assert(tapAt(idle,60,285,true)==Action::ManualPi&&tapAt(idle,60,285)==Action::None);
 Data a=idle;a.mode=Mode::Detector;a.actions=true;a.meter=true;a.strength=5;a.direction='F';
 snprintf(a.band,sizeof a.band,"Ka");snprintf(a.frequency,sizeof a.frequency,"34.712");
 snprintf(a.mute,sizeof a.mute,"MUTE");snprintf(a.lock,sizeof a.lock,"LOCK OUT");
 assert(tapAt(a,50,290)==Action::Mute&&tapAt(a,150,290)==Action::Lock);
 assert(tapAt(a,300,150)==Action::Mute&&tapAt(a,300,10)==Action::None);
 assert(tapAt(a,60,285,true)!=Action::ManualPi);                       // no manual Pi button on alerts
 Data one=a;one.lock[0]=0;assert(tapAt(one,150,290)==Action::Mute);
 Data multi=a;multi.actions=false;assert(tapAt(multi,50,290)==Action::None);
 Data pi=a;pi.mode=Mode::Pi;snprintf(pi.mute,sizeof pi.mute,"POLICE");snprintf(pi.lock,sizeof pi.lock,"NOT POLICE");
 assert(tapAt(pi,100,230)==Action::Mute&&tapAt(pi,100,290)==Action::Lock&&tapAt(pi,300,150)==Action::None);

 Live live;Screen g;
 live.render(g,idle,0);assert(g.draws>0&&strstr(g.texts.c_str(),"SEARCHING FOR DETECTOR")&&strstr(g.texts.c_str(),"MENU")&&!strstr(g.texts.c_str(),"PI LOG"));
 live.connected=live.fresh=true;live.piAvailable=true;live.invalidate();live.render(g,idle,0);
 assert(strstr(g.texts.c_str(),"WATCHING")&&strstr(g.texts.c_str(),"PI LOG")&&!strstr(g.texts.c_str(),"BANE"));   // the name is not on screen
 live.others=2;snprintf(live.other[0].band,8,"K");snprintf(live.other[0].freq,12,"24.125");
 live.render(g,a,0);assert(strstr(g.texts.c_str(),"Ka")&&strstr(g.texts.c_str(),"34.712")&&strstr(g.texts.c_str(),"MUTE")&&strstr(g.texts.c_str(),"24.125")&&!strstr(g.texts.c_str(),"PI LOG"));
 live.render(g,pi,0);assert(strstr(g.texts.c_str(),"POLICE")&&strstr(g.texts.c_str(),"NOT POLICE"));
 // Eyes and ring follow the band.
 assert(live.bandColor(a)==live.part(2));
 Data k=a;snprintf(k.band,sizeof k.band,"K");assert(live.bandColor(k)==live.part(3));
 Data x=a;snprintf(x.band,sizeof x.band,"X");assert(live.bandColor(x)==live.part(4));
 live.set(2,4);assert(live.bandColor(a)==pal[4]);live.reset();assert(live.bandColor(a)==pal[0]);
 // Strength stays inside the eight segments for any value.
 Data full=a;full.strength=99;live.render(g,full,0);
 puts("crowpanel bane tests passed");
}
