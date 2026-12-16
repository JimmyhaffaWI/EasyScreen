#include "../src/boards/strata_logo.h"
#include <cassert>
#include <cstdio>
int main(){for(int i=1;i<strata::MAKE_COUNT;i++){auto x=strata::image(i,strata::MAKE_LOGO);assert(x.px&&x.w&&x.h);int w=100,h=70;strata::fit(x,w,h);assert(w<=100&&h<=70&&w>0&&h>0);for(int a=0;a<w;a++)for(int b=0;b<h;b++)(void)strata::pixel(x,a,b,w,h);}assert(!strata::image(2,strata::TEXT_ONLY).px);assert(strata::image(2,strata::CUSTOM_1).px&&strata::image(2,strata::CUSTOM_2).px);puts("All 31 make logos decoded; both custom logos and text mode passed");}
