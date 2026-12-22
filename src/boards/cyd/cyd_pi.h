// cyd_pi.h - a Pi box alert (spotter_link.h piView) full screen, in each look, while your detector is quiet. Laid out
// like that look's laser alert: POLICE (blue) or CAMERA (purple) where the band goes, the Pi's tag ("Body cam",
// "Router + Ka") where the laser gun's name goes, the strength bars, and the look's own buttons: MUTE and NOT POLICE
// (their taps go to the Pi alert, see piHitsRemap). No direction: the Spotter can't tell front from rear.
// Under a radar alert the looks show the Pi alert as a row or a line instead (in their own alert screens).
// Included by cyd_ui.h after the looks; one piScreen per build.
#pragma once

static void piButtonsDone() { piHitsRemap(); }

#if CYD_CLASSIC
static void piScreen(const View& v, const Snap& s) {
  const uint16_t acc = u565(accentRGB(s.det));
  const PiView& pv = gPv;
  const uint16_t c = piCol(pv.kind);
  if (gAlertBtns != btnsOn) { btnsOn = gAlertBtns; ck[7][0] = 0; }
  if (chg(1, "div")) tft.drawFastHLine(0, 192, 320, K_UNLIT);
  ccInfoBox(v, s, true, acc);
  if (chg(3, "noarrow")) ccArrow(false, 'N', 0);
  if (chg(15, "pipanel")) { tft.fillRect(160, 4, 160, 154, K_BLACK); for (int i = 16; i < 21; i++) ck[i][0] = 0; ck[9][0] = 0; }
  char key[64];
  snprintf(key, sizeof key, "%c", pv.kind);
  if (chg(16, key)) { static const CFo LO[] = {CF4x2, CF4}; ccNum(piKindWord(pv.kind), 164, 6, 160, 4, 160, 54, 152, c, LO, 2, TL_DATUM); }
  if (chg(17, pv.appr ? "appr" : "")) { static const CFo SO[] = {CF2, CF1}; ccNum(pv.appr ? "APPROACHING" : "", 164, 60, 160, 58, 160, 20, 152, piLight(pv.kind), SO, 2, TL_DATUM); }
  if (chg(19, pv.tag)) { static const CFo GO[] = {CF4, CF2, CF1}; ccNum(pv.tag, 164, 103, 160, 78, 160, 50, 152, CC_AMBER, GO, 3, TL_DATUM); }
  snprintf(key, sizeof key, "%d|%u", pv.str, (unsigned)c);
  if (chg(8, key)) {
    tft.fillRect(158, 158, 162, 32, K_BLACK);
    for (int i = 0; i < 8; i++) ccPara(162 + i * 18, 162, 16, 24, 6, i < pv.str ? c : K_UNLIT);
  }
  ccBtnLayout = gAlertBtns ? 2 : 0;
#if DEMO_MODE
  if (!::gShot) ccMenuBtn(acc);
#endif
  ccStrip(v, true);
  snprintf(key, sizeof key, "pi|%d|%s", (int)gAlertBtns, piPoliceLabel());
  if (chg(7, key)) { ccButtons(true, piPoliceLabel(), "NOT POLICE", true, CC_AMBER); piButtonsDone(); }
}

#elif CYD_REDLINE
static void piScreen(const View& v, const Snap& s) {
  const uint16_t acc = u565(accentRGB(s.det));
  const PiView& pv = gPv;
  const uint16_t c = piCol(pv.kind);
  if (gAlertBtns != btnsOn) { btnsOn = gAlertBtns; ck[7][0] = 0; }
  char key[64];
  snprintf(key, sizeof key, "N|%d", (int)rlHasArrows());
  if (chg(2, key)) rlArrows('N', rlHasArrows(), rlC(0));
  rlStatusRow(v, acc);
  rlPanel();
  rlInfoBox(v, s, rlC(1), rlC(5));
  snprintf(key, sizeof key, "pi%c", pv.kind);
  if (chg(5, key)) rlNumber(pv.kind == 'C' ? "CAM" : "POLICE", "", K_WHITE, dim565(c, 40));   // the box the frequency uses
  if (chg(3, key)) rlBadge(pv.kind == 'C' ? "C" : "P", c, K_WHITE);
  snprintf(key, sizeof key, "%d|%u", pv.str, (unsigned)c);
  if (chg(6, key)) rlBars(pv.str, c, dim565(c, 20));
  char st[40]; snprintf(st, sizeof st, "%s%s", pv.tag, pv.appr ? "  -  APPROACHING" : "");
  if (chg(8, st)) rlStatus(st, K_GREY);
  snprintf(key, sizeof key, "pi|%u|%d|%s", (unsigned)acc, (int)gAlertBtns, piPoliceLabel());
  if (chg(7, key)) { rlButtons(true, true, piPoliceLabel(), "NOT POLICE", acc, false); piButtonsDone(); }
}

#elif CYD_SCOPE
static void piScreen(const View& v, const Snap& s) {
  const ScCol p = scCol();
  const PiView& pv = gPv;
  const uint16_t c = piCol(pv.kind);
  if (gAlertBtns != btnsOn) { btnsOn = gAlertBtns; ck[7][0] = 0; }
  scScreen(p);
  scSpeed(v, s, p);
  scCompass(v, s, p);
  gScNb = 0;                                                     // one blip, on the left rim side: no direction from the Pi
  { const int st = pv.str < 1 ? 1 : pv.str > 8 ? 8 : pv.str; int x, y; scPt(270, 16 + (8 - st) * 11, x, y); gScBl[gScNb++] = {(int16_t)x, (int16_t)y, c, true}; }
  scScope(p, false);
  scText(4, 38, 14, pv.appr ? "CLOSER" : "ALERT", piLight(pv.kind), SC_TINY, 1, p);
  scText(5, 54, 34, pv.kind == 'C' ? "CAM" : "POL", piLight(pv.kind), SC_BIG, 3, p);
  char t1[16], t2[16] = "PI BOX";                               // the tag, split at " + " to fit the narrow panel
  strlcpy(t1, pv.tag, sizeof t1);
  if (char* plus = strstr(t1, " + ")) { snprintf(t2, sizeof t2, "+ %s", plus + 3); *plus = 0; }
  scText(6, 90, 16, t1, K_WHITE, SC_MID, 2, p);
  scBars(pv.str, c, p);
  scText(8, 201, 14, t2, strcmp(t2, "PI BOX") ? K_WHITE : p.mid, SC_TINY, 1, p);
  scCorner("", p.bg, p);
  scBottom(true, "NOT POL", A_LOCK, "", false, p, piPoliceLabel());   // buttons: POLICE, NOT POLICE; tap the scope: mute
  piButtonsDone();
}

#elif CYD_HORIZON
// Horizon: the alert panel in blue (police) or purple (camera), the Pi's tag under it, the bars; MUTE and NOT POLICE.
static void piScreen(const View& v, const Snap& s) {
  const PiView& pv = gPv;
  if (gAlertBtns != btnsOn) { btnsOn = gAlertBtns; ck[7][0] = 0; }
  const uint32_t acc = pv.kind == 'C' ? 0xB066FF : 0x5B95FF, panel = pv.kind == 'C' ? 0x221A30 : 0x18203A, disc = pv.kind == 'C' ? 0x33224A : 0x1E2C55;
  const HzPanel P[] = {{14, 48, 452, 205, 20, panel, 100}, HZ_BAR};
  char key[80];
  snprintf(key, sizeof key, "hzpi|%d|%c", (int)gHzScene, pv.kind);
  if (chg(0, key)) {
    hzPanels(P, 2, false);
    hzFill(0, 0, 320, 240);
    tft.drawRoundRect(HX(14), HY(48), HX(466) - HX(14), HY(253) - HY(48), 13, u565(acc));
    for (int i = 1; i < 24; i++) ck[i][0] = 0;
  }
  hzTitle(v, true);
  const uint16_t A = u565(acc), PNL = u565(panel);
  const r8::DetSettings& d = s.det;
  char spd[8] = "";
  if (r8::speedAvailable(v.hasSpeed, s.det)) snprintf(spd, sizeof spd, "%d", r8::displaySpeed(v.speed, s.det));
  snprintf(key, sizeof key, "%d|%s", (int)pv.appr, spd);
  if (chg(2, key)) {
    tft.fillRect(HX(24), HY(51), HX(456) - HX(24), HY(102) - HY(51), PNL);   // from just inside the frame: the head text reaches above HY(56)
    hzSpaced(pv.appr ? "PI BOX - CLOSER" : "PI BOX ALERT", HX(30), HY(72), BL_DATUM, A, F2, 1);
    if (spd[0]) { drawT(spd, HX(445), HY(76), MR_DATUM, RGB(245, 247, 250), FB12); drawT(d.kmh ? "KM/H" : "MPH", HX(445), HY(97), MR_DATUM, RGB(168, 176, 183), {nullptr, 1, 1}); }
  }
  snprintf(key, sizeof key, "%c|%s", pv.kind, pv.tag);
  if (chg(3, key)) {
    tft.fillRect(HX(24), HY(103), HX(456) - HX(24), HY(208) - HY(103), PNL);
    static const Fnt* const BIG[] = {&FS24, &FS18, &FS12};
    const char* w = piKindWord(pv.kind);
    drawT(w, HX(30), HY(167), BL_DATUM, A, pick(w, HX(300) - HX(30), BIG, 3));
    char t[32]; strlcpy(t, pv.tag[0] ? pv.tag : "Spotter", sizeof t); cut(t, FS9, HX(450) - HX(36));
    drawT(t, HX(36), HY(194), BL_DATUM, u565(0xD6E2FF), FS9);
  }
  if (chg(6, "pidisc")) {                                         // no direction from the Pi: a radio mark in the badge
    const int cx = HX(380), cy = HY(140), r = 26;
    tft.fillCircle(cx, cy, r, u565(disc)); tft.drawCircle(cx, cy, r, A);
    tft.fillCircle(cx, cy, 4, A); tft.drawCircle(cx, cy, 10, A); tft.drawCircle(cx, cy, 16, A);
  }
  snprintf(key, sizeof key, "%d|%06x", pv.str, (unsigned)acc);
  if (chg(10, key)) {
    const float x0 = 28, w = 47.75f, gap = 6;
    for (int i = 0; i < 8; i++) {
      const int x1 = HX(x0 + i * (w + gap)), x2 = HX(x0 + i * (w + gap) + w);
      tft.fillRoundRect(x1, HY(220), x2 - x1, HY(236) - HY(220), 3, i < pv.str ? A : u565(0x2A3040));
    }
  }
  HzCell c[5]; int nc;
  if (gAlertBtns) { c[0] = hzCell(piPoliceLabel(), "", A_MUTE, 3, 0); c[1] = hzCell("NOT POLICE", "", A_LOCK, 2, 0); nc = 2; }
  else { hzStatusCells(v, s, c); nc = 4; }
  snprintf(key, sizeof key, "pi|%d|%d|%s", nc, (int)gAlertBtns, piPoliceLabel());
  hzBar(c, nc, key);
  if (gAlertBtns && nHits < 48 && (nHits == 0 || hits[0].id != A_MUTEANY)) {   // anywhere else: mute
    for (int i = nHits; i > 0; i--) hits[i] = hits[i - 1];
    hits[0] = {0, 0, 320, (int16_t)(HY(HZ_BAR.y) - 4), A_MUTEANY, 0}; nHits++;
  }
  piButtonsDone();
}

#elif !CYD_VALENTINE
// Uniden (the default look)
static void piScreen(const View& v, const Snap& s) {
  const uint16_t acc = u565(accentRGB(s.det));
  const PiView& pv = gPv;
  const uint16_t c = piCol(pv.kind);
  int maxX = 320;
#if DEMO_MODE
  if (!::gShot) {
    char mk[24]; snprintf(mk, sizeof mk, "dm%u", (unsigned)acc);
    if (chg(8, mk)) { tile(272, 2, 44, 26, dim565(acc, 75), false, 2); menuIcon(272, 2, 44, 26, K_WHITE); }
    maxX = 268;
  }
#endif
  statusBar(v, maxX, acc);
  if (gAlertBtns != btnsOn) { btnsOn = gAlertBtns; ck[7][0] = 0; }
  if (chg(15, "piarea")) { tft.fillRect(0, TOP_H, 320, BTN_Y - TOP_H - 2, K_BLACK); for (int i = 16; i < 20; i++) ck[i][0] = 0; ck[10][0] = 0; }
  static const Fnt* const L_BAND[] = {&FB32, &FB24, &FB18, &FB12};
  char key[64];
  snprintf(key, sizeof key, "%c", pv.kind);
  if (chg(16, key)) textBox(8, 34, 304, 62, piKindWord(pv.kind), c, L_BAND, 4);
  if (chg(17, pv.tag)) textBox(8, 100, 304, 32, pv.tag, K_AMBER, L_MID, 3);
  if (chg(18, pv.appr ? "appr" : "")) textBox(8, 134, 304, 16, pv.appr ? "APPROACHING" : "", piLight(pv.kind), L_2, 2);
  snprintf(key, sizeof key, "%d|%u", pv.str, (unsigned)c);
  if (chg(10, key)) {
    const int x0 = 8, w = 304, gap = 4, sw = (w - 7 * gap) / 8;
    for (int i = 0; i < 8; i++) tft.fillRoundRect(x0 + i * (sw + gap), 156, sw, 18, 4, i < pv.str ? dim565(c, 60 + i * 5) : K_UNLIT);
  }
  snprintf(key, sizeof key, "pi|%u|%d|%s", (unsigned)acc, (int)gAlertBtns, piPoliceLabel());
  if (chg(7, key)) { paintButtons(true, piPoliceLabel(), "NOT POLICE", acc, false, acc); piButtonsDone(); }
}
#endif
