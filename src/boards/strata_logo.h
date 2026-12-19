// Reuse the project's existing compressed RGB565 logo library on both screens.
// Black background pixels become Strata's background; one decoded logo is cached.
#pragma once
#include <cstdlib>
#include <cstring>
#include "strata_layout.h"
#include "cyd/brands.h"
#include "cyd/custom_logo1.h"
#include "cyd/custom_logo2.h"
#ifdef ESP_PLATFORM
#include "rom/miniz.h"
#else
#include <zlib.h>
#endif
namespace strata {
struct Logo {const uint16_t* px;int w,h;};
inline Logo imageByIndex(int k){
 if(k<0||k>=BRAND_COUNT)return {nullptr,0,0};
 static int cached=-1;static uint16_t* buf=nullptr;
 const BrandImg& b=BRANDS[k];
 if(k==cached&&buf)return {buf,b.w,b.h};
 free(buf);cached=-1;const size_t n=(size_t)b.w*b.h*2;buf=(uint16_t*)malloc(n);
 if(!buf)return {nullptr,0,0};
 bool ok=false;
#ifdef ESP_PLATFORM
 auto* d=(tinfl_decompressor*)malloc(sizeof(tinfl_decompressor));
 if(d){tinfl_init(d);size_t in=b.zlen,out=n;
 ok=tinfl_decompress(d,b.z,&in,(mz_uint8*)buf,(mz_uint8*)buf,&out,TINFL_FLAG_PARSE_ZLIB_HEADER|TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF)==TINFL_STATUS_DONE&&out==n;
 free(d);}
#else
 uLongf out=n;ok=uncompress((Bytef*)buf,&out,b.z,b.zlen)==Z_OK&&out==n;
#endif
 if(!ok){free(buf);buf=nullptr;return {nullptr,0,0};}
 cached=k;return {buf,b.w,b.h};
}
inline Logo image(int make,int style){
 if(style==TEXT_ONLY)return {nullptr,0,0};
 if(style==CUSTOM_1||(style==MAKE_LOGO&&brand(make)==8))return {LOGO1_DATA,LOGO1_W,LOGO1_H};
 if(style==CUSTOM_2)return {LOGO2_DATA,LOGO2_W,LOGO2_H};
 int k=-1;for(int i=0;i<BRAND_COUNT;i++)if(!strcmp(BRANDS[i].name,brands[brand(make)])){k=i;break;}
 return imageByIndex(k);
}
inline uint16_t pixel(const Logo& l,int x,int y,int w,int h){
 uint16_t p=l.px[(y*l.h/h)*l.w+x*l.w/w];return p?p:((bg>>19&31)<<11)|((bg>>10&63)<<5)|(bg>>3&31);
}
inline void fit(const Logo& l,int& w,int& h){
 if(w*l.h>h*l.w)w=h*l.w/l.h;else h=w*l.h/l.w;
 if(w<1)w=1;
 if(h<1)h=1;
}
}
