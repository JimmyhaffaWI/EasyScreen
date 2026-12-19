#pragma once
#include <stdint.h>

// CYD ILI9341-compatible panels share DCS inversion and MADCTL commands.
// This is a color profile, not a controller autodetection/initialization routine.
namespace cydpanel {
struct Colors {
  bool invert = true;
  bool rgb = false;
  template<class Prefs> void load(Prefs& p) {
    invert = p.getBool("lcdinv", true);
    rgb = p.getBool("lcdrgb", false);
  }
  template<class Prefs> void save(Prefs& p) const {
    p.putBool("lcdinv", invert);
    p.putBool("lcdrgb", rgb);
  }
  void defaults() { invert = true; rgb = false; }
  // ILI9341 rotations used by TFT_eSPI (including HUD/mirror rotations).
  static uint8_t madctl(int rot) {
    const uint8_t orientation[] = {0x40, 0x20, 0x80, 0xE0, 0xC0, 0x60, 0x00, 0xA0};
    return orientation[rot & 7];
  }
  template<class Panel> void rotate(Panel& panel, int rot) const {
    panel.setRotation(rot);
    // Keep the library's original BGR configuration unless RGB is requested.
    if (rgb) {
      panel.writecommand(0x36);
      panel.writedata(madctl(rot));
    }
  }
  template<class Panel> void apply(Panel& panel, int rot) const {
    rotate(panel, rot);
    panel.invertDisplay(invert);
  }
};
}
