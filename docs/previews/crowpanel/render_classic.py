"""Render 480x320 host previews of the published native Classic, Uniden and Strata renderers.

Requires g++, Pillow and a Montserrat Regular TTF. Font rasterization and
anti-aliasing differ slightly from LVGL; these are not hardware captures.
"""
import argparse
from pathlib import Path
import shlex
import subprocess
import tempfile
from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
SCENES = {
    "classic": ("idle", "alert", "multi-alert", "compass", "laser"),
    "uniden": ("idle", "alert", "rear", "multi-alert", "laser", "bogey", "pi-idle", "pi-alert", "scan-off", "voltage"),
    "strata": ("idle", "compass", "brand", "clock", "alert", "laser"),
}


def render(commands, font_path, bold_path=None):
    image = Image.new("RGB", (480, 320))
    draw = ImageDraw.Draw(image)
    fonts = {n: ImageFont.truetype(str(font_path), n) for n in (48, 40, 32, 24, 18, 14)}
    bold = ImageFont.truetype(str(bold_path), 64) if bold_path else None
    def color(n):
        return int(n).to_bytes(3, "big")
    def rgb(n):
        return tuple(color(n))
    for line in commands.splitlines():
        op, *args = shlex.split(line)
        if op in ("rect", "frame"):
            x, y, w, h, c = map(int, args)
            area = (x, y, x+w-1, y+h-1)
            if op == "rect":
                draw.rectangle(area, fill=rgb(c))
            else:
                draw.rounded_rectangle(area, radius=16, fill="black", outline=rgb(c), width=4)
        elif op == "circle":
            x, y, r, c = map(int, args)
            draw.ellipse((x-r, y-r, x+r, y+r), fill=rgb(c))
        elif op == "triangle":
            x, y, a, b, c, d, col = map(int, args)
            draw.polygon(((x,y), (a,b), (c,d)), fill=rgb(col))
        elif op == "text":
            x, y, w, h, c, tier, bg = map(int, args[:-1])
            label = args[-1]
            draw.rectangle((x,y,x+w-1,y+h-1), fill=rgb(bg))
            if not label:
                continue
            sizes = (48,40,32,24,18,14)[0 if tier >= 2 else 2 if tier == 1 else 4:]
            if tier >= 3 and bold and all(c in " 0123456789.-:NESWV" for c in label) and bold.getlength(label) <= w and sum(bold.getmetrics()) <= h:
                draw.text((x+w/2,y+h/2), label, font=bold, fill=rgb(c), anchor="mm")
                continue
            for n in sizes:
                font = fonts[n]
                if font.getlength(label) <= w and sum(font.getmetrics()) <= h:
                    break
            else:
                # Fail preview generation rather than silently show truncated labels.
                raise ValueError(f"Text does not fit: {label!r} in {w}x{h}")
            draw.text((x+w/2,y+h/2), label, font=font, fill=rgb(c), anchor="mm")
        else:
            raise ValueError(op)
    return image


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--font", required=True, type=Path)
    parser.add_argument("--bold-font", type=Path)
    parser.add_argument("--theme", choices=SCENES, default="classic")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    if args.theme == "uniden" and args.bold_font is None:
        parser.error("--bold-font is required for Uniden")
    if args.output is None:
        args.output = HERE.parent.parent / "images" / f"crowpanel-{args.theme}-theme"
    args.output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / args.theme
        subprocess.run(["g++", "-std=c++14", "-Wall", "-Wextra", str(HERE / f"{args.theme}.cpp"),
                        "-o", str(exe)], check=True)
        for scene in SCENES[args.theme]:
            commands = subprocess.check_output([str(exe), scene], text=True)
            render(commands, args.font, args.bold_font).save(args.output / f"{scene}.png", optimize=True)


if __name__ == "__main__":
    main()
