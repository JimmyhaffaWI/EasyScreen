#pragma once
// Strata uses its existing 320x240 design grid mapped to the native
// 480x320 panel. Use the same visible row table for drawing and tapping.
namespace crowmenu {
enum Page : int { Root=0, Clock=1, Vehicle=4, Connections=5, System=9, Display=17, Layouts=23, Themes=24, Themes2=25 };
enum class Item {
 None, OpenDisplay, OpenClock, OpenConnections, OpenSystem, AlertButtons,
 Brightness, Layout, InfoPanel, Accent, OpenVehicle, PiIndicator,
 VehicleMake, VehicleModel, LogoStyle, ClockFormat, TimeZone, SetClock, RtcStatus,
 RadarLink, SelectDetector, PairPhone, PairedPhones, WifiSetup,
 SoftwareUpdate, Diagnostics, ScanBar, HorizonScene, PiStatus,
 LayoutNormal, LayoutFlip, LayoutHud, LayoutHudFlip, // keep together, in LY_ order
 Theme, LookStrata, LookUniden, LookClassic, LookHorizon, LookRedline, LookScope, LookValentine, LookNexus, LookBane, // look_switch.h order
 MoreThemes
};
constexpr int rowLeft=8,rowWidth=304,rowTop=36,rowStep=40,rowHeight=36,capacity=5;
constexpr int rowY(int i){return rowTop+i*rowStep;}
inline int parent(int page){return page==Themes2?Themes:page==Vehicle||page==Layouts||page==Themes?Display:Root;}
inline const char* title(int page){
 switch(page){
  case Display:return "DISPLAY";
  case Vehicle:return "VEHICLE BRANDING";
  case Layouts:return "SCREEN LAYOUT";
  case Themes:return "THEME";
  case Themes2:return "MORE THEMES";
  case Clock:return "CLOCK";
  case Connections:return "CONNECTIONS";
  case System:return "SYSTEM";
  default:return "SETTINGS";
 }
}
struct Rows {
 Item items[capacity];
 int count;
 void add(Item i){if(count<capacity)items[count++]=i;}
 Item hit(int x,int y)const{
  if(x<rowLeft||x>=rowLeft+rowWidth||y<rowTop)return Item::None;
  const int i=(y-rowTop)/rowStep;
  return i<count&&(y-rowTop)%rowStep<rowHeight?items[i]:Item::None;
 }
};
inline Rows rows(int page,bool piConnected,bool demo,bool classic=false,bool uniden=false,bool horizon=false,bool scope=false,bool themes=false){
 Rows r{};
 using I=Item;
 switch(page){
  case Root:
   r.add(I::OpenDisplay);r.add(I::OpenClock);r.add(I::OpenConnections);
   if(!uniden)r.add(I::AlertButtons);
   r.add(I::OpenSystem);break;
  case Display:
   if(horizon){r.add(I::Brightness);r.add(I::HorizonScene);r.add(I::Layout);if(piConnected)r.add(I::PiStatus);if(themes)r.add(I::Theme);break;}
   r.add(I::Brightness);if(!scope)r.add(I::InfoPanel);r.add(I::Accent);
   r.add(I::Layout);
   // With a theme switcher the page is full, so the look's own extra row moves to System.
   if(themes)r.add(I::Theme);
   else if(uniden)r.add(I::ScanBar);
   else if(!classic)r.add(I::OpenVehicle);
   break;
  case Layouts:
   r.add(I::LayoutNormal);r.add(I::LayoutFlip);r.add(I::LayoutHud);r.add(I::LayoutHudFlip);break;
  case Themes:
   r.add(I::LookStrata);r.add(I::LookUniden);r.add(I::LookClassic);r.add(I::LookHorizon);r.add(I::MoreThemes);break;
  case Themes2:
   r.add(I::LookRedline);r.add(I::LookScope);r.add(I::LookValentine);r.add(I::LookNexus);r.add(I::LookBane);break;
  case Vehicle:
   r.add(I::VehicleMake);r.add(I::VehicleModel);r.add(I::LogoStyle);break;
  case Clock:
   r.add(I::ClockFormat);r.add(I::TimeZone);r.add(I::SetClock);r.add(I::RtcStatus);break;
  case Connections:
   r.add(I::RadarLink);
   if(!demo)r.add(I::SelectDetector);
   r.add(I::PairPhone);r.add(I::PairedPhones);r.add(I::WifiSetup);break;
  case System:
   r.add(I::SoftwareUpdate);r.add(I::Diagnostics);
   // Strata's Display page is full, so its Pi indicator setting lives here.
   if(piConnected&&!classic&&!uniden&&!horizon)r.add(I::PiIndicator);
   if(themes&&uniden)r.add(I::ScanBar);
   if(themes&&!classic&&!uniden&&!horizon)r.add(I::OpenVehicle);
   break;
 }
 return r;
}
inline const char* label(Item i){
 using I=Item;
 switch(i){
  case I::OpenDisplay:return "Display";
  case I::OpenClock:return "Clock";
  case I::OpenConnections:return "Connections";
  case I::OpenSystem:return "System";
  case I::AlertButtons:return "Alert buttons";
  case I::Brightness:return "Brightness";
  case I::ScanBar:return "Scanning bar";
  case I::HorizonScene:return "Landscape scene";
  case I::PiStatus:return "Pi connection";
  case I::Layout:return "Screen layout";
  case I::LayoutNormal:return "Normal";
  case I::LayoutFlip:return "Flip";
  case I::LayoutHud:return "HUD";
  case I::LayoutHudFlip:return "HUD flip";
  case I::Theme:return "Theme";
  case I::LookStrata:return "Strata";
  case I::LookUniden:return "Uniden";
  case I::LookClassic:return "Classic";
  case I::LookHorizon:return "Horizon";
  case I::MoreThemes:return "More themes";
  case I::LookRedline:return "Redline";
  case I::LookScope:return "Scope";
  case I::LookValentine:return "Valentine One";
  case I::LookNexus:return "Nexus";
  case I::LookBane:return "Bane";
  case I::InfoPanel:return "Information panel";
  case I::Accent:return "Color settings";
  case I::OpenVehicle:return "Vehicle branding";
  case I::PiIndicator:return "Pi indicator";
  case I::VehicleMake:return "Vehicle make";
  case I::VehicleModel:return "Vehicle model";
  case I::LogoStyle:return "Logo style";
  case I::ClockFormat:return "Clock format";
  case I::TimeZone:return "Time zone";
  case I::SetClock:return "Set local clock";
  case I::RtcStatus:return "RTC clock";
  case I::RadarLink:return "Radar link";
  case I::SelectDetector:return "Select detector";
  case I::PairPhone:return "Pair phone";
  case I::PairedPhones:return "Paired phones";
  case I::WifiSetup:return "Wi-Fi setup";
  case I::SoftwareUpdate:return "Software update";
  case I::Diagnostics:return "Diagnostics";
  default:return "";
 }
}
} // namespace crowmenu

