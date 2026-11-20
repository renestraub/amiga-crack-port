#!/usr/bin/env python3
"""Build web/game/game_demo.html + game_demo.js + assets/ (data, img, sound, stages) from assets/game/screens/frame_data.json + frame_index.png (run `DUMP=1 render_game.py` first)."""
import os, sys, json, re, io
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from webassets import Page, load_jsonc
import numpy as np
from PIL import Image
root=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
s=f'{root}/assets/game/screens'
t=open(f'{root}/tools/game_anim_template.html').read()
P=Page(f'{root}/web/game','game_demo')
# drop data from the Back sheet (MakeBlitz): 5 planes x 8000 bytes, 40 bytes per row
B=open(f'{root}/Gfx/Back','rb').read()
def W(plane,row,byte): o=plane*8000+row*40+byte; return (B[o]<<8)|B[o+1]
drop={'mR':[W(0,43+r,2) for r in range(15)],'mL':[W(0,43+r,0) for r in range(14)],
      'tR':[[W(p,131+r,38) for r in range(47)] for p in range(5)],
      'tL':[[W(p,131+r,36) for r in range(47)] for p in range(5)]}
P.json('drop',drop)
# paddles (DrawSchlaeger): 6 sizes, 48x8 cells; colour 5 planes at y=26, mask (plane 0) at y=34, shadow (plane 0) at y=16
def px(plane,y,x): return (B[plane*8000+y*40+x//8]>>(7-x%8))&1
pad={'col':[],'mask':[],'shadow':[]}
for sz in range(6):
    pad['col'].append([sum(px(p,26+r,48*sz+c)<<p for p in range(5)) for r in range(8) for c in range(48)])
    pad['mask'].append([px(0,34+r,48*sz+c) for r in range(8) for c in range(48)])
    pad['shadow'].append([px(0,16+r,48*sz+c) for r in range(8) for c in range(48)])
P.json('paddle',pad)
# life icon (DrawLive: colour at (160,0), mask plane 0 at (176,0), 16x8) and explosion frames (Explosion: 48x16, mask 72 rows below)
src=open(f'{root}/src/game.s',encoding='latin-1').read().split('\n')
i0=next(i for i,l in enumerate(src) if l.startswith('expltable:'))
offs=[]
for l in src[i0:]:
    if not l.strip() or l.startswith('tabelle'): break
    offs+=[int(v) for v in re.findall(r'\d+',l.split('dc.w')[1])]
offs=offs[:18]
icon={'col':[sum(px(p,r,160+c)<<p for p in range(5)) for r in range(8) for c in range(16)],'mask':[px(0,r,176+c) for r in range(8) for c in range(16)]}
expl=[]
for o in offs:
    y,x=o//40,(o%40)*8
    expl.append({'col':[sum(px(p,y+r,x+c)<<p for p in range(5)) for r in range(16) for c in range(48)],'mask':[px(0,y+72+r,x+c) for r in range(16) for c in range(48)]})
P.json('icon',icon); P.json('explosion',expl)
# brick hit animation (DrawFlash): 16x8 frame d0 = Back sheet byte offset 22+2*d0 (row stride 40): d0 2..8 = y0 x=208..304 (multi-hit brick), d0 150..156 = y8 x=16..112 (indestructible brick)
def flash_frame(d0):
    o=22+2*d0; y,xb=o//40,o%40
    return [sum(px(p,y+r,xb*8+c)<<p for p in range(5)) for r in range(8) for c in range(16)]
P.json('flash',{'a':[flash_frame(d) for d in range(2,9)],'b':[flash_frame(d) for d in range(150,157)]})
P.bin('font',open(f'{root}/assets/game/menu/font.bin','rb').read(),'font.bin')

# --- stage files A..O (32 levels x 190 bytes + 64): A-E and H-O from the ADF, F/G from the folder (see PROJECT_STATE)
A=f'{root}/adf_extract/Crack'
for L in 'ABCDEFGHIJKLMNO':
    fn=f'{root}/Stages/Stage_{L}' if L in 'FG' else f'{A}/Stage_{L}.raw'
    sb=bytearray(open(fn,'rb').read())
    if L=='A':   # TEST (René 2026-11-18: "add a bonus in Stage A, level 1 and test it out"): the lowest brick row (row 5) of level 1 gets one brick of each bonus type 9..17 in columns 1..9 (columns 0 and 10 stay type 3); the ADF file itself stays untouched
        assert list(sb[14+5*11:14+6*11])==[3]*11 and all(v==0 for v in sb[14+6*11:14+176])
        # CRACK_TEST_BONUS="col:type,..." replaces that row for single-bonus tests (e.g. "5:13" = only one auto brick in column 5)
        tbonus=os.environ.get('CRACK_TEST_BONUS')
        cells=[tuple(map(int,x.split(':'))) for x in tbonus.split(',')] if tbonus else [(1+k,9+k) for k in range(9)]
        for bcol,btype in cells: sb[14+5*11+bcol]=btype
    P.bin('stages.'+L,bytes(sb),f'Stage_{L}.raw','stages')
# --- background pictures BackPic1..8 (CopyPic of game.s): one gray PNG 208 x (8*194), value = colour index, + 32-colour palette each
pals=[]; rows=[]
for n in range(1,9):
    bp=bytearray(open(f'{A}/BackPic{n}.dec','rb').read())
    for p_ in range(5):
        for r in (1,2):
            o=p_*5044+r*26+2; bp[o:o+22]=bytes(22)          # CopyPic: clear 11 words in rows 1 and 2
    for p_ in range(5):
        for r in range(194): bp[p_*5044+r*26+2]&=0b10011111  # and.b #%10011111 on byte 2 of every row
    pals.append([int.from_bytes(bp[25220+2*i:25222+2*i],'big') for i in range(32)])
    planes=[np.unpackbits(np.frombuffer(bytes(bp[p_*5044:(p_+1)*5044]),np.uint8)).reshape(194,208) for p_ in range(5)]
    rows.append(sum(planes[p_].astype(np.uint8)<<p_ for p_ in range(5)))
bio=io.BytesIO(); Image.fromarray(np.vstack(rows),'L').save(bio,'PNG',optimize=True)
P.json('backpic_palettes',pals); P.png('backpics',bio.getvalue(),'BackPic1-8_index.png')
# falling bonus sprite (fspr1 of game.s): 11 animation frames, 13 rows each, two words per row (sprite plane A, B: colour = A+2*B -> register 28+colour); frame k starts 60 bytes after frame k-1, frame 0 right after the 4 byte header
gs=open(f'{root}/src/game.s',encoding='latin-1').read().split('\n'); gi=next(n for n,l in enumerate(gs) if re.match(r'fspr1:',l)); brows=[]
for l in gs[gi+1:gi+200]:
    m=re.match(r'\s*dc\.w\s+\$([0-9a-fA-F]+),\$([0-9a-fA-F]+)',l)
    if m: brows.append((int(m.group(1),16),int(m.group(2),16)))
    elif re.match(r'\s*(fs\d+:)?\s*$',l): continue
    else: break
bframes=[brows[1+15*k:1+15*k+13] for k in range(11)]; assert len(bframes[10])==13
P.json('bonus',[[list(r) for r in fr] for fr in bframes])
P.json('hiscore_default',load_jsonc(f'{root}/assets/game/hiscore/hiscore_data.jsonc')['entries'])
for n in ['BallStein','BallHolz','BallStock','StockZerfall','Harve','Schuss','ScoreSound']:   # SoundFX samples used by the ported events (8 bit unsigned WAV, 19705 Hz = period 180)
    P.bin('sound.'+n,open(f'{root}/assets/game/sound/{n}.wav','rb').read(),f'{n}.wav','sound')
P.json('frame_data',None,'frame_data.json',raw=open(f'{s}/frame_data.json').read())
P.png('frame_index',open(f'{s}/frame_index.png','rb').read(),'frame_index.png')
print(P.write(t))
