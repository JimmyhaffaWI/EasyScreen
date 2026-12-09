#!/usr/bin/env python3
"""Builds the single-file PC tool: make_tool.py cyd_real.bin cyd_demo.bin t4s3_real.bin t4s3_demo.bin out.html (merged images)"""
import base64, sys, time, os
import zlib
cr, cd, tr, td, out = sys.argv[1:6]
t = open(os.path.join(os.path.dirname(__file__), "tool_template.html"), encoding="utf-8").read()
def b64(p):
    c = zlib.compressobj(9, zlib.DEFLATED, -15)                     # raw deflate, read in the browser by DecompressionStream
    return base64.b64encode(c.compress(open(p, "rb").read()) + c.flush()).decode()
stamp = lambda p: time.strftime("%Y-%m-%d %H:%M", time.localtime(os.path.getmtime(p)))
svg = open(os.path.join(os.path.dirname(__file__), "jimmy_logo.svg"), encoding="utf-8").read()
t = t.replace("__LOGO_SVG__", svg).replace("__LOGO_B64__", base64.b64encode(svg.encode()).decode())
t = t.replace("__CYD_REAL__", b64(cr)).replace("__CYD_DEMO__", b64(cd)).replace("__T4_REAL__", b64(tr)).replace("__T4_DEMO__", b64(td))
t = t.replace("__REAL_TIME__", stamp(cr)).replace("__DEMO_TIME__", stamp(cd))
open(out, "w", encoding="utf-8").write(t)
print(out, os.path.getsize(out) // 1024, "KB")
