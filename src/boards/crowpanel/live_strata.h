#pragma once
#include "../strata_layout.h"

namespace crowrender {
// The application supplies the existing strataData() result and, when
// appropriate, the existing alert presentation. No detector state is owned here.
class LiveStrata {
 bool initialized_=false;
 bool alert_=false;
public:
 void invalidate(){initialized_=false;}
 template<class Renderer>
 void render(Renderer& g,const strata::Data& data,unsigned accent,
             const strata::Warning* warning=nullptr){
  const bool alert=warning!=nullptr;
  g.beginFrame();
  if(!initialized_||alert!=alert_){
   g.reset();
   g.rect(0,0,320,240,strata::bg);
   initialized_=true;
   alert_=alert;
  }
  if(alert)strata::warning(g,data,*warning,accent,true,true);
  else strata::draw(g,data,accent,true,true);
  g.endFrame();
 }
};
}
