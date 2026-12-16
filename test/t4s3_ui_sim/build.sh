#!/bin/bash
# Builds the host UI simulator of the T4-S3 screens and renders them to PNGs in $1 (default /tmp/t4s3_sim), for the theme in
# $2 (classic, vortex, scope, redline, valentine, horizon, monolith or nexus; default classic) and the orientation in $3 (land or port, default land).
# Needs a C/C++ compiler and Python 3. LVGL 8.4 and the sources come from the repository; LVGL itself is taken from the
# PlatformIO libdeps of the t4s3_demo env (run `pio run -e t4s3_demo` once).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$HERE/../.."; OUT="${1:-/tmp/t4s3_sim}"; THEME="${2:-classic}"; ORI="${3:-land}"
LVGL="$ROOT/.pio/libdeps/t4s3_demo/lvgl"
[ -d "$LVGL" ] || { echo "run: pio run -e t4s3_demo (to fetch LVGL)"; exit 1; }
mkdir -p "$OUT"
# the device's lv_conf.h with the ESP32 memory calls swapped for the host's (same widgets, fonts and options)
CONF="$OUT/conf"; mkdir -p "$CONF"
sed -e 's|#define LV_MEM_CUSTOM_INCLUDE .*|#define LV_MEM_CUSTOM_INCLUDE <stdlib.h>|' -e 's|LV_MEM_CUSTOM_ALLOC .*|LV_MEM_CUSTOM_ALLOC malloc|' \
    -e 's|LV_MEM_CUSTOM_REALLOC .*|LV_MEM_CUSTOM_REALLOC realloc|' "$ROOT/src/boards/t4s3/lv_conf.h" > "$CONF/lv_conf.h"
OBJ="$OUT/obj-$(cksum < "$CONF/lv_conf.h" | cut -d" " -f1)"   # LVGL objects are rebuilt when the LVGL config changes
mkdir -p "$OBJ"
FLAGS=(-DT4S3=1 -DLV_CONF_INCLUDE_SIMPLE "-I$CONF" "-I$HERE" "-I$ROOT/src/core" "-I$ROOT/src/boards/t4s3" "-I$LVGL" -O1 -w)
cc1() { local o="$OBJ/$(echo "$1" | tr '/ .' '___').o"; [ -f "$o" ] || cc "${FLAGS[@]}" -c "$1" -o "$o"; }
while IFS= read -r -d '' f; do
  cc1 "$f" &
  while [ "$(jobs -r | wc -l)" -ge 8 ]; do sleep 0.05; done
done < <(find "$LVGL/src" -name '*.c' -print0)
for f in "$ROOT"/src/boards/t4s3/fonts/font_mont_b*.c "$ROOT"/src/boards/t4s3/fonts/font_stm*.c "$ROOT"/src/boards/t4s3/fonts/font_hz*.c; do cc1 "$f" & done
wait
T="-DTHEME_CLASSIC=0"
case "$THEME" in classic) T="-DTHEME_CLASSIC=1";; scope) T="-DTHEME_SCOPE=1";; redline) T="-DTHEME_REDLINE=1";; valentine) T="-DTHEME_VALENTINE=1";; horizon) T="-DTHEME_HORIZON=1";; nexus) T="-DTHEME_NEXUS=1";; strata) T="-DTHEME_STRATA=1";; monolith) T="-DTHEME_MONOLITH=1";; esac
c++ -std=c++17 "${FLAGS[@]}" $T "$HERE/sim.cpp" "$OBJ"/*.o -o "$OUT/sim-$THEME"
(cd "$OUT" && ./sim-$THEME "$OUT" "$ORI")
python3 -I "$HERE/ppm2png.py" "$OUT"
