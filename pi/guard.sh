#!/bin/sh
# EasyScreen Pi box: runs before each start of the service (ExecStartPre). After an update from the phone page, if the
# new program fails to start 4 times in a row, put the previous one back (on the read-only card too). The program
# clears /run/easyscreen-pi.starts and .updated once it has run for a minute.
D=${ES_DIR:-/opt/easyscreen-pi}
C=${ES_STARTS:-/run/easyscreen-pi.starts}
n=$(cat "$C" 2>/dev/null || echo 0); n=$((n + 1)); echo "$n" > "$C"
[ "$n" -ge 4 ] && [ -f "$D/.updated" ] && [ -d "$D/easyscreen_pi.prev" ] || exit 0
echo "easyscreen-pi: the updated program keeps failing; going back to the previous one"
back() {
  [ -d "$1$D/easyscreen_pi.prev" ] || return 0
  rm -rf "$1$D/easyscreen_pi.bad"
  [ -d "$1$D/easyscreen_pi" ] && mv "$1$D/easyscreen_pi" "$1$D/easyscreen_pi.bad"
  mv "$1$D/easyscreen_pi.prev" "$1$D/easyscreen_pi"
  rm -f "$1$D/.updated"
}
back ""
if grep -q "boot=overlay" /proc/cmdline 2>/dev/null && mount -o remount,rw /media/root-ro 2>/dev/null; then
  back /media/root-ro; sync; mount -o remount,ro /media/root-ro
fi
rm -f "$C"
exit 0
