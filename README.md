<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/images/easyscreen-logo-dark.svg">
    <img alt="EasyScreen" src="docs/images/easyscreen-logo.svg" width="380">
  </picture>
</p>

<h1 align="center">A Simple Display for your Radar Detector</h1>

A small touch-screen display for your radar detector. It connects to the detector over Bluetooth and shows alerts on a bigger screen.

Works with: Uniden R4, R4W, R8, R8W, R9, and R9W, and the Radenso DS1 (LilyGO T4-S3 and the CYD, early support; tested on the T4-S3 only). The R9 (non-W) has not been tested. The Valentine 1 Gen2 works over its built-in Bluetooth: alerts and mute are tested on the LilyGO T4-S3 with a real V1. The CYD has the same V1 code, but it hasn't been tested on a CYD yet.

Boards: **CYD 2.8"** (ESP32-2432S028R), and the **LilyGO T4-S3** (version 1.3.0, tested by one person so far).

## Optional hardware add-ons

EasyScreen remains a standalone radar display; neither add-on is required for detector alerts, themes, settings, or updates.

- [Raspberry Pi add-on](pi/README.md): optional sensor hub, web configuration and display link.
- [ESP32 Spotter](docs/SPOTTER.md): optional separate sensor board.
- [Merge-test candidate notes](docs/MERGE_TEST.md): integrated source and validation steps, including experimental CrowPanel support.

## Theme preview

![LilyGO T4-S3 screens: idle, laser, K band, Ka multi-alert, locked-out X band, speed camera](docs/images/vortex-theme/contact-sheet.png)

## How to install
1. Open the **[EasyScreen web installer](https://jimmyhaffawi.github.io/EasyScreen/)** in Chrome or Edge on a computer.
2. In step 1 (**Supported Detectors**), check that your detector is on the list.
3. Plug your display into the computer with a USB cable, then click **Connect to display** in step 2.
4. In step 3, pick your board (LilyGO T4-S3 or Cheap Yellow Display), choose the real or demo build, and click **Flash to display**.
5. Step 4 (**Settings**) shows the options for the board you picked.

That's it. Nothing to download.

Tip: the **demo** builds show fake alerts, so you can try the screen without a detector.

## First time using it
1. Put your detector in Bluetooth pairing mode and power on the display. The display finds the detector and pairs. Do this first, before the phone.
2. Tap the screen to open the menu for brightness, colors, layout, and more. With several detectors, use **Detector** in the menu to switch between them (it takes about 4 to 7 seconds).
3. Using the R/Tach phone app too? Pair the phone with the **display** last (Menu > **Pair phone**, then pick the entry ending in "@Display"), never straight
   to the detector: the detector only accepts one Bluetooth connection at a time.
4. Ran an earlier T4-S3 build? After installing, remove the old "...@Display" entry from the phone's Bluetooth settings, and put each detector in pairing mode once so the display can pair with it again. See [docs/SETUP.md](docs/SETUP.md).

## Updating over Wi-Fi (no USB cable)
Do the USB install above once with this version; it sets up the two firmware slots that Wi-Fi updates need. After that you have two ways:

**On the display itself (no phone or computer):** Menu > **Software Update** > Wi-Fi network: pick your home Wi-Fi and type the password on the touch keyboard (saved on the display). Then tap **Install latest update**. The display pauses Bluetooth, downloads the newest version from this repository, checks it and restarts into it. The repository has to be public for this. Tap BOOT to cancel.

<details>
<summary><b>Backup: update from a phone or computer</b></summary>

**From a phone or computer (backup, works without internet at the display):** the address below is the display's own, not a GitHub or internet address. It only works while your phone or computer is joined to the display's Wi-Fi, and that Wi-Fi has no internet, so **download the update file first**.
1. While you still have internet, open the installer page, pick **Cheap Yellow Display** in step 3 and click **Download update file** (it matches the Real or Demo choice). You can also take `cyd-update.bin` or `cyd_demo-update.bin` from `cyd/dist/` here on GitHub.
2. On the display open Menu > Diagnostics > **Wi-Fi** (or click **Start Wi-Fi update mode** in the installer while connected). The display now makes its own Wi-Fi network.
3. On your phone or computer join the Wi-Fi network **R8CYD-LOG** (password `update123`) in your Wi-Fi settings, then open **http://192.168.4.1/update** in the browser. If the page doesn't load, turn mobile data off and make sure you are still on R8CYD-LOG.
4. Choose the downloaded file and press **Upload and update**. The display shows a progress bar and restarts by itself; your settings are kept.

Use the update file here, never the `-full-0x0.bin` image. Wi-Fi turns itself off after 20 minutes.

</details>

The LilyGO T4-S3 has the same **Software Update** in its menu (Menu > **Update**), starting with version 1.3.0: install it over USB once (if it has 1.2.2 or older), and from then on it updates itself over Wi-Fi the same way, staying on the look you installed. Hold BOOT to cancel. The backup upload from a phone or computer is CYD-only for now.

## Notes
* **Unofficial.** Not made or supported by Uniden, Radenso or any other detector maker.
* Use at your own risk. Radar detectors are restricted in some places. Don't let a screen distract you from driving.
* Car brand logos belong to their owners and are only for personal use. Delete `src/boards/cyd/brands.h` to build without them.

## More
* Step-by-step guide with what to buy and how it connects: [docs/SETUP.md](docs/SETUP.md)
* How it works, building from source and the folder layout: [docs/TECHNICAL.md](docs/TECHNICAL.md)
* One firmware for every board, and how to add a display: [docs/BOARDS.md](docs/BOARDS.md)
* More screenshots: [docs/THEMES.md](docs/THEMES.md)

## License
GNU General Public License v3.0. See `LICENSE`.
