#include <Arduino.h>
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
class CrowDisplay : public lgfx::LGFX_Device {
 lgfx::Panel_ILI9488 panel;
 lgfx::Bus_SPI bus;
public:
 CrowDisplay(){
  auto b=bus.config();
  b.spi_host=SPI3_HOST; b.spi_mode=0; b.freq_write=40000000;
  b.freq_read=16000000; b.spi_3wire=false; b.use_lock=true;
  b.dma_channel=SPI_DMA_CH_AUTO; b.pin_sclk=42; b.pin_mosi=39;
  b.pin_miso=-1; b.pin_dc=41; bus.config(b); panel.setBus(&bus);
  auto p=panel.config();
  p.pin_cs=40; p.pin_rst=-1; p.pin_busy=-1;
  p.memory_width=320; p.memory_height=480; p.panel_width=320; p.panel_height=480;
  p.offset_x=0; p.offset_y=0; p.offset_rotation=0;
  p.readable=false; p.invert=true; p.rgb_order=false;
  panel.config(p); setPanel(&panel);
 }
};
static CrowDisplay lcd;
#include <lvgl.h>
#include <esp_heap_caps.h>
#define BOARD_PANEL_W 480
#define BOARD_PANEL_H 320
#define BOARD_SCREEN_W 480
#define BOARD_SCREEN_H 320
#include "../boards/crowpanel/touch.h"
#include "../boards/crowpanel/strata_lvgl.h"
static StrataLvgl* strataRenderer=nullptr;
static strata::Data demo;
static void switchPanel(lv_event_t*){demo.panel=(demo.panel+1)%strata::PANEL_COUNT;}
static lv_indev_drv_t touchDriver;
static lv_obj_t* touchLabel;
static void readTouch(lv_indev_drv_t*,lv_indev_data_t* d){
 static int x=0,y=0;
 static bool blocked=false;
 int nx,ny;
 if(xt::read(nx,ny)){x=nx;y=ny;}
 if(xt::invalid())blocked=true;
 if(!xt::pressed()&&!xt::invalid())blocked=false;
 d->point.x=x;d->point.y=y;
 d->state=xt::pressed()&&!blocked?LV_INDEV_STATE_PR:LV_INDEV_STATE_REL;
}
static void clicked(lv_event_t*){
 static unsigned count=0;
 lv_label_set_text_fmt(touchLabel,"Touch count: %u",++count);
}
static lv_disp_draw_buf_t buffers;
static lv_disp_drv_t driver;
static lv_obj_t* label;
static lv_obj_t* bar;
static uint32_t pixels=0, transferUs=0, flushes=0;
static void flush(lv_disp_drv_t* d,const lv_area_t* a,lv_color_t* c){
 const uint32_t start=micros();
 const int w=a->x2-a->x1+1,h=a->y2-a->y1+1;
 lcd.startWrite();
 lcd.pushImageDMA(a->x1,a->y1,w,h,reinterpret_cast<lgfx::rgb565_t*>(c));
 lcd.waitDMA(); lcd.endWrite();
 transferUs+=micros()-start; pixels+=w*h; ++flushes;
 lv_disp_flush_ready(d);
}
void setup(){
 Serial.begin(115200);
 pinMode(38,OUTPUT); digitalWrite(38,LOW);
 lcd.init(); lcd.setRotation(1); lcd.fillScreen(0);
 digitalWrite(38,HIGH);
 lv_init();
 static_assert(LV_COLOR_DEPTH==16,"RGB565 required");
 constexpr size_t count=480*24;
 auto* a=static_cast<lv_color_t*>(heap_caps_malloc(count*sizeof(lv_color_t),MALLOC_CAP_DMA|MALLOC_CAP_INTERNAL));
 auto* b=static_cast<lv_color_t*>(heap_caps_malloc(count*sizeof(lv_color_t),MALLOC_CAP_DMA|MALLOC_CAP_INTERNAL));
 if(!a||!b){lcd.setCursor(12,12);lcd.print("DMA buffer allocation failed");while(true)delay(1000);}
 lv_disp_draw_buf_init(&buffers,a,b,count);
 lv_disp_drv_init(&driver);driver.hor_res=480;driver.ver_res=320;
 driver.draw_buf=&buffers;driver.flush_cb=flush;lv_disp_drv_register(&driver);
 auto* frame=heap_caps_malloc(480*320*sizeof(lv_color_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
 if(!frame){lcd.setCursor(12,12);lcd.print("Canvas allocation failed");while(true)delay(1000);}
 auto* canvas=lv_canvas_create(lv_scr_act());
 lv_canvas_set_buffer(canvas,frame,480,320,LV_IMG_CF_TRUE_COLOR);
 lv_obj_set_pos(canvas,0,0);
 lv_canvas_fill_bg(canvas,lv_color_hex(strata::bg),LV_OPA_COVER);
 static StrataLvgl renderer(canvas);strataRenderer=&renderer;
 lv_obj_add_flag(canvas,LV_OBJ_FLAG_CLICKABLE);
 lv_obj_add_event_cb(canvas,switchPanel,LV_EVENT_CLICKED,nullptr);
 xt::begin();
 lv_indev_drv_init(&touchDriver);touchDriver.type=LV_INDEV_TYPE_POINTER;
 touchDriver.read_cb=readTouch;lv_indev_drv_register(&touchDriver);
 demo.speedValid=true;demo.radar=true;demo.fresh=true;demo.phone=true;demo.bt=true;
 demo.gps=true;demo.voltageValid=true;demo.voltage=13.8;demo.brand=8;
 snprintf(demo.model,sizeof demo.model,"Durango R/T");

}
void loop(){
 static uint32_t last=millis(),report=last;
 uint32_t now=millis();lv_tick_inc(now-last);last=now;
 static uint32_t lastDraw=0;
 static uint32_t lastPanel=0;
 static unsigned switches=0;
 if(now-lastPanel>=5000){lastPanel=now;demo.panel=(demo.panel+1)%strata::PANEL_COUNT;++switches;}
 snprintf(demo.pi,sizeof demo.pi,"%s",(now/15000)%2?"PI":"");
 if(now-lastDraw>=100){
 lastDraw=now;demo.speed=(now/500)%121;demo.heading=(now/3000)%8;
 snprintf(demo.clock,sizeof demo.clock,"12:%02u",(unsigned)(now/60000)%60);
 // Synthetic alert cycle: never sourced from live detector data.
 static bool wasAlert=false;
 const bool alert=(now/10000)%2!=0;
 strataRenderer->beginFrame();
 if(alert!=wasAlert){
  strataRenderer->reset();
  strataRenderer->rect(0,0,320,240,strata::bg);
  wasAlert=alert;
 }
 if(alert){
  strata::Warning w;
  const unsigned sample=(now/2500)%7;
  const char* titles[]={"Ka 34.700","K 24.150","X 10.525","LASER","Ka 35.500","CAMERA","JAMMER"};
  snprintf(w.title,sizeof w.title,"%s",titles[sample]);
  snprintf(w.note,sizeof w.note,"%s",sample==4?"SIM: 2 ALERTS":sample==6?"SIM: JAMMER CONNECTED":"SIMULATED ALERT");
  w.bar=sample<3||sample==4;
  w.color=sample==0||sample==3||sample==6?0xFF4030:sample==1||sample==4?0xFFB030:0x8FB6FF;
  w.dir=w.bar?"FRS"[(now/1000)%3]:'N';
  w.strength=(now/500)%9;
  w.mute=(now/2000)%2?"MUTED":"MUTE";
  w.lock=(now/3000)%2?"LOCK":"";
  strata::warning(*strataRenderer,demo,w,strata::lime,true,true);
 }else{
  strata::draw(*strataRenderer,demo,strata::lime,true,true);
 }
 strataRenderer->endFrame();
 }
 lv_timer_handler();
 if(now-report>=1000){
 report=now;
 char msg[240];snprintf(msg,sizeof(msg),"LVGL + LovyanGFX\\n%lu px / %lu us / %lu flushes / panel=%d switches=%u pi=%u heap=%lu min=%lu psram=%lu",(unsigned long)pixels,(unsigned long)transferUs,(unsigned long)flushes,(int)demo.panel,switches,(unsigned)(demo.pi[0]!=0),(unsigned long)heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),(unsigned long)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),(unsigned long)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
 Serial.println(msg);pixels=transferUs=flushes=0;
 }
 delay(5);
}
