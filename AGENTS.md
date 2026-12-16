# EasyScreen development policy
- Default to economy mode: use the local checkout, diffs, targeted source reads and focused edits; batch related changes and GitHub operations.
- Avoid redundant scans, rereading unchanged files, and unnecessary full builds. Run affected tests; require the complete CI matrix on release candidates and major merges.
- Preserve current main features, user settings and OTA board identifiers. Keep generated firmware and installers from a validated build; never publish untested artifacts as a release.
- EasyScreen is standalone. Pi and Spotter are optional add-ons; no required network/Pi connection for normal detector/display operation. Keep optional UI hidden when never connected.
- Keep Vortex Radar attribution and existing legacy internal identifiers; user-facing theme name is Uniden.
- Do not revive retired Monolith. Retain Strata clock/vehicle/logo settings and other current looks.
- Ask before expanding scope and before deploying a candidate whose required checks failed or are incomplete.
