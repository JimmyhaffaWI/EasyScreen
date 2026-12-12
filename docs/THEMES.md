# Theme preview

Two displays, three looks: the T4-S3 (Vortex), and the CYD with either the Classic theme or the Vortex theme.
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
colors, detector picker and diagnostics pages are the Vortex ones. The CYD layout is scaled by 1.875 to the 600 x 450 panel
(landscape) and has its own arrangement for 450 x 600 (portrait).

| | |
|---|---|
| ![Idle](images/t4s3-classic-theme/idle.png) | ![Ka with more alerts](images/t4s3-classic-theme/ka-multi-alert.png) |
| Idle: speed box framed in the detector's color, "CLEAR", the amber scanning bar and the sensitivity mode. | Ka with more alerts: arrow, band, frequency, slanted signal bar; K and X listed in the strip. |
| ![Laser](images/t4s3-classic-theme/laser.png) | ![Locked out](images/t4s3-classic-theme/locked-out.png) |
| Laser with the gun named. | A locked-out (mute memory) X alert is grey and offers UNLOCK. |

These images come from a host simulator, not from a display: `test/t4s3_ui_sim/build.sh <outdir> classic|vortex land|port`
builds the real UI code against LVGL 8.4 and the real fonts on a PC and renders every screen to PNG (needs one
`pio run -e t4s3_demo` first, to fetch LVGL). Its Vortex renders match the device screenshots above: the idle screens
in both orientations are pixel identical.

## CYD themes

The CYD (ESP32-2432S028R, 320 x 240) has several looks in the installer (Look, in step 3). The look is the build you flash. Both use the same shared core; they differ only in the screens.

| Theme | By | Env | Drawing code |
|---|---|---|---|
| Classic | Jimmyhaffa | `cyd_classic`, `cyd_classic_demo` | `src/boards/cyd/cyd_classic.h` (flag `-DCYD_CLASSIC=1`): the original idle and alert screens, drawn with TFT_eSPI Fonts 2, 4 and 6 |
| Vortex | Vortex Radar | `cyd`, `cyd_demo` | `src/boards/cyd/cyd_ui.h`, drawn directly with TFT_eSPI (FreeSans Bold) |
| Valentine One | Jimmyhaffa | `cyd_valentine`, `cyd_valentine_demo` | `src/boards/cyd/cyd_ui.h` (flag `-DCYD_VALENTINE=1`): modelled on a Valentine One Gen2 front panel, for any detector. Its Wi-Fi update uses `cyd_valentine/dist/` |

Classic is the look of the very first firmware: black screen, a rounded speed box on the left (framed in the detector's own color),
the direction arrow, the band name, the big frequency with "GHz" under it, 8 slanted signal segments, a divider and a status strip
with the MUTE / LOCK OUT buttons. Idle shows "CLEAR" in the detector's color and the amber scanning bar. Everything else (menus, detector
picker, pairing, Wi-Fi update, touch calibration, the four layouts, Info Box logos and car brands) is the same code in both themes.
The Classic build reports `cyd_classic` as its board name, so its Wi-Fi update looks in `cyd_classic/dist/` and never swaps a
Classic display to the Vortex image (or the other way round).

The `cyd_vortex` env (the same Vortex look written in LVGL 8.4, `src/boards/cyd_vortex/`) stays in the tree but is not offered in the
installer: the `cyd` env is the Vortex theme CYD owners run.

Screens: idle (speed and heading), a Ka alert with two more alerts, laser (gun named), and an X alert in mute memory (grey, UNLOCK).

| | Classic | Vortex |
|---|---|---|
| Idle | ![Classic idle](images/classic-theme/idle.png) | ![Vortex idle](images/cyd-vortex-theme/idle.png) |
| Ka, more alerts | ![Classic Ka](images/classic-theme/ka-multi-alert.png) | ![Vortex Ka](images/cyd-vortex-theme/ka-multi-alert.png) |
| Laser | ![Classic laser](images/classic-theme/laser.png) | ![Vortex laser](images/cyd-vortex-theme/laser.png) |
| Locked out | ![Classic locked out](images/classic-theme/locked-out.png) | ![Vortex locked out](images/cyd-vortex-theme/locked-out.png) |

### How these were made

No board is needed. `test/cyd_classic_sim/build.sh [classic|vortex]` compiles the real screen code on the host (the Classic one
with `-DCYD_CLASSIC=1`), feeds demo packets through the real parsers, and writes the PNGs (2x scale). A small fake `TFT_eSPI` draws
into a 320 x 240 RGB565 buffer, using the library's own FreeSans Bold, Font 2, Font 4, Font 6 and 5x7 font data and the same datum and
width rules as `drawString()`. Run `pio run -e cyd_demo` once first (it fetches TFT_eSPI).

For the Classic screens the run also checks the gaps on the rendered pixels (`gapcheck.py`): the fake display records what every
pixel is (text, shape, outline), and the check fails if a text comes within 3 px of a signal segment, arrow, frame, button outline
or another text, or is drawn over / under one. Current gaps: 8 px text to shape, 6 px text to text.
