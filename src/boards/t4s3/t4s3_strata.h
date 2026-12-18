#pragma once
struct StrataGfx {
  int x(int v){return v*gxW/320;}
  int y(int v){return v*gxH/240;}
  bool changed(int i,const char* k){return gxChg(i,k);}
  void rect(int a,int b,int w,int h,unsigned c){gxFillRect(x(a),y(b),x(a+w)-x(a),y(b+h)-y(b),c);}
  void triangle(int a,int b,int c,int d,int e,int f,unsigned col){gxTriangle(x(a),y(b),x(c),y(d),x(e),y(f),col);}
  void dot(int a,int b,int r,unsigned c){gxCircle(x(a),y(b),x(r),c);}
  bool logo(int a,int b,int w,int h,int make,int style){
    auto l=strata::image(make,style);if(!l.px||!gxBuf)return false;
    int ww=x(a+w)-x(a),hh=y(b+h)-y(b),dw=ww,dh=hh;strata::fit(l,dw,dh);
    int xx=x(a)+(ww-dw)/2,yy=y(b)+(hh-dh)/2;
    for(int iy=0;iy<dh;iy++)for(int ix=0;ix<dw;ix++){
      uint16_t p=strata::pixel(l,ix,iy,dw,dh);
      gxBuf[(yy+iy)*gxW+xx+ix]=lv_color_make((p>>11)*255/31,((p>>5)&63)*255/63,(p&31)*255/31);
    }gxMark(xx,yy,xx+dw-1,yy+dh-1);return true;
  }
  void textBg(int a,int b,int w,int h,const char* s,unsigned c,int size,unsigned back){
    static const lv_font_t* const big[]={&font_mont_b100,&font_mont_b56,&font_mont_b48,&font_mont_b32,&lv_font_montserrat_24,&lv_font_montserrat_16};
    static const lv_font_t* const med[]={&font_mont_b48,&font_mont_b32,&lv_font_montserrat_24,&lv_font_montserrat_16};
    static const lv_font_t* const small[]={&lv_font_montserrat_28,&lv_font_montserrat_24,&lv_font_montserrat_20,&lv_font_montserrat_16};
    gxTextBox(x(a),y(b),x(a+w)-x(a),y(b+h)-y(b),s,c,size==2?big:size==1?med:small,size==2?6:4,GX_MC,back);
  }
  void rowText(int a,int b,int w,int h,const char* s,unsigned c,int size){static const lv_font_t* const fs[]={&font_mont_b32,&lv_font_montserrat_24,&lv_font_montserrat_20,&lv_font_montserrat_16};gxTextBox(x(a),y(b),x(a+w)-x(a),y(b+h)-y(b),s,c,fs,size?4:3,GX_ML,strata::bg);}
  void text(int a,int b,int w,int h,const char* s,unsigned c,int size){textBg(a,b,w,h,s,c,size,strata::bg);}
};
static void stManualMark(intptr_t){piManualMark(gPv);}
static void stCycle(intptr_t){gStrataPanel=(gStrataPanel+1)%strata::PANEL_COUNT;prefs.putUChar("stpanel",gStrataPanel);}
static void stBuildIdle(lv_obj_t* scr,const r8::DetSettings&){
  gxNewScreen(scr);StrataGfx g;gxHit(g.x(272),0,g.x(48),g.y(32),goPage,PG_MENU,"menu");
  gxHit(0,g.y(32),gxW,g.y(174),stCycle,0,"home panel");
  gxHit(g.x(121),g.y(206),g.x(123),g.y(34),stManualMark,0,"Log observation");
}
static void stUpdateIdle(const View& v,const Snap& s){
  StrataGfx g;strata::draw(g,strataData(v,s,gPv),accentRGB(s.det));gxFlush();
}
static void stPickPanel(intptr_t i){gStrataPanel=strata::panel(i);prefs.putUChar("stpanel",gStrataPanel);page=PG_MAIN;}
static void stPickBrand(intptr_t delta){gStrataBrand=(gStrataBrand+delta+strata::MAKE_COUNT)%strata::MAKE_COUNT;prefs.putUChar("stbrand",gStrataBrand);rebuild=true;}
static void stModel(intptr_t){kbStart(2,"");}
static void stLogo(intptr_t){gStrataLogo=(gStrataLogo+1)%strata::LOGO_STYLE_COUNT;prefs.putUChar("stlogo",gStrataLogo);rebuild=true;}
static void stZone(intptr_t delta){gStrataZone=(gStrataZone+delta+strata::ZONE_COUNT)%strata::ZONE_COUNT;prefs.putUChar("stzone",gStrataZone);rebuild=true;}
static void stFormat(intptr_t){gStrata12h=!gStrata12h;prefs.putUChar("st12h",gStrata12h);rebuild=true;}
static void stManual(intptr_t){kbStart(3,"");}
static void stSync(intptr_t){
 if(!gWifiSsid[0]){strlcpy(gStrataClockMsg,"Set up Wi-Fi first.",sizeof gStrataClockMsg);rebuild=true;return;}
 gStrataClockSync=true;gUpGo=true;
}
static void stSettings(lv_obj_t* scr,const r8::DetSettings& d){
 const int W=t4::width(),H=t4::height();const uint32_t acc=accentRGB(d);
 pageTitle(scr,"HOME PANEL",acc,W-32);
 const int margin=8,w=(W-24)/2,h=(H-72)/5;
 for(int i=0;i<strata::PANEL_COUNT;i++){
   Tile t=tile(scr,margin+(i%2)*(w+8),64+(i/2)*h,w,h-5,strata::panels[i],acc,&lv_font_montserrat_20,false);
   onTap(t.btn,"home panel",stPickPanel,i);if(i==gStrataPanel)lv_obj_set_style_bg_color(t.btn,C(0x27321B),0);
 }
 Tile vehicle=tile(scr,16+w,64+3*h,w,h-5,"Vehicle setup",acc,&lv_font_montserrat_20,false);onTap(vehicle.btn,"Vehicle setup",goPage,PG_STVEH);
 Tile clock=tile(scr,8,64+4*h,w,h-5,"Clock settings",acc,&lv_font_montserrat_20,false);onTap(clock.btn,"Clock settings",goPage,PG_STCLOCK);
 Tile back=tile(scr,16+w,64+4*h,w,h-5,"BACK",acc,&lv_font_montserrat_20,false);onTap(back.btn,"Back",goPage,PG_MENU);
}
static void stVehicle(lv_obj_t* scr,const r8::DetSettings& d){
 const int W=t4::width(),H=t4::height(),w=(W-24)/2,h=(H-72)/5;const uint32_t a=accentRGB(d);
 pageTitle(scr,"VEHICLE SETUP",a,W-32);
 Slot name=slot(scr,8,64,W-16,h-5,a);slotText(name,strata::brands[gStrataBrand],&font_mont_b32);
 Tile prev=tile(scr,8,64+h,w,h-5,"Previous make",a,&lv_font_montserrat_20,false);onTap(prev.btn,"Previous make",stPickBrand,-1);
 Tile next=tile(scr,16+w,64+h,w,h-5,"Next make",a,&lv_font_montserrat_20,false);onTap(next.btn,"Next make",stPickBrand,1);
 Tile model=tile(scr,8,64+2*h,W-16,h-5,gStrataModel[0]?gStrataModel:"Model name",a,&lv_font_montserrat_20,false);onTap(model.btn,"Model name",stModel);
 Tile logo=tile(scr,8,64+3*h,W-16,h-5,strata::logoStyles[gStrataLogo],a,&lv_font_montserrat_20,false);onTap(logo.btn,"Logo style",stLogo);
 Tile back=tile(scr,8,64+4*h,W-16,h-5,"BACK",a,&lv_font_montserrat_20,false);onTap(back.btn,"Back",goPage,PG_STRATA);
}
static void stClock(lv_obj_t* scr,const r8::DetSettings& d){
 const int W=t4::width(),H=t4::height(),w=(W-24)/2,h=(H-72)/6;const uint32_t a=accentRGB(d);
 pageTitle(scr,"CLOCK SETTINGS",a,W-32);
 Slot zone=slot(scr,8,64,W-16,h-5,a);slotText(zone,strata::zones[gStrataZone].name,&font_mont_b32);
 Tile prev=tile(scr,8,64+h,w,h-5,"Previous zone",a,&lv_font_montserrat_20,false);onTap(prev.btn,"Previous zone",stZone,-1);
 Tile next=tile(scr,16+w,64+h,w,h-5,"Next zone",a,&lv_font_montserrat_20,false);onTap(next.btn,"Next zone",stZone,1);
 Tile fmt=tile(scr,8,64+2*h,w,h-5,gStrata12h?"12-hour":"24-hour",a,&lv_font_montserrat_20,false);onTap(fmt.btn,"Time format",stFormat);
 Tile manual=tile(scr,16+w,64+2*h,w,h-5,"Set date/time",a,&lv_font_montserrat_20,false);onTap(manual.btn,"Set date/time",stManual);
 Tile sync=tile(scr,8,64+3*h,w,h-5,"Sync / restart",a,&lv_font_montserrat_20,false);onTap(sync.btn,"Sync clock via Wi-Fi",stSync);
 Tile wifi=tile(scr,16+w,64+3*h,w,h-5,"Wi-Fi setup",a,&lv_font_montserrat_20,false);onTap(wifi.btn,"Wi-Fi setup",openUpdate);
 Slot msg=slot(scr,8,64+4*h,W-16,h-5,a);slotText(msg,gStrataClockMsg[0]?gStrataClockMsg:"Set/sync after full power loss.",&lv_font_montserrat_20);
 Tile back=tile(scr,8,64+5*h,W-16,h-5,"BACK",a,&lv_font_montserrat_20,false);onTap(back.btn,"Back",goPage,PG_STRATA);
}

static bool stSimple(const View& v,const Snap& s){
  return v.mode==M_ALERT&&s.alerts.alerts.size()==1&&r8::bandGroup(s.alerts.alerts[0].band)!=r8::BG_LASER;
}
static void stBuildWarning(lv_obj_t* scr){
  A={};gxNewScreen(scr);
}
static void stWarning(const View& v,const Snap& s){
  const auto& a=s.alerts.alerts[0]; const auto acc=accentRGB(s.det);
  const bool locked=a.muteVal==3||a.muteVal==4||escAlertLocked(a);
  const bool muted=gxMutedNow(a);
  strcpy(A.muteCmd,muted?"BTreqMUTE:0":"BTreqMUTE:1");
  std::string code=(!gV1Active&&!gEscActive&&(locked||r8::canLockOut(s.det,a.band)))?r8::lockoutCode(a.band,a.freqStr):std::string();
  if(!code.empty())snprintf(A.lockCmd,sizeof A.lockCmd,"BTreqMMEM:%d,%s",locked?0:1,code.c_str());
  else if(escLockButton(a))snprintf(A.lockCmd,sizeof A.lockCmd,"ESCreqLOCK:%d",locked?0:1);
  else A.lockCmd[0]=0;
  if(gEscActive&&!gEscToggle&&muted)A.muteCmd[0]=0;
  strata::Warning w;
  if(a.hasFreq)snprintf(w.title,sizeof w.title,"%s  %.3f GHz",v.band.c_str(),a.freqGhz);
  else snprintf(w.title,sizeof w.title,"%s",v.band.c_str());
  w.dir=a.dir;w.strength=a.strength;w.color=locked?strata::grey:gStBandMatch?arrowRGB(s.det,r8::bandGroup(a.band),a.dir):acc;
  if(locked||muted)snprintf(w.note,sizeof w.note,"%s",locked?"LOCKED OUT":"MUTED");
  w.mute=muted?(A.muteCmd[0]?"UNMUTE":"MUTED"):"MUTE";w.lock=A.lockCmd[0]?(locked?"UNLOCK":"LOCK OUT"):"";
  auto d=strataData(v,s,gPv);piMarkText(gPv,d.pi,sizeof d.pi,gStPiMode!=strata::MINIMAL);
  if(gPv.link==1)piManualStatus(d.pi,sizeof d.pi,d.piColor);
  if(d.hint[0]&&!w.note[0])snprintf(w.note,sizeof w.note,"%s",d.hint);
  StrataGfx g;strata::warning(g,d,w,acc);
  char hitKey[8];snprintf(hitKey,sizeof hitKey,"%d%d",!!A.lockCmd[0],gPv.link==1);
  if(gxChg(9,hitKey)){
    gxHitClear();gxHit(0,g.y(32),gxW,g.y(170),tapMute,0,"mute");
    gxHit(0,g.y(203),A.lockCmd[0]?g.x(160):gxW,g.y(37),sendCmd,0,"Mute / unmute");
    if(A.lockCmd[0])gxHit(g.x(160),g.y(203),g.x(160),g.y(37),sendCmd,1,"Lock / unlock");
    gxHit(g.x(272),0,g.x(48),g.y(32),goPage,PG_MENU,"menu");
    if(gPv.link==1)gxHit(g.x(216),g.y(183),g.x(104),g.y(19),stManualMark,0,"Log observation");
  }gxFlush();
}
static int stMenuPage=0;
static void stMenuTap(intptr_t row){
  if(row==6){page=PG_MAIN;stMenuPage=0;return;}
  if(row==5){stMenuPage=(stMenuPage+1)%2;rebuild=true;return;}
  if(stMenuPage==0){
    if(row==0)page=PG_STRATA;
    else if(row==1)page=PG_STVEH;
    else if(row==2)stModel(0);
    else if(row==3)page=PG_COLORS;
    else if(row==4)page=PG_STBRIGHT;
  }else{
    if(row==0)page=PG_STLINK;
    else if(row==1)page=PG_FINDDET;
    else if(row==2)page=PG_ORIENT;
    else if(row==3)page=PG_STCLOCK;
    else if(row==4)openUpdate(0);
  }
}
static void stListBuild(lv_obj_t* scr,Action cb,int n){
  gxNewScreen(scr);StrataGfx g;
  for(int i=0;i<n;i++)gxHit(0,g.y(strata::style::menuY(i)),gxW,g.y(strata::style::menuHeight),cb,i,"settings row");
  gxHit(g.x(272),0,g.x(48),g.y(32),cb,6,"Back");
}
static void stListRow(StrataGfx& g,int i,const char* title,const char* val,unsigned acc){
  char k[80];snprintf(k,sizeof k,"%s|%s|%u",title,val,acc);if(g.changed(15+i,k))strata::menuRow(g,i,title,val,acc);
}
static void stMenuUpdate(const View& v,const Snap& s){
  StrataGfx g;const auto acc=accentRGB(s.det);strata::header(g,strataData(v,s,gPv),acc);
  char brightness[10];snprintf(brightness,sizeof brightness,"%d%%",gBrightPct);
  const char* labels[2][6]={{"Home panel","Vehicle brand","Model name","Accent color","Brightness","Connections / More"},
    {"Connections","Detector","Orientation","Clock settings","Software update","Back"}};
  const char* vals[2][6]={{strata::panels[gStrataPanel],strata::brands[gStrataBrand],gStrataModel,strata::colorNames[gStAccent],brightness,""},
    {"",gModelTxt,orientName(gOrient),"",gWifiSsid,""}};
  for(int i=0;i<6;i++)stListRow(g,i,labels[stMenuPage][i],vals[stMenuPage][i],acc);gxFlush();
}
static void stLinkTap(intptr_t row){
  if(row==0)toggleLink(0);
  else if(row==1)startPairing(0);
  else if(row==2)page=PG_FORGET;
  else if(row==3)page=PG_DIAG;
  else if(row==4&&gPv.link){gStPiMode=(gStPiMode+1)%3;prefs.putUChar("stpimode",gStPiMode);}
  else page=PG_MENU;
}
static void stLinkUpdate(const View& v,const Snap& s){
  StrataGfx g;const auto acc=accentRGB(s.det);strata::header(g,strataData(v,s,gPv),acc);
  const char* labels[]={"Radar link","Pair phone","Forget phones","Diagnostics",gPv.link?"Pi display":"Back","Back"};
  const char* vals[]={v.linkOn?(v.connected?"Connected":"Searching"):"Off",gPhone>0?"Connected":"", "", "", gPv.link?strata::piModes[gStPiMode]:"", ""};
  for(int i=0;i<6;i++)stListRow(g,i,labels[i],vals[i],acc);gxFlush();
}
static void stColorTap(intptr_t i){
  if(i==0){gStAccent=(gStAccent+1)%strata::COLOR_COUNT;prefs.putUChar("staccent",gStAccent);}
  else if(i==1){gStBandMatch=!gStBandMatch;prefs.putBool("stbandmatch",gStBandMatch);}
  else page=PG_MENU;
}
static void stColorUpdate(const View& v,const Snap& s){
  StrataGfx g;const auto acc=accentRGB(s.det);strata::header(g,strataData(v,s,gPv),acc);
  const char* labels[]={"Accent color","Radar colors","Back"};
  const char* vals[]={strata::colorNames[gStAccent],gStBandMatch?(gColSrc?"Saved band":"Detector"):"Accent",""};
  for(int i=0;i<3;i++)stListRow(g,i,labels[i],vals[i],acc);gxFlush();
}
static void stBrightness(lv_obj_t* scr,const r8::DetSettings& d){
  const int W=t4::width(),H=t4::height(); const auto acc=accentRGB(d);
  pageTitle(scr,"BRIGHTNESS",acc,W-32);Slot bv=slot(scr,16,72,W-32,70,acc);
  mBrightVal=bv.l;char b[10];snprintf(b,sizeof b,"%d%%",gBrightPct);slotText(bv,b,&font_mont_b56);
  mSlider=lv_slider_create(scr);lv_slider_set_range(mSlider,5,100);lv_slider_set_value(mSlider,gBrightPct,LV_ANIM_OFF);
  lv_obj_set_pos(mSlider,30,H/2);lv_obj_set_size(mSlider,W-60,28);
  lv_obj_set_style_bg_color(mSlider,C(acc),LV_PART_INDICATOR);
  lv_obj_add_event_cb(mSlider,sliderEvent,LV_EVENT_VALUE_CHANGED,nullptr);
  Tile t=tile(scr,8,H-70,W-16,60,"BACK",acc);onTap(t.btn,"Back",goPage,PG_MENU);
}
