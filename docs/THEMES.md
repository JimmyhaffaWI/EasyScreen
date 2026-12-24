# Theme preview

Three display families, eight looks on CYD and LilyGO T4-S3; CrowPanel Advance 3.5 supports Strata, Classic, Uniden and Horizon. Uniden retains Vortex Radar attribution (formerly called Vortex).
The T4-S3 shots are captured from the display over USB; the CYD shots below are rendered from the real drawing code on a PC
(see [CYD themes](#cyd-themes)), not photographed.

Screenshots of the LilyGO T4-S3 build (600 x 450 AMOLED, native LVGL UI), taken from the display itself over USB with
`tools/shot.py`. Colors follow the detector's own settings ("Match detector"); here the detector's frame color is Red.

![Six screens in landscape](images/vortex-theme/contact-sheet.png)

## Landscape

| | |
|---|---|
| ![Idle: speed, heading and sensitivity mode](images/vortex-theme/idle-landscape.png) | ![Laser alert with the gun named (DragonEye Compact)](images/vortex-theme/laser-dragoneye-compact-landscape.png) |
| Idle: speed and heading from the detector's GPS, sensitivity mode ("Auto"). | Laser, with the gun named (the detector's Laser Gun ID setting is on). |
| ![K band alert with LOCK OUT](images/vortex-theme/k-band-lock-out-landscape.png) | ![Ka alert with three alerts listed](images/vortex-theme/ka-multi-alert-landscape.png) |
| K band ahead. LOCK OUT shows only where the detector can lock out. | Several alerts at once: the main alert on top, the other alerts listed below it (never repeated). |
| ![X band alert in mute memory, grey, with UNLOCK](images/vortex-theme/x-band-locked-out-landscape.png) | ![Speed camera ahead](images/vortex-theme/speed-camera-landscape.png) |
| A locked-out (mute memory) alert is grey and offers UNLOCK. | Speed camera: distance and the posted limit. |
| ![Menu](images/vortex-theme/menu-landscape.png) | |
| Menu: brightness, orientation, colors, radar link, phone pairing, diagnostics, detector. | |

## Portrait

| | |
|---|---|
| ![Idle in portrait](images/vortex-theme/idle-portrait.png) | ![Laser alert in portrait](images/vortex-theme/laser-dragoneye-compact-portrait.png) |

## How these were made

The demo build (`pio run -e t4s3_demo -t upload`) has a screenshot mode, `!set shot 1` over USB (not saved). In this mode
the screen looks like real use: the detector model and a connected phone in the status bar instead of the demo text, and
a steady speed. Each alert is a real packet run through the same parser, for example
`!alert 1,01,LASER,8,0,15,0,1&0&0&0` for the laser shot (field 5 is the gun ID). See [TECHNICAL.md](TECHNICAL.md) for
the other USB commands.

## Classic theme (T4-S3)

The T4-S3 can also be built with the Classic look of the original CYD firmware (builds `t4s3_classic` and `t4s3_classic_demo`,
flag `-DTHEME_CLASSIC=1`, code in `src/boards/t4s3/t4s3_classic.h`). It replaces the idle and alert screens only; the menu,
colors, detector picker and diagnostics pages are the Uniden ones. The CYD layout is scaled by 1.875 to the 600 x 450 panel
(landscape) and has its own arrangement for 450 x 600 (portrait).

| | |
|---|---|
| ![Idle](images/t4s3-classic-theme/idle.png) | ![Ka with more alerts](images/t4s3-classic-theme/ka-multi-alert.png) |
| Idle: speed box framed in the detector's color, "CLEAR", the amber scanning bar and the sensitivity mode. | Ka with more alerts: arrow, band, frequency, slanted signal bar; K and X listed in the strip. |
| ![Laser](images/t4s3-classic-theme/laser.png) | ![Locked out](images/t4s3-classic-theme/locked-out.png) |
| Laser with the gun named. | A locked-out (mute memory) X alert is grey and offers UNLOCK. |

These images come from a host simulator, not from a display: `test/t4s3_ui_sim/build.sh <outdir> classic|vortex land|port`
builds the real UI code against LVGL 8.4 and the real fonts on a PC and renders every screen to PNG (needs one
`pio run -e t4s3_demo` first, to fetch LVGL). Its Uniden renders match the device screenshots above: the idle screens
in both orientations are pixel identical.

## Scope, Redline and Valentine One (T4-S3)

The three looks that started on the CYD, redrawn for the T4-S3's 600 x 450 AMOLED. Each is its own build (Look picker in the
installer), with its own Wi-Fi update manifest in `t4s3/dist/` (`latest-scope.json`, `latest-redline.json`,
`latest-valentine.json`), so a display stays on the look it was flashed with.

| Look | Env | Drawing code |
|---|---|---|
| Scope | `t4s3_scope`, `t4s3_scope_demo` | `src/boards/t4s3/t4s3_scope.h` (flag `-DTHEME_SCOPE=1`) |
| Redline | `t4s3_redline`, `t4s3_redline_demo` | `src/boards/t4s3/t4s3_redline.h` (flag `-DTHEME_REDLINE=1`) |
| Valentine One | `t4s3_valentine`, `t4s3_valentine_demo` | `src/boards/t4s3/t4s3_valentine.h` (flag `-DTHEME_VALENTINE=1`) |

**How they are drawn.** These looks are made of shapes (circles, triangles, segments, bars) rather than LVGL widgets, so
they draw into one full-screen LVGL canvas through a small drawing layer, `src/boards/t4s3/t4s3_gfx.h`: each call writes
straight into the canvas buffer (PSRAM) and only the changed rectangle is sent to the panel, text uses the LVGL fonts
(antialiased), and touch areas are transparent LVGL objects with the usual tap handling. Menus, picker, diagnostics and
orientation are the normal T4-S3 pages; **Menu > Colors** opens the look's own page (Scope: **Scope Settings** with phosphor
colour, speed and compass; Redline and Valentine One: a colour for each part). The settings use the CYD's preference keys
(`scph` / `scmph` / `sccmp`, `rlcol`, `v1col`). On an alert, a tap anywhere outside the buttons mutes, as on the other T4-S3
screens.

**Layouts.** Landscape is the CYD layout at 1.875x (the two screens have the same 4:3 shape), with thicker lines and
bigger, antialiased text. Portrait gets its own arrangement:
- Scope: the scope on top (radius 190) with speed and compass in its top corners, the menu button and MUTED in its bottom
  corners; under it the head line and the next alert, band and frequency side by side, a row of 8 rising bars, and the
  mode / phone (idle) or LOCK OUT / MUTE (alert).
- Redline: the speed and frequency boxes side by side (182 x 182), the band badge and the meter under them, the side
  arrows at the screen edges, the status line, then MUTE / LOCK OUT with the rear arrow between them.
- Valentine One: the panel across the full width at the top, the band and frequency on their own line in a bigger font,
  MUTE / LOCK OUT along the bottom.

| | | |
|---|---|---|
| ![Scope idle](images/t4s3-scope-theme/landscape-01_idle.png) | ![Redline Ka](images/t4s3-redline-theme/landscape-10_ka_multi.png) | ![Valentine Ka](images/t4s3-valentine-theme/landscape-10_ka_multi.png) |
| Scope, idle. | Redline, Ka with more alerts. | Valentine One, Ka with more alerts. |
| ![Scope portrait](images/t4s3-scope-theme/portrait-10_ka_multi.png) | ![Redline portrait](images/t4s3-redline-theme/portrait-10_ka_multi.png) | ![Valentine portrait](images/t4s3-valentine-theme/portrait-10_ka_multi.png) |
| Portrait. | Portrait. | Portrait. |

Rendered with the T4-S3 simulator: `test/t4s3_ui_sim/build.sh <out> scope|redline|valentine land|port`.

## CYD themes

The CYD (ESP32-2432S028R, 320 x 240) has several looks in the installer (Look, in step 3). The look is the build you flash. Both use the same shared core; they differ only in the screens.

| Theme | By | Env | Drawing code |
|---|---|---|---|
| Classic | Jimmyhaffa | `cyd_classic`, `cyd_classic_demo` | `src/boards/cyd/cyd_classic.h` (flag `-DCYD_CLASSIC=1`): the original idle and alert screens, drawn with TFT_eSPI Fonts 2, 4 and 6 |
| Uniden | Vortex Radar | `cyd`, `cyd_demo` | `src/boards/cyd/cyd_ui.h`, drawn directly with TFT_eSPI (FreeSans Bold) |
| Valentine One | Jimmyhaffa | `cyd_valentine`, `cyd_valentine_demo` | `src/boards/cyd/cyd_ui.h` (flag `-DCYD_VALENTINE=1`): modelled on a Valentine One Gen2 front panel, for any detector. Its Wi-Fi update uses `cyd_valentine/dist/` |
| Scope | Jimmyhaffa | `cyd_scope`, `cyd_scope_demo` | `src/boards/cyd/cyd_scope.h` (flag `-DCYD_SCOPE=1`): the detector drawn as a radar scope, for any detector. Its Wi-Fi update uses `cyd_scope/dist/` |

Classic is the look of the very first firmware: black screen, a rounded speed box on the left (framed in the detector's own color),
the direction arrow, the band name, the big frequency with "GHz" under it, 8 slanted signal segments, a divider and a status strip
with the MUTE / LOCK OUT buttons. Idle shows "CLEAR" in the detector's color and the amber scanning bar. Everything else (menus, detector
picker, pairing, Wi-Fi update, touch calibration, the four layouts, Info Box logos and car brands) is the same code in both themes.
The Classic build reports `cyd_classic` as its board name, so its Wi-Fi update looks in `cyd_classic/dist/` and never swaps a
Classic display to the Uniden image (or the other way round).

The `cyd_vortex` env (the same Uniden look written in LVGL 8.4, `src/boards/cyd_vortex/`) stays in the tree but is not offered in the
installer: the `cyd` env is the Uniden look CYD owners run.

Screens: idle (speed and heading), a Ka alert with two more alerts, laser (gun named), and an X alert in mute memory (grey, UNLOCK).

| | Classic | Uniden |
|---|---|---|
| Idle | ![Classic idle](images/classic-theme/idle.png) | ![Uniden idle](images/cyd-vortex-theme/idle.png) |
| Ka, more alerts | ![Classic Ka](images/classic-theme/ka-multi-alert.png) | ![Uniden Ka](images/cyd-vortex-theme/ka-multi-alert.png) |
| Laser | ![Classic laser](images/classic-theme/laser.png) | ![Uniden laser](images/cyd-vortex-theme/laser.png) |
| Locked out | ![Classic locked out](images/classic-theme/locked-out.png) | ![Uniden locked out](images/cyd-vortex-theme/locked-out.png) |

### How these were made

No board is needed. `test/cyd_classic_sim/build.sh [classic|vortex]` compiles the real screen code on the host (the Classic one
with `-DCYD_CLASSIC=1`), feeds demo packets through the real parsers, and writes the PNGs (2x scale). A small fake `TFT_eSPI` draws
into a 320 x 240 RGB565 buffer, using the library's own FreeSans Bold, Font 2, Font 4, Font 6 and 5x7 font data and the same datum and
width rules as `drawString()`. Run `pio run -e cyd_demo` once first (it fetches TFT_eSPI).

For the Classic screens the run also checks the gaps on the rendered pixels (`gapcheck.py`): the fake display records what every
pixel is (text, shape, outline), and the check fails if a text comes within 3 px of a signal segment, arrow, frame, button outline
or another text, or is drawn over / under one. Current gaps: 8 px text to shape, 6 px text to text.

## Scope theme (CYD)

The detector drawn as a radar scope (a PPI, like an air-traffic or sonar screen): a round scope with a turning sweep and your
car in the middle. Every alert is a blip. **Where** the blip sits around the car is the direction the detector reports (front
is up; Side lights both sides), **how close** it is to the car is the signal strength (strength 8 sits next to the car,
strength 1 near the rim) and its **colour** is the band: amber for X, K, MRCD and cameras, red for Ka and laser. Laser
stops the sweep and turns the rim red. A muted alert dims, a locked-out one turns grey.

Around the scope: speed (top left), MUTED / LOCKED (top right), the menu button (bottom left; the whole corner is the touch
area). The panel on the right has the compass heading, the main alert's band, frequency and signal bars, the next alert
(`+K 24.150`) or the count of the others, and one button: LOCK OUT / UNLOCK where the detector can lock the alert out, else
MUTE / UNMUTE. Tapping the scope during an alert mutes or unmutes (Alert Buttons on). Idle shows READY, the voltage, the
sensitivity mode and the phone.

Menu > **Scope Settings** (it takes the place of Color Settings; there is no Info Box tile on this look): phosphor colour (Green, Cyan, White, Night: a dim green for
driving after dark), Speed on / off and Compass on / off. The band colours stay fixed so the band is never hidden. The menus
take the phosphor colour. The R8W sends its heading as a compass point (N, NE, ...), not degrees.

Text is Share Tech Mono (SIL Open Font License 1.1), made into GFX fonts with `tools/make_gfxfont.py` at 7, 12 and 16 pt
(`src/boards/cyd/ShareTechMono*pt7b.h`). The sweep only redraws a few lines each step (every 50 ms), so it costs little.

| | |
|---|---|
| ![Scope idle](images/cyd-scope-theme/idle.png) | ![Scope Ka with two more alerts](images/cyd-scope-theme/ka-multi-alert.png) |
| Idle: sweep, speed, heading, READY, voltage, mode and phone. | Ka ahead, K behind, X to the side: three blips. |
| ![Scope laser](images/cyd-scope-theme/laser.png) | ![Scope muted](images/cyd-scope-theme/muted.png) |
| Laser: red rim, no sweep, the gun named. | Muted K: dimmed, MUTED in the corner. |
| ![Scope settings](images/cyd-scope-theme/settings.png) | ![Cyan phosphor](images/cyd-scope-theme/phosphor-cyan.png) |
| Scope settings. | Cyan phosphor. |

Rendered with `test/cyd_classic_sim/build.sh scope`.

## Horizon (CYD, T4-S3 and CrowPanel Advance 3.5)

An ambient "dashboard" look: a night sky over three layers of hills, a soft moon and a road, with your speed big in the
middle, a **Detector** card and a **Phone** card beside it, a status pill ("No active radar alerts") and a status bar along
the bottom (detector, phone, GPS, mode, menu). An alert turns the screen into one rounded panel: amber for radar and
cameras, red for laser and jamming, grey when muted or locked out. It shows the band (or the camera distance), the
frequency (or the laser gun, or the camera limit), a round direction badge and 8 strength bars, with MUTE / LOCK OUT in
the bottom bar; a tap anywhere else mutes. **Menu > Horizon Settings** picks one of four scenes: Twilight, Desert, Forest,
Midnight (preference key `hzscene`). Text is FreeSans (GNU FreeFont).

| Board | Env | Drawing code |
|---|---|---|
| CYD (320 x 240) | `cyd_horizon`, `cyd_horizon_demo` (Wi-Fi updates from `cyd_horizon/dist/`) | `src/boards/cyd/cyd_horizon.h` (flag `-DCYD_HORIZON=1`) |
| T4-S3 (600 x 450, 450 x 600) | `t4s3_horizon`, `t4s3_horizon_demo` (`t4s3/dist/latest-horizon.json`) | `src/boards/t4s3/t4s3_horizon.h` (flag `-DTHEME_HORIZON=1`) |
| CrowPanel Advance 3.5" | `crowpanel_horizon`, `crowpanel_horizon_demo` (`crowpanel_horizon/dist/`) | native 480 × 320 Horizon rendition (`src/boards/crowpanel/horizon_native.h`) |

With a Pi box linked, the Phone card and the PHONE cell show the "+PI" mark, a radar alert's head line adds "+POLICE" or
"+CAMERA" while the Pi has one, and a Pi alert on its own gets a Horizon panel of its own (blue police, purple camera)
with MUTE and NOT POLICE (CYD, test-branch).

The scene is drawn from the 480 x 320 design at one scale (the screen's height), so the moon stays round in portrait.

The LilyGO Horizon pictures below are earlier captures; the current renderer no longer shows the previous Horizon title.

| | |
|---|---|
| ![Horizon idle on the T4-S3](images/t4s3-horizon-theme/landscape-01_idle.png) | ![Horizon Ka on the T4-S3](images/t4s3-horizon-theme/landscape-10_ka_multi.png) |
| ![Horizon laser on the T4-S3](images/t4s3-horizon-theme/landscape-15_laser.png) | ![Horizon portrait](images/t4s3-horizon-theme/portrait-01_idle.png) |
| ![Horizon idle on the CYD](images/cyd-horizon-theme/idle.png) | ![Horizon Ka on the CYD](images/cyd-horizon-theme/ka-multi-alert.png) |

## Nexus (CYD and T4-S3)

Nexus is a brand-free violet cockpit dashboard with a circular metric,
voltage card, and independent Bluetooth and phone connection indicators.
The radar data state is distinct from Bluetooth connectivity. Existing
detector display preferences, menu pages, alert controls and diagnostics
remain available. The four directional indicators only display the
direction reported by the connected device. No additional sensing or
classification is introduced. Standalone Pi Box and separate external laser
hardware panels are not enabled on these main-branch boards.

| Board | Production and demo envs | Theme source |
|---|---|---|
| CYD (320 x 240) | `cyd_nexus`, `cyd_nexus_demo` | `src/boards/cyd/cyd_nexus.h` |
| T4-S3 (600 x 450 / 450 x 600) | `t4s3_nexus`, `t4s3_nexus_demo` | `src/boards/t4s3/t4s3_nexus.h` |

Nexus has its own firmware/update manifest:
`cyd_nexus/dist/latest.json` and `t4s3/dist/latest-nexus.json`.
The gallery is rendered by the existing host simulators using the native UI:
`test/cyd_classic_sim/build.sh nexus` and
`test/t4s3_ui_sim/build.sh /tmp/nexus nexus land` (or `port`).

### Strata

Available on CYD (320 × 240), LilyGO T4-S3 (600 × 450 landscape) and CrowPanel Advance 3.5 (480 × 320). Strata uses horizontal status rails and a shared layout with seven home panels: arc speed, compass, local clock, brand + compass, brand + heading, brand + connections and brand only.

Choose the home panel, vehicle make/model, logo style, and accent on the device. The CrowPanel's grouped Display menu includes Information panel, Accent color, Screen layout (Normal, Flip, HUD, HUD flip) and Vehicle branding; Clock includes format, time zone, local clock and RTC status. CYD and LilyGO expose their own device menus. Set or synchronize the clock while parked. Clock retention across power loss requires a valid RTC; CrowPanel supports an RTC and exposes its status. No Pi or phone is required for normal operation.

Single radar alerts use Strata's current full-width banner, arrows, strength meter and available alert controls, without a speed readout. Specialty/multiple-alert layouts are board- and alert-dependent. Connected optional Pi status is conditional; manual reporting is acknowledged by the Pi rather than creating a synthetic radar alert.

| Board | Gallery |
| --- | --- |
| CYD | [Home](images/cyd-strata-theme/idle.png) · [Brand/compass](images/cyd-strata-theme/brand-compass.png) · [Clock](images/cyd-strata-theme/clock.png) · [Alert](images/cyd-strata-theme/alert.png) |
| LilyGO | [Home](images/t4s3-strata-theme/idle.png) · [Brand/compass](images/t4s3-strata-theme/brand-compass.png) · [Clock](images/t4s3-strata-theme/clock.png) · [Alert](images/t4s3-strata-theme/alert.png) |
| CrowPanel | [Home](images/crowpanel-strata-theme/idle.png) · [Brand/compass](images/crowpanel-strata-theme/brand-compass.png) · [Clock](images/crowpanel-strata-theme/clock.png) · [Alert](images/crowpanel-strata-theme/alert.png) |

The gallery is generated by [the documentation preview renderer](preview_tools/render_strata.py), which compiles the actual shared Strata drawing code with synthetic data. It uses host substitute fonts at the native landscape resolutions, not physical captures or a complete board UI simulation. Menu and specialty screens that are not reproduced by the shared renderer are not represented as newly rendered screenshots.

The release version is in src/core/fw_version.h, included by all PlatformIO builds.
