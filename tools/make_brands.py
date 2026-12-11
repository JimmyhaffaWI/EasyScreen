#!/usr/bin/env python3
"""Cut a collage of car-brand logos (10 rows x 7 columns, light logos on a near-black background) into src/boards/cyd/brands.h.

Usage:  python tools/make_brands.py collage1.jpg [collage2.jpg]
Needs:  pip install pillow numpy

collage2 (optional) is a second, sharper collage (8 rows x 5 columns, light logos with labels on a dark navy
background). Its logos replace the first collage's for the names in USE_NEW, and it adds the names in
ONLY_NEW. Logos with visible mistakes in collage2 are left out of USE_NEW so the first collage's version stays.
The list is sorted by name. Written for two specific collages (the grid positions and the BRANDS name table below match it). Cells set to None
are skipped. Each logo is trimmed, its black background is cleaned, and it is scaled to fit 96 x 90 pixels
(upscaled at most 2x). Rebuild and flash afterwards. Use images you have the right to use.
"""
import os
import sys
import numpy as np
from PIL import Image

# row-major, 7 per row; None = leave out (Dodge has its own entry; the winged-badge logo's name isn't legible)
BRANDS = [
    "Toyota", "BMW", "Mercedes-Benz", "Audi", "Volkswagen", "Porsche", "Ferrari",
    "Lamborghini", "McLaren", "Bugatti", "Ford", "Honda", "Nissan", "Hyundai",
    "Kia", "Tesla", "Chevrolet", "Cadillac", "Buick", "Chrysler", None,
    "Jeep", "Ram", "Renault", "Peugeot", "Citroen", "Fiat", "Opel",
    "Volvo", "Skoda", "SEAT", "MINI", "Bentley", "Rolls-Royce", "Aston Martin",
    "Lexus", "Acura", "Infiniti", "Mazda", "Subaru", "Land Rover", "Jaguar",
    "Mitsubishi", "Suzuki", "Daihatsu", "Isuzu", "Tata", "Mahindra", "Tata Motors",
    "BYD", "Geely", "BAIC", "SAIC", "GAC", "Changan", "Haval",
    "Maserati", "Alfa Romeo", "Lancia", "Pagani", "Koenigsegg", "Rimac", "Zenvo",
    "Lotus", "BAC", None, "Polestar", "NEVS", "Fisker", "Rivian",
]
ROWS, COLS = 10, 7
COL_C0, COL_DX = 47.0, 69.0          # approximate logo centres in the collage
ROW_C = [40, 92, 142, 186, 236, 283, 327, 370, 412, 458]
MAX_W, MAX_H, MAX_UP = 96, 90, 2.0
THR = 40

def split_points(proj, centres, lo, hi):
    """Boundaries between consecutive centres: the emptiest position between each pair."""
    b = [lo]
    for a, c in zip(centres, centres[1:]):
        a, c = int(a), int(c)
        mid = (a + c) // 2
        s = range(max(a, mid - 8), min(c, mid + 8))
        b.append(min(s, key=lambda i: (proj[i], abs(i - mid))))
    b.append(hi)
    return b

def drop_slivers(cell, force_top=False):
    """Remove small stray fragments of a neighbouring logo hugging the top/bottom/left/right edge."""
    for axis in (0, 1):                     # 0: rows (top/bottom), 1: columns (left/right)
        m = cell.max(axis=2) > THR
        prof = m.sum(axis=1 - axis)         # content per row (axis 0) or per column (axis 1)
        total = prof.sum()
        runs, start = [], None
        for i, v in enumerate(prof):
            if v > 0 and start is None: start = i
            if v == 0 and start is not None: runs.append((start, i)); start = None
        if start is not None: runs.append((start, len(prof)))
        if len(runs) < 2:
            continue
        lo, hi = 0, len(prof)
        a, b = runs[0], runs[-1]
        frac, wmax = (0.12, 6) if axis == 0 else (0.02, 4)     # side edges are stricter: narrow letters (I, J) must survive
        if (prof[a[0]:a[1]].sum() < frac * total and a[1] - a[0] < wmax) or (force_top and axis == 0): lo = runs[1][0]
        if prof[b[0]:b[1]].sum() < frac * total and b[1] - b[0] < wmax: hi = runs[-2][1]
        cell = cell[lo:hi] if axis == 0 else cell[:, lo:hi]
    return cell

# ---- second collage -------------------------------------------------------------------------------------
NEW_NAMES = [
    "Infiniti", "Mercedes-Benz", "Mitsubishi", "Ford", "Toyota",
    "Jaguar", "SEAT", "Chevrolet", "Kia", "Audi",
    "Opel", "Honda", "Porsche", "Volkswagen", "Renault",
    "Tesla", "Hyundai", "Jeep", "Skoda", "Peugeot",
    "Bentley", "Alfa Romeo", "BMW", "Saab", "Suzuki",
    "Land Rover", "Citroen", "Chrysler", "Ferrari", "Nissan",
    "Mazda", "Volvo", "Subaru", "Lexus", "Fiat",
    "Cadillac", "Buick", None, "Ram", "Lincoln",          # None = Dodge (own entry)
]
# left out because the second collage's version has visible errors (garbled text / wrong shape):
KEEP_OLD = {"Porsche", "Peugeot", "Renault", "SEAT"}
ONLY_NEW = {"Saab", "Lincoln"}
NEW_XB = [4, 212, 411, 611, 810, 1020]
NEW_RB = [22, 160, 278, 422, 563, 703, 836, 975, 1070]

def trim_label(mask, name):
    pass

def extract_new(path):
    img = Image.open(path).convert("RGB")
    a = np.asarray(img).astype(int)
    lum = a.max(axis=2)
    mask = lum > 75
    def runs(p, thr=1):
        r, st = [], None
        for i, v in enumerate(p):
            if v > thr and st is None: st = i
            if v <= thr and st is not None: r.append((st, i)); st = None
        if st is not None: r.append((st, len(p)))
        return r
    out = {}
    for r in range(8):
        for c in range(5):
            name = NEW_NAMES[r * 5 + c]
            if name is None:
                continue
            y0, y1, x0, x1 = NEW_RB[r], NEW_RB[r + 1], NEW_XB[c], NEW_XB[c + 1]
            if r == 7:                                  # bottom row: skip the glowing corners
                x0 = 30 if c == 0 else x0
                x1 = 995 if c == 4 else x1
            m = mask[y0:y1, x0:x1]
            rr = runs(m.sum(axis=1))
            if len(rr) >= 2 and rr[-1][1] - rr[-1][0] <= 26:        # the text label under the logo
                rr = rr[:-1]
            if not rr:
                continue
            ys0, ys1 = rr[0][0], rr[-1][1]
            cc = runs(m[ys0:ys1].sum(axis=0), thr=0)
            xs0, xs1 = cc[0][0], cc[-1][1]
            cell = a[y0 + ys0:y0 + ys1, x0 + xs0:x0 + xs1]
            alpha = np.clip((cell.max(axis=2) - 45) / 60.0, 0, 1)[..., None]      # navy background -> black
            im = Image.fromarray((cell * alpha).astype(np.uint8))
            sc = min(MAX_W / im.width, MAX_H / im.height, MAX_UP)
            out[name] = im.resize((max(1, round(im.width * sc)), max(1, round(im.height * sc))), Image.LANCZOS)
    return out

def main():
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    img = Image.open(sys.argv[1]).convert("RGB")
    a = np.asarray(img).astype(int)
    lum = a.max(axis=2)
    bright = lum > THR
    H, W = lum.shape
    xs = [COL_C0 + COL_DX * c for c in range(COLS)]
    yb = split_points(bright.sum(axis=1), ROW_C, 0, H)
    xb = split_points(bright.sum(axis=0), xs, 0, W)
    items = []
    for r in range(ROWS):
        for c in range(COLS):
            name = BRANDS[r * COLS + c]
            if name is None:
                continue
            cell = a[yb[r]:yb[r + 1], xb[c]:xb[c + 1]]
            m = cell.max(axis=2) > THR
            ys, xs_ = np.where(m)
            if len(ys) == 0:
                continue
            cell = cell[ys.min():ys.max() + 1, xs_.min():xs_.max() + 1]
            cell = drop_slivers(cell, force_top=(name == "Kia"))     # Kia: a piece of the logo above it intrudes
            cell = np.clip((cell - 14) * 255.0 / (255 - 14), 0, 255).astype(np.uint8)   # background -> pure black
            im = Image.fromarray(cell)
            sc = min(MAX_W / im.width, MAX_H / im.height, MAX_UP)
            im = im.resize((max(1, round(im.width * sc)), max(1, round(im.height * sc))), Image.LANCZOS)
            items.append((name, im))
    if len(sys.argv) == 3:
        new = extract_new(sys.argv[2])
        d = dict(items)
        for n, im in new.items():
            if n in ONLY_NEW or (n in d and n not in KEEP_OLD):
                d[n] = im
        items = sorted(d.items(), key=lambda kv: kv[0].lower())
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "boards", "cyd", "brands.h")
    with open(out, "w") as f:
        f.write("// Generated by tools/make_brands.py - RGB565 logo images\n#pragma once\n#include <stdint.h>\n")
        for i, (name, im) in enumerate(items):
            px = im.load()
            vals = [((px[x, y][0] & 0xF8) << 8) | ((px[x, y][1] & 0xFC) << 3) | (px[x, y][2] >> 3)
                    for y in range(im.height) for x in range(im.width)]
            f.write("static const uint16_t BRAND_%d[%d] = {\n" % (i, len(vals)))
            for k in range(0, len(vals), 16):
                f.write("  " + ",".join("0x%04X" % v for v in vals[k:k + 16]) + ",\n")
            f.write("};\n")
        f.write("struct BrandImg { const char* name; uint8_t w, h; const uint16_t* data; };\n")
        f.write("static const BrandImg BRANDS[] = {\n")
        for i, (name, im) in enumerate(items):
            f.write('  {"%s", %d, %d, BRAND_%d},\n' % (name, im.width, im.height, i))
        f.write("};\n#define BRAND_COUNT %d\n" % len(items))
    print("wrote %s: %d logos" % (os.path.normpath(out), len(items)))
    # contact sheet for checking
    sheet = Image.new("RGB", (7 * 110, ((len(items) + 6) // 7) * 100), (50, 0, 50))
    for i, (name, im) in enumerate(items):
        sheet.paste(im, ((i % 7) * 110 + 4, (i // 7) * 100 + 4))
    sheet.save(os.path.splitext(out)[0] + "_preview.png")

if __name__ == "__main__":
    main()
