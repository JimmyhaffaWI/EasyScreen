#pragma once
// Strata-only visual geometry. Included inside namespace strata after MAKE_COUNT.
// Maximum badge boxes in brand order. Board adapters preserve the image ratio.
// The compass column leaves room below the tape for one aligned model line.
struct BadgeSize { unsigned char w,h,compassW,compassH; };
static constexpr BadgeSize badges[]={
  {192,96,150,62}, // None
  {138,104,88,66}, // Acura
  {216,84,150,56}, // Audi
  {104,104,66,66}, // BMW
  {126,104,82,66}, // Buick
  {178,90,124,62}, // Cadillac
  {220,78,154,54}, // Chevrolet
  {240,60,184,42}, // Chrysler
  {248,40,198,32}, // Dodge
  {96,114,58,68}, // Ferrari
  {196,86,132,58}, // Ford
  {126,102,82,66}, // Honda
  {172,94,116,62}, // Hyundai
  {154,104,96,66}, // Infiniti
  {204,86,144,60}, // Jaguar
  {190,82,134,58}, // Jeep
  {212,60,152,44}, // Kia
  {110,110,68,68}, // Lamborghini
  {168,92,114,62}, // Land Rover
  {146,104,92,66}, // Lexus
  {64,124,36,68}, // Lincoln
  {134,104,84,66}, // Mazda
  {110,106,68,66}, // Mercedes-Benz
  {126,108,78,66}, // Mitsubishi
  {128,104,82,66}, // Nissan
  {94,112,56,68}, // Porsche
  {110,108,68,68}, // Ram
  {172,94,114,62}, // Subaru
  {116,108,72,66}, // Tesla
  {154,100,100,66}, // Toyota
  {106,106,66,66}, // Volkswagen
  {112,106,70,66}  // Volvo
};
static_assert(sizeof badges/sizeof badges[0]==MAKE_COUNT,"Update Strata badge sizes");

namespace style {
static constexpr int brandOnlyY=119, compassModelY=133, compassY=151, linksY=57, headingY=54;
static constexpr BadgeSize customBadge{210,104,144,64};
static constexpr int wordmarkFull=260, wordmarkCompass=198, wordmarkSmall=156;
static constexpr int modelX=12, modelY=172, modelW=296, modelH=24;
}

namespace style {
static constexpr int menuTop=33, menuHeight=34, menuWidth=320;
inline constexpr int menuY(int row){return menuTop+row*menuHeight;}
static constexpr int menuTitleX=12, menuTitleW=186, menuValueX=198, menuValueW=91;
static constexpr int menuTextY=1, menuTextH=31;
static constexpr int menuArrowX=298, menuArrowTipX=305, menuArrowTop=10, menuArrowMid=17, menuArrowBottom=24;
static constexpr int menuDividerX=5, menuDividerW=310;
}

namespace style {
static constexpr unsigned white=0xFFFFFF, grey=0x777F86, lime=0xB3FF18, bg=0x000000;
static constexpr unsigned accentPalette[]={lime,0x2A7FFF,0xFFB000,0x2FD35A,0xFF5FB4,0xA8A8A8,0xFF2A1E,0xFFFFFF,0xA35BFF,0x00D2E6};
}

namespace style {
// Alert arrow artwork only; direction and strength remain in the shared renderer.
template<class D> void alertArrows(D& g,unsigned f,unsigned r,unsigned s){
    g.triangle(20,117,55,82,90,117,f);g.rect(42,117,26,39,f);
    g.triangle(111,119,133,99,133,139,s);g.rect(133,110,18,18,s);
    g.triangle(209,119,187,99,187,139,s);g.rect(169,110,18,18,s);
    g.rect(252,82,26,39,r);g.triangle(230,121,300,121,265,156,r);
}
}

namespace style {
template<class D> void alertBanner(D& g,const char* title,unsigned color,unsigned ink){
  g.rect(4,39,312,36,color);g.textBg(8,39,304,36,title,ink,1,color);
}
template<class D> void alertMeter(D& g,bool visible,int lit,unsigned color){
  g.rect(0,160,320,23,bg);
  if(visible)for(int i=0;i<16;i++)g.rect(10+i*19,163,16,18,i<lit?color:grey);
}
}

namespace style {
template<class D> void alertNote(D& g,const char* note,const char* pi,unsigned piColor){
    g.rect(0,183,320,18,bg);
    if(note[0])g.text(4,183,pi[0]?208:312,18,note,white,0);
    if(pi[0])g.text(216,183,100,18,pi,piColor,0);
}
template<class D> void alertButtons(D& g,const char* mute,const char* lock){
    g.rect(0,202,320,38,bg);g.rect(5,202,310,1,white);
    if(lock[0]){g.rect(159,203,1,37,white);g.text(4,204,151,36,mute,white,1);g.text(165,204,151,36,lock,white,1);}
    else g.text(4,204,312,36,mute,white,1);
}
}

// Guard the normalized canvas and menu hit geometry against accidental overflow.
static_assert(style::menuY(0)>=0 && style::menuY(5)+style::menuHeight<=240,"Strata menu rows exceed canvas");
static_assert(style::menuTitleX+style::menuTitleW<=style::menuValueX,"Strata menu text columns overlap");
static_assert(style::menuValueX+style::menuValueW<=style::menuArrowX,"Strata menu value overlaps arrow");
static_assert(style::menuArrowTipX<style::menuWidth,"Strata menu arrow exceeds canvas");
static_assert(style::modelX+style::modelW<=320 && style::modelY+style::modelH<=206,"Strata model label exceeds panel");
