#pragma once
#include "../auto_dim.h"
#include "lvgl_runtime.h"
#include "strata_lvgl.h"
#include "live_strata.h"
#include "touch.h"
#include "net_update.h"
#include "wifi_editor.h"
#include "wifi_scan.h"
#include "update_prompt.h"
#include <esp_wifi.h>
#include "strata_menu.h"
#include "rtc_bm8563.h"
#include "../theme_opts.h"
#ifndef CROWPANEL_ALL
#define CROWPANEL_ALL 0
#endif
#ifndef CROWPANEL_CLASSIC
#define CROWPANEL_CLASSIC 0
#endif
#ifndef CROWPANEL_UNIDEN
#define CROWPANEL_UNIDEN 0
#endif
#ifndef CROWPANEL_HORIZON
#define CROWPANEL_HORIZON 0
#endif
#if CROWPANEL_HORIZON || CROWPANEL_ALL
#include "horizon_native.h"
#endif
#define CROWPANEL_NATIVE_RADAR (CROWPANEL_CLASSIC || CROWPANEL_UNIDEN)
#if CROWPANEL_NATIVE_RADAR
#include "classic_native.h"
#endif
#if CROWPANEL_UNIDEN || CROWPANEL_ALL
#include "uniden_native.h"
#endif
#ifndef CROWPANEL_REDLINE
#define CROWPANEL_REDLINE 0
#endif
#ifndef CROWPANEL_SCOPE
#define CROWPANEL_SCOPE 0
#endif
#ifndef CROWPANEL_VALENTINE
#define CROWPANEL_VALENTINE 0
#endif
#ifndef CROWPANEL_NEXUS
#define CROWPANEL_NEXUS 0
#endif
#define CROWPANEL_OWNLOOK (CROWPANEL_REDLINE || CROWPANEL_SCOPE || CROWPANEL_VALENTINE || CROWPANEL_NEXUS || CROWPANEL_ALL)   // a look with its own drawing and settings
#if CROWPANEL_ALL
#include "look_switch.h"
namespace crowlook = crowswitch;
#elif CROWPANEL_REDLINE
#include "redline_native.h"
namespace crowlook = crowredline;
#elif CROWPANEL_SCOPE
#include "scope_native.h"
namespace crowlook = crowscope;
#elif CROWPANEL_VALENTINE
#include "valentine_native.h"
namespace crowlook = crowvalentine;
#elif CROWPANEL_NEXUS
#include "nexus_native.h"
namespace crowlook = crownexus;
#endif

namespace ui {
// Menu rows and page buttons: an own look takes its colors; the others are blue-grey.
#if CROWPANEL_OWNLOOK
static unsigned kMenuTile=0,kMenuButton=0;
#else
static constexpr unsigned kMenuTile=0x18232D,kMenuButton=0x26303A;
#endif
static CrowDisplay lcd;
static CrowLvglRuntime runtime(lcd);
static StrataLvgl* renderer=nullptr;
static crowrender::LiveStrata live;
#if CROWPANEL_NATIVE_RADAR
#if CROWPANEL_UNIDEN
static crowuniden::Live classicLive;
#elif CROWPANEL_OWNLOOK
static crowlook::Live classicLive;
static void lookColors(){kMenuTile=classicLive.menuTile;kMenuButton=classicLive.menuButton;}
static int lookChoices(int i){const char* const* names=nullptr;return classicLive.choices(i,names);}
#else
static crowclassic::Live classicLive;
#endif
static void classicLoad();
#endif
#define HAS_UNIDEN (CROWPANEL_UNIDEN || CROWPANEL_ALL)
#define HAS_HORIZON (CROWPANEL_HORIZON || CROWPANEL_ALL)
#define HAS_STRATA ((!CROWPANEL_NATIVE_RADAR && !CROWPANEL_HORIZON) || CROWPANEL_ALL)
#if CROWPANEL_ALL
#define IS_STRATA (classicLive.look()==crowswitch::Strata)
#define IS_UNIDEN (classicLive.look()==crowswitch::Uniden)
#define IS_HORIZON (classicLive.look()==crowswitch::Horizon)
#define IS_NATIVE (crowswitch::lookFamily(classicLive.look())==1)
#define LOOK_IS_CLASSIC (classicLive.isClassic()||IS_UNIDEN)
#define LOOK_NO_INFO (!classicLive.hasInfoBox())
#define CLASSIC_LOOK classicLive.isClassic()
static crowuniden::Live unidenLive;
#else
#define IS_STRATA (!CROWPANEL_NATIVE_RADAR && !CROWPANEL_HORIZON)
#define IS_UNIDEN CROWPANEL_UNIDEN
#define IS_HORIZON CROWPANEL_HORIZON
#define IS_NATIVE CROWPANEL_NATIVE_RADAR
#define LOOK_IS_CLASSIC false
#define LOOK_NO_INFO (CROWPANEL_SCOPE||CROWPANEL_VALENTINE)
#define CLASSIC_LOOK (!CROWPANEL_OWNLOOK&&!CROWPANEL_UNIDEN)
#if CROWPANEL_UNIDEN
#define unidenLive classicLive
#endif
#endif
static int gStrataPanel=0,gStrataBrand=0,gStrataLogo=0,gStrataZone=0;
static int gStAccent=0,gStPiMode=0;
static bool gStBandMatch=false;                 // Strata alerts in the detector's arrow colors instead of the accent
static bool gStrata12h=true;
static crowrtc::Status rtcStatus=crowrtc::Status::Unavailable;
static bool gAlertBtns=true;
#if HAS_HORIZON
static crowhorizon::Live horizonLive;
static unsigned horizonScene=0;
#endif
static char gStrataModel[24]="";
#if HAS_STRATA
#include "../strata_data.h"
#endif
// Copy telemetry under the core lock; render only after releasing it.
struct LiveSnapshot { r8::Telemetry tel; r8::DetSettings det; r8::AlertSnapshot alerts; };
static LiveSnapshot snap(){Guard gd; return {g.tel,g.det,g.alerts};}
static int NPICK=0;
static uint8_t pickList[1]={};
static const char* infoName(int){return "";}
static void cfgExtra(){Serial.print(" ui=lvgl-experimental opts=1");}
static bool command(const char* c);   // the look's settings over USB, below
static void setBrightness(uint8_t duty){ledcWrite(0,duty);}
static void requestRebuild(){live.invalidate();
#if HAS_HORIZON
 horizonLive.invalidate();
#endif
#if CROWPANEL_NATIVE_RADAR
 classicLive.invalidate();
#endif
#if CROWPANEL_ALL
 unidenLive.invalidate();
#endif
}
static void setLayout(int){requestRebuild();}
static void begin(){
#if HAS_HORIZON
 horizonScene=prefs.getUChar("hzscene",0)&3;
#endif
#if CROWPANEL_NATIVE_RADAR
 classicLoad();
#endif
 gStrataPanel=strata::panel(prefs.getUChar("stpanel",0));
 gStrataBrand=strata::brand(prefs.getUChar("stbrand",0));
 gStrataLogo=strata::logoStyle(prefs.getUChar("stlogo",0));
 gStrataZone=strata::zone(prefs.getUChar("stzone",0));
 gStrata12h=prefs.getUChar("st12h",1)!=0;
 gStBandMatch=prefs.getBool("stbandmatch",false);
 gAlertBtns=IS_UNIDEN||prefs.getBool("btns",true);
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
  rtcStatus=crowrtc::restore(prefs);
  Serial.printf("[clock] RTC: %s\n",crowrtc::label(rtcStatus));
 }else{
  lcd.setCursor(12,12);lcd.print("LVGL allocation failed");
 }
 ledcSetup(0,5000,8);ledcAttachPin(38,0);
}
static bool menuOpen=false, menuDirty=true;
static int menuPage=0;
static bool menuPiConnected=false;
static int menuBonds=-2;
// Classic uses the same core telemetry and preferences as the established builds.
#if CROWPANEL_NATIVE_RADAR
static bool classicInfoMatch=true,classicClockPanel=false,classicOwnColors=false;
static int classicFrameColor=5;
#if HAS_UNIDEN
static bool unidenScanBar=true;
static uint8_t unidenInfoExtra=0; // 1 speed + heading, 2 altitude
#endif
static int classicPickerPage=0,classicColorsPage=0;
static constexpr int CLASSIC_INFO=21,CLASSIC_COLORS=22;
static const char* classicInfoName(){
 if(classicClockPanel)return "Clock";
 if(classicInfoMatch)return "Match detector";
#if HAS_UNIDEN
 if(IS_UNIDEN&&unidenInfoExtra==1)return "Speed + heading";
 if(IS_UNIDEN&&unidenInfoExtra==2)return "Altitude";
#endif
 if(gInfo>=0&&gInfo<IB_N)return IB_NAME[gInfo];
#ifdef HAVE_BRANDS
 if(gInfo>=IB_N&&gInfo<IB_N+NBRANDS)return BRANDS[gInfo-IB_N].name;
#endif
 return "Speed";
}
// In the all-in-one build Uniden and Classic each keep their own colors (Uniden starts from the shared ones).
static const char* colorKey(const char* classic,const char* uniden){
#if CROWPANEL_ALL
 if(IS_UNIDEN)return uniden;
#endif
 return classic;
}
#if CROWPANEL_ALL
static uint8_t unidenArrowCol[AB_N];
#endif
static uint8_t* lookArrows(){
#if CROWPANEL_ALL
 if(IS_UNIDEN)return unidenArrowCol;
#endif
 return gArrowCol;
}
static void loadColors(){
 classicOwnColors=prefs.getUChar(colorKey("colsrc","ucolsrc"),prefs.getUChar("colsrc",0))!=0;
 classicFrameColor=prefs.getUChar(colorKey("frame","uframe"),prefs.getUChar("frame",5))&7;
#if CROWPANEL_ALL
 memcpy(unidenArrowCol,gArrowCol,AB_N);
 if(prefs.getBytesLength("uacol")==AB_N)prefs.getBytes("uacol",unidenArrowCol,AB_N);
#endif
}
static int classicAb(r8::BandGrp b){
 switch(b){case r8::BG_K:return AB_K;case r8::BG_KA:return AB_KA;case r8::BG_MRCD:return AB_MR;
 case r8::BG_GATSO:return AB_CAM;case r8::BG_LASER:return AB_LASER;default:return AB_X;}
}
static unsigned classicArrow(const r8::DetSettings& d,r8::BandGrp b,char dir){
 if(classicOwnColors)return r8::ARROW_PALETTE[lookArrows()[classicAb(b)]%7];
 if(IS_UNIDEN&&gV1Active)return 0xFF2A1E;
 const uint8_t v=b==r8::BG_LASER?(dir=='R'&&d.laserArrowR!=0xff?d.laserArrowR:d.laserArrowF)
  :(dir=='R'&&d.rearArrow[b]!=0xff?d.rearArrow[b]:d.arrow[b]);
 return r8::ARROW_PALETTE[v%7];
}
static unsigned classicBand(const r8::DetSettings& d,r8::BandGrp b,char dir,int strength){
 if(classicOwnColors||b==r8::BG_LASER||(IS_UNIDEN&&gV1Active))return classicArrow(d,b,dir);
 const uint8_t v=d.bandCol[b];
 return v==r8::BANDCOL_SIGNAL?crowclassic::segment(strength>0?strength-1:0):
  v==r8::BANDCOL_ARROW?classicArrow(d,b,dir):r8::ARROW_PALETTE[(v-1)%7];
}
static unsigned classicAccent(const r8::DetSettings& d){return IS_UNIDEN&&gV1Active&&!classicOwnColors?0xFF2A1E:r8::BG_PALETTE[(classicOwnColors?classicFrameColor:d.bgColor)&7];}
static void classicLoad(){
 classicInfoMatch=prefs.getBool("ibmatch",true);
 classicClockPanel=prefs.getBool("clclock",false);
#if HAS_UNIDEN
 unidenScanBar=prefs.getBool("uscan",true);
 unidenInfoExtra=prefs.getUChar("uiboxextra",0);
 if(unidenInfoExtra>2)unidenInfoExtra=0;
 if(classicClockPanel||classicInfoMatch)unidenInfoExtra=0;
#endif
#if CROWPANEL_OWNLOOK
 classicLive.load(prefs);
 lookColors();
#endif
 loadColors();
}
#if CROWPANEL_OWNLOOK
static void lookSet(int i,int v){classicLive.set(i,v);classicLive.save(prefs);lookColors();}
static void lookReset(){classicLive.reset();classicLive.save(prefs);lookColors();}
// The look's own settings page: one row per setting, then Reset.
static void drawLookSettings(){
 auto& g=*renderer;const unsigned a=classicLive.accent();const int n=classicLive.count();
 g.beginFrame();g.rect(0,0,320,240,0);
 g.text(8,0,244,32,classicLive.title(),strata::white,1);
 g.textBg(260,0,60,32,"BACK",strata::white,0,kMenuButton);
 for(int row=0;row<4;row++){
  const int i=classicColorsPage*4+row;if(i>n)break;
  const int y=36+row*40;const bool reset=i==n;
  const char* const* names=nullptr;if(!reset)classicLive.choices(i,names);
  g.textBg(8,y,176,36,reset?"Reset":classicLive.name(i),strata::white,0,kMenuTile,true);
  g.textBg(184,y,128,36,reset?"Defaults":names[classicLive.get(i)],reset?a:classicLive.valueColor(i),0,kMenuTile);
 }
 g.textBg(8,202,144,36,"PREVIOUS",classicColorsPage>0?strata::white:strata::grey,0,kMenuButton);
 g.textBg(168,202,144,36,"NEXT",(classicColorsPage+1)*4<=n?strata::white:strata::grey,0,kMenuButton);
 g.endFrame();
}
static void lookSettingsTap(int x,int y){
 const int n=classicLive.count();
 if(y<32&&x>=260){menuPage=crowmenu::Display;menuDirty=true;return;}
 if(y>=202&&y<238){
  if(x>=8&&x<152&&classicColorsPage>0)--classicColorsPage;
  else if(x>=168&&x<312&&(classicColorsPage+1)*4<=n)++classicColorsPage;
  menuDirty=true;return;
 }
 if(x<8||x>=312||y<36||y>=196||(y-36)%40>=36)return;
 const int i=classicColorsPage*4+(y-36)/40;if(i>n)return;
 const char* const* names=nullptr;
 if(i==n)lookReset();else lookSet(i,(classicLive.get(i)+1)%classicLive.choices(i,names));
 menuDirty=true;
}
#endif
static unsigned menuAccent();
static int classicChoice(int i){
#if HAS_UNIDEN
 if(IS_UNIDEN){
  // Common numeric choices first, then the same logo/brand IDs as Classic.
  const int first[]={-1,IB_SPEED,-3,IB_VOLT,IB_COMPASS,-4,-2};
  if(i>=0&&i<7)return first[i];
  return i-7+IB_LOGO1;
 }
#endif
 if(i==0)return -1; // match detector
 if(i==1)return -2; // local clock
 return i-2;
}
static const char* classicChoiceName(int i){
 const int v=classicChoice(i);
 if(v==-1)return "Match detector";
 if(v==-2)return "Clock";
 if(v==-3)return "Speed + heading";
 if(v==-4)return "Altitude";
 if(v>=0&&v<IB_N)return IB_NAME[v];
#ifdef HAVE_BRANDS
 if(v>=IB_N&&v<IB_N+NBRANDS)return BRANDS[v-IB_N].name;
#endif
 return "";
}
static constexpr int classicChoiceMax=7+IB_N+NBRANDS;
static int classicChoiceCount(){return IS_UNIDEN?7+IB_N-IB_LOGO1+NBRANDS:2+IB_N+NBRANDS;}
static bool classicPicked(int v){        // a specific box (not clock, not match) is the chosen one
#if HAS_UNIDEN
 if(IS_UNIDEN)return unidenInfoExtra==1?v==-3:unidenInfoExtra==2?v==-4:v>=0&&gInfo==v;
#endif
 return v>=0&&gInfo==v;
}
static void drawClassicPicker(){
#if CROWPANEL_OWNLOOK
 if(menuPage==CLASSIC_COLORS&&!LOOK_IS_CLASSIC){drawLookSettings();return;}
 auto& g=*renderer;const unsigned a=menuAccent();
#else
 auto& g=*renderer;const unsigned a=classicAccent(snap().det);
#endif
 const bool info=menuPage==CLASSIC_INFO;
 g.beginFrame();g.rect(0,0,320,240,0);
 g.text(8,0,244,32,info?"INFORMATION BOX":IS_UNIDEN?"UNIDEN COLORS":"CLASSIC COLORS",strata::white,1);
 g.textBg(260,0,60,32,"BACK",strata::contrast(a),0,a);
 const int page=info?classicPickerPage:classicColorsPage;
 const int total=info?classicChoiceCount():2+AB_N-int(IS_UNIDEN);
 for(int row=0;row<4;row++){
  const int i=page*4+row;if(i>=total)break;
  const int y=36+row*40;
  const char* name=info?classicChoiceName(i):i==0?"Color source":i==1?"Frame color":AB_NAME[i-2];
  const char* val="";
  if(info){
    const int v=classicChoice(i);
    bool selected=(v==-2&&classicClockPanel)||(v==-1&&!classicClockPanel&&classicInfoMatch);
    if(!classicClockPanel&&!classicInfoMatch){
   selected=selected||classicPicked(v);
    }
    val=selected?"Selected":">";
  }
  else if(i==0)val=classicOwnColors?"Display only":"Match detector";
  else if(!classicOwnColors)val="Detector";
  else if(i==1)val=r8::BG_NAMES[classicFrameColor];
  else val=lookArrows()[i-2]>=AC_N?"Off":AC_NAME[lookArrows()[i-2]];
  g.textBg(8,y,176,36,name,strata::white,0,kMenuTile,true);
  g.textBg(184,y,128,36,val,a,0,kMenuTile);
 }
 g.textBg(8,202,144,36,"PREVIOUS",page>0?strata::white:strata::grey,0,kMenuButton);
 g.textBg(168,202,144,36,"NEXT",(page+1)*4<total?strata::white:strata::grey,0,kMenuButton);
 g.endFrame();
}
static void classicPickerTap(int x,int y){
#if CROWPANEL_OWNLOOK
 if(menuPage==CLASSIC_COLORS&&!LOOK_IS_CLASSIC){lookSettingsTap(x,y);return;}
#endif
 if(y<32&&x>=260){menuPage=crowmenu::Display;menuDirty=true;return;}
 const bool info=menuPage==CLASSIC_INFO;
 int& page=info?classicPickerPage:classicColorsPage;
 const int total=info?classicChoiceCount():2+AB_N-int(IS_UNIDEN);
 if(y>=202&&y<238){if(x>=8&&x<152&&page>0)--page;else if(x>=168&&x<312&&(page+1)*4<total)++page;menuDirty=true;return;}
 if(x<8||x>=312||y<36||y>=196||(y-36)%40>=36)return;
 const int i=page*4+(y-36)/40;if(i>=total)return;
 if(info){
  const int v=classicChoice(i);classicClockPanel=v==-2;classicInfoMatch=v==-1;
#if HAS_UNIDEN
  unidenInfoExtra=!IS_UNIDEN?0:v==-3?1:v==-4?2:0;prefs.putUChar("uiboxextra",unidenInfoExtra);
#endif
  if(v>=0){gInfo=v;prefs.putUChar("ibox",gInfo);}
  prefs.putBool("clclock",classicClockPanel);prefs.putBool("ibmatch",classicInfoMatch);menuPage=crowmenu::Display;
 }else if(i==0){classicOwnColors=!classicOwnColors;prefs.putUChar(colorKey("colsrc","ucolsrc"),classicOwnColors);}
 else if(classicOwnColors&&i==1){classicFrameColor=(classicFrameColor+1)%8;prefs.putUChar(colorKey("frame","uframe"),classicFrameColor);}
 else if(classicOwnColors){const int ab=i-2;lookArrows()[ab]=(lookArrows()[ab]+1)%(ab==AB_CLEAR?AC_N+1:AC_N);prefs.putBytes(colorKey("acol","uacol"),lookArrows(),AB_N);}
 classicLive.invalidate();menuDirty=true;
}
#endif

static unsigned menuAccent(){
#if HAS_HORIZON
 if(IS_HORIZON)return HZ_ENV[horizonScene][3];
#endif
#if CROWPANEL_ALL
 if(IS_STRATA)return strata::palette[gStAccent];
 if(LOOK_IS_CLASSIC)classicLive.classicTint=classicAccent(snap().det);
#endif
#if CROWPANEL_OWNLOOK
 return classicLive.accent();
#elif CROWPANEL_NATIVE_RADAR
 return classicAccent(snap().det);
#else
 return strata::palette[gStAccent];
#endif
}

// Separate the diagnostic AP from the saved home network used by OTA.
static constexpr int WIFI_SETUP=18, WIFI_EDITOR=19, WIFI_SCAN=20;
static int wifiEditorParent=WIFI_SETUP;
static int wifiParent=5;
static crowwifi::Editor wifiEditor;
static const char* wifiNotice="";
static crowwifi::Networks wifiNetworks;
static int wifiScanPage=0;
static bool wifiScanning=false,wifiScanFailed=false,wifiScanOwnRadio=false;
static uint32_t wifiScanStarted=0;
static void releaseWifiScan(bool stop){
 if(stop&&wifiScanning)esp_wifi_scan_stop();
 WiFi.scanDelete();
 if(wifiScanOwnRadio&&!dg::wifiOn)WiFi.mode(WIFI_OFF);
 wifiScanOwnRadio=false;wifiScanning=false;
}
static void finishWifiScan(int n){
 wifiNetworks.clear();wifiScanFailed=n<0;
 for(int i=0;i<n&&i<256;i++){
  const String ssid=WiFi.SSID(i);
  wifiNetworks.add(ssid.c_str(),WiFi.RSSI(i),WiFi.encryptionType(i)==WIFI_AUTH_OPEN);
 }
 releaseWifiScan(false);wifiScanPage=0;menuDirty=true;
}
static void beginWifiScan(){
 if(wifiScanning)return;
 wifiNetworks.clear();wifiScanPage=0;wifiScanFailed=false;wifiNotice="";
 menuPage=WIFI_SCAN;menuDirty=true;
 wifiScanOwnRadio=!dg::wifiOn&&WiFi.getMode()==WIFI_OFF;
 if(wifiScanOwnRadio&&!WiFi.mode(WIFI_STA)){wifiScanOwnRadio=false;wifiScanFailed=true;return;}
 wifiScanStarted=millis();
 const int result=WiFi.scanNetworks(true,false);
 if(result==WIFI_SCAN_RUNNING)wifiScanning=true;
 else finishWifiScan(result);
}
// Poll instead of blocking the display loop or interrupting the detector link.
static bool pollWifiScan(){
 if(!wifiScanning)return false;
 const int n=WiFi.scanComplete();
 if(n!=WIFI_SCAN_RUNNING){finishWifiScan(n);return true;}
 if(millis()-wifiScanStarted>=15000){
  releaseWifiScan(true);wifiScanFailed=true;menuDirty=true;return true;
 }
 return false;
}
static void drawWifiScan(){
 auto& g=*renderer;const unsigned a=menuAccent();
 g.beginFrame();g.rect(0,0,320,240,strata::bg);
 g.text(8,0,244,32,"CHOOSE WI-FI NETWORK",strata::white,1);
 g.textBg(260,0,60,32,"BACK",strata::contrast(a),0,a);
 char info[48];
 if(wifiScanning)snprintf(info,sizeof info,"Scanning...");
 else if(wifiScanFailed)snprintf(info,sizeof info,"Scan failed - try Rescan");
 else if(!wifiNetworks.count)snprintf(info,sizeof info,"No networks found");
 else snprintf(info,sizeof info,"%d networks | Page %d/%d",wifiNetworks.count,wifiScanPage+1,wifiNetworks.pages());
 g.text(8,32,304,19,info,a,0);
 const String saved=prefs.getString("ssid","");
 for(int r=0;r<crowwifi::scanPageSize;r++){
  const int i=wifiScanPage*crowwifi::scanPageSize+r;
  if(i>=wifiNetworks.count)break;
  const auto& n=wifiNetworks.data[i];
  const int y=crowwifi::scanRowTop+r*crowwifi::scanRowStep;
  const unsigned bg=saved==n.ssid?0x29404A:kMenuTile;
  char strength[32];snprintf(strength,sizeof strength,"%ld dBm %s",(long)n.rssi,n.open?"Open":"Locked");
  g.textBg(8,y,195,crowwifi::scanRowHeight,n.ssid,strata::white,0,bg,true);
  g.textBg(203,y,109,crowwifi::scanRowHeight,strength,a,0,bg);
 }
 const char* buttons[]={"RESCAN","OTHER","PREV","NEXT"};
 for(int i=0;i<4;i++){
  const bool enabled=(i<=1)?!wifiScanning:i==2?wifiScanPage>0:wifiScanPage+1<wifiNetworks.pages();
  g.textBg(i*80+2,202,76,36,buttons[i],enabled?strata::white:strata::grey,0,kMenuButton);
 }
 g.endFrame();
}

static void openWifiSetup(int parent){
 wifiEditor.reset();wifiNotice="";wifiParent=parent;
 menuPage=WIFI_SETUP;menuDirty=true;
}
static void startWifiEdit(){
 wifiEditorParent=WIFI_SCAN;
 const String ssid=prefs.getString("ssid",""),pass=prefs.getString("pass","");
 wifiEditor.begin(ssid.c_str(),pass.c_str());
 wifiNotice="";menuPage=WIFI_EDITOR;menuDirty=true;
}
static void drawWifiSetup(){
 auto& g=*renderer;const unsigned a=menuAccent();
 const String ssid=prefs.getString("ssid","");
 g.beginFrame();g.rect(0,0,320,240,strata::bg);
 g.text(8,0,244,32,"WI-FI SETUP",strata::white,1);
 g.textBg(260,0,60,32,"BACK",strata::contrast(a),0,a);
 g.rowText(8,38,304,24,"Saved home network (for updates)",strata::grey,0);
 g.textBg(8,64,304,44,ssid.length()?ssid.c_str():"Choose Wi-Fi network",strata::contrast(a),0,a);
 g.rowText(8,118,304,26,"Diagnostic Wi-Fi log",strata::white,0);
 char ap[40]="Log access point: OFF";
 if(dg::wifiOn)snprintf(ap,sizeof ap,"Log Wi-Fi ON, password %s",dg::apPass);
 g.textBg(8,146,304,40,ap,strata::white,0,kMenuButton);
 g.text(8,192,304,40,wifiNotice[0]?wifiNotice:dg::wifiOn?"Join " BOARD_WIFI_AP_SSID ", open 192.168.4.1":"Tap network above to scan",wifiNotice[0]?a:strata::grey,0);
 g.endFrame();
}
static void drawWifiEditor(){
 auto& g=*renderer;const unsigned a=menuAccent();
 const bool network=wifiEditor.field==crowwifi::Field::Network;
 g.beginFrame();g.rect(0,0,320,240,strata::bg);
 g.text(0,0,320,24,wifiNotice[0]?wifiNotice:network?"NETWORK NAME (SSID)":"WI-FI PASSWORD",wifiNotice[0]?0xFF8A70:strata::white,0);
 char field[40];
 const size_t n=strlen(wifiEditor.value());
 if(network){
  if(n>25)snprintf(field,sizeof field,"...%s",wifiEditor.value()+n-22);
  else snprintf(field,sizeof field,"%s",n?wifiEditor.value():"Enter network name");
 }else if(n)snprintf(field,sizeof field,"Password hidden (%u chars)",(unsigned)n);
 else snprintf(field,sizeof field,"Blank = open network");
 g.textBg(2,26,315,28,field,a,0,kMenuButton);
 const char* keys=crowwifi::keys(wifiEditor.mode);
 for(int i=0;keys[i];i++){
  char key[]={keys[i],0};
  g.textBg(crowwifi::keyLeft+(i%crowwifi::cols)*crowwifi::keyW,
   crowwifi::keyTop+(i/crowwifi::cols)*crowwifi::keyH,crowwifi::keyW-2,crowwifi::keyH-2,
   keys[i]==' '?"SPACE":key,strata::white,0,kMenuButton);
 }
 const char* mode=wifiEditor.mode==crowwifi::Mode::Lower?"ABC":wifiEditor.mode==crowwifi::Mode::Upper?"SYM":"abc";
 const char* actions[]={"CANCEL",mode,"CLEAR","DEL",network?"NEXT":"SAVE"};
 for(int i=0;i<5;i++)g.textBg(i*crowwifi::footerW,crowwifi::footerTop,crowwifi::footerW-2,38,
  actions[i],i==4?strata::contrast(a):strata::white,0,i==4?a:kMenuButton);
 g.endFrame();
}
static void wifiEditorTap(int x,int y){
 using crowwifi::Action;
 wifiNotice="";
 switch(crowwifi::footerAt(x,y)){
  case Action::Cancel:wifiEditor.reset();menuPage=wifiEditorParent;break;
  case Action::Mode:wifiEditor.cycle();break;
  case Action::Clear:wifiEditor.clear();break;
  case Action::Delete:wifiEditor.erase();break;
  case Action::Confirm:
   if(wifiEditor.field==crowwifi::Field::Network){
    if(!wifiEditor.next())wifiNotice="Enter a network name";
   }else if(wifiEditor.field==crowwifi::Field::Password){
    const String oldSsid=prefs.getString("ssid",""),oldPass=prefs.getString("pass","");
    if(oldSsid!=wifiEditor.ssid)prefs.putString("ssid",wifiEditor.ssid);
    if(oldPass!=wifiEditor.pass)prefs.putString("pass",wifiEditor.pass);
    // Reading back works for empty (open-network) passwords as well.
    if(prefs.getString("ssid","")==wifiEditor.ssid&&prefs.getString("pass","")==wifiEditor.pass){
     wifiEditor.reset();wifiNotice="Saved for the next connection";menuPage=WIFI_SETUP;
    }else{
     prefs.putString("ssid",oldSsid);prefs.putString("pass",oldPass);
     wifiNotice="Save failed - try again";
    }
   }
   break;
  default:wifiEditor.key(crowwifi::keyAt(wifiEditor.mode,x,y));break;
 }
 menuDirty=true;
}
static void wifiSetupTap(int x,int y){
 if(y<32&&x>=260){menuPage=wifiParent;wifiNotice="";}
 else if(x>=8&&x<312&&y>=64&&y<108){beginWifiScan();return;}
 else if(x>=8&&x<312&&y>=146&&y<186){
  if(dg::wifiOn)dg::wifiStop();else dg::wifiStart(prefs);
  wifiNotice="";
 }
 menuDirty=true;
}
static void wifiScanTap(int x,int y){
 if(y<32&&x>=260){
  if(wifiScanning)releaseWifiScan(true);
  menuPage=WIFI_SETUP;menuDirty=true;return;
 }
 if(wifiScanning)return;
 if(y>=202&&y<238){
  if(x>=2&&x<78)beginWifiScan();
  else if(x>=82&&x<158)startWifiEdit();
  else if(x>=162&&x<238&&wifiScanPage>0)--wifiScanPage;
  else if(x>=242&&x<318&&wifiScanPage+1<wifiNetworks.pages())++wifiScanPage;
  menuDirty=true;return;
 }
 const int i=wifiNetworks.hit(wifiScanPage,x,y);
 if(i<0)return;
 const auto& n=wifiNetworks.data[i];
 const String ssid=prefs.getString("ssid",""),pass=prefs.getString("pass","");
 wifiEditor.begin(n.ssid,!n.open&&ssid==n.ssid?pass.c_str():"");
 wifiEditor.next(); // selected SSID is already known: go directly to password/save
 wifiEditorParent=WIFI_SCAN;wifiNotice="";menuPage=WIFI_EDITOR;menuDirty=true;
}
// Enable only after a matching release manifest and OTA layout are validated.
#ifndef CROWPANEL_LVGL_OTA_READY
#define CROWPANEL_LVGL_OTA_READY 0
#endif
#if CROWPANEL_LVGL_OTA_READY
static void updateStatus(const char* msg){
 Serial.printf("[lvgl update] %s\n",msg);
 prefs.putString("updstep",msg);
 renderer->beginFrame();
 renderer->rect(0,0,320,240,strata::bg);
 renderer->text(0,12,320,40,"SOFTWARE UPDATE",strata::white,1);
 renderer->text(8,72,304,64,msg,strata::white,0);
 renderer->text(8,196,304,32,"BOOT button = cancel",strata::grey,0);
 renderer->endFrame();
 runtime.tick(millis());runtime.service();
}
static void updateProgress(int pct){
 renderer->beginFrame();
 renderer->rect(8,150,304,20,strata::grey);
 if(pct>0)renderer->rect(8,150,304*pct/100,20,menuAccent());
 renderer->endFrame();runtime.tick(millis());runtime.service();
}
static void updateTask(void*){
 const String ssid=prefs.getString("ssid",""),pass=prefs.getString("pass","");
 String err;net::Manifest m;bool ok=false;
 if(!ssid.length())err="Wi-Fi not configured";
 else if(!net::maxApp())err="No spare OTA slot";
 else {
  gLinkEnabled=false;
#if !DEMO_MODE
  linkStopNow("software update");   // a pairing under way must not hold the BLE task past the wait below
  relayStop();
#endif
  if(dg::wifiOn)dg::wifiStop();
  updateStatus("Pausing Bluetooth...");
#if !DEMO_MODE
  const uint32_t start=millis();
  while(!gBleStopped&&millis()-start<9000)delay(50);
  if(!gBleStopped)err="Bluetooth did not stop";
  else NimBLEDevice::deinit(false);
#endif
  if(!err.length()){
   if(!net::join(ssid.c_str(),pass.c_str(),updateStatus))err="Wi-Fi connection failed";
   else {
    // Persist only a confirmed fresh network synchronization, not stale system time.
    const bool synced=net::syncClock(updateStatus,true);
    if(synced)rtcStatus=crowrtc::save(prefs,int64_t(time(nullptr)));
    else if(net::cancelled()||time(nullptr)<=crowrtc::firstEpoch)err="Clock sync failed";
   }
   if(!err.length()&&net::fetchManifest(m,DEMO_MODE,updateStatus,err)){
    if(m.build==FW_BUILD)updateStatus("Already up to date");
    else ok=net::install(m,updateStatus,updateProgress,err);
   }
  }
 }
 WiFi.disconnect(true);WiFi.mode(WIFI_OFF);
 updateStatus(ok?"Installed. Restarting...":err.length()?err.c_str():"Already up to date");
 delay(2500);ESP.restart();
 vTaskDelete(nullptr);
}
static void startUpdate(){
 if(xTaskCreatePinnedToCore(updateTask,"lvgl-ota",24576,nullptr,2,nullptr,1)!=pdPASS){
  prefs.putString("updstep","No memory for update task");menuDirty=true;return;
 }
 for(;;)delay(50);
}
#endif
static void drawUpdateInfo(){
 auto& g=*renderer;const unsigned a=menuAccent();
 const String ssid=prefs.getString("ssid","");
 const String last=prefs.getString("updstep","");
 char version[80];snprintf(version,sizeof version,"Installed: %s",FW_BUILD);
 g.beginFrame();g.rect(0,0,320,240,strata::bg);
 g.text(0,0,250,32,"SOFTWARE UPDATE",strata::white,1);
 g.textBg(260,0,60,32,"BACK",strata::contrast(a),0,a);
 g.rowText(8,38,304,28,version,strata::white,0);
 char wifiLabel[56];snprintf(wifiLabel,sizeof wifiLabel,"Wi-Fi setup: %s",ssid.length()?ssid.c_str():"not configured");
 g.textBg(8,70,304,40,wifiLabel,strata::contrast(a),0,a);
 g.rowText(8,112,304,26,last.length()?last.c_str():"No previous update recorded",strata::grey,0);
#if CROWPANEL_LVGL_OTA_READY
 g.text(8,138,304,32,"Bluetooth pauses during update",a,0);
 g.textBg(8,176,304,42,ssid.length()?"INSTALL UPDATE":"SET UP WI-FI FIRST",ssid.length()?strata::contrast(a):strata::grey,0,ssid.length()?a:kMenuButton);
#else
 g.text(8,138,304,32,"Experimental firmware: USB updates only",a,0);
 g.text(8,176,304,42,"OTA disabled until matching release is validated",strata::white,0);
#endif
 g.endFrame();
}
static uint32_t diagLast=0,diagPixels=0,diagUs=0,diagFlush=0;
static void drawDiagnostics(const View& v){
 const uint32_t now=millis();
 if(!menuDirty&&now-diagLast<1000)return;
 const uint32_t elapsed=now-diagLast;
 const uint32_t pixels=runtime.pixels-diagPixels,us=runtime.transferUs-diagUs,flushes=runtime.flushes-diagFlush;
 diagPixels=runtime.pixels;diagUs=runtime.transferUs;diagFlush=runtime.flushes;diagLast=now;menuDirty=false;
 auto& g=*renderer;const unsigned a=menuAccent();
 char rows[9][64]={};int used=5;
 snprintf(rows[0],64,"Detector: %s | BT: %s",v.connected?"connected":"offline",v.linkOn?"on":"off");
 snprintf(rows[1],64,"Internal heap: %lu / min %lu KB",(unsigned long)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)/1024),(unsigned long)(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)/1024));
 snprintf(rows[2],64,"Free PSRAM: %lu KB",(unsigned long)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)/1024));
 snprintf(rows[3],64,"Pixels: %lu | Flushes: %lu",(unsigned long)pixels,(unsigned long)flushes);
 snprintf(rows[4],64,"Transfer: %lu ms / %lu ms",(unsigned long)(us/1000),(unsigned long)elapsed);
 SpotState sp;spotSnapshot(sp);
 if(sp.lastMs&&millis()-sp.lastMs<75000){
  snprintf(rows[used++],64,"%s: %d hit%s | BLE %u/s Wi-Fi %u/s",spotIsPi(sp)?"Pi box":"Spotter",sp.n,sp.n==1?"":"s",(unsigned)sp.bleRate,(unsigned)sp.wifiRate);
  if(sp.ip[0])snprintf(rows[used++],64,"Pi page: http://%s",sp.ip);
  if(spotIsPi(sp)&&sp.down)snprintf(rows[used++],64,"Not working: %s",sp.downNames);
  if(sp.n>0&&used<9){const SpotHit& h=sp.hits[0];snprintf(rows[used++],64,"%s %d %s %s",spotCatName(h.cat),(int)h.rssi,h.rule,h.name);}
 }else snprintf(rows[used++],64,"Pi / Spotter: not connected");
 g.beginFrame();g.rect(0,0,320,240,strata::bg);
 g.text(0,0,250,32,"DIAGNOSTICS",strata::white,1);
 g.textBg(260,0,60,32,"BACK",strata::contrast(a),0,a);
 for(int i=0;i<used;i++)g.rowText(8,34+i*22,304,22,rows[i],strata::white,0);
 g.endFrame();
}
static void drawPhoneConfirm(){
 auto& g=*renderer;
 g.beginFrame();g.rect(0,0,320,240,strata::bg);
 g.text(0,0,320,40,"FORGET PAIRED PHONES?",strata::white,1);
 g.text(8,52,304,32,"All phone pairings will be removed.",strata::white,0);
 g.text(8,88,304,32,"Detector pairing stays saved.",strata::white,0);
 g.textBg(8,180,148,48,"CANCEL",strata::white,0,kMenuButton);
 g.textBg(164,180,148,48,"FORGET",strata::white,0,0xB3261E);
 g.endFrame();
}
#if !DEMO_MODE
static PickDet shownDet[4]={};
static int shownCount=0;
static uint32_t lastDetRefresh=0;
static void drawDetectors(){
 auto& g=*renderer;
 const unsigned a=menuAccent();
 PickDet found[7];int n;
 {Guard gd;n=gPickN;memcpy(found,gPick,sizeof gPick);}
 shownCount=0;
 for(int i=0;i<n&&i<7&&shownCount<4;i++)
  if(found[i].addr[0]&&millis()-found[i].seen<45000)shownDet[shownCount++]=found[i];
 g.beginFrame();g.rect(0,0,320,240,strata::bg);
 g.text(0,0,250,30,"SELECT DETECTOR",strata::white,1);
 g.textBg(260,0,60,30,"BACK",strata::contrast(a),0,a);
 const char* status=gPickState==1?"Connecting...":gPickState==2?"Connected":gPickState==3?"Pairing failed":shownCount?"Tap a detector":"Searching...";
 g.text(0,32,320,24,status,a,0);
 for(int i=0;i<shownCount;i++){
  const int y=58+i*33;
  g.rowText(8,y,155,30,shownDet[i].name,strata::white,0);
  g.text(165,y,150,30,shownDet[i].addr,a,0);
 }
 g.textBg(8,196,304,40,"RESCAN",strata::contrast(a),0,a);
 g.endFrame();
}
static void detectorTap(int x,int y){
 if(y<32&&x>=260){menuPage=5;menuDirty=true;return;}
 if(y>=196){gScanReq=true;menuDirty=true;return;}
 if(y<58||y>=190||gPickState==1)return;
 const int i=(y-58)/33;
 if(i>=shownCount)return;
 {Guard gd;
  strlcpy(gPickAddr,shownDet[i].addr,sizeof gPickAddr);
  strlcpy(gPickName,shownDet[i].name,sizeof gPickName);
  gPickType=shownDet[i].type?shownDet[i].type:1;
 }
 pickRequest();menuDirty=true;   // cancels a connect or link setup to another detector (ble_task.h)
}
#endif
static char edit[24]="";
static bool editError=false;
static const char keyboard[]="ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -/."; 
static void startEdit(int page){
 menuPage=page;editError=false;
 if(page==2)strlcpy(edit,gStrataModel,sizeof edit);
 else edit[0]=0;
 menuDirty=true;
}
static void drawEditor(){
 auto& g=*renderer;
 const unsigned a=menuAccent();
 g.beginFrame();g.rect(0,0,320,240,strata::bg);
 g.text(0,0,320,28,menuPage==2?"VEHICLE MODEL":"LOCAL TIME YYYYMMDDHHMM",strata::white,0);
 g.text(0,28,320,32,edit[0]?edit:"_",a,0);
 const char* keys=menuPage==2?keyboard:"0123456789";
 const int n=strlen(keys);
 for(int i=0;i<n;i++){
  char k[]={keys[i],0};
  g.textBg((i%10)*32+1,64+(i/10)*32,30,30,k,strata::white,0,kMenuButton);
 }
 g.text(0,194,320,14,editError?"INVALID DATE / TIME":"",0xFF3B30,0);
 g.textBg(0,210,105,30,"CANCEL",strata::white,0,kMenuButton);
 g.textBg(107,210,105,30,"DELETE",strata::white,0,kMenuButton);
 g.textBg(214,210,106,30,"SAVE",strata::contrast(a),0,a);
 g.endFrame();
}
static void editorTap(int x,int y){
 const size_t n=strlen(edit);
 if(y>=210){
  if(x<106){menuPage=menuPage==2?4:1;}
  else if(x<213){if(n)edit[n-1]=0;}
  else if(menuPage==2){strlcpy(gStrataModel,edit,sizeof gStrataModel);prefs.putString("stmodel",gStrataModel);menuPage=4;}
  else if(strata::setLocalClock(edit,gStrataZone)){
   rtcStatus=crowrtc::save(prefs,int64_t(time(nullptr)));
   menuPage=crowmenu::Clock;live.invalidate();
  }
  else {editError=true;menuDirty=true;return;}
 }else if(y>=64&&y<192){
  const char* keys=menuPage==2?keyboard:"0123456789";
  const int i=((y-64)/32)*10+x/32;
  if(i<(int)strlen(keys)&&n<(menuPage==2?sizeof edit-1:12)){edit[n]=keys[i];edit[n+1]=0;}
 }
 editError=false;menuDirty=true;
}
static constexpr int BRAND_PAGE_SIZE=10;
static constexpr int BRAND_PAGE_COUNT=(strata::MAKE_COUNT+BRAND_PAGE_SIZE-1)/BRAND_PAGE_SIZE;
static int brandPage=0;
static void drawBrandPicker(){
 auto& g=*renderer;
 const unsigned a=menuAccent();
 g.beginFrame();g.rect(0,0,320,240,strata::bg);
 g.text(8,0,244,32,"SELECT VEHICLE MAKE",strata::white,1);
 g.textBg(260,0,60,32,"BACK",strata::contrast(a),0,a);
 for(int slot=0;slot<BRAND_PAGE_SIZE;slot++){
  const int i=brandPage*BRAND_PAGE_SIZE+slot;
  if(i>=strata::MAKE_COUNT)break;
  const bool selected=i==gStrataBrand;
  g.textBg(4+(slot%2)*160,36+(slot/2)*33,152,30,
   strata::brands[i],selected?strata::contrast(a):strata::white,0,selected?a:kMenuButton);
 }
 char page[20];snprintf(page,sizeof page,"%d / %d",brandPage+1,BRAND_PAGE_COUNT);
 g.textBg(4,205,100,31,"PREVIOUS",brandPage>0?strata::white:strata::grey,0,kMenuButton);
 g.text(108,205,104,31,page,a,0);
 g.textBg(216,205,100,31,"NEXT",brandPage+1<BRAND_PAGE_COUNT?strata::white:strata::grey,0,kMenuButton);
 g.endFrame();
}
static void brandPickerTap(int x,int y){
 if(x<0||x>=320||y<0||y>=240)return;
 if(y<32&&x>=260){menuPage=4;menuDirty=true;return;}
 if(y>=205&&y<236){
  if(x>=4&&x<104&&brandPage>0){--brandPage;menuDirty=true;}
  else if(x>=216&&x<316&&brandPage+1<BRAND_PAGE_COUNT){++brandPage;menuDirty=true;}
  return;
 }
 if(y<36||y>=201)return;
 const int col=x/160,row=(y-36)/33;
 if(x%160<4||x%160>=156||(y-36)%33>=30)return;
 const int i=brandPage*BRAND_PAGE_SIZE+row*2+col;
 if(i>=strata::MAKE_COUNT)return;
 if(i!=gStrataBrand){gStrataBrand=i;prefs.putUChar("stbrand",gStrataBrand);}
 menuPage=4;menuDirty=true;live.invalidate();
}
static void drawAccentPicker(){
 auto& g=*renderer;
 const unsigned a=menuAccent();
 g.beginFrame();g.rect(0,0,320,240,strata::bg);
 g.text(8,0,116,32,"COLORS",strata::white,1);
 g.textBg(128,0,128,32,gStBandMatch?"Radar: Detector":"Radar: Accent",strata::white,0,kMenuButton);
 g.textBg(260,0,60,32,"BACK",strata::contrast(a),0,a);
 for(int i=0;i<strata::COLOR_COUNT;i++){
  const int x=4+(i%2)*160,y=36+(i/2)*40;
  const unsigned color=strata::palette[i];
  char label[32];snprintf(label,sizeof label,"%s%s",strata::colorNames[i],i==gStAccent?" *":"");
  g.textBg(x,y,152,36,label,strata::contrast(color),0,color);
 }
 g.endFrame();
}
static void accentPickerTap(int x,int y){
 if(x<0||x>=320||y<0||y>=240)return;
 if(y<32&&x>=260){menuPage=17;menuDirty=true;return;}
 if(y<32&&x>=128&&x<256){gStBandMatch=!gStBandMatch;prefs.putBool("stbandmatch",gStBandMatch);menuDirty=true;live.invalidate();return;}
 if(y<36||y>=236||x%160<4||x%160>=156||(y-36)%40>=36)return;
 const int i=((y-36)/40)*2+x/160;
 if(i>=strata::COLOR_COUNT)return;
 if(i!=gStAccent){gStAccent=i;prefs.putUChar("staccent",gStAccent);}
 menuPage=17;menuDirty=true;live.invalidate();
}
static void drawPanelPicker(){
 auto& g=*renderer;
 const unsigned a=menuAccent();
 g.beginFrame();g.rect(0,0,320,240,strata::bg);
 g.text(8,0,244,32,"SELECT INFO PANEL",strata::white,1);
 g.textBg(260,0,60,32,"BACK",strata::contrast(a),0,a);
 for(int i=0;i<strata::PANEL_COUNT;i++){
  const bool selected=i==gStrataPanel;
  g.textBg(4+(i%2)*160,36+(i/2)*48,152,44,
   strata::panels[i],selected?strata::contrast(a):strata::white,0,selected?a:kMenuButton);
 }
 g.endFrame();
}
static void panelPickerTap(int x,int y){
 if(x<0||x>=320||y<0||y>=240)return;
 if(y<32&&x>=260){menuPage=17;menuDirty=true;return;}
 if(y<36||y>=228||x%160<4||x%160>=156||(y-36)%48>=44)return;
 const int i=((y-36)/48)*2+x/160;
 if(i>=strata::PANEL_COUNT)return;
 if(i!=gStrataPanel){gStrataPanel=i;prefs.putUChar("stpanel",gStrataPanel);}
 menuPage=17;menuDirty=true;live.invalidate();
}
static constexpr int ZONE_PAGE_SIZE=10;
static constexpr int ZONE_PAGE_COUNT=(strata::ZONE_COUNT+ZONE_PAGE_SIZE-1)/ZONE_PAGE_SIZE;
static int zonePage=0;
static void drawZonePicker(){
 auto& g=*renderer;
 const unsigned a=menuAccent();
 g.beginFrame();g.rect(0,0,320,240,strata::bg);
 g.text(8,0,244,32,"SELECT TIME ZONE",strata::white,1);
 g.textBg(260,0,60,32,"BACK",strata::contrast(a),0,a);
 for(int slot=0;slot<ZONE_PAGE_SIZE;slot++){
  const int i=zonePage*ZONE_PAGE_SIZE+slot;
  if(i>=strata::ZONE_COUNT)break;
  const bool selected=i==gStrataZone;
  g.textBg(4+(slot%2)*160,36+(slot/2)*33,152,30,
   strata::zones[i].name,selected?strata::contrast(a):strata::white,0,selected?a:kMenuButton);
 }
 char page[20];snprintf(page,sizeof page,"%d / %d",zonePage+1,ZONE_PAGE_COUNT);
 g.textBg(4,205,100,31,"PREVIOUS",zonePage>0?strata::white:strata::grey,0,kMenuButton);
 g.text(108,205,104,31,page,a,0);
 g.textBg(216,205,100,31,"NEXT",zonePage+1<ZONE_PAGE_COUNT?strata::white:strata::grey,0,kMenuButton);
 g.endFrame();
}
static void zonePickerTap(int x,int y){
 if(x<0||x>=320||y<0||y>=240)return;
 if(y<32&&x>=260){menuPage=1;menuDirty=true;return;}
 if(y>=205&&y<236){
  if(x>=4&&x<104&&zonePage>0){--zonePage;menuDirty=true;}
  else if(x>=216&&x<316&&zonePage+1<ZONE_PAGE_COUNT){++zonePage;menuDirty=true;}
  return;
 }
 if(y<36||y>=201||x%160<4||x%160>=156||(y-36)%33>=30)return;
 const int i=zonePage*ZONE_PAGE_SIZE+((y-36)/33)*2+x/160;
 if(i>=strata::ZONE_COUNT)return;
 if(i!=gStrataZone){gStrataZone=i;prefs.putUChar("stzone",gStrataZone);}
 menuPage=1;menuDirty=true;live.invalidate();
}
static void drawStylePicker(){
 auto& g=*renderer;
 const bool brightness=menuPage==15;
 const int count=brightness?BR_N+1:strata::LOGO_STYLE_COUNT;   // the last brightness choice is Auto
 const int selected=brightness?(gBrightAuto?BR_N:gBright):gStrataLogo;
 const unsigned a=menuAccent();
 g.beginFrame();g.rect(0,0,320,240,strata::bg);
 g.text(8,0,244,32,brightness?"SELECT BRIGHTNESS":"SELECT LOGO STYLE",strata::white,1);
 g.textBg(260,0,60,32,"BACK",strata::contrast(a),0,a);
 const int rows=(count+1)/2;
 const int step=192/rows;
 for(int i=0;i<count;i++){
  char label[24];
  if(brightness&&i==BR_N)snprintf(label,sizeof label,"Auto");
  else if(brightness)snprintf(label,sizeof label,"%u%%",(unsigned)BR_PCT[i]);
  else snprintf(label,sizeof label,"%s",strata::logoStyles[i]);
  g.textBg(4+(i%2)*160,36+(i/2)*step,152,step-4,label,
   i==selected?strata::contrast(a):strata::white,0,i==selected?a:kMenuButton);
 }
 g.endFrame();
}
static void stylePickerTap(int x,int y){
 const bool brightness=menuPage==15;
 const int parent=brightness?crowmenu::Display:crowmenu::Vehicle;
 if(x<0||x>=320||y<0||y>=240)return;
 if(y<32&&x>=260){menuPage=parent;menuDirty=true;return;}
 const int count=brightness?BR_N+1:strata::LOGO_STYLE_COUNT;
 const int step=192/((count+1)/2);
 if(y<36||y>=36+step*((count+1)/2)||x%160<4||x%160>=156||(y-36)%step>=step-4)return;
 const int i=((y-36)/step)*2+x/160;
 if(i>=count)return;
 if(brightness){
  const bool isAuto=i==BR_N;
  if(isAuto!=gBrightAuto||(!isAuto&&i!=gBright)){
   gBrightAuto=isAuto;prefs.putBool("bauto",isAuto);
   if(!isAuto){gBright=i;prefs.putUChar("bright",gBright);}
   applyBrightness();
  }
 }else if(i!=gStrataLogo){gStrataLogo=i;prefs.putUChar("stlogo",gStrataLogo);}
 menuPage=parent;menuDirty=true;live.invalidate();
}
static void drawMenu(){
#if !DEMO_MODE
 if(menuPage==6){
  if(menuDirty||millis()-lastDetRefresh>=1000){
   lastDetRefresh=millis();menuDirty=false;drawDetectors();
  }
  return;
 }
#endif
 if(!menuDirty)return;
 menuDirty=false;
 #if CROWPANEL_NATIVE_RADAR
 if(menuPage==CLASSIC_INFO||menuPage==CLASSIC_COLORS){drawClassicPicker();return;}
#endif
 if(menuPage==WIFI_SETUP){drawWifiSetup();return;}
 if(menuPage==WIFI_SCAN){drawWifiScan();return;}
 if(menuPage==WIFI_EDITOR){drawWifiEditor();return;}
 if(menuPage==15||menuPage==16){drawStylePicker();return;}
 if(menuPage==14){drawZonePicker();return;}
 if(menuPage==13){drawPanelPicker();return;}
 if(menuPage==12){drawAccentPicker();return;}
 if(menuPage==11){drawBrandPicker();return;}
 if(menuPage==10){drawUpdateInfo();return;}
 if(menuPage==7){drawPhoneConfirm();return;}
 if(menuPage==2||menuPage==3){drawEditor();return;}
 auto& g=*renderer;
 const unsigned accent=menuAccent();
 g.beginFrame();
 g.rect(0,0,320,240,strata::bg);
 g.text(8,0,240,32,crowmenu::title(menuPage),strata::white,1);
 g.textBg(260,0,60,32,menuPage==crowmenu::Root?"CLOSE":"BACK",strata::contrast(accent),0,accent);
 const auto rows=crowmenu::rows(menuPage,menuPiConnected,DEMO_MODE,!IS_STRATA,IS_UNIDEN,IS_HORIZON,LOOK_NO_INFO,CROWPANEL_ALL);
 char brightness[16];
 if(gBrightAuto)snprintf(brightness,sizeof brightness,"Auto %d%%",gAutoPct);
 else snprintf(brightness,sizeof brightness,"%u%%",(unsigned)BR_PCT[gBright]);
 char bonds[24];snprintf(bonds,sizeof bonds,"%d paired",(int)gPhoneBonds);
 const bool wifiConfigured=menuPage==crowmenu::Connections&&prefs.getString("ssid","").length()>0;
 using I=crowmenu::Item;
 for(int i=0;i<rows.count;i++){
  const auto item=rows.items[i];
  const char* value=">";
  switch(item){
   case I::Brightness:value=brightness;break;
#if HAS_UNIDEN
   case I::ScanBar:value=unidenScanBar?"ON":"OFF";break;
#endif
#if HAS_HORIZON
   case I::HorizonScene:value=crowhorizon::sceneNames[horizonScene];break;
   case I::PiStatus:value=piView().down?"Needs attention":"Connected";break;
#endif
   case I::Layout:value=LY_NAME[gLayout>=0&&gLayout<LY_N?gLayout:LY_NORMAL];break;
   case I::LayoutNormal:case I::LayoutFlip:case I::LayoutHud:case I::LayoutHudFlip:
    value=(int)item-(int)I::LayoutNormal==gLayout?"Selected":"";break;
   case I::InfoPanel:
#if CROWPANEL_NATIVE_RADAR
 value=IS_STRATA?strata::panels[gStrataPanel]:classicInfoName();
#else
 value=strata::panels[gStrataPanel];
#endif
 break;
   case I::Accent:
#if CROWPANEL_OWNLOOK
 value=IS_STRATA?strata::colorNames[gStAccent]:!LOOK_IS_CLASSIC?classicLive.summary():classicOwnColors?"Display only":"Match detector";
#elif CROWPANEL_NATIVE_RADAR
 value=classicOwnColors?"Display only":"Match detector";
#else
 value=strata::colorNames[gStAccent];
#endif
 break;
#if CROWPANEL_ALL
   case I::Theme:value=crowswitch::lookNames[classicLive.look()];break;
   case I::LookStrata:case I::LookUniden:case I::LookClassic:case I::LookHorizon:
   case I::LookRedline:case I::LookScope:case I::LookValentine:case I::LookNexus:case I::LookBane:
    value=(int)item-(int)I::LookStrata==classicLive.look()?"Selected":"";break;
#endif
   case I::PiIndicator:value=strata::piModes[gStPiMode];break;
   case I::VehicleMake:value=strata::brands[gStrataBrand];break;
   case I::VehicleModel:value=gStrataModel[0]?gStrataModel:"Set model";break;
   case I::LogoStyle:value=strata::logoStyles[gStrataLogo];break;
   case I::ClockFormat:value=gStrata12h?"12 hour":"24 hour";break;
   case I::TimeZone:value=strata::zones[gStrataZone].name;break;
    case I::RtcStatus:value=crowrtc::label(rtcStatus);break;
   case I::RadarLink:value=gLinkEnabled?"ON":"OFF";break;
   case I::PairPhone:value="Open 2 min";break;
   case I::PairedPhones:value=gPhoneBonds>=0?bonds:">";break;
   case I::WifiSetup:value=wifiConfigured?"Configured":"Set up";break;
   case I::AlertButtons:value=gAlertBtns?"ON":"OFF";break;
   default:break;
  }
  const int y=crowmenu::rowY(i);
  const unsigned panel=kMenuTile;
  g.rect(crowmenu::rowLeft,y,crowmenu::rowWidth,crowmenu::rowHeight,panel);
  g.textBg(16,y,148,crowmenu::rowHeight,IS_NATIVE&&item==I::InfoPanel?"Information box":IS_NATIVE&&item==I::Accent?"Colors":crowmenu::label(item),strata::white,0,panel,true);
  g.textBg(166,y,138,crowmenu::rowHeight,value,accent,0,panel);
#if CROWPANEL_ALL
  // Bane: rows with two cut corners and a thin edge line.
  if(classicLive.look()==crowswitch::Bane){
   const int l=crowmenu::rowLeft,r=l+crowmenu::rowWidth,h=crowmenu::rowHeight;
   g.rect(l,y,crowmenu::rowWidth,1,classicLive.bane.part(1));
   g.triangle(l,y,l+8,y,l,y+8,strata::bg);
   g.triangle(r,y+h,r-8,y+h,r,y+h-8,strata::bg);
  }
#endif
 }
 g.endFrame();
}
#if CROWPANEL_ALL
static void pickLook(int n){
 classicLive.pick(prefs,n);
 gAlertBtns=crowswitch::alertButtonsOn(classicLive.look(),prefs.getBool("btns",true));
 lookColors();loadColors();classicColorsPage=0;classicPickerPage=0;
 requestRebuild();
}
#endif
static void menuTap(int x,int y){
#if CROWPANEL_NATIVE_RADAR
 if(menuPage==CLASSIC_INFO||menuPage==CLASSIC_COLORS){classicPickerTap(x,y);return;}
#endif
 if(menuPage==WIFI_SETUP){wifiSetupTap(x,y);return;}
 if(menuPage==WIFI_SCAN){wifiScanTap(x,y);return;}
 if(menuPage==WIFI_EDITOR){wifiEditorTap(x,y);return;}
 if(menuPage==15||menuPage==16){stylePickerTap(x,y);return;}
 if(menuPage==14){zonePickerTap(x,y);return;}
 if(menuPage==13){panelPickerTap(x,y);return;}
 if(menuPage==12){accentPickerTap(x,y);return;}
 if(menuPage==11){brandPickerTap(x,y);return;}
 if(menuPage==10){
  if(y<32&&x>=260){menuPage=9;menuDirty=true;}
  else if(y>=70&&y<110&&x>=8&&x<312)openWifiSetup(10);
#if CROWPANEL_LVGL_OTA_READY
  else if(y>=176&&y<218&&x>=8&&x<312){
   if(prefs.getString("ssid","").length())startUpdate();else openWifiSetup(10);
  }
#endif
  return;
 }
 if(menuPage==8){if(y<32&&x>=260){menuPage=9;menuDirty=true;}return;}
 if(menuPage==7){
  if(y>=180&&y<228){
   if(x>=164&&x<312){
    gForgetReq=true;
#if DEMO_MODE
    gForgetReq=false;gPhoneBonds=0;
#endif
    menuPage=crowmenu::Connections;menuDirty=true;
   }else if(x>=8&&x<156){menuPage=crowmenu::Connections;menuDirty=true;}
  }
  return;
 }
#if !DEMO_MODE
 if(menuPage==6){detectorTap(x,y);return;}
#endif
 if(menuPage==2||menuPage==3){editorTap(x,y);return;}
 if(y<32&&x>=260){
  if(menuPage==crowmenu::Root){menuOpen=false;live.invalidate();return;}
  menuPage=CROWPANEL_ALL&&menuPage==crowmenu::Vehicle?crowmenu::System:crowmenu::parent(menuPage);menuDirty=true;return;
 }
 using I=crowmenu::Item;
 const auto item=crowmenu::rows(menuPage,menuPiConnected,DEMO_MODE,!IS_STRATA,IS_UNIDEN,IS_HORIZON,LOOK_NO_INFO,CROWPANEL_ALL).hit(x,y);
 switch(item){
  case I::OpenDisplay:menuPage=crowmenu::Display;break;
  case I::OpenClock:menuPage=crowmenu::Clock;break;
  case I::OpenConnections:menuPage=crowmenu::Connections;break;
  case I::OpenSystem:menuPage=crowmenu::System;break;
  case I::OpenVehicle:menuPage=crowmenu::Vehicle;break;
  case I::AlertButtons:gAlertBtns=!gAlertBtns;prefs.putBool("btns",gAlertBtns);live.invalidate();break;
  case I::Brightness:menuPage=15;break;
  case I::ScanBar:
#if HAS_UNIDEN
   unidenScanBar=!unidenScanBar;prefs.putBool("uscan",unidenScanBar);requestRebuild();
#endif
   break;
  case I::HorizonScene:
#if HAS_HORIZON
   horizonScene=(horizonScene+1)&3;prefs.putUChar("hzscene",horizonScene);horizonLive.invalidate();
#endif
   break;
  case I::PiStatus:return;
  case I::Layout:menuPage=crowmenu::Layouts;break;
  case I::LayoutNormal:case I::LayoutFlip:case I::LayoutHud:case I::LayoutHudFlip:
   gLayout=(int)item-(int)I::LayoutNormal;prefs.putUChar("layout",(uint8_t)gLayout);menuPage=crowmenu::Display;requestRebuild();break;
  case I::InfoPanel:
#if CROWPANEL_NATIVE_RADAR
 if(!IS_STRATA){classicPickerPage=0;menuPage=CLASSIC_INFO;break;}
#endif
 menuPage=13;
 break;
  case I::Accent:
#if CROWPANEL_NATIVE_RADAR
 if(!IS_STRATA){classicColorsPage=0;menuPage=CLASSIC_COLORS;break;}
#endif
 menuPage=12;
 break;
#if CROWPANEL_ALL
  case I::Theme:menuPage=crowmenu::Themes;break;
  case I::MoreThemes:menuPage=crowmenu::Themes2;break;
  case I::LookStrata:case I::LookUniden:case I::LookClassic:case I::LookHorizon:
  case I::LookRedline:case I::LookScope:case I::LookValentine:case I::LookNexus:case I::LookBane:
   pickLook((int)item-(int)I::LookStrata);menuPage=crowmenu::Display;break;
#endif
  case I::PiIndicator:gStPiMode=(gStPiMode+1)%3;prefs.putUChar("stpimode",gStPiMode);live.invalidate();break;
  case I::VehicleMake:brandPage=gStrataBrand/BRAND_PAGE_SIZE;menuPage=11;break;
  case I::VehicleModel:startEdit(2);break;
  case I::LogoStyle:menuPage=16;break;
  case I::ClockFormat:gStrata12h=!gStrata12h;prefs.putUChar("st12h",gStrata12h);live.invalidate();break;
  case I::TimeZone:zonePage=gStrataZone/ZONE_PAGE_SIZE;menuPage=14;break;
  case I::SetClock:startEdit(3);break;
  case I::RadarLink:setLinkEnabled(!gLinkEnabled);break;
  case I::SelectDetector:
#if !DEMO_MODE
   menuPage=6;gScanReq=true;
#endif
   break;
  case I::PairPhone:pairingOpen(PAIR_MENU_MS,"menu");menuOpen=false;live.invalidate();break;
  case I::PairedPhones:menuPage=7;break;
  case I::WifiSetup:openWifiSetup(crowmenu::Connections);break;
  case I::SoftwareUpdate:menuPage=10;break;
  case I::Diagnostics:
   menuPage=8;diagLast=millis();diagPixels=runtime.pixels;
   diagUs=runtime.transferUs;diagFlush=runtime.flushes;break;
  case I::RtcStatus:case I::None:return;
 }
 menuDirty=true;
}
static int mutePending=-1;
static uint32_t mutePendingMs=0;
#if CROWPANEL_NATIVE_RADAR
static uint32_t classicDisarmMs=0;
#if HAS_UNIDEN
static crowuniden::LockMemory unidenLocks;
static crowuniden::StableSlots unidenSlots;
static esc::SpeedSeen unidenSpeedSeen;
#endif
static uint32_t unidenToastMs=0;
static char unidenToast[56]="";
static void unidenNote(const char* note){snprintf(unidenToast,sizeof unidenToast,"%s",note);unidenToastMs=millis()|1;}
static void unidenSensitivity(const View& v,const LiveSnapshot& s){
 if(!v.connected||v.mode!=M_IDLE){unidenNote("Detector not ready");return;}
 if(gV1Active){
  const int next=gV1Mode==1?2:gV1Mode==2?3:1;
  gV1ModeReq=next;unidenNote(v1::modeName(next));return;
 }
 if(gEscActive){
  int next=-1;
  if(gEscCobra)next=esc::cobraSensNext(gEscSens);
  else if(gEscLogin&&gEscSens>=0&&gEscSensN){
   const int n=gEscSensN;
   int i=0;while(i<n&&gEscSensList[i]!=gEscSens)i++;
   next=gEscSensList[(i+1)%n];
  }
  if(next<0){unidenNote("Sensitivity not ready");return;}
  gEscSensReq=next;const char* name=esc::sensNameFor(next,gEscCobra);unidenNote(name?name:"Sensitivity requested");return;
 }
 if(ds1Now()){unidenNote("Sensitivity set on detector");return;}
 if(!s.det.valid){unidenNote("Sensitivity not read yet");return;}
 const int next=(s.det.cityMode+1)&3;
 queueDetectorSetting(r8::S_CITY_MODE,next);unidenNote(r8::CITY_NAMES[next]);
}
static bool classicDisarmPending(){return classicDisarmMs&&millis()-classicDisarmMs<3000;}
#endif
static void alertTap(const View& v,int x,int y){
 if(!gAlertBtns||v.mode!=M_ALERT)return;
 const auto s=snap();
 if(s.alerts.alerts.size()!=1)return;
 const auto& a=s.alerts.alerts[0];
 const bool laser=r8::bandGroup(a.band)==r8::BG_LASER;
 bool jam=false;
#if CROWPANEL_NATIVE_RADAR
 if(IS_NATIVE){
 jam=laser&&a.hasRcv;
 if(laser){
  if(x>=160||y<32)return;
  if(crowclassic::activeJamming(jam,a.alertId,classicDisarmPending())){
   queueDetectorCommand("BTreqMUTE:4");classicDisarmMs=millis();return;
  }
 }
 }else if(laser)return;
#else
 if(laser)return;
#endif
 const bool locked=a.muteVal==3||a.muteVal==4||escAlertLocked(a);
 if(y>=203&&x>=160&&gEscActive){
  if(!laser&&escLockButton(a)){char cmd[32];snprintf(cmd,sizeof cmd,"ESCreqLOCK:%d",locked?0:1);queueDetectorCommand(cmd);}
  return;
 }
 const std::string code=(!laser&&!gV1Active&&!gEscActive&&(locked||r8::canLockOut(s.det,a.band)))?r8::lockoutCode(a.band,a.freqStr):std::string();
 if(y>=203&&x>=160&&!code.empty()){
  char cmd[80];snprintf(cmd,sizeof cmd,"BTreqMMEM:%d,%s",locked?0:1,code.c_str());
  queueDetectorCommand(cmd);
#if HAS_UNIDEN
  if(IS_UNIDEN&&locked&&a.hasFreq)unidenLocks.forget(r8::bandGroup(a.band),(int)lroundf(a.freqGhz*1000000));
#endif
  return;
 }
 if(y<32||(IS_UNIDEN&&x>=160))return;
 bool muted=muteObserve(a,jam);
 if(mutePending>=0&&millis()-mutePendingMs<8000)muted=mutePending==1;
 if(IS_UNIDEN&&gEscActive&&!gEscToggle&&muted)return;
 queueDetectorCommand(muted?"BTreqMUTE:0":"BTreqMUTE:1");
 mutePending=muted?0:1;mutePendingMs=millis();muteUser(!muted);
}
// Match CYD Strata's detector band labels in both alert layouts.
static std::string alertBandLabel(const r8::Alert& a){
 if(r8::bandGroup(a.band)==r8::BG_GATSO)return "GATSO "+a.band;
 return r8::prettyBand(a.band);
}
#if HAS_HORIZON
#include "horizon_data.h"
#endif
#if CROWPANEL_NATIVE_RADAR
static crowclassic::Data makeClassicData(const View& v,const LiveSnapshot& s,const PiView& pv,int primary,bool multi){
 using namespace crowclassic;
 Data d;d.accent=classicAccent(s.det);d.bandColor=d.accent;
 const bool fresh=v.connected&&v.mode!=M_NODATA&&v.mode!=M_SEARCH;
 const auto& t=s.tel;const bool kmh=s.det.kmh;
 int left=classicInfoMatch?(IS_UNIDEN&&gV1Active?r8::LD_VOLTAGE:s.det.leftDisplay):gInfo==IB_VOLT?r8::LD_VOLTAGE:gInfo==IB_COMPASS?r8::LD_COMPASS:r8::LD_SPEED;
#if HAS_UNIDEN
 if(IS_UNIDEN&&!classicInfoMatch&&!classicClockPanel){
  if(unidenInfoExtra==1)left=r8::LD_SPEED_COMPASS;
  else if(unidenInfoExtra==2)left=r8::LD_ALTITUDE;
 }
#endif
 if(classicClockPanel){
  strata::Data clock;strata::clockText(clock,time(nullptr),gStrataZone,gStrata12h);
  snprintf(d.info,sizeof d.info,"%s",clock.clock);snprintf(d.infoTop,sizeof d.infoTop,"CLOCK");
 }else if(!classicInfoMatch&&gInfo>=IB_LOGO1
#if HAS_UNIDEN
   &&!(IS_UNIDEN&&unidenInfoExtra)
#endif
 ){
  snprintf(d.info,sizeof d.info,"%s",classicInfoName());
  d.logoMake=0;d.logoStyle=strata::TEXT_ONLY;
  if(gInfo==IB_LOGO1||gInfo==IB_LOGO2){d.logoMake=8;d.logoStyle=gInfo==IB_LOGO1?strata::CUSTOM_1:strata::CUSTOM_2;}
  else if(gInfo>=IB_N&&gInfo<IB_N+NBRANDS){d.logoMake=gInfo-IB_N;d.logoStyle=strata::LOGO_STYLE_COUNT;}
 }else if(left==r8::LD_VOLTAGE){
  if(fresh&&t.hasVoltage)snprintf(d.info,sizeof d.info,"%.1f",t.voltage);
  snprintf(d.unit,sizeof d.unit,"VOLTS");
 }else if(left==r8::LD_COMPASS){
  d.compass=true;
  if(fresh&&t.hasHeading){snprintf(d.info,sizeof d.info,"%s",t.heading.c_str());d.heading=headingIndex(t.heading.c_str());}
  snprintf(d.unit,sizeof d.unit,"HEADING");
 }else if(left==r8::LD_ALTITUDE){
  if(fresh&&t.hasAltitude)snprintf(d.info,sizeof d.info,"%d",kmh?(int)lroundf(t.altitude*0.3048f):t.altitude);
  snprintf(d.unit,sizeof d.unit,"%s",kmh?"M":"FT");
 }else{
  if(fresh&&r8::speedAvailable(t.hasSpeed, s.det))snprintf(d.info,sizeof d.info,"%d",r8::displaySpeed(t.speed, s.det));
  snprintf(d.unit,sizeof d.unit,"%s",kmh?"KM/H":"MPH");
  if(left==r8::LD_SPEED_COMPASS&&fresh&&t.hasHeading)snprintf(d.infoTop,sizeof d.infoTop,"%s",t.heading.c_str());
 }
 snprintf(d.status,sizeof d.status,"%s",!v.linkOn?"RADAR LINK OFF":!v.connected?"SEARCHING":!fresh?"NO DATA":gModelTxt[0]?gModelTxt:"RADAR LINKED");
 char pi[18]="",phone[24]="",extra[24]="";
 piMarkText(pv,pi,sizeof pi);
 if(pairingActive()){const int sec=pairingSecsLeft();snprintf(phone,sizeof phone,"PAIR %d:%02d",sec/60,sec%60);}
 else if(gPhone>0||::gShot)snprintf(phone,sizeof phone,"+PHONE");
 if(v.extraAlerts>0)snprintf(extra,sizeof extra,"+%d alerts",v.extraAlerts);
 else if(v.hasVolt)snprintf(extra,sizeof extra,"%.1f V",v.volt);
 snprintf(d.detail,sizeof d.detail,"%s %s %s",extra,phone,pi);
 if(v.mode==M_ALERT){
  d.mode=crowclassic::Mode::Detector;
  if(primary<0){snprintf(d.band,sizeof d.band,"ALERT");return d;}
  const auto& a=s.alerts.alerts[primary];const auto bg=r8::bandGroup(a.band);
  const bool laser=bg==r8::BG_LASER;
  const bool jam=laser&&a.hasRcv;
  d.jamming=activeJamming(jam,a.alertId,classicDisarmPending());
  d.locked=a.muteVal==3||a.muteVal==4||escAlertLocked(a);d.muted=a.muteVal>=2&&a.muteVal<=6;
  d.bandColor=d.locked?grey:d.muted?dim(classicBand(s.det,bg,a.dir,a.strength),55):classicBand(s.det,bg,a.dir,a.strength);
  d.arrowColor=d.locked?grey:d.muted?dim(classicArrow(s.det,bg,a.dir),45):classicArrow(s.det,bg,a.dir);
  d.frequencyColor=d.locked?grey:d.muted?dim(amber,55):amber;
  d.direction=a.dir;d.strength=a.strength;d.meter=!laser;
  snprintf(d.band,sizeof d.band,"%s",r8::alertLabel(a).c_str());
  if(a.hasFreq){snprintf(d.frequency,sizeof d.frequency,"%.3f",a.freqGhz);snprintf(d.units,sizeof d.units,"GHz");}
  if(laser&&s.det.laserGunId){
   const char* name=laserName(a.laserId);
   if(name){snprintf(d.frequency,sizeof d.frequency,"%s",name);d.units[0]=0;}
  }
  if(laser&&!d.frequency[0])snprintf(d.frequency,sizeof d.frequency,"%s",r8::laserRateText(a).c_str());
  if(jam)laserState(d.state,sizeof d.state,true,d.jamming,a.rcv,d.muted);
  else if(d.locked)snprintf(d.state,sizeof d.state,"LOCKED OUT");
  else if(laser)laserState(d.state,sizeof d.state,false,false,0,d.muted);
  else if(d.muted)snprintf(d.state,sizeof d.state,"MUTED");
  else if(multi)snprintf(d.state,sizeof d.state,"%u RADAR%s",(unsigned)s.alerts.alerts.size(),pv.link==1&&pv.on?" + PI":"");
  if(multi){
   // Secondary alerts are read-only; keep the primary prominent and
   // preserve the established CrowPanel rule against ambiguous commands.
   d.detail[0]=0;
   int shown=0,remaining=0;
   for(size_t i=0;i<s.alerts.alerts.size();i++){
    if((int)i==primary)continue;
    if(shown>=2){remaining++;continue;}
    const auto& other=s.alerts.alerts[i];
    char item[28];
    if(other.hasFreq)snprintf(item,sizeof item,"%s %.3f",r8::alertLabel(other,true).c_str(),other.freqGhz);
    else snprintf(item,sizeof item,"%s",r8::alertLabel(other,true).c_str());
    const size_t used=strlen(d.detail);
    snprintf(d.detail+used,sizeof d.detail-used,"%s%s",shown?"  |  ":"",item);
    shown++;
   }
   if(remaining){const size_t used=strlen(d.detail);snprintf(d.detail+used,sizeof d.detail-used," +%d",remaining);}
   if(pv.link==1&&pv.on){const size_t used=strlen(d.detail);snprintf(d.detail+used,sizeof d.detail-used,"%s+PI",used?"  ":"");}
  }
  if(gAlertBtns&&!multi){
   bool muted=muteObserve(a,jam);
   if(mutePending>=0){if((mutePending==1)==muted||millis()-mutePendingMs>8000)mutePending=-1;else muted=mutePending==1;}
   d.actions=true;snprintf(d.mute,sizeof d.mute,"%s",d.jamming?"DISARM":muted?"UNMUTE":"MUTE");
   if(!laser&&(escLockButton(a)||(!gV1Active&&!gEscActive&&(d.locked||r8::canLockOut(s.det,a.band))&&!r8::lockoutCode(a.band,a.freqStr).empty())))snprintf(d.lock,sizeof d.lock,"%s",d.locked?"UNLOCK":"LOCK OUT");
  }
 }else if(v.mode==M_CAM){
  d.mode=crowclassic::Mode::Camera;d.bandColor=classicArrow(s.det,r8::BG_GATSO,'F');
  snprintf(d.band,sizeof d.band,"%s",r8::camLabel(v.camKind).c_str());
  if(v.camDist>=0){snprintf(d.frequency,sizeof d.frequency,"%d",v.camDist);snprintf(d.units,sizeof d.units,"FT");}
  if(v.camLimit>0)snprintf(d.state,sizeof d.state,"LIMIT %d",v.camLimit);
  if(gAlertBtns){d.actions=true;snprintf(d.mute,sizeof d.mute,"MUTE");}
 }else if(pv.link==1&&pv.on){
  d.mode=crowclassic::Mode::Pi;d.bandColor=pv.kind=='C'?0xA855F7:0x448AFF;d.strength=pv.str;d.meter=true;
  snprintf(d.band,sizeof d.band,"%s",piKindWord(pv.kind));
  snprintf(d.state,sizeof d.state,"%s%s",pv.tag,pv.appr?" - APPROACHING":"");
  d.actions=true;snprintf(d.mute,sizeof d.mute,"%s",piPoliceLabel());snprintf(d.lock,sizeof d.lock,"NOT POLICE");   // as Strata: always offered
 }else{
  d.mode=crowclassic::Mode::Idle;
  snprintf(d.band,sizeof d.band,"%s",!v.linkOn?"LINK OFF":!v.connected?"SEARCHING":!fresh?"NO DATA":"CLEAR");
  if(fresh&&classicOwnColors){if(lookArrows()[AB_CLEAR]>=AC_N)d.band[0]=0;else d.bandColor=r8::ARROW_PALETTE[lookArrows()[AB_CLEAR]];}
  d.scanning=fresh&&v.linkOn;
#if HAS_UNIDEN
  if(IS_UNIDEN){
  d.scanning=d.scanning&&unidenScanBar;
  d.bandColor=d.accent;
  if(fresh){
   const char* sens=gEscActive?esc::sensNameFor(gEscSens,gEscCobra):gV1Active||ds1Now()?"LINKED":r8::CITY_NAMES[s.det.cityMode&3];
   snprintf(d.band,sizeof d.band,"%s",sens?sens:"LINKED");
   d.state[0]=0;
  }
  }else
#endif
  if(d.scanning)snprintf(d.state,sizeof d.state,"%s",s.det.displayMode==r8::DM_MODE?r8::CITY_NAMES[s.det.cityMode&3]:"SCANNING");
  if(unidenToastMs&&millis()-unidenToastMs<2500)snprintf(d.state,sizeof d.state,"%s",unidenToast);
 }
 return d;
}
#endif

#if !CROWPANEL_UNIDEN
template<class L> static void lookButton(L& l,bool pi,const char* label){
 l.piAvailable=pi;snprintf(l.piLabel,sizeof l.piLabel,"%s",label);
}
// Shows or hides a look's Pi button and says what it reads.
template<class L> static void piFeed(L& l,const PiView& pv){
 char status[12]="";unsigned color=0;piManualStatus(status,sizeof status,color);
 for(char* q=status;*q;q++)*q=toupper(*q);
 lookButton(l,pv.link==1&&!pv.down,status[0]?status:"PI LOG");
}
#endif
#if CROWPANEL_OWNLOOK
// What an own look needs beyond the Classic data: the Pi button, and the look's extras.
static void lookFeed(const View& v,const LiveSnapshot& s,const PiView& pv,int primary,const crowclassic::Data& d){
 const bool pi=pv.link==1&&!pv.down;
 char status[12]="";unsigned color=0;piManualStatus(status,sizeof status,color);
 for(char* q=status;*q;q++)*q=toupper(*q);
 const char* label=status[0]?status:"PI LOG";
#if CROWPANEL_ALL
 piFeed(classicLive.classic,pv);
 lookButton(classicLive.redline,pi,label);lookButton(classicLive.scope,pi,label);
 lookButton(classicLive.valentine,pi,label);lookButton(classicLive.nexus,pi,label);lookButton(classicLive.bane,pi,label);
#else
 lookButton(classicLive,pi,label);
#endif
#if CROWPANEL_REDLINE || CROWPANEL_ALL
 {
#if CROWPANEL_ALL
 auto& red=classicLive.redline;
#else
 auto& red=classicLive;
#endif
 // No arrows for a detector that has none (R4 / R4W, most Escort and Cobra models).
 red.showArrows=!(gModelTxt[0]=='R'&&gModelTxt[1]=='4')&&!(gEscActive&&esc::arrowsForModel(gModelTxt)==esc::HAS_ARROWS_NO);
 }
#endif
#if CROWPANEL_VALENTINE || CROWPANEL_ALL
 {
#if CROWPANEL_ALL
 auto& vo=classicLive.valentine;
#else
 auto& vo=classicLive;
#endif
 // Every reported alert lights its band; the count is what the detector shows.
 vo.alerts=0;vo.bands=0;
 if(v.mode==M_ALERT)for(const auto& a:s.alerts.alerts){
  vo.alerts++;
  vo.bands|=crowvalentine::bandBit(a.band.c_str());
 }
 vo.connected=v.connected;vo.phone=gPhone>0||::gShot;vo.piLink=pv.link;
 }
#endif
#if CROWPANEL_NEXUS || CROWPANEL_ALL
 {
#if CROWPANEL_ALL
 auto& nx=classicLive.nexus;
#else
 auto& nx=classicLive;
#endif
 nx.connected=v.connected;nx.linkOn=v.linkOn;
 nx.fresh=v.connected&&v.mode!=M_NODATA&&v.mode!=M_SEARCH;
 const auto& t=s.tel;
 snprintf(nx.volts,sizeof nx.volts,"--");
 if(nx.fresh&&t.hasVoltage)snprintf(nx.volts,sizeof nx.volts,"%.1f",t.voltage);
 snprintf(nx.heading,sizeof nx.heading,"%s",nx.fresh&&t.hasHeading?t.heading.c_str():"");
 char mark[12]="";piMarkText(pv,mark,sizeof mark);
 const bool pairing=pairingActive()&&!::gShot;
 snprintf(nx.phone,sizeof nx.phone,"%s",!pairing&&mark[0]?mark:nexus::phone(pairing,gPhone>0||::gShot));
 }
#endif
#if CROWPANEL_ALL
 {
 auto& bn=classicLive.bane;
 bn.connected=v.connected;bn.linkOn=v.linkOn;
 bn.fresh=v.connected&&v.mode!=M_NODATA&&v.mode!=M_SEARCH;
 bn.pairing=pairingActive()&&!::gShot;
 bn.phone=gPhone>0||::gShot;
 const auto& t=s.tel;
 bn.gps=bn.fresh&&(t.hasSpeed||t.hasHeading);
 bn.wifi=WiFi.status()==WL_CONNECTED;
 snprintf(bn.volts,sizeof bn.volts,"--");
 if(bn.fresh&&t.hasVoltage)snprintf(bn.volts,sizeof bn.volts,"%.1f",t.voltage);
 snprintf(bn.heading,sizeof bn.heading,"%s",bn.fresh&&t.hasHeading?t.heading.c_str():"");
 strata::Data now;strata::clockText(now,time(nullptr),gStrataZone,gStrata12h);
 snprintf(bn.clock,sizeof bn.clock,"%s",now.clock);
 // Up to two other alerts, listed under the main one.
 bn.others=0;
 if(v.mode==M_ALERT)for(size_t i=0;i<s.alerts.alerts.size()&&bn.others<crowbane::OTHERS;i++){
  if((int)i==primary)continue;
  const auto& a=s.alerts.alerts[i];
  auto& o=bn.other[bn.others++];
  snprintf(o.band,sizeof o.band,"%s",a.band.c_str());
  snprintf(o.freq,sizeof o.freq,"%s",a.freqStr.c_str());
 }
 }
#endif
#if CROWPANEL_SCOPE || CROWPANEL_ALL
 {
#if CROWPANEL_ALL
 auto& sc=classicLive.scope;
#else
 auto& sc=classicLive;
#endif
 const bool fresh=v.connected&&v.mode!=M_NODATA&&v.mode!=M_SEARCH;
 const auto& t=s.tel;
 snprintf(sc.speed,sizeof sc.speed,"--");
 if(fresh&&r8::speedAvailable(t.hasSpeed,s.det))snprintf(sc.speed,sizeof sc.speed,"%d",r8::displaySpeed(t.speed,s.det));
 snprintf(sc.unit,sizeof sc.unit,"%s",s.det.kmh?"KM/H":"MPH");
 snprintf(sc.heading,sizeof sc.heading,"%s",fresh&&t.hasHeading?t.heading.c_str():"--");
 char mark[12]="";piMarkText(pv,mark,sizeof mark,v.mode==M_ALERT||v.mode==M_CAM);
 snprintf(sc.phone,sizeof sc.phone,"%s %s",gPhone>0||::gShot?"PH":"",mark);
 // Other alerts as small blips; the main one is drawn from the Classic data.
 sc.others=0;
 if(v.mode==M_ALERT)for(size_t i=0;i<s.alerts.alerts.size()&&sc.others<6;i++){
  if((int)i==primary)continue;
  const auto& a=s.alerts.alerts[i];
  sc.other[sc.others++]={a.dir,a.strength,r8::bandGroup(a.band)==r8::BG_KA||r8::bandGroup(a.band)==r8::BG_LASER};
 }
 sc.cameraStrength=v.camDist<0?4:v.camDist<=250?8:8-v.camDist/250;
 }
#endif
}
#endif

#if HAS_UNIDEN
static crowuniden::Data makeUnidenData(const View& v,const LiveSnapshot& s,const PiView& pv,int primary,bool multi){
 using namespace crowuniden;
 Data d;
 static_cast<crowclassic::Data&>(d)=makeClassicData(v,s,pv,primary,multi);
 d.demoMenu=DEMO_MODE;
 d.radarConnected=v.connected&&v.mode!=M_NODATA&&v.mode!=M_SEARCH;
 d.phoneConnected=gPhone>0||::gShot;
 snprintf(d.phoneStatus,sizeof d.phoneStatus,"%s",pairingActive()?"Pairing":"Phone");
 d.piAvailable=crowuniden::piUsable(pv.link,pv.down);
 d.piPolice=d.mode==crowclassic::Mode::Pi&&pv.kind=='P';
 if(d.piAvailable){
  if(d.piPolice)snprintf(d.piStatus,sizeof d.piStatus,"POLICE");
  else piMarkText(pv,d.piStatus,sizeof d.piStatus);
  piManualStatus(d.piStatus,sizeof d.piStatus,d.piColor);
 }
 const bool fresh=v.connected&&v.mode!=M_NODATA&&v.mode!=M_SEARCH;
 d.v1=gV1Active;
 const bool autoSpeed=esc::showSpeedBox(gEscActive,unidenSpeedSeen.update(v.connected,fresh&&s.tel.hasSpeed));
 const bool matchInfo=classicInfoMatch&&!classicClockPanel;
 d.hideInfo=matchInfo&&(d.v1||!autoSpeed);
 d.bogeyVisible=d.v1&&fresh&&(d.mode==crowuniden::Mode::Detector||(d.mode==crowuniden::Mode::Idle&&matchInfo));
 d.bogey=bogeyImage(gV1Bogey,millis());
 static char lockModel[16]="";
 if(!v.connected||strcmp(lockModel,gModelTxt)){
  unidenLocks.reset();unidenSlots.reset();strlcpy(lockModel,gModelTxt,sizeof lockModel);
 }
 if(d.mode!=crowuniden::Mode::Detector)unidenSlots.reset();
 if(d.mode==crowuniden::Mode::Idle&&unidenToastMs&&millis()-unidenToastMs<2500)snprintf(d.state,sizeof d.state,"%s",unidenToast);
 if(v.mode==M_ALERT&&gEscActive&&!gEscToggle&&strcmp(d.mute,"UNMUTE")==0){
  snprintf(d.mute,sizeof d.mute,"MUTED");d.muteEnabled=false;
 }
 // Optional RTC clock stays in the status bar; detector info is not replaced.
 strata::Data clock;strata::clockText(clock,time(nullptr),gStrataZone,gStrata12h);
 if(clock.clock[0]&&strcmp(clock.clock,"--:--")!=0)snprintf(d.clock,sizeof d.clock,"%s",clock.clock);
 if(v.mode==M_ALERT&&primary>=0){
  const auto& a=s.alerts.alerts[primary];
  if(!d.jamming&&!a.hasRcv){
   const char* state=escAlertLocked(a)?"LOCKED OUT":muteState(a.muteVal);
   if(state[0])snprintf(d.state,sizeof d.state,"%s",state);
  }
  if(a.hasFreq&&unidenLocks.observe(r8::bandGroup(a.band),(int)lroundf(a.freqGhz*1000000),a.muteVal,millis())){
   d.bandColor=d.arrowColor=d.frequencyColor=0x6E6E6E;
   if(!d.locked)snprintf(d.state,sizeof d.state,"MUTE MEMORY");
   d.locked=true;
  }
  if(d.v1&&!classicOwnColors&&!d.locked)d.frequencyColor=d.muted?dim(v1Red,55):v1Red;
 }
 if(v.mode==M_ALERT&&primary>=0&&multi){
  d.detail[0]=0;
  if(v.hasVolt)snprintf(d.detail,sizeof d.detail,"%.1f V",v.volt);
  if(gPhone>0||::gShot){size_t used=strlen(d.detail);snprintf(d.detail+used,sizeof d.detail-used,"%s+PHONE",used?"  ":"");}
  int candidates[8],n=0;
  for(size_t i=0;i<s.alerts.alerts.size()&&n<8;i++)if((int)i!=primary)candidates[n++]=i;
  auto populate=[&](Secondary& r,int i){
   const auto& a=s.alerts.alerts[i];r.direction=a.dir;r.strength=a.strength;
   r.locked=a.muteVal==3||a.muteVal==4||escAlertLocked(a);r.muted=a.muteVal>=2&&a.muteVal<=6;
   r.meter=r8::bandGroup(a.band)!=r8::BG_LASER;
   snprintf(r.band,sizeof r.band,"%s",r8::alertLabel(a,true).c_str());
   if(a.hasFreq)snprintf(r.frequency,sizeof r.frequency,"%.3f",a.freqGhz);
  };
  const bool pi=pv.link==1&&pv.on;
  int shown=0;
  if(d.v1){
   // Order new V1 signals by band/strength; preserve existing slots with 5 MHz tolerance.
   auto rank=[&](int i){const auto& a=s.alerts.alerts[i];const int order[]={4,2,3,3,1,0};
    const int b=r8::bandGroup(a.band);return (a.muted?100:0)+(b>=0&&b<6?order[b]:5)*10+8-a.strength;};
   for(int i=1;i<n;i++)for(int j=i;j>0&&rank(candidates[j])<rank(candidates[j-1]);j--){int t=candidates[j];candidates[j]=candidates[j-1];candidates[j-1]=t;}
   SignalKey keys[8];
   for(int i=0;i<n;i++){const auto& a=s.alerts.alerts[candidates[i]];keys[i]=SignalKey(r8::bandGroup(a.band),a.hasFreq?(int)lroundf(a.freqGhz*1000000):0);}
   int slots[3];unidenSlots.assign(keys,n,slots);d.rows=3;
   for(int i=0;i<3;i++)if(slots[i]>=0){populate(d.secondary[i],candidates[slots[i]]);shown++;}
   if(pi)for(int i=0;i<3;i++)if(slots[i]<0){
    auto& r=d.secondary[i];r.strength=pv.str;r.meter=true;snprintf(r.band,sizeof r.band,"PI %s",piKindWord(pv.kind));shown++;break;
   }
  }else{
   for(int i=0;i<n&&d.rows<2;i++){populate(d.secondary[d.rows++],candidates[i]);shown++;}
   if(pi&&d.rows<2){auto& r=d.secondary[d.rows++];r.strength=pv.str;r.meter=true;snprintf(r.band,sizeof r.band,"PI %s",piKindWord(pv.kind));shown++;}
  }
  const int total=(int)s.alerts.alerts.size()-1+int(pi);
  d.more=total>shown?total-shown:0;d.actions=false;
 }else if(d.v1)unidenSlots.reset();
 // The header uses real icons; don't duplicate the phone/healthy Pi labels.
 char voltage[16]="",piNotice[18]="",pair[20]="";
 if(v.hasVolt)snprintf(voltage,sizeof voltage,"%.1f V",v.volt);
 if(!crowuniden::showPi(d)&&pv.link)piMarkText(pv,piNotice,sizeof piNotice);
 if(pairingActive()){const int sec=pairingSecsLeft();snprintf(pair,sizeof pair,"PAIR %d:%02d",sec/60,sec%60);}
 snprintf(d.detail,sizeof d.detail,"%s%s%s%s%s",voltage,pair[0]?"  ":"",pair,piNotice[0]?"  ":"",piNotice);
 if(d.mode==crowclassic::Mode::Pi){d.direction='N';d.frequencyColor=d.bandColor;}
 return d;
}
#endif

// Compact multi-alert view, local to CrowPanel; secondary rows are read-only.
static void multiWarning(StrataLvgl& g,const strata::Data& data,
 const strata::Warning& w,const r8::AlertSnapshot& alerts,int primary,const PiView& pv,bool reset){
 g.beginFrame();
 if(reset){g.reset();g.rect(0,0,320,240,strata::bg);}
 strata::header(g,data,strata::palette[gStAccent],true);
 char key[128];
 snprintf(key,sizeof key,"%s|%u",w.title,w.color);
 if(g.changed(4,key))g.textBg(4,34,312,36,w.title,strata::contrast(w.color),1,w.color);
 static int previousLit[4]={};
 static unsigned previousColor[4]={};
 static bool previousVisible[4]={};
 auto meter=[&](int slot,int strength,bool visible,unsigned color,int x,int y,int step,int width,int height){
  const int lit=strength<0?0:strength>8?8:strength;
  const bool full=reset||previousVisible[slot]!=visible||previousColor[slot]!=color;
  for(int j=0;j<8;j++)if(full||(visible&&((j<lit)!=(j<previousLit[slot]))))
   g.rect(x+j*step,y,width,height,!visible?strata::bg:j<lit?color:strata::grey);
  previousLit[slot]=lit;previousColor[slot]=color;previousVisible[slot]=visible;
 };
 snprintf(key,sizeof key,"%c|%u",w.dir,w.color);
 if(g.changed(5,key)){
  const char* direction=w.dir=='F'?"FRONT":w.dir=='R'?"REAR":w.dir=='S'?"SIDE":"";
  g.text(4,72,100,28,direction,w.color,1);
 }
 if(g.changed(6,w.note))g.text(108,72,208,28,w.note,strata::white,0);
 meter(0,w.strength,w.bar,w.color,10,106,38,32,16);
 const bool piRow=pv.link==1&&pv.on;
 int row=0;
 for(int i=0;i<(int)alerts.alerts.size()&&row<(piRow?2:3);i++){
  if(i==primary)continue;
  const auto& a=alerts.alerts[i];
  const unsigned color=(a.muteVal==3||a.muteVal==4)?strata::grey:strata::white;
  char label[48],freq[16]="";
  if(a.hasFreq)snprintf(freq,sizeof freq,"%.3f",a.freqGhz);
  snprintf(label,sizeof label,"%c  %s  %s",a.dir,alertBandLabel(a).c_str(),freq);
  snprintf(key,sizeof key,"RADAR|%s|%u",label,color);
  const int y=134+row*22;
  if(g.changed(24+row,key)){
   g.rect(0,y,4,22,strata::bg);
   g.text(4,y,208,22,label,color,0);
  }
  meter(row+1,a.strength,true,color,220,y+6,12,9,10);
  row++;
 }
 if(piRow){
  const unsigned color=pv.kind=='C'?0xA855F7:0x448AFF;
  char label[48];
  snprintf(label,sizeof label,"%s %s%s",piKindWord(pv.kind),pv.tag,pv.appr?" +":"");
  snprintf(key,sizeof key,"PI|%s|%u",label,color);
  const int y=134+row*22;
  if(g.changed(24+row,key)){
   g.rect(0,y,2,22,color);
   g.text(4,y,208,22,label,color,0);
  }
  meter(row+1,pv.str,true,color,220,y+6,12,9,10);
  row++;
 }
 for(;row<3;row++){
  if(g.changed(24+row,""))g.rect(0,134+row*22,320,22,strata::bg);
  previousVisible[row+1]=false;
 }
 snprintf(key,sizeof key,"%u|%d|%s|%u",(unsigned)alerts.alerts.size(),piRow,data.pi,data.piColor);
 if(g.changed(8,key)){
  char count[32];snprintf(count,sizeof count,piRow?"%u RADAR + PI":"%u ALERTS",(unsigned)alerts.alerts.size());
  g.rect(0,202,320,38,strata::bg);
  g.text(4,204,208,32,count,strata::white,0);
  g.text(216,204,100,32,data.pi,data.piColor,0);
 }
 g.endFrame();
}
// No light sensor: Auto follows the clock. Full brightness until the clock is set.
static void autoDimTick(){
 static uint32_t last=0;
 if(last&&millis()-last<5000)return;
 last=millis()|1;
 struct tm t={};
 const int pct=strata::localDate(time(nullptr),gStrataZone,t)?autodim::pctForTime(t.tm_mon,t.tm_hour*60+t.tm_min):autodim::dayPct;
 if(pct!=gAutoPct){gAutoPct=pct;if(gBrightAuto)applyBrightness();}
}
static void loop(const View& vIn){
 autoDimTick();
 if(!renderer)return;
 runtime.tick(millis());
 // A finished alert stays up for alertHoldMs(), so a short laser hit can be read. A link drop clears at once.
 static View heldView;static r8::AlertSnapshot heldAlerts;static uint32_t lastWarnMs=0;
 View v=vIn;auto snapshot=snap();
 if(v.mode==M_ALERT||v.mode==M_CAM){lastWarnMs=millis();heldView=v;heldAlerts=snapshot.alerts;}
 else if(v.connected&&lastWarnMs&&millis()-lastWarnMs<alertHoldMs(heldAlerts)){v=heldView;snapshot.alerts=heldAlerts;}
 else lastWarnMs=0;
 const auto pv=piView();
 enum class Presentation { Idle, Detector, Camera, Pi };
 const Presentation presentation=v.mode==M_ALERT?Presentation::Detector:
  v.mode==M_CAM?Presentation::Camera:
  pv.link==1&&pv.on?Presentation::Pi:Presentation::Idle;
 const bool alert=presentation!=Presentation::Idle;
 const int primary=r8::primaryAlert(snapshot.alerts);
 const bool multi=presentation==Presentation::Detector&&primary>=0&&(snapshot.alerts.alerts.size()>1||(pv.link==1&&pv.on));
 static Presentation previous=Presentation::Idle;
 if(presentation!=previous){
  live.invalidate();
  if(presentation!=Presentation::Detector)mutePending=-1;
  previous=presentation;
 }
 if(alert&&menuOpen&&!(IS_UNIDEN&&DEMO_MODE)){if(wifiScanning)releaseWifiScan(true);wifiEditor.reset();wifiNotice="";menuOpen=false;live.invalidate();}
 const auto upd=piUpdateView();
 const bool updShown=upd.state&&!alert&&!menuOpen&&pv.link==1;
 static crowtouch::Tap tap;
 if(pollWifiScan()&&tap.tracking)tap.canceled=true;
 const bool piConnected=pv.link==1;
#if HAS_HORIZON
 static unsigned lastPiDown=0;
 if(IS_HORIZON&&lastPiDown!=pv.down){lastPiDown=pv.down;if(menuOpen&&menuPage==crowmenu::Display)menuDirty=true;}
#endif
 if(menuPiConnected!=piConnected){
  menuPiConnected=piConnected;
  if(menuOpen&&(menuPage==crowmenu::Display||menuPage==crowmenu::System)){menuDirty=true;if(tap.tracking)tap.canceled=true;}
 }
 if(menuBonds!=(int)gPhoneBonds){menuBonds=(int)gPhoneBonds;if(menuOpen&&menuPage==crowmenu::Connections)menuDirty=true;}
 static Presentation touchPresentation=Presentation::Idle;
 static bool touchMulti=false;
 static char touchPiId[18]="";
 static char touchPiProto=0;
 static char touchPiKind=0;
 const bool piIdentityChanged=presentation==Presentation::Pi&&
  (strcmp(touchPiId,pv.id)!=0||touchPiProto!=pv.proto||touchPiKind!=pv.kind);
 if(presentation!=touchPresentation||piIdentityChanged||multi!=touchMulti){
  if(tap.tracking)tap.canceled=true;
  touchPresentation=presentation;
  touchMulti=multi;
  strlcpy(touchPiId,presentation==Presentation::Pi?pv.id:"",sizeof touchPiId);
  touchPiProto=presentation==Presentation::Pi?pv.proto:0;
  touchPiKind=presentation==Presentation::Pi?pv.kind:0;
 }
#if CROWPANEL_NATIVE_RADAR
 static char previousAlert[96]="";
 char currentAlert[96]="";
 if(presentation==Presentation::Detector&&primary>=0){
  const auto& a=snapshot.alerts.alerts[primary];
  snprintf(currentAlert,sizeof currentAlert,"%s|%s|%c",a.band.c_str(),a.freqStr.c_str(),a.dir);
 }
 if(strcmp(previousAlert,currentAlert)){if(tap.tracking)tap.canceled=true;classicDisarmMs=0;strlcpy(previousAlert,currentAlert,sizeof previousAlert);}
 crowclassic::Data classicData;
#if HAS_UNIDEN
 crowuniden::Data unidenData;
 if(IS_UNIDEN){
  unidenData=makeUnidenData(v,snapshot,pv,primary,multi);
  classicData=unidenData;
  static bool previousPiButton=false;
  const bool currentPiButton=crowuniden::showPi(unidenData);
  if(previousPiButton!=currentPiButton){
   if(tap.tracking)tap.canceled=true;
   previousPiButton=currentPiButton;
  }
 }
#endif
 if(IS_NATIVE&&!IS_UNIDEN)classicData=makeClassicData(v,snapshot,pv,primary,multi);
 static bool previousJamming=false;
 if(previousJamming!=classicData.jamming){if(tap.tracking)tap.canceled=true;previousJamming=classicData.jamming;}
#endif
#if HAS_HORIZON
 crowhorizon::Data horizonData;
 if(IS_HORIZON){
  horizonData=makeHorizonData(v,snapshot,pv,primary,multi);
  static bool horizonPiButton=false;
  static char horizonAlert[96]="";
  char horizonAlertNow[96]="";
  if(presentation==Presentation::Detector&&primary>=0){
   const auto& a=snapshot.alerts.alerts[primary];
   snprintf(horizonAlertNow,sizeof horizonAlertNow,"%s|%s|%c",a.band.c_str(),a.freqStr.c_str(),a.dir);
  }
  if(strcmp(horizonAlert,horizonAlertNow)||horizonPiButton!=crowhorizon::showPi(horizonData)){
   if(tap.tracking)tap.canceled=true;
   strlcpy(horizonAlert,horizonAlertNow,sizeof horizonAlert);
   horizonPiButton=crowhorizon::showPi(horizonData);
  }
 }
#endif
 static uint32_t lastTouch=0;
 if(millis()-lastTouch>=10){
  lastTouch=millis();
  int x=0,y=0;
  const bool sample=xt::read(x,y);
  int touchRotation=1;
  const auto orientation=croworientation::forLayout(gLayout,menuOpen);
  if(sample)orientation.point(x,y);
  touchRotation=1+int(orientation.x)+2*int(orientation.y);
  static uint32_t unidenTouchStarted=0;
  if(sample&&!tap.tracking)unidenTouchStarted=millis();
  if(tap.update(sample,xt::pressed(),xt::invalid(),x,y,menuOpen?1+menuPage:updShown?200+upd.state:alert?(multi?110:100+static_cast<int>(presentation)):0,touchRotation)){
   const int ux=tap.x*320/480,uy=tap.y*240/320;
   if(updShown){
    const auto answer=crowupdate::hit(upd.state,upd.starting,ux,uy);
    if(answer==crowupdate::Action::Now)piUpdateNow();
    else if(answer==crowupdate::Action::Later)piUpdateLater();
    else if(answer==crowupdate::Action::Close)piUpdateClose(upd.state);
   }else{
#if HAS_HORIZON
   if(IS_HORIZON){
   if(menuOpen)menuTap(ux,uy);
   else{
    const auto action=crowhorizon::hit(horizonData,tap.x,tap.y);
    using A=crowhorizon::Action;
    const auto currentPi=piView();
    const bool samePi=currentPi.link==1&&currentPi.on&&currentPi.proto==pv.proto&&currentPi.kind==pv.kind&&strcmp(currentPi.id,pv.id)==0;
    if(action==A::Menu){menuOpen=true;menuPage=crowmenu::Root;menuDirty=true;}
    else if(action==A::ManualPi){
     if(crowhorizon::piUsable(currentPi.link,currentPi.down)&&(presentation!=Presentation::Pi||samePi))piManualMark(currentPi);
    }else if(presentation==Presentation::Detector&&!multi){
     if(action==A::Mute)alertTap(v,80,220);
     else if(action==A::Lock)alertTap(v,200,220);
    }else if(presentation==Presentation::Camera&&action==A::Mute)queueDetectorCommand("BTreqMUTE:1");
    else if(presentation==Presentation::Pi&&samePi){
     if(action==A::Lock)piLockOut(currentPi);else if(action==A::Mute)piManualMark(currentPi);else if(gAlertBtns)piMute(currentPi);
    }
   }
   }else
#endif
#if CROWPANEL_NATIVE_RADAR
   if(IS_NATIVE){
   if(menuOpen)menuTap(ux,uy);
   else{
    crowclassic::Action action=crowclassic::Action::None;
#if HAS_UNIDEN
    if(IS_UNIDEN){
     const bool hold=!alert&&crowuniden::sensitivityHold(unidenData,tap.x,tap.y,unidenTouchStarted,millis());
     if(hold)unidenSensitivity(v,snapshot);
     else action=crowuniden::hit(unidenData,tap.x,tap.y);
    }else
#endif
#if !CROWPANEL_UNIDEN
    // Classic: press and hold above the buttons steps the detector's sensitivity, as on the T4.
    if(CLASSIC_LOOK&&!alert&&tap.y<254&&millis()-unidenTouchStarted>=650)unidenSensitivity(v,snapshot);
    else action=classicLive.tap(classicData,tap.x,tap.y);
#else
    {}
#endif
    if(action==crowclassic::Action::Menu){menuOpen=true;menuPage=crowmenu::Root;menuDirty=true;}
    else if(action==crowclassic::Action::ManualPi){
     const auto currentPi=piView();
     if(currentPi.link==1&&!currentPi.down&&
        (presentation!=Presentation::Pi||(currentPi.on&&currentPi.proto==pv.proto&&
          currentPi.kind==pv.kind&&strcmp(currentPi.id,pv.id)==0)))
      piManualMark(currentPi);
    }
    else if(presentation==Presentation::Detector&&!multi){
     if(action==crowclassic::Action::Mute)alertTap(v,80,220);
     else if(action==crowclassic::Action::Lock)alertTap(v,200,220);
    }else if(presentation==Presentation::Camera&&action==crowclassic::Action::Mute)queueDetectorCommand("BTreqMUTE:1");
    else if(presentation==Presentation::Pi){
     const auto currentPi=piView();
     if(currentPi.link==1&&currentPi.on&&currentPi.proto==pv.proto&&currentPi.kind==pv.kind&&strcmp(currentPi.id,pv.id)==0){
      if(action==crowclassic::Action::Lock)piLockOut(currentPi);else if(action==crowclassic::Action::Mute)piManualMark(currentPi);else if(gAlertBtns)piMute(currentPi);
     }
    }
   }
   }else
#endif
   {
#if HAS_STRATA
   if(alert){
    if(presentation==Presentation::Detector){if(!multi)alertTap(v,ux,uy);}
    else if(presentation==Presentation::Pi&&gAlertBtns&&ux>=0&&ux<320&&uy>=0&&uy<240&&!(ux>=272&&uy<32)){
     const auto currentPi=piView();
     if(currentPi.link==1&&currentPi.on&&currentPi.proto==pv.proto&&
        currentPi.kind==pv.kind&&strcmp(currentPi.id,pv.id)==0){
      if(uy<203)piMute(currentPi);                  // anywhere above the buttons
      else if(ux>=160)piLockOut(currentPi);
      else if(ux<159)piManualMark(currentPi);       // POLICE
     }
    }
   }
   else if(menuOpen)menuTap(ux,uy);
   else if(ux>=272&&uy<32){menuOpen=true;menuPage=0;menuDirty=true;}
   else if(strata::piTagHit(ux,uy))piManualMark(piView());
   else if(uy>=32&&uy<206){
    gStrataPanel=(gStrataPanel+1)%strata::PANEL_COUNT;
    prefs.putUChar("stpanel",gStrataPanel);
    Serial.printf("[lvgl touch] panel=%d x=%d y=%d\n",gStrataPanel,tap.x,tap.y);
   }
#endif
   }
   }
  }
 }
 runtime.orient(croworientation::forLayout(gLayout,menuOpen));
 if(menuOpen){
  requestRebuild();
  if(menuPage==8)drawDiagnostics(v);else drawMenu();runtime.service();return;
 }
 static char updDrawn[48]="";
 if(updShown){
  char key[48];snprintf(key,sizeof key,"%c%d%s",upd.state,(int)upd.starting,upd.text);
  if(strcmp(key,updDrawn)){
   strlcpy(updDrawn,key,sizeof updDrawn);
   renderer->beginFrame();crowupdate::draw(*renderer,upd.state,upd.text,upd.starting);renderer->endFrame();
  }
  runtime.service();return;
 }
 if(updDrawn[0]){                       // closed: the look redraws everything
  updDrawn[0]=0;requestRebuild();
 }
#if HAS_HORIZON
 if(IS_HORIZON){horizonLive.render(*renderer,horizonData);runtime.service();return;}
#endif
#if CROWPANEL_NATIVE_RADAR
 if(IS_NATIVE){
#if HAS_UNIDEN
  if(IS_UNIDEN){unidenLive.render(*renderer,unidenData,millis());runtime.service();return;}
#endif
#if !CROWPANEL_UNIDEN
#if CROWPANEL_OWNLOOK
  lookFeed(v,snapshot,pv,primary,classicData);
#else
  piFeed(classicLive,pv);
#endif
  classicLive.render(*renderer,classicData,millis());runtime.service();
#endif
  return;
 }
#endif
#if HAS_STRATA
 const auto data=strataData(v,snapshot,pv);
 // Camera layout has its own dirty keys and resets on mode transitions.
 static bool cameraActive=false;
 static bool multiActive=false;
 if(multiActive&&!multi){multiActive=false;live.invalidate();}
 if(presentation==Presentation::Camera){
  auto& g=*renderer;
  g.beginFrame();
  if(!cameraActive){
   g.reset();g.rect(0,0,320,240,strata::bg);
   cameraActive=true;live.invalidate();
  }
  strata::header(g,data,strata::palette[gStAccent],true);
  const char* kind=v.camKind=="SPEEDCAM"?"SPEED CAM":v.camKind=="REDLIGHT"?"RED LIGHT":"CAMERA";
  const unsigned color=0xFFB000;
  if(g.changed(24,kind))g.textBg(0,34,320,42,kind,strata::contrast(color),1,color);
  char distance[32],limit[32];
  if(v.camDist>=0)snprintf(distance,sizeof distance,"%d ft",v.camDist);
  else snprintf(distance,sizeof distance,"Distance unavailable");
  if(v.camLimit>0)snprintf(limit,sizeof limit,"LIMIT %d",v.camLimit);
  else snprintf(limit,sizeof limit,"Speed limit unavailable");
  if(g.changed(25,distance))g.text(8,80,304,88,distance,strata::white,v.camDist>=0?2:0);
  if(g.changed(26,limit))g.text(8,172,304,42,limit,color,1);
  g.endFrame();runtime.service();return;
 }
 if(cameraActive){cameraActive=false;live.invalidate();}
 // Do not present an idle screen during an unsupported alert.
 if(alert){
  strata::Warning warning;
  warning.color=0xFF3B30;
  warning.mute="";warning.lock="";
  if(presentation==Presentation::Detector&&primary>=0){
   const auto& a=snapshot.alerts.alerts[primary];
   const bool laser=r8::bandGroup(a.band)==r8::BG_LASER;
   if(laser)snprintf(warning.title,sizeof warning.title,"LASER");
   else if(a.hasFreq)snprintf(warning.title,sizeof warning.title,"%s  %.3f GHz",alertBandLabel(a).c_str(),a.freqGhz);
   else snprintf(warning.title,sizeof warning.title,"%s",alertBandLabel(a).c_str());
   warning.dir=a.dir;warning.strength=a.strength;
   warning.bar=!laser;
   const bool locked=a.muteVal==3||a.muteVal==4||escAlertLocked(a);
   bool muted=muteObserve(a,false);
   if(mutePending>=0){if((mutePending==1)==muted||millis()-mutePendingMs>8000)mutePending=-1;else muted=mutePending==1;}
   if(gAlertBtns&&snapshot.alerts.alerts.size()==1&&!laser){
    warning.mute=muted?"UNMUTE":"MUTE";
    if(escLockButton(a)||(!gV1Active&&!gEscActive&&(locked||r8::canLockOut(snapshot.det,a.band))&&!r8::lockoutCode(a.band,a.freqStr).empty()))warning.lock=locked?"UNLOCK":"LOCK OUT";
   }
   const auto bg=r8::bandGroup(a.band);
   const auto arrow=a.dir=='R'&&snapshot.det.rearArrow[bg]!=0xff?snapshot.det.rearArrow[bg]:snapshot.det.arrow[bg];
   warning.color=laser?0xFF3B30:locked?strata::grey:gStBandMatch?r8::ARROW_PALETTE[arrow%7]:strata::palette[gStAccent];
   if(locked||muted)snprintf(warning.note,sizeof warning.note,"%s",locked?"LOCKED OUT":"MUTED");
   else if(snapshot.alerts.alerts.size()>1)snprintf(warning.note,sizeof warning.note,"%u ALERTS",(unsigned)snapshot.alerts.alerts.size());
   else if(laser)snprintf(warning.note,sizeof warning.note,"%s",a.hasRcv?"LASER DEVICE TELEMETRY":"LASER DETECTED");
  }else if(presentation==Presentation::Pi){
   snprintf(warning.title,sizeof warning.title,"%s",piKindWord(pv.kind));
   warning.color=pv.kind=='C'?0xA855F7:0x448AFF;
   warning.dir='N';warning.bar=true;
   warning.strength=pv.str;
   snprintf(warning.note,sizeof warning.note,"%s%s",pv.tag,pv.appr?" - APPROACHING":"");
   if(gAlertBtns&&pv.link==1){warning.mute=piPoliceLabel();warning.lock="NOT POLICE";}
  }else{
   snprintf(warning.title,sizeof warning.title,"ALERT");
   snprintf(warning.note,sizeof warning.note,"Specialty alert - experimental");
  }
  if(multi){multiWarning(*renderer,data,warning,snapshot.alerts,primary,pv,!multiActive);multiActive=true;live.invalidate();}
  else live.render(*renderer,data,strata::palette[gStAccent],&warning);
 }else{
  mutePending=-1;
  live.render(*renderer,data,strata::palette[gStAccent]);
 }
 runtime.service();
#endif
}
// The flashed look's own menu settings for the web installer (theme_opts.h): same values and saved keys as the menus.
static void optList(){
#if CROWPANEL_ALL
 opts::pick("theme","Theme",classicLive.look(),crowswitch::lookNames,crowswitch::COUNT);
#endif
#if HAS_HORIZON
 if(IS_HORIZON){
 static const char* const scenes[]={"Twilight","Desert","Forest","Midnight"};
 opts::pick("scene","Landscape scene",horizonScene&3,scenes,4);
 opts::onOff("btns","Alert buttons",gAlertBtns);
  return;
 }
#endif
#if CROWPANEL_NATIVE_RADAR
 if(IS_NATIVE){
 static const char* info[classicChoiceMax];
 int cur=-1;
 for(int i=0;i<classicChoiceCount();i++){
  const int v=classicChoice(i);info[i]=classicChoiceName(i);
  bool sel=(v==-2&&classicClockPanel)||(v==-1&&!classicClockPanel&&classicInfoMatch);
  if(!classicClockPanel&&!classicInfoMatch){
   sel=sel||classicPicked(v);
  }
  if(sel)cur=i;
 }
 static const char* const src[]={"Match detector","Display only"};
 opts::pick("info","Information panel",cur,info,classicChoiceCount());
#if CROWPANEL_OWNLOOK
 // The phone app gets an own look's settings in place of the Classic ones (which return for the Classic theme).
 for(int i=0;i<classicLive.count();i++){char k[4]={'c',(char)('0'+i),0};const char* const* names=nullptr;const int n=classicLive.choices(i,names);opts::pick(k,classicLive.name(i),classicLive.get(i),names,n);}
 if(!IS_UNIDEN)opts::onOff("btns","Alert buttons",gAlertBtns);
 if(!LOOK_IS_CLASSIC)return;
#endif
 opts::pick("colsrc","Colors from",classicOwnColors?1:0,src,2);
 opts::pick("frame","Frame color (Display only)",classicFrameColor&7,r8::BG_NAMES,8);
 const char* bandColors[AC_N+1];for(int i=0;i<AC_N;i++)bandColors[i]=AC_NAME[i];bandColors[AC_N]="Off (hidden)";
 for(int i=0;i<AB_N-int(IS_UNIDEN);i++){
  char k[4]={'a',(char)('0'+i),0};
  opts::pick(k,AB_NAME[i],lookArrows()[i],bandColors,i==AB_CLEAR?AC_N+1:AC_N);
 }
#if HAS_UNIDEN
 if(IS_UNIDEN){opts::onOff("scanbar","Scanning bar",unidenScanBar);return;}
#endif
#if !CROWPANEL_OWNLOOK
 if(!IS_UNIDEN)opts::onOff("btns","Alert buttons",gAlertBtns);
#endif
  return;
 }
#endif
#if HAS_STRATA
 static const char* const fmt[]={"24-hour","12-hour"};
 const char* zn[strata::ZONE_COUNT];for(int i=0;i<strata::ZONE_COUNT;i++)zn[i]=strata::zones[i].name;
 opts::pick("panel","Home panel",gStrataPanel,strata::panels,strata::PANEL_COUNT);
 opts::pick("make","Vehicle make",gStrataBrand,strata::brands,strata::MAKE_COUNT);
 opts::text("model","Model name",gStrataModel);
 opts::pick("logo","Logo style",gStrataLogo,strata::logoStyles,strata::LOGO_STYLE_COUNT);
 opts::pick("accent","Accent color",gStAccent,strata::colorNames,strata::COLOR_COUNT);
 static const char* const radar[]={"Accent","Detector"};
 opts::pick("radar","Radar colors",gStBandMatch?1:0,radar,2);
 opts::pick("pimode","Pi indicator",gStPiMode,strata::piModes,3);
 opts::pick("zone","Time zone",gStrataZone,zn,strata::ZONE_COUNT);
 opts::pick("clock","Clock format",gStrata12h?1:0,fmt,2);
 opts::onOff("btns","Alert buttons",gAlertBtns);
#endif
}
static bool optSet(const char* k,const char* v){
 int n=0;
#if CROWPANEL_ALL
 if(!strcmp(k,"theme")){
  if(!opts::num(v,crowswitch::COUNT,n))return false;
  pickLook(n);
 }else
#endif
#if HAS_HORIZON
 if(IS_HORIZON){
 if(!strcmp(k,"scene")&&opts::num(v,4,n)){horizonScene=n;prefs.putUChar("hzscene",n);}
 else if(!strcmp(k,"btns")&&opts::num(v,2,n)){gAlertBtns=n;prefs.putBool("btns",gAlertBtns);}
 else return false;
 }else
#endif
#if CROWPANEL_NATIVE_RADAR
 if(IS_NATIVE){
 if(!strcmp(k,"info")&&opts::num(v,classicChoiceCount(),n)){
  const int c=classicChoice(n);classicClockPanel=c==-2;classicInfoMatch=c==-1;
#if HAS_UNIDEN
  unidenInfoExtra=!IS_UNIDEN?0:c==-3?1:c==-4?2:0;prefs.putUChar("uiboxextra",unidenInfoExtra);
#endif
  if(c>=0){gInfo=c;prefs.putUChar("ibox",gInfo);}
  prefs.putBool("clclock",classicClockPanel);prefs.putBool("ibmatch",classicInfoMatch);
 }
#if CROWPANEL_OWNLOOK
 else if(!IS_UNIDEN&&!strcmp(k,"btns")&&opts::num(v,2,n)){gAlertBtns=n;prefs.putBool("btns",gAlertBtns);}
 else if(k[0]=='c'&&k[1]>='0'&&k[1]<'0'+classicLive.count()&&!k[2]&&opts::num(v,lookChoices(k[1]-'0'),n))lookSet(k[1]-'0',n);
#endif
 else if(!strcmp(k,"colsrc")&&opts::num(v,2,n)){classicOwnColors=n;prefs.putUChar(colorKey("colsrc","ucolsrc"),n);}
 else if(!strcmp(k,"frame")&&opts::num(v,8,n)){classicFrameColor=n;prefs.putUChar(colorKey("frame","uframe"),n);}
 else if(k[0]=='a'&&k[1]>='0'&&k[1]<'0'+AB_N-int(IS_UNIDEN)&&!k[2]&&opts::num(v,k[1]-'0'==AB_CLEAR?AC_N+1:AC_N,n)){lookArrows()[k[1]-'0']=n;prefs.putBytes(colorKey("acol","uacol"),lookArrows(),AB_N);}
#if !CROWPANEL_OWNLOOK
 else if(!IS_UNIDEN&&!strcmp(k,"btns")&&opts::num(v,2,n)){gAlertBtns=n;prefs.putBool("btns",gAlertBtns);}
#endif
#if HAS_UNIDEN
 else if(IS_UNIDEN&&!strcmp(k,"scanbar")&&opts::num(v,2,n)){unidenScanBar=n;prefs.putBool("uscan",unidenScanBar);}
#endif
 else return false;
 }else
#endif
#if HAS_STRATA
 {
 if(!strcmp(k,"panel")&&opts::num(v,strata::PANEL_COUNT,n)){gStrataPanel=n;prefs.putUChar("stpanel",n);}
 else if(!strcmp(k,"make")&&opts::num(v,strata::MAKE_COUNT,n)){gStrataBrand=n;prefs.putUChar("stbrand",n);}
 else if(!strcmp(k,"model")&&strlen(v)<sizeof gStrataModel){strlcpy(gStrataModel,v,sizeof gStrataModel);prefs.putString("stmodel",gStrataModel);}
 else if(!strcmp(k,"logo")&&opts::num(v,strata::LOGO_STYLE_COUNT,n)){gStrataLogo=n;prefs.putUChar("stlogo",n);}
 else if(!strcmp(k,"accent")&&opts::num(v,strata::COLOR_COUNT,n)){gStAccent=n;prefs.putUChar("staccent",n);}
 else if(!strcmp(k,"radar")&&opts::num(v,2,n)){gStBandMatch=n;prefs.putBool("stbandmatch",gStBandMatch);}
 else if(!strcmp(k,"pimode")&&opts::num(v,3,n)){gStPiMode=n;prefs.putUChar("stpimode",n);}
 else if(!strcmp(k,"zone")&&opts::num(v,strata::ZONE_COUNT,n)){gStrataZone=n;prefs.putUChar("stzone",n);}
 else if(!strcmp(k,"clock")&&opts::num(v,2,n)){gStrata12h=n;prefs.putUChar("st12h",n);}
 else if(!strcmp(k,"btns")&&opts::num(v,2,n)){gAlertBtns=n;prefs.putBool("btns",gAlertBtns);}
 else return false;
 }
#else
 return false;
#endif
 requestRebuild();menuDirty=true;
 return true;
}
static bool command(const char* c){return opts::handle(c,optList,optSet);}
}
