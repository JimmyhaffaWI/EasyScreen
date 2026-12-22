// t4s3_pi.h - a Pi box alert (spotter_link.h piView) full screen on the T4-S3, while your detector is quiet. Laid out like a
// laser alert: POLICE (blue) or CAMERA (purple) where the band goes, the Pi's tag ("Body cam", "Router + Ka") where the
// laser gun's name goes, "APPROACHING" when it is getting stronger fast, the 8 strength bars in its colour, and two buttons:
// POLICE (the Pi records a police observation) and NOT POLICE (quiet, and the Pi counts it against the device). A tap anywhere
// else mutes (quiet until the Pi stops sending it). No direction: the Spotter can't tell front from rear. Under a radar alert the status line says "+POLICE".
// One LVGL screen for every look (the look's own accent colour on the buttons). Included by t4s3_ui.h inside namespace ui.
#pragma once

static const uint32_t PI_POL = 0x2F7BFF, PI_POLL = 0x8FB6FF, PI_CAM = 0xB066FF, PI_CAML = 0xC9A3FF;
static uint32_t piRGB(char k) { return k == 'C' ? PI_CAM : PI_POL; }
static uint32_t piLightRGB(char k) { return k == 'C' ? PI_CAML : PI_POLL; }

struct PiUi {
  Status st;
  Slot word, tag, appr;
  lv_obj_t* seg[8] = {};
  lv_obj_t* btn[2] = {};
  lv_obj_t* lbl[2] = {};
  char lastKey[48] = "";
} PU;

static void piTapMute(intptr_t) { piMute(gPv); }          // the screen goes back to idle at once: that is the feedback
static void piTapLock(intptr_t) { piLockOut(gPv); }
static void piTapPolice(intptr_t) { piManualMark(gPv); }

static void piBuild(lv_obj_t* scr, const r8::DetSettings& d) {
  PU = PiUi();
  const int W = t4::width(), H = t4::height();
  const bool por = t4::portrait();
  const uint32_t acc = accentRGB(d);
  onTap(scr, "screen (mute Pi alert)", piTapMute);
  PU.st = statusMake(scr, W - 24);
  const int top = TOPBAR_H + 4;
  const int btnH = por ? 80 : 72, btnY = H - btnH - 8;
  const int barH = por ? 44 : 36, barY = btnY - 20 - barH;
  const int room = barY - 12 - top;                        // word, tag and APPROACHING share what is left
  const int wordH = room * 46 / 100, tagH = room * 34 / 100, apprH = room - wordH - tagH;
  PU.word = slot(scr, 12, top, W - 24, wordH, PI_POL);
  PU.tag = slot(scr, 12, top + wordH, W - 24, tagH, 0xFFB000);
  PU.appr = slot(scr, 12, top + wordH + tagH, W - 24, apprH, PI_POLL);
  const int gap = 8, sw = (W - 24 - 7 * gap) / 8;
  for (int i = 0; i < 8; i++) PU.seg[i] = box(scr, 12 + i * (sw + gap), barY, sw, barH, COL_UNLIT, 6);
  const int bw = (W - 36) / 2;
  static const char* const T[2] = {"POLICE", "NOT POLICE"};
  for (int i = 0; i < 2; i++) {
    lv_obj_t* b = lv_btn_create(scr);
    lv_obj_set_pos(b, 12 + i * (bw + 12), btnY);
    lv_obj_set_size(b, bw, btnH);
    lv_obj_set_style_radius(b, 18, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_border_width(b, 3, 0);
    lv_obj_set_style_border_color(b, C(acc), 0);
    lv_obj_set_style_bg_color(b, C(0x262626), 0);
    PU.lbl[i] = label(b, &font_mont_b32, COL_TEXT, "");
    fitText(PU.lbl[i], T[i], bw - 44, btnH - 16, &font_mont_b32);
    lv_obj_center(PU.lbl[i]);
    onTap(b, T[i], i ? piTapLock : piTapPolice);
    PU.btn[i] = b;
  }
}

static void piUpdate(const View& v, const Snap& s) {
  (void)s;
  statusUpdate(PU.st, v);
  const PiView& pv = gPv;
  const char* police = piPoliceLabel();
  if (strcmp(lv_label_get_text(PU.lbl[0]), police)) lv_label_set_text(PU.lbl[0], police);
  char key[48]; snprintf(key, sizeof key, "%c|%s|%d|%d", pv.kind, pv.tag, (int)pv.str, (int)pv.appr);
  if (!strcmp(key, PU.lastKey)) return;
  strlcpy(PU.lastKey, key, sizeof PU.lastKey);
  const uint32_t c = piRGB(pv.kind);
  slotText(PU.word, piKindWord(pv.kind), &font_mont_b56);
  setColor(PU.word.l, c);
  slotText(PU.tag, pv.tag, &font_mont_b48);
  slotText(PU.appr, pv.appr ? "APPROACHING" : "", &lv_font_montserrat_24);
  setColor(PU.appr.l, piLightRGB(pv.kind));
  for (int i = 0; i < 8; i++) setBg(PU.seg[i], i < pv.str ? dim(c, 60 + i * 5) : COL_UNLIT);
}
