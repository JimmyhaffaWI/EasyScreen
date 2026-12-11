# T4-S3 firmware images and tool

* `EasyScreen-T4S3-1.02.html` - the offline tool for this screen (Chrome or Edge): flash, settings, diagnostics.
* `t4s3-full-0x0.bin` - real build (talks to your detector). `t4s3_demo-full-0x0.bin` - fake alerts, no detector needed.

Flash the `.bin` files at address 0x0 with any flasher, or just use the HTML tool. Version: 1.1 Preview (native LVGL screen).
