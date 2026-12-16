"""Render the actual shared Strata geometry using host fonts (not device screenshots).
Requires C++11, zlib, Pillow and DejaVu Sans Bold. No radio hardware or network.
"""
import pathlib, subprocess, tempfile
from PIL import Image, ImageDraw, ImageFont
ROOT=pathlib.Path(__file__).resolve().parents[1]
FONT="/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
def render(exe, panel, disconnected=False):
    lines=subprocess.check_output([str(exe),str(panel)]+(["offline"] if disconnected else []),text=True).splitlines()
    scale=2
    im=Image.new("RGB",(320*scale,240*scale),(11,17,23)); dr=ImageDraw.Draw(im)
    def rgb(n):
        n=int(n);return ((n>>16)&255,(n>>8)&255,n&255)
    for line in lines:
        op,*a=line.split(" ",7 if line.startswith("F ") else -1)
        if op=="R":
            x,y,w,h,c=map(int,a);dr.rectangle((x*scale,y*scale,(x+w)*scale-1,(y+h)*scale-1),fill=rgb(c))
        elif op=="T":
            x,y,u,v,p,q,c=map(int,a);dr.polygon([(x*scale,y*scale),(u*scale,v*scale),(p*scale,q*scale)],fill=rgb(c))
        elif op=="D":
            x,y,r,c=map(int,a);dr.ellipse(((x-r)*scale,(y-r)*scale,(x+r)*scale,(y+r)*scale),fill=rgb(c))
        elif op=="F":
            x,y,w,h,c,size=map(int,a[:6]); label=a[6]; c=rgb(c)
            dr.rectangle((x*scale,y*scale,(x+w)*scale-1,(y+h)*scale-1),fill=(11,17,23))
            for fs in range([16,26,60][size]*scale,9,-1):
                f=ImageFont.truetype(FONT,fs);b=dr.textbbox((0,0),label,font=f)
                if b[2]-b[0]<=w*scale-2 and b[3]-b[1]<=h*scale-2:break
            dr.text(((x+w/2)*scale-(b[2]+b[0])/2,(y+h/2)*scale-(b[3]+b[1])/2),label,font=f,fill=c)
    return im
with tempfile.TemporaryDirectory() as tmp:
    exe=pathlib.Path(tmp)/"strata-preview"
    subprocess.run(["c++","-std=c++11",str(ROOT/"test/strata_preview.cpp"),"-o",str(exe),"-lz"],check=True)
    out=ROOT/"docs/images/strata-theme";out.mkdir(parents=True,exist_ok=True)
    for i,name in enumerate(["idle","compass","clock","brand-compass","brand-heading","brand-links","brand-only"]):
        render(exe,i).save(out/(name+".png"))
    render(exe,0,True).save(out/"connecting.png")
