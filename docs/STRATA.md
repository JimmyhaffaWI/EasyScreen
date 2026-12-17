# Strata display (CYD and T4-S3)

The standalone detector display does not require a Pi. Strata retains its seven home
panels, vehicle logo/model, clock, brightness and orientation settings. The menu
opens with full-width rows for Home panel, Vehicle brand, Model name, Accent color
and Brightness. More settings retain the existing connection, detector, orientation,
clock, diagnostics, updates and board-specific controls.

## Colors

Strata Colors selects the accent (default lime) and the normal radar alert's colors
(accent or the existing detector/saved band colors). The background stays black and
the frequency banner automatically chooses contrasting text. Explicitly selected
legacy display colors are migrated as the initial accent, not overwritten in NVS.
Other themes are unchanged.

## Pi display (when the Pi has been linked)

Open More settings (CYD) or Connections (T4-S3) and tap Pi display to cycle:

- Standard (default): the +PI counter and high-confidence alerts; a concurrent Pi
  warning is shown as a small status label when the detector owns the screen.
- Detailed: also shows the highest-ranked existing 50–69 score hint and its count
  quietly in the status region, without promoting a hint to an alert.
- Minimal: keeps the counter and high-confidence Pi alerts, without replacing the
  Pi mark with the simultaneous warning label on the normal single-radar screen.

The Pi still owns scoring; the display reuses the received snapshot and existing
alert thresholds. Pi input failures and lost links remain visible; a never-connected
Pi is not shown. Detector alerts always take priority.

## Alert layout

Single non-laser radar alerts use the approved frequency banner, three directional
positions, horizontal 16-segment meter (two segments per detector strength step),
and MUTE / LOCK OUT controls when supported. Existing specialized views are kept for
laser/jammer, camera and simultaneous detector alerts to retain their extra
information and controls. These legacy specialized views do not change with the
new compact Pi display mode.

## Candidate checks

Run the Strata shared geometry and Pi display-snapshot host tests, then the CYD and
T4-S3 Strata live/demo CI builds. Before promoting, check the live device for front,
side, rear, unknown direction, full and partial strength, mute/unmute/lock-out,
camera and laser, multiple detector alerts, optional Pi health and hint changes,
and return to the selected idle panel. Verify brightness, clock, model and logo
settings survive restart, and compare flash use and runtime free heap with the
previous build. No new framebuffer, font asset, BLE link or Pi protocol is needed.
