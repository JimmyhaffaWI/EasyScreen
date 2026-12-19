#include "../../src/boards/crowpanel/classic_native.h"
#include "../../src/boards/crowpanel/strata_menu.h"
#include <string>
#include <cassert>
using namespace crowclassic;
struct Painter {
 std::string keys[32];bool valid[32]={};int count=0,full=0;
 void beginFrame(){count=0;}void endFrame(){}
 void reset(){for(auto& v:valid)v=false;}
 bool changed(int i,const char*s){if(valid[i]&&keys[i]==s)return false;keys[i]=s;valid[i]=true;return true;}
 void nativeRect(int x,int y,int w,int h,unsigned){assert(crownative::fits({x,y,w,h}));if(w==480&&h==320)++full;++count;}
 void nativeFrame(int x,int y,int w,int h,unsigned c){nativeRect(x,y,w,h,c);}
 void nativeTriangle(int x,int y,int a,int b,int c,int d,unsigned){assert(x>=0&&x<480&&a>=0&&a<480&&c>=0&&c<480&&y>=0&&y<320&&b>=0&&b<320&&d>=0&&d<320);++count;}
 void nativeText(int x,int y,int w,int h,const char*,unsigned c,int,unsigned){nativeRect(x,y,w,h,c);}
 bool nativeLogo(int x,int y,int w,int h,int,int){nativeRect(x,y,w,h,0);return true;}
};
int main(){
 Painter p;Live live;Data d;d.scanning=true;
 std::strcpy(d.info,"65");std::strcpy(d.unit,"MPH");std::strcpy(d.band,"CLEAR");
 live.render(p,d,0);assert(p.full==1&&p.count>0);
 live.render(p,d,0);assert(p.count==0);
 live.render(p,d,80);assert(p.count>0&&p.full==1);
 assert(hit(d,414,282)==Action::Menu&&hit(d,120,120)==Action::None);
 d.mode=Mode::Detector;d.scanning=false;d.meter=true;d.strength=6;d.direction='F';d.actions=true;
 std::strcpy(d.band,"Ka");std::strcpy(d.frequency,"34.700");std::strcpy(d.units,"GHz");
 std::strcpy(d.mute,"MUTE");std::strcpy(d.lock,"LOCK OUT");live.render(p,d,0);assert(p.full==2);
 assert(hit(d,290,282)==Action::Mute&&hit(d,414,282)==Action::Lock&&hit(d,100,100)==Action::None);
 for(char dir:std::string("FRSN")){d.direction=dir;live.render(p,d,0);}
 d.lock[0]=0;live.render(p,d,0);assert(hit(d,290,282)==Action::None&&hit(d,414,282)==Action::Mute);
 d.actions=false;live.render(p,d,0);assert(hit(d,414,282)==Action::None&&statusBox(d).w==456);
 d.mode=Mode::Camera;d.meter=false;live.render(p,d,0);assert(p.full==3);
 d.mode=Mode::Pi;d.meter=true;live.render(p,d,0);assert(p.full==4);
 d.mode=Mode::Idle;d.logoMake=3;live.render(p,d,0);assert(p.full==5);
 live.invalidate();live.render(p,d,0);assert(p.full==6);
 auto m=crowmenu::rows(crowmenu::Display,true,false,true);assert(m.count==3);
 assert(crowmenu::rows(crowmenu::Display,true,false).count==5);
}
