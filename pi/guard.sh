#!/bin/sh
# Start guard: recover a missing program immediately, or roll back after four failed starts.
# On a protected SD card, operate exclusively on the real filesystem and reboot before
# loading code from it. Renaming lower-layer folders in the merged overlay can fail (EXDEV).
D=${ES_DIR:-/opt/easyscreen-pi}
C=${ES_STARTS:-/run/easyscreen-pi.starts}
L=${ES_LOWER:-/media/root-ro}
overlay=false
M=${ES_MOUNTINFO:-/proc/self/mountinfo}
mount_type() {
  awk -v path="$1" '$5 == path { for (i=6; i<NF; i++) if ($i == "-") { print $(i+1); exit } }' "$M" 2>/dev/null
}
root_type=$(mount_type /)
case "$root_type" in
  overlay|overlayfs) overlay=true ;;
  "") if grep -qw 'boot=overlay' "${ES_CMDLINE:-/proc/cmdline}" 2>/dev/null; then overlay=true; fi ;;
esac
if "$overlay"; then
  case "$(mount_type "$L")" in
    ""|overlay|overlayfs) echo "easyscreen-pi: protected root but real SD mount unavailable"; exit 1 ;;
  esac
  D="$L$D"
  if [ -f "$C.rollback-reboot" ]; then
    systemctl --no-block reboot
    exit 1
  fi
fi
n=$(cat "$C" 2>/dev/null || echo 0); n=$((n + 1)); echo "$n" > "$C"
if [ -d "$D/easyscreen_pi.prev" ] && [ ! -d "$D/easyscreen_pi" ]; then
  echo "easyscreen-pi: incomplete update; restoring previous version"
elif [ "$n" -ge 4 ] && [ -f "$D/.updated" ] && [ -d "$D/easyscreen_pi.prev" ]; then
  echo "easyscreen-pi: updated program keeps failing; restoring previous version"
else
  exit 0
fi
if "$overlay"; then
  mount -o remount,rw "$L" || exit 1
fi
back() {
  rm -rf "$D/easyscreen_pi.bad" || return 1
  if [ -d "$D/easyscreen_pi" ]; then
    mv "$D/easyscreen_pi" "$D/easyscreen_pi.bad" || return 1
  fi
  if ! mv "$D/easyscreen_pi.prev" "$D/easyscreen_pi"; then
    if [ -d "$D/easyscreen_pi.bad" ]; then
      mv "$D/easyscreen_pi.bad" "$D/easyscreen_pi"
    fi
    return 1
  fi
  rm -f "$D/.updated" || return 1
  sync
}
back
result=$?
if "$overlay"; then
  if ! mount -o remount,ro "$L"; then
    echo "easyscreen-pi: remount read-only failed; reboot required"
    systemctl --no-block reboot
    exit 1
  fi
fi
[ "$result" -eq 0 ] || exit 1
rm -f "$C"
if "$overlay"; then
  touch "$C.rollback-reboot" || exit 1
  systemctl --no-block reboot
  exit 1 # Never start a process against a stale mounted overlay.
fi
exit 0
