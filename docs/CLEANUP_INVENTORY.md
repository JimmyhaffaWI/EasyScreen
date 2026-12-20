# O5 repository cleanup inventory

Main tree inspected 2026-12-20: 942 tracked files, complete tree response. 108 files in nested dist directories; 387 in lib/ or lib_t4s3/. These are not deletion candidates merely because they are generated or vendored.

## Exact-content duplicates outside lib/
Git blob SHA equality establishes identical bytes, not interchangeable roles.
- src/boards/cyd/touch.h and src/boards/cyd_vortex/touch.h — potential shared header; verify board include paths and all affected targets before consolidation.
- test/cyd_classic_sim/Preferences.h and test/cyd_vortex_sim/Preferences.h — potential shared simulator stub; verify build scripts.
- test/cyd_classic_sim/ppm2png.py and test/cyd_vortex_sim/ppm2png.py — potential shared helper; verify callers.
- src/boards/crowpanel/uniden_font_OFL.txt and src/boards/cyd_vortex/fonts/OFL.txt — retain license notices with assets.

## Protected / review only
- Board dist files and manifests are OTA/installer inputs; retain stable paths.
- Vendored dependencies, legacy cyd_vortex identifiers, previews and simulator fixtures are not obsolete merely because of naming or duplication.
- No file has been proven obsolete by this inventory.

## O6 recommendation
First fix exact root documentation exclusions in tools/select_ci.py and add regression coverage in tools/test_select_ci.py. Consider simulator deduplication only after checking callers; defer board header consolidation until affected builds can be validated. No deletions authorized by this inventory.
