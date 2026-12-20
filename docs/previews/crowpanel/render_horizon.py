"""Generate Horizon installer previews with the native C++ renderer; not hardware captures."""
import argparse
from pathlib import Path
import shlex
import subprocess
import tempfile
from PIL import Image, ImageDraw, ImageFont

HERE = Path(__file__).resolve().parent
SCENES = ("idle", "desert", "forest", "midnight", "alert", "multi-alert",
          "laser", "camera", "pi-idle", "pi-alert")


def render(commands, bg, font_path):
    image = Image.new("RGB", (480, 320))
    draw = ImageDraw.Draw(image)
    fonts = {n: ImageFont.truetype(str(font_path), n) for n in (48, 40, 32, 24, 18, 14)}
    def rgb(n):
        return tuple(int(n).to_bytes(3, "big"))
    for line in commands.splitlines():
        op, *args = shlex.split(line)
        if op == "circle":
            x,y,r,c = map(int,args)
            draw.ellipse((x-r,y-r,x+r,y+r),fill=rgb(c))
        elif op == "triangle":
            x,y,a,b,c,d,col = map(int,args)
            draw.polygon(((x,y),(a,b),(c,d)),fill=rgb(col))
        elif op == "label":
            x,y,w,h,c,tier = map(int,args[:-1])
            label = args[-1]
            if not label:
                continue
            sizes = (48,40,32,24,18,14)[0 if tier>=2 else 2 if tier==1 else 4:]
            for n in sizes:
                font = fonts[n]
                if font.getlength(label)<=w and sum(font.getmetrics())<=h:
                    break
            else:
                raise ValueError(f"{label!r} does not fit {w}x{h}")
            draw.text((x+w/2,y+h/2),label,font=font,fill=rgb(c),anchor="mm")
        else:
            x,y,w,h,*rest = map(int,args)
            area=(x,y,x+w-1,y+h-1)
            if op=="scene":
                image.paste(bg.crop((x,y,x+w,y+h)),(x,y))
            elif op=="rect":
                draw.rectangle(area,fill=rgb(rest[0]))
            elif op=="panel":
                radius,c,border=rest
                draw.rounded_rectangle(area,radius=radius,fill=rgb(c),
                                       outline=rgb(border) if border else None,width=2)
            else:
                raise ValueError(op)
    return image


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--font",required=True,type=Path)
    parser.add_argument("--output",type=Path,default=HERE.parent.parent/"images/crowpanel-horizon-theme")
    args=parser.parse_args()
    args.output.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory() as temp:
        exe=Path(temp)/"horizon"
        bg_file=Path(temp)/"background.rgb"
        subprocess.run(["g++","-std=c++14","-Wall","-Wextra","-Werror",str(HERE/"horizon.cpp"),"-o",str(exe)],check=True)
        for scene in SCENES:
            commands=subprocess.check_output([str(exe),scene,str(bg_file)],text=True)
            bg=Image.frombytes("RGB",(480,320),bg_file.read_bytes())
            render(commands,bg,args.font).save(args.output/f"{scene}.png",optimize=True)

if __name__=="__main__":
    main()
