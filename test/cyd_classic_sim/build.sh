#!/bin/bash
# Builds the host simulator of the CYD screens and writes idle / ka-multi-alert / laser / locked-out PNGs (2x).
#   build.sh classic [dest]   the Classic theme (-DCYD_CLASSIC=1, src/boards/cyd/cyd_classic.h)  -> docs/images/classic-theme
#   build.sh vortex  [dest]   the Vortex-look TFT screens of the cyd env (cyd_ui.h)               -> docs/images/cyd-vortex-theme
#   build.sh                  both
# SIM_ALL=1 also renders a few more screens into $TMPDIR/cyd_<theme>_sim. Every run also checks the gaps between text and
# shapes on the rendered pixels (gapcheck.py) and fails if a text touches or is covered by a bar, arrow, frame or button.
# Needs a C++ compiler and Python 3; the font data comes from the TFT_eSPI package in the PlatformIO libdeps
# (run `pio run -e cyd_demo` once to fetch it).
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$HERE/../.."
TFT="${SIM_TFT_DIR:-$ROOT/.pio/libdeps/cyd_demo/TFT_eSPI}"
[ -d "$TFT" ] || { echo "run: pio run -e cyd_demo (to fetch TFT_eSPI)"; exit 1; }
one() {
  local theme="$1" dest="$2" def="" out="${TMPDIR:-/tmp}/cyd_${1}_sim"
  def="-DNO_TEXT_SPRITE=1"
  [ "$theme" = classic ] && def="$def -DCYD_CLASSIC=1"
  [ "$theme" = valentine ] && def="$def -DCYD_VALENTINE=1"
  [ "$theme" = redline ] && def="$def -DCYD_REDLINE=1"
  [ "$theme" = scope ] && def="$def -DCYD_SCOPE=1"
  [ "$theme" = strata ] && def="$def -DCYD_STRATA=1 -DBOARD_NO_LOGOS=1 -DLOAD_FONT6=1"
  [ "$theme" = nexus ] && def="$def -DCYD_NEXUS=1 -DLOAD_FONT6=1"
  [ "$theme" = horizon ] && def="$def -DCYD_HORIZON=1"
  [ -n "$dest" ] || case "$theme" in classic) dest="$ROOT/docs/images/classic-theme";; valentine) dest="$ROOT/docs/images/cyd-valentine-theme";; redline) dest="$ROOT/docs/images/cyd-redline-theme";; scope) dest="$ROOT/docs/images/cyd-scope-theme";; horizon) dest="$ROOT/docs/images/cyd-horizon-theme";; strata) dest="$ROOT/docs/images/cyd-strata-theme";; nexus) dest="$ROOT/docs/images/cyd-nexus-theme";; *) dest="$ROOT/docs/images/cyd-vortex-theme";; esac
  mkdir -p "$out"
  # the real core headers, except diag.h (Wi-Fi log page) and net_update.h (Wi-Fi updater), which are replaced by host stand-ins
  rm -rf "$out/core"; mkdir -p "$out/core"; cp "$ROOT"/src/core/*.h "$out/core/"
  cp "$HERE/diag.h" "$HERE/net_update.h" "$out/core/"
  local -a sanitizer=()
  if [ "${SIM_MEMORY_STRESS:-0}" = 1 ]; then
    [ "$theme" = strata ] || { echo "memory stress requires strata"; exit 1; }
    sanitizer=(-g -fsanitize=address,undefined -fno-omit-frame-pointer)
  fi
  c++ -std=c++17 -w -O1 "${sanitizer[@]}" $def -DTFT_ESPI_DIR="$TFT" -I"$HERE" -I"$ROOT/src/boards/cyd" -I"$out/core" -I"$TFT" \
    "$HERE/sim.cpp" "$HERE/tft_sim.cpp" -o "$out/sim" -lz
  rm -f "$out"/*.ppm "$out"/*.png "$out"/*.layers
  (cd "$out" && SIM_OUT="$out" ASAN_OPTIONS="${ASAN_OPTIONS:-detect_leaks=1:halt_on_error=1}" UBSAN_OPTIONS="${UBSAN_OPTIONS:-halt_on_error=1}" ./sim)
  [ "${SIM_MEMORY_STRESS:-0}" = 1 ] && return 0
  python3 -I "$HERE/ppm2png.py" "$out"
  [ "$theme" = classic ] && python3 -I "$HERE/gapcheck.py" "$out" idle ka-multi-alert laser locked-out
  mkdir -p "$dest"
  for n in idle ka-multi-alert laser locked-out; do cp "$out/$n.png" "$dest/$n.png"; done
  echo "wrote $dest/{idle,ka-multi-alert,laser,locked-out}.png"
}
case "${1:-both}" in
  classic) one classic "$2" ;;
  vortex)  one vortex "$2" ;;
  valentine) one valentine "$2" ;;
  redline) one redline "$2" ;;
  scope)   one scope "$2" ;;
  horizon) one horizon "$2" ;;
  strata) one strata "$2" ;;
  nexus) one nexus "$2" ;;
  both)    one classic; one vortex ;;
  *) echo "usage: build.sh [classic|vortex|valentine|redline|scope|horizon|nexus] [dest]"; exit 1 ;;
esac
