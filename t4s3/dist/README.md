# T4-S3 firmware images

Version 1.2.2 for the LilyGO T4-S3. The installer page for both displays is `../../dist/EasyScreen-1.02.html` (also at
https://jimmyhaffawi.github.io/EasyScreen/), rebuilt with `python tools/make_tool.py` from the repo root.

## Files

| File | What it is |
|---|---|
| `t4s3-full-0x0.bin` | Real build, Vortex look. Talks to your detector. Flash at address 0x0 (the installer does this). |
| `t4s3_demo-full-0x0.bin` | Demo build, Vortex look. Fake alerts, no detector needed. Flash at 0x0. |
| `t4s3_classic-full-0x0.bin` | Real build, Classic look (the original CYD idle and alert screens). Flash at 0x0. |
| `t4s3_classic_demo-full-0x0.bin` | Demo build, Classic look. Flash at 0x0. |

The installer page flashes the Vortex look. To use the Classic look, flash a `t4s3_classic` file at address 0x0 with any
flasher, or build it from source (`pio run -e t4s3_classic -t upload`).

## Updates

The T4-S3 is updated over USB with the installer page. It writes the whole image except the settings area, so the
display keeps its settings and its pairings with detectors and phones. Another flasher writing a `-full-0x0.bin` file at
0x0 clears them, see [docs/SETUP.md](../../docs/SETUP.md).

From the first release after 1.2.2 the T4-S3 also updates itself over Wi-Fi: Menu > Update (Software Update), pick
the home Wi-Fi, then Install latest update. Each look reads its own manifest here: `latest.json` (Vortex),
`latest-classic.json`, `latest-scope.json`, `latest-redline.json`, `latest-valentine.json`, so a display never
switches looks. Version 1.2.2 itself has no Wi-Fi update: install the newer release over USB once.

Built from this repository with PlatformIO (envs `t4s3`, `t4s3_demo`, `t4s3_classic`, `t4s3_classic_demo`). The checks are described in [docs/TECHNICAL.md](../../docs/TECHNICAL.md).
