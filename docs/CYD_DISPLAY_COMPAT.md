# CYD display compatibility

CYD firmware defaults remain the original ILI9341_2, inversion ON, BGR.
For a readable but negative-color screen, open Menu > Display Setup (Strata:
Menu > Connections / More > More settings > Display / More > Display setup).
Change Inversion first. Compare the labeled red, green, blue, white and black
swatches. If red and blue are reversed, change Color order. The two choices
are saved in NVS and reused across reboots and app-only OTA updates.
Restore defaults changes only these preferences. USB serial at 115200 also
supports `!paneldefault` if touch is inconvenient.

This is **color compatibility**, not a claim of full ST7789 controller support.
Some alternative CYD panels accept the same DCS color commands; other panels
may need a distinct initialization sequence. The dual-USB connector alone does
not establish which controller is present. If the image is blank, shifted, or
remains washed out after these options, capture the specific board markings
and test a dedicated controller firmware before changing the supported default.

Physical validation before merging:
- Test an original CYD and the affected dual-USB device; check all five swatches.
- Reboot, change layout (including HUD), exit and reopen menus, and verify colors.
- Verify a same-theme app-only OTA preserves both preferences.
- Test Strata, at least one other native theme, and LVGL Uniden; compare build size.
- Verify restore defaults and serial recovery; no changes to CrowPanel/LilyGO.
