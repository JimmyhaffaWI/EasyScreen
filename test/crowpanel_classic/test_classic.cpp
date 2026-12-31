#include "../../src/boards/crowpanel/classic_native.h"
#include "../../src/boards/crowpanel/strata_menu.h"
#include "../../src/boards/crowpanel/orientation.h"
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
 void nativeCircle(int x,int y,int r,unsigned c){nativeRect(x-r,y-r,2*r+1,2*r+1,c);}
 void nativeTriangle(int x,int y,int a,int b,int c,int d,unsigned){assert(x>=0&&x<480&&a>=0&&a<480&&c>=0&&c<480&&y>=0&&y<320&&b>=0&&b<320&&d>=0&&d<320);++count;}
 void nativeText(int x,int y,int w,int h,const char*,unsigned c,int,unsigned){nativeRect(x,y,w,h,c);}
 bool nativeLogo(int x,int y,int w,int h,int,int){nativeRect(x,y,w,h,0);return true;}
};
int main(){
 char st[64];
 assert(activeJamming(true,2,false)&&!activeJamming(true,2,true)&&!activeJamming(false,2,false));
 laserState(st,sizeof st,true,true,0,false);assert(std::string(st)=="JAMMING");
 laserState(st,sizeof st,true,false,3,true);assert(std::string(st)=="RECEIVE ONLY 3s - MUTED");
 laserState(st,sizeof st,true,false,0,false);assert(std::string(st)=="DISARMED");
 assert(laserName(0)&&laserName(19)&&!laserName(20)&&!laserName(-1));
 Data layout;
 assert(!hasDirection(layout)&&panel(layout).x==156&&panel(layout).w==312);
 assert(crownative::fits(idleBand(layout))&&crownative::fits(idleScan(layout))&&crownative::fits(idleCaption(layout)));
 assert(!crownative::overlaps(idleBand(layout),idleScan(layout))&&!crownative::overlaps(idleScan(layout),idleCaption(layout)));
 assert(!crownative::overlaps(panel(layout),geo::info()));
 layout.mode=Mode::Detector;layout.direction='F';
 assert(hasDirection(layout)&&panel(layout).x==244&&panel(layout).w==224);
 assert(!crownative::overlaps(panel(layout),geo::direction()));
 for(char dir:std::string("FRSN")){
  layout.direction=dir;
  assert(crownative::fits(panel(layout)));
  assert(crownative::fits(panelRow(layout,geo::signal())));
 }
 layout.mode=Mode::Camera;layout.direction='F';assert(!hasDirection(layout)&&panel(layout).w==312);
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
 for(char dir:std::string("FRSN")){d.direction=dir;live.render(p,d,0);assert(p.full==2);live.render(p,d,0);assert(p.count==0);}
 d.meter=false;std::strcpy(d.state,"LASER DETECTED");live.render(p,d,0);assert(p.count>0&&p.full==2);
 live.render(p,d,0);assert(p.count==0);
 d.meter=true;d.state[0]=0;live.render(p,d,0);assert(p.count>0&&p.full==2);
 d.lock[0]=0;live.render(p,d,0);assert(hit(d,290,282)==Action::None&&hit(d,414,282)==Action::Mute);
 d.actions=false;live.render(p,d,0);assert(hit(d,414,282)==Action::None&&statusBox(d).w==456);
 d.mode=Mode::Camera;d.meter=false;live.render(p,d,0);assert(p.full==3);
 d.mode=Mode::Pi;d.meter=true;live.render(p,d,0);assert(p.full==4);
 d.mode=Mode::Idle;d.logoMake=3;live.render(p,d,0);assert(p.full==5);
 live.invalidate();live.render(p,d,0);assert(p.full==6);
 d.logoMake=-1;d.compass=true;
 assert(headingIndex("N")==0&&headingIndex("NE")==2&&headingIndex("W")==12&&headingIndex("--")==-1);
 for(int h=-1;h<16;h++){d.heading=h;live.render(p,d,0);assert(p.count>0);live.render(p,d,0);assert(p.count==0);}
 for(int layout=0;layout<4;layout++)for(bool menu:{false,true}){
  auto t=croworientation::forLayout(layout,menu);
  assert(t.x==(menu?(layout==1||layout==3):(layout==1||layout==2)));
  assert(t.y==(layout==1||layout==3));
  int x=13,y=27;t.point(x,y);const auto r=t.rect({13,27,3,2});
  assert(x==r.x+(t.x?2:0)&&y==r.y+(t.y?1:0));
  int pixels[]={0,1,2,3,4,5};t.pixels(pixels,3,2);
  for(int j=0;j<2;j++)for(int i=0;i<3;i++)assert(pixels[j*3+i]==(t.y?1-j:j)*3+(t.x?2-i:i));
  t.point(x,y);assert(x==13&&y==27);
  x=414;y=282;t.point(x,y);t.point(x,y);assert(hit(d,x,y)==Action::Menu);
 }
 // PI LOG button: only with a Pi, never on top of the other buttons or the status text.
 Live pl;Data a;a.mode=Mode::Detector;a.actions=true;std::strcpy(a.mute,"MUTE");std::strcpy(a.lock,"LOCK OUT");
 Data one=a;one.lock[0]=0;Data none=a;none.actions=false;Data idle;
 for(const Data* s:{&a,&one,&none,&idle}){
  const auto b=piButton(*s);const int x=b.x+b.w/2,y=b.y+b.h/2;
  assert(crownative::fits(b)&&!crownative::overlaps(b,statusBox(*s,true)));
  pl.piAvailable=false;assert(pl.tap(*s,x,y)!=Action::ManualPi);
  pl.piAvailable=true;assert(pl.tap(*s,x,y)==Action::ManualPi);
  pl.render(p,*s,0);pl.render(p,*s,0);assert(p.count==0);
  pl.piAvailable=false;pl.render(p,*s,0);assert(p.count>0);
 }
 pl.piAvailable=true;
 assert(pl.tap(a,290,282)==Action::Mute&&pl.tap(a,414,282)==Action::Lock);
 assert(pl.tap(one,414,282)==Action::Mute&&pl.tap(idle,414,282)==Action::Menu);
 auto m=crowmenu::rows(crowmenu::Display,true,false,true);assert(m.count==4&&m.items[3]==crowmenu::Item::Layout);
 assert(crowmenu::rows(crowmenu::Display,true,false).count==5);
}

