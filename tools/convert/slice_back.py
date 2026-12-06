#!/usr/bin/env python3
"""Slice amiga/data/Gfx/Back (5 planes x 8000 bytes, 320x200) into named sprite PNGs (build/previews/back, for viewing).
Offsets derived from game.s blit code (DrawBlock, DrawFlash, DrawLive, DrawSchlaeger, Explosion, ...).
Colours: the 32-colour palette appended to amiga/data/Gfx/Rahmen (the 1995 frame), as for the disk previews."""
import numpy as np, sys, os
from PIL import Image
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from amiga_data import load
root=os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
raw=load('Gfx/Back')
W,H=320,200
planes=[np.unpackbits(np.frombuffer(raw[i*8000:(i+1)*8000],np.uint8)).reshape(H,W) for i in range(5)]
idx=sum(planes[i].astype(np.uint8)<<i for i in range(5))
# palette: $0RGB words after the 5 planes of the 1995 Rahmen file -> 8-bit RGB
pw=load('Gfx/Rahmen')[40000:40064]
pal={i:tuple(((int.from_bytes(pw[2*i:2*i+2],'big')>>s)&15)*17 for s in (8,4,0)) for i in range(32)}
out=f'{root}/build/previews/back'; os.makedirs(out,exist_ok=True)
def rgb(x,y,w,h):
    a=np.zeros((h,w,3),np.uint8)
    for yy in range(h):
        for xx in range(w): a[yy,xx]=pal[int(idx[y+yy,x+xx])]
    return a
def save(name,x,y,w,h,mask=None):
    """mask=(mx,my) -> cookie cut with plane-0 mask taken from that position"""
    a=rgb(x,y,w,h)
    al=np.full((h,w),255,np.uint8)
    if mask:
        mx,my=mask; al=(planes[0][my:my+h,mx:mx+w]*255).astype(np.uint8)
    Image.fromarray(np.dstack([a,al]),'RGBA').save(f'{out}/{name}.png')
# bricks: type n at x=16n,y=0, 16x8 (type 0 = empty)
for n in range(1,10): save(f'brick_{n}',16*n,0,16,8)
# hit/flash frames: x=176+16n (DrawFlash), type n
for n in range(1,9): save(f'flash_{n}',176+16*n,0,16,8)
save('live_icon',160,0,16,8,mask=(176,0))
# paddles: size s=0..5, x=48s, y=26, 48x8; mask at y=34; shadow = plane0 at y=16
for s in range(6):
    save(f'paddle_{s}',48*s,26,48,8,mask=(48*s,34))
    save(f'paddle_mask_{s}',48*s,34,48,8)
    save(f'paddle_shadow_{s}',48*s,16,48,8,mask=(48*s,16))
# laser cannon end pieces (1692/1700 -> x=96 / x=160, y=42, 32x16)
save('laser_left',96,42,32,16); save('laser_right',160,42,32,16)
# explosion: expltable offsets (bytes) -> frame, mask 72 rows below
tab=[2280,2286,2292,2298,2304,3240,3246,3252,3258,3264,4200,4206,4212,4218,4224]
for i,o in enumerate(tab):
    y,xb=divmod(o,40); save(f'explosion_{i:02d}',xb*8,y,48,16,mask=(xb*8,y+72))
# gate/'Loch' animation: x=272,y=42+8n, 24x? (LochCnt 0..10, 3 words wide)
for n in range(11): save(f'loch_{n:02d}',272,42+8*n,48,8)
# second brick row (y=8): green bricks with white arrows moving outward (not referenced by the blit code read so far)
for n in range(0,8): save(f'brickanim_{n}',16*n,8,16,8)
# drops that fall in the openings at the bottom left/right of the playfield (MakeBlitz): scrolling texture + masks
save('drop_tex_right',304,131,16,47); save('drop_tex_left',288,131,16,47)
save('drop_mask_right',16,43,16,16); save('drop_mask_left',0,43,16,16)
