// Included in each UI namespace after existing application state is defined.
#pragma once
template<class S> static strata::Data strataData(const View& v,const S& s) {
  strata::Data d;
  d.panel=gStrataPanel;d.brand=gStrataBrand;d.logo=gStrataLogo;snprintf(d.model,sizeof d.model,"%s",gStrataModel);d.radar=v.connected;d.bt=v.linkOn;d.phone=gPhone>0||::gShot;
  d.fresh=v.connected&&v.mode!=M_NODATA&&v.mode!=M_SEARCH;
  d.kmh=s.det.kmh;
  if(d.fresh){
    d.speedValid=s.tel.hasSpeed;d.speed=d.kmh?(int)lroundf(s.tel.speed*1.609344f):s.tel.speed;
    d.heading=s.tel.hasHeading?strata::heading(s.tel.heading.c_str()):-1;
    d.gps=s.tel.gpsLocked;d.voltageValid=s.tel.hasVoltage;d.voltage=s.tel.voltage;
  }
  const PiView pv=piView();
  piMarkText(pv,d.pi,sizeof d.pi);
  d.piColor=pv.link==2?0xFF3B30:pv.down?0xFFB000:0x8FB6FF;
  strata::clockText(d,time(nullptr),gStrataZone,gStrata12h);
  return d;
}
