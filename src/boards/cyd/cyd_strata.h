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
  void text(int x,int y,int w,int h,const char* s,unsigned c,int size){
    static const Fnt* const big[]={&FB24x2,&FB32,&FB24,&FB18,&FB12,&FB9};
    textBox(x,y,w,h,s,u565(c),size==2?big:size==1?L_BIG:L_SM,size==2?6:size==1?4:3,MC_DATUM,u565(strata::bg));
  }
};
static void strataIdle(const View& v,const Snap& s){
  auto d=strataData(v,s);
  StrataTft g;strata::draw(g,d,accentRGB(s.det));
  if(!nHits){hitAdd(272,0,48,32,A_MENU);hitAdd(0,32,320,174,A_STRATA);}
}
