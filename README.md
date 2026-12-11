# EasyScreen

**A Simple Display for your Radar Detector.** EasyScreen is a small touch-screen display that connects to your radar detector over Bluetooth and shows its alerts on a bigger screen. (It used to be called Jimmy's Simple Uniden Screen.)

Works with: Uniden R4, R4W, R8, R8W, R9 and R9W (R9/R9W not yet tested). Support for other Bluetooth detectors (Escort, Cobra, Valentine One, Radenso) is planned.

Boards: **CYD 2.8"** (ESP32-2432S028R), and the **LilyGO T4-S3** (experimental, not yet tested).

## How to install
1. Go to the **Releases** page (right side of this page) and download **EasyScreen-1.02.html**.
2. Plug your display into your computer with a USB cable.
3. Open the file you downloaded in **Chrome or Edge**.
4. Click **Connect** and pick the USB port.
5. Choose your detector, then pick your board and click **Flash to display**. Wait for it to finish.

That's it. The same page lets you change settings and read the log if something goes wrong. It has a light and a dark mode (button at the top right).

Tip: the **Demo** build shows fake alerts, so you can try the screen without a detector.

## First time using it
1. Put your detector in Bluetooth pairing mode and power on the display.
2. The display finds the detector and pairs. Tap the screen to open the menu for brightness, colors, layout and more.

## Notes
* **Unofficial.** Not made or supported by Uniden or any other detector maker.
* Use at your own risk. Radar detectors are restricted in some places. Don't let a screen distract you from driving.
* Car brand logos belong to their owners and are only for personal use. Delete `src/brands.h` to build without them.

## For developers
Build instructions, how it works and the Bluetooth details are in [docs/TECHNICAL.md](docs/TECHNICAL.md).

## License
GNU General Public License v3.0. See `LICENSE`.
