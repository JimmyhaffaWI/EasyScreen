// Host test for scale565.h: g++ -std=c++11 -Wall -Wextra -I src test/scale_test.cpp
#include <cstdio>
#include <vector>
#include "scale565.h"
static uint16_t be(uint16_t v) { return (uint16_t)((v >> 8) | (v << 8)); }
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
int main() {
  const int W = 600, H = 450;
  Scaler sc; CHECK(sc.init(W, H));
  std::vector<uint16_t> src(320 * 240), out(W * H);
  // 1. solid colour stays exactly that colour
  for (auto& p : src) p = be(0xF81F);
  sc.run(src.data(), out.data(), false, false);
  bool same = true; for (auto p : out) if (p != be(0xF81F)) same = false; CHECK(same);
  // 2. left half red, right half blue: red at left edge, blue at right edge, smooth in the middle only
  for (int y = 0; y < 240; y++) for (int x = 0; x < 320; x++) src[y * 320 + x] = be(x < 160 ? 0xF800 : 0x001F);
  sc.run(src.data(), out.data(), false, false);
  CHECK(out[10 * W + 2] == be(0xF800)); CHECK(out[10 * W + W - 3] == be(0x001F));
  CHECK(out[10 * W + 100] == be(0xF800)); CHECK(out[10 * W + 500] == be(0x001F));
  // 3. flips mirror the picture
  std::vector<uint16_t> fl(W * H);
  sc.run(src.data(), fl.data(), true, false);
  CHECK(fl[10 * W + 2] == be(0x001F)); CHECK(fl[10 * W + W - 3] == be(0xF800));
  for (int y = 0; y < 240; y++) for (int x = 0; x < 320; x++) src[y * 320 + x] = be(y < 120 ? 0x07E0 : 0xFFE0);
  sc.run(src.data(), out.data(), false, false);
  CHECK(out[2 * W + 10] == be(0x07E0)); CHECK(out[(H - 3) * W + 10] == be(0xFFE0));
  sc.run(src.data(), fl.data(), false, true);
  CHECK(fl[2 * W + 10] == be(0xFFE0)); CHECK(fl[(H - 3) * W + 10] == be(0x07E0));
  // 4. gradient is monotonic, no channel wrap-around anywhere (white -> black ramp)
  for (int y = 0; y < 240; y++) for (int x = 0; x < 320; x++) { int v = 255 - x * 255 / 319; src[y * 320 + x] = be((uint16_t)(((v >> 3) << 11) | ((v >> 2) << 5) | (v >> 3))); }
  sc.run(src.data(), out.data(), false, false);
  bool mono = true; int prev = 0xFFFF;
  for (int x = 0; x < W; x++) { uint16_t v = be(out[100 * W + x]); int r = v >> 11, g = (v >> 5) & 63, b = v & 31;
    if (r > prev + 0) { mono = false; } prev = r; if (g / 2 > r + 1 || g / 2 < r - 1 || b != r) mono = false; }
  CHECK(mono);
  printf(fails ? "FAILED %d\n" : "scale tests passed\n", fails);
  return fails != 0;
}
