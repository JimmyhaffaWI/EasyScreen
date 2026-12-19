#!/usr/bin/env python3
"""Builds the single-file EasyScreen tool (both boards in one page):   python tools/make_tool.py [out.html]
The page is tools/tool_template.html. Each board contributes only its own files, so they can be changed separately:
  <board>/tools/board.json       button label, which merged images to embed, board features
  <board>/tools/board_info.html  the line shown under the board buttons
  <board>/dist/*.bin             merged 0x0 images (real + demo)
Board buttons appear in the order of BOARD_ORDER below.

One version number for everything: FW_VERSION in src/core/fw_version.h. The page version is made from it (firmware 1.3.0 ->
EasyScreen 1.03, 1.3.1 -> 1.03.1), so the page, its file name dist/EasyScreen-<version>.html and index.html always match
the firmware inside. An older dist/EasyScreen-*.html is removed."""
import base64, glob, json, os, re, sys, time, zlib
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BOARD_ORDER = ["t4s3", "cyd", "crowpanel", "spotter"]   # spotter: the Spotter add-on (docs/SPOTTER.md), no screen; "tab" in its board.json
                                            # puts it on its own page tab instead of a Board button
_fw = re.search(r'#define FW_VERSION "(\d+)\.(\d+)\.(\d+)"', open(os.path.join(ROOT, "src", "core", "fw_version.h")).read())
if not _fw:
    sys.exit("FW_VERSION \"X.Y.Z\" not found in src/core/fw_version.h")
FW_VERSION = ".".join(_fw.groups())
VERSION = "%d.%02d" % (int(_fw.group(1)), int(_fw.group(2))) + ("." + _fw.group(3) if int(_fw.group(3)) else "")
out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "dist", "EasyScreen-%s.html" % VERSION)
t = open(os.path.join(ROOT, "tools", "tool_template.html"), encoding="utf-8").read()
def b64(p):
    c = zlib.compressobj(9, zlib.DEFLATED, -15)          # raw deflate, read in the browser by DecompressionStream
    return base64.b64encode(c.compress(open(p, "rb").read()) + c.flush()).decode()
stamp = lambda p: time.strftime("%Y-%m-%d %H:%M", time.localtime(os.path.getmtime(p)))
fw, boards, buttons, infos, themes = {}, {}, [], [], []
for b in BOARD_ORDER:
    cfg = json.load(open(os.path.join(ROOT, b, "tools", "board.json")))
    real, demo = os.path.join(ROOT, cfg["real"]), os.path.join(ROOT, cfg["demo"])
    fw[b] = {"real": b64(real), "demo": b64(demo)}
    boards[b] = {"ds1": bool(cfg.get("ds1")), "realTime": stamp(real), "demoTime": stamp(demo)}
    # More than one look (CYD): each theme's own images are embedded too and the page offers a choice. Theme 0 is the
    # board's default (its real/demo above, embedded once).
    # New looks are selectable only once both corresponding release images exist.
    # Missing required or half-published pairs still fail closed.
    ths_ = []
    for th in cfg.get("themes", []):
        exists = [os.path.isfile(os.path.join(ROOT, th[k])) for k in ("real", "demo")]
        if th.get("optionalUntilPublished") and not any(exists):
            continue
        if not all(exists):
            raise FileNotFoundError("Incomplete firmware pair: " + th["name"])
        ths_.append(th)
    if len(ths_) > 1:
        fw[b]["t"], boards[b]["themes"] = [], []
        for th in ths_:
            r_, d_ = os.path.join(ROOT, th["real"]), os.path.join(ROOT, th["demo"])
            same = th["real"] == cfg["real"]
            fw[b]["t"].append(None if same else {"real": b64(r_), "demo": b64(d_)})
            boards[b]["themes"].append({"name": th["name"], "by": th.get("by", ""), "desc": th.get("desc", ""), "realTime": stamp(r_), "demoTime": stamp(d_)})
        infos.append('<div class="row throw" data-bd="%s" hidden><b style="width:120px">Look</b>%s</div>' % (b, "".join(
            '<button type="button" class="thb%s" data-bd="%s" data-th="%d">%s</button>' % (" sel" if i == 0 else "", b, i, th["name"].replace("&", "&amp;")) for i, th in enumerate(ths_))))
    if cfg.get("tab"):                     # its own tab in the page (tool_template.html), no Board button or info line
        continue
    buttons.append('<button type="button" class="bdb" data-bd="%s">%s</button>' % (b, cfg["button"].replace("&", "&amp;")))
    info = open(os.path.join(ROOT, b, "tools", "board_info.html"), encoding="utf-8").read().strip()
    infos.append('<div class="mu bdinfo" data-bd="%s" hidden>%s</div>' % (b, info))
    # Preview of what each look of this board is like (the page shows the one that is selected).
    for i, t_ in enumerate(ths_):
        if not t_.get("shots"): continue
        imgs = "".join('<figure><img alt="%s" src="data:image/png;base64,%s"><figcaption>%s</figcaption></figure>'
                       % (cap, base64.b64encode(open(os.path.join(ROOT, p), "rb").read()).decode(), cap) for p, cap in t_["shots"])
        themes.append('<div class="thmset" data-bd="%s" data-th="%d" hidden><div class="row"><b>How it looks</b> <span class="mu">%s</span></div>'
                      '<div class="thm"><div class="shots">%s</div></div></div>' % (b, i, t_.get("desc", ""), imgs))
t = t.replace("__BOARD_BUTTONS__", "".join(buttons)).replace("__BOARD_INFO__", "".join(infos) + "".join(themes))
# The Pi box's first-boot setup (Spotter tab) installs from this branch: test-branch for a test page, main once merged.
try:
    import subprocess
    branch = subprocess.run(["git", "-C", ROOT, "rev-parse", "--abbrev-ref", "HEAD"], capture_output=True, text=True).stdout.strip()
except Exception:
    branch = ""
branch = os.environ.get("EASYSCREEN_INSTALL_BRANCH", branch)
t = t.replace("__PI_BRANCH__", branch if re.fullmatch(r"[\w./-]+", branch or "") and branch != "HEAD" else "main")
t = t.replace("__FW__", json.dumps(fw)).replace("__BOARDS__", json.dumps(boards)).replace("__VERSION__", VERSION)
os.makedirs(os.path.dirname(out), exist_ok=True)
open(out, "w", encoding="utf-8").write(t)
print(out, os.path.getsize(out) // 1024, "KB", "(EasyScreen %s, firmware %s)" % (VERSION, FW_VERSION))
if len(sys.argv) <= 1:                 # the published page: drop older pages, point index.html (GitHub Pages) at this one
    for old in glob.glob(os.path.join(ROOT, "dist", "EasyScreen-*.html")):
        if os.path.abspath(old) != os.path.abspath(out):
            os.remove(old); print("removed", os.path.relpath(old, ROOT))
    page = "dist/" + os.path.basename(out)
    open(os.path.join(ROOT, "index.html"), "w", encoding="utf-8").write('<!doctype html>\n<html lang="en"><head><meta charset="utf-8"><title>EasyScreen</title>\n<meta http-equiv="refresh" content="0; url=%s">\n<link rel="canonical" href="%s"></head>\n<body><p>Opening the EasyScreen installer… <a href="%s">Click here if nothing happens.</a></p></body></html>\n' % (page, page, page))

