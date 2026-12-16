#!/usr/bin/env python3
# Makes an Adafruit-GFX / TFT_eSPI FreeFont header (GFXfont, 1 bit per pixel, chars 0x20-0x7E) from a TrueType font,
# the same way Adafruit's fontconvert does (size in points at 141 dpi). Used for the CYD's big band label:
#   python3 tools/make_gfxfont.py FreeSansBold.ttf 32 FreeSansBold32pt7b > src/boards/cyd/FreeSansBold32pt7b.h
# An optional 4th argument is the last character (hex), to keep a big font small: 39 = up to '9' (digits only), 61 = up to 'a'.
# FreeSansBold.ttf is from GNU FreeFont (GPL with the font exception), the source of TFT_eSPI's own FreeSans fonts.
# Needs Pillow.
import sys
from PIL import Image, ImageDraw, ImageFont

ttf, pt, name = sys.argv[1], int(sys.argv[2]), sys.argv[3]
LAST = int(sys.argv[4], 16) if len(sys.argv) > 4 else 0x7E
px = round(pt * 141 / 72)
font = ImageFont.truetype(ttf, px)
ascent, descent = font.getmetrics()
bits, glyphs = [], []
for c in range(0x20, LAST + 1):
    ch = chr(c)
    adv = round(font.getlength(ch))
    W = H = 3 * px
    im = Image.new("L", (W, H), 0)
    ImageDraw.Draw(im).text((px, 2 * px), ch, font=font, fill=255, anchor="ls")   # origin on the baseline at (px, 2px)
    im = im.point(lambda v: 255 if v >= 128 else 0)
    box = im.getbbox()
    if not box:
        glyphs.append((len(bits) // 8, 0, 0, adv, 0, 0)); continue
    w, h = box[2] - box[0], box[3] - box[1]
    off = len(bits) // 8
    for y in range(box[1], box[3]):
        for x in range(box[0], box[2]):
            bits.append(1 if im.getpixel((x, y)) else 0)
    while len(bits) % 8: bits.append(0)
    glyphs.append((off, w, h, adv, box[0] - px, box[1] - 2 * px))
data = bytes(int("".join(map(str, bits[i:i + 8])), 2) for i in range(0, len(bits), 8))
out = ["// %s: %s at %d pt (141 dpi), chars 0x20-0x%02X, made by tools/make_gfxfont.py" % (name, ttf.split("/")[-1], pt, LAST),
       "#pragma once", "const uint8_t %sBitmaps[] PROGMEM = {" % name]
for i in range(0, len(data), 16):
    out.append("  " + ", ".join("0x%02X" % b for b in data[i:i + 16]) + ",")
out.append("};")
out.append("const GFXglyph %sGlyphs[] PROGMEM = {" % name)
for c, g in zip(range(0x20, LAST + 1), glyphs):
    out.append("  {%5d, %3d, %3d, %3d, %4d, %4d},  // 0x%02X %s" % (g + (c, chr(c) if c != 0x5C else "backslash")))
out.append("};")
out.append("const GFXfont %s PROGMEM = {(uint8_t*)%sBitmaps, (GFXglyph*)%sGlyphs, 0x20, 0x%02X, %d};"
           % (name, name, name, LAST, ascent + descent))
print("\n".join(out))
