// g++ -std=c++11 test/auto_dim_test.cpp -o /tmp/dim && /tmp/dim
#include "../src/boards/auto_dim.h"
#include <cassert>
#include <cstdio>
int main(){
 using namespace autodim;
 Light l;assert(l.update(0)==100);
 for(int i=0;i<40;i++)l.update(4095);
 assert(l.update(4095)==15);
 for(int i=0;i<40;i++)l.update(0);
 assert(l.update(0)==100);
 // A reading hovering on an edge does not flicker.
 Light h;for(int i=0;i<40;i++)h.update(150);
 const int first=h.update(150);
 for(int i=0;i<40;i++)assert(h.update(i%2?170:130)==first);
 for(int m=0;m<12;m++){assert(pctForTime(m,12*60)==dayPct);assert(pctForTime(m,0)==nightPct);assert(pctForTime(m,23*60+59)==nightPct);}
 assert(pctForTime(11,17*60)==nightPct&&pctForTime(5,17*60)==dayPct&&pctForTime(-1,0)==dayPct);
 puts("auto dim tests passed");
}
