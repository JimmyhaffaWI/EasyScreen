"""Regenerate the Strata documentation gallery from current shared firmware draw calls.
Host substitute fonts (DejaVu Sans Bold); board-native pixel sizes and scaling.
Not physical captures or a full simulation of fonts, touch, or specialty alerts.
Requires Python Pillow and a C++11 compiler; no firmware build or radio hardware.
"""
from pathlib import Path
import subprocess
import tempfile
from PIL import Image, ImageDraw, ImageFont
ROOT = Path(__file__).resolve().parents[2]
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
REGULAR_FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
SCENES = ["idle", "compass", "clock", "brand-compass", "brand-heading",
          "brand-links", "brand-only", "connecting", "alert", "pi-idle"]
BOARDS = {"cyd": (320, 240), "t4s3": (600, 450), "crowpanel": (480, 320)}

def rgb(c):
    c = int(c)
    # Display controllers store RGB565; recover its representable RGB values.
    return ((c >> 19 & 31)*255//31, (c >> 10 & 63)*255//63, (c >> 3 & 31)*255//31)

def render(lines, board):
    w, h = BOARDS[board]
    im = Image.new("RGB", (w, h), (0, 0, 0))
    draw = ImageDraw.Draw(im)
    x = lambda n: int(n)*w//320
    y = lambda n: int(n)*h//240
    def rect(a,b,c,d,col):
        if c>0 and d>0: draw.rectangle((x(a),y(b),x(a+c)-1,y(b+d)-1),fill=rgb(col))
    for line in lines:
        op, *args = line.split(" ",9)
        if op=="R":
            rect(*map(int,args))
        elif op=="T":
            a,b,c,d,e,f,col=map(int,args)
            draw.polygon([(x(a),y(b)),(x(c),y(d)),(x(e),y(f))],fill=rgb(col))
        elif op=="D":
            a,b,r,col=map(int,args)
            rr = x(r) if board=="t4s3" else y(r)
            draw.ellipse((x(a)-rr,y(b)-rr,x(a)+rr,y(b)+rr),fill=rgb(col))
        elif op=="F":
            a,b,c,d,col,size,back,left=map(int,args[:8])
            label=args[8] if len(args)>8 else ""
            rect(a,b,c,d,back)
            ww,hh=x(a+c)-x(a),y(b+d)-y(b)
            # Follow the board's font-size families, using installed host glyphs
            # instead of claiming its TFT_eSPI or LVGL font pixels are identical.
            maximum={"cyd": (16,26,56),"t4s3": (28,48,100),"crowpanel": (18,32,48)}[board][size]
            for fs in range(maximum,5,-1):
                font=ImageFont.truetype(REGULAR_FONT if board=="crowpanel" else FONT,fs)
                l,t,r,bot=draw.textbbox((0,0),label,font=font)
                if r-l<=ww and bot-t<=hh: break
            xx=x(a)-l if left else x(a)+(ww-(r-l))/2-l
            yy=y(b)+(hh-(bot-t))/2-t
            draw.text((xx,yy),label,font=font,fill=rgb(col))
        else: raise ValueError(line)
    return im

def main():
    with tempfile.TemporaryDirectory() as tmp:
        exe=Path(tmp)/"strata"
        subprocess.run(["c++","-std=c++11","-Wall","-Wextra","-Werror",
                        str(ROOT/"docs/preview_tools/strata.cpp"),"-o",str(exe)],check=True)
        for i,board in enumerate(BOARDS):
            out=ROOT/f"docs/images/{board}-strata-theme";out.mkdir(parents=True,exist_ok=True)
            scenes = SCENES + (["laser"] if board=="crowpanel" else [])
            for j,name in enumerate(scenes):
                lines=subprocess.check_output([str(exe),str(i),str(j)],text=True).splitlines()
                render(lines,board).save(out/(name+".png"))
            print(board, BOARDS[board], len(scenes), "source-rendered previews")
if __name__=="__main__": main()
