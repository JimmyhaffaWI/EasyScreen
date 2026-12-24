# Development history (archive)

Older checkpoints, kept verbatim. Not needed for normal work; search it only for past detail. Statements about branches or open items may be out of date.

Updated 2026-12-20. Scope: display, optional Pi and repository organization.

## Organization roadmap
- O1: complete — AGENTS.md committed.
- O2: complete — PROJECT_MAP.md committed; tracked paths verified.
- O3: complete — initial architecture and direct dependency guide committed.
- O4: checkpoint established by this file.
- O5: complete — cleanup inventory recorded.
- O6: complete — exact documentation exclusions implemented in EasyScreen; EXE layout retained; duplicate consolidation deferred.
- O7: complete — consolidated workflow results checked.

## Resume protocol
Read AGENTS.md, PROJECT_MAP.md and the architecture guide. Use the next actionable step below; retrieve exact paths directly. Update this checkpoint in the same batch as meaningful progress. Record commit/PR references, tests actually run, results, blockers and next step. Distinguish conversation-reported status from repository-verified results. Do not repeatedly poll CI or run background monitoring. Preserve required release validation.

## Validation
O1–O3 documentation commits succeeded; operational code was not changed in those batches. CI results have not been checked. No release was manually triggered.

## Current product work
- Display remains standalone; Pi is optional. Preserve existing themes, settings and OTA identifiers.
- Recent conversation reports display theme/menu work merged and release triggered; exact release and hardware validation status not independently verified here.
- Pi reliability and learning work remains an ongoing development area; verify current implementation before assigning new completion status.

## Next actionable step
Resume normal product development using PROJECT_MAP.md and docs/ARCHITECTURE.md. For Pi work, inspect the relevant existing module before editing. Keep display standalone.

## O7 validation
Commit 7f4bb3340b742c316cd9f68b8bff233f74b0375b: CI run 50637736333 succeeded; selector regression, host tests and Pi tests passed; firmware build and candidate packaging skipped. Release, retention and Pages workflows succeeded. No hardware test performed. This checkpoint update itself has not been CI-verified.

## Pi USB reliability R1–R7 (development branch)

- Branch: `pi-hardware-test-reliability`; R1 commit `107d62585cf399b24aca52556de743a69635f0fd`.
- R2–R6: source changes implemented: asynchronous single-flight inspection/status, reconnecting installer UI, quiet-window USB/kernel and power checks, advisory stalled I/O detection, same-spare/reboot recovery gating, owned loop/mount/image cleanup verification, and continued disabled physical conversion.
- Reports are stored atomically on the real EXT4 system filesystem, not on the tested USB. Only fixed stage labels and sanitized error categories are recorded.
- Recovery never detaches or deletes unknown artifacts, even if kernel I/O is stalled. A residual test image requires manual identity/cleanup review; no automatic purge.
- R7: local storage suite: 149 tests run, 148 passed, 1 skipped (real age utility unavailable). Installer JavaScript syntax checked. Broader legacy Pi suite incomplete in scratch environment due missing pmtiles, serial, and other repository/runtime dependencies; the bundled-logo fixture was retrieved with an extra newline. Hosted Pi CI and real-tool loop lifecycle must pass before release.
- Next: verify hosted Pi-only checks; correct any failures, then release the updated Pi package for an isolated spare-USB test. Persistent SD enrollment and true sudden-power-loss behavior remain unverified on physical hardware. Never enable production conversion until those tests and the independent-backup interlocks are satisfied.

- Release preparation: Pi version 0.3.21; permanent Pi-only storage validation workflow added to cover the real age and disposable loop lifecycle rather than relying on legacy Pi CI alone. Legacy PR CI for e5988abd passed; firmware builds skipped. New checks must pass on the release candidate before merging.

## Pi USB reliability R8 (0.3.22 candidate)

- Pi 0.3.21 car test passed the real age archive, matching copies, production selector exclusion, overwrite/readback, LUKS2 keyslot checks and journaled EXT4 mount. Subsequent restoration/reopen stage failed with cryptsetup exit 2; exact operation and cause not established. The physical partition was not formatted.
- R8: lifetime pin across both mapper-close/reopen cycles, verified mapper close, explicit recovery/automatic key stages, strict wrong-key evidence and fixed diagnostic categories. No change to LUKS KDF or production conversion gate. Cleanup never touches an unverified or reused loop.
- Record unique synthetic image name durably before child launch. Authenticated local recovery permits removal only of the recorded complete image, same spare after reboot, verified absence of other test artifacts, fresh health checks and explicit confirmation. Legacy image from 0.3.21 remains manual-review only. Existing image is not removed by the software update.
- Inspection refreshes queue rather than being dropped; explicit tunnel guidance, age and retained test filename. Suspend periodic remount/reopen during the test, while preserving real USB/database health reporting. Updater checks required tools, attempts persistent system package installation only on verified writable EXT4 root and provides overlay-aware instructions otherwise.
- Local regression: 156 tests, 155 passed, one skipped because age is absent in this workspace; installer JavaScript syntax checked. Hosted Pi and real-tool CI still required; hardware rerun, persistent SD enrollment and true power-cut recovery outstanding. Physical partition conversion remains disabled.

## R8 physical validation and R9 replacement provisioning (0.3.23 candidate)

- R8 PR #20 passed both GitHub workflows and merged as 8723d66a. User-reported physical Pi 0.3.22 test: exit 0, all ten pass markers, verified cleanup, 352 seconds, spare 57.76 GiB exFAT. Both unlock methods reopened verified restored data. No physical partition was formatted; persistent enrollment and true power-cut recovery were outside that test.
- R9.1–R9.9: candidate introduces a separate supervised replacement workflow. In-place CONVERSION_ENABLED remains False. The exact R8-tested spare is matched by durable digest and current disk incarnation, and the original must be disconnected before any replacement write. The original is frozen globally read-only after service shutdown; both independent EXT4 backup volumes must authenticate against the frozen-source manifest and have distinct physical ancestry. Their evidence is stored root-private on durable SD, with hashed source IDs, not recovery passphrases.
- The offline workflow checks spare capacity against both authenticated archives before writing, uses the existing exclusive pinned partition overwrite/readback and LUKS2/EXT4 primitives, persists the pending enrollment before overwrite, restores all archive data and rechecks it after each independent unlock, then activates the durable automatic key. No web route authorizes destructive actions. Full logical overwrite/readback can take hours and is not a flash secure-erase guarantee.
- A shared/exclusive service maintenance lock guards against restarting the service during the worker. Pending replacement evidence prevents plaintext data fallback even if rebooted before enrollment. Cancellation is possible only while prepared with no enrollment, and retains both backups. After an interruption, supervised resume works only for verified filesystem/restore stages; earlier failures or rollback after enrollment need manual review, never automatic reformat or deletion.
- HTML Backups tab provides read-only backup-drive and replacement readiness, phase/capacity and guided SSH commands. SSH is required because the installer service stops during freeze/provisioning. The replacement is expendable: all current spare contents (including any incidental test-drive logs) are erased, while the original is preserved. The automatic SD key protects a detached USB, not theft of the Pi plus USB or a running unlocked Pi.
- R9.7 reuses existing SQLite WAL synchronous=FULL, authenticated snapshot and published-tree integrity checks, EXT4 journal and protected mount options. No physical power-loss guarantee is claimed.
- Local consolidated tests: 171 total, 170 passed, one skipped (real age unavailable); Python compilation and installer JavaScript syntax passed. R9.10 requires hosted Pi/real-tool CI, then deliberate physical provisioning, normal reboot with automatic unlocking, data/history comparison and disposable-data power-cut recovery. Never format the original. No Display or Intelligence Manager changes.

## R10A computer-assisted replacement (0.3.24 candidate)
- Existing R9 two-USB workflow and in-place conversion disablement retained. Added a separate SSH-local HTML flow for the R8-tested spare plus original mounted globally read-only at /mnt/easyscreen-original. Reserve that mount from normal automatic storage selection.
- Full original inventory and consistent SQLite snapshot are encrypted with the independent age recovery passphrase; plaintext staging remains private RAM with no swap. The authenticated archive resides under root-private durable system EXT4, on independently verified physical system storage. Temporarily remount the protected system SD writable solely for ciphertext creation and durable evidence; require 1 GiB remaining space and stable power.
- Windows downloads the encrypted archive, then streams its saved independent copy back for exact length and SHA-256 matching. The user must attest independent storage and retain the copy; browser readback cannot prove the physical storage location or future retention. No plaintext archive, uploaded file, or recovery passphrase is stored by the upload route.
- Offline computer_migration inspect/provision/resume/cancel-prepared; exact tested spare only, original physically absent, no unexpected USBs, passphrase reauthentication before writes, separate drive recovery key, existing overwrite, LUKS2, EXT4, full restore, both unlock keys and final verification. Separate version-2 checkpoint holds the actual PC receipt rather than inventing a second local USB UUID. Pending state blocks plaintext fallback. Legacy R9 remains available.
- Local 180 regression cases, 179 passed and one skipped (real age unavailable); Python compilation and HTML JavaScript syntax checks passed. Hosted Pi CI and live Pi testing remain mandatory before relying on provisioning. No display/EXE changes.

## R10A.1 read-only SQLite recovery (0.3.25 candidate)
- Pi field test: original USB read-only, correct tested spare, full inventory 648902377 bytes; direct SQLite read-only backup failed at sqlite3.Backup with "unable to open database file".
- Frozen-source backup paths (R9 and R10A) now stage the database and durable SQLite WAL/rollback journal into independently protected private scratch, without copying the ephemeral SHM index. Validate readonly mount, separate staging filesystem, file identity before/after copying, capacity/deadline, and regular nonsymlink files; allow SQLite recovery only on the private clone. Existing online backup path unchanged. No original-drive remount, WAL deletion or mutation.
- HTML creation now reports passphrase-policy errors explicitly. Local 184 tests (183 pass, real age skipped), including committed WAL recovery without source SHM, rollback of uncommitted data, source unchanged, writable source and symlink rejection; Python and JS syntax validated. Hosted Pi checks and live backup remain required.

## R10A.2 controlled SD archive write window (0.3.26 candidate)
- Actual Pi frozen database snapshot now passes. Next field failure identified: system_mounts() intentionally rejects a writable overlay lower mount, but R10A attempted fresh system/USB ancestry checks after remounting the verified SD read/write.
- Resolve and pin system identity, physical disk, filesystem UUID, mount ID and private parent while read-only. Only the pinned system archive context temporarily remounts the SD writable, checks the same mount ID/device/filesystem and explicit access modes, and restores read-only even on failure. Perform full strict identity checks again outside the write window; global overlay/system-disk exclusion remains unchanged. Exact original/spare block topology and mount state checked within the write window; full source/spare inventory and authenticated archive checks run after it.
- 188 local regression cases, 187 passed and one real-age skipped; compile passed. Four added simulated overlay-write-window regressions cover strict ordering, failures, mount replacement and read-only access. Hosted CI and live backup validation remain required.


## Batch 9 archival provenance candidate (2026-12-21)
- Optional archive-report download retains the existing format-1 data and adds envelope-version, payload SHA-256, claimed UTC export time and export-limit metadata. Legacy download and email remain unchanged. The browser downloads the original Python-serialized bytes, avoiding JavaScript number rounding.
- No device identifier, observation interval or reset epoch is inferred or exported. Export time is the Pi system clock, not observation time or independent provenance. No change to collection, learning, models, storage schema or deployment.
- Local validation: 2 envelope tests passed; Python compilation and web JavaScript syntax passed; actual Pi-generated fixture imported and verified in EXE scratch integration. Hosted Pi checks and physical validation pending. No release or version bump.

## Display speed-unit diagnostic candidate
- R8 on CYD reported about 62 against 100 km/h on the R8. The raw BLE speed unit in metric mode remains unverified; do not assume double conversion or alter the parser's raw value.
- Centralized the existing MPH-to-km/h display conversion for CYD, T4-S3 and CrowPanel, preserving MPH, GPS validity and relay/Pi speed tokens. Settings1 offset 68 now exposes whether its value was supported. USB `!speed` reports the raw token, calculated display speed, selected unit, unit-byte validity, GPS lock and freshness without a BLE read. A manual Uniden `!settings` read also applies the settings to the UI without an additional BLE read; no change to the existing R8 poll cadence.
- Local validation: shared host suite 548 checks passed, V1 58 checks passed, Escort and Escort alert suites passed, Strata layout and CrowPanel Horizon, Classic and Uniden native tests passed. Firmware compilation and physical R8 MPH/metric comparison remain pending. This is a diagnostic candidate, not a confirmed field fix; no merge or release until the actual unit label and raw telemetry are confirmed.

### R8 metric candidate (photo-based correction)
- Subsequent photo shows 62 km/h on the vehicle and 100 km/h on CYD; the ratio matches the legacy 1.609344 multiplier. Treat the exact R8 model (R8 or R8@xx) as sending speed in its selected units; this is a field-supported hypothesis, not a captured BLE packet. R8W and other models retain existing behavior pending separate verification.
- Every display adapter now takes the live detector settings, and R8 speeds remain unavailable until a supported live unit setting is read. Raw detector telemetry and phone relay bytes remain unchanged. The display-to-Pi V| protocol explicitly carries integer mph (hub.py); convert native metric R8 values to mph at that boundary, with -1 for unknown/stale R8 speed. No Pi or EXE files changed.
- The existing R8 settings poll interval is unchanged for BLE stability; if units are changed locally while linked, reconnect or use manual Settings1 refresh before comparing speeds. Physical validation in both units, a raw BLE capture and firmware builds remain required before release.
- Local consolidated validation: 563 protocol/settings checks, 58 V1 checks, Escort and Escort alert suites, real shared Strata adapter/layout (CYD/T4-S3/CrowPanel), and CrowPanel Horizon/Classic/Uniden native host suites all passed with warnings treated as errors. Source audit: 19 display speed rendering paths pass live detector settings; no renderer-local speed multiplier remains. Physical detector and hosted firmware compilation are not yet verified.

### Uniden-family scope expansion
- User requested the selected-unit correction for all supported Uniden models (R4/R4W/R8/R8W/R9/R9W). The native Uniden BLE protocol session now selects the speed policy directly rather than matching a model name. DS1, Escort and V1 sessions retain legacy behavior. A live supported unit setting is required during a native Uniden session; settings refresh preserves the session policy and disconnect/reconnect invalidates stale units. Raw phone relay data and the integer-MPH Pi wire contract are preserved.
- Consolidated host validation: 599 shared checks, 58 V1 checks, Escort suites, actual shared Strata adapter/layout, and three CrowPanel native suites passed. Tests exercise six distinct speed values, unit changes, reconnect, unsupported settings and switching to the legacy policy. This supersedes the R8-only scope above. Only the R8 has photographic evidence; other Uniden models still require raw BLE/physical validation before release. Draft PR #29 remains unmerged; no Pi/EXE code, firmware version or release changes.

### Display release preparation — 1.5.13
- PR #29 head 727c1ef passed GitHub CI run 50827580686; merged into main as d258a0bd at owner request. Version-only display release bump from 1.5.12 to 1.5.13. OTA publication is handled by the existing GitHub release workflow; its final release and manifest have not yet been verified. Physical Uniden MPH/km/h verification remains a field follow-up; no Pi/EXE changes.

## CI-1–CI-3 candidate (2026-12-21)
- Shallow selector checkout with exact base fetch and full-matrix fallback. Exact report serializer/test allowlist; unknown/mixed storage changes keep real-tool regression and lifecycle. Duplicate automatic main secure storage workflow removed; branch/manual hardware kit retained. Existing tests and release publish gates unchanged; known documentation-only pushes skip release checks, manual main recovery retained. Local: 33 selector regressions passed; real shallow checkout fetch/diff passed; changed YAML parsed and release gates checked. Hosted validation pending; no deployment. Next: validate both candidate PRs, measure completed job durations, then review before merging. Retention and Pages triggering deferred pending safe publication/deployment design.

## CI-4 cache optimization candidate (2026-12-21)
- CI-1–CI-3 passed full hosted validation and merged at 6e04a8f6 (selector checkout 46s to 10s; 46 firmware environments passed; Pi real-tool fixture passed).
- CI-4: exact ESP32 versus ESP32-S3 shared toolchain caches, independent env library cache, exclude downloads/compiled objects, use pinned PlatformIO pip cache and Pi host pip download cache. Same firmware matrix, dependency specifications and release gates. First run with new keys is cold; compare completed timing/cache logs and warm sample separately before claiming speedup. ccache deferred pending a verified compile-flag/invalidation benchmark. No release or physical provisioning changes.

- Local structural comparison passed for all changed workflow/action YAML: unchanged triggers, permissions, jobs, job conditions/dependencies/matrices and existing compile/package/test commands (apart from dependency installation moved into shared setup). Cache paths and exact keys checked. Hosted cold/warm validation pending.

## CI-5 parallel release validation candidate (2026-12-21)
- CI-4 validated and merged: bf74d3e7, 46 display builds passed, new shared architecture caches restored (291 MB ESP32, 454 MB ESP32-S3; libraries separate).
- CI-5: host tests and unchanged full firmware matrix both depend on version approval and can run concurrently. Release publication explicitly requires successful version, host and firmware jobs; OTA/installer refresh still follows successful publication, stable tags only. Added dependency-contract regression to host CI. No version bump or deployment. Hosted candidate validation pending; actual release wall-time gain can only be measured at a future authorized release.

- Local validation: four dependency-contract tests passed; YAML comparison verified unchanged triggers, permissions, 43 production matrix targets, build/test steps, artifact paths and OTA publishing job, except the intentional release dependency gates and additional ordinary CI test.

## CI-6 exact-commit artifact reuse candidate
- CI-5 merged as 35bfb0a9 after full CI run 50849795984 passed. CI-6 changes automatic release to successful same-repository main-push CI completion; tags and manual main releases still compile normally. Verified exact source commit/tree, firmware version, target, run/attempt, production OTA branch, resolved package listing and both image hashes before reuse. Missing/invalid artifacts fall back per target; release host tests and publication dependencies unchanged. PRs exercise evidence generation but never provide release artifacts. Hosted candidate validation pending; no new version or release. Future cross-commit reuse is deliberately not enabled.

- Only pending main firmware versions upload reusable artifacts; PRs exercise record and restore without publishing reusable artifacts. Optional upload failure falls back to source compilation. Workflow-run no-op version checks can occur after docs/Pi CI; no full release without a new version.

- Local: seven artifact tests, five release gate tests and ten fingerprint tests passed; synthetic Git CLI record/restore and tamper rejection passed; YAML and shell syntax checked. Automatic release refuses superseded main before publication, and version lookup fails closed on tag-query errors. Existing stable OTA publishing job and all 43 production matrix targets retained. Actual hosted cross-run download/reuse and wall-time savings remain unverified.

## Batch 10A–10C inspection-only package candidate (2026-12-21)
- Batch 9 merged on main (6854d2b7); this candidate builds independently on that merged checkpoint, not the installer simulation branch.
- Versioned review-package envelope, explicit source/payload registries, canonical checksum, fail-closed inspection and shared v1 reference vector. First payload contains only descriptive archival completeness counts; checksum is not authentication, and inspection never authorizes installation.
- Pi inspector is a standalone pure module; existing storage validation discovers the new tests. No runtime or provisioning integration. Local focused suite: 10 passed.
- Original hosted validation passed (CI 50823642438; Pi storage validation 50823642424). Updated against main 202c2e99, preserving later CI checkpoints. Fresh integration checks required before merging. No release, deployment, database schema change or live hardware testing. See docs/REVIEW_PACKAGE_CONTRACT.md for scope and future format policy.

## Batch 9 closure and installer simplification S1–S3 (2026-12-21)
- Batch 9 Pi PR #25 passed CI 50818359282 and Pi storage validation 50818359283 and merged as 6854d2b792bbad874cfbe3a60598efbc0a2ab0cb. EXE PR #8 passed regression 50818382353 and merged as d3e14254a1d5c5d1769cd3dd339393e4cf9008ec. No manual release.
- S1–S3 complete as planning: docs/PI_INSTALLER_SIMPLIFICATION.md maps both existing replacement flows, proposes a guided wizard and terminology, and records the S7 physical-validation gate. No physical provisioning, migration, backup, enrollment or web action changes in this batch.
- Independent reliability: ordinary equipment status now classifies all four active and historical power/thermal bits; unknown flags are not marked healthy. Privacy-safe health snapshot tolerates malformed readings or state entries. Shared power-status reader and hardware-test/preflight rules are unchanged.
- Local focused test_health_report: 6 passed, Python compile passed; normal Pi CI runner includes these cases. Original hosted checks passed (CI 50820366052, storage 50820366277); no hardware or release changes. Next: finish existing R10A.2 hardware flow when owner returns, while preparing simulated read-only wizard status work.

## Installer S4–S6 simulation candidate (2026-12-21)
- Built a separate offline facility under pi/tests/installer_simulator: fictional backup-only, computer-assisted and dual-USB scenarios, sequential progress, blocked/stale/malformed status, simulated recovery guidance, reboot/history verification prompt. No changes to live installer, storage routines, service, recovery routes or physical provisioning. No deployment.
- Local Node regression: 12 tests passed, zero failures. Host runner invokes the suite; browser DOM test uses a test double rather than a real browser. Original hosted CI 50821433509 and storage 50821433639 passed; rerun of all 12 simulator tests passed locally. Fresh integration validation required after combining with updated Batch 10. S7 requires the existing physical procedure to finish successfully before S8 can connect any real backend evidence or actions.

## Documentation and Strata gallery refresh candidate (2026-12-21)
- Updated README and current board/Look descriptions, Step 4 device-specific menu guidance, and docs/THEMES. Verified all four CrowPanel published full real/demo pairs exist at the inspected main snapshot. No firmware/configuration protocol, OTA path, version or binary changes.
- Generated 31 Strata preview PNGs from the actual shared draw/warning templates with deterministic synthetic telemetry, board resolution/coordinate scaling and explicitly labelled substitute host fonts. Inspected contact sheets; older menu-only captures are no longer listed in the regenerated Strata galleries. Compared representative idle/alert samples of the other looks. T4-S3 Horizon old title confirmed obsolete against hzTitle(); marked earlier captures pending native simulator availability, without fabricating new images.
- Exact installer-only catalog/description paths added to firmware selector allowlist; conservative unknown/shared fallback retained. Installer refresh now observes those descriptions and Strata images.
- Local: host preview executable compiled with warnings as errors; 31 images generated and visually reviewed; 33 selector tests, CrowPanel catalog test and inline JS syntax passed. Full DOM settings suite could not run because the local Chromium executable is missing; test cases added for menu hints and require hosted installer settings validation. No hardware test, full firmware build, release or repeated CI polling. Next: validate candidate once, merge only after checks pass; existing installer-refresh workflow rebuilds published installer on main using existing binaries.

## R11A–R11C browser storage setup (merged to main, PR #36, 2026-12-21)
- Physical R10A.2 migration, reboot auto-unlock and history check were reported passed by the owner (handoff 2026-12-21). Driving/new-data recording and power-loss recovery remain unvalidated.
- Added HTTPS (self-signed, port 8443); passphrase routes accept HTTPS or the SSH loopback, never plain LAN HTTP.
- New setup_worker transient unit runs destructive work with the service stopped. usb_setup: quick LUKS2/EXT4 for one new drive (optional overwrite), replacing an enrollment keeps the old key copy; cancel restores it. Guided migration mount/release/erase/restore/resume now has browser controls; offline CLI unchanged.
- Quick setup needs one exFAT/FAT32/EXT4 partition and does not require the R8 spare test. It refuses the recorded original, system, multiple and already encrypted drives.
- Local: 226 passed with mocked devices; page JavaScript syntax checked. NOT run: systemd-run handoff, HTTPS on a Pi, phone browser, any hardware.
- Draft PR #36. At 666a21a the hosted Pi storage validation passed, including pi/tests/integration/new_drive_loop.py (real lsblk, LUKS2, EXT4, boot unlock, cancelled switch, completed switch; USB identity faked). It found and fixed a wrong message for already encrypted drives.
- Merged without the spare-drive hardware test (owner's choice); that test is still outstanding.

## R12-R13 browser backup drive, restore and recovery (merged to main, PR #37, Pi 0.3.27, 2026-12-21)
- R12A: mount/release the backup drive from the page. R12B: restore a backup-drive archive onto a new drive; verified before erase. Not covered: restore by upload from a computer, computer-migration archives.
- R13A: killed jobs restart the service and show as failed; interrupted setup shows recovery steps. R13B: elapsed time and "nothing was erased" on early failures; no percentage bar. R13C: mocked unit tests and a restore step in new_drive_loop.py.
- Hosted Pi storage validation passed, including the disposable-image restore. NOT run: any Pi hardware. The owner chose to skip the live trial before merging.
- Next: spare-drive backup and restore trial on a Pi.

## Batch 10D view-only review package (merged, 2026-12-21)
- EXE exports a counts-only package; Pi Service tools page inspects it and keeps nothing. Trust rules in REVIEW_PACKAGE_CONTRACT.md.
- NOT run: the Windows window itself, a Pi, a browser. No release or merge.

## Sharing policy fixes (merged, 2026-12-22)
- Pi 0.3.29: blank share email falls back to easyscreenpi@outlook.com (custom addresses kept); the learned-data page shows the exact file before sending and states month, state and random box ID.
- docs/SHARING_CONSENT.md: owner decided keep, no withdrawal, permanent use, import report only; short notice shown beside both sharing buttons.
- Owner to decide: whether state and month stay in the learned-data report (unchanged here).

### Display release preparation — 1.5.14
- Pi alert screen gets POLICE and NOT POLICE buttons (PR #40, CI passed). Released at owner request; not tried on display hardware.

## Learn tab list (merged, 2026-12-22)
- Pi 0.3.30: Recurring signature candidates starts closed, shows the count, and scrolls inside 60% of the screen height.

## Batch 11B: encounter timeline and sensor health (merged, 2026-12-22)
- Pi 0.3.31: each automatic or manual encounter also saves one reading per signal per second (radar class strength included) from 30 s before to its end, plus input health (checked every 15 s; missing means unknown).
- New tables auto_timeline and auto_health stay on the drive; no shared report reads them; clearing automatic learning clears them.
- Not tried on a Pi or a drive. Limits: 6000 readings per encounter; dropouts shorter than the health check interval can be missed.

## Accuracy page follows 11A (merged, 2026-12-22)
- Pi 0.3.32: the page counts encounters, not hits; device-only NOT POLICE marks (including older ones, recognised by their lockout entry) label nothing; percentages only from 30.
- The shared learned-data file is unchanged. Not tried on a Pi or a phone browser.

## Batch 12: historical replay (merged, 2026-12-22)
- Pi 0.3.33: saves the combination rule's inputs with each encounter; Accuracy tab compares today's rule with a changed one (docs/REPLAY.md).
- The rule moved to pi/easyscreen_pi/rules.py, used by both the live hub and replay; live behavior unchanged.
- Tests: test/pi/run.sh and pi/tests passed locally. Not tried on a Pi, a drive or a phone browser.
- Next: bug hunt and tighten-up, then user documents. Batch 13 (statistics) waits on recorded, marked encounters.

## Pi bug hunt (merged 2026-12-22)
- Pi 0.3.34: device lock-outs outlast the hit timeout; a drive error no longer breaks LOCK OUT; long logs keep the newest events; replay counts what it leaves out; two bad-input guards.
- Reviewed: hub, main service, web request handling, control, replay. Bug hunt 2: damaged channel file or index no longer blocks startup or updates; GPS finder compares real port paths. Also reviewed: updater, display link, Spotter/GPS/SDR, backup jobs, restore, setup worker, maps, config, health. Not yet: USB setup/migration internals, hardware test, display and Spotter firmware.

## Firmware bug hunt (merged 2026-12-22, released in display 1.5.15)

- Spotter 0.3.2: a later identifying signal now takes over from earlier weak hints, so the device alerts.
- Displays: polled and notified alert data no longer share unlocked strings (rare crash risk).
- Valentine One: an alert table with a missed row is skipped instead of shown partial.
- CYD, CYD Vortex, CrowPanel: picking a detector cancels a connection or pairing already under way.
- CYD, CrowPanel: a software update ends a pairing under way first, as the T4-S3 does.
- Checked: firmware host tests and Spotter matcher test pass; `cyd` and `spotter_esp32` build. Not tried on boards.
- Released as display 1.5.15 at the owner's request, without board testing. Spotter fix ships as 0.3.3.
- Read: Spotter, Spotter link, Uniden/V1/Escort/DS1 parsers, BLE task sessions, mute hold, link policy, relay,
  update download, CYD alert/menu/picker/Wi-Fi/update screens, parts of the T4-S3 screens.
  Not read: theme drawing files, most CrowPanel and CYD Vortex screens.
- Also built: `cyd_vortex`, `crowpanel`.

## USB setup review (merged with 1.5.16)
- Pi 0.3.35: "Check the drive" failed every time (wrong attribute name), so guided encrypted setup and restore were unreachable. Fixed; needs a run on a real Pi.
- A drive holding backups is no longer adopted as the drive-log drive. Check the drive warns when the drive offered holds the current data.
- Read: guided setup, computer migration, replacement provisioning. Not fully read: in-place migration worker (build-gated off), secure storage and enrollment.

## Theme settings in the web installer (released in 1.5.16)
- The display lists its own look settings over USB (`!opts` / `!opt`, src/boards/theme_opts.h); the installer builds the controls from that list.
- Covers Strata, Horizon, Scope, Redline and Valentine One (CYD, T4-S3) and all four CrowPanel looks. CYD Uniden, Classic and Nexus already used the core settings.
- Needs a new firmware release; older firmware shows the previous controls. Builds compile and the installer DOM test passes; not tried on a board.

## Mark basis and Batch 13 safeguards (merged, Pi 0.3.36, 2026-12-22)
- Phone-page marks record seen or believed; guesses count half in pattern learning and in the "With guesses" column, not in Replay. Display taps record no basis. New columns learn.gpos / gneg.
- Reports carry consent version 1; rows that look like emails, addresses or coordinates are left out.
- Owner reports the v0.2.3 app, Pi update and CrowPanel update installed successfully (2026-12-22).

## Encounter counts in shared reports (branch encounter-accuracy, unmerged, 2026-12-22)
- Optional `encounter_accuracy` section in easyscreen-learned format 1; per-hit `accuracy` kept, guesses unmarked there.
- Intelligence Manager shows it on an Encounters tab. Either side can be released first.
- NOT run: the Windows window, a Pi.

## Code review fixes (branch `bug-fixes`, 2026-12-23, Pi 0.3.38)

- Pi: a drive holding backups is never offered for erasing; a failed storage check no longer blocks a Pi that never
  enrolled; a hanging USB stick no longer stops or stalls the service; first database backup two minutes after the start
  (skipped when one is under 20 h old), without holding up alerts; a GPS puck's port is not taken for the Spotter; changes during the
  display's first picture are queued; a bad request length can't hold a phone page connection.
- Display: lines to the Pi no longer share a buffer with the Pi's writes; `/update` refuses another board's image; each
  display makes its own log page password and shows it; the Wi-Fi update waits for the whole app header.
- Tested: host and Pi suites, the service started and stopped locally, firmware built for cyd, cyd_vortex, crowpanel_uniden
  and t4s3. Not tested on hardware. Display 1.5.17 is the first release with the new log page password.

## Second Spotter (branch `dual-spotter`, includes `bug-fixes`)

- A board's lines count only once its hello says which Spotter it is, so nothing of the C5's is left behind when it is
  unplugged; the list of its devices holds only what is around. CI now builds `spotter_esp32c5` (Spotter scope or any
  Spotter change). Not tried on a C5 yet.

## 5 GHz Spotter updates from the Pi (Pi 0.3.39, display 1.5.18)

- Releases and test-branch candidates now put `spotter_esp32c5-full-0x0.bin` in `spotter/dist`; the Pi's Update tab
  checks and flashes the C5 with `--chip esp32c5` (the Pi's pinned esptool 4.10.0 supports it). The C5 file appears on
  main once the 1.5.18 release finishes.
- Not tried on a C5. Merged before the board arrived, at the user's request.
