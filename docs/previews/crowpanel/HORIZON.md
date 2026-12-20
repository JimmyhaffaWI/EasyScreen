# CrowPanel Horizon previews

These are 480 × 320 host renders from the native firmware layout, including the
actual landscape pixel renderer. They are not physical-screen captures; font
rasterization can differ slightly.

Regenerate from the repository root:

```sh
python3 docs/previews/crowpanel/render_horizon.py --font /path/to/Montserrat-Regular.ttf
```

The installer catalog includes all four landscape options, normal radar/laser/
camera alerts, read-only combined alerts, and connected Pi manual-report and
police-alert controls. Horizon is hidden until both live and demo binaries are
published. The firmware retains the existing `crowpanel_horizon` OTA identity.
