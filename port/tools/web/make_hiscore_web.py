#!/usr/bin/env python3
"""Build web/hiscore/index.html (run render_hiscore.py first).
Embeds: HiPic index PNG + palette/copper data, HiBobs frames 0..22 (Herby), AnimSeq/AnimCoord tables parsed from amiga/source/game.s."""
import os, sys, re, json
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from webassets import Page
root=os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
s=f'{root}/converted/data'
t=open(f'{root}/port/templates/hiscore_template.html').read()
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
P=Page(f'{root}/port/web/hiscore')
P.json('hiscore_data',None,'hiscore_data.json',raw=open(f'{s}/hiscore_data.jsonc').read())
P.json('anim_tables',SEQ,'anim_tables.json')
P.bin('bobs',bobs,'HiBobs_0-22.bin')
P.png('pic',open(f'{s}/hi_index.png','rb').read(),'hi_index.png')
print(P.write(t),{k:(len(v)) for k,v in SEQ.items()}, c1, c3[:2], c3[-2:], seq1[-3:], seq2[-3:], seq3[-3:])
