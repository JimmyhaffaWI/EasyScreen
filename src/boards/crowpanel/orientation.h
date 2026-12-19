#pragma once
#include "native_layout.h"
namespace croworientation {
// Same logical orientations as the core's LY_*; menus are never mirrored.
struct Transform {
 bool x,y;
 bool operator==(Transform o) const {return x==o.x&&y==o.y;}
 void point(int& px,int& py) const {
  if(x)px=crownative::width-1-px;
  if(y)py=crownative::height-1-py;
 }
 crownative::Rect rect(crownative::Rect r) const {
  if(x)r.x=crownative::width-r.right();
  if(y)r.y=crownative::height-r.bottom();
  return r;
 }
 // LVGL supplies a contiguous disposable flush tile. Reorder only that tile;
 // the persistent canvas remains in logical coordinates.
 template<class Pixel> void pixels(Pixel* p,int w,int h) const {
  if(x)for(int j=0;j<h;j++)for(int i=0;i<w/2;i++){
   Pixel t=p[j*w+i];p[j*w+i]=p[j*w+w-1-i];p[j*w+w-1-i]=t;
  }
  if(y)for(int j=0;j<h/2;j++)for(int i=0;i<w;i++){
   Pixel t=p[j*w+i];p[j*w+i]=p[(h-1-j)*w+i];p[(h-1-j)*w+i]=t;
  }
 }
};
inline Transform forLayout(int layout,bool menu){
 switch(layout){
  case 1:return {true,true};
  case 2:return {!menu,false};
  case 3:return {menu,true};
  default:return {false,false};
 }
}
}
