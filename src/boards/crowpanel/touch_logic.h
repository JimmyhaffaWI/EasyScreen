#pragma once
#include <stdint.h>
namespace crowtouch {
constexpr uint16_t pointRegister = 0x814f;
inline bool decode(const uint8_t* p,int n,int w,int h,int& x,int& y){
 if(n!=1 || w<=0 || h<=0) return false;
 x=p[1]|(p[2]<<8); y=p[3]|(p[4]<<8);
 return x<w && y<h;
}
inline void map(int x,int y,int w,int h,int sw,int sh,int& sx,int& sy){
 if(w>=h){sx=x*sw/w;sy=y*sh/h;}
 else {sx=y*sw/h;sy=(w-1-x)*sh/w;}
}
struct Tap {
 bool tracking=false, canceled=false;
 int x=0,y=0,page=0,rot=0;
 bool update(bool sample,bool down,bool invalid,int sx,int sy,int pg,int r){
  if(invalid){canceled=true; if(!tracking && down){tracking=true;x=sx;y=sy;page=pg;rot=r;}}
  if(sample){
   if(!tracking){tracking=true;canceled=false;x=sx;y=sy;page=pg;rot=r;}
   else if(sx-x>18||x-sx>18||sy-y>18||y-sy>18)canceled=true;
  }
  if(tracking&&(pg!=page||r!=rot))canceled=true;
  if(down||!tracking)return false;
  tracking=false;return !canceled;
 }
};
}
