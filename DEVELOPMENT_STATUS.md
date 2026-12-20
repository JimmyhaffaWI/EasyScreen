# Development checkpoint — EasyScreen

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
