#pragma once
struct StrataGfx {
  int x(int v){return v*gxW/320;}
  int y(int v){return v*gxH/240;}
  bool changed(int i,const char* k){return gxChg(i,k);}
  void rect(int a,int b,int w,int h,unsigned c){gxFillRect(x(a),y(b),x(a+w)-x(a),y(b+h)-y(b),c);}
  void triangle(int a,int b,int c,int d,int e,int f,unsigned col){gxTriangle(x(a),y(b),x(c),y(d),x(e),y(f),col);}
  void dot(int a,int b,int r,unsigned c){gxCircle(x(a),y(b),x(r),c);}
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
static void stSettings(lv_obj_t* scr,const r8::DetSettings& d){
  const int W=t4::width(),H=t4::height();const uint32_t acc=accentRGB(d);
  pageTitle(scr,"HOME PANEL",acc,W-32);
  const int margin=8,w=(W-24)/2,h=(H-72)/6;
  for(int i=0;i<strata::PANEL_COUNT;i++){
    Tile t=tile(scr,margin+(i%2)*(w+8),64+(i/2)*h,w,h-5,strata::panels[i],acc,&lv_font_montserrat_20,false);
    onTap(t.btn,"home panel",stPickPanel,i);if(i==gStrataPanel)lv_obj_set_style_bg_color(t.btn,C(0x27321B),0);
  }
  Tile model=tile(scr,16+w,64+3*h,w,h-5,"Model name",acc,&lv_font_montserrat_20,false);onTap(model.btn,"model name",stModel);
  Slot name=slot(scr,8,64+4*h,W-16,h-5,acc);slotText(name,strata::brands[gStrataBrand],&font_mont_b32);
  Tile prev=tile(scr,8,64+5*h,w/2,h-5,"PREV",acc,&lv_font_montserrat_20,false);onTap(prev.btn,"previous brand",stPickBrand,-1);
  Tile next=tile(scr,12+w/2,64+5*h,w/2,h-5,"NEXT",acc,&lv_font_montserrat_20,false);onTap(next.btn,"next brand",stPickBrand,1);
  Tile back=tile(scr,16+w,64+5*h,w,h-5,"BACK",acc,&lv_font_montserrat_20,false);onTap(back.btn,"back",goPage,PG_MENU);
}
