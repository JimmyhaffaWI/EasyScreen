#!/usr/bin/env python3
"""Write dist/latest.json from dist/cyd-update.bin and dist/cyd_demo-update.bin.
The display reads this file from GitHub (raw.githubusercontent.com/<repo>/main/cyd/dist/latest.json) to decide whether an
update is newer (its build string differs from the one it runs) and to check the download (size + MD5).
Run it after every release build, then commit latest.json together with the two -update.bin files.
Usage: python tools/make_manifest.py [dist-folder]"""
import hashlib, json, os, re, sys
d = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..", "dist")
out = {}
for kind, name in (("real", "cyd-update.bin"), ("demo", "cyd_demo-update.bin")):
    data = open(os.path.join(d, name), "rb").read()
    builds = set(m.decode() for m in re.findall(rb"[A-Z][a-z]{2} [ 0-9][0-9] 20[0-9]{2} [0-9]{2}:[0-9]{2}:[0-9]{2}", data))
    if len(builds) != 1: sys.exit("%s: expected one build string, found %s" % (name, sorted(builds)))
    out["build_" + kind] = builds.pop(); out["file_" + kind] = name
    out["size_" + kind] = len(data); out["md5_" + kind] = hashlib.md5(data).hexdigest()
json.dump(out, open(os.path.join(d, "latest.json"), "w"), indent=1); print(json.dumps(out, indent=1))
