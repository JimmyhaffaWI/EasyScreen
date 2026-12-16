#!/usr/bin/env python3
"""Raise the one EasyScreen version number (FW_VERSION in src/core/fw_version.h) and rebuild nothing else.

    python tools/bump_version.py patch     small update:  1.3.0 -> 1.3.1   (installer page EasyScreen 1.03.1)
    python tools/bump_version.py minor     big update:    1.3.1 -> 1.4.0   (installer page EasyScreen 1.04)
    python tools/bump_version.py major     2.0.0

Commit and push to main: the release workflow (.github/workflows/release.yml) sees a version that isn't released yet,
builds every board, publishes the GitHub Release (tag v<version>) and refreshes the dist folders and the installer page."""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PATH = os.path.join(ROOT, "src", "core", "fw_version.h")
kind = sys.argv[1] if len(sys.argv) > 1 else ""
if kind not in ("patch", "minor", "major"):
    sys.exit(__doc__)
src = open(PATH, encoding="utf-8").read()
m = re.search(r'#define FW_VERSION "(\d+)\.(\d+)\.(\d+)"', src)
if not m:
    sys.exit("FW_VERSION \"X.Y.Z\" not found in src/core/fw_version.h")
a, b, c = (int(x) for x in m.groups())
a, b, c = (a, b, c + 1) if kind == "patch" else (a, b + 1, 0) if kind == "minor" else (a + 1, 0, 0)
new = "%d.%d.%d" % (a, b, c)
open(PATH, "w", encoding="utf-8").write(src[:m.start()] + '#define FW_VERSION "%s"' % new + src[m.end():])
page = "%d.%02d" % (a, b) + ("." + str(c) if c else "")
print("FW_VERSION %s -> %s (installer page EasyScreen %s, release tag v%s)" % (".".join(m.groups()), new, page, new))
