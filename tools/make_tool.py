#!/usr/bin/env python3
"""Builds the single-file EasyScreen tool (both boards in one page):   python tools/make_tool.py [out.html]
The page is tools/tool_template.html. Each board contributes only its own files, so they can be changed separately:
  <board>/tools/board.json       button label, which merged images to embed, board features
  <board>/tools/board_info.html  the line shown under the board buttons
  <board>/dist/*.bin             merged 0x0 images (real + demo)
Board buttons appear in the order of BOARD_ORDER below."""
import base64, json, os, sys, time, zlib
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BOARD_ORDER = ["t4s3", "cyd"]
out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "dist", "EasyScreen-1.02.html")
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
    buttons.append('<button type="button" class="bdb" data-bd="%s">%s</button>' % (b, cfg["button"].replace("&", "&amp;")))
    info = open(os.path.join(ROOT, b, "tools", "board_info.html"), encoding="utf-8").read().strip()
    infos.append('<div class="mu bdinfo" data-bd="%s" hidden>%s</div>' % (b, info))
    # Preview of what this board's build looks like: the theme entry whose build is the one the page flashes (else the
    # first). Other themes stay in board.json for later; there is no theme choice on the page for now.
    ths = cfg.get("themes", [])
    t_ = next((x for x in ths if x.get("real") == cfg["real"]), ths[0] if ths else None)
    if t_ and t_.get("shots"):
        imgs = "".join('<figure><img alt="%s" src="data:image/png;base64,%s"><figcaption>%s</figcaption></figure>'
                       % (cap, base64.b64encode(open(os.path.join(ROOT, p), "rb").read()).decode(), cap) for p, cap in t_["shots"])
        themes.append('<div class="thmset" data-bd="%s" hidden><div class="row"><b>How it looks</b></div>'
                      '<div class="thm"><div class="shots">%s</div></div></div>' % (b, imgs))
t = t.replace("__BOARD_BUTTONS__", "".join(buttons)).replace("__BOARD_INFO__", "".join(infos) + "".join(themes))
t = t.replace("__FW__", json.dumps(fw)).replace("__BOARDS__", json.dumps(boards))
os.makedirs(os.path.dirname(out), exist_ok=True)
open(out, "w", encoding="utf-8").write(t)
print(out, os.path.getsize(out) // 1024, "KB")
