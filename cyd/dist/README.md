# CYD firmware images and tool

* The EasyScreen tool page for both screens is `../../dist/EasyScreen-1.02.html` (rebuilt with `python tools/make_tool.py` from the repo root).
* `cyd-full-0x0.bin` - real build (talks to your detector). `cyd_demo-full-0x0.bin` - fake alerts, no detector needed.

Flash the `.bin` files at address 0x0 with any flasher, or just use the HTML tool.

## Updating over Wi-Fi
`cyd-update.bin` / `cyd_demo-update.bin` are the app-only images for Wi-Fi updates (the `-full-0x0.bin` files are for USB flashing at address 0x0).
The first time, flash a `-full-0x0.bin` over USB: it carries the two-slot partition table that Wi-Fi updates need. After that:
Menu > Diagnostics > Wi-Fi, join `R8CYD-LOG` (password `r8cyd-diag`), open http://192.168.4.1/update and upload the update file.
