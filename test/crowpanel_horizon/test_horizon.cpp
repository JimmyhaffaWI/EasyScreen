#include "../../src/boards/crowpanel/horizon_native.h"
#include <cassert>
#include <string>
using namespace crowhorizon;
struct Painter {
 std::string keys[16]; bool valid[16]={}; int ops=0,full=0;
 void beginFrame(){ops=0;} void endFrame(){}
 void reset(){for(auto& v:valid)v=false;}
 bool changed(int i,const char* k){assert(i>=0&&i<16);if(valid[i]&&keys[i]==k)return false;valid[i]=true;keys[i]=k;return true;}
 void nativeRect(int x,int y,int w,int h,unsigned){assert(crownative::fits({x,y,w,h}));ops++;}
 void nativeCircle(int x,int y,int r,unsigned c){nativeRect(x-r,y-r,2*r+1,2*r+1,c);}
 void nativeTriangle(int x,int y,int a,int b,int c,int d,unsigned col){
  nativeRect(x,y,1,1,col);nativeRect(a,b,1,1,col);nativeRect(c,d,1,1,col);
 }
 void horizonScene(int x,int y,int w,int h,unsigned s,bool road){
  nativeRect(x,y,w,h,scenePixel(s,road,x,y));if(w==480&&h==320)full++;
 }
 void horizonPanel(int x,int y,int w,int h,int radius,unsigned c,unsigned){
  assert(radius>0&&radius*2<=w&&radius*2<=h);nativeRect(x,y,w,h,c);
 }
 void horizonText(int x,int y,int w,int h,const char* s,unsigned c,int size){
  assert(s&&size>=0&&size<=3);nativeRect(x,y,w,h,c);
 }
};
int main(){
 assert(crownative::touchable(menu())&&crownative::touchable(mute(true))&&crownative::touchable(lock()));
 assert(!crownative::overlaps(detectorCard(),speedBox())&&!crownative::overlaps(speedBox(),phoneCard()));
 assert(!crownative::overlaps(pill(),footer())&&!crownative::overlaps(alertPanel(),footer()));
 assert(!crownative::overlaps(alertBand(),badge())&&!crownative::overlaps(alertDetail(),badge()));
 assert(!crownative::overlaps(signal(),badge())&&!crownative::overlaps(mute(true),lock()));
 Data d; Painter p; Live live;
 for(unsigned s=0;s<4;s++){
  d.scene=s;
  live.render(p,d);assert(p.ops>0&&p.full==int(s+1));
  live.render(p,d);assert(p.ops==0);
  assert(scenePixel(s,true,0,0)!=scenePixel(s,true,0,80));
  assert(scenePixel(s,true,240,300)!=scenePixel(s,false,240,300));
 }
 assert(hit(d,420,284)==Action::Menu&&hit(d,240,140)==Action::None);
 std::strcpy(d.speed,"64");live.render(p,d);assert(p.ops>0&&p.full==4);
 live.render(p,d);assert(p.ops==0);
 d.mode=Mode::Radar;d.actions=true;std::strcpy(d.band,"Ka");std::strcpy(d.detail,"34.700 GHz");
 std::strcpy(d.mute,"MUTE");std::strcpy(d.lock,"LOCK OUT");
 for(char dir:std::string("FRSN")){
  d.direction=dir;live.render(p,d);assert(p.ops>0&&p.full==5);
  live.render(p,d);assert(p.ops==0);
 }
 assert(hit(d,100,286)==Action::Mute&&hit(d,350,286)==Action::Lock&&hit(d,240,130)==Action::None);
 d.locked=true;live.render(p,d);assert(p.full==6);
 d.locked=false;d.muted=true;live.render(p,d);assert(p.full==6); // identical muted palette
 d.muted=false;d.actions=false;std::strcpy(d.secondary,"2 RADAR ALERTS");
 live.render(p,d);assert(p.full==7&&hit(d,240,130)==Action::None&&hit(d,100,286)==Action::None);
 assert(piUsable(1,0)&&!piUsable(1,1)&&!piUsable(2,0)&&!piUsable(0,0));
 d.mode=Mode::Idle;d.piAvailable=true;d.multi=false;
 live.render(p,d);assert(hit(d,400,235)==Action::ManualPi&&hit(d,420,284)==Action::Menu);
 assert(!crownative::overlaps(idlePill(true),idlePi()));
 live.render(p,d);assert(p.ops==0);
 d.piAvailable=false;live.render(p,d);assert(hit(d,400,235)==Action::None);
 d.mode=Mode::Pi;d.piAvailable=true;d.piPolice=true;d.actions=true;
 std::strcpy(d.mute,"MUTE");std::strcpy(d.lock,"NOT POLICE");std::strcpy(d.piStatus,"POLICE");
 live.render(p,d);assert(hit(d,80,285)==Action::Mute&&hit(d,240,285)==Action::Lock&&hit(d,400,285)==Action::ManualPi);
 assert(!crownative::overlaps(mute(d),lock(d))&&!crownative::overlaps(lock(d),alertPi()));
 std::strcpy(d.piStatus,"Logging");live.render(p,d);assert(p.ops>0);
 live.render(p,d);assert(p.ops==0);
 d.mode=Mode::Radar;d.multi=true;live.render(p,d);assert(hit(d,400,285)==Action::None&&hit(d,80,285)==Action::None);
 for(auto mode:{Mode::Radar,Mode::Laser,Mode::Camera}){d.mode=mode;d.multi=false;assert(!showPi(d));}
 d.piAvailable=false;d.multi=false;d.actions=false;
 for(auto mode:{Mode::Laser,Mode::Camera,Mode::Pi,Mode::Idle}){
  d.mode=mode;int old=p.full;live.render(p,d);assert(p.full==old+1&&p.ops>0);
  live.render(p,d);assert(p.ops==0);
 }
}
