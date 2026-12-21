// Nexus idle dashboard. Uses the existing CYD settings and reported telemetry.
#pragma once
static void nexusIdle(const View& v,const Snap& s) {
  const auto l=nexus::layout(320,240);
  const uint16_t acc=u565(accentRGB(s.det)),white=u565(nexus::style::textColor),grey=u565(nexus::style::mutedColor),green=u565(nexus::style::connectedColor),amber=u565(nexus::style::waitingColor);
  const bool fresh=v.connected && v.mode!=M_NODATA && v.mode!=M_SEARCH;
  const auto state=nexus::link(v.linkOn,v.connected,fresh);
  const bool pairing=pairingActive()&&!::gShot, phone=gPhone>0||::gShot;
  int left=gInfoMatch?s.det.leftDisplay:gInfo==IB_VOLT?r8::LD_VOLTAGE:gInfo==IB_COMPASS?r8::LD_COMPASS:r8::LD_SPEED;
  if(gV1Active) left=r8::LD_VOLTAGE;
  char metric[20]="--",volt[20]="--",heading[20]="";
  const char* unit=s.det.kmh?"KM/H":"MPH";
  if(left==r8::LD_VOLTAGE) unit="VOLTS";
  else if(left==r8::LD_COMPASS) unit="HEADING";
  else if(left==r8::LD_ALTITUDE) unit=s.det.kmh?"M":"FT";
  if(state==nexus::Link::Connected) {
    if(left==r8::LD_VOLTAGE && s.tel.hasVoltage) snprintf(metric,sizeof metric,"%.1f",s.tel.voltage);
    else if(left==r8::LD_COMPASS && s.tel.hasHeading) strlcpy(metric,s.tel.heading.c_str(),sizeof metric);
    else if(left==r8::LD_ALTITUDE && s.tel.hasAltitude) snprintf(metric,sizeof metric,"%d",s.det.kmh?(int)lroundf(s.tel.altitude*0.3048f):s.tel.altitude);
    else if((left==r8::LD_SPEED||left==r8::LD_SPEED_COMPASS)&&r8::speedAvailable(s.tel.hasSpeed, s.det)) snprintf(metric,sizeof metric,"%d",r8::displaySpeed(s.tel.speed, s.det));
    if(s.tel.hasVoltage) snprintf(volt,sizeof volt,"%.1f V",s.tel.voltage);
    if(left==r8::LD_SPEED_COMPASS&&s.tel.hasHeading) strlcpy(heading,s.tel.heading.c_str(),sizeof heading);
  }
  auto txt=[&](nexus::Rect r,const char* st,uint16_t c,const Fnt* const* fs,int n){textBox(r.x,r.y,r.w,r.h,st,c,fs,n);};
  auto half=[](nexus::Rect r,int i){return nexus::Rect{r.x+4,r.y+4+i*(r.h-8)/2,r.w-8,(r.h-8)/2};};
  char k[64];snprintf(k,sizeof k,"%u",(unsigned)acc);
  auto ring=[&]{for(int i=0;i<=48;i++){auto p=nexus::ringPoint(l.gauge,i);tft.fillCircle(p.x,p.y,nexus::ringDot(l.gauge),acc);}};
  if(chg(1,k)) {
    ring();
    tft.fillRect(l.rule.x,l.rule.y,l.rule.w,l.rule.h,acc);
    tile(l.side1.x,l.side1.y,l.side1.w,l.side1.h,acc);
    tile(l.side2.x,l.side2.y,l.side2.w,l.side2.h,acc);
    tile(l.settings.x,l.settings.y,l.settings.w,l.settings.h,acc);
    drawT("SETTINGS",l.settings.x+l.settings.w/2,l.settings.y+l.settings.h/2,MC_DATUM,white,FB12);
    hitClear();hitAdd(l.settings.x,l.settings.y,l.settings.w,l.settings.h,A_MENU);
  }
  // Menu > Info Box: a logo or car brand takes the middle of the gauge instead of the reading
  const bool logo=!gInfoMatch && gInfo>=IB_LOGO1 && !gV1Active;
  if(logo) snprintf(k,sizeof k,"logo|%d",gInfo); else snprintf(k,sizeof k,"%s|%s|%u",metric,unit,(unsigned)acc);
  if(chg(2,k)){
    static int8_t wasLogo=-1;                       // switching between logo and reading: clear the inside of the ring
    const int cx=l.gauge.x+l.gauge.w/2,cy=l.gauge.y+l.gauge.h/2;
    const int in=nexus::minimum(l.gauge.w,l.gauge.h)/2-2*nexus::ringDot(l.gauge)-3;   // just inside the ring of dots
    if(wasLogo!=(int8_t)logo||logo) tft.fillCircle(cx,cy,in,K_BLACK);
    wasLogo=logo;
    if(logo){ drawLogoAt(gInfo,cx,cy); ring(); }   // a big logo can reach the ring: the dots stay on top
    else {
      const Fnt big={nullptr,6,1};const Fnt* const fonts[]={&FB24x2,&big,&FB32,&FB24,&FB18,&F2};
      txt(l.metric,metric,white,fonts,6);txt(l.unit,unit,acc,L_SM,3);
    }
  }
  // Preserve the compass/voltage info-box reading; both need live telemetry.
  snprintf(k,sizeof k,"%d|%u",(int)state,(unsigned)acc);
  if(chg(3,k)){
    txt(half(l.side1,0),"RADAR",white,L_SM,3);
    const char* label=nexus::radar(state);
#if DEMO_MODE
    if(!::gShot)label="DEMO";
#endif
    txt(half(l.side1,1),label,state==nexus::Link::Connected?green:amber,L_TINY,3);
  }
  snprintf(k,sizeof k,"%s|%s|%u",volt,heading,(unsigned)acc);
  if(chg(4,k)){
    txt(half(l.side2,0),heading[0]?"VOLTAGE / HEADING":"VOLTAGE",white,L_TINY,3);
    char b[48];snprintf(b,sizeof b,"%s%s%s",volt,heading[0]?" / ":"",heading);
    txt(half(l.side2,1),b,grey,L_SM,3);
  }
  char pm[12]; piMarkText(gPv, pm, sizeof pm);
  snprintf(k,sizeof k,"%d|%d|%d|%s|%u",(int)state,(int)pairing,(int)phone,pm,(unsigned)piMarkCol());
  if(chg(5,k)){
    const char* bt=nexus::bluetooth(state);
#if DEMO_MODE
    if(!::gShot)bt="BT DEMO";
#endif
    txt(l.bt,bt,(v.connected?green:amber),L_TINY,3);
    txt(l.phone,!pairing && pm[0] ? pm : nexus::phone(pairing,phone),!pairing && pm[0] ? piMarkCol() : pairing?amber:phone?green:grey,L_TINY,3);
  }
}
