// Native CrowPanel Horizon host renderer scenarios.
#include "../../../src/boards/crowpanel/horizon_native.h"
#include "native_painter.h"
#include <fstream>
struct HorizonPainter:Painter{
 void horizonScene(int x,int y,int w,int h,unsigned,bool){
  bounds(x,y,w,h);std::cout<<"scene "<<x<<" "<<y<<" "<<w<<" "<<h<<"\n";
 }
 void horizonPanel(int x,int y,int w,int h,int radius,unsigned c,unsigned border){
  bounds(x,y,w,h);std::cout<<"panel "<<x<<" "<<y<<" "<<w<<" "<<h<<" "<<radius<<" "<<c<<" "<<border<<"\n";
 }
 void horizonText(int x,int y,int w,int h,const char* s,unsigned c,int size){
  bounds(x,y,w,h);std::cout<<"label "<<x<<" "<<y<<" "<<w<<" "<<h<<" "<<c<<" "<<size<<" "<<std::quoted(s)<<"\n";
 }
};
int main(int argc,char** argv){
 using namespace crowhorizon;
 if(argc!=3)return 1;
 const std::string scene=argv[1];Data d;
 std::strcpy(d.clock,"10:24 AM");std::strcpy(d.voltage,"13.8 V");std::strcpy(d.speed,"64");
 std::strcpy(d.heading,"NW");std::strcpy(d.detector,"R8W");std::strcpy(d.detectorState,"Connected");
 std::strcpy(d.phone,"Phone");std::strcpy(d.phoneState,"Connected");std::strcpy(d.gps,"FIX");
 std::strcpy(d.status,"Monitoring");std::strcpy(d.sensitivity,"Auto");d.linked=d.phoneLinked=d.gpsActive=true;
 if(scene=="desert")d.scene=1;
 else if(scene=="forest")d.scene=2;
 else if(scene=="midnight")d.scene=3;
 else if(scene=="pi-idle")d.piAvailable=true;
 else if(scene=="pi-alert"){
  d.mode=Mode::Pi;d.piAvailable=d.piPolice=true;d.strength=5;d.actions=true;
  std::strcpy(d.title,"PI ALERT");std::strcpy(d.band,"POLICE");std::strcpy(d.detail,"Police gear");
  std::strcpy(d.mute,"MUTE");std::strcpy(d.lock,"NOT POLICE");std::strcpy(d.piStatus,"POLICE");
 }else if(scene=="alert"||scene=="multi-alert"||scene=="laser"||scene=="camera"){
  d.mode=scene=="laser"?Mode::Laser:scene=="camera"?Mode::Camera:Mode::Radar;
  d.strength=6;d.direction='F';d.actions=true;
  std::strcpy(d.mute,"MUTE");std::strcpy(d.band,"Ka");std::strcpy(d.detail,"34.700 GHz");std::strcpy(d.lock,"LOCK OUT");
  if(scene=="multi-alert"){d.multi=true;d.piAvailable=true;d.actions=false;std::strcpy(d.secondary,"2 RADAR + PI | K 24.125");}
  if(scene=="laser"){d.actions=false;d.meter=false;std::strcpy(d.title,"LASER ALERT");std::strcpy(d.band,"LASER");std::strcpy(d.detail,"Laser detected");}
  if(scene=="camera"){d.meter=false;d.lock[0]=0;std::strcpy(d.title,"CAMERA ALERT");std::strcpy(d.band,"SPEED CAM");std::strcpy(d.detail,"500 FT");}
 }else if(scene!="idle")return 2;
 std::ofstream bg(argv[2],std::ios::binary);
 if(!bg)return 3;
 for(int y=0;y<320;y++)for(int x=0;x<480;x++){
  const unsigned c=scenePixel(d.scene,d.mode==Mode::Idle,x,y);
  const char rgb[]={char(c>>16),char(c>>8),char(c)};bg.write(rgb,3);
 }
 if(!bg)return 4;
 HorizonPainter painter;Live live;live.render(painter,d);
}
