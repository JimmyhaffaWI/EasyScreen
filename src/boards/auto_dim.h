#pragma once
// "Auto" brightness: the CYD follows its light sensor, the CrowPanel (no sensor) follows the clock.
namespace autodim {
// ---- light sensor (CYD: GPIO34, a higher reading means darker)
constexpr int levels = 5;
static const int levelPct[levels] = {15, 30, 50, 75, 100};          // darkest .. brightest
static const int edge[levels - 1] = {1600, 900, 450, 150};          // reading where one level meets the next
constexpr int margin = 40;                                          // must pass an edge by this to change level
struct Light {
  int smooth = -1, level = levels - 1;
  int update(int raw) {
    if (raw < 0) raw = 0;
    smooth = smooth < 0 ? raw : smooth + (raw - smooth) / 4;
    while (level > 0 && smooth > edge[levels - 1 - level] + margin) level--;              // darker
    while (level < levels - 1 && smooth < edge[levels - 2 - level] - margin) level++;     // brighter
    return levelPct[level];
  }
};
// ---- clock (local time). Rough sunrise and sunset per month for the northern US, in minutes after midnight.
constexpr int dayPct = 100, nightPct = 30;
inline int pctForTime(int month, int minutes) {                     // month 0..11
  static const int rise[12] = {445, 410, 420, 375, 330, 315, 330, 365, 400, 435, 410, 440};
  static const int set[12]  = {1010, 1050, 1140, 1180, 1215, 1235, 1225, 1190, 1135, 1085, 990, 980};
  if (month < 0 || month > 11) return dayPct;
  return minutes >= rise[month] && minutes < set[month] ? dayPct : nightPct;
}
}
