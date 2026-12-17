#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cstdio>
struct Guard {};
static uint32_t now = 1000;
static uint32_t millis() { return now; }
static size_t test_strlcpy(char* dst, const char* src, size_t n) {
    size_t len = strlen(src);
    if (n) { size_t k = std::min(n - 1, len); memcpy(dst, src, k); dst[k] = 0; }
    return len;
}
#define strlcpy test_strlcpy
#define CYD_STRATA 1
#include "spotter_link.h"
#undef strlcpy
int main() {
    assert(piView().link == 0 && !piView().on);
    spotLine("I|pi0.3/0.3.0|Pi box|roof|25");
    spotLine("H|b|aa:bb:cc:dd:ee:ff|P|80|80|-55|Sample|sample|Sample");
    assert(piView().on);
    now += 10000;
    spotLine("I|pi0.3/0.3.0|Pi box|roof|25");
    assert(piView().on);  // periodic hello alone must not erase real hits
    spotLine("Z|snapshot");
    spotLine("S|11|0|0|0");
    assert(piView().link == 1 && !piView().on);
    spotLine("H|b|aa:bb:cc:dd:ee:ff|P|80|80|-55|Sample|sample|Sample");
    assert(piView().on);
    spotLine("Z|snapshot");
    spotLine("H|b|aa:bb:cc:dd:ee:ff|P|60|60|-55|Sample|sample|Sample");
    auto low=piView();
    assert(low.link==1&&!low.on&&low.hints==1&&low.hint[0]);
}
