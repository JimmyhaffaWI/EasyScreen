#pragma once
#include "../../../src/boards/crowpanel/native_layout.h"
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
