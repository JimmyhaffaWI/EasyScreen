// Monolith idle / connection dashboard. Included by cyd_ui.h inside namespace ui.
// Existing alert and configuration screens retain their established behavior.
#pragma once
static void monolithIdle(const View& v, const Snap& s) {
  const monolith::Layout l = monolith::layout(320, 240);
  const uint16_t accent = u565(accentRGB(s.det)), ivory = u565(0xF4EFE3), grey = u565(0xADB1B5), line = u565(0x55595D);
  const bool fresh = v.connected && v.mode != M_NODATA && v.mode != M_SEARCH;
  const monolith::Link state = monolith::link(v.linkOn, v.connected, fresh);
  const bool pairing = pairingActive() && !::gShot;
  const bool phone = gPhone > 0 || ::gShot;
  char metric[16] = "--";
  const bool volts = gV1Active || s.det.leftDisplay == r8::LD_VOLTAGE;
  const char* unit = volts ? "VOLTS" : s.det.kmh ? "KM/H" : "MPH";
  if (state == monolith::READY) {
    if (volts && s.tel.hasVoltage) snprintf(metric,sizeof metric,"%.1f",s.tel.voltage);
    else if (!volts && s.tel.hasSpeed) snprintf(metric,sizeof metric,"%d",s.det.kmh ? (int)lroundf(s.tel.speed * 1.609344f) : s.tel.speed);
  }
  auto fill = [&](monolith::Rect r, uint16_t c) { tft.fillRect(r.x,r.y,r.w,r.h,c); };
  auto txt = [&](monolith::Rect r, const char* str, uint16_t c, const Fnt* const* fonts, int n) { textBox(r.x,r.y,r.w,r.h,str,c,fonts,n); };
  char key[16]; snprintf(key,sizeof key,"%u",(unsigned)accent);
  if (chg(1,key)) {
    fill(l.divider,line); fill(l.rule1,line); fill(l.rule2,line);
    txt(l.head,"MONOLITH",grey,L_SM,3);
    tile(l.settings.x,l.settings.y,l.settings.w,l.settings.h,accent);
    drawT("SETTINGS",l.settings.x+l.settings.w/2,l.settings.y+l.settings.h/2,MC_DATUM,ivory,FB9);
    hitClear(); hitAdd(l.settings.x,l.settings.y,l.settings.w,l.settings.h,A_MENU);
  }
  char mk[40]; snprintf(mk,sizeof mk,"%s|%s|%u",metric,unit,(unsigned)accent);
  if (chg(2,mk)) {
    const Fnt big = {nullptr,6,1};
    const Fnt* const opts[] = {&FB24x2,&big,&FB32,&FB24,&FB18,&F2};
    txt(l.metric,metric,ivory,opts,6);
    txt(l.unit,unit,accent,L_SM,3);
  }
  char sk[24]; snprintf(sk,sizeof sk,"%d|%u",(int)state,(unsigned)accent);
  if (chg(3,sk)) {
    txt(l.status,monolith::title(state),ivory,L_MID,3);
    txt(l.detail,monolith::detail(state),grey,L_TINY,3);
    const int gap=3, width=(l.gauge.w-2*gap)/3;
    for (int i=0;i<3;i++) tft.fillRoundRect(l.gauge.x+i*(width+gap),l.gauge.y,width,l.gauge.h,2,i<monolith::completed(state)?accent:line);
    txt(l.display,"DISPLAY OK",accent,L_TINY,3);
    txt(l.data,state==monolith::READY?"DATA OK":"NO DATA",state==monolith::READY?accent:grey,L_TINY,3);
  }
  char pm[12]; piMarkText(gPv, pm, sizeof pm);
  char pk[48]; snprintf(pk,sizeof pk,"%d|%d|%u|%s|%u",(int)pairing,(int)phone,(unsigned)accent,pm,(unsigned)piMarkCol());
  if (chg(4,pk)) txt(l.phone,!pairing && pm[0] ? pm : monolith::phone(pairing,phone),!pairing && pm[0] ? piMarkCol() : (pairing||phone)?accent:grey,L_TINY,3);
}
