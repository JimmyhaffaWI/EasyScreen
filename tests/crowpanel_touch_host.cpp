#include "../src/boards/crowpanel/touch_logic.h"
#include <cassert>
#include <cstdio>
int main(){
 using namespace crowtouch;
 static_assert(pointRegister==0x814f,"GT911 packet start");
 uint8_t p[]={0,233,0,55,1,0,0,0};int x,y,sx,sy;
 assert(decode(p,1,320,480,x,y)&&x==233&&y==311);
 assert(!decode(p,2,320,480,x,y));
 p[2]=2;assert(!decode(p,1,320,480,x,y));
 for(x=0;x<320;++x)for(y=0;y<480;++y){map(x,y,320,480,480,320,sx,sy);assert(sx==y&&sy==319-x);}
 Tap t;
 assert(!t.update(true,true,false,10,20,0,1));
 for(int i=0;i<100;++i)assert(!t.update(false,true,false,0,0,0,1));
 assert(t.update(false,false,false,0,0,0,1));
 assert(!t.update(false,false,false,0,0,0,1));
 assert(!t.update(true,true,false,10,20,0,1));
 assert(!t.update(true,true,false,40,20,0,1));
 assert(!t.update(false,false,false,0,0,0,1));
 assert(!t.update(true,true,false,10,20,0,1));
 assert(!t.update(false,true,false,0,0,1,1));
 assert(!t.update(false,false,false,0,0,0,1));
 assert(!t.update(true,true,false,10,20,0,1));
 assert(!t.update(false,true,true,0,0,0,1));
 assert(!t.update(false,false,false,0,0,0,1));
 assert(!t.update(false,true,true,0,0,0,1));
 assert(!t.update(true,true,false,10,20,0,1));
 assert(!t.update(false,false,false,0,0,0,1));
 puts("CrowPanel touch regression tests passed");
}
