// Nexus dashboard, using native LVGL and the existing common menu and alerts.
#pragma once
static struct NexusIdle { Slot metric,unit,radarName,radarState,voltageName,voltage,bt,phone; } NX;
static void nxBuildIdle(lv_obj_t* scr,const r8::DetSettings& d) {
  NX=NexusIdle();
  const auto l=nexus::layout(t4::width(),t4::height());
  const uint32_t acc=accentRGB(d),white=nexus::style::textColor,grey=nexus::style::mutedColor;
  for(int i=0;i<=48;i++){const auto p=nexus::ringPoint(l.gauge,i);int r=nexus::ringDot(l.gauge);box(scr,p.x-r,p.y-r,2*r,2*r,acc,LV_RADIUS_CIRCLE);}
  box(scr,l.rule.x,l.rule.y,l.rule.w,l.rule.h,acc);
  auto mk=[&](nexus::Rect r,uint32_t c){return slot(scr,r.x,r.y,r.w,r.h,c);};
  auto half=[](nexus::Rect r,int i){return nexus::Rect{r.x+6,r.y+6+i*(r.h-12)/2,r.w-12,(r.h-12)/2};};
  const nexus::Rect sides[]={l.side1,l.side2};
  for(const auto r:sides){
    auto* body=box(scr,r.x,r.y,r.w,r.h,nexus::style::panelColor,nexus::style::panelRadius);
    lv_obj_set_style_border_width(body,nexus::style::panelBorder,0);lv_obj_set_style_border_color(body,C(acc),0);
  }
  NX.metric=mk(l.metric,white);NX.unit=mk(l.unit,acc);
  NX.radarName=mk(half(l.side1,0),white);NX.radarState=mk(half(l.side1,1),grey);
  NX.voltageName=mk(half(l.side2,0),white);NX.voltage=mk(half(l.side2,1),grey);
  NX.bt=mk(l.bt,grey);NX.phone=mk(l.phone,grey);
  Tile settings=tile(scr,l.settings.x,l.settings.y,l.settings.w,l.settings.h,"SETTINGS",acc,&font_mont_b32,false);
  onTap(settings.btn,"settings",goPage,PG_MENU);
}
static void nxUpdateIdle(const View& v,const Snap& s) {
  const uint32_t green=nexus::style::connectedColor,amber=nexus::style::waitingColor,grey=nexus::style::mutedColor;
  const bool fresh=v.connected&&v.mode!=M_NODATA&&v.mode!=M_SEARCH;
  const auto state=nexus::link(v.linkOn,v.connected,fresh);const bool pairing=pairingActive()&&!::gShot,phone=gPhone>0||::gShot;
  const int left=gV1Active?(int)r8::LD_VOLTAGE:s.det.leftDisplay;
  char metric[20]="--",volt[20]="--",heading[20]="";
  const char* unit=s.det.kmh?"KM/H":"MPH";
  if(left==r8::LD_VOLTAGE)unit="VOLTS";else if(left==r8::LD_COMPASS)unit="HEADING";else if(left==r8::LD_ALTITUDE)unit=s.det.kmh?"M":"FT";
  if(state==nexus::Link::Connected){
    if(left==r8::LD_VOLTAGE&&s.tel.hasVoltage)snprintf(metric,sizeof metric,"%.1f",s.tel.voltage);
    else if(left==r8::LD_COMPASS&&s.tel.hasHeading)strlcpy(metric,s.tel.heading.c_str(),sizeof metric);
    else if(left==r8::LD_ALTITUDE&&s.tel.hasAltitude)snprintf(metric,sizeof metric,"%d",s.det.kmh?(int)lroundf(s.tel.altitude*0.3048f):s.tel.altitude);
    else if((left==r8::LD_SPEED||left==r8::LD_SPEED_COMPASS)&&r8::speedAvailable(s.tel.hasSpeed, s.det))snprintf(metric,sizeof metric,"%d",r8::displaySpeed(s.tel.speed, s.det));
    if(s.tel.hasVoltage)snprintf(volt,sizeof volt,"%.1f V",s.tel.voltage);
    if(left==r8::LD_SPEED_COMPASS&&s.tel.hasHeading)strlcpy(heading,s.tel.heading.c_str(),sizeof heading);
  }
  slotText(NX.metric,metric,&font_mont_b100);slotText(NX.unit,unit,&font_mont_b32);
  slotText(NX.radarName,"RADAR",&font_mont_b32);
  const char* label=nexus::radar(state),*bt=nexus::bluetooth(state);
#if DEMO_MODE
  if(!::gShot){label="DEMO";bt="BT DEMO";}
#endif
  slotText(NX.radarState,label,&lv_font_montserrat_24);setColor(NX.radarState.l,state==nexus::Link::Connected?green:amber);
  slotText(NX.voltageName,heading[0]?"VOLTAGE / HEADING":"VOLTAGE",&lv_font_montserrat_24);
  char b[48];snprintf(b,sizeof b,"%s%s%s",volt,heading[0]?" / ":"",heading);
  slotText(NX.voltage,b,&font_mont_b32);
  slotText(NX.bt,bt,&lv_font_montserrat_20);setColor(NX.bt.l,v.connected?green:amber);
  char pm[12]; piMarkText(gPv, pm, sizeof pm);
  slotText(NX.phone,!pairing && pm[0] ? pm : nexus::phone(pairing,phone),&lv_font_montserrat_20);setColor(NX.phone.l,!pairing && pm[0] ? (gPv.link == 2 ? 0xFF3B30 : gPv.down ? 0xFFB000 : 0x8FB6FF) : pairing?amber:phone?green:grey);
}
