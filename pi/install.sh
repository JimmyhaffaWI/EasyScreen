#!/bin/bash
# Installs the EasyScreen Pi box service on Raspberry Pi OS (Lite, 64-bit recommended; Pi 3 or later).
#   git clone -b merge-test https://github.com/JimmyhaffaWI/EasyScreen.git
#   sudo EasyScreen/pi/install.sh
# Run it again to update (your /etc/easyscreen-pi.conf is kept).
set -euo pipefail
[ "$(id -u)" = 0 ] || { echo "Run with sudo: sudo $0"; exit 1; }
HERE="$(cd "$(dirname "$0")" && pwd)"
DEST=/opt/easyscreen-pi

if grep -q "boot=overlay" /proc/cmdline 2>/dev/null; then
  echo "The read-only (overlay) file system is on, so nothing installed now would survive a restart."
  echo "Turn it off first: sudo raspi-config nonint do_overlayfs 1 && sudo reboot   then run this again."
  exit 1
fi

echo "== packages"
apt-get update -qq
apt-get install -y -qq python3-venv python3-serial rtl-sdr bluez >/dev/null

echo "== RTL-SDR: keep the TV-tuner driver off the dongle"
echo "blacklist dvb_usb_rtl28xxu" > /etc/modprobe.d/easyscreen-rtlsdr.conf
modprobe -r dvb_usb_rtl28xxu 2>/dev/null || true

echo "== Bluetooth on"
rfkill unblock bluetooth 2>/dev/null || true
systemctl enable --now bluetooth >/dev/null

echo "== program in $DEST"
mkdir -p "$DEST"
[ -x "$DEST/venv/bin/python" ] || python3 -m venv --system-site-packages "$DEST/venv"
# Exact versions (the ones this program was written and tested against), so every box gets the same ones
"$DEST/venv/bin/pip" install -q "bleak==3.1.0" "esptool==4.10.0" "pmtiles==3.8.2"   # esptool: Spotter updates; pmtiles: offline map
echo "== map viewer (Leaflet, protomaps-leaflet; checked against npm's published checksums)"
mkdir -p "$DEST/static" /mnt/easyscreen-usb
"$DEST/venv/bin/python" - "$DEST/static" <<'PY'
import base64, hashlib, io, sys, tarfile, urllib.request
out = sys.argv[1]
pkgs = [("https://registry.npmjs.org/leaflet/-/leaflet-1.9.4.tgz",
         "sha512-nxS1ynzJOmOlHp+iL3FyWqK89GtNL8U8rvlMOsQdTTssxZwCXh8N2NB3GDQOL+YR3XnWyZAxwQixURb+FA74PA==",
         {"package/dist/leaflet.js": "leaflet.js", "package/dist/leaflet.css": "leaflet.css"}),
        ("https://registry.npmjs.org/protomaps-leaflet/-/protomaps-leaflet-5.1.0.tgz",
         "sha512-N0YY1Gbw5nZ9n8VUOvwHKm/w3zhTTuaZEeMZl8doHemeM4ujGPp2otI6t4Sgqrz8iM4svx2rpG1Q17rHkOWSaA==",
         {"package/dist/protomaps-leaflet.js": "protomaps-leaflet.js"})]
for url, integrity, files in pkgs:
    data = urllib.request.urlopen(url, timeout=120).read()
    if "sha512-" + base64.b64encode(hashlib.sha512(data).digest()).decode() != integrity:
        sys.exit("checksum mismatch: " + url)
    with tarfile.open(fileobj=io.BytesIO(data)) as t:
        for src, dst in files.items():
            with open(out + "/" + dst, "wb") as f:
                f.write(t.extractfile(src).read())
print("   ok")
PY
rm -rf "$DEST/easyscreen_pi"
cp -r "$HERE/easyscreen_pi" "$DEST/"
install -m 755 "$HERE/guard.sh" "$DEST/guard.sh"                          # puts the old program back if an update fails
if [ -d "$HERE/freqs" ]; then rm -rf "$DEST/freqs"; cp -r "$HERE/freqs" "$DEST/"; fi   # local channels (FCC)
mkdir -p "$DEST/freqs"
[ -f "$HERE/community/learned.json" ] && cp "$HERE/community/learned.json" "$DEST/freqs/learned.json"   # community police-gear list
cat > /usr/local/bin/easyscreen-pi <<EOF
#!/bin/sh
cd $DEST && exec $DEST/venv/bin/python -m easyscreen_pi "\$@"
EOF
chmod +x /usr/local/bin/easyscreen-pi
if [ ! -f /etc/easyscreen-pi.conf ]; then
  cp "$HERE/easyscreen-pi.conf" /etc/easyscreen-pi.conf
  ROOT=$(cd "$HERE/.." && pwd)
  BR=$(git -c safe.directory="$ROOT" -C "$ROOT" rev-parse --abbrev-ref HEAD 2>/dev/null || echo main)
  case "$BR" in
    merge-test|test-branch) printf '\n[update]\nbranch = %s\n' "$BR" >> /etc/easyscreen-pi.conf ;;
  esac
fi
mkdir -p /var/lib/easyscreen-pi

# Local radio channels: pi/freqs comes from GitHub (rebuilt monthly). If the state in /etc/easyscreen-pi.conf has no
# file yet, build it here from the FCC's database (several hundred MB download, a few minutes on a Pi 3; at home).
ST=$(sed -n 's/^state *= *\([A-Za-z][A-Za-z]\) *$/\1/p' /etc/easyscreen-pi.conf | head -1 | tr a-z A-Z)
if [ -n "$ST" ] && [ ! -f "$DEST/freqs/$ST.json.gz" ]; then
  echo "== radio channels for $ST (from the FCC)"
  /usr/local/bin/easyscreen-pi freqs download "$ST" || echo "   couldn't build them now; run later: sudo easyscreen-pi freqs download $ST"
fi

echo "== service"
cp "$HERE/easyscreen-pi.service" /etc/systemd/system/
systemctl daemon-reload
systemctl enable easyscreen-pi >/dev/null
systemctl restart easyscreen-pi

cat <<'EOF'

Installed. Next:
  1. Pair with the display (once). Display linked to the detector, then on it: Menu > Pair phone. Here:
       sudo systemctl stop easyscreen-pi && sudo easyscreen-pi pair && sudo systemctl start easyscreen-pi
  2. Check it:   journalctl -u easyscreen-pi -f      (Ctrl-C to stop watching)
     Phone page:  http://easyscreen-pi.local  (set its password first if the installer page didn't:
                  sudo easyscreen-pi web-password)
     SDR levels: sudo systemctl stop easyscreen-pi && sudo easyscreen-pi sdr
  3. Protect the SD card from the car cutting power (do this LAST, after pairing):
       sudo raspi-config nonint do_overlayfs 0 && sudo reboot
     Changes after that are forgotten at every restart. To change settings or pair again later:
       sudo raspi-config nonint do_overlayfs 1 && sudo reboot
EOF
