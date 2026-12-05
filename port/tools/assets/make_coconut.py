#!/usr/bin/env python3
"""Build port/assets/coconut/: the Coconut game (CCNut / CCNInt of amiga/source/game.s).
Assets: background (CCNGfx.dec, 5 planes 320x256), bobs (CCNBobs.dec: 26 Herbie frames 112x57, 7 worm frames 80x28, nut 32x16;
5 colour planes + 1 mask plane per bob), digit strip (CCNDigits.raw), palette ColorMap2 and the tables HupfTab2 / AnimSeq22 / MovePrg22 parsed from game.s."""
import os, sys, re, io
import numpy as np
from PIL import Image
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from assetlib import Assets
root=os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
A=f'{root}/converted/disk/Crack'
src=open(f'{root}/amiga/source/game.s',encoding='latin-1').read().split('\n')
def table(label):
    """numbers of the consecutive 'dc.w' lines starting at <label>: up to and including the first -1"""
    i=next(n for n,l in enumerate(src) if l.startswith(label+':')); vals=[]
    for l in src[i:]:
        m=re.search(r'dc\.w\s+([^;]*)',l)
        if not m: break
        vals+=[int(v) for v in m.group(1).replace('\t',' ').split(',') if v.strip()]
        if vals and vals[-1]==-1: break
    return vals
i=next(n for n,l in enumerate(src) if l.startswith('ColorMap2:'))
words=[]
for l in src[i:i+4]:
    for v in re.findall(r'\$([0-9A-Fa-f]{8})',l.split('dc.L')[-1] if 'dc.L' in l else l): words+=[int(v[:4],16),int(v[4:],16)]
assert len(words)==32,words
P=Assets('coconut')
P.json('tables',{'hupf':table('HupfTab2'),'anim':table('AnimSeq22'),'move':table('MovePrg22'),'palette':words})
def planar(d,w,h,off=0):
    wb=w//8; pl=wb*h; img=np.zeros((h,w),np.uint8)
    for p in range(5):
        for y in range(h): img[y]|=(np.unpackbits(np.frombuffer(d[off+p*pl+y*wb:off+p*pl+(y+1)*wb],np.uint8))<<p).astype(np.uint8)
    m=np.unpackbits(np.frombuffer(d[off+5*pl:off+6*pl],np.uint8)).reshape(h,w) if len(d)>=off+6*pl else None
    return img,m
def png(a):
    b=io.BytesIO(); Image.fromarray(a,'L').save(b,'PNG',optimize=True); return b.getvalue()
g=open(f'{A}/CCNGfx.dec','rb').read(); assert len(g)==51200
bg=np.zeros((256,320),np.uint8)
for p in range(5):
    for y in range(256): bg[y]|=(np.unpackbits(np.frombuffer(g[p*10240+y*40:p*10240+(y+1)*40],np.uint8))<<p).astype(np.uint8)
P.png('bg',png(bg),'background_index.png')                     # value = colour index 0..31
b=open(f'{A}/CCNBobs.dec','rb').read(); l1,l2,l3=4788,1680,384
def bobimg(off,w,h):
    wb=w//8; pl=wb*h; img=np.zeros((h,w),np.uint8)
    for p in range(5):
        for y in range(h): img[y]|=(np.unpackbits(np.frombuffer(b[off+p*pl+y*wb:off+p*pl+(y+1)*wb],np.uint8))<<p).astype(np.uint8)
    m=np.unpackbits(np.frombuffer(b[off+5*pl:off+6*pl],np.uint8)).reshape(h,w)
    img[m==0]=255; return img
P.png('herbie',png(np.vstack([bobimg(i*l1,112,57) for i in range(26)])),'herbie_index.png')    # 26 frames, 112x57
P.png('worm',png(np.vstack([bobimg(26*l1+i*l2,80,28) for i in range(7)])),'worm_index.png')        # 7 frames, 80x28
nut=bobimg(26*l1+7*l2,32,16); P.png('nut',png(np.vstack([nut,np.full((16,32),255,np.uint8)])),'nut_index.png')   # image 33 = coconut, 34 = blank (Nut2+l3 is cleared)
P.bin('digits',open(f'{A}/CCNDigits.raw','rb').read(),'digits.bin')          # 256 lines x 16 px, 1 plane: strip of digit blocks (16 lines each)
# for the C core's coconut renderer (port/core/cg_coconut_render.c), not in the manifest: 0 hupf, 1 anim, 2 move,
# 3 palette (big-endian words), 4 the digit strip, 5 background 320 x 256, 6 Herby 26 x 112 x 57, 7 snake 7 x 80 x 28,
# 8 coconut + blank 2 x 32 x 16 (255 = transparent), 9 the game font (pause text)
import struct, json
from assetlib import cgfx
w16=lambda vs: b''.join(struct.pack('>H',v&0xffff) for v in vs)
tb=json.load(open(f'{root}/port/assets/coconut/data/tables.json'))
herb=np.vstack([bobimg(i*l1,112,57) for i in range(26)]); worm=np.vstack([bobimg(26*l1+i*l2,80,28) for i in range(7)])
P._w('bin','coconut.bin',cgfx([w16(tb['hupf']),w16(tb['anim']),w16(tb['mov'] if 'mov' in tb else tb['move']),w16(tb['palette']),
    open(f'{A}/CCNDigits.raw','rb').read(),bg.tobytes(),herb.tobytes(),worm.tobytes(),np.vstack([nut,np.full((16,32),255,np.uint8)]).tobytes(),
    open(f'{root}/port/assets/common/bin/font.bin','rb').read()]))
print(P.write())
