# Architecture and dependency guide

Read AGENTS.md and PROJECT_MAP.md first. This is a targeted architecture guide based on current source imports and existing technical documentation, not an exhaustive call graph.

## Display
- src/core/app.cpp includes core.h, spotter_link.h, ble_link.h, relay.h, ble_task.h, demo_feed.h, board_ui.h and commands.h.
- Board-specific UI is selected through the board include path; consult platformio.ini before changing build targets.
- Keep detector/display operation independent of the optional Pi. Preserve existing OTA identifiers and distribution paths.
- For visual changes begin in the relevant board folder and shared theme headers listed in PROJECT_MAP.md.

## Optional Pi and Spotter
- pi/easyscreen_pi/__main__.py imports Config, Persist, Hub, radio SdrManager, SpotterReader, health, SDR and web modules.
- hub.py imports protocol and eventlog.features.
- control.py imports diagnostics, health, maps, netinfo, provision, web and updater.
- learning.py is a separate module; inspect its callers before changing behavior.
- web.py handles web-facing code and imports branding.
- See pi/README.md and docs/SPOTTER.md for documented component boundaries. Verify current implementation rather than assuming older documentation describes every current behavior.

## Build and validation
- platformio.ini defines firmware environments; tools/select_ci.py selects affected environments conservatively.
- Unknown paths fall back to the full firmware matrix. Pi and docs/ paths are excluded by the selector; root markdown files other than README.md are not currently explicitly excluded.
- tools/firmware_fingerprint.py, tools/make_manifest.py, tools/make_tool.py and .github/workflows/release.yml are entry points for build reuse, manifests, installer generation and releases.
- Use matching test/ or tests/ directories and tools/test_select_ci.py for selector changes. Do not change CI policy merely to bypass required checks.
