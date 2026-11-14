#!/usr/bin/env python3
"""Hall of fame screen (game.s: DoHiScore / ListScore / WritePic / CopyToPic).
Reads adf_extract/Crack/{HiPic.dec,Hiscore.raw}, parses copperl5 and writes assets/game/hiscore/{hiscore_data.json,hi_index.png,hiscore_preview.png}.
usage: render_hiscore.py [scroll_rows]  (preview only)"""
import re, os, sys, json, struct, numpy as np
from PIL import Image
root=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
A=f'{root}/adf_extract/Crack'; out=f'{root}/assets/game/hiscore'; os.makedirs(out,exist_ok=True)
hp=open(f'{A}/HiPic.dec','rb').read()            # mask 22x160 | 5 planes 200x40 | palette 32 words
mask=hp[:3520]; planes=[np.frombuffer(hp[3520+i*8000:3520+(i+1)*8000],np.uint8).reshape(200,40) for i in range(5)]
pal=[int.from_bytes(hp[43520+2*i:43522+2*i],'big') for i in range(32)]
idx=np.zeros((200,320),np.uint8)
for p in range(5): idx|=(np.unpackbits(planes[p],axis=1)<<p).astype(np.uint8)
Image.fromarray(idx,'L').save(f'{out}/hi_index.png')
# --- copper list copperl5
src=open(f'{root}/src/game.s',encoding='latin-1').read().split('\n')
s0=next(i for i,l in enumerate(src) if l.startswith('copperl5:'))
ev=[]; vpos=0x10; prev=0x10; wrap=0
for l in src[s0:]:
    l0=l.split(';')[0]
    m=re.search(r'dc\.w\s+\$?([0-9a-fA-F]+)\s*,\s*\$?([0-9a-fA-F]+)',l0)
    if not m: continue
    a=int(m.group(1),16); b=int(m.group(2),16)
    if a==0xffff: break
    if a&1: v=a>>8; wrap+=256 if v<prev else 0; prev=v; vpos=v+wrap
    elif 0x180<=a<=0x1be: ev.append((vpos,(a-0x180)//2,b,l.strip().startswith('RCol2') or 'RCol2' in l))
    # RCol2: label on the line 'dc.w $01a8,$0000' - value is replaced by palette[20] (DoPic)
DIW=0x3a
# the first 32 colour writes are the CopCol5 block: DoPic replaces them by the picture palette; later writes are real copper changes
init=pal[:]; events=[]
for n,(v,r,c,rc) in enumerate(ev):
    if n<32: continue
    if rc: c=pal[20]
    if v<DIW: init[r]=c
    else: events.append(dict(y=v-DIW,reg=r,val=c))
# hits for the gradient block starting at $3821 (reg 20 = $000f, reg 24 chain)
entries=[]
d=open(f'{A}/Hiscore.raw','rb').read()
for i in range(100): e=d[i*12:i*12+12]; entries.append([e[:8].decode('latin-1'),struct.unpack('>I',e[8:])[0]])
font=list(open(f'{root}/assets/game/menu/font.bin','rb').read())
json.dump(dict(pal=pal,init=init,events=events,mask=list(mask),entries=entries,font=font),open(f'{out}/hiscore_data.json','w'))
print('events',len(events),'init24',hex(init[24]),'init20',hex(init[20]))
# --- preview (text composite like CopyToPic)
scroll=int(sys.argv[1]) if len(sys.argv)>1 else 0
T=bytearray(22*1700)
def wt(col,row,s):
    for n,ch in enumerate(s):
        g=(ord(ch)-32)*10
        for r in range(10): T[(row+r)*22+col+n]=font[g+r]
wt(5,40,'HALL OF FAME')
for k in range(99):
    row=70+12*k
    wt(2,row,'%02d'%(k+1)); wt(5,row,entries[k][0]); wt(14,row,'%05d0'%entries[k][1] if False else ('%05d'%entries[k][1])[-5:]+'0')
pic=idx.copy()
for y in range(160):
    for b in range(22):
        m=mask[y*22+b]; t=T[(scroll+y)*22+b]
        for k in range(8):
            if (m>>(7-k))&1:
                x=144+b*8+k; pic[13+y,x]=(pic[13+y,x]&7)|(24 if (t>>(7-k))&1 else 0)
# sign text (PrintName): font bits in plane 3 at x=40,y=41 -> 8
for n,ch in enumerate(' CRACK  '):
    g=(ord(ch)-32)*10
    for r in range(10):
        bt=font[g+r]
        for k in range(8):
            x=40+n*8+k; y=41+r
            pic[y,x]=(pic[y,x]&0xF7)|(8 if (bt>>(7-k))&1 else 0)
def rgb(c): return [((c>>8)&15)*17,((c>>4)&15)*17,(c&15)*17]
img=np.zeros((200,320,3),np.uint8); st=init[:]; k=0
evs=sorted(events,key=lambda e:e['y'])
for y in range(200):
    while k<len(evs) and evs[k]['y']<=y: st[evs[k]['reg']]=evs[k]['val']; k+=1
    P=np.array([rgb(c) for c in st],np.uint8); img[y]=P[pic[y]]
Image.fromarray(img).resize((960,600),Image.NEAREST).save(f'{out}/hiscore_preview.png')
