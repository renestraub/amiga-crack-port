#!/usr/bin/env python3
"""Compose the in-game screen of Crack like game.s does (Screen1 = 6 bitplanes 320x200, EHB) and apply the copper list.
usage: render_game.py [stage_file] [level 1..32] [backpic 1..8] [out.png]
Input: amiga/data (amiga_data.py; the frame = Gfx/Rahmen.shipped, the released game's version), amiga/source/game.s."""
import sys, re, os, tempfile, numpy as np
from PIL import Image
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from amiga_data import load, path
root=os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
stage_file=sys.argv[1] if len(sys.argv)>1 else path('Stages/Stage_A')
level=int(sys.argv[2]) if len(sys.argv)>2 else 1
pic=int(sys.argv[3]) if len(sys.argv)>3 else 1
out=sys.argv[4] if len(sys.argv)>4 else f'{tempfile.gettempdir()}/game_{os.path.basename(stage_file)[:7]}_L{level:02d}.png'
def planes_from(buf,n,stride_bytes,rows,off=0,psize=None):
    psize=psize or stride_bytes*rows
    return [np.frombuffer(buf[off+i*psize:off+(i+1)*psize],np.uint8).reshape(rows,stride_bytes) for i in range(n)]
# --- Screen1 = Rahmen (5 planes) + plane 5 (shadow)
S1=[bytearray(8000+2000) for _ in range(6)]
ra=load('Gfx/Rahmen.shipped')
for i in range(5): S1[i][:8000]=ra[i*8000:(i+1)*8000]
# --- Back (bricks, paddles, ...)
bk=load('Gfx/Back'); BK=[bk[i*8000:(i+1)*8000] for i in range(5)]
# --- background picture (Screen3): 5 planes of 26x194 bytes + palette
bp=bytearray(load(f'Gfx/BackPic{pic}'))
for p in range(5):                                   # CopyPic: clear 11 words in rows 1 and 2
    for r in (1,2):
        o=p*5044+r*26+2
        bp[o:o+22]=bytes(22)
for p in range(5):                                   # and.b #%10011111 on byte 2 of every row
    for r in range(194): bp[p*5044+r*26+2]&=0b10011111
picpal=[int.from_bytes(bp[25220+2*i:25222+2*i],'big') for i in range(32)]
for p in range(5):                                   # copy to Screen1+242
    for r in range(194):
        o=242+r*40; S1[p][o:o+26]=bp[p*5044+r*26:p*5044+r*26+26]
# --- level
st=open(stage_file,'rb').read(); lv=st[(level-1)*190:level*190]
cols=[int.from_bytes(lv[2+2*i:4+2*i],'big') for i in range(6)]
grid=lv[14:190]; Z=bytes(lv)+bytes(600)
# --- bricks (DrawBlock): Back x=16*type,y=0 16x8 -> Screen1+284+col*2+row*320
NOBR=bool(os.environ.get('NOBRICKS'))   # NOBRICKS=1: no bricks/shadows (the interactive demo draws them from the grid)
for r in range(16):
    for c in range(11):
        t=grid[r*11+c]&31
        if t==0 or NOBR: continue
        if t>8: t=9
        for p in range(5):
            for y in range(8):
                S1[p][284+c*2+r*320+y*40:284+c*2+r*320+y*40+2]=BK[p][y*40+t*2:y*40+t*2+2]
# --- shadows (Shadow / ShadowAll)
sh=S1[5]
def andw(o,m): v=(sh[o]<<8|sh[o+1])&m; sh[o]=v>>8; sh[o+1]=v&255
def orw(o,m): v=(sh[o]<<8|sh[o+1])|m; sh[o]=v>>8; sh[o+1]=v&255
def orb(o,m): sh[o]|=m
for i in range(len(sh)): sh[i]=0
for refy in range(1,1 if NOBR else 15):
    a1=284+(refy-1)*320; a2=14+(refy-1)*11
    for ylo in range(3):
        for d5 in range(1,12):
            def cell(k): return Z[a2+k] if a2+k<len(Z) else 0
            if cell(0)==0:
                for o in (162,202,242,282,322,362,402,442): andw(a1+o,0x0f)
                for o in (320,360,400,440): andw(a1+o,0xf000)
            else:
                if d5!=11 and cell(1)==0:
                    for o in (162,202,242,282): orb(a1+o,0xf0)
                if cell(11)==0:
                    for o in (320,360,400,440): orw(a1+o,0x0fff)
                if d5!=11 and cell(12)==0:
                    for o in (322,362,402,442): orb(a1+o,0xf0)
            a2+=1; a1+=2
        a1+=320-22
# --- paddle (DrawSchlaeger): size 4, x = 32 + MousX, y = 179; shadow in plane 6, 3 rows lower
def bits(plane,y0,x0,w,h): 
    a=np.unpackbits(np.frombuffer(bytes(plane),np.uint8)).reshape(-1,320); return a[y0:y0+h,x0:x0+w]
def pix_plane(p): return np.unpackbits(np.frombuffer(bytes(S1[p][:8000]),np.uint8)).reshape(200,320)
def set_plane(p,a): S1[p][:8000]=np.packbits(a.reshape(-1)).tobytes()
def cookie(x,y,sx,sy,w,h,mx,my,maskplane=0):
    m=bits(BK[maskplane],my,mx,w,h)
    for p in range(5):
        pl=pix_plane(p); img=bits(BK[p],sy,sx,w,h)
        pl[y:y+h,x:x+w]=(m&img)|((1-m)&pl[y:y+h,x:x+w]); set_plane(p,pl)
def sprite_over_shadow(x,y,sx,sy,w,h):
    s=bits(BK[0],sy,sx,w,h); pl=pix_plane(5) if False else np.unpackbits(np.frombuffer(bytes(S1[5][:8000]),np.uint8)).reshape(200,320)
    pl[y:y+h,x:x+w]|=s; S1[5][:8000]=np.packbits(pl.reshape(-1)).tobytes()
MousX=int(os.environ.get('MOUSX',60)); schl=4
px=32+MousX
if not os.environ.get('NOPADDLE'):                   # NOPADDLE=1: leave paddle to the interactive demo
    sprite_over_shadow(px,179+3,48*schl,16,48,8)       # shadow first (plane 6)
    cookie(px,179,48*schl,26,48,8,48*schl,34,0)
# lives (DrawLive): icon at x=160,y=0, mask at x=176; Screen1+40*192+24-2*d0
for d0 in range(0 if os.environ.get('NOLIVES') else 2): cookie(192-16*d0,192,160,0,16,8,176,0,0)
# --- HUD digits (Printcount / wletter) with Font (8x10), drawn in all 5 planes -> colour index 31
font=open(f'{root}/converted/data/font.bin','rb').read()
def digit(pos,ch):
    g=font[(ord(ch)-32)*10:(ord(ch)-32)*10+10]
    for p in range(5):
        for r in range(10): S1[p][pos+r*40]=g[r]
def number(base,s):                # s: display string, last char at 'base', others to the left
    for k,ch in enumerate(reversed(s)): digit(base-k,ch)
number(1876,os.environ.get('POINTS','0012200')); number(3711,'%02d'%level); number(3717,'00')
number(5556,os.environ.get('SCORE','0000000')); number(7396,os.environ.get('HISCORE','0099000'))
# --- copper: palette per line
src=open(f'{root}/amiga/source/game.s',encoding='latin-1').read().split('\n')
s0=next(i for i,l in enumerate(src) if l.startswith('coppercol:')); 
ev=[]; vpos=0x10; prev=0x10; wrap=0; labels={}
for l in src[s0:]:
    l=l.split(';')[0]
    ml=re.match(r'^([A-Za-z_]\w*):',l)
    if ml: labels[ml.group(1)]=len(ev)
    m=re.search(r'dc\.w\s+\$?([0-9a-fA-F]+)\s*,\s*\$?([0-9a-fA-F]+)',l)
    if not m: continue
    a=int(m.group(1),16); b=int(m.group(2),16)
    if a==0xffff: break
    if a==0x180 and not ev: pass
    if a&1: v=a>>8; wrap+=256 if v<prev else 0; prev=v; vpos=v+wrap
    elif 0x180<=a<=0x1be: ev.append((vpos,(a-0x180)//2,b))
    if l.strip().startswith('dc.w') and a==0x0100: pass
init=[0]*32
for v,r,c in ev:
    if v<0x2c: init[r]=c
for r in list(range(0,8))+list(range(16,31)): init[r]=picpal[r]
for i in range(6): init[8+i]=cols[i]
img=np.zeros((200,320,3),np.uint8)
evs=[e for e in ev if e[0]>=0x2c]; k=0; state=init[:]
planes=[pix_plane(p) for p in range(5)]; shp=np.unpackbits(np.frombuffer(bytes(S1[5][:8000]),np.uint8)).reshape(200,320)
idx=sum(planes[p].astype(np.uint16)<<p for p in range(5)); ehb=shp.astype(bool)
def rgb(v,half=False):
    c=[(v>>8)&15,(v>>4)&15,v&15]
    if half: c=[x>>1 for x in c]
    return [x*17 for x in c]
for y in range(200):
    while k<len(evs) and evs[k][0]<=y+0x2c: state[evs[k][1]]=evs[k][2]; k+=1
    pal=np.array([rgb(c) for c in state],np.uint8); palh=np.array([rgb(c,True) for c in state],np.uint8)
    img[y]=np.where(ehb[y][:,None],palh[idx[y]],pal[idx[y]])
# ball sprite (sprite1): data from game.s, shown above the paddle; colours 17-19 of the current line
def words(label):
    out=[];cur=None
    for l in src:
        l=l.split(';')[0]
        m=re.match(r'^([A-Za-z0-9_]+):\s*(.*)',l)
        if m: cur=m.group(1); l=m.group(2)
        m2=re.search(r'dc\.w\s+(.*)',l)
        if cur==label and m2: out+= [int(t.strip().replace('$',''),16) for t in m2.group(1).split(',')]
        elif cur==label and l.strip() and 'dc.' not in l and not m: break
        elif cur!=label and out: break
    return out
bw=words('sprite1')[2:]
bx,by=px+20,168
for r in range(0,len(bw)-1,2):
    a,b=bw[r],bw[r+1]
    for x in range(16):
        c=((a>>(15-x))&1)|(((b>>(15-x))&1)<<1)
        if c and 0<=by+r//2<200: img[by+r//2,bx+x]=rgb(picpal[16+c])
Image.fromarray(img).save(out); print(out)

if os.environ.get('DUMP'):
    import json
    c1=[i for i,e in enumerate(ev) if e[1]==5 and i>=labels['cycle1']]
    c2=[i for i,e in enumerate(ev) if e[1]==31 and i>=labels['cycle2']]
    print('cycle1 entries',len(c1),'cycle2 entries',len(c2))
    tag={i:('c1',k) for k,i in enumerate(c1)}; tag.update({i:('c2',k) for k,i in enumerate(c2)})
    def lst(name):
        w=[];seen=False;endi=None
        for l in src:
            m=re.match(r'^([A-Za-z_]\w*):',l)
            if m:
                if m.group(1)==name: seen=True
                elif seen and m.group(1)=='END'+name[:-1].replace('cyclelist','Clist')+name[-1]: endi=len(w)
                elif seen: break
            if seen:
                mm=re.search(r'dc\.w\s+(.*)',l.split(';')[0])
                if mm: w+=[int(t.strip().replace('$',''),16) for t in mm.group(1).split(',')]
        return w,endi
    l1,e1=lst('cyclelist1'); l2,e2=lst('cyclelist2')
    print('lists',len(l1),e1,len(l2),e2)
    tiles=[]
    for tt in range(0,10):      # brick graphics (Back x=16*type, y=0, 16x8, 5 planes) as colour indices
        a=sum(bits(BK[p],0,16*tt,16,8).astype(int)<<p for p in range(5)); tiles.append(a.reshape(-1).tolist())
    data=dict(init=init,grid=list(grid),tiles=tiles,zdata=list(lv),
      events=[dict(line=v-0x2c,reg=r,val=c,tag=tag.get(i)) for i,(v,r,c) in enumerate(ev) if v>=0x2c],
      list1=l1,end1=e1,list2=l2,end2=e2)
    json.dump(data,open(f'{root}/converted/data/frame_data.json','w'))
    idx6=(idx|(ehb.astype(np.uint16)<<5)).astype(np.uint8)
    Image.fromarray(idx6,'L').save(f'{root}/converted/data/frame_index.png')
