#!/usr/bin/env python3
"""Coconut game: render palette, Herbie/worm/nut bobs, digit strip and background to PNGs (converted/images/coconut/preview_*.png)."""
import os, numpy as np
from PIL import Image
root=os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
A=f'{root}/converted/disk/Crack'; O=f'{root}/converted/images/coconut'; os.makedirs(O,exist_ok=True)
cm=[0x000,0xEBA,0xDA9,0xC98,0xB87,0xA76,0x965,0x854,0x754,0x643,0x532,0x421,0x321,0x8C8,0x6A6,0x484,
    0x373,0x252,0x333,0x444,0x555,0x666,0x777,0x999,0xBBB,0xDDD,0xC79,0x0DD,0xBEF,0x8EF,0x7DF,0x0DF]
pal=[((c>>8)&15)*17,((c>>4)&15)*17,(c&15)*17] if False else None
P=np.array([[((c>>8)&15)*17,((c>>4)&15)*17,(c&15)*17] for c in cm],np.uint8)
def planar(data,w,h,planes,off=0,stride=None):
    wb=w//8; out=np.zeros((h,w),np.uint8)
    for p in range(planes):
        for y in range(h):
            row=np.frombuffer(data[off+p*wb*h+y*wb:off+p*wb*h+(y+1)*wb],np.uint8)
            out[y]|=(np.unpackbits(row)<<p).astype(np.uint8)
    return out
# background 320x256, 5 planes (not interleaved: plane after plane, 10240 bytes each?)
g=open(f'{A}/CCNGfx.dec','rb').read(); print('gfx',len(g))
bg=planar(g,320,256,5)
Image.fromarray(P[bg]).save(f'{O}/preview_background.png')
# bobs
b=open(f'{A}/CCNBobs.dec','rb').read(); print('bobs',len(b))
def bob(off,w,h,size):
    wb=w//8; pl=wb*h; img=np.zeros((h,w),np.uint8)
    for p in range(5):
        for y in range(h):
            img[y]|=(np.unpackbits(np.frombuffer(b[off+p*pl+y*wb:off+p*pl+(y+1)*wb],np.uint8))<<p).astype(np.uint8)
    m=np.unpackbits(np.frombuffer(b[off+5*pl:off+6*pl],np.uint8)).reshape(h,w)   # mask plane at 5*plane
    return img,m
l1,l2,l3=4788,1680,384
sheet=Image.new('RGB',(112*7+8*6,57*4+6*3),(40,0,40))
for i in range(26):
    img,m=bob(i*l1,112,57,l1); rgb=P[img]; rgb[m==0]=(40,0,40)
    sheet.paste(Image.fromarray(rgb),((i%7)*120,(i//7)*63))
sheet.save(f'{O}/preview_herbie.png')
ws=Image.new('RGB',(80*7+6*6,28),(40,0,40))
for i in range(7):
    img,m=bob(26*l1+i*l2,80,28,l2); rgb=P[img]; rgb[m==0]=(40,0,40); ws.paste(Image.fromarray(rgb),(i*86,0))
ws.save(f'{O}/preview_worm.png')
img,m=bob(26*l1+7*l2,32,16,l3); rgb=P[img]; rgb[m==0]=(40,0,40); Image.fromarray(rgb).resize((128,64),Image.NEAREST).save(f'{O}/preview_nut.png')
# digits: 512 bytes = 256 lines x 16 px, 1 plane
d=open(f'{A}/CCNDigits.raw','rb').read(); bits=np.unpackbits(np.frombuffer(d,np.uint8)).reshape(256,16)
Image.fromarray((255-bits*255).astype(np.uint8)).save(f'{O}/preview_digits.png')
