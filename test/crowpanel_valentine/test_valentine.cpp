// g++ -std=c++17 -I src/boards/crowpanel test/crowpanel_valentine/test_valentine.cpp -o /tmp/valentine && /tmp/valentine [outdir]
// With an outdir it also writes an SVG picture of an idle and an alert screen (approximate fonts).
#include "valentine_native.h"
#include <cassert>
#include <cstdio>
#include <string>

struct Svg {
 std::string s;
 void beginFrame(){} void endFrame(){} void reset(){}
 bool changed(int,const char*){return true;}
 void add(const char* f,int a,int b,int c,int d,unsigned col){char t[200];snprintf(t,sizeof t,f,a,b,c,d,col);s+=t;}
 static void inside(int x,int y,int w,int h){assert(x>=0&&y>=0&&w>0&&h>0&&x+w<=480&&y+h<=320);}
 void nativeRect(int x,int y,int w,int h,unsigned c){inside(x,y,w,h);add("<rect x='%d' y='%d' width='%d' height='%d' fill='#%06x'/>",x,y,w,h,c);}
 void nativeFrame(int x,int y,int w,int h,unsigned c){inside(x,y,w,h);add("<rect x='%d' y='%d' width='%d' height='%d' rx='14' fill='#000' stroke-width='4' stroke='#%06x'/>",x+2,y+2,w-4,h-4,c);}
 void nativeCircle(int x,int y,int r,unsigned c){char t[120];snprintf(t,sizeof t,"<circle cx='%d' cy='%d' r='%d' fill='#%06x'/>",x,y,r,c);s+=t;}
 void nativeTriangle(int x,int y,int a,int b,int c,int d,unsigned col){char t[160];snprintf(t,sizeof t,"<path d='M%d %dL%d %dL%d %dZ' fill='#%06x'/>",x,y,a,b,c,d,col);s+=t;}
 bool nativeLogo(int,int,int,int,int,int){return false;}
 void nativeText(int x,int y,int w,int h,const char* v,unsigned c,int size,unsigned bg){
  nativeRect(x,y,w,h,bg);
  int px=size>=2?48:size==1?30:18;if(px>h)px=h;
  const int n=(int)strlen(v);if(n&&n*px*6/10>w)px=w*10/(n*6);
  char t[300];snprintf(t,sizeof t,"<text x='%d' y='%d' font-family='Arial' font-size='%d' text-anchor='middle' dominant-baseline='central' fill='#%06x'>%s</text>",x+w/2,y+h/2,px,c,v);s+=t;
 }
};

int main(int argc,char** argv){
 using namespace crowvalentine;
 Data idle;snprintf(idle.info,sizeof idle.info,"47");snprintf(idle.unit,sizeof idle.unit,"MPH");
 snprintf(idle.band,sizeof idle.band,"CLEAR");snprintf(idle.state,sizeof idle.state,"SCANNING");
 snprintf(idle.status,sizeof idle.status,"R8W");snprintf(idle.detail,sizeof idle.detail,"+PHONE");
 assert(tapAt(idle,260,60)==Action::Menu);assert(tapAt(idle,100,280)==Action::None);
 assert(tapAt(idle,430,20,true)==Action::ManualPi);assert(tapAt(idle,430,20)==Action::None);
 Data a=idle;a.mode=Mode::Detector;a.actions=true;a.meter=true;a.strength=5;a.direction='F';
 snprintf(a.band,sizeof a.band,"Ka");snprintf(a.frequency,sizeof a.frequency,"34.712");snprintf(a.units,sizeof a.units,"GHz");
 a.state[0]=0;snprintf(a.mute,sizeof a.mute,"MUTE");snprintf(a.lock,sizeof a.lock,"LOCK OUT");
 assert(tapAt(a,100,280)==Action::Mute);assert(tapAt(a,370,280)==Action::Lock);
 assert(tapAt(a,240,150)==Action::Mute);
 Data one=a;one.lock[0]=0;assert(tapAt(one,370,280)==Action::Mute);
 assert(tapAt(a,430,20,true)!=Action::ManualPi);
 Data multi=a;multi.actions=false;assert(tapAt(multi,100,280)==Action::None&&tapAt(multi,240,150)==Action::None);
 Data pi=a;pi.mode=Mode::Pi;assert(tapAt(pi,240,150)==Action::None&&tapAt(pi,100,280)==Action::Mute);
 Data cam=a;cam.mode=Mode::Camera;snprintf(cam.band,sizeof cam.band,"RED LIGHT");snprintf(cam.frequency,sizeof cam.frequency,"850");
 snprintf(cam.units,sizeof cam.units,"FT");snprintf(cam.state,sizeof cam.state,"LIMIT 45");cam.lock[0]=0;cam.meter=false;cam.direction='N';
 pi.direction='N';pi.frequency[0]=pi.units[0]=0;snprintf(pi.band,sizeof pi.band,"POLICE");snprintf(pi.state,sizeof pi.state,"APPROACHING");
 snprintf(pi.mute,sizeof pi.mute,"POLICE");snprintf(pi.lock,sizeof pi.lock,"NOT POLICE");
 const Data* shots[]={&idle,&a,&cam,&pi};const char* names[]={"idle","alert","camera","pi"};
 for(int i=0;i<4;i++){
  Svg g;Live live;live.piAvailable=true;live.alerts=2;live.bands=KA|K;live.connected=true;live.phone=true;live.piLink=1;live.render(g,*shots[i],0);
  if(argc>1){
   FILE* f=fopen((std::string(argv[1])+"/valentine-"+names[i]+".svg").c_str(),"w");assert(f);
   fprintf(f,"<svg xmlns='http://www.w3.org/2000/svg' width='480' height='320'>%s</svg>",g.s.c_str());fclose(f);
  }
 }
 puts("crowpanel valentine tests passed");
}
