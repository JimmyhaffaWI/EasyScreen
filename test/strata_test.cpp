#include "../src/boards/strata_layout.h"
#include <cassert>
#include "../src/boards/crowpanel/strata_geometry.h"
#include <cstdio>
#include <string>
#include "../src/core/uniden_settings.h"

// Host stubs for the real, shared Strata telemetry-to-render adapter used by
// CYD, T4-S3 and CrowPanel. No BLE, hardware or Pi connection is needed.
static bool gShot = false;
namespace speed_adapter_test {
enum { M_SEARCH, M_NODATA, M_IDLE };
struct View { bool connected = true, linkOn = true; int mode = M_IDLE; };
struct PiView { int link = 0; bool down = false, on = false; unsigned hints = 0; const char* hint = ""; };
struct Snapshot { r8::Telemetry tel; r8::DetSettings det; };
static int gStrataPanel = strata::SPEED, gStrataBrand = 0, gStrataLogo = 0, gPhone = 0;
static int gStPiMode = strata::STANDARD, gStrataZone = 0;
static bool gStrata12h = false;
static const char* gStrataModel = "R8";
static void piMarkText(const PiView&, char* out, size_t n) { if (n) out[0] = 0; }
static void piManualStatus(char*, size_t, unsigned&) {}
static void strlcpy(char* dst, const char* src, size_t n) { snprintf(dst, n, "%s", src); }
#include "../src/boards/strata_data.h"
static void run() {
  View v; Snapshot s; PiView pv;
  assert(r8::parseTelemetry("12.1&0&W,62,193,C&0&12&D&D", s.tel));
  std::string settings(70, '\xff'); settings[r8::S_SPEED_UNIT] = 1;
  r8::beginSpeedSession(s.det, true); r8::applySettingsForSession(s.det, r8::parseSettings1(settings));
  auto d = strataData(v, s, pv); assert(d.speedValid && d.kmh && d.speed == 62);
  assert(strata::segments(d.speed, d.speedValid, d.kmh) == 5);
  settings[r8::S_SPEED_UNIT] = 0; r8::applySettingsForSession(s.det, r8::parseSettings1(settings));
  d = strataData(v, s, pv); assert(d.speedValid && !d.kmh && d.speed == 62);
  settings[r8::S_SPEED_UNIT] = 1; r8::beginSpeedSession(s.det, false); r8::applySettingsForSession(s.det, r8::parseSettings1(settings));
  d = strataData(v, s, pv); assert(d.speedValid && d.kmh && d.speed == 100); // other models
  s.det.speedUsesDetectorUnit = true; s.det.speedUnitKnown = false;
  d = strataData(v, s, pv); assert(!d.speedValid);
  s.det.speedUnitKnown = true; s.tel.hasSpeed = false;
  d = strataData(v, s, pv); assert(!d.speedValid);
  s.tel.hasSpeed = true; v.mode = M_NODATA;
  d = strataData(v, s, pv); assert(!d.speedValid && !d.fresh);
}
} // namespace speed_adapter_test
struct Sink {
  bool changed(int,const char*){return true;}
  void rect(int x,int y,int w,int h,unsigned){assert(x>=0&&y>=0&&w>0&&h>0&&x+w<=320&&y+h<=240);}
  void dot(int x,int y,int r,unsigned){assert(x-r>=0&&x+r<320&&y-r>=0&&y+r<240);}
  void triangle(int x,int y,int a,int b,int c,int d,unsigned){assert(x>=0&&x<320&&y>=0&&y<240&&a>=0&&a<320&&b>=0&&b<240&&c>=0&&c<320&&d>=0&&d<240);}
  bool logo(int x,int y,int w,int h,int,int style){rect(x,y,w,h,0);return style!=strata::TEXT_ONLY;}
  void textBg(int x,int y,int w,int h,const char* s,unsigned c,int size,unsigned){text(x,y,w,h,s,c,size);}
  void rowText(int x,int y,int w,int h,const char* s,unsigned c,int size){text(x,y,w,h,s,c,size);}
  void text(int x,int y,int w,int h,const char* s,unsigned,int){rect(x,y,w,h,0);assert(s&&strlen(s)<64);}
};
// Mirror the firmware's 24-entry dirty-key cache and count operations in the
// central display region separately from live footer/status updates.
struct DirtySink : Sink {
  std::string keys[24];
  int center=0, clears=0, logos=0, texts=0, triangles=0, footer=0;
  bool changed(int i,const char* k){assert(i>=0&&i<24&&strlen(k)<96);if(keys[i]==k)return false;keys[i]=k;return true;}
  void zero(){center=clears=logos=texts=triangles=footer=0;}
  void reset(){for(auto& k:keys)k.clear();zero();}
  void rect(int x,int y,int w,int h,unsigned c){Sink::rect(x,y,w,h,c);if(y>=32&&y<206){center++;if(x==0&&y==32&&w==320&&h==174)clears++;}else if(y>=206)footer++;}
  void dot(int x,int y,int r,unsigned c){Sink::dot(x,y,r,c);if(y>=32&&y<206)center++;else if(y>=206)footer++;}
  void triangle(int x,int y,int a,int b,int c,int d,unsigned col){Sink::triangle(x,y,a,b,c,d,col);if(y>=32&&y<206){center++;triangles++;}}
  bool logo(int x,int y,int w,int h,int make,int style){logos++;center++;return Sink::logo(x,y,w,h,make,style);}
  void text(int x,int y,int w,int h,const char* s,unsigned c,int size){Sink::text(x,y,w,h,s,c,size);if(y>=32&&y<206){center++;texts++;}else if(y>=206)footer++;}
};
static void dirtyTests(){
  DirtySink g;
  strata::Data d;d.brand=4;d.speedValid=true;d.speed=40;d.heading=1;
  strcpy(d.model,"Vehicle");
  for(int p=0;p<strata::PANEL_COUNT;p++){
    g.reset();d.panel=p;d.speed=40;d.heading=1;d.phone=false;d.gps=false;
    strata::draw(g,d,strata::lime);assert(g.clears==1);
    g.zero();strata::draw(g,d,strata::lime);assert(g.center==0&&g.footer==0);
    // A 1 MPH change in the same arc segment changes only the speed text.
    g.zero();d.speed=41;strata::draw(g,d,strata::lime);assert(g.clears==0&&g.logos==0);
    if(p==strata::SPEED)assert(g.center==1&&g.texts==1&&g.triangles==0);
    else assert(g.center==0);
    g.zero();d.heading=2;strata::draw(g,d,strata::lime);assert(g.clears==0&&g.logos==0&&g.footer>0);
    if(p==strata::COMPASS||p==strata::BRAND_COMPASS||p==strata::BRAND_HEADING)assert(g.texts>0);
    else assert(g.center==0);
    g.zero();d.phone=true;strata::draw(g,d,strata::lime);assert(g.clears==0&&g.logos==0);
    if(p==strata::BRAND_LINKS)assert(g.center==2&&g.texts==1);
    else assert(g.center==0);
    g.zero();d.gps=true;d.voltageValid=true;d.voltage+=0.2f;strata::draw(g,d,strata::lime);assert(g.center==0&&g.footer>0);
    g.zero();d.heading=-1;strata::draw(g,d,strata::lime);assert(g.clears==0&&g.logos==0);
    g.zero();d.heading=0;strata::draw(g,d,strata::lime);assert(g.clears==0&&g.logos==0);
    g.reset();strata::draw(g,d,strata::lime);assert(g.clears==1); // return from warning/menu
  }
  g.zero();d.panel=strata::BRAND_COMPASS;strata::draw(g,d,strata::lime);assert(g.clears==1&&g.logos==1);
  g.zero();d.brand=5;strata::draw(g,d,strata::lime);assert(g.clears==0&&g.logos==1);
  g.zero();strcpy(d.hint,"Pi status");strata::draw(g,d,strata::lime);assert(g.center==0&&g.footer>0);
  g.zero();d.hint[0]=0;strata::draw(g,d,strata::lime);assert(g.center==0&&g.footer>0);
}
// Track split-header render operations (unchanged labels must never be cleared).
struct HeaderSink : DirtySink {
  int headerRects=0, headerTexts=0, headerDots=0;
  void rect(int x,int y,int w,int h,unsigned c){DirtySink::rect(x,y,w,h,c);if(y<32)headerRects++;}
  void text(int x,int y,int w,int h,const char* s,unsigned c,int size){DirtySink::text(x,y,w,h,s,c,size);if(y<32)headerTexts++;}
  void dot(int x,int y,int r,unsigned c){DirtySink::dot(x,y,r,c);if(y<32)headerDots++;}
};
static void cydRefreshTests(){
  strata::IdleRefresh gate;
  assert(gate.allow(0,true,false));
  assert(!gate.allow(99,true,false));
  assert(gate.allow(100,true,false));
  assert(gate.allow(101,false,false)); // alert/menu bypass
  assert(gate.allow(102,false,false));
  assert(gate.allow(103,true,false)); // return to idle immediately
  assert(gate.allow(104,true,true)); // user panel and invalidation bypass
  assert(gate.allow(0xfffffff0u,true,true));
  assert(!gate.allow(0x10u,true,false));
  assert(gate.allow(0x60u,true,false));
  HeaderSink g;strata::Data d;d.panel=strata::BRAND_ONLY;
  strata::draw(g,d,strata::lime,true);
  assert(g.headerRects==5&&g.headerTexts==3&&g.headerDots==3);
  g.headerRects=g.headerTexts=g.headerDots=0;
  d.fresh=true;strata::draw(g,d,strata::lime,true); // radar remains disconnected
  assert(g.headerRects==0&&g.headerTexts==0&&g.headerDots==0);
  d.phone=true;strata::draw(g,d,strata::lime,true);
  assert(g.headerRects==0&&g.headerTexts==0&&g.headerDots==1);
  d.radar=true;strata::draw(g,d,strata::lime,true);
  assert(g.headerRects==0&&g.headerTexts==0&&g.headerDots==2);
  g.reset();g.headerRects=g.headerTexts=g.headerDots=0;
  strata::Warning w;strata::warning(g,d,w,strata::lime,true);
  assert(g.headerRects==5&&g.headerTexts==3&&g.headerDots==3);
}
int main(){
  // PI mark = POLICE tag: covers the drawn text (121..242 x 213..233), leaves panel cycling and the menu alone.
  assert(strata::piTagHit(121,213)&&strata::piTagHit(241,232)&&strata::piTagHit(204,223));
  assert(!strata::piTagHit(204,205)&&!strata::piTagHit(60,223)&&!strata::piTagHit(290,10));
  speed_adapter_test::run();
  cydRefreshTests();
  dirtyTests();
  assert(crowstrata::x(320)==480 && crowstrata::y(240)==320);
  for(int x=0;x<320;x++)for(int p=crowstrata::x(x);p<crowstrata::x(x+1);p++)assert(crowstrata::logicalX(p)==x);
  for(int y=0;y<240;y++)for(int p=crowstrata::y(y);p<crowstrata::y(y+1);p++)assert(crowstrata::logicalY(p)==y);
  assert(strata::panel(-1)==0&&strata::panel(99)==0);
  assert(strata::brand(-1)==0&&strata::brand(99)==0);
  assert(strata::heading("NW")==7&&strata::heading("")==-1);
  assert(strata::segments(0,true,false)==0);
  assert(strata::segments(64,false,false)==0);
  assert(strata::segments(120,true,false)==16);
  assert(strata::segments(200,true,true)==16);
  strata::Data d;strata::clockText(d,0);assert(!strcmp(d.clock,"--:--"));
  strata::clockText(d,1797417600);assert(strstr(d.date,"UTC"));
  time_t winter=0,summer=0;
  assert(strata::parseLocal("202612161230",2,winter));
  assert(strata::parseLocal("202607161230",2,summer));
  strata::Data w,su;
  strata::clockText(w,winter,2,true);strata::clockText(su,summer,2,false);
  assert(!strcmp(w.clock,"12:30 PM")&&strstr(w.date,"CST"));
  assert(!strcmp(su.clock,"12:30")&&strstr(su.date,"CDT"));
  strata::Data utc;strata::clockText(utc,winter);assert(!strcmp(utc.clock,"18:30"));
  assert(!strata::parseLocal("202602301200",2,winter));
  assert(!strata::parseLocal("202603080230",2,winter)); // nonexistent DST spring-forward time
  assert(!strata::parseLocal("202612162460",2,winter));
  assert(!strata::parseLocal("bad",2,winter));
  assert(strata::logoStyle(99)==strata::MAKE_LOGO);
  Sink s;
  for(int p=0;p<strata::PANEL_COUNT;p++){d.panel=p;for(int b=0;b<strata::MAKE_COUNT;b++){d.brand=b;for(int style=0;style<strata::LOGO_STYLE_COUNT;style++){d.logo=style;for(int h=-1;h<8;h++){d.heading=h;strata::draw(s,d,strata::lime);}}}}
  strcpy(d.pi,"+PI ?"); strata::draw(s,d,strata::lime);
  d.pi[0]=0;strata::draw(s,d,strata::lime);
  assert(strata::piMode(99)==strata::STANDARD&&strata::colorIndex(99)==0);
  assert(strata::contrast(strata::lime)==strata::bg);
  strata::Warning warn;strcpy(warn.title,"Ka 34.700 GHz");
  for(char dir:std::string("FRSN"))for(int level=0;level<=8;level++){warn.dir=dir;warn.strength=level;strata::warning(s,d,warn,strata::lime);}
  warn.lock="LOCK OUT";strcpy(warn.note,"MUTED");strata::warning(s,d,warn,strata::lime);
  for(int r=0;r<6;r++)strata::menuRow(s,r,"Settings","Value",strata::lime);
  puts("Strata layout tests passed");
}
