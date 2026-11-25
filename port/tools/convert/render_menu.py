#!/usr/bin/env python3
"""Render the main menu: amiga/data/Gfx/MenuGfx (5 planes 320x256 + palette) with the copper list `copperl3`
of game.s applied, plus the stage-letter sprite built from `Font`. Writes converted/images/menu/."""
import re, os, json, numpy as np
from PIL import Image
root=os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
out=f'{root}/converted/images/menu'; os.makedirs(out,exist_ok=True)
dec=open(f'{root}/converted/disk/Crack/MenuGfx.dec','rb').read()
W,H=320,256; PL=40*H
planes=[np.unpackbits(np.frombuffer(dec[i*PL:(i+1)*PL],np.uint8)).reshape(H,W) for i in range(5)]
idx=sum(planes[i].astype(np.uint8)<<i for i in range(5))
base=[int.from_bytes(dec[0xc800+2*i:0xc802+2*i],'big') for i in range(32)]
def rgb(v): return (((v>>8)&15)*17,((v>>4)&15)*17,(v&15)*17)
CONST={'Menucolor':0x965,'Menucolor2':0xECA}
# --- parse copperl3
src=open(f'{root}/amiga/source/game.s',encoding='latin-1').read().split('\n')
start=next(i for i,l in enumerate(src) if l.startswith('copperl3:'))
ev=[]; vpos=0; prev=0; wrap=0; pend=None
for l in src[start:]:
    l=l.split(';')[0]
    ml=re.match(r'^([A-Za-z_]\w*):',l)
    if ml: pend=ml.group(1)
    m=re.search(r'dc\.w\s+(\$[0-9a-fA-F]+|[0-9]+)\s*,\s*(\$?[0-9a-zA-Z]+)',l)
    if not m: continue
    a=int(m.group(1)[1:],16) if m.group(1).startswith('$') else int(m.group(1))
    bs=m.group(2); b=CONST[bs] if bs in CONST else (int(bs[1:],16) if bs.startswith('$') else int(bs))
    if a==0xffff: break
    if a&1:   # WAIT
        v=a>>8
        if v<prev: wrap+=256
        prev=v; vpos=v+wrap
    elif 0x180<=a<=0x1be: ev.append((vpos,(a-0x180)//2,b,pend)); pend=None
# --- state: selected row 1, mouse for player two, coconut ON (as in screenshot 009)
sel=1
PAL=base[:]
rowlines=[]            # vpos of 'much*' changes in order
MENU=['much','much1','much2','much3','much4','much5','stagecol']   # MeNut order = MousePos 0..6
def render(sel=1,joy2=0,ccn=1):
    """sel = MousePos (0=EDITOR,1=ONE PLAYER,2=TWO PLAYER,3=BATTLE MODE,...,6=STAGE); joy2: player two uses joystick; ccn: coconut game on"""
    M,M2=CONST['Menucolor'],CONST['Menucolor2']
    over={n:(M2 if k==sel else M) for k,n in enumerate(MENU)}
    over['mouse']=M if joy2 else M2; over['Joystick']=M2 if joy2 else M; over['CCNon']=M2 if ccn else M; over['CCNoff']=M if ccn else M2
    state=base[:]; img=np.zeros((H,W,3),np.uint8)
    evs=sorted([e for e in ev if e[0]>=0x2c or e[3] in over],key=lambda e:e[0]); k=0
    for e in ev:                                  # initial block (line < $2c): only the runtime-patched entries matter
        if e[0]<0x2c and e[3] in over: state[e[1]]=over[e[3]]
    evs=[e for e in ev if e[0]>=0x2c]
    state[13]=base[13]
    for y in range(H):
        v=y+0x2c
        while k<len(evs) and evs[k][0]<=v:
            _,r,val,lab=evs[k]; state[r]=over.get(lab,val)
            if lab=='rightcol': state[r]=base[13]
            k+=1
        img[y]=np.array([rgb(c) for c in state],np.uint8)[idx[y]]
    return img
img=render()
Image.fromarray(img).save(f'{out}/menu_copper_raw.png')
json.dump({'palette':base,'copper_events':[{'line':v-0x2c,'reg':r,'color':c,'label':l} for v,r,c,l in ev]},
          open(f'{root}/converted/data/menu_copper.json','w'),indent=0)
# gradient of colour 13 (background) per display line
st=base[13]; grad=[]; evs13=sorted([e for e in ev if e[1]==13 and e[0]>=0x2c]); k=0
for y in range(H):
    while k<len(evs13) and evs13[k][0]<=y+0x2c: st=evs13[k][2] if evs13[k][3]!='rightcol' else base[13]; k+=1
    grad.append(st)
open(f'{root}/converted/data/background_gradient.csv','w').write('line,color13\n'+'\n'.join(f'{y},${c:03x}' for y,c in enumerate(grad)))
# --- Font: 10 bytes per char starting at ' ', rows 1..7 used by Printl
fl=next(i for i,l in enumerate(src) if l.startswith('Font:'))
data=bytearray(); i=fl
while True:
    l=src[i].split(';')[0].strip()
    if i>fl and re.match(r'^[A-Za-z_]\w*:',src[i]): break
    m=re.match(r'(?:Font:)?\s*REPT\s+(\d+)',l)
    if m:
        n=int(m.group(1)); j=i+1; body=[]
        while 'ENDR' not in src[j]: body.append(src[j]); j+=1
        for _ in range(n):
            for b in body:
                mm=re.search(r'dc\.b\s+(.*)',b.split(';')[0])
                if mm: data+=bytes(int(t.strip().replace('$','0x') if '$' in t else t,0) for t in mm.group(1).split(','))
        i=j+1; continue
    mm=re.search(r'dc\.b\s+(.*)',l)
    if mm: data+=bytes(int(t.strip().replace('$','0x'),16) if '$' in t else int(t.strip()) for t in mm.group(1).split(','))
    i+=1
open(f'{root}/converted/data/font.bin','wb').write(bytes(data)); nch=len(data)//10; print('font bytes',len(data),'chars',nch)
def glyph(c): return data[(ord(c)-32)*10+1:(ord(c)-32)*10+8]
stagecol=rgb(base[27])
def letter_img(c,scale2=True):
    g=glyph(c); a=np.zeros((14,16,4),np.uint8)
    for r,b in enumerate(g):
        for x in range(8):
            if (b>>(7-x))&1:
                for dy in (0,1):
                    for dx in (0,1): a[2*r+dy,2*x+dx]=(*stagecol,255)
    return Image.fromarray(a,'RGBA')
for c in 'ABCDEFGHIJKLM': letter_img(c).save(f'{out}/stage_letter_{c}.png')
# full font sheet 
chars=[chr(32+i) for i in range(nch)]
cols=16; rows=(len(chars)+cols-1)//cols
S=Image.new('RGBA',(cols*10,rows*10),(0,0,0,0))
for n,c in enumerate(chars):
    g=glyph(c)
    for r,b in enumerate(g):
        for x in range(8):
            if (b>>(7-x))&1: S.putpixel(((n%cols)*10+x,(n//cols)*10+r),(255,255,255,255))
S.save(f'{out}/font_8x7.png')
# composite preview: menu + stage letter sprite at x=239,y=79 (VSTART $7b - $2c)
pre=Image.fromarray(img).convert('RGBA'); pre.alpha_composite(letter_img('A'),(239,0x7b-0x2c)); pre.save(f'{out}/menu_preview.png')
