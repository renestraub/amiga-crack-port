#!/usr/bin/env python3
"""Build port/assets/hiscore/ (run port/tools/convert/render_hiscore.py first).
Content: HiPic index PNG + palette/copper data, HiBobs frames 0..22 (Herby), AnimSeq/AnimCoord tables parsed from amiga/source/game.s."""
import os, sys, re, json
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from assetlib import Assets
root=os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
s=f'{root}/converted/data'
src=open(f'{root}/amiga/source/game.s',encoding='latin-1').read().split('\n')
def table(label):
    i=next(n for n,l in enumerate(src) if re.match(label+r':',l)); vals=[]
    for l in src[i:]:
        l0=l.split(';')[0]
        m=re.search(r'dc\.w\s+(.*)',l0)
        if not m:
            if vals and l0.strip()=='' : break
            continue
        for v in m.group(1).split(','):
            v=v.strip(); vals.append(eval(v) if re.fullmatch(r'[-\d+ ]+',v) else None)
        if vals and vals[-1] in (-3,) and label.startswith('AnimSeq'): break
        if label.startswith('AnimSeq2') and vals[-1]==-1 and len(vals)>20: break
        if label.startswith('AnimCoord') and len(vals)>=2 and vals[-2:]==[0,0]: break
    return vals
seq1,seq2,seq3=table('AnimSeq1'),table('AnimSeq2'),table('AnimSeq3')
# AnimSeq3 table: stops at -2,-3 ; AnimSeq1 at -3
def cut(v,stop):
    return v[:v.index(stop)+1] if stop in v else v
seq1=cut(seq1,-3); seq2=cut(seq2,-1); seq3=seq3[:seq3.index(-3)+1]
def coords(v):
    out=[];i=0
    while i<len(v):
        if v[i]==-2: out.append(v[i:i+3]); i+=3
        else: out.append(v[i:i+2]); i+=2
    return out
c1,c3=coords(table('AnimCoord1')),coords(table('AnimCoord3'))
SEQ=dict(seq1=seq1,seq2=seq2,seq3=seq3,coord1=c1,coord3=c3)
bobs=open(f'{root}/converted/disk/Crack/HiBobs.dec','rb').read()[:23*3456]
P=Assets('hiscore')
P.json('hiscore_data',None,'hiscore_data.json',raw=open(f'{s}/hiscore_data.jsonc').read())
P.json('anim_tables',SEQ,'anim_tables.json')
P.bin('bobs',bobs,'HiBobs_0-22.bin')
P.png('pic',open(f'{s}/hi_index.png','rb').read(),'hi_index.png')
# for the C core's hall of fame renderer (port/core/cg_hiscore_render.c), not in the manifest: 0 anim (seq1..3: count +
# words, coord1/3: count + 3 words each; the Amiga block's layout), 1 picture 320 x 200, 2 initial colours, 3 copper
# events (count + line, register, value), 4 window mask 22 x 160, 5 font, 6 Herby 23 x 64 x 72 (index + 0x80 = drawn),
# 7 the default list: 100 x (8 name characters, score / 10 as a big-endian long)
import struct
from assetlib import cgfx, load_jsonc
from PIL import Image
w16=lambda vs: b''.join(struct.pack('>H',v&0xffff) for v in vs)
hd=load_jsonc(f'{s}/hiscore_data.jsonc')
anim=b''.join(w16([len(SEQ[k])]+SEQ[k]) for k in ('seq1','seq2','seq3'))+b''.join(w16([len(SEQ[k])]+[v for c in SEQ[k] for v in (list(c)+[0,0,0])[:3]]) for k in ('coord1','coord3'))
hpic=Image.open(f'{s}/hi_index.png'); hpic=hpic.convert('RGB').tobytes()[0::3] if hpic.mode!='L' else hpic.tobytes()
chunky=bytearray()
for fr in range(23):
    for y in range(72):
        for bx in range(8):
            o=fr*3456+y*8+bx; m=bobs[o+2880]
            for k in range(8):
                v=sum(((bobs[o+p*576]>>(7-k))&1)<<p for p in range(5))
                chunky.append(v|0x80 if (m>>(7-k))&1 else v)
P._w('bin','hiscore.bin',cgfx([anim,hpic,w16(hd['init']),w16([len(hd['events'])]+[v for e in hd['events'] for v in (e['y'],e['reg'],e['val'])]),
                                bytes(hd['mask']),bytes(hd['font']),bytes(chunky),
                                b''.join(n.encode('latin-1')[:8].ljust(8,b' ')+struct.pack('>i',sc) for n,sc in hd['entries'])]))
print(P.write(),{k:(len(v)) for k,v in SEQ.items()}, c1, c3[:2], c3[-2:], seq1[-3:], seq2[-3:], seq3[-3:])
