// Included in each UI namespace after existing application state is defined.
#pragma once
template<class S> static strata::Data strataData(const View& v,const S& s,const PiView& pv) {
  strata::Data d;
  d.panel=gStrataPanel;d.brand=gStrataBrand;d.logo=gStrataLogo;snprintf(d.model,sizeof d.model,"%s",gStrataModel);d.radar=v.connected;d.bt=v.linkOn;d.phone=gPhone>0||::gShot;
  d.fresh=v.connected&&v.mode!=M_NODATA&&v.mode!=M_SEARCH;
  d.kmh=s.det.kmh;
  if(d.fresh){
    d.speedValid=r8::speedAvailable(s.tel.hasSpeed, s.det);d.speed=r8::displaySpeed(s.tel.speed, s.det);
    d.heading=s.tel.hasHeading?strata::heading(s.tel.heading.c_str()):-1;
    d.gps=s.tel.gpsLocked;d.voltageValid=s.tel.hasVoltage;d.voltage=s.tel.voltage;
  }
  piMarkText(pv,d.pi,sizeof d.pi);
  if(gStPiMode==strata::DETAILED&&pv.link==1&&!pv.down&&pv.hints&&!pv.on){
    snprintf(d.hint,sizeof d.hint,"+PI %u %.10s",(unsigned)pv.hints,pv.hint);
  }
  d.piColor=pv.link==2?0xFF3B30:pv.down?0xFFB000:0x8FB6FF;
  if(pv.link==1) {
    char original[sizeof d.pi]; strlcpy(original,d.pi,sizeof original);
    piManualStatus(d.pi,sizeof d.pi,d.piColor);
    if(strcmp(original,d.pi))d.hint[0]=0;
  }
  strata::clockText(d,time(nullptr),gStrataZone,gStrata12h);
  return d;
}
