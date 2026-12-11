#!/bin/bash
# Builds the host UI simulator and writes idle / ka-multi-alert / laser / locked-out PNGs (2x) to $1 (default
# docs/images/cyd-vortex-theme). SIM_ALL=1 also renders every other screen and runs the touch checks (into /tmp/cyd_vortex_sim). Needs a C/C++ compiler and
# Python 3; LVGL 8.4 comes from the PlatformIO libdeps of the cyd_vortex_demo env (run `pio run -e cyd_vortex_demo` once).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$HERE/../.."; DEST="${1:-$ROOT/docs/images/cyd-vortex-theme}"; OUT="${TMPDIR:-/tmp}/cyd_vortex_sim"
LVGL="$ROOT/.pio/libdeps/cyd_vortex_demo/lvgl"
[ -d "$LVGL" ] || { echo "run: pio run -e cyd_vortex_demo (to fetch LVGL)"; exit 1; }
OBJ="$OUT/obj-$(cksum < "$ROOT/src/boards/cyd_vortex/lv_conf_cyd.h" | cut -d" " -f1)"   # LVGL objects are rebuilt when the LVGL config changes
mkdir -p "$OBJ"
FLAGS=(-DCYD_LV=1 -DLV_CONF_PATH=lv_conf_cyd.h "-I$HERE" "-I$ROOT/src/boards/cyd_vortex" "-I$ROOT/src/core" "-I$LVGL" -O1 -w)
cc1() { local o="$OBJ/$(echo "$1" | tr '/ .' '___').o"; [ -f "$o" ] || cc "${FLAGS[@]}" -c "$1" -o "$o"; }
while IFS= read -r -d '' f; do
  cc1 "$f" &
  while [ "$(jobs -r | wc -l)" -ge 8 ]; do sleep 0.05; done
done < <(find "$LVGL/src" -name '*.c' -print0)
for f in "$ROOT"/src/boards/cyd_vortex/fonts/cyd_b*.c; do cc "${FLAGS[@]}" -c "$f" -o "$OBJ/font_$(basename "$f").o" & done
wait
c++ -std=c++17 "${FLAGS[@]}" "$HERE/sim.cpp" "$OBJ"/*.o -o "$OUT/sim"
(cd "$OUT" && SIM_OUT="$OUT" ./sim)
python3 -I "$HERE/ppm2png.py" "$OUT"
mkdir -p "$DEST"
for n in idle ka-multi-alert laser locked-out; do cp "$OUT/$n.png" "$DEST/$n.png"; done
echo "wrote $DEST/{idle,ka-multi-alert,laser,locked-out}.png"
