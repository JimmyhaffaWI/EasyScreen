#include "../../src/boards/crowpanel/strata_menu.h"
#include <cassert>
#include <initializer_list>
#include <cstring>
using namespace crowmenu;
static bool has(Rows m,Item item){
 for(int i=0;i<m.count;i++)if(m.items[i]==item)return true;
 return false;
}
int main(){
 using I=Item;
 // All-in-one build: Theme is the fifth Display row and opens one row per look.
 for(bool noInfo:{false,true}){
  auto d=rows(Display,false,false,true,false,false,noInfo,true);
  assert(has(d,I::Theme)&&d.count==(noInfo?4:5));
  assert(d.hit(160,rowY(d.count-1)+4)==I::Theme);
 }
 auto t=rows(Themes,false,false,true,false,false,false,true);
 assert(t.count==5&&t.items[0]==I::LookClassic&&t.items[4]==I::LookNexus&&parent(Themes)==Display);
 for(int i=0;i<t.count;i++)assert(t.hit(160,rowY(i)+4)==t.items[i]&&std::strlen(label(t.items[i]))>0);
 assert(!has(rows(Display,false,false,true),I::Theme));
 for(bool demo:{false,true})for(bool pi:{false,true}){
  for(int page:{Root,Display,Vehicle,Clock,Connections,System,Layouts}){
   auto m=rows(page,pi,demo);
   assert(m.count>0&&m.count<=capacity);
   for(int i=0;i<capacity;i++){
    assert(m.hit(160,rowY(i)+rowHeight/2)==(i<m.count?m.items[i]:I::None));
    assert(m.hit(160,rowY(i)+rowHeight)==I::None);
    assert(m.hit(rowLeft-1,rowY(i))==I::None);
    assert(m.hit(rowLeft+rowWidth,rowY(i))==I::None);
    if(i<m.count)assert(std::strlen(label(m.items[i]))>0);
   }
   assert(m.hit(270,10)==I::None);
   // Actual mapped touch target is 456 x 48 with an unused gap between rows.
   assert(rowWidth*480/320>=48 && rowHeight*320/240>=48);
   assert(rowY(m.count-1)+rowHeight<=240);
  }
  assert(has(rows(Root,pi,demo),I::AlertButtons));
  auto layouts=rows(Layouts,pi,demo);
  assert(layouts.count==4&&layouts.items[0]==I::LayoutNormal&&layouts.items[3]==I::LayoutHudFlip);
  assert(parent(Layouts)==Display);
  auto display=rows(Display,pi,demo);
  assert(has(display,I::Brightness)&&has(display,I::OpenVehicle)&&has(display,I::Layout)&&!has(display,I::PiIndicator));
  assert(display.count==5);
  assert(has(rows(Vehicle,pi,demo),I::LogoStyle));
  auto horizon=rows(Display,pi,demo,false,false,true);
  assert(has(horizon,I::Brightness)&&has(horizon,I::HorizonScene)&&has(horizon,I::PiStatus)==pi);
  assert(!has(horizon,I::InfoPanel)&&!has(horizon,I::OpenVehicle)&&has(horizon,I::Layout));
  assert(horizon.count==(pi?4:3));
  assert(!has(rows(System,pi,demo,false,false,true),I::PiIndicator)&&!has(rows(System,pi,demo,true),I::PiIndicator)&&!has(rows(System,pi,demo,false,true),I::PiIndicator));
  auto clock=rows(Clock,pi,demo);
  assert(has(clock,I::ClockFormat)&&has(clock,I::TimeZone)&&has(clock,I::SetClock)&&has(clock,I::RtcStatus));
  assert(!has(clock,I::Brightness)&&!has(clock,I::PiIndicator));
  auto conn=rows(Connections,pi,demo);
  assert(has(conn,I::SelectDetector)==!demo);
  assert(has(conn,I::PairPhone)&&has(conn,I::PairedPhones)&&has(conn,I::WifiSetup));
  auto system=rows(System,pi,demo);
  assert(has(system,I::SoftwareUpdate)&&has(system,I::Diagnostics)&&has(system,I::PiIndicator)==pi);
  assert(!has(system,I::PairedPhones));
  assert(parent(Vehicle)==Display&&parent(Display)==Root&&parent(Clock)==Root&&parent(Connections)==Root&&parent(System)==Root);
 }
}
