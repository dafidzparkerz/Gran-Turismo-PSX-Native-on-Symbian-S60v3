#!/usr/bin/env python3
"""art.py: icon and launcher pictures, drawn here from scratch (nothing from the game): a road at dusk and a chequered flag"""
import os, struct, math, random
from PIL import Image, ImageDraw, ImageFilter
R=os.path.join(os.path.dirname(os.path.abspath(__file__)),'..'); D=R+'/symbian/data/'; S=4
def save565(im,name):
    w,h=im.size; p=[[float(v) for v in c] for c in im.getdata()]; out=bytearray()
    for y in range(h):
        for x in range(w):
            c=p[y*w+x]; q=[]
            for k,n in enumerate((31,63,31)):
                v=max(0,min(255,c[k])); i=int(v*n/255+.5); q.append(i); e=v-i*255/n
                for dx,dy,f in ((1,0,7/16),(-1,1,3/16),(0,1,5/16),(1,1,1/16)):
                    if 0<=x+dx<w and y+dy<h: p[(y+dy)*w+x+dx][k]+=e*f
            out+=struct.pack('<H',q[0]<<11|q[1]<<5|q[2])
    open(D+name,'wb').write(out)
def mix(a,b,t): return tuple(int(a[i]+(b[i]-a[i])*t) for i in range(3))
def scene():
    W,H=320*S,240*S; im=Image.new('RGB',(W,H)); d=ImageDraw.Draw(im); hz=int(H*.52)
    for y in range(hz): d.line((0,y,W,y),fill=mix((12,16,52),(236,110,48),(y/hz)**1.8))
    glow=Image.new('L',(W,H)); ImageDraw.Draw(glow).ellipse((W*.12,hz-H*.16,W*.42,hz+H*.16),fill=255); im.paste((255,214,140),(0,0),glow.filter(ImageFilter.GaussianBlur(18*S))); d=ImageDraw.Draw(im)
    random.seed(4); pts=[(0,hz)]; 
    for i in range(41): x=W*i/40; pts.append((x,hz-H*(.05+.045*math.sin(i*.55)+.03*math.sin(i*1.7+1))))
    d.polygon(pts+[(W,hz)],fill=(24,20,46))
    for y in range(hz,H): d.line((0,y,W,y),fill=mix((22,24,34),(10,16,14),(y-hz)/(H-hz)))
    def cx(t): return W*(.27+.10*(1-t)**2)
    for y in range(hz,H):
        t=(y-hz+1)/(H-hz); c=cx(t); w=W*(.012+.43*t); z=1/t; k=int(z*2.2+.3)%2
        d.line((c-w*1.12,y,c+w*1.12,y),fill=(214,40,34) if k else (232,232,232)); d.line((c-w,y,c+w,y),fill=mix((52,46,60),(38,38,46),t))
        if int(z*1.1+.2)%2: d.line((c-w*.03,y,c+w*.03,y),fill=(240,226,190))
    return im
def flag(sz,n=6,m=5):                                        # waving, premultiplied by nothing: returns picture and mask
    W=H=sz*S; im=Image.new('RGB',(W,H)); a=Image.new('L',(W,H)); p=im.load(); q=a.load(); x0,x1,y0,y1=W*.16,W*.97,H*.10,H*.68
    for y in range(H):
        for x in range(W):
            if x<x0 or x>x1: continue
            u=(x-x0)/(x1-x0); wv=math.sin(u*6.6)*H*.045*(.3+u); v=(y-y0-wv-u*H*.05)/(y1-y0)
            if 0<=v<1: l=.80+.20*math.cos(u*6.6+.6); c=(238,238,242) if (int(u*n)+int(v*m))%2 else (26,26,34); p[x,y]=tuple(int(k*l) for k in c); q[x,y]=255
    d=ImageDraw.Draw(im); e=ImageDraw.Draw(a); r=(W*.09,H*.05,W*.16,H*.97); d.rounded_rectangle(r,W*.03,fill=(206,150,60)); e.rounded_rectangle(r,W*.03,fill=255); return im.resize((sz,sz),Image.LANCZOS),a.resize((sz,sz),Image.LANCZOS)
def shade(im,f):
    p=im.copy(); q=p.load(); W,H=p.size
    for y in range(H):
        for x in range(W): k=f(x/W,y/H); q[x,y]=tuple(int(v*k) for v in q[x,y])
    return p
bg=scene().resize((320,240),Image.LANCZOS); b0=shade(bg,lambda x,y:1-.86*max(0,min(1,(x-.42)/.12))); f,m=flag(104); b0.paste(f,(12,10),m); save565(b0,'ui0.bin')
b1=shade(bg.filter(ImageFilter.GaussianBlur(3)),lambda x,y:.42); ov=Image.new('L',b1.size); ImageDraw.Draw(ov).rounded_rectangle((6,36,313,215),5,fill=175); b1.paste((10,12,24),(0,0),ov); d=ImageDraw.Draw(b1); d.rounded_rectangle((6,36,313,215),5,outline=(150,60,50)); d.line((8,31,200,31),fill=(255,190,40)); save565(b1,'ui1.bin')
f,m=flag(68); 
fb=Image.new('RGB',(68,68),(120,120,126)); fb.paste(f,(0,0),m.point(lambda v:255 if v>8 else 0)); fb.save(D+'icon.bmp'); m.save(D+'icon_mask.bmp')
pv=Image.new('RGB',(780,240),(40,60,90)); pv.paste(b0,(0,0)); pv.paste(b1,(320,0)); pv.paste(fb.resize((136,136),0),(642,50),m.resize((136,136),0)); pv.save(R+'/build/art.png')
