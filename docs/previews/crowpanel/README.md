# CrowPanel installer previews

These are host-rendered previews, not photographs or screenshots from the physical display.
Classic and Uniden use their actual `crowclassic::Live::render` and
`crowuniden::Live::render` firmware renderers at 480 × 320,
with fixed sample telemetry and Montserrat Regular text drawn using Pillow.
LVGL rasterization and exact hardware colors can differ slightly.

Regenerate from the repository root with:

```sh
python3 docs/previews/crowpanel/render_classic.py --font /path/to/Montserrat-Regular.ttf
python3 docs/previews/crowpanel/render_classic.py --theme uniden --font /path/to/Montserrat-Regular.ttf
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

When all CrowPanel preview sets are ready, register each theme's images in
`crowpanel/tools/board.json` using its `shots` list, validate the generated
installer and refresh the published HTML for the existing firmware version.
