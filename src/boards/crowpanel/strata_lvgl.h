#pragma once
#include <lvgl.h>
#include <string>
#include <cstring>
#if (defined(CROWPANEL_UNIDEN) && CROWPANEL_UNIDEN) || (defined(CROWPANEL_ALL) && CROWPANEL_ALL)
extern "C" const lv_font_t uniden_b64;
#endif
#if (defined(CROWPANEL_HORIZON) && CROWPANEL_HORIZON) || (defined(CROWPANEL_ALL) && CROWPANEL_ALL)
#include <esp_heap_caps.h>
#include "horizon_native.h"
#endif
#include "dirty_regions.h"
#include "../strata_logo.h"

// Persistent canvas; LVGL owns display invalidation and partial flushing.
class StrataLvgl {
 lv_obj_t* canvas_;
#if (defined(CROWPANEL_HORIZON) && CROWPANEL_HORIZON) || (defined(CROWPANEL_ALL) && CROWPANEL_ALL)
 lv_color_t* horizonCache_=nullptr;
 int horizonCacheKey_=-1;
#endif
 crowrender::DirtyRegions dirty_;
 void mark(int x,int y,int w,int h){dirty_.mark(x,y,w,h);}
 std::string keys_[32];
 bool valid_[32]={};
 static int X(int x){return x*480/320;}
 static int Y(int y){return y*320/240;}
public:
 explicit StrataLvgl(lv_obj_t* canvas):canvas_(canvas){}
 // Suppress canvas-wide invalidations during synchronous drawing; restore
 // display invalidation before submitting the accumulated screen region.
 void beginFrame(){dirty_.clear();lv_disp_enable_invalidation(lv_obj_get_disp(canvas_),false);}
 void endFrame(){
  lv_disp_enable_invalidation(lv_obj_get_disp(canvas_),true);
  for(unsigned i=0;i<dirty_.size();++i){const auto& q=dirty_.at(i);lv_area_t a={(lv_coord_t)q.x1,(lv_coord_t)q.y1,(lv_coord_t)q.x2,(lv_coord_t)q.y2};lv_obj_invalidate_area(canvas_,&a);}
 }
 void reset(){for(auto& v:valid_)v=false;}
 bool changed(int i,const char* k){
  if(i<0||i>=32)return true;
  if(valid_[i]&&keys_[i]==k)return false;
  keys_[i]=k;valid_[i]=true;return true;
 }
 void rect(int x,int y,int w,int h,unsigned c){
  lv_draw_rect_dsc_t d;lv_draw_rect_dsc_init(&d);
  d.bg_color=lv_color_hex(c);d.bg_opa=LV_OPA_COVER;
  lv_canvas_draw_rect(canvas_,X(x),Y(y),X(x+w)-X(x),Y(y+h)-Y(y),&d);
  mark(X(x),Y(y),X(x+w)-X(x),Y(y+h)-Y(y));
 }
 void triangle(int x,int y,int a,int b,int c,int d,unsigned color){
  lv_point_t p[]={{(lv_coord_t)X(x),(lv_coord_t)Y(y)},{(lv_coord_t)X(a),(lv_coord_t)Y(b)},{(lv_coord_t)X(c),(lv_coord_t)Y(d)}};
  lv_draw_rect_dsc_t desc;lv_draw_rect_dsc_init(&desc);
  desc.bg_color=lv_color_hex(color);desc.bg_opa=LV_OPA_COVER;
  lv_canvas_draw_polygon(canvas_,p,3,&desc);
  int l=p[0].x,t=p[0].y,r=l,bottom=t;
  for(int i=1;i<3;i++){if(p[i].x<l)l=p[i].x;if(p[i].x>r)r=p[i].x;if(p[i].y<t)t=p[i].y;if(p[i].y>bottom)bottom=p[i].y;}
  mark(l-1,t-1,r-l+3,bottom-t+3);
 }
 void dot(int x,int y,int r,unsigned c){
  lv_draw_rect_dsc_t d;lv_draw_rect_dsc_init(&d);
  d.radius=LV_RADIUS_CIRCLE;d.bg_color=lv_color_hex(c);d.bg_opa=LV_OPA_COVER;
  lv_canvas_draw_rect(canvas_,X(x)-Y(r),Y(y)-Y(r),2*Y(r)+1,2*Y(r)+1,&d);
  mark(X(x)-Y(r)-1,Y(y)-Y(r)-1,2*Y(r)+3,2*Y(r)+3);
 }
 void textBg(int x,int y,int w,int h,const char* s,unsigned c,int size,unsigned back,bool left=false){
  rect(x,y,w,h,back);
  lv_draw_label_dsc_t d;lv_draw_label_dsc_init(&d);
  d.color=lv_color_hex(c);d.font=LV_FONT_DEFAULT;
  const lv_font_t* fonts[]={&lv_font_montserrat_48,&lv_font_montserrat_40,&lv_font_montserrat_32,&lv_font_montserrat_24,&lv_font_montserrat_18,LV_FONT_DEFAULT};
  const int width=X(x+w)-X(x),height=Y(y+h)-Y(y);
  for(int i=size>=2?0:size==1?2:4;i<6;i++){
   lv_point_t measured;
   lv_txt_get_size(&measured,s,fonts[i],0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);
   d.font=fonts[i];
   if(measured.x<=width&&measured.y<=height)break;
  }
  d.align=left?LV_TEXT_ALIGN_LEFT:LV_TEXT_ALIGN_CENTER;
  int yy=Y(y)+(Y(y+h)-Y(y)-lv_font_get_line_height(d.font))/2;
  lv_canvas_draw_text(canvas_,X(x),yy,X(x+w)-X(x),&d,s);
  mark(X(x),yy,X(x+w)-X(x),Y(y+h)-yy+lv_font_get_line_height(d.font));
 }
 void text(int x,int y,int w,int h,const char* s,unsigned c,int size){textBg(x,y,w,h,s,c,size,strata::bg);}
 void rowText(int x,int y,int w,int h,const char* s,unsigned c,int size){textBg(x,y,w,h,s,c,size,strata::bg,true);}
 bool logo(int x,int y,int w,int h,int make,int style){
  const auto l=strata::image(make,style);
  if(!l.px)return false;
  int dw=X(x+w)-X(x),dh=Y(y+h)-Y(y);
  const int bw=dw,bh=dh;
  strata::fit(l,dw,dh);
  const int ox=X(x)+(bw-dw)/2,oy=Y(y)+(bh-dh)/2;
  for(int iy=0;iy<dh;iy++)for(int ix=0;ix<dw;ix++){
   const uint16_t p=strata::pixel(l,ix,iy,dw,dh);
   lv_color_t color;color.full=p;
   lv_canvas_set_px_color(canvas_,ox+ix,oy+iy,color);
  }
  mark(ox,oy,dw,dh);
  return true;
 }
 // Native physical-pixel primitives for other CrowPanel looks.
 void nativeRect(int x,int y,int w,int h,unsigned color){
  lv_draw_rect_dsc_t d;lv_draw_rect_dsc_init(&d);
  d.bg_color=lv_color_hex(color);d.bg_opa=LV_OPA_COVER;
  lv_canvas_draw_rect(canvas_,x,y,w,h,&d);mark(x,y,w,h);
 }
 void nativeFrame(int x,int y,int w,int h,unsigned color){
  nativeRect(x,y,w,h,0);
  lv_draw_rect_dsc_t d;lv_draw_rect_dsc_init(&d);
  d.bg_color=lv_color_hex(0);d.bg_opa=LV_OPA_COVER;
  d.border_width=4;d.border_color=lv_color_hex(color);d.border_opa=LV_OPA_COVER;d.radius=16;
  lv_canvas_draw_rect(canvas_,x,y,w,h,&d);mark(x,y,w,h);
 }
 void nativeCircle(int x,int y,int r,unsigned color){
  lv_draw_rect_dsc_t d;lv_draw_rect_dsc_init(&d);
  d.radius=LV_RADIUS_CIRCLE;d.bg_color=lv_color_hex(color);d.bg_opa=LV_OPA_COVER;
  lv_canvas_draw_rect(canvas_,x-r,y-r,2*r+1,2*r+1,&d);
  mark(x-r,y-r,2*r+1,2*r+1);
 }
 void nativeTriangle(int x,int y,int a,int b,int c,int d,unsigned color){
  lv_point_t p[]={{(lv_coord_t)x,(lv_coord_t)y},{(lv_coord_t)a,(lv_coord_t)b},{(lv_coord_t)c,(lv_coord_t)d}};
  lv_draw_rect_dsc_t desc;lv_draw_rect_dsc_init(&desc);
  desc.bg_color=lv_color_hex(color);desc.bg_opa=LV_OPA_COVER;
  lv_canvas_draw_polygon(canvas_,p,3,&desc);
  int l=x,t=y,r=x,bt=y;
  for(int i=1;i<3;i++){if(p[i].x<l)l=p[i].x;if(p[i].x>r)r=p[i].x;if(p[i].y<t)t=p[i].y;if(p[i].y>bt)bt=p[i].y;}
  mark(l,t,r-l+1,bt-t+1);
 }
 // Scope look: rings, lines and its own font. mark=false draws without asking for a repaint (the sweep repaints
 // only its wedge; the grid drawn back under it is unchanged elsewhere).
 void nativeRing(int x,int y,int r,int width,unsigned color,bool repaint=true){
  lv_draw_rect_dsc_t d;lv_draw_rect_dsc_init(&d);
  d.radius=LV_RADIUS_CIRCLE;d.bg_opa=LV_OPA_TRANSP;
  d.border_width=width;d.border_color=lv_color_hex(color);d.border_opa=LV_OPA_COVER;
  lv_canvas_draw_rect(canvas_,x-r,y-r,2*r+1,2*r+1,&d);
  if(repaint)mark(x-r,y-r,2*r+1,2*r+1);
 }
 void nativeLine(int x0,int y0,int x1,int y1,int width,unsigned color,bool repaint=true){
  lv_point_t p[]={{(lv_coord_t)x0,(lv_coord_t)y0},{(lv_coord_t)x1,(lv_coord_t)y1}};
  lv_draw_line_dsc_t d;lv_draw_line_dsc_init(&d);d.color=lv_color_hex(color);d.width=width;
  lv_canvas_draw_line(canvas_,p,2,&d);
  if(repaint)mark((x0<x1?x0:x1)-width,(y0<y1?y0:y1)-width,(x0<x1?x1-x0:x0-x1)+2*width+1,(y0<y1?y1-y0:y0-y1)+2*width+1);
 }
 // The first font of the list (largest first) that fits; align -1 left, 0 centre, 1 right.
 void nativeFontText(int x,int y,int w,int h,const char* s,unsigned color,const lv_font_t* const* fonts,int count,int align,unsigned back){
  nativeRect(x,y,w,h,back);
  if(!s[0])return;
  lv_draw_label_dsc_t d;lv_draw_label_dsc_init(&d);d.color=lv_color_hex(color);
  lv_point_t measured{};
  for(int i=0;i<count;i++){
   d.font=fonts[i];lv_txt_get_size(&measured,s,d.font,0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);
   if(measured.x<=w&&measured.y<=h)break;
  }
  d.align=align<0?LV_TEXT_ALIGN_LEFT:align>0?LV_TEXT_ALIGN_RIGHT:LV_TEXT_ALIGN_CENTER;
  lv_canvas_draw_text(canvas_,x,y+(h-lv_font_get_line_height(d.font))/2,w,&d,s);mark(x,y,w,h);
 }
 void nativeText(int x,int y,int w,int h,const char* s,unsigned color,int size,unsigned back){
  nativeRect(x,y,w,h,back);
  lv_draw_label_dsc_t d;lv_draw_label_dsc_init(&d);d.color=lv_color_hex(color);
  const lv_font_t* fonts[]={&lv_font_montserrat_48,&lv_font_montserrat_40,&lv_font_montserrat_32,&lv_font_montserrat_24,&lv_font_montserrat_18,LV_FONT_DEFAULT};
  char safe[160];snprintf(safe,sizeof safe,"%s",s);
  lv_point_t measured{};
  bool fitted=false;
#if (defined(CROWPANEL_UNIDEN) && CROWPANEL_UNIDEN) || (defined(CROWPANEL_ALL) && CROWPANEL_ALL)
  if(size>=3&&safe[0]&&std::strspn(safe," 0123456789.-:NESWV")==std::strlen(safe)){
   d.font=&uniden_b64;lv_txt_get_size(&measured,safe,d.font,0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);
   fitted=measured.x<=w&&measured.y<=h;
  }
#endif
  for(int i=size>=2?0:size==1?2:4;!fitted&&i<6;i++){
   d.font=fonts[i];lv_txt_get_size(&measured,safe,d.font,0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);
   if(measured.x<=w&&measured.y<=h)break;
  }
  while(safe[0]&&measured.x>w){safe[strlen(safe)-1]=0;lv_txt_get_size(&measured,safe,d.font,0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);}
  if(!safe[0]||lv_font_get_line_height(d.font)>h)return;
  d.align=LV_TEXT_ALIGN_CENTER;
  const int yy=y+(h-lv_font_get_line_height(d.font))/2;
  lv_canvas_draw_text(canvas_,x,yy,w,&d,safe);mark(x,y,w,h);
 }
#if (defined(CROWPANEL_HORIZON) && CROWPANEL_HORIZON) || (defined(CROWPANEL_ALL) && CROWPANEL_ALL)
 // Restore scene areas from a single PSRAM cache; never repaint the whole
 // screen just because the speed or connection status changed.
 void horizonScene(int x,int y,int w,int h,unsigned scene,bool road){
  const int key=int(scene&3)*2+int(road);
  if(!horizonCache_)horizonCache_=static_cast<lv_color_t*>(heap_caps_malloc(480*320*sizeof(lv_color_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
  if(horizonCache_&&horizonCacheKey_!=key){
   for(int yy=0;yy<320;yy++)for(int xx=0;xx<480;xx++)
    horizonCache_[yy*480+xx]=lv_color_hex(crowhorizon::scenePixel(scene,road,xx,yy));
   horizonCacheKey_=key;
  }
  auto* target=reinterpret_cast<lv_color_t*>(const_cast<uint8_t*>(lv_canvas_get_img(canvas_)->data));
  for(int yy=y;yy<y+h;yy++){
   if(horizonCache_)std::memcpy(target+yy*480+x,horizonCache_+yy*480+x,w*sizeof(lv_color_t));
   else for(int xx=x;xx<x+w;xx++)target[yy*480+xx]=lv_color_hex(crowhorizon::scenePixel(scene,road,xx,yy));
  }
  mark(x,y,w,h);
 }
 void horizonPanel(int x,int y,int w,int h,int radius,unsigned color,unsigned border){
  lv_draw_rect_dsc_t d;lv_draw_rect_dsc_init(&d);
  d.bg_color=lv_color_hex(color);d.bg_opa=LV_OPA_COVER;d.radius=radius;
  if(border){d.border_width=2;d.border_color=lv_color_hex(border);d.border_opa=LV_OPA_COVER;}
  lv_canvas_draw_rect(canvas_,x,y,w,h,&d);mark(x,y,w,h);
 }
 void horizonText(int x,int y,int w,int h,const char* s,unsigned color,int size){
  lv_draw_label_dsc_t d;lv_draw_label_dsc_init(&d);d.color=lv_color_hex(color);
  const lv_font_t* fonts[]={&lv_font_montserrat_48,&lv_font_montserrat_40,&lv_font_montserrat_32,&lv_font_montserrat_24,&lv_font_montserrat_18,LV_FONT_DEFAULT};
  char safe[160];snprintf(safe,sizeof safe,"%s",s);
  lv_point_t measured{};
  for(int i=size>=2?0:size==1?2:4;i<6;i++){
   d.font=fonts[i];lv_txt_get_size(&measured,safe,d.font,0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);
   if(measured.x<=w&&measured.y<=h)break;
  }
  while(safe[0]&&measured.x>w){safe[strlen(safe)-1]=0;lv_txt_get_size(&measured,safe,d.font,0,0,LV_COORD_MAX,LV_TEXT_FLAG_NONE);}
  if(!safe[0]||lv_font_get_line_height(d.font)>h)return;
  d.align=LV_TEXT_ALIGN_CENTER;
  const int yy=y+(h-lv_font_get_line_height(d.font))/2;
  lv_canvas_draw_text(canvas_,x,yy,w,&d,safe);mark(x,y,w,h);
 }
#endif
 bool nativeLogo(int x,int y,int w,int h,int make,int style){
  const auto l=style==strata::LOGO_STYLE_COUNT?strata::imageByIndex(make):strata::image(make,style);if(!l.px)return false;
  int dw=w,dh=h;strata::fit(l,dw,dh);
  const int ox=x+(w-dw)/2,oy=y+(h-dh)/2;
  for(int i=0;i<dh;i++)for(int j=0;j<dw;j++){
   lv_color_t color;color.full=l.px[(i*l.h/dh)*l.w+j*l.w/dw];
   lv_canvas_set_px_color(canvas_,ox+j,oy+i,color);
  }
  mark(ox,oy,dw,dh);return true;
 }
};
