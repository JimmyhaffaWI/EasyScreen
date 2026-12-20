// Host snapshots through the same LiveStrata renderer as CrowPanel firmware.
// Map logical primitives to physical pixels exactly as StrataLvgl does.
#include "../../../src/boards/crowpanel/live_strata.h"
#include "../../../src/boards/crowpanel/strata_geometry.h"
#include "native_painter.h"

struct StrataPainter : Painter {
    static int X(int x) { return crowstrata::x(x); }
    static int Y(int y) { return crowstrata::y(y); }
    void rect(int x,int y,int w,int h,unsigned c) {
        nativeRect(X(x),Y(y),X(x+w)-X(x),Y(y+h)-Y(y),c);
    }
    void triangle(int x,int y,int a,int b,int c,int d,unsigned color) {
        nativeTriangle(X(x),Y(y),X(a),Y(b),X(c),Y(d),color);
    }
    void dot(int x,int y,int r,unsigned c) {
        nativeCircle(X(x),Y(y),Y(r),c);
    }
    void textBg(int x,int y,int w,int h,const char* s,unsigned c,int tier,unsigned back) {
        nativeText(X(x),Y(y),X(x+w)-X(x),Y(y+h)-Y(y),s,c,tier,back);
    }
    void text(int x,int y,int w,int h,const char* s,unsigned c,int tier) {
        textBg(x,y,w,h,s,c,tier,strata::bg);
    }
    // Selected scenes use Strata's source-drawn Dodge wordmark, not raster logos.
    bool logo(int,int,int,int,int,int style) {
        assert(style==strata::TEXT_ONLY);
        return false;
    }
};

int main(int argc,char** argv) {
    if(argc!=2) return 1;
    const std::string scene=argv[1];
    strata::Data d;
    d.speedValid=d.fresh=d.radar=d.phone=d.bt=d.gps=d.voltageValid=true;
    d.speed=64; d.heading=strata::heading("NW"); d.voltage=13.8f;
    strata::Warning warning;
    const strata::Warning* alert=nullptr;
    if(scene=="compass") d.panel=strata::COMPASS;
    else if(scene=="brand") {
        d.panel=strata::BRAND_COMPASS; d.brand=8; d.logo=strata::MAKE_LOGO;
        std::strcpy(d.model,"DURANGO R/T");
    } else if(scene=="clock") {
        d.panel=strata::CLOCK;
        std::strcpy(d.clock,"10:24 AM"); std::strcpy(d.date,"Sun, Dec 20 CST");
    } else if(scene=="alert" || scene=="laser") {
        alert=&warning;
        if(scene=="alert") {
            std::strcpy(warning.title,"Ka  34.700 GHz");
            warning.dir='F'; warning.strength=6;
        } else {
            warning.color=0xFF3B30; warning.bar=false; warning.mute="";
            std::strcpy(warning.title,"LASER"); std::strcpy(warning.note,"LASER DETECTED");
        }
    } else if(scene!="idle") return 2;
    StrataPainter painter;
    crowrender::LiveStrata live;
    live.render(painter,d,strata::lime,alert);
}
