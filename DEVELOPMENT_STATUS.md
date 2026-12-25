# Development checkpoint — EasyScreen

Updated 2026-12-25 (through release 1.5.19, commit a44710b). Keep this file under about 60 lines: replace old state, and move detail worth keeping to docs/DEVELOPMENT_HISTORY.md (do not read that by default).

## Resume protocol
Read AGENTS.md, this file and PROJECT_MAP.md (search the map; no need to read it all). Open docs/ARCHITECTURE.md only if dependencies matter. Update this checkpoint in the same batch as meaningful work.

## Current state
- Display release 1.5.19: screen layout (flip and HUD mirror) on CrowPanel Strata and Horizon.
- 1.5.18: the Pi can update the 5 GHz (ESP32-C5) Spotter.
- Pi (2026-12-23): radio channels come from the FCC license database (pi/freqs/, one file per state, plus index.json); sweeps narrowed to the area; second dongle stays on VHF unless there is none or second_band = uhf.
- Encounter-accuracy and bug-fixes work is merged to main.
- From the next release: release page gets one zip per hardware family plus the two Spotter images; dist/ is unchanged. Packaging step tested locally; no real release yet.
- Installer is now dist/installer.html (same site link): downloads firmware from the dist/ folders when used; dist/previous/ is the fallback release, filled by release.yml.
- Git history was rewritten 2026-12-24 to remove old installer pages and firmware. Re-clone; never push from an older clone.
- 1.5.20 (release triggered 2026-12-24): CrowPanel "Screen layout" opens a list instead of cycling. Host tests and crowpanel_strata build passed; not tried on hardware.
- 1.5.20 OTA update confirmed on hardware by the owner (CrowPanel, 2026-12-24).
- Merged 2026-12-24 (PR #54): web installer gets a 5 GHz (ESP32-C5) Spotter choice, flashed with esptool-js 0.7.1 (0.6.0 failed to identify the owner's C5). Simulated only; not tried on the board.

- Released 2026-12-25 via spotter-release/0.3.4 (Spotter 0.3.4, Pi 0.3.40; confirm the workflow passed): Spotter 0.3.4 lists fleet routers at 60 and repeats unmatched devices every 5 s. Pi: marks teach from 30 s each side; learned name patterns alert at 70 (two sightings, one peaked, or approved); one NOT POLICE needs 4 police sightings to outweigh, two need 5. A device hidden by NOT POLICE can be earned back. Host tests only, not tried on hardware. The 5 GHz (C5) Spotter gets it with the next display release.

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
