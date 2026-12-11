#!/usr/bin/env python3
"""Builds the single-file EasyScreen T4-S3 tool:  python tools/make_tool.py real.bin demo.bin out.html
(real.bin / demo.bin are the merged 0x0 images, e.g. dist/t4s3-full-0x0.bin and dist/t4s3_demo-full-0x0.bin)"""
import base64, sys, time, os, zlib
real, demo, out = sys.argv[1:4]
t = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "tool_template.html"), encoding="utf-8").read()
def b64(p):
    c = zlib.compressobj(9, zlib.DEFLATED, -15)          # raw deflate, read in the browser by DecompressionStream
    return base64.b64encode(c.compress(open(p, "rb").read()) + c.flush()).decode()
stamp = lambda p: time.strftime("%Y-%m-%d %H:%M", time.localtime(os.path.getmtime(p)))
t = t.replace("__REAL__", b64(real)).replace("__DEMO__", b64(demo))
t = t.replace("__REAL_TIME__", stamp(real)).replace("__DEMO_TIME__", stamp(demo))
open(out, "w", encoding="utf-8").write(t)
print(out, os.path.getsize(out) // 1024, "KB")
