# CYD firmware images and tool

* The EasyScreen tool page for both screens is `../../dist/EasyScreen-1.02.html` (rebuilt with `python tools/make_tool.py` from the repo root).
* `cyd-full-0x0.bin` - real build (talks to your detector). `cyd_demo-full-0x0.bin` - fake alerts, no detector needed.

Flash the `.bin` files at address 0x0 with any flasher, or just use the HTML tool. The HTML tool skips the settings area (0x9000 to 0xE000), so a USB update keeps your saved detectors, phone pairings and touch calibration; another flasher writing the whole file clears them.

## Updating over Wi-Fi
`cyd-update.bin` / `cyd_demo-update.bin` are the app-only images for Wi-Fi updates (the `-full-0x0.bin` files are for USB flashing at address 0x0).
The first time, flash a `-full-0x0.bin` over USB: it carries the two-slot partition table that Wi-Fi updates need. After that:
Menu > Diagnostics > Wi-Fi, join `R8CYD-LOG` (password `update123`), open http://192.168.4.1/update and upload the update file.

`latest.json` is what the display reads for Menu > Software Update (build name, size, MD5 and SHA-256 of the two update files). CYDs already in the field read it at `https://raw.githubusercontent.com/<owner>/EasyScreen/main/cyd/dist/latest.json`, so this folder and that format stay as they are. The release workflow (`.github/workflows/release.yml`) refreshes this folder on a plain `vX.Y.Z` tag. By hand: build `cyd` and `cyd_demo`, copy `cyd-full-0x0.bin`, `cyd_demo-full-0x0.bin`, `cyd-update.bin` and `cyd_demo-update.bin` from `.pio/build/<env>/` into this folder, run `python tools/make_manifest.py cyd`, and commit.
