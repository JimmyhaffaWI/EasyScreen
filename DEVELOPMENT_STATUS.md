# Development checkpoint — EasyScreen

Updated 2026-12-27 (release 1.5.22 triggered). Keep this file under about 60 lines: replace old state, and move detail worth keeping to docs/DEVELOPMENT_HISTORY.md (do not read that by default).

## Resume protocol
Read AGENTS.md, this file and PROJECT_MAP.md (search the map; no need to read it all). Open docs/ARCHITECTURE.md only if dependencies matter. Update this checkpoint in the same batch as meaningful work.

## Current state
- 1.6.2 (released 2026-12-31): fixes the CrowPanel all-in-one startup crash; owner confirmed it runs.
- 1.6.3 (released 2026-12-31): CYD menu cleanup (even text sizes, one Back on Strata, no flickering light number, cut-off labels fixed); owner confirmed the CYD menus look good. CYD simulators (test/cyd_classic_sim, test/cyd_vortex_sim) fixed 2026-12-31: all nine looks run; SIM_ALL=1 also renders menus (touch areas checked in the TFT looks). Not run by CI.
- 2026-12-31: added a ninth CrowPanel look, Bane (bane_native.h, all-in-one build only; test/crowpanel_bane). Screens checked as renders only, never on hardware.
- Branch crow-looks (not released): CrowPanel Redline, Scope, Valentine One and Nexus looks (envs crowpanel_<look> and _demo; <look>_native.h on the Classic data path), each with its own screens, colors/settings page and PI log button (Classic too). Added on crow-looks: Escort lock out on all looks, Classic press-and-hold sensitivity, alert hold, Strata radar colors (on its color page), Pi/Spotter rows on Diagnostics, separate Uniden and Classic colors; builds only, not tried on hardware. Manual PI button is on home screens only; radar/laser alerts are auto-tagged by the Pi; Pi-box alerts keep POLICE / NOT POLICE. Host tests and builds passed; mock screenshots only, nothing tried on hardware; menus not visually checked; Scope sweep speed unknown. All-in-one build (envs crowpanel_all, _demo; look_switch.h; Menu > Display > Theme) holds all eight looks: Strata (default), Uniden, Classic, Horizon, Redline, Scope, Valentine One, Nexus. With the switcher, Uniden Scanning bar and Strata Vehicle branding sit under System. Builds use C++11 (test host code with -std=c++11). Next: owner tries crowpanel_all_demo on the Crow. Owner decision 2026-12-31 (sole Crow user): the all-in-one replaces all single-look Crow builds. 1.6.0 (push requested 2026-12-31, result not checked) stops building them. 1.6.0 is released; the single-look dist folders and dist/previous/crowpanel_* were removed 2026-12-31 (tag crow-single-looks-backup keeps a copy).
- Display 1.5.24 (release requested 2026-12-30, result not checked): all Escort/Cobra models except Redline EX selectable; RAD 480i and DualPro 360 code added. Host and installer tests, CYD, T4-S3 and CrowPanel Strata builds passed. New models untried on hardware.
- Display 1.5.23 + Pi 0.3.45 (release requested 2026-12-30, result not checked): Pi checks for updates at power-up, CrowPanel asks NOW / LATER, NOW installs all pending. Host tests and CrowPanel/CYD builds passed; T4-S3 not built locally (SensorLib download failed). Not tried on hardware. No NOW / LATER screen on CYD or T4-S3 yet.
- Pi 0.3.44 (pushed 2026-12-27): page and login header now read "EasyScreen Pi Control Center" beside the detector drawing, like the Windows app. Checked in a desktop browser render; not on a phone or the Pi.
- Pi 0.3.43 (pushed 2026-12-27): Software updates has one button per item plus Install all; a failed Spotter flash no longer stops the Pi program update. Host tests only.
- Pi 0.3.42 (pushed 2026-12-27): a failed Spotter flash now shows esptool's last 8 lines. Open: C5 update from the Pi fails with "Invalid head of packet"; which Pi version the failing run used is not confirmed.
- Pi 0.3.41 (pushed 2026-12-27): flashes the ESP32-C5 Spotter at 115200 (owner hit esptool "Invalid head of packet"; cause not confirmed), and ships the PR #56 recovery work. Host tests only, neither tried on hardware.
- 1.5.22 (triggered 2026-12-27, result not checked): CrowPanel Strata main-screen +PI mark now tags POLICE on tap (it had no touch action). Strata tests and crowpanel_strata build passed; not tried on hardware.
- Display release 1.5.19: screen layout (flip and HUD mirror) on CrowPanel Strata and Horizon.
- 1.5.18: the Pi can update the 5 GHz (ESP32-C5) Spotter.
- Pi (2026-12-23): radio channels come from the FCC license database (pi/freqs/, one file per state, plus index.json); sweeps narrowed to the area; second dongle stays on VHF unless there is none or second_band = uhf.
- Encounter-accuracy and bug-fixes work is merged to main.
- Installer is now dist/installer.html (same site link): downloads firmware from the dist/ folders when used; dist/previous/ is the fallback release, filled by release.yml.
- Git history was rewritten 2026-12-24 to remove old installer pages and firmware. Re-clone; never push from an older clone.
- 1.5.20 (release triggered 2026-12-24): CrowPanel "Screen layout" opens a list instead of cycling. Host tests and crowpanel_strata build passed; not tried on hardware.
- 1.5.20 OTA update confirmed on hardware by the owner (CrowPanel, 2026-12-24).
- Merged 2026-12-24 (PR #54): web installer gets a 5 GHz (ESP32-C5) Spotter choice, flashed with esptool-js 0.7.1 (0.6.0 failed to identify the owner's C5). Simulated only; not tried on the board.

- Released 2026-12-25 via spotter-release/0.3.4 (Spotter 0.3.4, Pi 0.3.40; release workflow passed): Spotter 0.3.4 lists fleet routers at 60 and repeats unmatched devices every 5 s. Pi: marks teach from 30 s each side; learned name patterns alert at 70 (two sightings, one peaked, or approved); one NOT POLICE needs 4 police sightings to outweigh, two need 5. A device hidden by NOT POLICE can be earned back. Host tests only, not tried on hardware. 1.5.21 (release triggered 2026-12-25, result not yet checked) publishes it for the 5 GHz (C5) Spotter; no display feature changes.

- Merged 2026-12-26 (PR #56), released in Pi 0.3.41: reconnect an encrypted drive on a new SD card, settings copy on the USB drive, backup file download and upload-restore, maps re-download. Tests use simulated devices (real age and cryptsetup keyslot checked on files). Not tried on a Pi. Next: spare-drive trial, then decide on requiring encryption at first setup (not built).

## Not yet verified on hardware (as last recorded; confirm before relying on it)
- Spare-drive encrypted setup, backup and restore trial on a Pi; power-loss recovery; recording new data while driving.
- "Check the drive" fix (Pi 0.3.35) on a real Pi.
- 5 GHz Spotter (C5): Pi updates. (Installer flash and Pi detection confirmed by the owner 2026-12-24, with both Spotters and both SDRs on the CrowPanel.)
- Encounter timeline, sensor health, replay and accuracy pages (Pi 0.3.31-0.3.33) on a Pi.
- Display bug-hunt fixes (1.5.15), log page password (1.5.17), web installer theme settings (1.5.16) on boards.
- 1.5.19 and 2026-12-23 Pi radio changes: no hardware result recorded.

## Open decisions and next steps
- Owner to decide whether state and month stay in the learned-data report.
- Batch 13 (statistics) waits on recorded, marked encounters.
- Code not yet reviewed: theme drawing files, most CrowPanel and CYD Uniden screens, in-place migration worker (build-gated off), secure storage and enrollment.
