#pragma once
#include <lvgl.h>
#include <string>
#include "../strata_logo.h"

// Persistent canvas; LVGL owns display invalidation and partial flushing.
class StrataLvgl {
 lv_obj_t* canvas_;
 lv_area_t dirty_[16]{};
 unsigned count_=0;
 void mark(int x,int y,int w,int h){
  int x1=x<0?0:x,y1=y<0?0:y,x2=x+w-1,y2=y+h-1;
  if(x2>479)x2=479;if(y2>319)y2=319;
  if(x1>x2||y1>y2)return;
  lv_area_t area={(lv_coord_t)x1,(lv_coord_t)y1,(lv_coord_t)x2,(lv_coord_t)y2};
  // Merge intersecting regions, keeping distant updates independent.
  for(unsigned i=0;i<count_;){
   const auto q=dirty_[i];
   if(area.x1>q.x2+1||area.x2+1<q.x1||area.y1>q.y2+1||area.y2+1<q.y1){++i;continue;}
   if(q.x1<area.x1)area.x1=q.x1;if(q.y1<area.y1)area.y1=q.y1;
   if(q.x2>area.x2)area.x2=q.x2;if(q.y2>area.y2)area.y2=q.y2;
   dirty_[i]=dirty_[--count_];i=0;
  }
  if(count_==16){dirty_[0]={0,0,479,319};count_=1;return;}
  dirty_[count_++]=area;
 }
 std::string keys_[32];
 bool valid_[32]={};
 static int X(int x){return x*480/320;}
 static int Y(int y){return y*320/240;}
public:
 explicit StrataLvgl(lv_obj_t* canvas):canvas_(canvas){}
 // Suppress canvas-wide invalidations during synchronous drawing; restore
 // display invalidation before submitting the accumulated screen region.
 void beginFrame(){count_=0;lv_disp_enable_invalidation(lv_obj_get_disp(canvas_),false);}
 void endFrame(){
  lv_disp_enable_invalidation(lv_obj_get_disp(canvas_),true);
  for(unsigned i=0;i<count_;++i)lv_obj_invalidate_area(canvas_,&dirty_[i]);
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
};
