// Native LVGL Monolith idle / connection dashboard.
// Existing menu, diagnostics and alert controls remain the common UI.
#pragma once
static struct MonolithIdle {
  Slot metric, unit, status, detail, display, data, phone;
  lv_obj_t* bars[3];
} MI;
static void mnBuildIdle(lv_obj_t* scr, const r8::DetSettings& d) {
  MI = MonolithIdle();
  const monolith::Layout l=monolith::layout(t4::width(),t4::height());
  const uint32_t acc=accentRGB(d), ivory=0xF4EFE3, grey=0xADB1B5, line=0x55595D;
  auto mk=[&](monolith::Rect r,uint32_t c) { return slot(scr,r.x,r.y,r.w,r.h,c); };
  auto rule=[&](monolith::Rect r) { box(scr,r.x,r.y,r.w,r.h,line); };
  rule(l.divider); rule(l.rule1); rule(l.rule2);
  Slot head=mk(l.head,grey); slotText(head,"MONOLITH",&lv_font_montserrat_24);
  MI.metric=mk(l.metric,ivory); MI.unit=mk(l.unit,acc);
  MI.status=mk(l.status,ivory); MI.detail=mk(l.detail,grey);
  MI.display=mk(l.display,acc); MI.data=mk(l.data,grey); MI.phone=mk(l.phone,grey);
  const int gap=6, width=(l.gauge.w-2*gap)/3;
  for(int i=0;i<3;i++) MI.bars[i]=box(scr,l.gauge.x+i*(width+gap),l.gauge.y,width,l.gauge.h,line,3);
  Tile menu=tile(scr,l.settings.x,l.settings.y,l.settings.w,l.settings.h,"SETTINGS",acc,&font_mont_b32,false);
  onTap(menu.btn,"settings",goPage,PG_MENU);
}
static void mnUpdateIdle(const View& v, const Snap& s) {
  const uint32_t acc=accentRGB(s.det), grey=0xADB1B5, line=0x55595D;
  const bool fresh=v.connected && v.mode!=M_NODATA && v.mode!=M_SEARCH;
  const monolith::Link state=monolith::link(v.linkOn,v.connected,fresh);
  const bool pairing=pairingActive() && !::gShot, phone=gPhone>0 || ::gShot;
  char metric[16]="--";
  const bool volts=gV1Active || s.det.leftDisplay==r8::LD_VOLTAGE;
  if(state==monolith::READY) {
    if(volts && s.tel.hasVoltage) snprintf(metric,sizeof metric,"%.1f",s.tel.voltage);
    else if(!volts && s.tel.hasSpeed) snprintf(metric,sizeof metric,"%d",s.det.kmh?(int)lroundf(s.tel.speed*1.609344f):s.tel.speed);
  }
  slotText(MI.metric,metric,&font_mont_b100);
  slotText(MI.unit,volts?"VOLTS":s.det.kmh?"KM/H":"MPH",&font_mont_b32);
  slotText(MI.status,monolith::title(state),&font_mont_b32);
  slotText(MI.detail,monolith::detail(state),&lv_font_montserrat_20);
  slotText(MI.display,"DISPLAY OK",&lv_font_montserrat_20);
  slotText(MI.data,state==monolith::READY?"DATA OK":"NO DATA",&lv_font_montserrat_20);
  char pm[12]; piMarkText(gPv, pm, sizeof pm);
  slotText(MI.phone,!pairing && pm[0] ? pm : monolith::phone(pairing,phone),&lv_font_montserrat_20);
  setColor(MI.data.l,state==monolith::READY?acc:grey);
  setColor(MI.phone.l,!pairing && pm[0] ? (gPv.link == 2 ? 0xFF3B30 : gPv.down ? 0xFFB000 : 0x8FB6FF) : (pairing||phone)?acc:grey);
  for(int i=0;i<3;i++) setBg(MI.bars[i],i<monolith::completed(state)?acc:line);
}
