"""Collect CI images for a test-only distribution; never publishes to main."""
import os
from pathlib import Path
import shutil
import subprocess
import sys

images = Path(sys.argv[1]).resolve()
root = Path(__file__).resolve().parent.parent
os.chdir(root)

def collect(board, dest, manifest="latest.json"):
    dest = Path(dest)
    dest.mkdir(parents=True, exist_ok=True)
    for env in (board, board+"_demo"):
        for suffix in ("-full-0x0.bin", "-update.bin"):
            name = env + suffix
            shutil.copyfile(images/name, dest/name)
    subprocess.run([sys.executable, "tools/make_manifest.py", board, str(dest), manifest], check=True)

for board in ("t4s3", "cyd", "cyd_classic", "cyd_vortex", "cyd_valentine", "cyd_redline", "cyd_scope", "cyd_horizon", "cyd_nexus", "cyd_strata", "crowpanel", "crowpanel_horizon", "crowpanel_strata", "crowpanel_classic", "crowpanel_uniden", "crowpanel_all"):
    collect(board, board+"/dist")
for theme in ("classic", "scope", "redline", "valentine", "horizon", "nexus", "strata"):
    collect("t4s3_"+theme, "t4s3/dist", "latest-"+theme+".json")
Path("spotter/dist").mkdir(parents=True, exist_ok=True)
for env in ("spotter_esp32", "spotter_esp32c5"):
    shutil.copyfile(images/(env+"-full-0x0.bin"), "spotter/dist/"+env+"-full-0x0.bin")
subprocess.run([sys.executable, "tools/make_tool.py"], check=True)

