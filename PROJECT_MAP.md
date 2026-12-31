# EasyScreen project map

Navigation index, not a call graph; inspect the selected file before editing. Add, move or remove entries when paths change. Read AGENTS.md first. Uniden keeps the legacy `cyd_vortex` paths. Skip generated dist files, preview images, fonts and vendored libraries.

## Where to look
| Task | Start here |
|---|---|
| Build targets | `platformio.ini` |
| Shared display behavior | `src/core/app.cpp` |
| Detector protocols | `src/core/*_protocol.h`, `src/core/ble_task.h` |
| CYD screens | `src/boards/cyd/` (Uniden: `src/boards/cyd_vortex/`) |
| CrowPanel / T4-S3 screens | `src/boards/crowpanel/`, `src/boards/t4s3/` |
| Shared theme drawing and settings | `src/boards/*_style.h`, `src/boards/theme_opts.h` |
| Web installer | `tools/tool_template.html`, `tools/make_tool.py`, `index.html` |
| Pi phone pages | `pi/easyscreen_pi/web.py` |
| Pi alerts, accuracy, replay | `pi/easyscreen_pi/hub.py`, `rules.py`, `learning.py`, `replay.py` |
| Pi radio channels | `pi/easyscreen_pi/sdr.py`, `radio.py`, `freqs.py`, `pi/freqs/` |
| Pi USB storage and backup | `pi/easyscreen_pi/usb_setup.py`, `secure_*.py`, `backup_*.py` |
| Pi recovery (reconnect drive, backup file restore, settings copy) | `pi/easyscreen_pi/recovery.py`, `settings_copy.py`, `pi/tests/test_recovery.py` |
| Spotter | `src/spotter/`, `pi/easyscreen_pi/spotter.py` |
| Release and CI | `.github/workflows/`, `tools/select_ci.py` |

## Firmware core

- `src/core/app.cpp`
- `src/core/ble_link.h`
- `src/core/ble_task.h`
- `src/core/commands.h`
- `src/core/core.h`
- `src/core/demo_feed.h`
- `src/core/diag.h`
- `src/core/ds1_protocol.h`
- `src/core/escort_keys.h`
- `src/core/escort_protocol.h`
- `src/core/fw_version.h`
- `src/core/image_board.h`
- `src/core/link_policy.h`
- `src/core/link_text.h`
- `src/core/manifest.h`
- `src/core/mute_hold.h`
- `src/core/mute_service.h`
- `src/core/net_update.h`
- `src/core/r8_protocol.h`
- `src/core/relay.h`
- `src/core/relay_gate.c`
- `src/core/spotter_link.h`
- `src/core/uniden_settings.h`
- `src/core/v1_protocol.h`

## Board and theme source

- `src/boards/classic_style.h`
- `src/boards/crowpanel/board.h`
- `src/boards/crowpanel/board_ui.h`
- `src/boards/crowpanel/board_ui_lvgl.h`
- `src/boards/crowpanel/classic_native.h`
- `src/boards/crowpanel/dirty_regions.h`
- `src/boards/crowpanel/display_lgfx.h`
- `src/boards/crowpanel/horizon_data.h`
- `src/boards/crowpanel/horizon_native.h`
- `src/boards/crowpanel/live_strata.h`
- `src/boards/crowpanel/lvgl_runtime.h`
- `src/boards/crowpanel/native_layout.h`
- `src/boards/crowpanel/orientation.h`
- `src/boards/crowpanel/rtc_bm8563.h`
- `src/boards/crowpanel/rtc_calendar.h`
- `src/boards/crowpanel/strata_geometry.h`
- `src/boards/crowpanel/strata_lvgl.h`
- `src/boards/crowpanel/strata_menu.h`
- `src/boards/crowpanel/touch.h`
- `src/boards/crowpanel/touch_logic.h`
- `src/boards/crowpanel/uniden_font_OFL.txt`
- `src/boards/crowpanel/redline_native.h`
- `src/boards/crowpanel/scope_native.h`
- `src/boards/crowpanel/valentine_native.h`
- `src/boards/crowpanel/nexus_native.h`
- `src/boards/crowpanel/look_switch.h` (all-in-one theme switcher)
- `src/boards/crowpanel/scope_font20.c` (also 26, 34, 44)
- `src/boards/crowpanel/uniden_native.h`
- `src/boards/crowpanel/uniden_numbers.c`
- `src/boards/crowpanel/wifi_editor.h`
- `src/boards/crowpanel/wifi_scan.h`
- `src/boards/cyd/board.h`
- `src/boards/cyd/board_ui.h`
- `src/boards/cyd/brands.h`
- `src/boards/cyd/custom_logo1.h`
- `src/boards/cyd/custom_logo2.h`
- `src/boards/cyd/cyd_classic.h`
- `src/boards/cyd/cyd_horizon.h`
- `src/boards/cyd/cyd_nexus.h`
- `src/boards/cyd/cyd_panel_colors.h`
- `src/boards/cyd/cyd_pi.h`
- `src/boards/cyd/cyd_redline.h`
- `src/boards/cyd/cyd_scope.h`
- `src/boards/cyd/cyd_strata.h`
- `src/boards/cyd/cyd_ui.h`
- `src/boards/cyd/partitions_ota.csv`
- `src/boards/cyd/strata_board.h`
- `src/boards/cyd/test_display.cpp`
- `src/boards/cyd/touch.h`
- `src/boards/cyd_vortex/board.h`
- `src/boards/cyd_vortex/board_ui.h`
- `src/boards/cyd_vortex/cyd_lvgl.cpp`
- `src/boards/cyd_vortex/cyd_lvgl.h`
- `src/boards/cyd_vortex/cyd_ui.h`
- `src/boards/cyd_vortex/lv_conf_cyd.h`
- `src/boards/cyd_vortex/touch.h`
- `src/boards/horizon_style.h`
- `src/boards/nexus_layout.h`
- `src/boards/nexus_style.h`
- `src/boards/redline_style.h`
- `src/boards/scope_style.h`
- `src/boards/strata_clock.h`
- `src/boards/strata_data.h`
- `src/boards/strata_layout.h`
- `src/boards/strata_logo.h`
- `src/boards/strata_style.h`
- `src/boards/t4s3/board.h`
- `src/boards/t4s3/board_ui.h`
- `src/boards/t4s3/lv_conf.h`
- `src/boards/t4s3/t4s3_classic.h`
- `src/boards/t4s3/t4s3_gfx.h`
- `src/boards/t4s3/t4s3_horizon.h`
- `src/boards/t4s3/t4s3_lvgl.cpp`
- `src/boards/t4s3/t4s3_lvgl.h`
- `src/boards/t4s3/t4s3_net.h`
- `src/boards/t4s3/t4s3_nexus.h`
- `src/boards/t4s3/t4s3_pi.h`
- `src/boards/t4s3/t4s3_redline.h`
- `src/boards/t4s3/t4s3_scope.h`
- `src/boards/t4s3/t4s3_strata.h`
- `src/boards/t4s3/t4s3_ui.h`
- `src/boards/t4s3/t4s3_valentine.h`
- `src/boards/uniden_style.h`
- `src/boards/valentine_style.h`
- `src/boards/theme_opts.h` — theme settings listed to the web installer.
- `src/boards/t4s3/fonts/`, `src/boards/cyd_vortex/fonts/`, `src/boards/cyd/*pt7b.h` — generated fonts; skip.

## Diagnostics and Spotter

- `src/diagnostics/crowpanel.cpp`
- `src/diagnostics/crowpanel_lgfx.cpp`
- `src/spotter/axon_checks.h`
- `src/spotter/spotter_main.cpp`
- `src/spotter/spotter_match.h`
- `src/spotter/spotter_sigs.h`

## Pi source and deployment

- `pi/README.md`
- `pi/community/learned.json`
- `pi/easyscreen-pi.conf`
- `pi/easyscreen-pi.service`
- `pi/easyscreen_pi/__init__.py`
- `pi/easyscreen_pi/__main__.py`
- `pi/easyscreen_pi/autoupdate.py` — power-up update check and the display's NOW / LATER; `pi/tests/test_autoupdate.py`.
- `src/boards/crowpanel/update_prompt.h` — that screen on the CrowPanel; `test/crowpanel_update_prompt/test_prompt.cpp`.
- `pi/easyscreen_pi/branding.py`
- `pi/easyscreen_pi/config.py`
- `pi/easyscreen_pi/control.py`
- `pi/easyscreen_pi/diagnostics.py`
- `pi/easyscreen_pi/display.py`
- `pi/easyscreen_pi/eventlog.py`
- `pi/easyscreen_pi/freqs.py`
- `pi/easyscreen_pi/gps.py`
- `pi/easyscreen_pi/hardware_test.py` — isolated USB test supervisor and cached installer status.
- `pi/easyscreen_pi/hardware_test_fixture.py` — synthetic encrypted loop lifecycle.
- `pi/easyscreen_pi/hardware_test_health.py` — read-only USB/power preflight and cleanup/recovery checks.
- `pi/easyscreen_pi/hardware_test_report.py` — atomic system-filesystem test evidence.
- `pi/easyscreen_pi/replacement.py` — R9 offline replacement workflow, durable original-backup evidence, tested-spare binding, capacity check and supervised recovery.
- `pi/easyscreen_pi/migration_worker.py` — offline pinned-device primitives, service maintenance interlock and verified restore/reopen; original in-place conversion remains disabled.
- `pi/easyscreen_pi/health.py`
- `pi/easyscreen_pi/health_report.py`
- `pi/easyscreen_pi/hub.py`
- `pi/easyscreen_pi/learning.py`
- `pi/easyscreen_pi/maps.py`
- `pi/easyscreen_pi/netinfo.py`
- `pi/easyscreen_pi/pairing.py`
- `pi/easyscreen_pi/persist.py`
- `pi/easyscreen_pi/protocol.py`
- `pi/easyscreen_pi/provision.py`
- `pi/easyscreen_pi/radio.py`
- `pi/easyscreen_pi/sdr.py`
- `pi/easyscreen_pi/spotter.py`
- `pi/easyscreen_pi/storage.py`
- `pi/easyscreen_pi/updater.py`
- `pi/easyscreen_pi/web.py`
- `pi/guard.sh`
- `pi/install.sh`
- `pi/tests/test_health_report.py`
- `pi/tests/test_hardware_test.py`
- `pi/tests/test_hardware_test_report.py`
- `pi/tests/test_hardware_test_reliability.py`
- `pi/tests/test_hardware_test_r8.py` — lifetime pin, sanitized cryptsetup evidence, report-bound recovery, dependency handling.
- `pi/tests/test_replacement.py` — R9 original exclusion, tested-spare proof, two-copy authentication/capacity, maintenance lock, cancellation and reopen tests.
- `pi/easyscreen_pi/backup_*.py` — encrypted backup, verify, restore, jobs.
- `pi/easyscreen_pi/secure_storage.py`, `secure_enrollment.py`, `storage_diagnostics.py`, `usb_setup.py`, `setup_worker.py`, `tls.py` — encrypted USB setup.
- `pi/easyscreen_pi/migration_identity.py`, `migration_plan.py`, `migration_proof.py` — migration safety.
- `pi/easyscreen_pi/rules.py`, `replay.py` — alert combination rule and replay.
- `pi/freqs/` — per-state channel data; do not read the .gz files.
- `pi/tests/test_*.py` — includes backup, storage, sharing and USB setup tests.

## Installer, build and release

- `.github/workflows/ci.yml`
- `.github/workflows/crowpanel-diagnostics.yml`
- `.github/workflows/crowpanel-native-candidate.yml`
- `.github/workflows/installer-refresh.yml`
- `.github/workflows/installer-settings.yml`
- `.github/workflows/nexus-previews.yml`
- `.github/workflows/pi-freqs.yml`
- `.github/workflows/release-retention.yml`
- `.github/workflows/release.yml`
- `.github/workflows/spotter-release.yml`
- `crowpanel/tools/board.json`
- `cyd/tools/board.json`
- `index.html`
- `platformio.ini`
- `spotter/tools/board.json`
- `t4s3/tools/board.json`
- `tools/bump_version.py`
- `tools/firmware_fingerprint.py`
- `tools/make_brands.py`
- `tools/make_gfxfont.py`
- `tools/make_logo.py`
- `tools/make_manifest.py`
- `tools/make_tool.py`
- `tools/merge_learned.py`
- `tools/merge_settings_dump.py`
- `tools/package_candidate.py`
- `tools/port_by_serial.py`
- `tools/register_nexus_previews.py`
- `tools/release_images.py`
- `tools/render_strata_previews.py`
- `tools/select_ci.py`
- `tools/shot.py`
- `tools/spotter_sigs.py`
- `tools/summarize_radar_learning.py`
- `tools/test_crowpanel_catalog.py`
- `tools/test_installer_settings.py`
- `tools/test_select_ci.py`
- `tools/tool_template.html`
- `tools/trim_brands.py`
- `tools/update_branch.py`

## Tests

- `test/crowpanel_classic/test_classic.cpp`
- `test/crowpanel_horizon/test_horizon.cpp`
- `test/crowpanel_native/test_layout.cpp`
- `test/crowpanel_rtc/test_calendar.cpp`
- `test/crowpanel_strata_menu/test_menu.cpp`
- `test/crowpanel_redline/test_redline.cpp`
- `test/crowpanel_scope/test_scope.cpp`
- `test/crowpanel_valentine/test_valentine.cpp`
- `test/crowpanel_nexus/test_nexus.cpp`
- `test/crowpanel_all/test_all.cpp`
- `test/crowpanel_uniden/test_uniden.cpp`
- `test/crowpanel_wifi_editor/test_wifi_editor.cpp`
- `test/crowpanel_wifi_scan/test_scan.cpp`
- `test/cyd_classic_sim/Arduino.h`
- `test/cyd_classic_sim/Preferences.h`
- `test/cyd_classic_sim/TFT_eSPI.h`
- `test/cyd_classic_sim/build.sh`
- `test/cyd_classic_sim/diag.h`
- `test/cyd_classic_sim/gapcheck.py`
- `test/cyd_classic_sim/net_update.h`
- `test/cyd_classic_sim/pgmspace.h`
- `test/cyd_classic_sim/ppm2png.py`
- `test/cyd_classic_sim/sim.cpp`
- `test/cyd_classic_sim/tft_sim.cpp`
- `test/cyd_panel_colors_test.cpp`
- `test/cyd_vortex_sim/Arduino.h`
- `test/cyd_vortex_sim/Preferences.h`
- `test/cyd_vortex_sim/build.sh`
- `test/cyd_vortex_sim/ppm2png.py`
- `test/cyd_vortex_sim/sim.cpp`
- `test/esc_alert_test.cpp`
- `test/esc_test.cpp`
- `test/host_test.cpp`
- `test/nexus_test.cpp`
- `test/pi/display_snapshot_test.cpp`
- `test/pi/run.sh`
- `test/pi/test_pi.py`
- `test/spotter/match_test.cpp`
- `test/spotter/run.sh`
- `test/strata_logo_test.cpp`
- `test/strata_preview.cpp`
- `test/strata_test.cpp`
- `test/t4s3_ui_sim/Arduino.h`
- `test/t4s3_ui_sim/build.sh`
- `test/t4s3_ui_sim/esp_sleep.h`
- `test/t4s3_ui_sim/ppm2png.py`
- `test/t4s3_ui_sim/sim.cpp`
- `test/v1_test.cpp`
- `tests/crowpanel_dirty_host.cpp`
- `tests/crowpanel_render_host.cpp`
- `tests/crowpanel_touch_host.cpp`
- `test/pi/bughunt_test.py`, `test/pi/dual_spotter_test.py`, `test/pi/replay_test.py`

## Documentation

- `README.md`
- `docs/BOARDS.md`
- `docs/CYD_DISPLAY_COMPAT.md`
- `docs/MERGE_TEST.md`
- `docs/R8WLINK_NOTES.md`
- `docs/ROADMAP.md`
- `docs/SECURITY_REVIEW.md`
- `docs/SETUP.md`
- `docs/SPOTTER.md`
- `docs/STRATA.md`
- `docs/T4S3_PORT.md`
- `docs/TECHNICAL.md`
- `docs/THEMES.md`

- `pi/easyscreen_pi/computer_migration.py` — R10A authenticated SD archive + independent computer-file readback, offline replacement and supervised resume. No format HTTP route.
- `pi/tests/test_computer_migration.py` — R10A durable evidence, full-file readback, reserved original mount, physical exclusion, pre-write reauthentication and offline-only checks.
- `pi/tests/test_frozen_database.py` — R10A.1 real SQLite journal recovery regressions; source remains read-only, journal recovery only on independent private clone.
- `docs/ARCHITECTURE.md`, `docs/ALERT_OUTCOMES.md`, `docs/REPLAY.md`, `docs/SHARING_CONSENT.md`
- `docs/DEVELOPMENT_HISTORY.md` — archive; do not read by default.

## Batch 9 archive export
- `pi/easyscreen_pi/report_envelope.py` — optional privacy-preserving archival wrapper for a format-1 aggregate.
- `pi/tests/test_report_envelope.py` — canonical payload digest and export-limit regression.

## CI caching (CI-4 candidate)
- `.github/actions/setup-platformio/action.yml` — shared toolchain setup and isolated library caches for CI/release/candidate builds.
- `tools/ci-platformio-requirements.txt`, `tools/ci-pi-requirements.txt` — existing dependency specifications for CI download-cache keys.

## CI release dependencies (CI-5 candidate)
- `tools/test_release_workflow.py` — regression guard for version gate, parallel release builds/host tests, artifact requirement and publication/OTA ordering.

## CI-6 exact-commit reuse candidate
- `tools/ci_release_artifact.py`, `tools/test_ci_release_artifact.py` — trusted main CI firmware evidence, integrity verification and fail-closed restore.

## Batch 10A–10C review package
- `pi/easyscreen_pi/review_package.py` — portable inspection-only contract.
- `pi/tests/test_review_package.py` — shared v1 compatibility and strict parsing vectors.
- `docs/REVIEW_PACKAGE_CONTRACT.md` — format and extension policy.

## Installer S1–S3 and normal health reliability
- `docs/PI_INSTALLER_SIMPLIFICATION.md` — source-backed existing flow map, proposed guided wizard, terminology and hardware-validation gate.
- `pi/tests/test_health_report.py` — privacy-safe snapshot robustness and ordinary power-status classification.

- `pi/tests/installer_simulator/index.html` — S4–S6 standalone offline fictional wizard.
- `pi/tests/installer_simulator/simulator.test.cjs` — model and simulated DOM regression suite.

## Source-rendered documentation previews

- `docs/preview_tools/strata.cpp`, `docs/preview_tools/render_strata.py` — host adapter for shared Strata firmware drawing geometry; native landscape dimensions, synthetic data and substitute fonts.

- `pi/easyscreen_pi/privacy.py`: consent text version and the last privacy check on outgoing reports.
