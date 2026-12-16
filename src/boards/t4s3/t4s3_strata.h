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
  void text(int a,int b,int w,int h,const char* s,unsigned c,int size){
    static const lv_font_t* const big[]={&font_mont_b100,&font_mont_b56,&font_mont_b48,&font_mont_b32,&lv_font_montserrat_24,&lv_font_montserrat_16};
    static const lv_font_t* const med[]={&font_mont_b48,&font_mont_b32,&lv_font_montserrat_24,&lv_font_montserrat_16};
    static const lv_font_t* const small[]={&lv_font_montserrat_28,&lv_font_montserrat_24,&lv_font_montserrat_20,&lv_font_montserrat_16};
    gxTextBox(x(a),y(b),x(a+w)-x(a),y(b+h)-y(b),s,c,size==2?big:size==1?med:small,size==2?6:4,GX_MC,strata::bg);
  }
};
static void stCycle(intptr_t){gStrataPanel=(gStrataPanel+1)%strata::PANEL_COUNT;prefs.putUChar("stpanel",gStrataPanel);}
static void stBuildIdle(lv_obj_t* scr,const r8::DetSettings&){
  gxNewScreen(scr);StrataGfx g;gxHit(g.x(272),0,g.x(48),g.y(32),goPage,PG_MENU,"menu");
  gxHit(0,g.y(32),gxW,g.y(174),stCycle,0,"home panel");
}
static void stUpdateIdle(const View& v,const Snap& s){
  StrataGfx g;strata::draw(g,strataData(v,s),accentRGB(s.det));gxFlush();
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
