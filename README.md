<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/images/easyscreen-logo-dark.svg">
    <img alt="EasyScreen" src="docs/images/easyscreen-logo.svg" width="380">
  </picture>
</p>

# EasyScreen

A standalone Bluetooth touchscreen display for your radar detector. See radar and laser alerts, direction, signal strength and frequency at a glance. Customize the display to suit your vehicle.

**[Open the web installer](https://jimmyhaffawi.github.io/EasyScreen/)**

## Compatible hardware

### Displays

| Display | Status |
| --- | --- |
| Cheap Yellow Display (CYD), ESP32-2432S028R, 2.8-inch | Supported |
| LilyGO T4-S3 | Supported |
| Elecrow CrowPanel Advance ESP32-S3, 3.5-inch IPS | Coming soon |

### Radar detectors

Both supported displays share the same detector protocol code and support the same detector models:

- **Uniden:** R4, R4W, R8, R8W, R9 and R9W
- **Radenso:** DS1
- **Valentine One:** Gen2

Some combinations still need physical testing. R9 (non-W) remains untested; DS1 support is early, and DS1 and V1 Gen2 have been physically tested on the T4-S3 but not yet on the CYD. Shared code does not mean every combination has been hardware-validated. Check the installer for current support details.

## Choose your look

Uniden (by Vortex Radar), Classic, Scope, Redline, Valentine One, Horizon, Nexus and Strata.

Strata offers seven home panels, vehicle branding, clock, dedicated color settings and a streamlined radar alert layout. Optional Pi information appears when linked.

[Theme previews](docs/THEMES.md) · [Strata guide](docs/STRATA.md)

## Getting started

1. Open the web installer in Chrome or Edge on a computer.
2. Connect your display with a USB data cable.
3. Select your board, look and Real or Demo build, then flash it.
4. Put your detector into Bluetooth pairing mode and power on EasyScreen.
5. Open the display menu to customize brightness, colors and layout.

Demo mode shows simulated alerts without a detector. For compatible phone apps such as R/Tach, pair the phone with EasyScreen after pairing the detector; see the [setup guide](docs/SETUP.md).

## Updates

After the initial USB installation, use **Menu > Software Update** (or **Update**) to connect to Wi-Fi, check for updates and install the latest version. Your installed look is retained. The [setup guide](docs/SETUP.md) explains pairing and recovery; the CYD also supports a local Wi-Fi update upload.

## Optional Pi + Spotter system

EasyScreen works independently. The Raspberry Pi box and ESP32 Spotter are designed to work together as an optional sensor system, with the Pi processing observations and sending results to EasyScreen.

- **[Raspberry Pi box](pi/README.md):** Sensor hub with web setup, system health, SDR monitoring, offline maps and local drive logs.
- **[ESP32 Spotter](docs/SPOTTER.md):** Bluetooth and Wi-Fi signature sensor connected to the Pi over USB.

### Smart learning

EasyScreen shares radar detector alerts with the Pi. Strong Ka, laser and selected K-band alerts (24.125 and 24.150 GHz, within ±5 MHz) trigger automatic recording of nearby sensor observations before, during and after the encounter.

The Pi builds a local database of recurring signatures and compares them with normal driving observations to help identify useful patterns. Radar alerts alone do not prove police presence. Users can review candidates and export privacy-filtered learning reports without sharing routes, GPS locations or personal device identifiers.

Strata offers Standard, Detailed and Minimal Pi display modes. Radar detector alerts always retain priority, and learning runs on the Pi rather than the display.

## Documentation

- [Setup and troubleshooting](docs/SETUP.md)
- [Themes and screenshots](docs/THEMES.md)
- [Technical and build guide](docs/TECHNICAL.md)
- [Supported board architecture](docs/BOARDS.md)

## License and safety

GNU General Public License v3.0 ([LICENSE](LICENSE)). Unofficial project, not affiliated with detector manufacturers. Vehicle logos belong to their respective owners. Follow local laws and avoid interacting with the screen while driving.
