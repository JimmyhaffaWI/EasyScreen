"""Conservative CI selection. Unknown paths deliberately trigger full builds."""
import json
import os
import re
import subprocess
import sys

ALL = ["t4s3_strata","t4s3_strata_demo","cyd_strata","cyd_strata_demo","t4s3","t4s3_demo","t4s3_classic","t4s3_classic_demo","t4s3_scope","t4s3_scope_demo","t4s3_redline","t4s3_redline_demo","t4s3_valentine","t4s3_valentine_demo","t4s3_horizon","t4s3_horizon_demo","t4s3_nexus","t4s3_nexus_demo","cyd","cyd_demo","cyd_test","cyd_classic","cyd_classic_demo","cyd_valentine","cyd_valentine_demo","cyd_vortex","cyd_vortex_demo","cyd_scope","cyd_scope_demo","cyd_horizon","cyd_horizon_demo","cyd_nexus","cyd_nexus_demo","spotter_esp32","spotter_esp32c5","crowpanel_all","crowpanel_all_demo","crowpanel","crowpanel_demo","crowpanel_horizon","crowpanel_horizon_demo","crowpanel_strata","crowpanel_strata_demo","crowpanel_classic","crowpanel_classic_demo","crowpanel_uniden","crowpanel_uniden_demo","cyd_redline","cyd_redline_demo"]

def select(paths):
    selected = set()
    for path in paths:
        if path.startswith(("pi/", "test/pi/", "docs/")) or path in ("README.md", "AGENTS.md", "PROJECT_MAP.md", "DEVELOPMENT_STATUS.md", "LICENSE", "tools/test_select_ci.py", "tools/firmware_fingerprint.py"):
            continue
        # Installer-only source, checks and generated HTML do not change firmware inputs.
        if path in ("tools/tool_template.html", "tools/test_installer_settings.py",
                    "cyd/tools/board.json", "t4s3/tools/board.json", "crowpanel/tools/board.json",
                    "cyd/tools/board_info.html", "t4s3/tools/board_info.html", "crowpanel/tools/board_info.html",
                    "tools/test_crowpanel_catalog.py",
                    "tools/select_ci.py", ".github/workflows/pi-storage-validation.yml",
                    ".github/workflows/installer-settings.yml",
                    ".github/workflows/installer-refresh.yml", "index.html") or re.fullmatch(r"dist/(installer\.html|previous/.*)", path) or re.fullmatch(r"dist/EasyScreen-\d+\.\d+(?:\.\d+)?\.html", path):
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
            selected.update(("spotter_esp32", "spotter_esp32c5"))
        elif path.startswith("src/boards/t4s3/"):
            selected.update(e for e in ALL if e.startswith("t4s3"))
        elif path.startswith("src/boards/crowpanel/"):
            selected.update(e for e in ALL if e.startswith("crowpanel"))
        elif path.startswith(("src/boards/cyd/", "src/boards/cyd_vortex/")):
            selected.update(e for e in ALL if e.startswith(("cyd", "crowpanel")))
        else:
            return ALL[:]
    return [e for e in ALL if e in selected]

# Isolated report serializer and its direct tests have no storage dependency.
REPORT_ONLY = frozenset(("pi/easyscreen_pi/report_envelope.py",
                         "pi/tests/test_report_envelope.py"))


def changed_paths(base, head):
    """Compare exact trees; retrieve only the base commit if not present.

    An unavailable or invalid comparison returns None; run full validation.
    """
    def valid(sha):
        return bool(re.fullmatch(r"[0-9a-f]{40}", sha)) and bool(set(sha) - {"0"})

    if not valid(base) or not valid(head):
        return None
    try:
        if subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip() != head:
            return None
        if subprocess.run(["git", "cat-file", "-e", base + "^{commit}"],
                          stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL).returncode:
            subprocess.run(["git", "fetch", "--no-tags", "--depth=1", "origin", base],
                           check=True)
        raw = subprocess.check_output(
            ["git", "diff", "--name-only", "-z", "--no-renames", base, head, "--"])
        return raw.decode("utf-8").split("\0")[:-1]
    except (subprocess.CalledProcessError, UnicodeError, OSError):
        return None


def storage_required(paths):
    """Unknown, empty, or mixed changes keep full storage validation."""
    return not paths or not set(paths).issubset(REPORT_ONLY)


def main():
    base = os.environ.get("BASE", "")
    ref = os.environ.get("REF", "")
    result = ALL
    paths = None
    if (os.environ.get("EVENT") != "workflow_dispatch"
            and ref not in ("refs/heads/merge-test", "refs/heads/test-branch")):
        paths = changed_paths(base, os.environ.get("HEAD", ""))
        if paths is not None:
            result = select(paths)
    with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as out:
        if "--storage" in sys.argv:
            print("storage=" + str(storage_required(paths)).lower(), file=out)
        else:
            print("matrix=" + json.dumps(result), file=out)
            print("build=" + str(bool(result)).lower(), file=out)


if __name__ == "__main__":
    main()

