// Included inside the UI namespace after telemetry and alert helpers.
#pragma once
static crowhorizon::Data makeHorizonData(const View& v,const LiveSnapshot& s,const PiView& pv,int primary,bool multi){
 using namespace crowhorizon;
 Data d; d.scene=horizonScene;
 const auto& t=s.tel;
 const bool fresh=v.connected&&v.mode!=M_NODATA&&v.mode!=M_SEARCH;
 d.linked=fresh;d.phoneLinked=gPhone>0||::gShot;
 d.gpsActive=fresh&&t.gpsLocked;
 snprintf(d.unit,sizeof d.unit,"%s",s.det.kmh?"KM/H":"MPH");
 if(fresh&&r8::speedAvailable(t.hasSpeed, s.det))snprintf(d.speed,sizeof d.speed,"%d",r8::displaySpeed(t.speed, s.det));
 if(fresh&&t.hasHeading)snprintf(d.heading,sizeof d.heading,"%s",t.heading.c_str());
 if(fresh&&t.hasVoltage)snprintf(d.voltage,sizeof d.voltage,"%.1f V",t.voltage);
 strata::Data clock;strata::clockText(clock,time(nullptr),gStrataZone,gStrata12h);
 snprintf(d.clock,sizeof d.clock,"%s",clock.clock);
 snprintf(d.detector,sizeof d.detector,"%s",gModelTxt[0]?gModelTxt:"--");
 snprintf(d.detectorState,sizeof d.detectorState,"%s",!v.linkOn?"Off":!v.connected?"Searching":!fresh?"No data":"Connected");
 snprintf(d.phone,sizeof d.phone,"%s",pairingActive()?"Pairing":d.phoneLinked?"Phone":"None");
 snprintf(d.phoneState,sizeof d.phoneState,"%s",d.phoneLinked?"Connected":"Not linked");
 snprintf(d.gps,sizeof d.gps,"%s",d.gpsActive?"FIX":"NO FIX");
 snprintf(d.status,sizeof d.status,"%s",!v.linkOn?"Radar link off":!v.connected?"Looking for detector":!fresh?"Waiting for data":"Monitoring");
 if(fresh){
  const char* sens=gEscActive?esc::sensNameFor(gEscSens,gEscCobra):gV1Active||ds1Now()?"LINKED":r8::CITY_NAMES[s.det.cityMode&3];
  snprintf(d.sensitivity,sizeof d.sensitivity,"%s",sens?sens:"LINKED");
 }
 d.multi=multi;d.piAvailable=piUsable(pv.link,pv.down);
 d.piPolice=pv.kind=='P'&&pv.on;
 if(d.piAvailable){
  if(d.piPolice&&v.mode!=M_ALERT&&v.mode!=M_CAM)snprintf(d.piStatus,sizeof d.piStatus,"POLICE");
  else piMarkText(pv,d.piStatus,sizeof d.piStatus);
  piManualStatus(d.piStatus,sizeof d.piStatus,d.piColor);
 }
 if(v.mode==M_ALERT){
  d.mode=crowhorizon::Mode::Radar;
  if(primary<0){snprintf(d.band,sizeof d.band,"ALERT");d.meter=false;return d;}
  const auto& a=s.alerts.alerts[primary];
  const bool laser=r8::bandGroup(a.band)==r8::BG_LASER;
  d.mode=laser?crowhorizon::Mode::Laser:crowhorizon::Mode::Radar;d.meter=!laser;d.direction=a.dir;d.strength=a.strength;
  snprintf(d.title,sizeof d.title,"%s",laser?"LASER ALERT":"RADAR ALERT");
  snprintf(d.band,sizeof d.band,"%s",r8::alertLabel(a).c_str());
  if(a.hasFreq)snprintf(d.detail,sizeof d.detail,"%.3f GHz",a.freqGhz);
  else if(laser)snprintf(d.detail,sizeof d.detail,"%s",r8::laserRateText(a).c_str());
  d.locked=a.muteVal==3||a.muteVal==4||escAlertLocked(a);d.muted=muteObserve(a,false);
  if(mutePending>=0){if((mutePending==1)==d.muted||millis()-mutePendingMs>8000)mutePending=-1;else d.muted=mutePending==1;}
  if(multi){
   snprintf(d.secondary,sizeof d.secondary,"%u RADAR%s",(unsigned)s.alerts.alerts.size(),pv.link==1&&pv.on?" + PI":" ALERTS");
   for(size_t i=0;i<s.alerts.alerts.size();i++)if((int)i!=primary){
    const auto& other=s.alerts.alerts[i];const size_t used=strlen(d.secondary);
    if(other.hasFreq)snprintf(d.secondary+used,sizeof d.secondary-used," | %s %.3f",r8::alertLabel(other,true).c_str(),other.freqGhz);
    else snprintf(d.secondary+used,sizeof d.secondary-used," | %s",r8::alertLabel(other,true).c_str());
    break;
   }
  }else if(gAlertBtns&&!laser){
   d.actions=true;snprintf(d.mute,sizeof d.mute,"%s",d.muted?"UNMUTE":"MUTE");
   if(escLockButton(a)||(!gV1Active&&!gEscActive&&(d.locked||r8::canLockOut(s.det,a.band))&&!r8::lockoutCode(a.band,a.freqStr).empty()))
    snprintf(d.lock,sizeof d.lock,"%s",d.locked?"UNLOCK":"LOCK OUT");
  }
 }else if(v.mode==M_CAM){
  d.mode=crowhorizon::Mode::Camera;d.meter=false;
  snprintf(d.title,sizeof d.title,"CAMERA ALERT");snprintf(d.band,sizeof d.band,"%s",r8::camLabel(v.camKind).c_str());
  if(v.camDist>=0)snprintf(d.detail,sizeof d.detail,"%d FT",v.camDist);
  if(gAlertBtns){d.actions=true;snprintf(d.mute,sizeof d.mute,"MUTE");}
 }else if(pv.link==1&&pv.on){
  d.mode=crowhorizon::Mode::Pi;d.strength=pv.str;
  snprintf(d.title,sizeof d.title,"PI ALERT");
  snprintf(d.band,sizeof d.band,"%s",piKindWord(pv.kind));
  snprintf(d.detail,sizeof d.detail,"%s%s",pv.tag,pv.appr?" - APPROACHING":"");
  if(gAlertBtns){d.actions=true;snprintf(d.mute,sizeof d.mute,"%s",piPoliceLabel());snprintf(d.lock,sizeof d.lock,"NOT POLICE");}
 }
 return d;
}
