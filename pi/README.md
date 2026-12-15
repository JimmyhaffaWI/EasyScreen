# EasyScreen Pi box (test)

An optional add-on to the [Spotter](../docs/SPOTTER.md). A Raspberry Pi reads the Spotter over USB, listens with an
RTL-SDR for public-safety radio and Band 14 LTE transmissions, and sends all of it to your EasyScreen display over
one Bluetooth link.

```
Spotter (ESP32) ── USB ──> Raspberry Pi 3 + RTL-SDR ── Bluetooth ──> EasyScreen display <── Bluetooth ── Detector
```

The display stays in charge. If the Pi is off, still starting up or broken, the detector and your phone keep working.
After about 15 seconds without the Pi, the Spotter links to the display directly again. The display has one Bluetooth
spot for add-ons: with the Pi box, the Pi uses it.

## What you need

- Raspberry Pi 3 (or later), a 16 GB+ microSD card, and a car USB supply that gives 2.5 A
- The Spotter (an ESP32 flashed with Spotter **0.1.2 or later** from the installer's Spotter tab), plugged into the Pi
- An RTL-SDR such as the Nooelec NESDR Smart v5, with an antenna for 700–800 MHz (the bundle's telescopic antenna, or
  a mag-mount cut for ~790 MHz, about 9 cm per element)
- The display on EasyScreen 1.3.0 or later

## Set it up from the installer page (easiest)

On the EasyScreen installer page, open the **Spotter add-on** tab, card 5 "Raspberry Pi box":

1. **Write the OS with Raspberry Pi Imager.** Choose Raspberry Pi OS Lite (64-bit) and say **No** to customising it. A
   web page can't write an operating system image to a card, so this is the only step outside the page.
2. **Fill in the page's form** (home Wi-Fi, a Pi password, where you drive) and click **Write setup to the SD card**.
   The page writes `user-data` and `network-config` (cloud-init files) to the card's `bootfs` drive. Or download them
   and copy them there yourself.
3. **First start, at home:** the Pi joins your Wi-Fi, installs EasyScreen from GitHub (about 15 min), then waits.
4. **In the car:** open Menu › Pair phone on the display. The Pi pairs by itself (`auto_pair`). If "Protect the SD card"
   was ticked, it then turns on the read-only mode and restarts once (`auto_protect`).

If the first start goes wrong, the install log is in `/var/log/easyscreen-install.log` (log in with the user and
password from the form: `ssh <user>@easyscreen-pi.local`).

## Set it up by hand

1. **SD card.** Use Raspberry Pi Imager to write **Raspberry Pi OS Lite (64-bit)**. In its settings (the gear), set a
   user name and password, your home Wi-Fi, and turn on SSH.
2. **Log in.** Start the Pi at home and run `ssh <user>@<pi-name>.local` from your computer.
3. **Install:**
   ```
   sudo apt install -y git
   git clone -b test-branch https://github.com/JimmyhaffaWI/EasyScreen.git
   sudo EasyScreen/pi/install.sh
   ```
4. **Pair with the display (once).** (The service also pairs by itself with the first display it finds in pairing
   mode, `auto_pair = yes`; this command does it now and tells you how it went.) Make sure the display is linked to the detector, then on it open
   Menu › Pair phone. On the Pi:
   ```
   sudo systemctl stop easyscreen-pi && sudo easyscreen-pi pair && sudo systemctl start easyscreen-pi
   ```
5. **Check it.** Run `journalctl -u easyscreen-pi -f`. You should see "Spotter on /dev/serial/…", "linked to display …",
   and rtl_power starting. On the display, Menu › Diagnostics shows **"Pi box (roof): N hits"**.
6. **Protect the SD card (do this last).** The car cuts power without shutting the Pi down. A read-only system can't
   be damaged by that:
   ```
   sudo raspi-config nonint do_overlayfs 0 && sudo reboot
   ```
   After this, changes are forgotten at every restart. To change settings, update or pair again, first run
   `sudo raspi-config nonint do_overlayfs 1 && sudo reboot`, make the change, then turn it back on.

To update, turn off the read-only mode, then run `cd EasyScreen && git pull && sudo pi/install.sh`.

## What it reports

| On the display | Means | Alerts on its own? |
|---|---|---|
| Spotter hits (Police, Road cam, Fleet, Camera) | Passed through unchanged from the Spotter | the Spotter's own rules (best ≥ 70) |
| **Band 14** "Band 14 uplink (FirstNet / AT&T)" | An LTE device on Band 14 is transmitting nearby. Police, fire and EMS FirstNet modems use it, but so do ordinary AT&T phones | no (score 50) |
| **Police** "700 MHz public-safety radio TX" | A radio is transmitting on the 700 MHz public-safety channels (799–805 MHz) | no (score 60) |
| **Police** "800 MHz public-safety radio TX" | A radio is transmitting on the 800 MHz public-safety channels (806–813.5 MHz). Utilities and businesses also have some channels here | no (score 60) |

The SDR levels are relative: "+14 dB" means 14 dB above that band's usual level where you are. The Pi learns the
usual level over about a minute and keeps updating it. Every burst has to rise 10 dB above that level.

- **Band 14:** the burst has to be at least 150 kHz wide (LTE is wide) and show up in 2 of 3 sweeps.
- **700 and 800 MHz radio bands:** one 50 kHz bin in one sweep is enough. A P25 radio uses a single 12.5 kHz channel
  and may only key up for a couple of seconds.

In both cases, if the band right next to it is louder, the burst isn't counted. For Band 14 that's usually your own
phone on Verizon's Band 13; for 800 MHz it's T-Mobile's uplink.

Whether the radio bands mean anything depends on your area's police radio system: look up your county on
radioreference.com. In Wisconsin, Milwaukee's system and the statewide WISCOM 800 (rolling out from 2027) use
700/800 MHz. Agencies still on VHF (150–160 MHz) won't show up here yet. You can add your own bands in
`/etc/easyscreen-pi.conf`. A band can also list a radio system's exact transmit channels (`channels = ...`, each
repeater frequency from radioreference.com minus 45 MHz on 800). Then only those channels count, which cuts out
utilities and businesses sharing the band. `dane800` (the Madison area) is an example: to use it, set
`bands = band14_ul, ps700, dane800`.

## Tuning

- `sudo easyscreen-pi sdr` prints each band once a second. Stop the service first.
  - "floor" jumping around a lot: lower `gain`.
  - Never above +5 dB, even next to a busy road: raise `gain`, or check the antenna.
- `threshold_db` (10) and `min_width_khz` (150) trade false alarms against misses.
- `sudo easyscreen-pi spotter` shows the Spotter's raw lines. Stop the service first.

## Troubleshooting

- **"not paired with a display yet"**: run step 4.
- **"display … not advertising"**: the display only shows itself while it's linked to the detector.
- **Pairing fails**: is the display in Menu › Pair phone? If it still fails, pair by hand. Run `bluetoothctl`, then
  `agent NoInputNoOutput`, `default-agent`, `scan on`, wait for "…Display", then `pair <address>`, then `quit`. Next,
  run `sudo easyscreen-pi pair` once to save the address.
- **"rtl_power not found" / "no RTL-SDR plugged in"**: run `sudo apt install rtl-sdr`, check the dongle, then
  restart the Pi (the installer blocks the TV driver that grabs the dongle).
- **Both the Spotter and the Pi show on the display, or they swap**: the Spotter is older than 0.1.2. Flash it from
  the installer's Spotter tab.

## Files

- `easyscreen_pi/` is the program:
  - `spotter.py`: USB
  - `sdr.py`: rtl_power and the burst detector
  - `display.py`: Bluetooth
  - `hub.py`: what goes to the display
- `install.sh`, `easyscreen-pi.service`, `easyscreen-pi.conf` (every setting, with notes)
- Tests: `test/pi/run.sh` (no Pi needed: a fake Spotter, a fake rtl_power and a fake Bluetooth stack)
