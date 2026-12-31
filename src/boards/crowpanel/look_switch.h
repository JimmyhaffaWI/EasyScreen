#pragma once
// All-in-one CrowPanel build (CROWPANEL_ALL): remembers the look picked in Menu > Display > Theme, and passes every
// call to it when it is one of Classic, Redline, Scope, Valentine One, Nexus or Bane. Offers the same calls as a single own look, so the screen code
// treats it like one. Classic keeps its own Colors page in the screen code.
#include "classic_native.h"
#include "redline_native.h"
#include "scope_native.h"
#include "valentine_native.h"
#include "nexus_native.h"
#include "bane_native.h"

namespace crowswitch {
using crowclassic::Action;
using crowclassic::Data;

// Strata, Uniden and Horizon have their own screen code (board_ui_lvgl.h); this class only remembers that they are
// picked. Classic and the four own looks are drawn through it.
enum Look : int { Strata=0, Uniden, Classic, Horizon, Redline, Scope, Valentine, Nexus, Bane, COUNT };
static const char* const lookNames[COUNT]={"Strata","Uniden","Classic","Horizon","Redline","Scope","Valentine One","Nexus","Bane"};
// A saved number that is not a look (older or newer firmware) falls back to Strata.
inline int lookSaved(int stored,int count){return (stored>=0&&stored<count)?stored:0;}
// 0 Strata screens, 1 Classic data (Uniden, Classic and the own looks), 2 Horizon.
inline int lookFamily(int look){
 if(look==Strata)return 0;
 if(look==Horizon)return 2;
 return (look>0&&look<COUNT)?1:0;
}
// Uniden has no "no buttons" choice.
inline bool alertButtonsOn(int look,bool saved){return look==Uniden||saved;}

class Live {
 int look_=Strata;
public:
 crowclassic::Live classic;
 crowredline::Live redline;
 crowscope::Live scope;
 crowvalentine::Live valentine;
 crownexus::Live nexus;
 crowbane::Live bane;
 unsigned classicTint=0x2A7FFF;            // Classic's accent follows the detector; the screen code sets it
 unsigned menuTile=0x18232D,menuButton=0x26303A;
 int look()const{return look_;}
 bool isClassic()const{return look_==Classic;}
 bool hasInfoBox()const{return look_!=Scope&&look_!=Valentine&&look_!=Horizon;}
 // Runs `call` on the picked own look (named l); Classic has none of these, so it gets `other`.
 // (A macro because the firmware is built as C++11, which has no generic lambdas.)
#define CROW_OWN(call,other) switch(look_){ \
  case Redline:{auto& l=redline;return call;} case Scope:{auto& l=scope;return call;} \
  case Valentine:{auto& l=valentine;return call;} case Nexus:{auto& l=nexus;return call;} \
  case Bane:{auto& l=bane;return call;} default:return other;}
#define CROW_EACH(call) switch(look_){ \
  case Redline:{auto& l=redline;call;break;} case Scope:{auto& l=scope;call;break;} \
  case Valentine:{auto& l=valentine;call;break;} case Nexus:{auto& l=nexus;call;break;} \
  case Bane:{auto& l=bane;call;break;} default:break;}
private:
 unsigned tileColor()const{CROW_OWN(unsigned(l.menuTile),0x18232Du)}
 unsigned buttonColor()const{CROW_OWN(unsigned(l.menuButton),0x26303Au)}
public:
 void select(int v){
  look_=lookSaved(v,COUNT);
  menuTile=tileColor();menuButton=buttonColor();
  invalidate();
 }
 Action tap(const Data& d,int x,int y)const{
  if(isClassic())return classic.tap(d,x,y);
  CROW_OWN(l.tap(d,x,y),Action::None)
 }
 const char* title()const{CROW_OWN(l.title(),"CLASSIC COLORS")}
 const char* summary()const{CROW_OWN(l.summary(),"Classic")}
 unsigned accent()const{CROW_OWN(unsigned(l.accent()),classicTint)}
 int count()const{CROW_OWN(int(l.count()),0)}
 const char* name(int i)const{CROW_OWN(l.name(i),"")}
 int choices(int i,const char* const*& names)const{CROW_OWN(int(l.choices(i,names)),0)}
 int get(int i)const{CROW_OWN(int(l.get(i)),0)}
 void set(int i,int v){CROW_EACH(l.set(i,v))select(look_);}
 unsigned valueColor(int i)const{CROW_OWN(unsigned(l.valueColor(i)),0xFFFFFFu)}
 void reset(){CROW_EACH(l.reset())select(look_);}
 // Every look keeps its own saved settings, under the same names as its single-look build.
 template<class P> void load(P& p){redline.load(p);scope.load(p);valentine.load(p);nexus.load(p);bane.load(p);select(p.getUChar("cwlook",Strata));}
 template<class P> void save(P& p){CROW_EACH(l.save(p))}
 template<class P> void pick(P& p,int v){select(v);p.putUChar("cwlook",(uint8_t)look_);}
 void invalidate(){classic.invalidate();redline.invalidate();scope.invalidate();valentine.invalidate();nexus.invalidate();bane.invalidate();}
 template<class R> void render(R& g,const Data& d,uint32_t now){
  if(isClassic()){classic.render(g,d,now);return;}
  CROW_EACH(l.render(g,d,now))
 }
#undef CROW_OWN
#undef CROW_EACH
};
}
