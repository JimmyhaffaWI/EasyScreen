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
 void nativeCircle(int x,int y,int r,unsigned c){nativeRect(x-r,y-r,2*r+1,2*r+1,c);}
 void nativeTriangle(int x,int y,int a,int b,int c,int d,unsigned){assert(x>=0&&x<480&&a>=0&&a<480&&c>=0&&c<480&&y>=0&&y<320&&b>=0&&b<320&&d>=0&&d<320);++count;}
 void nativeText(int x,int y,int w,int h,const char*,unsigned c,int,unsigned){nativeRect(x,y,w,h,c);}
 bool nativeLogo(int x,int y,int w,int h,int,int){nativeRect(x,y,w,h,0);return true;}
};
int main(){
 assert(bogeyImage(0xAB12,0)==0x12&&bogeyImage(0xAB12,160)==0xAB);
 assert(sensitivityHold(240,150,100,750)&&!sensitivityHold(240,150,100,749)&&!sensitivityHold(414,30,100,900));
 assert(sensitivityHold(240,150,0xffffff00u,420));
 LockMemory memory;
 assert(!memory.observe(4,34700000,1,0));
 assert(memory.observe(4,34700000,3,0));
 assert(memory.observe(4,34701200,1,10));
 assert(!memory.observe(3,34701200,1,10));
 assert(memory.observe(4,34701200,1,1209));
 assert(!memory.observe(4,34701200,1,1210));
 assert(memory.observe(4,34700000,4,1300));memory.forget(4,34700000);
 assert(!memory.observe(4,34700000,1,1400));
 StableSlots slots;SignalKey keys[]={SignalKey(4,34700000),SignalKey(1,24100000)};int placed[3];
 slots.assign(keys,2,placed);assert(placed[0]==0&&placed[1]==1&&placed[2]==-1);
 SignalKey changed[]={SignalKey(1,24104000),SignalKey(0,10500000)};
 slots.assign(changed,2,placed);assert(placed[0]==1&&placed[1]==0&&placed[2]==-1);
 slots.reset();slots.assign(changed,2,placed);assert(placed[0]==0&&placed[1]==1);
 assert(std::string(muteState(6))=="QUIET RIDE");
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
 // V1 counter, stable three-card area, and plain laser all fit 480x320.
 d.mode=Mode::Idle;d.v1=true;d.hideInfo=true;d.bogeyVisible=true;d.bogey=0x3f;d.rows=0;
 live.render(p,d,0);live.render(p,d,0);assert(p.count==0);
 d.bogey=0x06;live.render(p,d,0);assert(p.count>0);
 d.mode=Mode::Detector;d.direction='F';d.actions=false;d.rows=3;d.meter=true;
 std::strcpy(d.frequency,"34.700");std::strcpy(d.units,"GHz");
 live.render(p,d,0);assert(!crownative::overlaps(panel(d),v1Card(0)));
 for(int i=0;i<3;i++)assert(crownative::fits(v1Card(i)));
 d.frequency[0]=0;d.units[0]=0;d.meter=false;std::strcpy(d.band,"LASER");live.render(p,d,0);
 live.render(p,d,0);assert(p.count==0);
 // The healthy-only Pi button has one stable, disjoint hitbox. Connection
 // changes redraw the layout; sensitivity holds cannot steal manual reports.
 assert(piUsable(1,0)&&!piUsable(0,0)&&!piUsable(2,0)&&!piUsable(1,1));
 Data pi;Painter p2;Live live2;
 std::strcpy(pi.status,"R8W");pi.radarConnected=true;pi.phoneConnected=true;
 assert(hit(pi,410,284)==Action::None);
 live2.render(p2,pi,0);assert(p2.full==1);
 pi.piAvailable=true;live2.render(p2,pi,0);assert(p2.full==2);
 assert(crownative::touchable(piButton())&&!crownative::overlaps(idleArea(pi),piButton()));
 assert(hit(pi,410,284)==Action::ManualPi&&!sensitivityHold(pi,410,284,0,1000));
 live2.render(p2,pi,0);assert(p2.count==0);
 std::strcpy(pi.piStatus,"Logging");live2.render(p2,pi,0);assert(p2.count>0&&p2.full==2);
 pi.piAvailable=false;live2.render(p2,pi,0);assert(p2.full==3&&hit(pi,410,284)==Action::None);
 pi.piAvailable=true;pi.mode=Mode::Pi;pi.piPolice=true;pi.actions=true;pi.meter=true;pi.strength=5;
 std::strcpy(pi.band,"POLICE");std::strcpy(pi.mute,"MUTE");std::strcpy(pi.lock,"NOT POLICE");std::strcpy(pi.piStatus,"POLICE");
 live2.render(p2,pi,0);
 assert(crownative::touchable(mute(pi))&&crownative::touchable(lock(pi)));
 assert(!crownative::overlaps(mute(pi),lock(pi))&&!crownative::overlaps(lock(pi),piButton()));
 assert(!crownative::overlaps(panel(pi),piButton()));
 assert(hit(pi,80,284)==Action::Mute&&hit(pi,245,284)==Action::Lock&&hit(pi,410,284)==Action::ManualPi);
 pi.mode=Mode::Detector;pi.rows=1;pi.actions=false;live2.render(p2,pi,0);
 assert(!showPi(pi)&&hit(pi,410,284)==Action::None);
 pi.rows=0;assert(!showPi(pi));   // single radar alert: the Pi tags it, no button
 pi.mode=Mode::Idle;pi.rows=0;pi.bogeyVisible=true;pi.v1=true;pi.hideInfo=true;live2.render(p2,pi,0);
 assert(hit(pi,410,284)==Action::ManualPi);
 using I=crowmenu::Item;
 auto root=crowmenu::rows(crowmenu::Root,true,false,false,true);assert(root.count==4);
 for(int i=0;i<root.count;i++)assert(root.items[i]!=I::AlertButtons);
 auto display=crowmenu::rows(crowmenu::Display,true,false,false,true);
 assert(display.count==5&&display.items[0]==I::Brightness&&display.items[1]==I::InfoPanel&&display.items[2]==I::Accent&&display.items[3]==I::Layout&&display.items[4]==I::ScanBar);
 assert(display.hit(160,crowmenu::rowY(4)+18)==I::ScanBar);
 assert(info().w==info().h);
 assert(!crownative::overlaps(info(),piButton()));
 pi.bogeyVisible=false;pi.v1=false;pi.hideInfo=false;pi.mode=Mode::Idle;
 pi.scanning=true;std::strcpy(pi.band,"Auto");live2.render(p2,pi,0);assert(p2.count>0);
 pi.scanning=false;live2.render(p2,pi,0);assert(p2.count>0);
 pi.logoMake=8;pi.logoStyle=0;std::strcpy(pi.info,"Dodge");live2.render(p2,pi,0);assert(p2.count>0);
 pi.logoMake=-1;std::strcpy(pi.info,"10:24 AM");std::strcpy(pi.infoTop,"CLOCK");live2.render(p2,pi,0);assert(p2.count>0);
 assert(crowmenu::rows(crowmenu::Clock,false,false,false,true).count==4);
 assert(crowmenu::rows(crowmenu::Connections,false,false,false,true).count==5);
}
