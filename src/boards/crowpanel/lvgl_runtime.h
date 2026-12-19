#pragma once
#include <Arduino.h>
#include <lvgl.h>
#include <esp_heap_caps.h>
#include "display_lgfx.h"
#include "orientation.h"

class CrowLvglRuntime {
 CrowDisplay& lcd_;
 lv_disp_draw_buf_t buffers_{};
 lv_disp_drv_t driver_{};
 croworientation::Transform transform_{false,false};
 static void flush(lv_disp_drv_t* d,const lv_area_t* a,lv_color_t* c){
  auto& self=*static_cast<CrowLvglRuntime*>(d->user_data);
  const uint32_t start=micros();
  const int w=a->x2-a->x1+1,h=a->y2-a->y1+1;
  const auto r=self.transform_.rect({a->x1,a->y1,w,h});
  self.transform_.pixels(c,w,h);
  self.lcd_.startWrite();
  self.lcd_.pushImageDMA(r.x,r.y,w,h,reinterpret_cast<lgfx::rgb565_t*>(c));
  self.lcd_.waitDMA();self.lcd_.endWrite();
  self.transferUs+=micros()-start;self.pixels+=w*h;++self.flushes;
  lv_disp_flush_ready(d);
 }
 uint32_t last_=0;
 lv_obj_t* canvas_=nullptr;
public:
 uint32_t pixels=0,transferUs=0,flushes=0;
 explicit CrowLvglRuntime(CrowDisplay& lcd):lcd_(lcd){}
 CrowLvglRuntime(const CrowLvglRuntime&)=delete;
 CrowLvglRuntime& operator=(const CrowLvglRuntime&)=delete;
 lv_obj_t* begin(unsigned background){
  if(canvas_)return canvas_;
  lv_init();
  static_assert(LV_COLOR_DEPTH==16,"RGB565 required");
  constexpr size_t count=480*24;
  auto* a=static_cast<lv_color_t*>(heap_caps_malloc(count*sizeof(lv_color_t),MALLOC_CAP_DMA|MALLOC_CAP_INTERNAL));
  auto* b=static_cast<lv_color_t*>(heap_caps_malloc(count*sizeof(lv_color_t),MALLOC_CAP_DMA|MALLOC_CAP_INTERNAL));
  auto* frame=heap_caps_malloc(480*320*sizeof(lv_color_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!a||!b||!frame){heap_caps_free(a);heap_caps_free(b);heap_caps_free(frame);return nullptr;}
  lv_disp_draw_buf_init(&buffers_,a,b,count);
  lv_disp_drv_init(&driver_);driver_.hor_res=480;driver_.ver_res=320;
  driver_.draw_buf=&buffers_;driver_.flush_cb=flush;driver_.user_data=this;
  lv_disp_drv_register(&driver_);
  canvas_=lv_canvas_create(lv_scr_act());
  lv_canvas_set_buffer(canvas_,frame,480,320,LV_IMG_CF_TRUE_COLOR);
  lv_obj_set_pos(canvas_,0,0);
  lv_canvas_fill_bg(canvas_,lv_color_hex(background),LV_OPA_COVER);
  last_=millis();
  return canvas_;
 }
 void orient(croworientation::Transform transform){
  if(transform_==transform)return;
  transform_=transform;
  if(canvas_)lv_obj_invalidate(canvas_);
 }
 void tick(uint32_t now){lv_tick_inc(now-last_);last_=now;}
 void service(){lv_timer_handler();}
};
