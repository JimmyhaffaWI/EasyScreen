#include "../src/boards/crowpanel/dirty_regions.h"
#include <cassert>
int main(){
 crowrender::DirtyRegions d;
 assert(d.size()==0);
 d.mark(-5,-5,10,10);
 assert(d.size()==1 && d.at(0).x1==0 && d.at(0).y1==0 && d.at(0).x2==4 && d.at(0).y2==4);
 d.mark(480,320,10,10); assert(d.size()==1);
 d.mark(475,315,20,20); assert(d.size()==2 && d.at(1).x2==479 && d.at(1).y2==319);
 d.clear(); d.mark(0,0,10,10); d.mark(20,0,10,10); d.mark(10,0,10,10);
 assert(d.size()==1 && d.at(0).x2==29);
 d.clear();
 for(int i=0;i<16;++i)d.mark(i*20,100,2,2);
 assert(d.size()==16);
 d.mark(400,200,2,2); assert(d.size()==1 && d.at(0).x2==479 && d.at(0).y2==319);
 for(int i=0;i<10000;++i){d.clear();d.mark(100,100,20,20);d.mark(400,200,20,20);assert(d.size()==2);}
}
