#include "../../src/boards/crowpanel/uniden_native.h"
#include "../../src/boards/crowpanel/strata_menu.h"
#include <cassert>
#include <string>
using namespace crowuniden;
struct Painter {
 std::string keys[32];bool valid[32]={};int count=0,full=0;
 void beginFrame(){count=0;}void endFrame(){}
 void reset(){for(auto& v:valid)v=false;}
 bool changed(int i,const char*s){assert(i>=0&&i<32);if(valid[i]&&keys[i]==s)return false;keys[i]=s;valid[i]=true;return true;}
 void nativeRect(int x,int y,int w,int h,unsigned){assert(crownative::fits({x,y,w,h}));if(w==480&&h==320)++full;++count;}
 void nativeFrame(int x,int y,int w,int h,unsigned c){nativeRect(x,y,w,h,c);}
 void nativeTriangle(int x,int y,int a,int b,int c,int d,unsigned){assert(x>=0&&x<480&&a>=0&&a<480&&c>=0&&c<480&&y>=0&&y<320&&b>=0&&b<320&&d>=0&&d<320);++count;}
 void nativeText(int x,int y,int w,int h,const char*,unsigned c,int,unsigned){nativeRect(x,y,w,h,c);}
};
int main(){
 Data d;Painter p;Live live;
 assert(crownative::touchable(menu())&&crownative::touchable(mute(false))&&crownative::touchable(mute(true))&&crownative::touchable(lock()));
 assert(!crownative::overlaps(info(),idleArea(false))&&!crownative::overlaps(header(),info()));
 std::strcpy(d.info,"65");std::strcpy(d.unit,"MPH");d.scanning=true;
 live.render(p,d,0);assert(p.full==1);
 live.render(p,d,0);assert(p.count==0);
 live.render(p,d,70);assert(p.count>0&&p.full==1);
 assert(hit(d,415,30)==Action::Menu&&hit(d,415,282)==Action::None);
 d.scanning=false;std::strcpy(d.band,"HIGHWAY");live.render(p,d,70);assert(p.count>0);
 d.mode=Mode::Detector;d.actions=true;d.meter=true;d.strength=5;
 std::strcpy(d.mute,"MUTE");std::strcpy(d.lock,"LOCK OUT");std::strcpy(d.band,"Ka");std::strcpy(d.frequency,"34.700");std::strcpy(d.units,"GHz");
 for(char dir:std::string("FRSN")){
  d.direction=dir;live.render(p,d,0);
  assert(crownative::fits(panel(d)));
  if(hasArrow(d))assert(!crownative::overlaps(arrowBox(d),panel(d)));
  assert(!crownative::overlaps(panel(d),mute(true)));
  live.render(p,d,0);assert(p.count==0);
 }
 assert(hit(d,100,282)==Action::Mute&&hit(d,350,282)==Action::Lock&&hit(d,415,30)==Action::None);
 d.muteEnabled=false;assert(hit(d,100,282)==Action::None&&hit(d,350,282)==Action::Lock);
 d.muteEnabled=true;d.lock[0]=0;live.render(p,d,0);assert(hit(d,350,282)==Action::Mute);
 d.demoMenu=true;assert(hit(d,415,30)==Action::Menu);
 d.rows=2;d.more=2;d.actions=false;
 std::strcpy(d.secondary[0].band,"K");std::strcpy(d.secondary[0].frequency,"24.125");d.secondary[0].meter=true;
 std::strcpy(d.secondary[1].band,"PI");d.secondary[1].meter=true;
 live.render(p,d,0);
 assert(!crownative::overlaps(panel(d),row(0,d.rows)));
 assert(!crownative::overlaps(row(0,d.rows),row(1,d.rows)));
 assert(hit(d,350,282)==Action::None);
 live.render(p,d,0);assert(p.count==0);
 d.rows=0;d.mode=Mode::Camera;d.meter=false;d.actions=true;
 std::strcpy(d.band,"SPEED CAMERA");std::strcpy(d.frequency,"450");std::strcpy(d.units,"FT");live.render(p,d,0);
 assert(!hasArrow(d)&&panel(d).w==456);
 d.mode=Mode::Pi;d.meter=true;std::strcpy(d.lock,"NOT POLICE");live.render(p,d,0);
 assert(hit(d,350,282)==Action::Lock);
 using I=crowmenu::Item;
 auto root=crowmenu::rows(crowmenu::Root,true,false,false,true);assert(root.count==4);
 for(int i=0;i<root.count;i++)assert(root.items[i]!=I::AlertButtons);
 auto display=crowmenu::rows(crowmenu::Display,true,false,false,true);
 assert(display.count==3&&display.items[0]==I::Brightness&&display.items[1]==I::Accent&&display.items[2]==I::Layout);
 assert(crowmenu::rows(crowmenu::Clock,false,false,false,true).count==4);
 assert(crowmenu::rows(crowmenu::Connections,false,false,false,true).count==5);
}
