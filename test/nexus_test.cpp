#include "../src/boards/nexus_layout.h"
#include <cassert>
#include <cstring>
#include <cstdio>
#include <initializer_list>
static bool inside(nexus::Rect r,int w,int h) {
 return r.x>=0&&r.y>=0&&r.w>0&&r.h>0&&r.x+r.w<=w&&r.y+r.h<=h;
}
static bool overlaps(nexus::Rect a,nexus::Rect b) {
 return a.x<b.x+b.w&&b.x<a.x+a.w&&a.y<b.y+b.h&&b.y<a.y+a.h;
}
int main() {
 const int dims[][2]={{320,240},{600,450},{450,600},{480,320}};
 for(auto& d:dims){
  auto l=nexus::layout(d[0],d[1]);
  const nexus::Rect rs[]={l.gauge,l.metric,l.unit,l.side1,l.side2,l.bt,l.phone,l.settings,l.rule};
  for(auto r:rs)assert(inside(r,d[0],d[1]));
  for(int i=3;i<9;i++)for(int j=i+1;j<9;j++)assert(!overlaps(rs[i],rs[j]));
  for(int i=0;i<=48;i++){
   auto p=nexus::ringPoint(l.gauge,i);int r=nexus::ringDot(l.gauge);
   assert(inside({p.x-r,p.y-r,2*r+1,2*r+1},d[0],d[1]));
  }
 }
 for(int n:{70,102,150,180})for(int i=0;i<4;i++){
  auto a=nexus::arrow({0,0,n,n},i);
  for(auto p:{a.a,a.b,a.c})assert(p.x>=0&&p.x<n&&p.y>=0&&p.y<n);
  assert(inside(a.tail,n,n));
 }
 using nexus::Link;
 assert(nexus::link(false,true,true)==Link::Off);
 assert(nexus::link(true,false,true)==Link::Searching);
 assert(nexus::link(true,true,false)==Link::Waiting);
 assert(nexus::link(true,true,true)==Link::Connected);
 assert(!strcmp(nexus::bluetooth(Link::Waiting),"BT CONNECTED"));
 assert(!strcmp(nexus::phone(false,true),"PHONE CONNECTED"));
 assert(!strcmp(nexus::phone(true,false),"PHONE PAIRING"));
 for(int i=0;i<4;i++){assert(nexus::active('F',i)==(i==0));assert(nexus::active('R',i)==(i==2));assert(nexus::active('S',i)==(i==1||i==3));assert(!nexus::active('?',i));}
 puts("Nexus layout, direction rendering and connection status assertions passed");
}
