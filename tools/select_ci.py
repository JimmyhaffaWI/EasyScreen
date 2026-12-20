"""Conservative CI selection. Unknown paths deliberately trigger full builds."""
import json
import os
import re
import subprocess

ALL = ["t4s3_strata","t4s3_strata_demo","cyd_strata","cyd_strata_demo","t4s3","t4s3_demo","t4s3_classic","t4s3_classic_demo","t4s3_scope","t4s3_scope_demo","t4s3_redline","t4s3_redline_demo","t4s3_valentine","t4s3_valentine_demo","t4s3_horizon","t4s3_horizon_demo","t4s3_nexus","t4s3_nexus_demo","cyd","cyd_demo","cyd_test","cyd_classic","cyd_classic_demo","cyd_valentine","cyd_valentine_demo","cyd_vortex","cyd_vortex_demo","cyd_scope","cyd_scope_demo","cyd_horizon","cyd_horizon_demo","cyd_nexus","cyd_nexus_demo","spotter_esp32","crowpanel","crowpanel_demo","crowpanel_horizon","crowpanel_horizon_demo","crowpanel_strata","crowpanel_strata_demo","crowpanel_classic","crowpanel_classic_demo","crowpanel_uniden","crowpanel_uniden_demo","cyd_redline","cyd_redline_demo"]

def select(paths):
    selected = set()
    for path in paths:
        if path.startswith(("pi/", "test/pi/", "docs/")) or path in ("README.md", "AGENTS.md", "PROJECT_MAP.md", "DEVELOPMENT_STATUS.md", "LICENSE", "tools/test_select_ci.py", "tools/firmware_fingerprint.py"):
            continue
        # Installer-only source, checks and generated HTML do not change firmware inputs.
        if path in ("tools/tool_template.html", "tools/test_installer_settings.py",
                    "crowpanel/tools/board.json", "tools/test_crowpanel_catalog.py",
                    "tools/select_ci.py", ".github/workflows/pi-storage-validation.yml",
                    ".github/workflows/installer-settings.yml",
                    ".github/workflows/installer-refresh.yml", "index.html") or re.fullmatch(r"dist/EasyScreen-\d+\.\d+(?:\.\d+)?\.html", path):
            continue
        # Exact allowlist: cosmetic header included only under Strata theme guards.
        if path == "src/boards/strata_style.h":
            selected.update(e for e in ALL if e.startswith(("t4s3_strata", "cyd_strata", "crowpanel_strata")))
        elif path == "src/boards/nexus_style.h":
            selected.update(e for e in ALL if e.startswith(("t4s3_nexus", "cyd_nexus")))
        elif path == "src/boards/horizon_style.h":
            selected.update(e for e in ALL if e.startswith(("t4s3_horizon", "cyd_horizon", "crowpanel_horizon")))
        elif path == "src/boards/scope_style.h":
            selected.update(e for e in ALL if e.startswith(("t4s3_scope", "cyd_scope")))
        elif path == "src/boards/redline_style.h":
            selected.update(e for e in ALL if e.startswith(("t4s3_redline", "cyd_redline")))
        elif path == "src/boards/valentine_style.h":
            selected.update(e for e in ALL if e.startswith(("t4s3_valentine", "cyd_valentine")))
        elif path == "src/boards/classic_style.h":
            selected.update(e for e in ALL if e.startswith(("t4s3_classic", "cyd_classic", "crowpanel_classic", "crowpanel_uniden")))
        elif path.startswith("test/crowpanel_uniden/"):
            selected.update(e for e in ALL if e.startswith("crowpanel_uniden"))
        elif path.startswith(("src/spotter/", "test/spotter/")):
            selected.add("spotter_esp32")
        elif path.startswith("src/boards/t4s3/"):
            selected.update(e for e in ALL if e.startswith("t4s3"))
        elif path.startswith("src/boards/crowpanel/"):
            selected.update(e for e in ALL if e.startswith("crowpanel"))
        elif path.startswith(("src/boards/cyd/", "src/boards/cyd_vortex/")):
            selected.update(e for e in ALL if e.startswith(("cyd", "crowpanel")))
        else:
            return ALL[:]
    return [e for e in ALL if e in selected]

def main():
    base = os.environ.get("BASE", "")
    ref = os.environ.get("REF", "")
    result = ALL
    if (os.environ.get("EVENT") != "workflow_dispatch"
            and ref not in ("refs/heads/merge-test", "refs/heads/test-branch")
            and base and set(base) != {"0"}):
        try:
            raw = subprocess.check_output(
                ["git", "diff", "--name-only", "-z", "--no-renames", base, os.environ["HEAD"]])
            result = select(raw.decode("utf-8").split("\0")[:-1])
        except (subprocess.CalledProcessError, UnicodeError):
            pass
    with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as out:
        print("matrix=" + json.dumps(result), file=out)
        print("build=" + str(bool(result)).lower(), file=out)

if __name__ == "__main__":
    main()

