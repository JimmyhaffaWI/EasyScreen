#include "../src/boards/monolith_status.h"
#include <cassert>
#include <cstring>
#include <cstdio>
using namespace monolith;
static bool overlaps(Rect a,Rect b) { return a.x<b.x+b.w && b.x<a.x+a.w && a.y<b.y+b.h && b.y<a.y+a.h; }
static void check(int w,int h) {
  const Layout l=layout(w,h);
  const Rect rects[]={l.head,l.metric,l.unit,l.status,l.detail,l.gauge,l.display,l.data,l.phone,l.settings,l.divider,l.rule1,l.rule2};
  for(const Rect r:rects) assert(r.x>=0 && r.y>=0 && r.w>0 && r.h>0 && r.x+r.w<=w && r.y+r.h<=h);
  for(unsigned i=0;i<sizeof(rects)/sizeof(rects[0]);i++)
    for(unsigned j=i+1;j<sizeof(rects)/sizeof(rects[0]);j++) assert(!overlaps(rects[i],rects[j]));
  assert(l.settings.w>=44 && l.settings.h>=30);
}
int main() {
  check(320,240); check(480,320); check(600,450); check(450,600);
  assert(link(false,true,true)==OFF);
  assert(link(true,false,true)==CONNECTING);
  assert(link(true,true,false)==WAITING);
  assert(link(true,true,true)==READY);
  assert(completed(OFF)==1 && completed(CONNECTING)==1 && completed(WAITING)==2 && completed(READY)==3);
  assert(!std::strcmp(title(READY),"SYSTEM READY") && !std::strcmp(title(WAITING),"NO DATA"));
  assert(!std::strcmp(phone(true,true),"PAIRING") && !std::strcmp(phone(false,false),"NO PHONE"));
  std::puts("Monolith geometry and connection state checks passed");
}
