# EasyScreen development policy
- Default to economy mode: use the local checkout, diffs, targeted source reads and focused edits; batch related changes and GitHub operations.
- Avoid redundant scans, rereading unchanged files, and unnecessary full builds. Run affected tests; require the complete CI matrix on release candidates and major merges.
- Preserve current main features, user settings and OTA board identifiers. Keep generated firmware and installers from a validated build; never publish untested artifacts as a release.
- EasyScreen is standalone. Pi and Spotter are optional add-ons; no required network/Pi connection for normal detector/display operation. Keep optional UI hidden when never connected.
- Keep Vortex Radar attribution and existing legacy internal identifiers; user-facing theme name is Uniden.
- Do not revive retired Monolith. Retain Strata clock/vehicle/logo settings and other current looks.
- Ask before expanding scope and before deploying a candidate whose required checks failed or are incomplete.

## Repository navigation and usage
- Start with PROJECT_MAP.md and DEVELOPMENT_STATUS.md when present. Retrieve exact paths directly; use narrowly scoped searches only when the index is missing or stale.
- Reuse verified source reads for the same revision; inspect changed files and dependencies rather than rescanning the repository.
- Prefer small targeted operations and consolidate related changes and tests. Do not poll CI repeatedly or create background monitoring unless explicitly requested. Check results at batch completion or on request; never claim unverified success.
- Keep DEVELOPMENT_STATUS.md under about 60 lines: replace old state, move detail worth keeping to docs/DEVELOPMENT_HISTORY.md, and do not read that archive by default. Add new source files to PROJECT_MAP.md in the same change.
- Keep project maps and checkpoints accurate when changing paths, interfaces or development status. Record blockers and the next actionable step.
- Documentation-only changes do not require firmware or executable rebuilds unless they affect build inputs or required checks.

- Keep Pi-only and theme-only validation scoped to affected components; preserve required release validation and manual forced builds. Retain the established latest-three-release policy.
