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
| Cheap Yellow Display (CYD), ESP32-2432S028R, 2.8-inch (320 × 240) | Supported; eight looks |
| LilyGO T4-S3, 2.41-inch AMOLED (600 × 450) | Supported; eight looks |
| Elecrow CrowPanel Advance 3.5-inch ESP32-S3 IPS (480 × 320) | Supported; all nine looks in one install |

### Radar detectors

All three display families share the same detector protocol code and support the same detector models:

- **Uniden:** R4, R4W, R8, R8W, R9 and R9W
- **Radenso:** DS1
- **Valentine One:** Gen2
- **Escort:** MaxCam 360c, Max 4, Redline 360c, Redline Ci 360c, Max 360c, Max 360c MKII, Max 360 MKII and Max 3
- **Cobra:** RAD 700i, RAD 490i, RAD 480i and DualPro 360

Some combinations still need physical testing. R9 (non-W) has not been tested separately but should work the same as the R9W; DS1 support is early, and DS1 and V1 Gen2 have been physically tested on the T4-S3 but not yet on the CYD. Redline Ci 360c, the Max 360 models, Max 3, RAD 480i and DualPro 360 are new and have not been tried on a display yet; please report what you see. Shared code does not mean every combination has been hardware-validated. Check the installer for current support details.

### What you need for the display

| Function | What you need |
| --- | --- |
| Radar and laser alerts on screen | A supported display and detector (listed above), and USB power |
| First-time setup of the display | A computer with Chrome or Edge and a USB data cable |
| Phone apps such as R/Tach | The above, plus your phone |
| Over-the-air display updates | A Wi-Fi network |

That is all most people need. The [Pi box and Spotter](#optional-pi--spotter-system) are optional.

## Choose your look

Every display offers eight looks, and the CrowPanel adds a ninth, Bane. On CYD and LilyGO T4-S3 you pick one in the installer. The CrowPanel Advance installs [all nine at once](#crowpanel-all-in-one). Here are examples of the home and radar alert screens.

| Look | Home | Radar alert |
| --- | --- | --- |
| **Uniden (by Vortex Radar)** | <img src="docs/images/cyd-vortex-theme/idle.png" alt="Uniden (by Vortex Radar) home" width="150"> | <img src="docs/images/cyd-vortex-theme/ka-multi-alert.png" alt="Uniden (by Vortex Radar) alert" width="150"> |
| **Classic** | <img src="docs/images/classic-theme/idle.png" alt="Classic home" width="150"> | <img src="docs/images/classic-theme/ka-multi-alert.png" alt="Classic alert" width="150"> |
| **Scope** | <img src="docs/images/cyd-scope-theme/idle.png" alt="Scope home" width="150"> | <img src="docs/images/cyd-scope-theme/ka-multi-alert.png" alt="Scope alert" width="150"> |
| **Redline** | <img src="docs/images/t4s3-redline-theme/landscape-01_idle.png" alt="Redline home" width="150"> | <img src="docs/images/t4s3-redline-theme/landscape-10_ka_multi.png" alt="Redline alert" width="150"> |
| **Valentine One** | <img src="docs/images/t4s3-valentine-theme/landscape-01_idle.png" alt="Valentine One home" width="150"> | <img src="docs/images/t4s3-valentine-theme/landscape-10_ka_multi.png" alt="Valentine One alert" width="150"> |
| **Horizon** | <img src="docs/images/cyd-horizon-theme/idle.png" alt="Horizon home" width="150"> | <img src="docs/images/cyd-horizon-theme/ka-multi-alert.png" alt="Horizon alert" width="150"> |
| **Nexus** | <img src="docs/images/cyd-nexus-theme/idle.png" alt="Nexus home" width="150"> | <img src="docs/images/cyd-nexus-theme/alert.png" alt="Nexus alert" width="150"> |
| **Strata** | <img src="docs/images/cyd-strata-theme/idle.png" alt="Strata home" width="150"> | <img src="docs/images/cyd-strata-theme/alert.png" alt="Strata alert" width="150"> |

### CrowPanel all-in-one

One install holds all nine looks. Change look any time with **Menu > Display > Theme**, with no reflashing. Each look has its own screens and color settings.

| Strata | Classic | Uniden | Horizon |
| --- | --- | --- | --- |
| <img src="docs/images/crowpanel-strata-theme/idle.png" width="160" alt="CrowPanel Strata"> | <img src="docs/images/crowpanel-classic-theme/idle.png" width="160" alt="CrowPanel Classic"> | <img src="docs/images/crowpanel-uniden-theme/idle.png" width="160" alt="CrowPanel Uniden"> | <img src="docs/images/crowpanel-horizon-theme/idle.png" width="160" alt="CrowPanel Horizon"> |

| Redline | Scope | Valentine One | Nexus |
| --- | --- | --- | --- |
| <img src="docs/images/crowpanel-redline-theme/idle.png" width="160" alt="CrowPanel Redline"> | <img src="docs/images/crowpanel-scope-theme/idle.png" width="160" alt="CrowPanel Scope"> | <img src="docs/images/crowpanel-valentine-theme/idle.png" width="160" alt="CrowPanel Valentine One"> | <img src="docs/images/crowpanel-nexus-theme/idle.png" width="160" alt="CrowPanel Nexus"> |

**Bane** (CrowPanel only): a hooded watcher whose eyes take the band color, a signal ring on alerts and connection badges along the top.

| Home | Radar alert |
| --- | --- |
| <img src="docs/images/crowpanel-bane-theme/idle.png" width="160" alt="CrowPanel Bane home"> | <img src="docs/images/crowpanel-bane-theme/alert.png" width="160" alt="CrowPanel Bane alert"> |

### Strata on each display

The current Strata layout has seven selectable home panels, vehicle branding, clock and connection indicators. The single-radar alert screen shows direction and strength instead of speed. The optional Pi indicator appears when connected.

| Display | Speedometer | Vehicle & compass | Radar alert |
| --- | --- | --- | --- |
| CYD 2.8 | <img src="docs/images/cyd-strata-theme/idle.png" width="180" alt="CYD Strata speedometer"> | <img src="docs/images/cyd-strata-theme/brand-compass.png" width="180" alt="CYD Strata vehicle compass"> | <img src="docs/images/cyd-strata-theme/alert.png" width="180" alt="CYD Strata single alert"> |
| LilyGO T4-S3 | <img src="docs/images/t4s3-strata-theme/idle.png" width="180" alt="LilyGO Strata speedometer"> | <img src="docs/images/t4s3-strata-theme/brand-compass.png" width="180" alt="LilyGO Strata vehicle compass"> | <img src="docs/images/t4s3-strata-theme/alert.png" width="180" alt="LilyGO Strata single alert"> |
| CrowPanel Advance 3.5 | <img src="docs/images/crowpanel-strata-theme/idle.png" width="180" alt="CrowPanel Strata speedometer"> | <img src="docs/images/crowpanel-strata-theme/brand-compass.png" width="180" alt="CrowPanel Strata vehicle compass"> | <img src="docs/images/crowpanel-strata-theme/alert.png" width="180" alt="CrowPanel Strata single alert"> |

Strata previews render the current shared firmware drawing code at each board's landscape resolution, with sample telemetry and host substitute fonts. They are not physical screen captures.

[More theme previews](docs/THEMES.md)

## Getting started

1. Open the web installer in Chrome or Edge on a computer.
2. Connect your display with a USB data cable.
3. Select your board, look and Real or Demo build, then flash it.
4. Put your detector into Bluetooth pairing mode and power on EasyScreen.
5. Open the display menu to customize brightness, colors and layout. Step 4 of the installer shows only the supported USB settings for the selected board/look; it also explains settings that must be adjusted on the display. Connect and confirm the installed look before changing values.

Demo mode shows simulated alerts without a detector. For compatible phone apps such as R/Tach, pair the phone with EasyScreen after pairing the detector; see the [setup guide](docs/SETUP.md).

## Auto brightness

Pick **Auto** as the brightness setting. The CYD follows its light sensor. The CrowPanel has no sensor we know of, so it dims to 30% between sunset and sunrise, using rough monthly times once its clock is set.

## Updates

After the initial USB installation, use **Menu > Software Update** (or **Update**) to connect to Wi-Fi, check for updates and install the latest version. Your installed look is retained.

**CrowPanel owners with a single-look install:** flash once over USB with the web installer to move to the all-in-one. Wi-Fi updates no longer reach single-look installs.

 The [setup guide](docs/SETUP.md) explains pairing and recovery; the CYD also supports a local Wi-Fi update upload. On CrowPanel, use Settings > Connections > Wi-Fi setup and Settings > System > Software update.

## Optional Pi + Spotter system

EasyScreen works independently. The Raspberry Pi box and ESP32 Spotter are designed to work together as an optional sensor system, with the Pi processing observations and sending results to EasyScreen.

- **[Raspberry Pi box](pi/README.md):** Sensor hub with web setup, system health, offline maps and local drive logs.
- **Radio scanning (RTL-SDR):** Monitors nearby police and public-safety radio transmission activity on local 700/800 MHz channels, plus FirstNet Band 14 activity. An optional second RTL-SDR adds VHF or UHF monitoring based on local channel availability. The Pi combines radio activity with Spotter observations and radar detector alerts to provide confidence-based notifications. Radio activity alone does not confirm a police vehicle, and the system does not decode radio conversations.
- **[Backup and restore](pi/BACKUP.md):** Keep an encrypted copy of the Pi's drive log, learning and maps.
- **[ESP32 Spotter](docs/SPOTTER.md):** Bluetooth and Wi-Fi signature sensor connected to the Pi over USB.

### Equipment needed for each Pi + Spotter function

| Function | What you need |
| --- | --- |
| **Pi box** (needed for every row below) | Raspberry Pi 3 or later, 16 GB+ microSD card, 2.5 A car USB supply (a Pi 5 needs more), display firmware 1.3.0 or later, and a phone or computer for its web page |
| Police gear detection over Bluetooth and 2.4 GHz Wi-Fi | Spotter: a classic ESP32 board (such as ESP32-WROOM-32U with a 2.4 GHz antenna) and a USB data cable |
| 5 GHz Wi-Fi detection | A second Spotter: an ESP32-C5 board, connected by its **UART** port |
| 700/800 MHz radio and FirstNet Band 14 activity | RTL-SDR (such as Nooelec NESDR Smart v5) with a 700-800 MHz antenna |
| VHF or UHF radio activity | A second RTL-SDR with a VHF or UHF antenna, matching what your area uses |
| Channels that follow your location, places on the map | USB GPS puck (u-blox) |
| Drive log, learning, offline maps | USB flash drive (8 GB+ for maps) |
| Backup of the Pi's data | The USB drive above and somewhere to keep the copy; see [backup and restore](pi/BACKUP.md) |

A Raspberry Pi has four USB ports. With more than four USB devices (for example two Spotters, two RTL-SDRs, GPS and a flash drive), add a USB hub, preferably a powered one.

### Smart learning

EasyScreen shares radar detector alerts with the Pi. On the CrowPanel, a PI button appears on the home screen while a Pi is connected, for marking an encounter by hand; strong alerts are recorded automatically.

Strong Ka, laser and selected K-band alerts (24.125 and 24.150 GHz, within ±5 MHz) trigger automatic recording of nearby sensor observations before, during and after the encounter.

The Pi builds a local database of recurring signatures and compares them with normal driving observations to help identify useful patterns. Radar alerts alone do not prove police presence. Users can review candidates and export privacy-filtered learning reports without sharing routes, GPS locations or personal device identifiers.

Radar detector alerts retain priority, and learning runs on the Pi rather than the display.

## Documentation

- [Setup and troubleshooting](docs/SETUP.md)
- [Themes and screenshots](docs/THEMES.md)
- [Technical and build guide](docs/TECHNICAL.md)
- [Supported board architecture](docs/BOARDS.md)

## License and safety

GNU General Public License v3.0 ([LICENSE](LICENSE)). The Escort and Cobra login uses keys and a method published by [esclib](https://github.com/qoq/esclib.github.io) (qoq), under the GNU Affero General Public License v3.0 ([LICENSES/AGPL-3.0.txt](LICENSES/AGPL-3.0.txt)). Unofficial project, not affiliated with detector manufacturers. Vehicle logos belong to their respective owners. Follow local laws and avoid interacting with the screen while driving.
