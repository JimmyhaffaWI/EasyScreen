#pragma once
#include "lvgl_runtime.h"
#include "strata_lvgl.h"
#include "live_strata.h"

namespace ui {
static CrowDisplay lcd;
static CrowLvglRuntime runtime(lcd);
static StrataLvgl* renderer=nullptr;
static crowrender::LiveStrata live;
static int NPICK=0;
static uint8_t pickList[1]={};
static const char* infoName(int){return "";}
static void cfgExtra(){Serial.print(" ui=lvgl-experimental");}
static bool command(const char*){return false;}
static void setBrightness(uint8_t duty){ledcWrite(0,duty);}
static void setLayout(int){live.invalidate();}
static void requestRebuild(){live.invalidate();}
static void begin(){
 pinMode(38,OUTPUT);digitalWrite(38,LOW);
 lcd.init();lcd.setRotation(1);lcd.fillScreen(0);
 auto* canvas=runtime.begin(strata::bg);
 if(canvas){
  static StrataLvgl instance(canvas);
  renderer=&instance;
 }else{
  lcd.setCursor(12,12);lcd.print("LVGL allocation failed");
 }
 ledcSetup(0,5000,8);ledcAttachPin(38,0);
}
static void loop(const View&){
 if(!renderer)return;
 runtime.tick(millis());
 // Explicit placeholder until the live telemetry and alert adapters are wired.
 static strata::Data pending;
 static bool first=true;
 if(first){
  renderer->beginFrame();
  renderer->rect(0,0,320,240,strata::bg);
  renderer->text(8,60,304,60,"EXPERIMENTAL UI",strata::white,1);
  renderer->text(8,130,304,50,"Live alerts not enabled",strata::white,0);
  renderer->endFrame();
  first=false;
 }
 runtime.service();
}
}
