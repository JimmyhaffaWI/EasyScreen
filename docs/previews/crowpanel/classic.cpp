// Host preview adapter: the firmware owns all Classic geometry and drawing order.
#include "../../../src/boards/crowpanel/classic_native.h"
#include <cassert>
#include <iomanip>
#include <iostream>
#include <string>
struct Painter {
    std::string keys[32];
    bool valid[32]{};
    void beginFrame() {}
    void endFrame() {}
    void reset() { for (auto& v : valid) v = false; }
    bool changed(int i, const char* key) {
        if (valid[i] && keys[i] == key) return false;
        keys[i] = key; valid[i] = true; return true;
    }
    void bounds(int x,int y,int w,int h) { assert(crownative::fits({x,y,w,h})); }
    void nativeRect(int x,int y,int w,int h,unsigned c) {
        bounds(x,y,w,h); std::cout<<"rect "<<x<<" "<<y<<" "<<w<<" "<<h<<" "<<c<<"\n";
    }
    void nativeFrame(int x,int y,int w,int h,unsigned c) {
        bounds(x,y,w,h); std::cout<<"frame "<<x<<" "<<y<<" "<<w<<" "<<h<<" "<<c<<"\n";
    }
    void nativeCircle(int x,int y,int r,unsigned c) {
        bounds(x-r,y-r,2*r+1,2*r+1); std::cout<<"circle "<<x<<" "<<y<<" "<<r<<" "<<c<<"\n";
    }
    void nativeTriangle(int x,int y,int a,int b,int c,int d,unsigned color) {
        bounds(x,y,1,1); bounds(a,b,1,1); bounds(c,d,1,1);
        std::cout<<"triangle "<<x<<" "<<y<<" "<<a<<" "<<b<<" "<<c<<" "<<d<<" "<<color<<"\n";
    }
    void nativeText(int x,int y,int w,int h,const char* s,unsigned c,int size,unsigned bg) {
        bounds(x,y,w,h); std::cout<<"text "<<x<<" "<<y<<" "<<w<<" "<<h<<" "<<c<<" "<<size<<" "<<bg<<" "<<std::quoted(s)<<"\n";
    }
    bool nativeLogo(int,int,int,int,int,int) { return false; }
};
int main(int argc,char** argv) {
    using namespace crowclassic;
    if (argc != 2) return 1;
    std::string scene = argv[1];
    Data d;
    std::strcpy(d.info,"64"); std::strcpy(d.unit,"MPH");
    std::strcpy(d.status,"R8W"); std::strcpy(d.detail,"13.8 V");
    d.bandColor=d.accent; d.scanning=true;
    std::strcpy(d.band,"CLEAR"); std::strcpy(d.state,"SCANNING");
    if (scene == "compass") {
        d.compass=true; d.heading=headingIndex("NW");
        std::strcpy(d.info,"NW"); std::strcpy(d.unit,"HEADING");
    } else if (scene == "alert" || scene == "multi-alert" || scene == "laser") {
        d.mode=Mode::Detector; d.scanning=false; d.bandColor=amber;
        d.actions=true; std::strcpy(d.mute,"MUTE"); d.state[0]=0;
        if (scene == "laser") {
            std::strcpy(d.band,"LASER"); std::strcpy(d.frequency,laserName(0));
            laserState(d.state,sizeof d.state,false,false,0,false);
        } else {
            d.meter=true; d.strength=6; d.direction='F';
            std::strcpy(d.band,"Ka"); std::strcpy(d.frequency,"34.700");
            std::strcpy(d.units,"GHz");
            if (scene == "multi-alert") {
                d.actions=false;
                std::strcpy(d.state,"2 RADAR"); std::strcpy(d.detail,"K 24.125");
            }
        }
    } else if (scene != "idle") return 2;
    Painter p; Live live; live.render(p,d,560);
}
