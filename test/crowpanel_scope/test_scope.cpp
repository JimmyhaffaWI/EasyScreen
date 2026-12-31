// g++ -std=c++17 -DSCOPE_HOST_TEST -I src/boards/crowpanel test/crowpanel_scope/test_scope.cpp -o /tmp/scope && /tmp/scope [outdir]
// With an outdir it also writes SVG pictures of the screens (approximate fonts).
#include <cstdint>
#include "scope_native.h"
#include <cassert>
#include <cstdio>
#include <string>

struct Svg {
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

int main(int argc,char** argv){
 using namespace crowscope;
 Data idle;snprintf(idle.status,sizeof idle.status,"R8W");snprintf(idle.state,sizeof idle.state,"ADVANCED");
 assert(tapAt(idle,20,290,false)==Action::Menu);assert(tapAt(idle,430,20,false)==Action::None);
 assert(tapAt(idle,430,20,true)==Action::ManualPi);
 Data a=idle;a.mode=Mode::Detector;a.actions=true;a.meter=true;a.strength=6;a.direction='F';a.state[0]=0;
 snprintf(a.band,sizeof a.band,"Ka");snprintf(a.frequency,sizeof a.frequency,"34.712");
 snprintf(a.mute,sizeof a.mute,"MUTE");snprintf(a.lock,sizeof a.lock,"LOCK OUT");
 assert(tapAt(a,390,280,false)==Action::Lock);assert(tapAt(a,156,160,false)==Action::Mute);
 assert(tapAt(a,20,290,false)==Action::None);assert(tapAt(a,430,20,true)!=Action::ManualPi);
 Data nolock=a;nolock.lock[0]=0;assert(tapAt(nolock,390,280,false)==Action::Mute);
 Data multi=a;multi.actions=false;assert(tapAt(multi,390,280,false)==Action::None&&tapAt(multi,156,160,false)==Action::None);
 Data pi=a;pi.mode=Mode::Pi;snprintf(pi.band,sizeof pi.band,"POLICE");snprintf(pi.mute,sizeof pi.mute,"POLICE");
 snprintf(pi.lock,sizeof pi.lock,"NOT POLICE");pi.frequency[0]=0;
 assert(tapAt(pi,390,260,false)==Action::Mute&&tapAt(pi,390,300,false)==Action::Lock&&tapAt(pi,156,160,false)==Action::None);
 const Data* shots[]={&idle,&a,&pi};const char* names[]={"idle","alert","pi"};
 for(int i=0;i<3;i++){
  Svg g;Live live;live.piAvailable=true;snprintf(live.speed,sizeof live.speed,"47");snprintf(live.heading,sizeof live.heading,"NW");
  snprintf(live.phone,sizeof live.phone,"PH +PI");
  if(i==1){live.other[0]={'R',3,false};live.others=1;}
  live.render(g,*shots[i],0);
  if(argc>1){
   FILE* f=fopen((std::string(argv[1])+"/scope-"+names[i]+".svg").c_str(),"w");assert(f);
   fprintf(f,"<svg xmlns='http://www.w3.org/2000/svg' width='480' height='320'>%s</svg>",g.s.c_str());fclose(f);
  }
 }
 puts("crowpanel scope tests passed");
}
