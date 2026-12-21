# Pi storage installer simplification — batches S1–S3 (planning only)

Date: 2026-12-21. This plan is not a provisioning authorization or release. Existing R9 two-USB and R10A computer-assisted physical workflows are unchanged. Sources reviewed at Pi main 6854d2b792bbad874cfbe3a60598efbc0a2ab0cb: web.py, computer_migration.py, replacement.py, historical DEVELOPMENT_STATUS.md and hardware health interfaces.

## S1 — Existing flow and dependencies

| Stage | Existing service / evidence | Gate that must remain |
|---|---|---|
| Connection | Backups tab, loopback SSH tunnel, authenticated installer | Trusted SSH host key, local-only connection, service session |
| Backup only | /api/backups, /api/backups/create, /api/backups/job, /api/backups/download, /api/backups/verify | Independent mounted backup volume, authenticated archive and passphrase, safe RAM/no swap where needed; no drive replacement implied |
| Spare test | /api/hardware-test, /api/hardware-test/start, /api/hardware-test/recover | Exact expendable spare, isolated synthetic image; verify cleanup; no physical format, no original drive present |
| Computer-assisted preparation | /api/computer-migration, /api/computer-migration/create; ComputerManager and ComputerStore | Original separately and globally read-only, exact tested spare, stable power, verified SD identity, adequate free/private space, authenticated encrypted backup |
| Independent archive copy | /api/computer-migration/download, /api/computer-migration/verify-upload | Select the independently saved .age file and stream it back; exact size and SHA-256 match, user attestation; downloading alone is not verification |
| Two-backup-USB alternative | /api/migration-readiness; replacement prepare/inspect | Two independently mounted verified backup devices, frozen read-only original, authentic copies, exact spare match |
| Offline provisioning | computer_migration or replacement inspect/provision (SSH), existing migration_worker | Service stopped, original safely unmounted and physically absent, exact target and capacity confirmed, fresh quiet-window health, reauthenticated backups, separate recovery keys; destructive write only after existing explicit typed confirmation |
| Restore and enroll | Existing offline worker, durable checkpoint, restore and both unlock tests | Preserve original and both backup copies; verify complete inventory and database before durable key activation |
| Return to service | Existing encrypted storage health and normal reboot | Operator checks history/maps, auto unlock after reboot, database integrity; disposable-data power cut is a separate test |
| Recovery | Existing inspect/resume/cancel-prepared primitives | No blind restart/reformat; resume only proven stages, cancel only before enrollment, retain all evidence |

Current R10A.2 field checkpoint: the frozen-source SQLite clone recovery and SD write-window fix are implemented; owner reported saving a PC backup. Full readback receipt, physical replacement, reboot, enrollment and sudden-power-loss validation have not been demonstrated. R8 disposable-loop success is NOT full physical replacement success. Do not assume a successful download or a downloaded EXE report is a complete Pi backup.

## S2 — Proposed guided interface

Default opening screen: **Storage setup & recovery**. Three explicit choices:
- **Back up existing data** (no replacement).
- **Move data to an encrypted replacement USB** (computer-assisted path; proposed default only once validated).
- **Advanced: use two backup USBs / inspect or recover** (existing R9 alternative and diagnostic functions remain available).

The candidate computer-assisted wizard is one sequential display of existing backend evidence, not a new write mechanism.

| Step | User sees / acts | Continue only when |
|---|---|---|
| 1. Connect and identify | Connection status; original vs tested spare labels; "Inspect devices" | Existing loopback/authentication and backend identity checks pass; do not infer identity from drive letter, capacity or USB order |
| 2. Check the spare | Existing test report with test date, cleanup and status; explain expendable spare | Valid R8 proof matches exact spare; no unknown residual images or ambiguous inventory |
| 3. Protect existing data | "Create encrypted backup", source inventory, available space, phase/progress, password fields | Authenticated frozen-source backup produced, original unchanged; never store recovery passphrase in browser |
| 4. Verify the saved copy | Download link; saved file picker, independent-storage attestation; exact byte readback status | Durable backend receipt verified; not merely HTTP download completed |
| 5. Prepare for offline replacement | Separate original and spare roles; typed confirmation guidance; show existing SSH workflow exactly; explain browser will disconnect | All existing backend prerequisites and explicit offline confirmations pass; browser cannot authorize formatting |
| 6. Restore & verify | Display recorded phase after reconnect; proof of restore, both unlock paths, service status | Existing worker marks verified completion; user verifies history/maps and normal reboot before relying on it |
| 7. Keep original / recovery | Retention guidance and independent backup status | Original kept untouched; no automatic deletion, cleanup, remount or formatting |

Use server evidence as source of truth; local tab state is only display state. Refresh should never advance a workflow. Distinguish not inspected, blocked, running, ready, interrupted, completed and action-required; unknown or stale response must never display ready. Show resume only where verified existing backend supports it; otherwise instruct stop and request supervised review. Never add an in-browser destructive route. Keep existing R9 advanced flow and all diagnostics accessible.

## S3 — Language and status design

| Current technical wording | Proposed user-facing wording |
|---|---|
| Original | Original USB — keep this drive unchanged |
| R8-tested spare | Tested replacement USB — this is the only drive that may be erased |
| Frozen source | Original drive protected against writes |
| Authenticated SD archive | Verified encrypted backup on the Pi |
| PC readback | Verify your saved computer copy (every byte checked) |
| Two independent volumes | Two separate physical backup drives |
| Enroll automatic key | Save the Pi's automatic unlock key |
| Pending provisioning | Replacement in progress or recovery required — do not retry |
| Verified restore | Files and database verified on replacement |
| Quiet window | Wait for stable USB and power checks |
| Session-local verification | Verify again after restart if requested by the installer |

Keep technical details visible in an expandable section: exact backend phase, identity findings, size/hash, date/freshness, sanitized error category, and existing SSH instructions. Never label a warning "Passed"; never show passwords, raw serials, file contents, or guessed identities in support reports. Separate active power issues from historical flags. Avoid promising protection if the entire unlocked Pi and its automatic key are stolen.

Suggested messages:
- **Backup downloaded:** "Your computer copy is not yet verified. Select the saved file and verify it before continuing."
- **Readback matched:** "The saved file matches the authenticated Pi backup. Keep both copies. This check cannot prove where the file is physically stored."
- **Interrupted:** "Stop. Keep the original and both backups. Reconnect and inspect the saved phase; do not retry formatting."
- **Browser disconnected:** "The Pi service is stopped for the offline procedure. Use your existing trusted SSH session; reconnect only after the service restarts."
- **Complete:** "Restoration and key checks passed. Confirm normal reboot, automatic unlock, and history/maps before relying on the replacement."

## Deferred implementation and acceptance gates

S1–S3 complete as planning only. S4–S6 may build/test read-only status presentation and simulated wizard states with mocked backend data; no change to physical provisioning. S7 requires owner-present testing of the current procedure: verify saved computer copy, inspect durable checkpoint, verify correct and expendable spare, execute existing supervised replacement, compare full restore and history, verify normal reboot and auto unlock. Power-cut test only with disposable data and verified independent backups; never the sole working copy. S8 may bind simplified presentation to verified existing operations after S7 acceptance, with no safety gate reduction. S9 regression covers disconnect, wrong spare, insufficient space, wrong passwords, failed readback, interruption, stale status, resume restrictions and retention.

Independent normal Pi health work may continue (diagnostic accuracy, non-destructive fault reporting, tests). Storage migration, encryption, mount/format, backups and recovery internals remain frozen pending hardware validation. No release or version bump by this plan.


## S4–S6 simulated candidate (2026-12-21)
- Standalone fixture-only HTML prototype: `pi/tests/installer_simulator/index.html`; all three paths, step progress, status/evidence, explicit recovery and reboot guidance. No live APIs, credential fields, device APIs, network requests or write controls. CSP blocks connections/forms. It is not part of web.py or the production installer.
- `simulator.test.cjs` exercises fixture cases, fail-closed gates, stale/invalid/mismatched receipt, original/spare role, recovery and refresh, UI selection through a DOM double and offline isolation. Twelve local Node tests passed. Hosted Pi CI pending; actual visual browser rendering and physical hardware validation remain outstanding.
- S7 is still mandatory before any binding to actual service operations. Backup-only simulation uses independent backup retention/verification, not the R10A computer readback route. Treat all fixture evidence as fictional.
