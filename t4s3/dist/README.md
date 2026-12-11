# T4-S3 firmware images and tool

* The EasyScreen tool page for both screens is `../../dist/EasyScreen-1.02.html` (rebuilt with `python tools/make_tool.py` from the repo root).
* `t4s3-full-0x0.bin` - real build (talks to your detector). `t4s3_demo-full-0x0.bin` - fake alerts, no detector needed.

Flash the `.bin` files at address 0x0 with any flasher, or just use the HTML tool. The release workflow also puts `t4s3-update.bin`, `t4s3_demo-update.bin` and `latest.json` here for Wi-Fi updates once the T4-S3 screens have the update page (see `docs/BOARDS.md`). Version: 1.1 Preview (native LVGL screen).
