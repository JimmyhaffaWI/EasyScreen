#pragma once
struct StrataTft {
  bool changed(int i,const char* k){return chg(i,k);}
  void rect(int x,int y,int w,int h,unsigned c){tft.fillRect(x,y,w,h,u565(c));}
  void triangle(int x,int y,int a,int b,int c,int d,unsigned col){tft.fillTriangle(x,y,a,b,c,d,u565(col));}
  void dot(int x,int y,int r,unsigned c){tft.fillCircle(x,y,r,u565(c));}
  bool logo(int x,int y,int w,int h,int make,int style){
    auto l=strata::image(make,style);if(!l.px)return false;
    int dw=w,dh=h;strata::fit(l,dw,dh);x+=(w-dw)/2;y+=(h-dh)/2;
    uint16_t row[320];tft.setSwapBytes(true);
    for(int iy=0;iy<dh;iy++){for(int ix=0;ix<dw;ix++)row[ix]=strata::pixel(l,ix,iy,dw,dh);
#ifndef NO_TEXT_SPRITE
      if(gInStrip)gStrip.pushImage(x,y+iy,dw,1,row);else
#endif
      tft.pushImage(x,y+iy,dw,1,row);
    }tft.setSwapBytes(false);return true;
  }
  void textBg(int x,int y,int w,int h,const char* s,unsigned c,int size,unsigned back){
    static const Fnt* const big[]={&FB24x2,&FB32,&FB24,&FB18,&FB12,&FB9};
    textBox(x,y,w,h,s,u565(c),size==2?big:size==1?L_BIG:L_SM,size==2?6:size==1?4:3,MC_DATUM,u565(back));
  }
  void rowText(int x,int y,int w,int h,const char* s,unsigned c,int size){textBox(x,y,w,h,s,u565(c),size?L_BIG:L_SM,size?4:3,ML_DATUM,u565(strata::bg));}
  void text(int x,int y,int w,int h,const char* s,unsigned c,int size){textBg(x,y,w,h,s,c,size,strata::bg);}
};
static void strataIdle(const View& v,const Snap& s){
  auto d=strataData(v,s,gPv);
  StrataTft g;strata::draw(g,d,accentRGB(s.det));
  if(!nHits){hitAdd(272,0,48,32,A_MENU);hitAdd(0,32,320,174,A_STRATA);hitAdd(121,206,123,34,A_PIMARK);}
}

// Keep specialty alerts (cameras, laser/jammers and multi-threat lists) on the fully featured existing renderer.
static bool stSimple(const View& v,const Snap& s){
  return v.mode==M_ALERT&&s.alerts.alerts.size()==1&&r8::bandGroup(s.alerts.alerts[0].band)!=r8::BG_LASER;
}
static void strataWarning(const View& v,const Snap& s){
  const auto& a=s.alerts.alerts[0];
  const auto bg=r8::bandGroup(a.band);
  const auto acc=accentRGB(s.det);
  const bool locked=a.muteVal==3||a.muteVal==4;
  bool muted=muteObserve(a,false);
  if(gMutePend>=0){if((gMutePend==1)==muted||millis()-gMutePendMs>8000)gMutePend=-1;else muted=gMutePend==1;}
  strcpy(muteCmd,muted?"BTreqMUTE:0":"BTreqMUTE:1");
  std::string code=(!gV1Active&&(locked||r8::canLockOut(s.det,a.band)))?r8::lockoutCode(a.band,a.freqStr):std::string();
  if(!code.empty())snprintf(lockCmd,sizeof lockCmd,"BTreqMMEM:%d,%s",locked?0:1,code.c_str());else lockCmd[0]=0;
  strata::Warning w;
  if(a.hasFreq)snprintf(w.title,sizeof w.title,"%s  %.3f GHz",v.band.c_str(),a.freqGhz);
  else snprintf(w.title,sizeof w.title,"%s",v.band.c_str());
  w.dir=a.dir;w.strength=a.strength;w.color=locked?strata::grey:gStBandMatch?arrowRGB(s.det,bg,a.dir):acc;
  if(locked||muted)snprintf(w.note,sizeof w.note,"%s",locked?"LOCKED OUT":"MUTED");
  w.mute=gAlertBtns?(muted?"UNMUTE":"MUTE"):"";w.lock=gAlertBtns&&lockCmd[0]?(locked?"UNLOCK":"LOCK OUT"):"";
  auto d=strataData(v,s,gPv);piMarkText(gPv,d.pi,sizeof d.pi,gStPiMode!=strata::MINIMAL);
  if(gPv.link==1)piManualStatus(d.pi,sizeof d.pi,d.piColor);
  if(d.hint[0]&&!w.note[0])snprintf(w.note,sizeof w.note,"%s",d.hint);
  StrataTft g;strata::warning(g,d,w,acc);
  char k[16];snprintf(k,sizeof k,"%d%d%d",gAlertBtns,!!lockCmd[0],gPv.link==1);
  if(chg(9,k)||!nHits){hitClear();if(gAlertBtns){hitAdd(0,32,320,170,A_MUTEANY);hitAdd(0,203,lockCmd[0]?160:320,37,A_MUTE);if(lockCmd[0])hitAdd(160,203,160,37,A_LOCK);}
    hitAdd(272,0,48,32,A_MENU);if(gPv.link==1)hitAdd(216,183,104,19,A_PIMARK);}
}
