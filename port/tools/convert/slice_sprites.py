#!/usr/bin/env python3
"""Render the hardware-sprite data of game.s (+ amiga/source/Sprites.i) to PNG.
Sprite line = 2 words (DATA A, DATA B); colour index = A + 2*B, 0 = transparent. 16 px wide."""
import re, os, numpy as np
from PIL import Image
root=os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
out=f'{root}/converted/images/sprites'; os.makedirs(out,exist_ok=True)
def parse(path):
    labs={}; cur=None
    for line in open(path,encoding='latin-1'):
        line=line.split(';')[0].rstrip()
        m=re.match(r'^([A-Za-z0-9_]+):\s*(.*)$',line)
        if m: cur=m.group(1); labs[cur]=[]; line=m.group(2)
        m=re.match(r'^\s*dc\.w\s+(.*)$',line,re.I)
        if m and cur:
            for t in m.group(1).split(','):
                t=t.strip()
                if re.fullmatch(r'\$[0-9a-fA-F]+',t): labs[cur].append(int(t[1:],16))
                elif re.fullmatch(r'\d+',t): labs[cur].append(int(t))
                else: labs[cur]=None; cur=None; break
        elif line.strip() and not m and cur and not re.match(r'^\s*dc\.',line,re.I): cur=None
    return {k:v for k,v in labs.items() if v}
L=parse(f'{root}/amiga/source/game.s'); L.update(parse(f'{root}/amiga/source/Sprites.i'))
def rgb4(v): return tuple(((v>>s)&15)*17 for s in (8,4,0))
def render(words,pal,name):
    rows=[(words[i],words[i+1]) for i in range(0,len(words)-1,2)]
    a=np.zeros((len(rows),16,4),np.uint8)
    for y,(A,B) in enumerate(rows):
        for x in range(16):
            c=((A>>(15-x))&1)|(((B>>(15-x))&1)<<1)
            if c: a[y,x,:3]=pal[c]; a[y,x,3]=255
    Image.fromarray(a,'RGBA').save(f'{out}/{name}.png'); return len(rows)
P=lambda *c:(None,)+tuple(rgb4(v) for v in c)
ball=P(0xddd,0xaaa,0x113)             # sprites 0/1, colours 17-19
bonus=P(0xa71,0xd93,0xfff)            # sprites 6/7, colours 29-31
enem=lambda c1,c2:P(c1,c2,0x640)      # sprites 2/3, colours 21-23 (set per enemy by DoLoch, 23 fixed)
info=[]
def go(lab,pal,name,skip_hdr=False):
    w=L[lab]; w=w[2:] if skip_hdr else w
    n=render(w,pal,name); info.append((name,lab,n))
go('sprite1',ball,'ball_1',True); go('sprite2',ball,'ball_2',True)
go('shoot1',bonus,'shot',True)
go('fspr3',enem(0x310,0x850),'bomb',True)
for i,lab in enumerate(['fspr1']+[f'fs{k}' for k in range(2,12)]): go(lab,bonus,f'bonus_{i:02d}',True)
groups=[('Blatt',6,(0xc97,0xfca)),('CRACK',29,(0xccc,0x888)),('LANZE',1,(0xccc,0xc97)),('GKUGEL',1,(0xfca,0xc97)),
        ('Rotate',10,(0xa00,0xf00)),('MAN',2,(0x777,0xc97))]
for g,n,(c1,c2) in groups:
    for k in range(1,n+1): go(f'{g}{k}',enem(c1,c2),f'enemy_{g.lower()}_{k:02d}')
go('Kugel',enem(0xccc,0x888),'enemy_kugel')
for i in info: print(*i)
