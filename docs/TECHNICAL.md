> **Folder layout:** one firmware tree for every board: shared code in `src/core/`, one folder per display in `src/boards/<board>/`, one PlatformIO environment per board, all built from the repository root. See "Repository folders and building" below and [BOARDS.md](BOARDS.md).

# EasyScreen: a simple display for your radar detector

A small touch-screen display for radar detectors (Uniden R4 / R4W / R8 / R8W / R9 / R9W and, early, the Radenso DS1), over Bluetooth LE. It shows the detector's
alerts in a layout modelled on the detector's own screen, and can relay the detector to a phone app (for example HighwayRadar)
at the same time. Runs on the 2.8" "CYD" (ESP32-2432S028R) and, as an experimental port, the LilyGO T4-S3 AMOLED.
A browser-based tool (`tools/`, built into `R8-CYD-Tool.html`) flashes the firmware and changes every setting over USB.

> **Unofficial.** This project is not made, endorsed or supported by Uniden. "Uniden", "R8", "R9" and the other names are the
> property of their owners. The Bluetooth protocol was worked out by watching the detector's behaviour.
> **Use at your own risk.** Radar detectors are restricted or illegal in some places, and a display must never distract you from driving.
> The R9 (non-W) has not been tested separately but should work the same as the R9W.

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
  Up to 4 phone bonds; detector bonds are never evicted. The bond store holds 12 bonds on the T4-S3 (4 phones and up to
  8 detectors: Uniden, DS1, Escort; 5 notification settings each, about 1.3 KB more of the 20 KB settings partition
  than the CYD's 8 bonds, which is still well inside it) and 8 on the CYD. When there is no room to pair a new detector (the store is
  full and every bond is a detector's or a phone connected right now) the display says so instead of failing
  silently: the picker shows "Display memory full. Forget a detector.", the status line "Memory full", and the log
  "bond store full". `!forgetdet <addr>` frees one (`!bonds` lists them; there is no on-screen way yet). A build with
  the smaller store can't read more than 8 bonds: forget extras before going back to an older build. `!forgetphones` (menu > Forget phones) removes phone bonds,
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
Open `R8-CYD-Tool.html` in Chrome or Edge (no install). Connect to the COM port, flash the real or demo firmware (both are embedded; the flashing library downloads on first use), change every setting, and read/save the diagnostics log. Rebuild it with `python3 tools/make_tool.py real.bin demo.bin R8-CYD-Tool.html`. USB commands: `!ver !get !list !set bright|info|layout|link N !set acol I V !reboot !clearlog`, and for connection tests `!pick <addr> !drop !linkstats !trace on|off` (see Connection reliability below).

## Diagnostics
Menu > **Diagnostics** shows the last event-log lines and counters (detector connects/drops, phone connects/drops, free memory), and has a **Wi-Fi log page** switch. With it ON, join the Wi-Fi network `R8CYD-LOG` (`CROWPANEL-LOG` on the CrowPanel; each display makes its own password and shows it there) on a phone or PC and open `http://192.168.4.1` for the full log, raw packets and a plain-text download (`/log.txt`). The page can also save your home Wi-Fi; the display then shows its home-network address too. The page switches itself off after 20 minutes.

**T4-S3: saved Wi-Fi networks and the Wi-Fi clock.** The T4-S3 keeps up to 5 Wi-Fi networks (e.g. home and the car's
hotspot). Add one in Menu > Software Update > Wi-Fi networks (tap it, type the password) or on the Wi-Fi log page's
**Wi-Fi networks and time zone** page (`/nets`, phone-friendly); forget one on either. The phone page never changes a
saved network's password (forget it first), accepts only small form posts addressed to `192.168.4.1` (cross-site posts
are refused), and the log page switches off 20 minutes after it was switched on, whatever the traffic. Passwords are up
to 63 characters. Passwords stay in the display's
settings and are never shown, logged or printed. Every join scans, then tries the saved networks in range in this order:
the **preferred** one first (at most one, set on the Saved Network page) when it is in range, then the strongest first;
a join that fails moves on to the next one before giving up.
A few seconds after the detector link is up, and every 6 hours while powered, the display joins briefly (Bluetooth stays
up), sets its clock over SNTP, checks for a newer build if at least 40 KB of memory is free with a 32 KB free block
(the same gate applies to the page and USB checks; a skipped check logs why), and turns Wi-Fi off. It never installs by
itself: a newer build shows "Update available" on the Software Update tile. Only a build newer than the running one is
offered or installed (build dates compared), and Install refuses a manifest that changed since the check. A time
server date earlier than the firmware's build date is ignored. The manifest must be under 4 KB and the image must fit
the spare app slot. A new build is kept after 30 s of the screen running plus a detector link or a Wi-Fi join, or
after 5 minutes otherwise; a reset before that rolls back, and the old build then shows "Update rolled back" once. A Wi-Fi icon shows in the
top bar while Wi-Fi is connected. Once a check has found a newer build, a small download-arrow icon in the accent
color sits next to it (both orientations, both themes) and stays until the update is installed; the menu tile also
says "Update available". The clock is a fallback: a Uniden set to the Time display shows the local time where
the sensitivity used to be (12 h with AM/PM, 24 h when the detector uses km/h), and drive-log lines get a `[time]` line
with the date and time. The time zone comes from the Uniden's own GMT/DST settings (Settings1 bytes 91/92) while one is
linked, otherwise from the display's setting (default US Pacific with daylight saving time; US zones and UTC offsets on
`/nets`). The clock sync contacts pool.ntp.org, time.google.com and time.cloudflare.com, and the update check GitHub.
**Roaming (home and car hotspot).** The background job never starts while an alert is on screen or within 10 s of the
last one, and an alert that comes up during a job stops it (the update check is dropped, the clock stays if it was
already set) and is logged. After a failed attempt (nothing in range, or every join failed) it tries again in 15 minutes
instead of 6 hours, and after 4 failures in a row it waits the normal 6 hours; a success resets that. On the Saved Network
page, **Connect now** runs the clock and update check on that network right away and shows the result in plain words
(joined or why not, clock set, update available or latest), and **Preferred** puts it first whenever it is in range, even
when another saved network is stronger.
USB: `!wifi` lists the saved names with numbers (a preferred one is marked), `!wifi use <n>` (clock and update check on
network n now, answer with `!update`), `!wifi prefer <n|off>`, `!wifi forget [name]`, `!time`, `!time sync`, `!tz list`, `!tz <n>`.
The same log is on the USB serial port (115200 baud): send `l` for the full dump, `s` for a status line; a status line is printed every 30 s. The event log survives crashes and resets (not power loss) and records the reset reason at each boot.

## Connection reliability (power cuts)
In a car power goes away with no warning: the display on an always-on USB cable while the detector loses power with
the ignition, both at once, or only the display. Nothing gets a chance to disconnect, so reconnecting must never depend
on a clean disconnect. The rules (`src/core/link_policy.h`, host-tested; `src/core/ble_task.h`):

- **Short supervision timeout.** A detector that loses the display without a disconnect keeps the dead link until its
  supervision timeout runs out, and doesn't advertise meanwhile. NimBLE opens links with 2.56 s. A detector asking for
  more than 4 s gets about 3 s (never below the spec minimum, never more than it asked), 2 to 4 s is granted as asked,
  and under 2 s is raised to about 3 s (a DS1 asks for 1.25 s and dropped twice in 5 link-ups about 6 s after getting
  it, bench 2026-12-13). For 2 s after a detector's request the Uniden / DS1 link starts no read (both DS1 drops were a
  read sent then that never got an answer). A Valentine One gets what it asks for. A lost link logs its reason:
  `[ble] detector link lost (reason 520 link lost, phones:0)` (520 is a supervision timeout). Logged: `[link] detector asks 30-50ms lat 0 sup 6000ms, given 3000ms` and the
  parameters in effect, `[link] params 45ms lat 0 sup 2560ms`.
- **Reconnect at once.** After a failed try (not seen, or connect not answered) the next try starts 100 ms later for the
  first minute of a run (boot, pick or drop), then about 1 s later, with a 5 s connect window. A detector that comes back,
  or one that only advertises in a short burst after it lost the link, is caught at once. A host that stays busy has its
  own back-off and recovery. An Escort-family pairing refusal waits 2 s doubling to 8 s (Uniden: 10 s to 60 s).
- **Same address every boot.** The display's random static address comes from its chip (`e0:00:01:xx:xx:xx`) and is set
  at every boot before anything connects, so a bonded detector sees the same peer after a reset. A directed advert to us
  is logged (`[link] directed advert to us from <addr>`), and a nameless advert from the saved detector keeps its known
  name. Uniden and DS1 bonds survive a reset of the display (NVS). An Escort pairs anew on every connect.
- **Escort family: no identity key, and more addresses.** A 574 (`connect not answered`) means the detector advertised
  but ignored our connect. Bench 2026-12-13 20:39 (Cobra RAD 490i): after a clean drop the address in use got 574 and
  the second one worked, after the next drop both got 574 for 35+ min, through a display restart, while a Mac connected
  at once. Inferred cause: Network Privacy mode. The display used to send its identity key (IRK) when pairing, and a
  controller that holds a peer's IRK ignores that peer's identity address, the only address the display connects from.
  So an Escort-family detector is now paired without it (ENC key only). Addresses already burned that way are left for
  a fresh one: after 2 refusals in a row (574s and refused pairings count alike, and a connect that works at the link
  level keeps the count: only the detector's first answer clears it) the next try comes from a new address, up to 8 in
  turn (`e0:00:01`, `03`, `05` ... `0f`, `[link] not answered or refused 2 times: 3rd display address next`). Tries that
  saw nothing switch too: 3 in a row (connect err 13, or a scan that didn't find it) and the next try comes from the
  address the detector last answered on, or a new one if that is the one not seeing it (`[link] not seen 3 times: 2nd
  display address next`). Why: soak 2026-12-13 (Cobra RAD 700i, display-only cut), 1 round in 11 saw nothing for 3
  minutes, 22 tries all from the first address, until the Cobra was power cycled. A boot starts on the address the
  detector last answered on (NVS, `[link] starting on the 2nd display address (last answered there)`). Not yet bench
  tested.
- **Escort family: scans in between.** After 2 direct connects that fail, one scan (up to 6 s; Uniden: after 4). A scan
  takes every advert a connect would, plus the ones a connect can't (not connectable, or the detector under another
  address), and the advert window logs them.
- **Escort first request.** No answer at all 3 s after link-up: subscribe again and resend (`[esc] no answer in 3s`),
  try the second write characteristic at 6 s, drop at 9 s so the next try pairs anew. A link that ends with no answer
  counts like a refused pairing, so two in a row switch the display address.
- **Escort that needs the app's account login.** A Redline 360c or Max 360c MKII (the layout with the account
  characteristics `b5e22df1` / `df2`) pairs and then answers nothing (bench 2026-12-13: 10 power cuts, 20+ tries). After
  2 such links in a row the display shows NOT SUPPORTED, "Needs Escort app login" (picker: "The Redline 360c needs the
  Escort app login. Not supported yet.") and tries again every 5 minutes instead of every 20 to 40 s. A pick or the
  menu ends the wait, and any answer clears it.
  Since 2026-12-14 the layout is learned before pairing, so the phone keeps its bond: the first connect to an
  Escort-family address looks at the services unpaired (`[esc] layout before pairing: ...`), the account layout is
  closed there and never paired, the plain one pairs as before. The layout is kept per address (NVS `escl`), so a
  known account-layout detector is not even connected (`[esc] ... needs the Escort app login: not connecting`). During
  the look a Security Request from the detector is ignored (vendored NimBLE `ble_sm.c`, `g_nimbleSecReqHold`), and our
  old keys for it are removed only once it is going to pair. A look whose link is gone retries after 1 s with nothing
  counted, and after 2 of those (or one that found neither service on a live link) that address pairs as before (RAM
  only). After a paired link the layout is stored from what the link proved: an answer stores plain, the account layout
  with no answer stores account. A pick of an address stored as account pairs it once (`[esc] picked, stored as needing
  the Escort app: pairing it once`): the phone may lose its pairing then, and the link decides what is stored.
- **No name, Escort services.** A detector picked or saved with no name we know is checked for the Escort and Cobra
  services before pairing, and runs the Escort session if it has one (named from its device name, or "Escort
  detector"), never the Uniden session.
- **Connected means answered.** Escort, Cobra and V1 show connected (screen and picker) at the detector's first answer
  or frame, not at link-up. A link that never answers stays CONNECTING.
- **The run clock stops at the answer.** A run of tries (`gTrySince`) ends at the detector's first answer, not at a
  link-level connect, so a detector that links and then refuses or stays silent gets NOT FOUND after 20 s, the advert
  window and the slower retry after a minute like any other. A connect that took counts as an advert (never NOT
  ADVERTISING).
- **Uniden and DS1: no data, no link.** Subscribes refused twice and nothing read: dropped and tried again 2 s later
  (`[ble] subscribe failed, no data read: dropping, trying again`). Linked with no data at all (notified or read) for
  15 s: dropped and reconnected (`[ble] no data from the detector for 15s: dropping the link`, `lk::dataSilent`). The
  picker says connected only once the detector answered (first telemetry).
- **Picker scans only fill the list.** With auto-switch on, the scan that fills an open picker no longer chooses the
  detector to connect to or its name (a Cobra was driven as a Uniden when an R8 was seen first).
- **A pick goes first.** A picker tap or `!pick` cancels a connect still waiting for another detector and closes a link
  still being set up to one (pairing, discovery). A pick of the detector being connected keeps that link (`[ble] detector picked: ... (link
  kept)`, then `picked->connected 0.0s ->ready ...`) instead of closing it and pairing again, and no wait after a failed
  setup (the 5 s after `data svc/chars missing`) holds a pick back.
- **BLE task watchdog, linked or not.** The BLE task beats on every pass and in every wait. Linked: 20 s without a
  beat drops the link, a second stall restarts. Not linked (connect, pairing, discovery, a client delete): 60 s without
  a beat with the link on restarts the display (`[ble] BLE task stuck 61s at step p, no link: restarting`), since there
  is no link to drop. Steps: `k` connect, `p` pairing, `N` subscribe, `b` back-off wait. Test: `!stall down` (TEST_HOOKS)
  blocks the task 75 s at its next pass while not linked.
- **Own address lost.** A host reset can clear the display's random address (every connect err 21). It is put back
  at once; if connects still fail with err 21 for 10 s in a row, the display restarts (`[ble] no own address for 10s
  (err 21): restarting`).
- **Clean disconnect is a bonus.** Every restart the display chooses (`!reboot`, `!det`, Find new detector, the BLE
  watchdog, the host-busy recovery, and any other `esp_restart` through a shutdown handler) terminates every link and
  waits up to 500 ms first (`[link] restart (<why>): closed 1 link(s) in 40ms`). A reset from the USB chip (esptool, a
  firmware upload), a crash or a power cut can't, and doesn't need to.

**Log lines per run.** A run starts at boot (timed from the reset), a pick or a dropped link, and ends at the detector's
first answer: `[link] boot->connected 2.1s ->ready 3.0s` (also `picked->` and `drop->`), written to the drive log at
once. A run with no answer after 20 s says why once: `[link] boot: no link in 20s, 6 tries, err 13 timeout, not seen`
or `[link] boot: linked, no answer in 20s`. Connect failures name the error, for the first 5 tries of a run and then once
a minute, with the display address used (`[ble] connect failed (err 13 timeout, not seen), try 3, 1st addr`;
`[link] boot->connected 9414ms (1 failed tries), 2nd addr`). Common errors: 13 not seen (not advertising, or advertising
only to someone else), 574 seen but the connect was not answered, 2 the host is busy.

**Advert window** (while the link is down and a detector is saved): every 10 s for the first 3 minutes of a run, then once
a minute, `[link] adv 10s 1st 2 tries scan 6.0s 14 devs det i1 d0 s0 n0 else 0`: the display address in use, connect
tries, time spent scanning, devices the scans reported, then the scans that saw the saved detector by the type of its
advert (i connectable, d directed to us, s scannable only, n not connectable) and adverts with its name from another
address (`else`, then `[link] adv: RAD 700i also at <addr>`). NimBLE reports a device once per scan, so these count
scans, not adverts. A connect try listens but reports nothing: only scans fill the window. Reading a failure: scans
running, other devices seen and `det` all zero = the detector isn't advertising to anyone we can hear (holding a link, to
us or another central such as a phone app, or silent); `n` or `s` only = advertising but not connectable; `else` = it
came back under another address.

**NOT ADVERTISING.** Soak 2026-12-13: after a display power cut a Cobra RAD 700i sometimes (about 1 in 12 to 25) stops
advertising for 10+ minutes (`det i0 d0 s0 n0` while others are seen) and only a power cycle of the detector brings it
back. Nothing the display sends can fix that. So once a run of tries has gone 45 s with other devices seen but no advert
from the saved detector (at its address, or its name at another), the screen shows NOT ADVERTISING, "Turn the detector
off and on" (status line "RAD 700i not advertising"), and the log gets `[link] detector silent 45s, asking for a power
cycle` once (again only after it advertised in between). Scans that see nothing at all, or under 45 s, keep NOT FOUND.
Tries go on as before and connect as soon as it advertises again (`lk::Silence`, `lt::NOTADV`).

**What the persistent logs keep (Escort).** The first reply of each kind per link, the settings at first sight
(`[esc] settings 01=10 16=0 ...`), every change (`[esc] setting 01: 10 -> 9`), every `80`, `9E`, `84` and `86` event, mute
changes, and one line per alert episode (`[alert] start KA 34.712 GHz str 5 (1)`, `[alert] end after 12s, up to 2 at
once`). Per-frame lines (`[esc] rx0 ...`, `[esc] pkt ...`) only with `!trace on`, on USB only, never persisted.

**USB commands for a connection soak** (115200 baud, every reply starts with `@`):

| Command | What it does |
|---|---|
| `!pick <addr>` | Same path as a picker tap: switch to that detector (name and address type from the scan list, else from the detectors linked before). `@OK pick <addr> "<name>" type <t>` |
| `!drop` | Close the detector link cleanly. The display reconnects by itself and logs `[link] drop->connected ... ->ready ...`. |
| `!reboot` | Restart after a clean disconnect. |
| `!linkstats` | Counters since power-up (kept over resets, not power loss): `@LINKSTATS boots picks connects ready drops failconns failtries waits restarts` (failconns: runs from a boot, pick or drop with at least one failed try, counted once; failtries: every failed connect or pairing try), one `@LINKERR <err> <count> <name>` per error, `@LINKTIME <boot\|picked\|drop> n <runs> connected <avg s> ready <avg s>`, `@LINKBOOT <this boot's run line>`, `@LINKNOW <linked\|down> up <s> saved <addr>`, `@END linkstats`. `!linkstats clear` zeroes them. |
| `!stall down` | TEST_HOOKS: block the BLE task 75 s while not linked. Expect a restart within about 60 s, then a reconnect. |
| `!trace on` / `!trace off` | Per-frame Escort lines on USB (off at boot). |

The abrupt case is tested with a hard reset over USB, which is a power cut as far as Bluetooth goes:
`esptool.py --chip esp32s3 --port <port> --after hard_reset chip_id` (or `run`). Read the boot's result with `!linkstats`
(`@LINKBOOT`). The detector's own power cut is the other half: switch it off and on and look for `drop->`.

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

R9W (by name, `r8::nameIsR9W`): its alert packets have 8 slots, front group 0-3 and rear group 4-7, and one signal shows up
in both groups, sometimes twice in one group, up to 1 MHz apart, with different mute values
(`0&0&0&0&1,00,K,1,54,24.1410,R,1,&0&0&0`). Within one packet the display merges (a) the same band in different groups
within 1 MHz, (b) the same band at exactly the same frequency in one group, and laser with the same gun id
(`r8::r9wMerge`): the strongest copy's strength and direction, locked out over muted over not muted. Door openers a few
MHz apart in one group stay separate. Mute field value 5 is Mute Memory on the R9W (inferred from a drive: the detector's
screen said Mute Memory), so it is shown as locked out (read as 3, MUTE MEMORY). An empty 9th field is not jammer data.
Logged per new packet as `[alert] r9w 2 slots -> 1 (merged 1): K 24.1250 s4 F m5>3` (raw field 8, `>3` where it was
read as Mute Memory). Other Uniden models (R8 series, R4, R9, DS1): no merge, 5 shows as BLOCKED as before.

## Radenso DS1 (early)

Built in with `-DDETECTOR_DS1=1` (on in the T4-S3 builds). From our own captures: the DS1 advertises as `DS1@xx` with a
random static address starting `e0:00:01`, uses the same GATT services and characteristics as the Uniden detectors,
pairs the same way (BT pairing mode, "just works"), and sends the same text formats. A laser alert looks like
`1,00,LASER,5,0,00.0000,0,1&0&0&0` (mute field: 1 audible, any other value muted, as in Radenso's own library) and idle telemetry like `00.0&0&0,0,0,D&0&14`. It doesn't
notify, so the display reads it once a second. Since 2026-12-13 the display subscribes the way Radenso's Nexus library
does: Response (`5987b4ef`, `RDrespACK` / `RDrespNAK`, logged as `[ds1] resp ...`) first, then Setting1, then Alerts,
then telemetry. Whether alert notifications then arrive is logged (`[ds1] alert notify`); polling stays on as the
fallback. `BTreqMUTE:0/1` works. Packets are parsed in `src/core/ds1_protocol.h`.
A few seconds after link-up the display reads Setting1 once (81 bytes, 4 s timeout) and logs the bytes that make a DS1
mute on its own, in the Nexus layout: `[ds1] setting1 81B lsm=40 mrcd_lsm=40 ka_lsm=0 automute=1,2,4 knotch=3 units=0`
(low speed mute bytes 3, 72, 79, auto mute 61 to 63, K notch 67, units 59). Settings writes are off unless built with
`-DDS1_WRITES=1`, and even then the display never sends a Uniden setting number to a DS1. Only two USB commands write,
with the DS1's own numbers, then read Setting1 again: `!ds1 lsm off` (`BTreqSETC:3=0`, `72=0`, `79=0`) and
`!ds1 automute off` (`BTreqSETC:61=0`). Not yet seen: radar alerts, lock-out (`BTreqMMEM`), GPS data.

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
- Speed unit: the R8 field report (vehicle 62 km/h, CYD 100 km/h) is consistent with the raw token already following the detector unit setting. The candidate applies native selected-unit handling to the supported Uniden protocol family (R4/R4W/R8/R8W/R9/R9W), not DS1, Escort or V1. R8 is the only field report so far; verify each other Uniden model separately. Confirm both MPH and metric with a raw BLE capture before release. `!speed` reports raw, rendered, known unit, native-unit policy and Pi mph. The unchanged phone relay carries raw packets; the `V|` Pi notification carries integer mph. A new Uniden link waits for a supported live Settings1 unit before showing/sending speed.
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
The display subscribes to the two notify characteristics (`92A0B2CE...` short, `92A0B4E0...` long), writes to `92A0B6D4...`, and sends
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

## Escort / Beltronics / Cobra
`src/core/escort_protocol.h` (with `escort_keys.h`) is our own implementation of the Escort Bluetooth protocol: the BLE GATT layout (service and characteristic ids), packet framing and a stream parser, the challenge-and-answer login (XTEA, 35 rounds), command and reply ids, and readers for the settings, model and alert replies. `test/esc_test.cpp` and `test/esc_alert_test.cpp` test it on a PC. It is compiled into every build (`DETECTOR_ESCORT=1` in `[core]`); the session that drives it is `escSession` in `src/core/ble_task.h`. Tested on our own MaxCam 360c, Redline 360c, Max 4, Cobra RAD 700i and RAD 490i.

Sources and provenance:
- **Framing, login, command ids:** the reverse-engineering project https://github.com/qoq/esclib.github.io (AGPL-3.0, "qoq"). We credit it, and the login keys in `escort_keys.h` are the values it published.
- **GATT service/characteristic ids** (the `esc::uuid` namespace), **the alert decode, the family-byte behaviour and the Cobra findings:** https://github.com/vortexopenclaw/radar-detector-protocols (MIT code / CC BY 4.0 docs), obtained by **passively observing the Bluetooth traffic of real detectors**. Only the radar path is kept (`ESCORT_SERVICE`, `ESCORT_LIVE_TX`/`_RX`, the Cobra service id, and the standard Device Information service); other characteristics some models expose (camera, Wi-Fi, etc.) are left out by policy.

From our own detectors: the Redline 360c advertises `REDLINE 360c` and the MaxCam 360c `ESCORT MAXcam 360c` / `MAXcam360`, both with service `b5e22de9-31ee-42ab-be6a-9be0837aa344` (the MaxCam also advertises `c46b558b-8dbb-46a8-a991-d0b6ea0ddd60`). Every characteristic needs an encrypted link. Both paired with the display ("just works") without any button press. On the MaxCam, packets go to `b5e22dea` (write) and come back on `b5e22deb` (notify). Our MaxCam never finished encryption with keys from an earlier pairing, so the display pairs anew on every Escort connect.

Login order (Redline 360c, MaxCam 360c, Max 4 and RAD 490i, `esc::LoginSeq`), taken from Drive Smarter's S22 snoops of 2026-12-13 (Redline 17:09, Cobra 11:27, 16:41, 16:42), which use it on every connect: about 0.8 s after the last subscribe the client sends its own challenge `F5 0B A3` first. A Redline sends its challenge `A1`, the client answers `A4` (XTEA of A1 under `KEYS_BLE`), the detector answers `A2` (XTEA of the A3 under `KEYS_BLE_DETECTOR`), the client sends `F5 02 A5 00`, the Redline sends a new `A1` and `A3 01`, the client answers `A4`, the Redline sends `A3 00`, and about 3 s after `A5 00` the client sends the first status request `F5 01 94`. All four answers in the snoops match our keys byte for byte. A Redline answers nothing before this (bench 2026-12-13: `94` first got no answer at all). No answer to `A3` in 2.4 s: the same `A3` again, once (`esc::LoginSeq::resendDue`, logged as `[esc] login A3 resent`), as the app did for the Max 4. None in 5 s: the display sends `94` the old way. None in 9 s: it drops the link. Each step is logged as `[esc] login A3 sent / A1 got / A4 sent / A2 got / A5 sent` with its bytes. The Cobra RAD 700i keeps the older order (`94` first), which it answers. The RAD 490i uses `LoginSeq`.

New models, initial support (S22 snoop of Drive Smarter 2026-12-13 18:09 to 18:22, not bench tested). **Escort Max 4** (advertises `MAX 4` and the Escort service): the first `A3` got no answer, the app resent it 2.4 s later, then the Max 4 sent `A1` and `A2` together (split over two notifications) and `A3 00` right after the `A4`, before any `A5`. Our `A4` matches the app's byte for byte. It also sends notifications that are not F5 frames (9 to 19 random-looking bytes, some trailed by zeros, after login bursts and after every combined `99` frame): `esc::feedNotify` drops a notification that starts with anything but `F5` while no packet is open (logged once as `[esc] non-F5 notification dropped`, counted at link end). Alerts use the short `82` form (Ka `74 0E 32` = 34.676 GHz, strength 0 to 31, no direction, no arrows). Every 80 s it sends status plus the whole `82` list, `F5 07 99 03 82 <records>` (idle `F5 03 99 03 82`), read as an alert table. Its version `F5 0E 92 40 "10.050\3.006"` has no closing 00 (`esc::versionText`, logged as `[esc] version`). `D1 00` gets `F0 D1` (unsupported), and the display never sends `D1`. Settings: the Redline map (inferred), sensitivity values `00 01 05 06` like the MaxCam, display color `16` the 360c table, no `1B` arrow mode, new `2A` unknown, 6-byte band block. **Cobra RAD 490i** (advertises `RAD 490i` and the Cobra service, write `b5e22dea`, notify `b5e22deb`): model reply maker `00`, not `03`, so a Cobra is known by the Cobra service or its name (`esc::nameIsCobra`), never by that byte. Login in the app's order (`LoginSeq`). Same settings as the 700i (`01`, `07`, `29`, 5-byte band block) but no `16` display color (the tile is hidden, `83 16` is never sent) and no GPS (`97` gets `81 00`, logged as `[esc] gps fitted 0`): no LOCK OUT or UNLOCK on its alerts, and the request is never sent. It answers each `82 <n>` with `8B` and an `8A <n> <v>`, read like any settings reply. `A6 03` is ignored. **Escort M2 dash cam** (advertises `M2`, the Cobra service id, which is not a GATT service on it, and `c46b558b`, no F5 protocol): `esc::advIsCamera` keeps it out of the picker and auto-connect (by the name, or `c46b558b` without the Escort detector service, which a MaxCam also advertises). The picker labels the Max 4 and RAD 490i "initial support" (`esc::initialSupport`).

Verified on our MaxCam 360c: the session (status `F5 01 94`; our login request `A3`, whose answer checks out against the detector key set; `F5 01 A5`, after which the detector sends its own login request `A1` about 4.5 s later; our answer `A4`; status `A3 00`), model, version, GPS, settings read, setting info (allowed values), the sensitivity write (`F5 03 83 01 vv`, ignored before the login, accepted after, read back, restored), the mute command echo, and a live alert in the short `82` form (`F5 05 82 5A 0E 32 06` = Ka 34.650 GHz). The frequency rule (`(r1 << 7) | r0` MHz, plus 16384 for K-band types, 32768 for Ka) is inferred from that sample and three public ones; the display only shows a frequency inside the band's range.

A detector with a public address (the Escorts) keeps address type 0 when picked; the picker used to turn type 0 into
random, so the connect looked for an address that did not exist. The display lists Escorts in the picker by model, links, shows the detector's sensitivity on the idle screen and steps it with a long press (the detector's own list; a Cobra RAD 700i shows its own mode names, setting `01` = 0 Auto, 7 Low, 8 Medium, 9 High, 10 Extreme, verified from Drive Smarter's writes `F5 03 83 01 <val>` on 2026-12-13; a long press on a Cobra steps Auto, Low, Medium, High, Extreme by sending `F5 03 83 01 <val>` (`esc::cobraSensNext`, logged as `[esc] cobra set 01 = <val>`) and asks for the settings again 400 ms later, so the mode on screen is always the one the detector reports, never the tap's guess; not read yet: "Cobra mode not read yet". A DS1 long press does nothing and shows no pop-up. Cobra setting `29` is Quiet Drive, 1 on and 0 off, logged as `[esc] quiet drive on` / `off`; its tile is on the Cobra Settings page below, a tap sends `F5 03 83 29 <1 / 0>` (verified from Drive Smarter 2026-12-13), logged as `[esc] cobra set 29 = <val>`, then reads the settings back 400 ms later; USB `!escquiet 1` / `0` takes the same path. Never sent to a Redline or MaxCam). Cobra Settings page (Menu > Detector > Cobra Settings, shown beside Back while a Cobra is linked; USB `!ui cobra`): Sensitivity, Quiet Drive, Auto Mute, Laser, Ka, Ka Super Wide, MultaRadar and Display Color. Each tile shows the detector's own report, "not read yet" before one, "not linked" without a Cobra; a tap sends the change and the value moves only when the read-back arrives. Settings (verified from Drive Smarter 16:43): `F5 03 83 <n> <v>` for `07` auto mute (1 on, 0 off), `16` display color (1 Red, 2 Green, 3 Blue, 6 Yellow, 7 White, a tap steps to the next), `29` Quiet Drive and `01` sensitivity (the long press path), only verified values (`esc::cobraSettingOk`), logged as `[esc] cobra set <n> = <v>` and read back with `84 00` 400 ms later; USB `!cobraset <hex n> <v>`. Bands: the Cobra keeps them in one block, read with `F5 01 86` at link-up and answered `F5 06 8C b0 00 00 00 b4`; b0 bit 5 laser, bit 1 Ka, bit 2 Ka Super Wide (verified), b4 MultaRadar `06` on, `00` off (verified 17:03 from the Cobra's own menu; any other value, like the `02` / `04` Drive Smarter's MRCD and MRCT switches wrote, shows as Mixed and a tap turns it on). A band tap writes the whole block back as read with one bit (or b4) changed, `F5 06 85 b0 b1 b2 b3 b4` (`esc::cobraBandsWith`), logged as `[esc] cobra laser off: bands 26 .. 06 -> 06 .. 06`, and reads it again with `86` 400 ms later; every new block is logged as `[esc] cobra bands 26 00 00 00 06: laser on, Ka on, Ka SW on, MultaRadar on`. Not read yet: nothing is sent. USB `!cobraband laser|ka|kasw|multi 1|0`. Cruise alert (`13`, inferred) and screen saver (`25`) are not on the page. A Cobra in Yellow or White keeps the display's accent as it was (the Escort color map has no such colors), follows its display colour and arrow mode, and shows alerts with band, frequency, arrow and strength. An Escort-family detector sends no speed we read, so its idle screen has no speed box (both T4-S3 themes) until one has come in on that link (`esc::SpeedSeen`, `esc::showSpeedBox`): the sensitivity and the line below it take the full width. Mute (bench 2026-12-13, Cobra RAD 700i and MaxCam 360c): the display sends `F5 02 9E 01`, which the detector echoes back. `9E` is a press of the mute button. On a Redline or MaxCam there is no unmute: after a mute the button reads Muted and does nothing. The mute state on screen comes from status `99` bit 2 (`0x04`), the `9E 01` echo and the detector's own mute button `F5 02 80 01` (`esc::MuteTrack`). Cobra RAD 700i (bench 13:30): `9E 01` sets muted, a second `9E 01` does not unmute, so its echo always means muted. Each press of its front button sends `80 01`: muted, one press unmutes; unmuted, it mutes; on an X or K alert the press within 3 s of a mute opens the Cobra's lock-out prompt and the press within 3 s of that locks the alert out, both kept muted (logged as `[esc] mute event 80 01 (button: lockout prompt, stays muted)`). `99` doesn't reliably follow the button and is ignored. Each alert starts unmuted. Once muted the button reads UNMUTE and sends `F5 02 9E 00` (verified from Drive Smarter 2026-12-13 16:49 on K, Ka and laser: echoed in about 100 ms, status `99` back from `07` to `03`), logged as `[esc] cobra unmute tx 9E 00`. A `9E 00` echo during an alert counts as unmuted. Cobra laser alerts carry the gun's pulse rate in the frequency bytes, shown as LASER with "125 PPS" on the line below (an alert row: "LASER 125"), and logged once per laser alert as `[laser] pps=125`. Lock-out (bench 13:30, Cobra K): locking out with its buttons sent `F5 02 84 6F` and turned the K record's band byte from `0x29` to `0x09`; unlocking sent `F5 02 86 6F` and turned it back. So band byte bit 5 (`0x20`) clear = locked out, read on X, K and Ka records from every Escort-family detector (not laser: the Cobra's laser records come as `0x18` and `0x38` unlocked; not photo radar). Such an alert shows grey with LOCKED (`escAlertLocked`), from its own band byte only; logged as `[esc] locked out (shows LOCKED) (pkt ...)`. `84 6F` / `86 6F` are acks, not proof (Drive Smarter 16:50: `84 6F` came back twice with no lock-out), logged as `[esc] lockout event 84 6f`. Lock-out from the display (every build): a Cobra's X and K alerts get LOCK OUT, and any alert it reports locked out gets UNLOCK. They send `F5 01 80` / `F5 01 81` (verified from Drive Smarter 2026-12-13 16:56), logged as `[esc] cobra lock out f50180, applies next encounter (alert now not locked)` / `[esc] cobra unlock f50181 (...)`. The Cobra keeps a lock-out by GPS position and applies it on the next encounter (17:01: the band byte stayed `0x29` while that alert lasted, the next encounter went to `0x09`), so the alert on show keeps alerting and the display notes "Locks out next time". It needs a GPS fix on the detector (the 16:50 tries without one did nothing); the display doesn't know the fix and never blocks the tap. A Redline or MaxCam gets no LOCK OUT button and the request is never sent to one. No phone relay. The Redline paired once but never answered (that firmware didn't send `A5` yet) and then refused new connections from the display until power-cycled; not yet retried. Drive Smarter, after pairing and before subscribing, writes the account email to `b5e22df1` (handle 0x003C) and an account secret to `b5e22df2` (0x003E), each ASCII + 00 in write requests of up to 20 bytes, then subscribes `...ded`, `...df0`, `...deb` in that order (S22 snoop 2026-12-13 17:08:59). The display now subscribes an Escort in that order. TEST_HOOKS builds: USB `!esccred none|dummy|empty` (saved, default none, applies from the next Escort link, never on a Cobra) writes "test@example.com", 00 and "dummypassword123", 00 (dummy) or a lone 00 to each (empty) before subscribing, logged as `[esc] cred <mode>: <ok> of <n> writes ok`, then `[esc] cred <mode>: answered 94 after <ms> ms (first pkt ..)` or `no answer to 94 in 10 s`. Reads of `...df1` are logged by length only.


**Cobra.** Verified: a Cobra RAD 490i advertises `COBRA_IRADAR_SERVICE` but exposes the *same* Escort characteristics inside it (`b5e22dea` write, `b5e22deb` notify) and speaks the identical F5 protocol. So Cobra is genuinely level with Escort now — same code path, same alert decode. Identify Cobra vs Escort by name or service id, **not** by the F5 95 family byte (it is `0x00` on every Escort and the RAD 490i, `0x03` on the RAD 700i — it does not encode the brand; an earlier version of this module wrongly treated it as a brand code, now corrected). The Escort M2 dash cam also advertises the Cobra service id but is not a detector (no `b5e22dea`/`b5e22deb` pair); filter it out.

**Cobra RAD 490i settings and markers (0.7.1).** The RAD 490i's full settings map is now verified and recorded in `esc::cobra` (`escort_protocol.h`): sensitivity, brightness, auto-mute, voice, units, cruise/over-speed alert, language, detail, screen saver, quiet drive, K-low-band enable and caution area. Cobra uses the same `RQ_SETTING_SET 0x83`/`RS_SETTINGS 0x8A` commands as Escort but its own numbers and values, so a Cobra must use the `esc::cobra::CST_*` table, not the Escort `ST_*` one. GPS markers (red-light camera, speed camera, speed trap) write with `RQ_MARKER_SET 0x93` and echo on `RS_MARKERS 0x97`; at login the detector reports which switches it has via `RS_BAND_MASK 0x8F` and `RS_MARKER_MASK 0x9B`. Two rules the app follows: always write back every bit you read (markers keep an undocumented bit 4 set; band/marker blocks are written whole), and don't expect the detector to skip a write of a value that's already set. **Band-label correction:** in the band-enable block, `b0` bit 1 is **K band, not Ka**, on the RAD 490i and the Escort Max 4 (and the RAD 700i's old "Ka" label for that bit was also wrong). This is the band-*enable* mask only; the `BAND_*` codes decoded from a live alert record are a separate, unchanged mapping. The display's Cobra Settings page names that switch K.

Provenance: the GATT ids, alert decode, family-byte behaviour, Cobra characteristics and the RAD 490i settings/marker maps are from **[vortexopenclaw/radar-detector-protocols](https://github.com/vortexopenclaw/radar-detector-protocols)** (MIT code / CC BY 4.0 docs), captured from real detectors. Licensing note unchanged: resolve the qoq AGPL terms before shipping anything built on its code.
