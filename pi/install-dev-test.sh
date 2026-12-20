#!/bin/bash
# Explicit opt-in overlay install for the Pi-only secure storage development kit.
# Run from the extracted artifact. No production release or configuration edit.
set -euo pipefail
[ "$(id -u)" = 0 ] || { echo "Run with sudo."; exit 1; }
cd -- "$(dirname -- "$0")"
DEST=/opt/easyscreen-pi
BACKUP="$DEST/easyscreen_pi.before-secure-storage-test"
SERVICE=easyscreen-pi.service
if [ "$(findmnt -n -o FSTYPE /)" = overlay ] || [ "$(findmnt -n -o FSTYPE /)" = overlayfs ]; then
  echo "SD overlay protection is enabled. Disable it through your existing installer, reboot, then retry."
  exit 1
fi
[ -d "$DEST/easyscreen_pi" ] && [ ! -L "$DEST/easyscreen_pi" ] && [ -x "$DEST/venv/bin/python" ] || {
  echo "Existing EasyScreen Pi installation required."; exit 1;
}
exec 9>/run/easyscreen-dev-install.lock
flock -n 9 || { echo "Another development installation is running."; exit 1; }
if [ "${1:-}" = "--rollback" ]; then
  [ "$#" -eq 1 ] && [ -d "$BACKUP" ] && [ ! -L "$BACKUP" ] &&
    [ -f "$DEST/easyscreen_pi/HARDWARE_TEST_BUILD" ] || { echo "No development installation to roll back."; exit 1; }
  systemctl stop "$SERVICE"
  OLD=$(mktemp -d "$DEST/.secure-test-rollback.XXXXXX")
  mv "$DEST/easyscreen_pi" "$OLD/package"
  if ! mv "$BACKUP" "$DEST/easyscreen_pi"; then
    mv "$OLD/package" "$DEST/easyscreen_pi"
    systemctl start "$SERVICE"
    exit 1
  fi
  systemctl start "$SERVICE"
  echo "Original Pi package restored. Development package retained at $OLD."
  exit
fi
[ "$#" -eq 0 ] || { echo "Use no arguments to install or --rollback to restore."; exit 1; }
[ ! -e "$BACKUP" ] && [ ! -L "$BACKUP" ] || { echo "Roll back the previous development install first."; exit 1; }
[ "$(cat easyscreen_pi/HARDWARE_TEST_BUILD)" = pi-secure-storage-hardware-test ] &&
  [ -f easyscreen_pi/hardware_test_fixture.py ] || { echo "Extract the complete development kit first."; exit 1; }
apt-get update -qq
apt-get install -y age cryptsetup e2fsprogs util-linux
STAGE=$(mktemp -d "$DEST/.secure-test-install.XXXXXX")
cp -a easyscreen_pi "$STAGE/package"
chown -R root:root "$STAGE/package"
chmod -R go-w "$STAGE/package"
"$DEST/venv/bin/python" -m compileall -q "$STAGE/package"
systemctl stop "$SERVICE"
mv "$DEST/easyscreen_pi" "$BACKUP"
if ! mv "$STAGE/package" "$DEST/easyscreen_pi"; then
  mv "$BACKUP" "$DEST/easyscreen_pi"
  systemctl start "$SERVICE"
  exit 1
fi
if ! systemctl start "$SERVICE"; then
  mv "$DEST/easyscreen_pi" "$STAGE/failed-package"
  mv "$BACKUP" "$DEST/easyscreen_pi"
  systemctl start "$SERVICE"
  echo "Development service start failed; original package restored."
  exit 1
fi
echo "Development kit installed. Disconnect the original intelligence USB."
echo "Open the usual installer through an SSH tunnel, then USB backups > Spare USB hardware test."
echo "Rollback: sudo bash install-dev-test.sh --rollback"
