#include <Arduino.h>
#include "../boards/crowpanel/display_lgfx.h"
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
#include "../boards/crowpanel/lvgl_runtime.h"
static CrowLvglRuntime runtime(lcd);
void setup(){
 Serial.begin(115200);
 pinMode(38,OUTPUT); digitalWrite(38,LOW);
 lcd.init(); lcd.setRotation(1); lcd.fillScreen(0);
 digitalWrite(38,HIGH);
 auto* canvas=runtime.begin(strata::bg);
 if(!canvas){lcd.setCursor(12,12);lcd.print("LVGL buffer allocation failed");while(true)delay(1000);}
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
 static uint32_t report=millis();
 uint32_t now=millis();runtime.tick(now);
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
 runtime.service();
 if(now-report>=1000){
 report=now;
 char msg[240];snprintf(msg,sizeof(msg),"LVGL + LovyanGFX\\n%lu px / %lu us / %lu flushes / panel=%d switches=%u pi=%u heap=%lu min=%lu psram=%lu",(unsigned long)runtime.pixels,(unsigned long)runtime.transferUs,(unsigned long)runtime.flushes,(int)demo.panel,switches,(unsigned)(demo.pi[0]!=0),(unsigned long)heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),(unsigned long)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),(unsigned long)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
 Serial.println(msg);runtime.pixels=runtime.transferUs=runtime.flushes=0;
 }
 delay(5);
}
