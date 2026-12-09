#!/usr/bin/env python3
"""Build port/assets/coconut/: the Coconut game (CCNut / CCNInt of amiga/source/game.s).
Assets (amiga/data/Gfx): background (CCNGfx, 5 planes 320x256), bobs (CCNBobs: 26 Herbie frames 112x57, 7 worm frames 80x28,
nut 32x16; 5 colour planes + 1 mask plane per bob), digit strip (CCNDigits), palette ColorMap2 and the tables HupfTab2 /
AnimSeq22 / MovePrg22 of game.s (converted/tables/coconut.json)."""
import os, sys, re, io, json
import numpy as np
from PIL import Image
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from assetlib import Assets, amiga_load
root=os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CT=json.load(open(f'{root}/converted/tables/coconut.json'))   # tools/convert/extract_tables.py
P=Assets('coconut')
P.json('tables',{'hupf':CT['hupf'],'anim':CT['anim'],'move':CT['move'],'palette':CT['palette']})
def planar(d,w,h,off=0):
    wb=w//8; pl=wb*h; img=np.zeros((h,w),np.uint8)
    for p in range(5):
        for y in range(h): img[y]|=(np.unpackbits(np.frombuffer(d[off+p*pl+y*wb:off+p*pl+(y+1)*wb],np.uint8))<<p).astype(np.uint8)
    m=np.unpackbits(np.frombuffer(d[off+5*pl:off+6*pl],np.uint8)).reshape(h,w) if len(d)>=off+6*pl else None
    return img,m
def png(a):
    b=io.BytesIO(); Image.fromarray(a,'L').save(b,'PNG',optimize=True); return b.getvalue()
g=amiga_load('Gfx/CCNGfx'); assert len(g)==51200
bg=np.zeros((256,320),np.uint8)
for p in range(5):
    for y in range(256): bg[y]|=(np.unpackbits(np.frombuffer(g[p*10240+y*40:p*10240+(y+1)*40],np.uint8))<<p).astype(np.uint8)
P.png('bg',png(bg),'background_index.png')                     # value = colour index 0..31
b=amiga_load('Gfx/CCNBobs'); l1,l2,l3=4788,1680,384
def bobimg(off,w,h):
    wb=w//8; pl=wb*h; img=np.zeros((h,w),np.uint8)
    for p in range(5):
        for y in range(h): img[y]|=(np.unpackbits(np.frombuffer(b[off+p*pl+y*wb:off+p*pl+(y+1)*wb],np.uint8))<<p).astype(np.uint8)
    m=np.unpackbits(np.frombuffer(b[off+5*pl:off+6*pl],np.uint8)).reshape(h,w)
    img[m==0]=255; return img
P.png('herbie',png(np.vstack([bobimg(i*l1,112,57) for i in range(26)])),'herbie_index.png')    # 26 frames, 112x57
P.png('worm',png(np.vstack([bobimg(26*l1+i*l2,80,28) for i in range(7)])),'worm_index.png')        # 7 frames, 80x28
nut=bobimg(26*l1+7*l2,32,16); P.png('nut',png(np.vstack([nut,np.full((16,32),255,np.uint8)])),'nut_index.png')   # image 33 = coconut, 34 = blank (Nut2+l3 is cleared)
P.bin('digits',amiga_load('Gfx/CCNDigits'),'digits.bin')          # 256 lines x 16 px, 1 plane: strip of digit blocks (16 lines each)
# for the C core's coconut renderer (port/core/cg_coconut_render.c), not in the manifest: 0 hupf, 1 anim, 2 move,
# 3 palette (big-endian words), 4 the digit strip, 5 background 320 x 256, 6 Herby 26 x 112 x 57, 7 snake 7 x 80 x 28,
# 8 coconut + blank 2 x 32 x 16 (255 = transparent), 9 the game font (pause text)
import struct, json
from assetlib import cgfx
w16=lambda vs: b''.join(struct.pack('>H',v&0xffff) for v in vs)
tb=json.load(open(f'{root}/port/assets/coconut/data/tables.json'))
herb=np.vstack([bobimg(i*l1,112,57) for i in range(26)]); worm=np.vstack([bobimg(26*l1+i*l2,80,28) for i in range(7)])
P._w('bin','coconut.bin',cgfx([w16(tb['hupf']),w16(tb['anim']),w16(tb['mov'] if 'mov' in tb else tb['move']),w16(tb['palette']),
    amiga_load('Gfx/CCNDigits'),bg.tobytes(),herb.tobytes(),worm.tobytes(),np.vstack([nut,np.full((16,32),255,np.uint8)]).tobytes(),
    open(f'{root}/port/assets/common/bin/font.bin','rb').read()]))
print(P.write())
