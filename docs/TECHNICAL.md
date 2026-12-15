> **Folder layout:** one firmware tree for every board: shared code in `src/core/`, one folder per display in `src/boards/<board>/`, one PlatformIO environment per board, all built from the repository root. See "Repository folders and building" below and [BOARDS.md](BOARDS.md).

# EasyScreen: a simple display for your radar detector

A small touch-screen display for radar detectors (Uniden R4 / R4W / R8 / R8W / R9 / R9W and, early, the Radenso DS1), over Bluetooth LE. It shows the detector's
alerts in a layout modelled on the detector's own screen, and can relay the detector to a phone app (for example HighwayRadar)
at the same time. Runs on the 2.8" "CYD" (ESP32-2432S028R) and, as an experimental port, the LilyGO T4-S3 AMOLED.
A browser-based tool (`tools/`, built into `R8-CYD-Tool.html`) flashes the firmware and changes every setting over USB.

> **Unofficial.** This project is not made, endorsed or supported by Uniden. "Uniden", "R8", "R9" and the other names are the
> property of their owners. The Bluetooth protocol was worked out by watching the detector's behaviour.
> **Use at your own risk.** Radar detectors are restricted or illegal in some places, and a display must never distract you from driving.
> The R9/R9W and T4-S3 support is untested on real hardware.

## Repository folders and building
One firmware for every supported display: a shared core, a thin layer per board, and one PlatformIO environment per board
(the layout and the interface between the two are in [BOARDS.md](BOARDS.md)).

| Folder | Contains |
|---|---|
| `src/core/` | everything that is not display or touch code: BLE link, phone relay, protocol parsers, settings, drive log, diagnostics, USB console, Wi-Fi update (`app.cpp` is the entry point) |
| `src/boards/cyd/` | CYD 2.8" (ESP32-2432S028R): `board.h`, TFT_eSPI screens (`cyd_ui.h`), resistive touch, car-brand and Dodge pictures, the two-slot partition table |
| `src/boards/t4s3/` | LilyGO T4-S3 (2.41" AMOLED): `board.h`, native LVGL screens (`t4s3_ui.h`), panel/touch glue, LVGL config and fonts |
| `lib/`, `lib_t4s3/` | NimBLE-Arduino 1.4.3 (vendored, pinned, with bounded GATT waits), LilyGO AMOLED driver (vendored) |
| `test/` | host-side tests of the core (`test/host_test.cpp`) |
| `tools/` | installer page builder, release image and manifest scripts, PC-side tools |
| `cyd/`, `cyd_classic/`, `cyd_vortex/`, `t4s3/` | release files only: `dist/` (ready-to-flash images, the Wi-Fi update files and `latest.json`) and `tools/` (the installer page's board entry). No source |
| `.github/workflows/` | CI (build every board, run the host tests) and the release workflow |

Open `dist/EasyScreen-1.03.html` (Chrome or Edge), plug the display in, pick your board in step 3 and follow the steps. One page serves both screens.
Shared notes live in `docs/`.

### For developers
Run PlatformIO from the repository root: `pio run -e t4s3_demo` (or `t4s3`, `cyd`, `cyd_demo`, `cyd_test`); add `-t upload` to flash. Every
build also writes `<env>-full-0x0.bin` (merged image for USB and the installer) and `<env>-update.bin` (app only, for Wi-Fi
updates) next to `firmware.bin` in `.pio/build/<env>/`. Paths in the rest of this document are relative to the repository root.
Host tests: `g++ -std=c++11 -Wall -Wextra -I src/core test/host_test.cpp -o /tmp/r8test && /tmp/r8test`.
To rebuild the tool page: `python tools/make_tool.py`. It reads each board's `<board>/tools/board.json`, `board_info.html` and `<board>/dist/*.bin`.

### Releases and the files displays read
**One version number.** `FW_VERSION` in `src/core/diag.h` is the only place to change it. The installer page takes its
version from it (firmware 1.3.0 = EasyScreen 1.03, 1.3.1 = 1.03.1; `tools/make_tool.py` names the page
`dist/EasyScreen-<version>.html`, removes the older page and points `index.html` at the new one).

**Releasing is automatic.** Raise the version and push to main: `python tools/bump_version.py patch` for a small update
(1.3.0 -> 1.3.1), `minor` for a big one (1.3.x -> 1.4.0). On every push to main the release workflow checks whether
`v<FW_VERSION>` is already released; if not, it builds every board, publishes the GitHub Release (that creates the tag)
and commits the new files below to `main`. A push that leaves the version alone publishes nothing. A tag pushed by hand
also works, but it must be the same number (the workflow stops if it isn't).

`.github/workflows/release.yml` builds every board and publishes a GitHub Release with, per board,
`<board>-full-0x0.bin`, `<board>_demo-full-0x0.bin`, `<board>-update.bin`, `<board>_demo-update.bin` and `<board>-latest.json`.
For a plain `vX.Y.Z` release (no `-rc1` suffix) it also commits the same files to `<board>/dist/` on `main` (and rebuilds the installer page).
CYDs in the field read `https://raw.githubusercontent.com/<owner>/EasyScreen/main/cyd/dist/latest.json` and the `-update.bin`
next to it, so `cyd/dist/` stays where it is and keeps its format; that commit is how it stays current. The Classic and
Vortex CYD builds report `cyd_classic` and `cyd_vortex` and read `cyd_classic/dist/` and `cyd_vortex/dist/`, which the release
fills the same way (until the first release there is no manifest there and Software Update says so). Run
`python tools/make_manifest.py <board>` by hand to do the same for a local build (copy the four files into `<board>/dist/` first).

## License and credits
The project's own code is licensed under the **GNU General Public License v3.0** (see `LICENSE`). Copyright is held by the project author.
* `lib_t4s3/LilyGo-AMOLED` - LILYGO AMOLED driver, MIT License (see the LICENSE file in that folder).
* Uses [TFT_eSPI](https://github.com/Bodmer/TFT_eSPI) (Bodmer) and [SensorLib](https://github.com/lewisxhe/SensorLib) (lewisxhe, MIT), fetched by PlatformIO
  at build time under their own licenses, and [NimBLE-Arduino](https://github.com/h2zero/NimBLE-Arduino) (h2zero, Apache-2.0), vendored in `lib/NimBLE-Arduino` (v1.4.3, with bounded GATT waits).
* The car-brand logos in `src/boards/cyd/brands.h` and the Dodge logos in `src/boards/cyd/custom_logo*.h` are trademarks of their respective owners. They are
  included only so a driver can show their own car's badge, for personal, non-commercial use, and are **not** covered by the GPL.
  If you are a rights holder and want a logo removed, open an issue. Delete `src/boards/cyd/brands.h` to build without them.
* The thumbs-up mascot in `tools/jimmy_logo.svg` is an original drawing.

# R8W display for the CYD (ESP32-2432S028R)

Shows a Uniden R8W's live data on the 2.8" CYD in a layout modelled on the detector's own screen:
speed box, direction arrow, band, frequency, 8-segment signal bar. Receive-only: it never writes to the detector.

## Quick start

1. Install [PlatformIO](https://platformio.org/) (VS Code extension or CLI).
2. **Demo first** (no detector needed; cycles through K, Ka, X, speed camera, laser, two simultaneous alerts):
   `pio run -e cyd_demo -t upload`
3. **Real thing:** `pio run -e cyd -t upload`, then `pio device monitor`.
   The serial log prints every BLE device it sees. Put the R8W in range and powered; when you spot it,
   optionally pin it in `platformio.ini` with `-DR8_ADDRESS=\"AA:BB:CC:DD:EE:FF\"`.
   (By default it matches any device whose name contains "R8" or "Uniden".)

## If the screen looks wrong

| Symptom | Fix (in `platformio.ini` build_flags) |
|---|---|
| Colours inverted (white<->black) | already set: `-DTFT_INVERSION_ON=1` (this board needs it) |
| Red and blue swapped | add `-DTFT_RGB_ORDER=TFT_RGB` (the library default is already BGR, so `TFT_BGR` changes nothing). Note: on an inverted panel, red looks cyan and can be mistaken for a red/blue swap, so fix inversion first. |
| Upside down | add `-DTFT_ROT=3` |
| White/blank screen | try `-DILI9341_DRIVER=1` instead of `-DILI9341_2_DRIVER=1` (or `ST7789_DRIVER` on some two-USB boards) |

## Screen states

- **Alert:** red speed-box border, arrow (front = up, rear = down, side = left/right), band, frequency (amber), signal bar lit up to strength 1-8. Muted alerts are dimmed and flagged in the status line.
- **Speed camera:** "SPEED CAM", distance in feet, posted limit.
- **Clear:** green "CLEAR" and battery voltage.
- **Searching / no data:** shown when the BLE link is down or telemetry stops. Alerts are cleared when the link drops.

## If it says "NO DATA" while linked

"Linked" means the Bluetooth connection is up; "NO DATA" means no telemetry packet has been parsed for 5 s.
The bottom of the screen then shows `linked - waiting for data   ok:N bad:M` (packets parsed / rejected) and the last raw
packet received. The serial log (`pio device monitor`) shows what happened during connect:
- `[ble] subscribe ...` results; if either fails, the firmware retries after requesting pairing (`secureConnection`).
- an initial read of both characteristics, and a polling fallback (once per second) if no notifications arrive within 4 s.
- `[tel] #n ...` for the first packets, then every 30th.
Keep the phone app (HighwayRadar / Uniden) closed during this test; the detector probably serves one connection at a time.
If `bad` climbs, send the raw packet text so the parser can be adjusted.

## Relay: use HighwayRadar (or another phone app) at the same time

The detector accepts only one Bluetooth connection, so the CYD holds it and also presents itself to the phone as a copy of
the detector (same name, same services and characteristics). It passes the detector's data through to the phone.
On the phone app, pick the CYD in its device list instead of the detector (in HighwayRadar: Uniden > Rescan for devices).
The status line shows `+PHONE` while a phone is connected.
- Writes from the phone (mute, lockouts, settings) are forwarded to the detector. Build with `-DRELAY_FORWARD_WRITES=0`
  for one-way data only, or `-DRELAY=0` to turn the relay off entirely.
- The CYD remembers the detector (address, name, device info) after the first successful link. At power-up it then starts
  advertising to the phone immediately and connects straight to the detector without scanning, so it normally wins the race
  against the phone. If the detector link drops, phones are disconnected (no stale alerts) and reconnect on their own.
- For the CYD to win reliably, the phone should not know the real detector: in HighwayRadar tap Forget device, and remove it
  from iOS Settings > Bluetooth if it is listed there. Then connect to the CYD's copy once.
- Unverified: whether a given phone app accepts the copy.
- **Pairing mode.** Phones must pair (bond) with the display, and can only do so while it is in pairing mode: 3 minutes
  at power-up when no phone is paired, 2 minutes from menu > Pair phone or USB `!pair [seconds]` (`!pair 0` ends it).
  Every relay characteristic and CCCD needs an encrypted link; Pairing Requests outside pairing mode are refused in
  `src/core/relay_gate.c`; only encrypted, bonded links get notifications, reads and writes, and other links are dropped.
  Up to 4 phone bonds; detector bonds are never evicted. `!forgetphones` (menu > Forget phones) removes phone bonds,
  `!bonds` lists bonds and links. R/Tach reconnects by itself only to devices the phone has bonded with, so bonding is
  also what makes the automatic reconnect work. Details: [SECURITY_REVIEW.md](SECURITY_REVIEW.md).

## LilyGO T4-S3 build (2.41" AMOLED)
Environments `t4s3` (real) and `t4s3_demo` (fake alerts). Same BLE / relay / parser core as the CYD; the T4-S3 has its own
native LVGL 8.4 UI drawn at the panel's resolution (600x450 landscape or 450x600 portrait), no scaling:

- `src/boards/t4s3/t4s3_lvgl.*`: panel, touch and flush glue, adapted from kennygarreau/v1g2-t4s3 `LV_Helper` (MIT). All four rotations
  (the LilyGO library's `setRotation` also turns the touch controller), HUD mirror done in the flush callback.
- `src/boards/t4s3/t4s3_ui.h`: separate LVGL screens (idle, alert, menu, orientation, colours, diagnostics). A screen switch builds the
  new screen and deletes the old one. Buttons act on a tap only: a press that moved more than 30 px (a swipe) is ignored.
- `src/core/uniden_settings.h`: the detector's own display settings from Settings1 (frame colour, arrow / band colours, idle
  display Scan / Mode / Time, Scan Icon heart, left box, mph / km/h, Laser Gun ID, mute-memory bands, GPS). The last read
  is kept in flash so the screen matches the detector from power-up. Colours can be set manually instead (menu > Colours).
- Alerts: band, frequency, arrow, 8-segment bar, up to 4 alerts as rows, held 1.5 s after they end. MUTE / UNMUTE and
  LOCK OUT / UNLOCK (LOCK OUT only where the detector can lock out: X/K, Ka and MRCD only with Mute Memory = X,K,Ka, needs
  GPS). The buttons only log the command unless built with `-DUI_DETECTOR_WRITES=1`. Locked-out alerts are grey.
- Fonts: Montserrat (LVGL built-ins plus Montserrat Bold 32 / 56 / 100 generated with lv_font_conv, OFL, `src/boards/t4s3/fonts/`).

USB commands added on the T4-S3: `!shot` + `!shotrows a b` (screenshot; `python tools/shot.py out.png [--ui menu]` makes a
PNG, re-requesting rows the USB serial dropped), `!touchlog 1` (prints every touch: raw and LVGL coordinates, TAP / swipe
ignored), `!ui main|menu|orient|colors|diag|forget`, `!set orient 0..3` (landscape, landscape flipped, portrait, portrait
flipped), `!set hud 0|1`, `!set colsrc 0|1`, `!set frame 0..7`, `!set bpct 5..100`, `!set shot 0|1` (screenshot mode, not saved:
the demo build shows the detector model and a connected phone instead of the DEMO text, and a steady 62 mph), and in the
demo build `!demo <s>` (hold the demo at second s; -1 runs it) and `!alert <raw packet>`. `!set layout N` keeps its CYD meaning (0 normal, 1 flip, 2 HUD, 3 HUD flip).
ESP32-S3 images are flashed at 0x0 like the CYD ones. Uploads use 115200 (faster speeds failed on this board's USB).

## PC tool (R8-CYD-Tool.html)
Open `R8-CYD-Tool.html` in Chrome or Edge (no install). Connect to the COM port, flash the real or demo firmware (both are embedded; the flashing library downloads on first use), change every setting, and read/save the diagnostics log. Rebuild it with `python3 tools/make_tool.py real.bin demo.bin R8-CYD-Tool.html`. USB commands: `!ver !get !list !set bright|info|layout|link N !set acol I V !reboot !clearlog`.

## Diagnostics
Menu > **Diagnostics** shows the last event-log lines and counters (detector connects/drops, phone connects/drops, free memory), and has a **Wi-Fi log page** switch. With it ON, join the Wi-Fi network `R8CYD-LOG` (password `update123` on the CYD (T4-S3: `r8cyd-diag`)) on a phone or PC and open `http://192.168.4.1` for the full log, raw packets and a plain-text download (`/log.txt`). The page can also save your home Wi-Fi; the display then shows its home-network address too. The page switches itself off after 20 minutes.
The same log is on the USB serial port (115200 baud): send `l` for the full dump, `s` for a status line; a status line is printed every 30 s. The event log survives crashes and resets (not power loss) and records the reset reason at each boot.

## Mute button (removed)
The on-screen MUTE button was removed: it was linked to random HighwayRadar disconnects. The code is still behind `-DMUTE_BUTTON=1` but is off by default.

## Menu (touchscreen or the BOOT button)

| Action | Touch | BOOT button |
|---|---|---|
| Open the menu | tap anywhere on the main screen | hold ~0.7 s |
| Move to the next row | (tap a row directly) | short press |
| Change / select a row | tap the row | hold ~0.7 s |
| Close the menu | tap **EXIT MENU** | select **EXIT MENU** |

Rows: **Info Box** (opens a list: Speed, Voltage, Compass, and **Car brands**, a paged alphabetical picker of 72 logos: the 70 brands plus your Dodge and Dodge R/T images), **Brightness** (5 / 15 / 30 / 50 / 75 / 100 %), **Color Settings** (opens a page: tap a band to cycle its colour through
Red, Blue, Green, Orange, Yellow, White, Violet; the last row, Clear text, sets the colour of the idle "CLEAR" label or turns it Off; BACK returns), **Screen Layout** (opens a list: Normal, Flip = upside down, HUD = mirrored, HUD flip = mirrored and upside down), **Radar Link** on/off,
**Calibrate Touch**, **EXIT MENU**.
Default arrow colours: X red, K yellow, Ka blue, MRCD/MRCT red (RT3/RT4 follow them), Gatso/camera red (colours the
SPEED CAM label; camera warnings have no arrow), Laser red. POP bands follow their base band. Muted alerts are dimmed.
- The menu stays open until you choose EXIT MENU (no idle timeout).
- The real build also closes the menu if an alert or camera warning arrives, so it can't hide one.
  The demo build never auto-closes (its fake alerts never stop). Override with `-DMENU_CLOSE_ON_ALERT=0` or `1`.
- The menu is never mirrored; in the Flip layouts it is drawn upside down so it reads the right way up (touch is adjusted to match).
  HUD layouts apply to the main screen when you close the menu.
- Brightness and mirror are remembered across power cycles.
- **Radar link OFF** stops scanning and drops the Bluetooth connection, which frees the detector for another app
  (e.g. HighwayRadar on your phone). It is always ON again at power-up.
- Don't hold BOOT while pressing RESET or powering up: that puts the ESP32 in flashing mode.

### Touch calibration
If touches don't line up, open the menu (touch, or hold BOOT) and choose **Calibrate Touch** (use BOOT short press /
hold if touch is too far off to hit the row). Tap the four crosshairs in turn with a fingertip. This measures scale,
offset and any flipped or swapped axes for your panel and stores the result in flash (all builds share it). A dot then
follows your finger so you can check it; press BOOT to finish. BOOT cancels at any point and keeps the old settings.

`cyd_test` shows the same magenta dot and prints raw/mapped values on serial, using the stored calibration.
Before any calibration a default mapping is used; `-DTOUCH_FLIP_X`, `-DTOUCH_FLIP_Y`, `-DTOUCH_SWAP_XY` adjust that
default (see `src/boards/cyd/touch.h`).

### Info box and idle scan bar
The left box can show speed (mph), battery voltage, a compass (needle plus the heading text) or a logo. With no alerts the
right panel shows an animated "SCANNING" bar instead of the voltage; voltage still appears in the status line.
**Dodge** and **R/T** show (without the outline box) two logo images supplied by the owner (converted with `tools/make_logo.py`, slots 1 and 2).
To change them: `pip install pillow`, then `python tools/make_logo.py my_image.png 1` (or `2`; optional `--crop x0,y0,x1,y1`),
rebuild and flash. White or transparent backgrounds become black.
The car-brand logos come from two collage images cut up by `tools/make_brands.py collage1.jpg collage2.jpg` (writes `src/boards/cyd/brands.h`);
the sharper second collage is used except where its logos had visible errors. With no image in a slot, a generic car icon is shown.
Rename the labels in `IB_NAME` in `src/core/core.h`.

## HUD / mirror mode (windshield reflection)

Choose **Screen layout > HUD** in the menu to flip the picture left-to-right (HUD flip also turns it upside down; Flip only turns it upside down).
To start in mirror mode on a fresh board, add `-DHUD_MIRROR_DEFAULT=1`.
The flip is done by the display controller, so it costs no speed or memory.

Check it with `cyd_test`: it shows a "TOP-LEFT" label in the top-left corner and "RIGHT ->" in the bottom-right.
With mirror ON everything should be flipped left-to-right. If it comes out **upside down** instead, build with
`-DHUD_MIRROR_ROT=5` (or `7` if you also set `-DTFT_ROT=3`).

For a HUD, lay the board flat on the dash, screen up, and use a dark/low-reflection pad under it.

## Other Uniden models (R8, R4, R9)
The scan accepts names containing "R8" or "Uniden", or starting with "R4" / "R9". Other models are untested here. The parser is
tolerant of shorter packets and of alerts with no direction field (no arrow is drawn). If an alert can't be parsed it is shown as a
generic "ALERT" instead of being ignored. If a model doesn't connect or shows no data, the diagnostics page and the raw packet
text on screen show what it sends.

## Radenso DS1 (early)

Built in with `-DDETECTOR_DS1=1` (on in the T4-S3 builds). From our own captures: the DS1 advertises as `DS1@xx` with a
random static address starting `e0:00:01`, uses the same GATT services and characteristics as the Uniden detectors,
pairs the same way (BT pairing mode, "just works"), and sends the same text formats. A laser alert looks like
`1,00,LASER,5,0,00.0000,0,1&0&0&0` (mute field 2 when muted) and idle telemetry like `00.0&0&0,0,0,D&0&14`. It doesn't
notify, so the display reads it once a second. `BTreqMUTE:0/1` works. Packets are parsed in `src/core/ds1_protocol.h`.
Settings writes are off unless built with `-DDS1_WRITES=1`. Not yet seen: radar alerts, lock-out (`BTreqMMEM`), GPS data.

The display uses a random static address of the same `e0:00:01` form, because the phone app only lists devices with it.

### Display address and the Android apps
Some Android apps pick which devices to list by Bluetooth address, and they disagree (see [R8WLINK_NOTES.md](R8WLINK_NOTES.md)):
R/Tach lists by name and accepts any address; Radenso Nexus needs `E0:00:01:...`; Highway Radar lists Unidens only at
`E0:00:00:00:xx:xx` and DS1s only at `E0:00:01:xx:xx:xx` (name ignored). iOS apps can't see addresses.
The T4-S3 uses one fixed DS1-style address (`DETECTOR_ADDR_DS1=1`, default): R/Tach, Nexus and Highway Radar's DS1 mode work; Highway
Radar's Uniden mode doesn't list it. `-DDETECTOR_ADDR_DS1=0` uses a Uniden-style address instead (the reverse), and changing the address
clears all pairings once. Changing the address per linked detector is avoided because phones would have to re-pair after every switch.
Options: (1) ask the Highway Radar developer to also list `*@Display`; (2) advertise two fixed identities at once using the
ESP32-S3's multiple advertising sets (needs bonding tests); (3) keep the build option and document the tradeoff.
CYD note: on the classic ESP32, `BLE_OWN_ADDR_RANDOM` also turns on rotating private addresses, so phones may fail to reconnect;
the detector-style address is therefore T4-S3 only.

## Protocol notes

Parser follows <https://github.com/JeremyWhittaker/unidenr8_bluetooth/blob/main/docs/PROTOCOL.md>.
Test it on a PC: `g++ -std=c++11 -I src/core test/host_test.cpp -o r8test && ./r8test`.

Not verified on hardware (the source repo's author only has a non-W R8, and active alerts were captured by another project on an R8W):
- The speed value's unit (assumed mph). Compare against your speedometer.
- The side-arrow meaning for direction `S`, and how the detector's own display draws it.
- Whether the R8W accepts a second BLE connection while the Uniden phone app is connected. Likely one at a time.
- Whether the R8W requires pairing before it allows notifications.

## What we've learned on hardware (R8W, R4W)

Observed with this firmware on an R8W and an R4W, by watching the Bluetooth traffic and changing settings on the detector.
Items marked *(other docs)* come from the projects linked above and haven't been confirmed here yet.

**Connecting**
- A detector only pairs while it's in **BT pairing mode**. Otherwise pairing fails with SMP error 0x509 ("repeated
  attempts"). Once paired, it reconnects without pairing mode.
- A detector serves one phone-side connection at a time. Connect the phone to the display, never straight to the detector.
- The advertised name is `<model>@xx`, e.g. `R8W@xx` (two hex digits that differ per unit). The Device Information Model
  Number is a module ID; the model is the first field of the firmware revision (`R8W/...`).
- The R4W uses the same services and payloads as the R8W.

**Relaying to R/Tach**
- R/Tach only lists names whose part before `@` is a model it knows, so the display advertises `<model>@Display`.
- R/Tach subscribes to notifications faster than Android can queue them and some are dropped, so the display sends
  telemetry and alerts to a paired phone whether or not it subscribed.
- R/Tach crashed when relayed a settings notification shorter than the full table. The display never passes on a short
  settings value; it re-reads the full table instead.
- R/Tach only reconnects automatically to a device the phone has paired with, under the same name it used last.

**Settings**
- Writing a setting works: `BTreqSETC:<index>=<value>` on the command characteristic, answered with `RDrespACK`.
  Confirmed with byte 53 of Settings1, the display color (0 blue, 1 amber, 5 red).
- Settings offsets the display reads are listed in `src/core/uniden_settings.h`. Byte 53 is confirmed by changing the setting
  and comparing Settings1 before and after; the others are being confirmed the same way.
- Other replies seen: `RDrptDURL:<firmware url>` (answer to `BTreqGWURL:`), `RDrptWIAP:<Wi-Fi name>` (answer to
  `BTreqGWAP:`).

**Alerts and telemetry**
- A real laser alert (R8W laser test): `1,01,LASER,8,0,1,0,1&0&0&0`. The direction field is `0` (no arrow), the alert ID
  is `01`, and field 5 is the laser gun ID.
- The raw signal value goes well above 41: a strong Ka alert read 133 to 159 at 8 of 8 strength.
- Telemetry with no GPS fix: `11.9&0&0,0,0,D&0&4&C&N`. GPS status `D` means no fix, so the display shows `---` instead of 0.
- Mute field: 1 not muted, 2 muted, 3 mute memory (locked out), 4 auto mute memory. 5 and 6 *(other docs)*.
- Lock out and unlock *(other docs, not yet sent to a detector by us)*: `BTreqMMEM:1,<f>` / `BTreqMMEM:0,<f>`, where
  `<f>` is the frequency without the dot and last digit (24.1500 -> 24150), plus 5000 for MRCD. Lockouts are stored in
  the detector, so the display, the detector and R/Tach always agree.

This is a convenience display; the detector itself is the safety device.

## Valentine One Gen2 (CYD, `src/core/v1_protocol.h`)

The CYD (build flag `-DDETECTOR_V1=1`) can link to a Valentine One Gen2 over its built-in Bluetooth. It is found by name
(V1G2, "V1 Gen2", Valentine, V1C, "V1 ...") or by the advertised service `92A0AFF4-9E05-11E2-AA59-F23C91AEC05E`. No pairing.
The display subscribes to the two notify characteristics (`92A0B2D4...` short, `92A0B4E0...` long), writes to `92A0B6D4...`, and sends
`reqVersion` (0x01) and `reqStartAlertData` (0x41). Frames are `AA dest orig id len payload checksum AB`; `len` includes the checksum, which
is the byte sum from `AA` through the payload. A frame is only accepted when length, checksum and end byte agree (payloads can contain `AA`).

- `0x31 infDisplayData`: soft-mute bit (aux0 bit 0) and the laser band bit in the band/arrow images.
- `0x43 infAlertData`: one row per packet, `(row<<4)|count`, frequency in MHz, front and rear signal (0..255, mapped to 1..8 bars), band and
  arrow bits, aux (priority, junked). A table replaces the previous one only when row == count arrives; count 0 means all clear.
- Mute sends `reqMuteOn` (0x34) / `reqMuteOff` (0x35). Lock-out and settings from the display are not implemented.
- Phone relay: while a V1 is linked the display advertises "V1G2 Display" (the V1 service id in the advertisement, full name in the scan
  response) and hosts the same four characteristics. Raw notification bytes from the V1 are passed to every authorized phone unchanged
  (short to short, long to long) and phone writes are passed to the V1 unchanged (log lines `[v1] phone wrote ...`). Same security as
  the Uniden relay: only bonded, encrypted phones, new phones only in pairing mode. Phone apps that expect an unencrypted V1 may need to bond first.

The layout was taken from the open-source Radar-Auto project's description of the protocol; the code here was written separately.
Parser tests: `g++ -std=c++17 -I cyd/src cyd/test/v1_test.cpp -o /tmp/v1_test && /tmp/v1_test` (37 checks). Not yet tested on a real V1.

## Escort / Beltronics / Cobra (in the shipping builds; awaiting hardware verification)
`src/core/escort_protocol.h` (with `escort_keys.h`) is our own implementation of the Escort Bluetooth protocol: the BLE GATT layout (service and characteristic ids), packet framing and a stream parser, the challenge-and-answer login (XTEA, 35 rounds), command and reply ids, and readers for the settings, model and alert replies. `test/esc_test.cpp` tests it on a PC. It is compiled into the shipping builds (`DETECTOR_ESCORT=1` in `[core]`) and listed in the installer for the four models that log in from a third-party client (MaxCam 360c, Max 4, Cobra RAD 700i, RAD 490i); end-to-end verification on our own hardware is still pending.

Sources and provenance:
- **Framing, login, command ids:** the reverse-engineering project https://github.com/qoq/esclib.github.io (AGPL-3.0, "qoq"). We credit it, and the login keys in `escort_keys.h` are the values it published.
- **GATT service/characteristic ids** (the `esc::uuid` namespace), **the alert decode, the family-byte behaviour and the Cobra findings:** https://github.com/vortexopenclaw/radar-detector-protocols (MIT code / CC BY 4.0 docs), obtained by **passively observing the Bluetooth traffic of real detectors**. Only the radar path is kept (`ESCORT_SERVICE`, `ESCORT_LIVE_TX`/`_RX`, the Cobra service id, and the standard Device Information service); other characteristics some models expose (camera, Wi-Fi, etc.) are left out by policy.

**Verified alert decode.** The alert record layout is now decoded and tested (`esc::decodeAlert` / `esc::alerts`, with `esc::Alert`, `esc::bandName`, `BAND_*`, `DIR_*`): band `(r2 & 0x1F) >> 2`, frequency `((r2 & 0x03) << 14) | ((r1 & 0x7F) << 7) | (r0 & 0x7F)` MHz, strength from r3 (short `82` form) or r3/r4 with an arrow in r3 bits 5–6 (long `A9` form), laser pulse rate in the frequency field on Cobra, and band-byte bit 5 clear = the detector suppressing/locking out that alert. `test/esc_test.cpp` checks these against captured sample frames. This is the piece that was the main blocker; it is confirmed on real detectors (Redline 360c, MAX 360c MKII, MaxCam 360c, Max 4, Cobra RAD 700i/490i).

**Cobra.** Verified: a Cobra RAD 490i advertises `COBRA_IRADAR_SERVICE` but exposes the *same* Escort characteristics inside it (`b5e22dea` write, `b5e22deb` notify) and speaks the identical F5 protocol. So Cobra is genuinely level with Escort now — same code path, same alert decode. Identify Cobra vs Escort by name or service id, **not** by the F5 95 family byte (it is `0x00` on every Escort and the RAD 490i, `0x03` on the RAD 700i — it does not encode the brand; an earlier version of this module wrongly treated it as a brand code, now corrected). The Escort M2 dash cam also advertises the Cobra service id but is not a detector (no `b5e22dea`/`b5e22deb` pair); filter it out.

**Cobra RAD 490i settings and markers (new in 0.7.1, reference only — no settings UI yet).** The RAD 490i's full settings map is now verified and recorded in `esc::cobra` (`escort_protocol.h`): sensitivity, brightness, auto-mute, voice, units, cruise/over-speed alert, language, detail, screen saver, quiet drive, K-low-band enable and caution area. Cobra uses the same `RQ_SETTING_SET 0x83`/`RS_SETTINGS 0x8A` commands as Escort but its own numbers and values, so a Cobra must use the `esc::cobra::CST_*` table, not the Escort `ST_*` one. GPS markers (red-light camera, speed camera, speed trap) write with `RQ_MARKER_SET 0x93` and echo on `RS_MARKERS 0x97`; at login the detector reports which switches it has via `RS_BAND_MASK 0x8F` and `RS_MARKER_MASK 0x9B`. Two rules the app follows: always write back every bit you read (markers keep an undocumented bit 4 set; band/marker blocks are written whole), and don't expect the detector to skip a write of a value that's already set. **Band-label correction:** in the band-enable block, `b0` bit 1 is **K band, not Ka**, on the RAD 490i and the Escort Max 4 (and the RAD 700i's old "Ka" label for that bit was also wrong). This is the band-*enable* mask only; the `BAND_*` codes decoded from a live alert record are a separate, unchanged mapping.

Still missing before more of this is usable:
- The withheld pre-login step on the Redline 360c and MAX 360c MKII (a third-party client pairs and subscribes but gets no login reply without it). The MaxCam, Max 4 and Cobra models log in end-to-end from a third-party client. The MAX 360c MKII additionally needs a bonded, encrypted link (numeric-comparison pairing) before it accepts the account write — without the bond the write fails with ATT error `0x05` and it stays silent (0.7.1).
- No unmute on the Redline; several model-specific quirks (see the source repo's per-model notes).
- End-to-end verification on *our* hardware. The protocol is compiled in (`DETECTOR_ESCORT=1`) and the four logging-in models are in the installer, but no unit has been confirmed on our boards yet.
- A settings/marker control UI (the RAD 490i map above is wired as reference constants only; nothing drives them yet).

Provenance: the GATT ids, alert decode, family-byte behaviour, Cobra characteristics and the RAD 490i settings/marker maps are from **[vortexopenclaw/radar-detector-protocols](https://github.com/vortexopenclaw/radar-detector-protocols)** (MIT code / CC BY 4.0 docs), captured from real detectors; this folds in through their 0.7.1 release. The login/XTEA and keys remain from qoq (AGPL-3.0) — that repo deliberately does not publish keys or the login computation. Licensing note unchanged: resolve the qoq AGPL terms before shipping anything built on its code.
