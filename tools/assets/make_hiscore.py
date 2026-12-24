#!/usr/bin/env python3
"""Build build/assets/hiscore/ (run tools/convert/render_hiscore.py first).
Content: HiPic index PNG + palette/copper data, HiBobs frames 0..22 (Herby), AnimSeq/AnimCoord tables of game.s (converted/tables/hiscore.json)."""
import os, sys, re, json
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from assetlib import Assets, gfx_bytes, src
# Herby's animation (AnimSeq1-3, AnimCoord1/3 of game.s; tools/convert/extract_tables.py)
SEQ=json.load(open(src('tables/hiscore.json')))
bobs=gfx_bytes('HiBobs')[:23*3456]
P=Assets('hiscore')
P.json('hiscore_data',None,'hiscore_data.json',raw=open(src('data/hiscore_data.jsonc')).read())
P.json('anim_tables',SEQ,'anim_tables.json')
P.bin('bobs',bobs,'HiBobs_0-22.bin')
P.png('pic',open(src('data/hi_index.png'),'rb').read(),'hi_index.png')
# for the C core's hall of fame renderer (port/core/cg_hiscore_render.c), not in the manifest: 0 anim (seq1..3: count +
# words, coord1/3: count + 3 words each; the Amiga block's layout), 1 picture 320 x 200, 2 initial colours, 3 copper
# events (count + line, register, value), 4 window mask 22 x 160, 5 font, 6 Herby 23 x 64 x 72 (index + 0x80 = drawn),
# 7 the default list: 100 x (8 name characters, score / 10 as a big-endian long)
import struct
from assetlib import cgfx, load_jsonc
from PIL import Image
w16=lambda vs: b''.join(struct.pack('>H',v&0xffff) for v in vs)
hd=load_jsonc(src('data/hiscore_data.jsonc'))
assert hd.get('version')==1, 'data/hiscore_data.jsonc: not version 1'
anim=b''.join(w16([len(SEQ[k])]+SEQ[k]) for k in ('seq1','seq2','seq3'))+b''.join(w16([len(SEQ[k])]+[v for c in SEQ[k] for v in (list(c)+[0,0,0])[:3]]) for k in ('coord1','coord3'))
hpic=Image.open(src('data/hi_index.png')); hpic=hpic.convert('RGB').tobytes()[0::3] if hpic.mode!='L' else hpic.tobytes()
# v2: the picture of art/hiscore_pic.png (the cave's upper left corner: a notch at rows 34..48 filled with stone, René
# 2026-12-13); the list window's mask keeps only the pixels that are still black (the names do not show on the stone)
_ap=Image.open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'../../art/hiscore_pic.png'))
assert _ap.mode=='P' and _ap.size==(320,200), 'art/hiscore_pic.png: an indexed PNG of 320 x 200'
hpic=_ap.tobytes()  # mode P: one palette index per byte (getdata() is deprecated)
assert max(hpic)<32, 'art/hiscore_pic.png: colours 0..31 only'
hmask=bytearray(hd['mask'])
for wy in range(160):
    for wx in range(176):
        if hpic[(13+wy)*320+144+wx]!=0: hmask[wy*22+wx//8]&=~(0x80>>(wx&7))

# v2: the sky (art/hiscore_sky.json): a gradient over the sky rows instead of the one magenta. Per row the continuous
# colour lies in a cube of 12-bit colours; of the (up to) 4 corners of its simplex (floor, then one channel up after the
# other, by falling fraction) the 3 heaviest go into the sky's 3 colours (copper events per row, only where a value
# changes), the sky pixels choose among them by an 8 x 8 Bayer threshold (fixed pattern), so a row mixes 3 shades
# and the 4-bit steps of the copper gradient soften. Only the C form (hiscore.bin: picture, initial colours, events;
# also the Amiga's block, make_gamedata.py); the HTML reference keeps the original picture and colours.
SKY=json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'../../art/hiscore_sky.json')))
BAYER=[[0,32,8,40,2,34,10,42],[48,16,56,24,50,18,58,26],[12,44,4,36,14,46,6,38],[60,28,52,20,62,30,54,22],
       [3,35,11,43,1,33,9,41],[51,19,59,27,49,17,57,25],[15,47,7,39,13,45,5,37],[63,31,55,23,61,29,53,21]]
def sky_rows():
    keys=[(r,int(c,16)) for r,c in SKY['keys']]
    out=[]
    for y in range(SKY['rows']):
        for (y0,c0),(y1,c1) in zip(keys,keys[1:]):
            if y0<=y<=y1: break
        t=(y-y0)/max(1,y1-y0)
        g=[((c0>>s)&15)+(((c1>>s)&15)-((c0>>s)&15))*t for s in (8,4,0)]
        base=[min(14,int(v)) if v<15 else 15 for v in g]
        f=[0.0 if base[i]==15 else g[i]-base[i] for i in range(3)]
        order=sorted(range(3),key=lambda i:-f[i])
        corners,c=[list(base)],list(base)
        for i in order: c=list(c); c[i]+=1 if f[i]>0 else 0; corners.append(c)
        fs=[f[i] for i in order]
        w=[1-fs[0],fs[0]-fs[1],fs[1]-fs[2],fs[2]]
        keep=sorted(sorted(range(4),key=lambda k:-w[k])[:3])   # the 3 heaviest corners, in path order
        tot=sum(w[k] for k in keep) or 1.0
        out.append([(corners[k][0]<<8|corners[k][1]<<4|corners[k][2],w[k]/tot) for k in keep])
    return out
def sky_apply(pic,init,events):
    rows=sky_rows(); cols=SKY['colours']; pic=bytearray(pic); init=list(init); ev=[]
    last=[None]*3
    for y,row in enumerate(rows):
        for x in range(320):
            if pic[y*320+x] in cols:
                th=(BAYER[y&7][x&7]+0.5)/64; acc=0; k=2
                for j,(_,w) in enumerate(row):
                    acc+=w
                    if th<acc: k=j; break
                pic[y*320+x]=cols[k]
        for j,(val,_) in enumerate(row):
            if y==0: init[cols[j]]=val
            elif val!=last[j]: ev.append({'y':y,'reg':cols[j],'val':val})
            last[j]=val
    return bytes(pic),init,sorted(events+ev,key=lambda e:e['y'])   # stable: the original events first within a line
hpic,hinit,hevents=sky_apply(hpic,hd['init'],hd['events'])

# v2: the water (art/hiscore_water.json): its colours (the texture stays) darker towards the horizon, from `from` x the
# current value in row `first` to `to` x in row `last`. Per row and water colour the continuous shade lies between
# two 12-bit shades (floor, + 1 in the channels with a fraction): the water colour gets the lower, its free partner
# colour the upper (copper events where a value changes), the colour's pixels take the partner by the Bayer threshold
# against the mean fraction. `merge`: colours of the same value, joined first (frees the second as a partner).
WATER=json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'../../art/hiscore_water.json')))
def water_apply(pic,init,events,orig_events):
    W=WATER; pic=bytearray(pic); ev=[]
    cur=list(init)   # the original colours in the first water row (init + the original events up to it)
    for e in orig_events:
        if e['y']<=W['first']: cur[e['reg']&31]=e['val']
    for a,b in W['merge']:
        assert cur[a]==cur[b], f'water merge: colours {a} and {b} differ'
        for i in range(W['first']*320,(W['last']+1)*320):
            if pic[i]==a: pic[i]=b
    last={}
    for y in range(W['first'],W['last']+1):
        k=W['from']+(W['to']-W['from'])*(y-W['first'])/max(1,W['last']-W['first'])
        for c,p in W['pairs']:
            g=[((cur[c]>>s)&15)*k for s in (8,4,0)]
            lo=[min(15,int(v)) for v in g]
            fr=[v-l for v,l in zip(g,lo)]
            hi=[l+(1 if f>1e-9 and l<15 else 0) for l,f in zip(lo,fr)]
            diff=[f for f,l,h in zip(fr,lo,hi) if h>l]
            f=sum(diff)/len(diff) if diff else 0.0
            for x in range(320):
                if pic[y*320+x]==c and (BAYER[y&7][x&7]+0.5)/64<f: pic[y*320+x]=p
            for col,v in ((c,lo),(p,hi)):
                val=v[0]<<8|v[1]<<4|v[2]
                if last.get(col)!=val: ev.append({'y':y,'reg':col,'val':val}); last[col]=val
    return bytes(pic),sorted(events+ev,key=lambda e:e['y'])
hpic,hevents=water_apply(hpic,hinit,hevents,hd['events'])
chunky=bytearray()
for fr in range(23):
    for y in range(72):
        for bx in range(8):
            o=fr*3456+y*8+bx; m=bobs[o+2880]
            for k in range(8):
                v=sum(((bobs[o+p*576]>>(7-k))&1)<<p for p in range(5))
                chunky.append(v|0x80 if (m>>(7-k))&1 else v)
P._w('bin','hiscore.bin',cgfx([anim,hpic,w16(hinit),w16([len(hevents)]+[v for e in hevents for v in (e['y'],e['reg'],e['val'])]),
                                bytes(hmask),bytes(hd['font']),bytes(chunky),
                                b''.join(n.encode('latin-1')[:8].ljust(8,b' ')+struct.pack('>i',sc) for n,sc in hd['entries'])]))
print(P.write(),{k:(len(v)) for k,v in SEQ.items()})
