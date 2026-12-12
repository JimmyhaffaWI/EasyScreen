# Theme preview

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
flag `-DTHEME_CLASSIC=1`, code in `src/boards/t4s3/t4s3_classic.h`). It replaces the idle and alert screens only. The menu,
colors, detector picker, and diagnostics pages are the Vortex ones. The installer flashes the Vortex look. The Classic firmware files are in `t4s3/dist/`.

| | |
|---|---|
| ![Idle](images/t4s3-classic-theme/idle.png) | ![Ka with more alerts](images/t4s3-classic-theme/ka-multi-alert.png) |
| Idle: speed box framed in the detector's color, "CLEAR", the amber scanning bar, and the sensitivity mode. | Ka with more alerts: arrow, band, frequency, slanted signal bar, with K and X listed in the strip. |
| ![Laser](images/t4s3-classic-theme/laser.png) | ![Locked out](images/t4s3-classic-theme/locked-out.png) |
| Laser with the gun named. | A locked-out (mute memory) X alert is grey and offers UNLOCK. |

These images come from a host simulator, not from a display: `test/t4s3_ui_sim/build.sh <outdir> classic|vortex land|port`
builds the real UI code against LVGL 8.4 and the real fonts on a computer and renders every screen to PNG (needs one
`pio run -e t4s3_demo` first, to fetch LVGL).
