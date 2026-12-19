#pragma once
#include "lvgl_runtime.h"
#include "strata_lvgl.h"
#include "live_strata.h"
#include "touch.h"

namespace ui {
static CrowDisplay lcd;
static CrowLvglRuntime runtime(lcd);
static StrataLvgl* renderer=nullptr;
static crowrender::LiveStrata live;
static int gStrataPanel=0,gStrataBrand=0,gStrataLogo=0,gStrataZone=0;
static int gStAccent=0,gStPiMode=0;
static bool gStrata12h=true;
static char gStrataModel[24]="";
#include "../strata_data.h"
// Copy telemetry under the core lock; render only after releasing it.
struct LiveSnapshot { r8::Telemetry tel; r8::DetSettings det; };
static LiveSnapshot snap(){Guard gd; return {g.tel,g.det};}
static int NPICK=0;
static uint8_t pickList[1]={};
static const char* infoName(int){return "";}
static void cfgExtra(){Serial.print(" ui=lvgl-experimental");}
static bool command(const char*){return false;}
static void setBrightness(uint8_t duty){ledcWrite(0,duty);}
static void setLayout(int){live.invalidate();}
static void requestRebuild(){live.invalidate();}
static void begin(){
 gStrataPanel=strata::panel(prefs.getUChar("stpanel",0));
 gStrataBrand=strata::brand(prefs.getUChar("stbrand",0));
 gStrataLogo=strata::logoStyle(prefs.getUChar("stlogo",0));
 gStrataZone=strata::zone(prefs.getUChar("stzone",0));
 gStrata12h=prefs.getUChar("st12h",1)!=0;
 gStAccent=strata::colorIndex(prefs.getUChar("staccent",0));
 gStPiMode=strata::piMode(prefs.getUChar("stpimode",0));
 strlcpy(gStrataModel,prefs.getString("stmodel","").c_str(),sizeof gStrataModel);
 pinMode(38,OUTPUT);digitalWrite(38,LOW);
 lcd.init();lcd.setRotation(1);lcd.fillScreen(0);
 auto* canvas=runtime.begin(strata::bg);
 if(canvas){
  static StrataLvgl instance(canvas);
  renderer=&instance;
  xt::begin();
 }else{
  lcd.setCursor(12,12);lcd.print("LVGL allocation failed");
 }
 ledcSetup(0,5000,8);ledcAttachPin(38,0);
}
static void loop(const View& v){
 if(!renderer)return;
 runtime.tick(millis());
 const auto pv=piView();
 const bool alert=v.mode==M_ALERT||v.mode==M_CAM||pv.on;
 static crowtouch::Tap tap;
 static uint32_t lastTouch=0;
 if(millis()-lastTouch>=10){
  lastTouch=millis();
  int x=0,y=0;
  const bool sample=xt::read(x,y);
  if(tap.update(sample,xt::pressed(),xt::invalid(),x,y,alert?1:0,1)&&!alert){
   // Same home information-panel hit region as the existing Strata UI.
   if(tap.y>=32*320/240 && tap.y<206*320/240){
    gStrataPanel=(gStrataPanel+1)%strata::PANEL_COUNT;
    prefs.putUChar("stpanel",gStrataPanel);
    Serial.printf("[lvgl touch] panel=%d x=%d y=%d\n",gStrataPanel,tap.x,tap.y);
   }
  }
 }
 const auto data=strataData(v,snap(),pv);
 // Do not present an idle screen during an unsupported alert.
 if(alert){
  strata::Warning warning;
  snprintf(warning.title,sizeof warning.title,"ALERT - EXPERIMENTAL");
  snprintf(warning.note,sizeof warning.note,"Full alert UI not enabled");
  warning.color=0xFF3B30;
  warning.mute="";warning.lock="";
  live.render(*renderer,data,strata::palette[gStAccent],&warning);
 }else{
  live.render(*renderer,data,strata::palette[gStAccent]);
 }
 runtime.service();
}
}
