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

| Displays | Radar detectors |
| --- | --- |
| Cheap Yellow Display (CYD), ESP32-2432S028R, 2.8-inch | Uniden R4, R4W, R8, R8W, R9, R9W |
| LilyGO T4-S3 | Radenso DS1, Valentine One Gen2 |

Compatibility varies by model and firmware. R9 (non-W) remains untested; DS1 support is early and physically tested on T4-S3 only. V1 Gen2 alerts and mute have been tested on T4-S3, not CYD. Check the installer for the latest detector list and support status. CrowPanel support is experimental, not a stable installer target.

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

## Optional add-ons

EasyScreen works independently. Neither add-on is required for radar alerts, settings or updates.

- **[Raspberry Pi box](pi/README.md):** Optional sensor hub with a web setup wizard, system health, offline maps, local drive logs and radar-triggered signature learning. Privacy-filtered learning reports can be exported for review.
- **[ESP32 Spotter](docs/SPOTTER.md):** Optional Bluetooth/Wi-Fi signature sensor.

Pi observations are indications, not proof of police presence. Strata offers Standard, Detailed and Minimal Pi display modes; detector alerts retain priority.

## Documentation

- [Setup and troubleshooting](docs/SETUP.md)
- [Themes and screenshots](docs/THEMES.md)
- [Technical and build guide](docs/TECHNICAL.md)
- [Supported board architecture](docs/BOARDS.md)

## License and safety

GNU General Public License v3.0 ([LICENSE](LICENSE)). Unofficial project, not affiliated with detector manufacturers. Vehicle logos belong to their respective owners. Follow local laws and avoid interacting with the screen while driving.
