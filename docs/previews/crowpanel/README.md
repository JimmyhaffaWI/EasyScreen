# CrowPanel installer previews

These are host-rendered previews, not photographs or screenshots from the physical display.
Classic, Uniden and Strata use their actual `crowclassic::Live::render`,
`crowuniden::Live::render` and `crowrender::LiveStrata::render` firmware renderers at 480 × 320,
with fixed sample telemetry and Montserrat Regular text drawn using Pillow.
LVGL rasterization and exact hardware colors can differ slightly.

Regenerate from the repository root with:

```sh
python3 docs/previews/crowpanel/render_classic.py --font /path/to/Montserrat-Regular.ttf
python3 docs/previews/crowpanel/render_classic.py --theme uniden --font /path/to/Montserrat-Regular.ttf
python3 docs/previews/crowpanel/render_classic.py --theme strata --font /path/to/Montserrat-Regular.ttf
```

Classic images are in `docs/images/crowpanel-classic-theme/`:

| File | Installer caption |
| --- | --- |
| idle.png | Clear / scanning |
| alert.png | Front Ka alert |
| multi-alert.png | Multiple radar alerts |
| compass.png | Compass information box |
| laser.png | Laser alert |

Uniden images are in `docs/images/crowpanel-uniden-theme/`:

| File | Installer caption |
| --- | --- |
| idle.png | Clear / scanning |
| alert.png | Front Ka alert |
| rear.png | Rear K alert with lockout |
| multi-alert.png | Multiple radar alerts |
| laser.png | Laser alert |
| bogey.png | V1 bogey counter |
| pi-idle.png | Connected Pi manual report |
| pi-alert.png | Pi police alert controls |

Strata images are in `docs/images/crowpanel-strata-theme/`:

| File | Installer caption |
| --- | --- |
| idle.png | Arc speedometer |
| compass.png | Compass |
| brand.png | Vehicle logo and compass |
| clock.png | Clock |
| alert.png | Front Ka alert |
| laser.png | Laser alert |

All three galleries are registered in `crowpanel/tools/board.json` using the
theme-specific `shots` lists. The installer refresh workflow validates the
catalog and selection behavior, then regenerates the HTML for the published
firmware version without rebuilding firmware.
