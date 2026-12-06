#!/usr/bin/env python3
"""Build port/assets/intro1/ from the decoded Intro1 assets + data tables in amiga/source/intro1.S."""
import sys,os,re,io,json
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from assetlib import Assets
from PIL import Image
def png(img):
    b=io.BytesIO();img.save(b,'PNG',optimize=True);return b.getvalue()
src=open('amiga/source/intro1.S',encoding='latin-1').read().replace('\r','')
def hexw(s):return [int(x.lstrip('$'),16) for x in re.findall(r'\$[0-9A-Fa-f]+',s)]
# --- tables from source
o1=[hexw(l) for l in re.search(r'^o1:(.*?)\n\n',src,re.S|re.M).group(1).replace('dc.w','').replace('\t','').strip().split('\n')]
o1=[ [int(x,16) for x in re.findall(r'\$?([0-9a-fA-F]{3})',l)] for l in re.search(r'^o1:(.*?)\n\n',src,re.S|re.M).group(1).split('\n') if 'dc.w' in l or l.strip().startswith('$')]
c5=[[int(x,16) for x in re.findall(r'\$([0-9a-fA-F]{3})',l)] for l in re.search(r'^c5:(.*?)Starlist',src,re.S|re.M).group(1).split('\n') if 'dc.w' in l]
star=[tuple(map(int,re.findall(r'\d+',l))) for l in re.search(r'^Starlist:(.*?)StList',src,re.S|re.M).group(1).split('\n') if 'dc.w' in l][:-1]
stern=[]
for i in range(8):
    blk=re.search(rf'^stern{i}:(.*?)(?=^stern{i+1}:|^\S)',src,re.S|re.M|re.I)
    words=[int(x,16) for x in re.findall(r'\$([0-9A-Fa-f]{4})',blk.group(1))]
    stern.append([words[k] for k in range(0,50,2)])   # plane A word per line (A==B in all tables)
print('o1 rows',len(o1),'c5 rows',len(c5),'stars',len(star),'stern',[len(s) for s in stern])
# --- images (index-coded)
def c(v):return ((v>>8&15)*17,(v>>4&15)*17,(v&15)*17)
d=open('converted/disk/Crack/Intro1_Gfx.dec','rb').read()
page=Image.new('RGB',(512,230));px=page.load()
for y in range(230):
    for x in range(512):
        v=0
        for p in range(5): v|=((d[p*64*230+y*64+x//8]>>(7-x%8))&1)<<p
        px[x,y]=(v,v,v)
b=open('converted/disk/Crack/Intro1_Bobs.dec','rb').read()
def bob(buf,w,h):
    wb=w//8;pl=wb*h;im=Image.new('RGBA',(w,h));q=im.load()
    for y in range(h):
        for x in range(w):
            v=0
            for p in range(5):v|=((buf[p*pl+y*wb+x//8]>>(7-x%8))&1)<<p
            m=(buf[5*pl+y*wb+x//8]>>(7-x%8))&1
            q[x,y]=(v,v,v,255) if m else (0,0,0,0)
    return im
logo=bob(b[:6600],176,50)
sheet=Image.new('RGBA',(96*16,72))
for i in range(16): sheet.paste(bob(b[6600+i*5184:6600+(i+1)*5184],96,72),(i*96,0))
P=Assets('intro1')
P.png('page',png(page),'page.png'); P.png('herby',png(sheet),'herby_sheet.png'); P.png('logo',png(logo),'logo.png')
P.json('tables',dict(o1=o1,c5=c5,stars=star,stern=stern),'tables.json')
# for the C core's intro 1 renderer (port/core/cg_intro1_render.c), not in the manifest: 0 the tables (big-endian words:
# o1 15 x 8, c5 10 x 3, star count + stars x 3, stern 8 x 25; the Amiga block's layout), 1 the page 512 x 230, 2 Herby's
# sheet 1536 x 72, 3 the logo 176 x 50; pixels = colour index + 0x80 where the bob is drawn (mask)
import struct
from assetlib import cgfx
w16=lambda vs: b''.join(struct.pack('>H',v&0xffff) for v in vs)
tab=w16(v for r in o1 for v in r)+w16(v for r in c5 for v in r)+w16([len(star)])+w16(v for r in star for v in r)+w16(v for r in stern for v in r)
def masked(im):
    d=im.tobytes()   # RGBA
    return bytes((d[i]|0x80) if d[i+3]>127 else d[i] for i in range(0,len(d),4))
P._w('bin','intro1.bin',cgfx([tab,page.tobytes()[0::3],masked(sheet),masked(logo)]))
print('written',P.write())
