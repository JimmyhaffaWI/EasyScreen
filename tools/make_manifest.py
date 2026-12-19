#!/usr/bin/env python3
"""Write <board>/dist/latest.json from the two Wi-Fi update files of one board.

The display reads this file from GitHub (raw.githubusercontent.com/<owner>/<repo>/main/<board>/dist/latest.json) to decide
whether an update is newer (its build string differs from the one it runs) and to check the download (size, MD5, SHA-256).
The format is the one the first CYD releases shipped: keep every existing key (displays in the field read it).

Usage:  python tools/make_manifest.py <board> [dist-folder] [manifest-name]
        <board>-update.bin and <board>_demo-update.bin must be in the folder (default <board>/dist). manifest-name
        (default latest.json) is for a second look of one board that keeps its own manifest in the same folder, e.g.
        python tools/make_manifest.py t4s3_scope t4s3/dist latest-scope.json
CI runs this on a release tag and publishes the result (see .github/workflows/release.yml)."""
import hashlib
import json
import os
import re
import sys

if len(sys.argv) < 2:
    sys.exit(__doc__)
board = sys.argv[1]
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
d = sys.argv[2] if len(sys.argv) > 2 else os.path.join(root, board, "dist")
out = {}
for kind, name in (("real", board + "-update.bin"), ("demo", board + "_demo-update.bin")):
    data = open(os.path.join(d, name), "rb").read()
    builds = set(m.decode() for m in re.findall(rb"[A-Z][a-z]{2} [ 0-9][0-9] 20[0-9]{2} [0-9]{2}:[0-9]{2}:[0-9]{2}", data))
    if len(builds) != 1:
        sys.exit("%s: expected one build string, found %s" % (name, sorted(builds)))
    out["build_" + kind] = builds.pop()
    out["board_" + kind] = board
    out["file_" + kind] = name
    out["size_" + kind] = len(data)
    out["md5_" + kind] = hashlib.md5(data).hexdigest()
    out["sha256_" + kind] = hashlib.sha256(data).hexdigest()
path = os.path.join(d, sys.argv[3] if len(sys.argv) > 3 else "latest.json")
json.dump(out, open(path, "w"), indent=1)
open(path, "a").write("\n")
print(json.dumps(out, indent=1))
