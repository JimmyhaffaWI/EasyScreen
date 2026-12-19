#pragma once
// Native physical-pixel geometry and menu policy for the four CrowPanel ports.
// Strata retains its existing renderer and menu. No legacy UI is scaled here.
#define CROWPANEL_NATIVE_W 480
#define CROWPANEL_NATIVE_H 320

namespace crownative {
constexpr int width = CROWPANEL_NATIVE_W;
constexpr int height = CROWPANEL_NATIVE_H;
constexpr int margin = 12;
constexpr int gap = 8;
constexpr int minTouch = 48;

struct Rect {
  int x, y, w, h;
  constexpr int right() const { return x + w; }
  constexpr int bottom() const { return y + h; }
  constexpr bool contains(int px, int py) const {
    return px >= x && px < right() && py >= y && py < bottom();
  }
};
constexpr bool fits(Rect a) {
  return a.x >= 0 && a.y >= 0 && a.w > 0 && a.h > 0 &&
         a.right() <= width && a.bottom() <= height;
}
constexpr bool overlaps(Rect a, Rect b) {
  return a.x < b.right() && b.x < a.right() &&
         a.y < b.bottom() && b.y < a.bottom();
}
constexpr bool touchable(Rect a) { return fits(a) && a.w >= minTouch && a.h >= minTouch; }

// Shared native settings page: six generous touch targets, a dedicated title
// area and a persistent navigation row. Hidden options are compacted using the
// same ordered menu list for drawing and hit-testing.
constexpr Rect title() { return {12, 4, 456, 40}; }
constexpr Rect menuCell(int slot) {
  return {margin + (slot % 2) * 232, 48 + (slot / 2) * 72, 224, 64};
}
constexpr Rect previous() { return {12, 260, 144, 48}; }
constexpr Rect home() { return {168, 260, 144, 48}; }
constexpr Rect next() { return {324, 260, 144, 48}; }
constexpr int menuCapacity = 6;

enum class Look { Classic, Horizon, Nexus, Uniden };
enum class Section { Display, Connections, System };
enum class Setting {
  Brightness, Layout, Colors, HorizonScene, InfoBox, AlertButtons,
  RadarLink, PairPhone, ForgetPhones, Detector, Pi, Jammer,
  Diagnostics, SoftwareUpdate
};
// Optional rows must have a real handler AND a currently connected accessory.
struct Accessories {
  bool piSupported, piConnected, jammerSupported, jammerConnected;
};
constexpr bool hasInfoBox(Look look) {
  return look == Look::Classic || look == Look::Nexus;
}
constexpr bool hasAlertButtons(Look look) {
  return look != Look::Uniden; // the existing Uniden/Vortex UI has no such preference
}
struct Menu {
  Setting items[menuCapacity];
  int count;
  void add(Setting item) { if (count < menuCapacity) items[count++] = item; }
  int hit(int x, int y) const {
    for (int i = 0; i < count; ++i) if (menuCell(i).contains(x, y)) return i;
    return -1;
  }
};
inline Menu menu(Look look, Section section, Accessories accessory) {
  Menu out{};
  switch (section) {
    case Section::Display:
      out.add(Setting::Brightness);
      out.add(Setting::Layout);
      out.add(look == Look::Horizon ? Setting::HorizonScene : Setting::Colors);
      if (hasInfoBox(look)) out.add(Setting::InfoBox);
      if (hasAlertButtons(look)) out.add(Setting::AlertButtons);
      break;
    case Section::Connections:
      out.add(Setting::RadarLink);
      out.add(Setting::PairPhone);
      out.add(Setting::ForgetPhones);
      out.add(Setting::Detector);
      if (accessory.piSupported && accessory.piConnected) out.add(Setting::Pi);
      if (accessory.jammerSupported && accessory.jammerConnected) out.add(Setting::Jammer);
      break;
    case Section::System:
      out.add(Setting::Diagnostics);
      out.add(Setting::SoftwareUpdate);
      break;
  }
  return out;
}

// Classic native layout contract: preserve the left information box, arrow
// column, right frequency panel and status strip, but reserve actual physical
// space for the arrows and alert controls. Renderer integration is separate.
namespace classic {
constexpr Rect info() { return {12, 12, 132, 236}; }
constexpr Rect direction() { return {156, 12, 76, 236}; }
constexpr Rect band() { return {244, 12, 224, 52}; }
constexpr Rect state() { return {244, 72, 224, 28}; }
constexpr Rect frequency() { return {244, 108, 224, 74}; }
constexpr Rect units() { return {244, 188, 224, 20}; }
constexpr Rect signal() { return {244, 216, 224, 32}; }
constexpr Rect status() { return {12, 260, 216, 48}; }
constexpr Rect mute() { return {240, 260, 108, 48}; }
constexpr Rect lockout() { return {360, 260, 108, 48}; }
}
} // namespace crownative
