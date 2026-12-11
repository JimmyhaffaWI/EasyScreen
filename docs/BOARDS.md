# Boards: one firmware, a thin layer per display

EasyScreen is one firmware tree. Everything that is not a display lives in `src/core/` and is shared by every board.
Each display has a small folder in `src/boards/<board>/` with its panel and touch code, its screens, and a board header.
Each board has its own PlatformIO environment (`<board>` real, `<board>_demo` fake alerts) in the one `platformio.ini` at the
repository root, and its own entry in the CI build matrix.

```
platformio.ini                  one project, one env per board (+ _demo), shared [core] settings
src/core/                       shared: BLE link, picker, relay, parsers, settings, drive log, diagnostics, USB console, Wi-Fi update
src/boards/<board>/             board.h, board_ui.h, the screens, panel + touch glue, board-only data and partition table
lib/  lib_<board>/              vendored libraries (NimBLE-Arduino for everyone, a board's own display driver)
<board>/dist/, <board>/tools/   release files and the installer page's entry for the board (no source)
test/host_test.cpp              host-side tests of the core
tools/release_images.py         post-build step: <env>-full-0x0.bin (merged) and <env>-update.bin (app only)
```

A board can have more than one theme. The CYD does: `src/boards/cyd/` holds the Vortex-look TFT screens (`cyd_ui.h`, envs `cyd`)
and the Classic screens (`cyd_classic.h`, built with `-DCYD_CLASSIC=1`, envs `cyd_classic`); `src/boards/cyd_vortex/` is the same Vortex
look in LVGL (envs `cyd_vortex`, not in the installer). They share `src/core/` and the display and touch pins in `[board_cyd]`; see
[THEMES.md](THEMES.md#cyd-themes).

## The core

`src/core/app.cpp` is the entry point (`setup()` and `loop()`). It is one translation unit: it includes `core.h` (shared state,
the view model, settings), `ble_link.h`, `relay.h`, `ble_task.h`, `demo_feed.h`, then the board's `board_ui.h`, then
`commands.h` (the USB console). The BLE task, the phone relay, the drive log, and the Wi-Fi update never touch a display.
Splitting `app.cpp` into separate compilation units is possible later; the contract below would not change.

## The interface between the core and a board's UI

The UI is in namespace `ui`, in the board's folder, included through `board_ui.h`. It may use only the following from the core.
Everything else in `core/` is private to it.

### What the UI reads

| What | Where | Notes |
|---|---|---|
| `View buildView()` | `core.h` | One snapshot per frame: `mode` (search, no data, idle, camera, alert), `connected`, `linkOn`, speed, voltage, heading, the primary alert (`band`, `freq`, `strength`, `dir`, `muted`, `muteVal`, `laserId`), the speed camera, `extraAlerts`, packet counters |
| `Shared g` under `Guard gd;` | `core.h` | The full data the view is built from: `g.tel` (telemetry), `g.alerts` (every alert, `r8::AlertSnapshot`), `g.det` (the detector's own display settings, `r8::DetSettings`), `g.detSeq` (bumps when `det` changes), `g.connected`, `g.pktOk`/`pktBad`. Copy out what you need and release the guard |
| Display settings | `core.h` | `gInfo`, `gLayout`, `gBright`, `gBrightPct`, `gArrowCol[]`, `gLinkEnabled`, with `IB_*`, `LY_*`, `BR_PCT`, `AC_*`, `AB_*` names; `prefs` (Preferences namespace `r8cyd`) for the UI's own keys |
| Status | `core.h`, `ble_link.h`, `relay.h` | `gModelTxt` (detector model), `gPhone` (connected phones), `gPhoneBonds`, `pairingActive()`, `pairingSecsLeft()`, `gSavedAddr`, `ds1Now()`, `gShot` (screenshot mode), `menuOpen` / `menuDirty` (UI sets) |
| Detector picker | `ble_link.h`, `relay.h` | `gPick[0..gPickN-1]` (address, name, type, rssi, pairing, last seen), `gPickState` (0 idle, 1 connecting, 2 connected, 3 refused pairing), `detNameFor(addr)` / `detNameRemember(addr, name)` (names of detectors seen before, for a switched-off or linked one) |
| Diagnostics | `diag.h` | `dg::log()`, `dg::line()`, `dg::C` counters, `dg::wifiOn`, `dg::wifiStart(prefs)` / `wifiStop()`, `dg::updDraw` (progress callback for the Wi-Fi upload page) |
| Wi-Fi update | `net_update.h` | `net::join`, `syncClock`, `fetchManifest`, `install`: a board's UI supplies the credentials and shows progress |

### What the UI sends

| Command | How | Effect |
|---|---|---|
| Mute, lock out, disarm | `queueDetectorCommand("BTreqMUTE:1")` etc. | Written to the detector by the BLE task. Only with `UI_DETECTOR_WRITES=1` (default on); a DS1 only gets mute and lock-out |
| Keep a manual mute | `muteObserve(alert, jam)` per frame, `muteUser(bool)` on a tap | A manual mute survives Quiet Ride (`mute_service.h`, `mute_hold.h`) |
| Detector settings | `queueDetectorSetting(index, value)` | `BTreqSETC:<index>=<value>` |
| Radar link on/off | `setLinkEnabled(bool)` | Drops or resumes the detector link |
| Phone pairing | `pairingOpen(ms, why)`, `pairingClose(why)`, `gForgetReq = true` | Opens or closes the pairing window; forgets phone bonds |
| Detector picker | `gPickOpen = true/false` while the page is open; set `gPickAddr`, `gPickName`, `gPickType`, then `gPickState = 1; gPickGo = true` | Scans while open; switches the link to the chosen detector |
| Forget the saved detector | `gFindDetReq = true` | Restarts and scans for a new one |
| Brightness | set `gBrightPct` (or `gBright`), call `applyBrightness()` | Calls `ui::setBrightness()` below |
| Display settings | write the globals above and `prefs` | Persisted by the UI with the keys it already uses |

### What the board must provide

In `board_ui.h` (which includes the board's screens), namespace `ui`:

| Function | Purpose |
|---|---|
| `void begin()` | Panel, touch, backlight, first screen. Called once from `setup()` after the settings are loaded |
| `void loop(const View& v)` | Called every pass of `loop()`: poll touch, switch screens, draw. Keep it short; the BLE link has its own task |
| `bool command(const char* c)` | Board-specific USB console commands (`!shot`, `!ui`, `!set orient`...). Return false if not yours |
| `void setLayout(int ly)`, `void requestRebuild()` | The console changed the layout or a color: redraw |
| `void setBrightness(uint8_t duty)` | 0..255 backlight |
| `void cfgExtra()` | Print the board's own settings as ` key=value` pairs into the `@CFG` line |
| `const char* infoName(int)`, `int NPICK`, `uint8_t pickList[]` | Names for the Info Box pictures the board has (none: `NPICK = 0`) |
| `void calibrate()` | Only if `BOARD_TOUCH_CAL` is 1 |

## board.h

Per-board constants and capabilities, read by the core. The board folder is on the include path (`-Isrc/boards/<board>` in
`platformio.ini`), so the core's `#include "board.h"` finds the right one.

| Macro | Meaning |
|---|---|
| `BOARD_NAME` | Short name, equal to the env prefix. Also the release file prefix (`<name>-update.bin`) and the default update folder (`<name>/dist/`) |
| `BOARD_TITLE` | Human-readable name |
| `BOARD_SCREEN_W`, `BOARD_SCREEN_H` | Native size, landscape |
| `BOARD_PSRAM` | 1 if the board has PSRAM (the UI may use a full-screen buffer) |
| `BOARD_RANDOM_ADDR_SAFE` | 1 if a random own BLE address is safe. Default for `DETECTOR_STYLE_ADDR`. Keep 0 on a classic ESP32: there a random own address also turns on rotating private addresses (open issue #2) |
| `BOARD_BOOT_PIN` | BOOT button GPIO (active low); also cancels a Wi-Fi update |
| `BOARD_USB_CDC` | 1 on native-USB chips (ESP32-S3): bigger serial TX buffer, no TX timeout |
| `BOARD_BRIGHT_SLIDER` | 1 = percent slider (`bpct`), 0 = the six `BR_PCT` steps |
| `BOARD_TOUCH_CAL` | 1 if the UI has a touch calibration (`!calib`) |
| `BOARD_WEB_UPDATE` | 1 = the Wi-Fi log page also serves `/update` (upload an `-update.bin`) |
| `BOARD_WIFI_AP_SSID`, `BOARD_WIFI_AP_PASS` | Access point of the Wi-Fi log page |

## How to add a board

1. **Folder.** Create `src/boards/<board>/` with `board.h` (copy one and set the values), `board_ui.h` (includes your screens and
   provides the `ui::` functions above), and your panel, touch, and screen code. Start from the closest existing board.
   Keep drawing and touch out of `src/core/`. If you need a driver library, vendor it in `lib_<board>/`.
2. **Env.** In `platformio.ini` copy a `[board_<name>]` section: `extends = core`, `board`, `build_src_filter = +<core/> +<boards/<board>/>`,
   `build_flags = ${core.build_flags} -Isrc/boards/<board> ...` plus the panel's flags, a partition table with two app slots
   (so it can update over Wi-Fi), then `[env:<board>]` and `[env:<board>_demo]` that `extends` it and set `-DDEMO_MODE=0` / `1`.
   Every env also gets `<env>-full-0x0.bin` and `<env>-update.bin` from `tools/release_images.py`.
3. **CI.** Add the env names to the `matrix.env` lists in `.github/workflows/ci.yml` and `release.yml`, and the board to the
   `for board in ...` loops in `release.yml`.
4. **Installer and updates.** Add `<board>/tools/board.json` and `board_info.html` (see an existing one) and the board name to
   `BOARD_ORDER` in `tools/make_tool.py`. After the first tagged release the `<board>/dist/` folder, including `latest.json`,
   is created by the release workflow; until then copy the built files there and run `python tools/make_manifest.py <board>`.
5. **Check.** `pio run -e <board>_demo`, then `-e <board>`, and `g++ ... test/host_test.cpp` (see `docs/TECHNICAL.md`).
   Test on the hardware before tagging a release.

## Wi-Fi software update

`src/core/net_update.h` is the shared updater: join the Wi-Fi, set the clock, read `<UPDATE_BASE>latest.json`, compare the build,
download the app image over HTTPS (Mozilla CA bundle) into the spare app slot, check the size, the MD5, and the SHA-256 when the
manifest has one, then activate it and restart. Any failure leaves the running firmware untouched, because only the other slot is
written and it is activated last. It needs a partition table with two app slots. `UPDATE_BASE` defaults to
`https://raw.githubusercontent.com/<owner>/EasyScreen/main/<BOARD_NAME>/dist/`. Images are not signed. The manifest format
(`src/core/manifest.h`) is the one the first CYD releases shipped; new keys may be added but existing ones must not change.
