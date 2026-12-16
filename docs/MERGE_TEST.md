# Integration candidate

This branch combines the latest main display and detector code with the test branch's optional Pi and Spotter hardware. Main remains the production update source. The candidate version is display 1.5.0 / Pi 0.3.5; these numbers do not denote a published production release.

- The display must work with no Pi or Spotter. Pair the detector first; pair optional accessories only when installed.
- Candidate CI builds all main environments plus the test hardware. It publishes a branch-only installer and firmware after all jobs pass. Until that job succeeds, the checked-in display binaries and installer are the previous main release, not this candidate. Do not flash those expecting the Pi features.
- Candidate display builds use the merge-test OTA endpoint. Production releases must be rebuilt on main using the main endpoint, not copied from candidate artifacts.
- CrowPanel (320x240) and its Horizon/demo variants are experimental PlatformIO environments. Their images are packaged separately; use the correct board environment, not another board's installer image. USB and touchscreen behavior need physical validation.
- Before promotion: verify both supported screens standalone and with Pi/Spotter, detector + phone + optional accessory reconnect behavior, alert priority, touch/menu layout, Wi-Fi updates, flash headroom and Pi setup/rollback on actual hardware. Run the existing release workflow from the production source only after acceptance.
- Pi community export should be reviewed before sharing; it is pseudonymous, not anonymous. Raw personal Wi-Fi/Bluetooth names should stay local.

The retired Monolith look is excluded from this branch's installer, build matrix and candidate packaging. The main-only release workflow still contains its previous Monolith build entries; reconcile it with main's updated workflow before promoting this branch. Do not use the old release workflow to publish this candidate.
