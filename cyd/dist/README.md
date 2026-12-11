# CYD firmware images and tool

* The EasyScreen tool page for both screens is `../../dist/EasyScreen-1.02.html` (rebuilt with `python tools/make_tool.py` from the repo root).
* `cyd-full-0x0.bin` - real build (talks to your detector). `cyd_demo-full-0x0.bin` - fake alerts, no detector needed.

Flash the `.bin` files at address 0x0 with any flasher, or just use the HTML tool.
