#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""THUMPKIN's look, drawn here and written as art.h, and for its web pages as kitmaker/look.css: the dwarf at his war drum, the emblems behind the drums, the march
under the grid (ink in 4 tones), and its two fonts. The fonts are made from MedievalSharp, Copyright (C) 2011 wmk69,
OFL-1.1 (LICENSES/OFL-1.1-MedievalSharp.txt; that name is reserved, so they are called Thumpkin Hand).
  art.py MedievalSharp.ttf      needs Pillow, fonttools and brotli; the .ttf: github.com/google/fonts, ofl/medievalsharp"""
import base64
import io
import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFont

Z = 4   # drawn this much larger, then scaled down

class Art:
    """tones drawn 4x and scaled down: one 4-tone picture on the synth"""
    def __init__(s,w,h): s.w,s.h=w,h; s.a=Image.new('L',(w*Z,h*Z),0); s.d=ImageDraw.Draw(s.a)
    def c(s,x,y,r,t): s.d.ellipse([(x-r)*Z,(y-r)*Z,(x+r)*Z,(y+r)*Z],fill=t)
    def arm(s,x,y,ang,L,k0,k1,w0,w1,side=1,tone=92,suck=True,power=1.0):
        P=[]; a=math.radians(ang); n=int(L*2)
        for i in range(n+1):
            u=i/n; P.append((x,y,w0+(w1-w0)*u**.8,a)); a+=math.radians(k0+(k1-k0)*u**power)*.5; x+=math.cos(a)*.5; y+=math.sin(a)*.5
        for x,y,w,a in P: s.c(x,y,w+.9,8)
        for x,y,w,a in P: s.c(x,y,w,int(tone*.55))
        for x,y,w,a in P: s.c(x-side*math.cos(a+math.pi/2)*w*.28,y-side*math.sin(a+math.pi/2)*w*.28,w*.68,tone)
        for x,y,w,a in P: s.c(x-side*math.cos(a+math.pi/2)*w*.62,y-side*math.sin(a+math.pi/2)*w*.62,max(.28,w*.14),min(255,int(tone*1.75)))
        if suck:
            d=0; nxt=3
            for i,(x,y,w,a) in enumerate(P):
                d=i*.5
                if d>=nxt and w>1.1:
                    q=w*.55; X=x+side*math.cos(a+math.pi/2)*q; Y=y+side*math.sin(a+math.pi/2)*q; r=w*.36
                    s.c(X,Y,r,min(255,int(tone*2.1))); s.c(X,Y,r*.5,20); nxt=d+max(1.6,r*2.5)
    def out(s): return s.a.resize((s.w,s.h),Image.LANCZOS)


class Ink(Art):
    def P(s,pts): return [(x*Z,y*Z) for x,y in pts]
    def poly(s,pts,t,edge=None,w=2,hatch=None):
        s.d.polygon(s.P(pts),fill=t)
        if hatch:
            ang,gap,ht,part=hatch; m=Image.new('L',s.a.size,0); ImageDraw.Draw(m).polygon(s.P(pts),fill=255)
            h=Image.new('L',s.a.size,0); hd=ImageDraw.Draw(h); xs=[p[0] for p in pts]; x0,x1=min(xs),max(xs); a=math.radians(ang)
            for k in range(-300,500):
                X=k*gap
                hd.line([((X)*Z,0),((X+math.tan(a)*s.h)*Z,s.h*Z)],fill=255,width=2)
            lim=Image.new('L',s.a.size,0); ImageDraw.Draw(lim).rectangle([(x0+(x1-x0)*part[0])*Z,0,(x0+(x1-x0)*part[1])*Z,s.h*Z],fill=255)
            mm=ImageChops.multiply(ImageChops.multiply(m,h),lim); s.a.paste(ht,(0,0),mm)
        if edge: s.d.line(s.P(pts+[pts[0]]),fill=edge,width=w,joint='curve')
    def ell(s,x,y,rx,ry,t=None,edge=None,w=2): s.d.ellipse([(x-rx)*Z,(y-ry)*Z,(x+rx)*Z,(y+ry)*Z],fill=t,outline=edge,width=w)
    def ln(s,pts,t,w=.6): s.d.line(s.P(pts),fill=t,width=max(1,round(w*Z)),joint='curve')
    def bez(s,a,b,c,d,t,w=.6):
        q=[]
        for i in range(25):
            u=i/24; v=1-u; q.append(tuple(v**3*a[k]+3*v*v*u*b[k]+3*v*u*u*c[k]+u**3*d[k] for k in(0,1)))
        s.ln(q,t,w)
    def limb(s,pts,w0,w1,t,e):
        n=len(pts)-1; Q=[]
        for i in range(n):
            for k in range(20):
                u=k/20; g=(i+u)/n; Q.append((pts[i][0]+(pts[i+1][0]-pts[i][0])*u,pts[i][1]+(pts[i+1][1]-pts[i][1])*u,w0+(w1-w0)*g))
        for x,y,w in Q: s.c(x,y,w+.7,6)
        for x,y,w in Q: s.c(x,y,w,e)
        for x,y,w in Q: s.c(x+.5,y+.6,w-.7,t)
def dwarf():
    A=Ink(128,134); R=random.Random(5)
    # cloak
    A.poly([(66,44),(46,50),(33,60),(25,80),(22,100),(110,100),(106,80),(99,60),(86,50)],34,120,2,(18,2.2,92,(0,.45)))
    for x0,x1 in((40,30),(47,40),(86,94),(93,102)): A.bez((x0,56),(x0,70),(x1,80),(x1,98),100,.5)
    # its folds and weave, on the side in the open
    for x0, x1, x2 in ((84, 87, 87), (89, 94, 95), (94, 101, 103)):
        A.bez((x0, 56), (x0 + 2, 70), (x1, 82), (x2, 100), 135, .9)
    for k in range(13):
        y = 60 + k * 3.1
        for j in range(8):
            x = 80 + j * 3.6 + (k & 1) * 1.8
            if x < 96 + (y - 56) * .27:
                A.ln([(x, y), (x + 1.7, y + 1.5)], 112, .7)
    # fur collar
    for k in range(46):
        q=math.pi*(k/45); x=66-27*math.cos(q); y=56+7*math.sin(q); A.ln([(x,y-3),(x+R.uniform(-2,2),y+R.uniform(3,6))],R.choice((90,130,165)),.7)
    # bare head: skull and ears, lit from the left
    for sg in(-1,1): A.ell(66+sg*14.5,37,2.8,4,112,50,2)
    A.ell(66,31,14,14.5,104); A.ell(66,41,13,11,104)
    A.ell(66,29,13.5,12.5,110)
    A.poly([(66,21.5),(60,24.5),(56,31),(55,36),(77,36),(76,31),(72,24.5)],100)
    for sg in(-1,1):
        for q in range(46):
            k=R.random(); w=R.uniform(-2.5,2.5); A.bez((65+sg*R.uniform(0,2),15.5+k*5),(66+sg*(7+6*(1-k)),12.5+k*8+w),(66+sg*(20-5*k)+w,20+k*8),(66+sg*(21.5-6*k)+w*1.6,52-k*17+w*2),R.choice((70,100,130,160,190,215)),R.uniform(.7,1.1))
        for q in range(6):
            x=66+sg*R.uniform(2,12); y=17+abs(x-66)*.35; A.bez((x,y+2),(x+sg*2,y-2),(x+sg*4,y-3.5),(x+sg*R.uniform(6,9),y-R.uniform(-2,3)),R.choice((120,160)),.7)
    for x0,x1,y1 in((64,58,31),(65,61,33.5),(67,72,30),(63,56,34),(66,64,29)): A.bez((x0,18),(x0-2,22),(x1+2,26),(x1,y1),R.choice((150,190)),.9)
    for y,w in((25.5,7),(28.5,8.5)): A.bez((66-w,y+.8),(66-w/2,y-.4),(66+w/2,y-.4),(66+w,y+.8),70,.6)
    # beard
    for k in range(95):
        u=R.uniform(-1,1); x=66+u*13; y=45-abs(u)*6+R.uniform(0,2); e=66+u*19+R.uniform(-2,2); l=84-abs(u)*17+R.uniform(-4,5)
        A.bez((x,y),(x+u*9,y+12),(e+u*6,l-16),(e-u*9,l),R.choice((70,110,150,190,225)),R.uniform(.5,1.0))
    # two braids with rings
    for sg in(-1,1):
        for k in range(5):
            y=57+k*4.7; x=66+sg*(13-k*.45); A.ell(x-1.2,y,2.7,3.2,150,20,2); A.ell(x+1.2,y+2.4,2.7,3.2,195,20,2)
        bx=66+sg*11; A.poly([(bx-3.3,80),(bx+3.3,80),(bx+2.9,84),(bx-2.9,84)],235,20)
        for q in(-2,0,2): A.ln([(bx+q*.6,84),(bx+q*1.2,88)],180,.8)
    # the war drum, in front of the beard
    dx,dy=66,98
    A.poly([(dx-41,dy),(dx-44,dy+14),(dx-38,dy+34),(dx+38,dy+34),(dx+44,dy+14),(dx+41,dy)],40,None,2,(0,2,76,(0,.3)))
    A.ell(dx,dy+33,38,5,30)
    for k in range(13):
        a=-1+2*k/12; b=-1+2*(k+.5)/12; A.ln([(dx+41*math.sin(a*1.5),dy+3+6*math.cos(a*1.5)),(dx+39*math.sin(b*1.5),dy+27+5*math.cos(b*1.5))],165,.6)
        if k<12: c=-1+2*(k+1)/12; A.ln([(dx+39*math.sin(b*1.5),dy+27+5*math.cos(b*1.5)),(dx+41*math.sin(c*1.5),dy+3+6*math.cos(c*1.5))],120,.6)
    for h,t in((0,10),(5,8)): A.d.arc([(dx-42)*Z,(dy-9+h)*Z,(dx+42)*Z,(dy+9+h)*Z],0,180,fill=190,width=4)
    A.ell(dx,dy,42,8.5,14); A.ell(dx,dy,41,7.6,120,210,3); A.ell(dx+2,dy-.6,33,5.4,140); A.ell(dx,dy,20,3.4,None,100,2)
    # moustache
    for sg in(-1,1):
        for k in range(8): A.bez((66+sg*1,45+k*.5),(66+sg*8,43+k*.6),(66+sg*13,50+k),(66+sg*(18-k*.6),59+k*.8),150+k*12,.8)
    # eyes under heavy brows, and the nose
    for sg in(-1,1):
        A.ell(66+sg*6,37.8,2.9,1.7,16); A.ell(66+sg*5.6,37.7,.95,.95,245)
        A.bez((66+sg*3,40.6),(66+sg*5,41.6),(66+sg*8,41.3),(66+sg*9.5,39.8),74,.6)
        for q in range(8): A.ln([(66+sg*(2+q*1.15),35.9-R.uniform(-.5,.5)-(.9 if 1<q<6 else 0)),(66+sg*(3.9+q*1.3),34.4+q*.2-R.uniform(-1,1.2))],225,.85)
    A.poly([(64.4,35),(67.6,35),(69.2,42.5),(62.8,42.5)],150); A.ell(66,42.8,4,3.3,172,40,2); A.ell(64.8,41.8,1.5,1.2,235)
    # arms and mallets
    A.ln([(27,88),(52,93)],205,1.7); A.ell(54,93.4,5.5,4.2,110,225,2); A.ln([(51,92),(57,91.6)],190,.5)
    A.limb([(36,62),(20,78),(29,88)],8,4.8,52,130); 
    for k in range(5): A.ln([(23+k*1.5,80+k*1.6),(28+k*1.2,77+k*1.6)],165,.6)
    A.ell(29,88,4.2,3.9,150,20,2)
    A.ln([(107,40),(117,15)],205,1.8); A.ell(118,12,6.6,6,110,225,2); A.ell(116,10,2.2,1.8,180)
    A.limb([(95,62),(113,60),(107,40)],8,4.8,52,130)
    for k in range(5): A.ln([(106.5+k*.9,46+k*2),(113+k*.4,45+k*2)],165,.6)
    A.ell(107,40,4.3,4,150,20,2)
    for a in(-60,-95,-130): q=math.radians(a); A.ln([(54+8*math.cos(q),90+6*math.sin(q)),(54+13*math.cos(q),90+11*math.sin(q))],240,.8)
    A.poly([(99,58),(107,57),(108,65),(100,66)],88,20,2)
    for q in range(4): A.ln([(100+q*2.1,56.2),(100.4+q*2.1,58.8)],190,.6); A.ln([(101+q*2.1,64.4),(101.4+q*2.1,67)],190,.6)
    for q in range(3): A.ln([(97.8,59.5+q*2.2),(100.6,59.4+q*2.2)],190,.6)
    for x,y in((23,80),(26,77.6),(30,77),(103.5,46),(108,48),(112.6,46)):
        A.ln([(x,y),(x+R.uniform(-2,2),y+R.uniform(2.5,4.5))],170,.7)
    return A


def emblem(i):
    A=Ink(52,56); H=lambda p=(0,.5),t=110,g=2:(20,g,t,p)
    def drum(cx,cy,rx,ry,h):
        A.poly([(cx-rx,cy),(cx-rx*.94,cy+h),(cx+rx*.94,cy+h),(cx+rx,cy)],38,120,2,(0,2,96,(0,.35))); A.ell(cx,cy+h,rx*.94,ry,38); A.d.arc([(cx-rx*.94)*Z,(cy+h-ry)*Z,(cx+rx*.94)*Z,(cy+h+ry)*Z],0,180,fill=170,width=3)
        n=7
        for k in range(n): 
            a=-1+2*k/n;b=-1+2*(k+.5)/n;c=-1+2*(k+1)/n; f=lambda q,y:(cx+rx*.97*math.sin(q*1.5),y+ry*math.cos(q*1.5)); A.ln([f(a,cy+1),f(b,cy+h-2),f(c,cy+1)],175,.7)
        A.ell(cx,cy,rx,ry,125,230,3)
    if i==0: drum(26,16,21,6,30); A.ln([(4,2),(20,15)],220,1.6); A.ell(21,15,4,3.4,150,235,2)
    if i==1: drum(26,28,21,6,15); A.ln([(3,8),(28,27)],225,1.7); A.ln([(49,8),(24,27)],200,1.7)
    if i in(2,3):
        for cx,cy in(((26,30),) if i==2 else ((17,34),(36,26))):
            r=21 if i==2 else 16; A.ell(cx,cy,r,r,44,220,3); A.ell(cx,cy,r-3,r-3,None,130,2)
            for k in range(12): q=k*math.pi/6; A.ln([(cx+6*math.cos(q),cy+6*math.sin(q)),(cx+(r-4)*math.cos(q),cy+(r-4)*math.sin(q))],100,.6); A.ell(cx+(r-1.5)*math.cos(q),cy+(r-1.5)*math.sin(q),.8,.8,240)
            A.ell(cx,cy,5.5,5.5,120,230,2)
    if i==4:
        A.poly([(6,33),(16,31),(46,31),(46,36),(36,40),(34,46),(40,52),(13,52),(19,46),(18,40)],52,190,2,H()); A.ln([(44,6),(25,24)],200,2); A.poly([(15,18),(25,11),(34,23),(24,31)],100,235,2,H((0,.6),170))
        for a in(-150,-170,-20,-40): q=math.radians(a); A.ln([(25+13*math.cos(q),31+9*math.sin(q)),(25+20*math.cos(q),31+15*math.sin(q))],240,.9)
    if i==5:
        A.poly([(12,10),(7,30),(12,50),(40,50),(45,30),(40,10)],46,180,2,(0,5,105,(0,1))); A.ell(26,10,14,4,90,215,2)
        for y in(18,42): A.bez((9,y),(18,y+5),(34,y+5),(43,y),225,1.6)
    if i==6:
        for sg in(-1,1):
            A.ln([(26-sg*19,52),(26+sg*15,10)],205,1.8); x=26+sg*15; A.poly([(x-sg*6,11),(x+sg*1,4),(x+sg*9,5),(x+sg*10,20),(x+sg*2,21),(x-sg*1,18)],74,230,2,H((0,1),150,1.6))
    if i==7:
        A.poly([(20,8),(15,16),(13,34),(6,44),(46,44),(39,34),(37,16),(32,8)],50,205,2,H((0,.5),130)); A.ell(26,45,20,3.6,70,220,2); A.ell(26,50,3.6,3.4,150,225,2); A.ell(26,6,4,3.4,None,210,3); A.bez((15,28),(20,31),(32,31),(37,28),190,1)
    return A
def march():
    A=Ink(240,30); R=random.Random(8)
    A.ell(206,8,5.5,5.5,210); A.ell(204,7,1.3,1,160)
    for base,ps,t,e in((25,[(0,16),(18,7),(30,14),(52,2),(74,16),(92,8),(108,15),(132,4),(150,13),(168,6),(186,15),(214,10),(240,17)],26,88),):
        A.poly([(0,30)]+ps+[(240,30)],t); A.ln(ps,e+50,.8)
        for j in range(1,len(ps)-1):
            x,y=ps[j]
            if y<11:
                for k in range(6): A.ln([(x+k*1.5,y+k*1.1+.5),(x+k*1.5+3+k*.3,y+k*1.6+6)],e,.5)
    A.poly([(0,30),(0,27),(60,26),(120,27),(180,26),(240,27),(240,30)],8); A.ln([(0,27),(60,26),(120,27),(180,26),(240,27)],120,.6)
    for k in range(7):
        x=34+k*23; st=1 if k%2 else -1
        A.ln([(x-1,23),(x-1-2*st,27.6)],130,1.7); A.ln([(x+1,23),(x+1+2*st,27.6)],130,1.7)
        A.poly([(x-3.6,24.5),(x-3.4,17),(x,15),(x+3.2,17),(x+3.6,24.5)],105,8,2)
        A.poly([(x-3.4,15.5),(x-3.5,8),(x+1.5,11),(x+3.4,15.5)],190,8,2)
        A.poly([(x+.2,14.5),(x+3.8,14.5),(x+4.2,20),(x+2,22.5),(x+.6,18)],250)
        if k in(1,4): A.ell(x-4,19.5,4,4.4,170,8,2); A.ell(x-4,19.5,2.4,2.8,None,80,2)
        else: A.ln([(x+6,8),(x+5.4,27)],165,.6)
        if k==6: A.ell(x+6,6.6,1.8,2.2,255)
    return A


def sink(im):
    """an emblem steps back behind the letters in front of it"""
    for y in range(56):
        for x in range(52):
            k = .5 if 21 < y < 46 and 6 < x < 46 else .45 if y < 17 else .85
            im.putpixel((x, y), int(im.getpixel((x, y)) * k))
    return im


def four(v):
    """a tone 0..255 as one of the synth's four"""
    return int((v >> 4) / 5 + .5)


def tones(t):
    """tones 0..3, four a byte, the first one highest"""
    t = t + [0] * (-len(t) % 4)
    return [t[i] << 6 | t[i + 1] << 4 | t[i + 2] << 2 | t[i + 3] for i in range(0, len(t), 4)]


def pack(im):
    """each row: its first pixel that isn't clear, how many follow, and their tones"""
    out = []
    for y in range(im.height):
        r = [four(im.getpixel((x, y))) for x in range(im.width)]
        on = [x for x, v in enumerate(r) if v]
        if not on:
            out += [0, 0]
            continue
        r = r[on[0]:on[-1] + 1]
        out += [on[0], len(r)] + tones(r)
    return out


def c_bytes(name, data):
    rows = [", ".join(map(str, data[i:i + 32])) for i in range(0, len(data), 32)]
    return f"static const uint8_t {name}[{len(data)}] = {{\n    " + ",\n    ".join(rows) + "};\n"


def font(path, size, first, last, base, gain):
    """glyphs first..last: [(offset, x, y, w, h, advance)], and their tones"""
    f, glyphs, data = ImageFont.truetype(str(path), size), [], []
    for c in range(first, last + 1):
        im = Image.new("L", (48, 48), 0)
        ImageDraw.Draw(im).text((8, base), chr(c), font=f, fill=255, anchor="ls")
        im = im.point(lambda v: min(255, int(v * gain)))
        b = im.point(four).getbbox() or (8, 0, 8, 0)
        px = [four(im.getpixel((x, y))) for y in range(b[1], b[3]) for x in range(b[0], b[2])]
        glyphs.append((len(data), b[0] - 8, b[1], b[2] - b[0], b[3] - b[1], round(f.getlength(chr(c)))))
        data += tones(px)
    return glyphs, data


def look(ttf):
    """the pages' copy: the pictures finer, white with their tones as the alpha (so a page colors them), and the font"""
    from fontTools.subset import Options, Subsetter
    from fontTools.ttLib import TTFont
    css = ["/* THUMPKIN's pictures and font, made by art.py. The font is made from MedievalSharp, Copyright (C) 2011 wmk69, OFL-1.1 */"]
    f, o = TTFont(ttf), Options()
    o.flavor = "woff2"
    sub = Subsetter(o)
    sub.populate(unicodes=[*range(32, 127), 0xFC])
    sub.subset(f)
    for n in f["name"].names:
        if n.nameID in (1, 3, 4, 6, 16):
            n.string = "ThumpkinHand" if n.nameID == 6 else "Thumpkin Hand"
    b = io.BytesIO()
    f.flavor = "woff2"
    f.save(b)
    css.append('@font-face { font-family:"Thumpkin Hand"; src:url(data:font/woff2;base64,' + base64.b64encode(b.getvalue()).decode() + ') format("woff2"); }')
    css.append(":root {")
    for name, a, k in [("dwarf", dwarf(), 4), ("march", march(), 4)] + [(f"e{i}", emblem(i), 3) for i in range(8)]:
        t = a.a.resize((a.w * k, a.h * k), Image.LANCZOS).point(lambda v: v // 16 * 17)
        im, b = Image.merge("LA", (Image.new("L", t.size, 255), t)), io.BytesIO()
        im.save(b, "PNG", optimize=True)
        css.append(f"  --{name}:url(data:image/png;base64,{base64.b64encode(b.getvalue()).decode()});")
    (Path(__file__).resolve().parent / "kitmaker/look.css").write_text("\n".join(css) + "\n}\n")


def main():
    ttf = sys.argv[1]
    o = ["/* SPDX-License-Identifier: GPL-3.0-only */", "/* THUMPKIN's pictures and fonts: made by art.py, which says how. The fonts (TH_S, TH_L) are under OFL-1.1, from",
         " * MedievalSharp, Copyright (C) 2011 wmk69 (LICENSES/OFL-1.1-MedievalSharp.txt) */", "#ifndef ART_H", "#define ART_H", "#include <stdint.h>"]
    o.append("typedef struct { uint16_t at; int8_t x, y; uint8_t w, h, adv; } glyph_t;")
    pics = [("ART_DWARF", dwarf().out().crop((0, 0, 128, 128))), ("ART_MARCH", march().out().crop((0, 0, 240, 28)))]
    pics += [(f"ART_EMBLEM{i}", sink(emblem(i).out())) for i in range(8)]
    total = 0
    for name, im in pics:
        d = pack(im)
        total += len(d)
        o.append(c_bytes(name, d))
    o.append("static const uint8_t *const ART_EMBLEM[8] = {" + ", ".join(f"ART_EMBLEM{i}" for i in range(8)) + "};")
    for name, size, last, base, gain in (("TH_S", 13, 126, 12, 1.5), ("TH_L", 26, 95, 25, 1.25)):
        g, d = font(ttf, size, 32, last, base, gain)
        total += len(d) + 8 * len(g)
        o.append(f"static const glyph_t {name}_G[{len(g)}] = {{" + ", ".join("{%d, %d, %d, %d, %d, %d}" % q for q in g) + "};")
        o.append(c_bytes(name, d))
    o.append("#endif")
    (Path(__file__).resolve().parent / "art.h").write_text("\n".join(o) + "\n")
    look(ttf)
    print(total, "B")


if __name__ == "__main__":
    main()
