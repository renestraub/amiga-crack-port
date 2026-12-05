#!/usr/bin/env python3
"""Build port/assets/game/ (data, img, sound, stages) and common/bin/font.bin from converted/data/frame_data.json + frame_index.png (made by port/tools/convert/render_game.py, options: docs/PROJECT_STATE.md)."""
import os, sys, json, re, io, struct
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from assetlib import Assets, load_jsonc, cgfx
import numpy as np
from PIL import Image
root=os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
s=f'{root}/converted/data'
P=Assets('game')
# drop data from the Back sheet (MakeBlitz): 5 planes x 8000 bytes, 40 bytes per row
B=open(f'{root}/amiga/data/Gfx/Back','rb').read()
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
src=open(f'{root}/amiga/source/game.s',encoding='latin-1').read().split('\n')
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
P.bin('font',open(f'{root}/converted/data/font.bin','rb').read(),'font.bin',component='common')

# --- stage files A..O (32 levels x 190 bytes + 64): A-E and H-O from the ADF, F/G from the folder (see PROJECT_STATE)
A=f'{root}/converted/disk/Crack'
for L in 'ABCDEFGHIJKLMNO':
    fn=f'{root}/amiga/data/Stages/Stage_{L}' if L in 'FG' else f'{A}/Stage_{L}.raw'
    sb=bytearray(open(fn,'rb').read())
    tbonus=os.environ.get('CRACK_TEST_BONUS')   # bonus tests only, default = original ADF data
    if L=='A' and tbonus:   # CRACK_TEST_BONUS="col:type,..." puts bonus bricks into the lowest brick row (row 5) of Stage A level 1 ("all" = types 9..17 in columns 1..9)
        assert list(sb[14+5*11:14+6*11])==[3]*11 and all(v==0 for v in sb[14+6*11:14+176])
        cells=[(1+k,9+k) for k in range(9)] if tbonus=='all' else [tuple(map(int,x.split(':'))) for x in tbonus.split(',')]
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
gs=open(f'{root}/amiga/source/game.s',encoding='latin-1').read().split('\n'); gi=next(n for n,l in enumerate(gs) if re.match(r'fspr1:',l)); brows=[]
for l in gs[gi+1:gi+200]:
    m=re.match(r'\s*dc\.w\s+\$([0-9a-fA-F]+),\$([0-9a-fA-F]+)',l)
    if m: brows.append((int(m.group(1),16),int(m.group(2),16)))
    elif re.match(r'\s*(fs\d+:)?\s*$',l): continue
    else: break
bframes=[brows[1+15*k:1+15*k+13] for k in range(11)]; assert len(bframes[10])==13
P.json('bonus',[[list(r) for r in fr] for fr in bframes])
P.json('hiscore_default',load_jsonc(f'{root}/converted/data/hiscore_data.jsonc')['entries'])
# --- enemies (DoLoch / DrawLoch / MoveF2Spr of game.s), one player only (Battle: Sp5 and the bombs are not exported)
# hole: DrawLoch blits 48x7 px (5 planes) from the Back sheet x=272, y=42+8*LochCnt (LochCnt 0..10) to the top border at x=96, y=0
# (destination Screen1+13: the blitter ignores bit 0 of the address -> byte 12); frame 0 = the closed border
hole=[[sum(px(p,42+8*k+r,272+c)<<p for p in range(5)) for r in range(7) for c in range(48)] for k in range(11)]
# flight paths: Datas/Bahn (5120 bytes) is loaded to Bahn1, Bahn2..Bahn10 follow in memory (ds.b sizes of game.s); Bahnen_tabelle picks one of 16
gtxt=[l.split(';')[0].rstrip() for l in gs]
def labelled(name):   # lines of a label: the label line (rest after the colon) and the following lines up to the next label
    i=next(n for n,l in enumerate(gtxt) if re.match(rf'{name}:',l)); out=[gtxt[i].split(':',1)[1]]
    for l in gtxt[i+1:]:
        if re.match(r'\w+:',l): break
        out.append(l)
    return [l.strip() for l in out if l.strip()]
def ev(e): return int(eval(e.replace('$','0x')))
boff={}; o=0
for n in range(1,11):
    boff[f'Bahn{n}']=o; o+=ev(labelled(f'Bahn{n}')[0].split('ds.b')[1])
bahn=open(f'{root}/amiga/data/Datas/Bahn','rb').read(); assert len(bahn)==o==5120
dcl=lambda name: [l.split('dc.l')[1].strip() for l in labelled(name) if l.startswith('dc.l')]
paths=[boff[n] for n in dcl('Bahnen_tabelle')]; lists=dcl('Bahnen_tabelle2'); assert len(paths)==len(lists)==16
# enemy types (sp1, sp2, sp3, sp6, sp8): ytest1, ytest2, yhoehe, colour 21, colour 22, hstart, vstart, Speed (-1 = no animation), then the frame list
# frames: sprite words (A,B) per row, yhoehe rows copied to fspr2 (Sprites.i; Kugel is in game.s and is followed by dc.l 0 = an empty row)
shapes={}; cur=None
for l in open(f'{root}/amiga/source/Sprites.i',encoding='latin-1').read().split('\n')+labelled('Kugel')[:1]:
    m=re.match(r'(\w+):',l)
    if m: cur=m.group(1); shapes[cur]=[]; continue
    m=re.match(r'\s*dc\.w\s+\$([0-9A-Fa-f]+),\$([0-9A-Fa-f]+)\s*$',l)
    if m and cur: shapes[cur].append([int(m.group(1),16),int(m.group(2),16)])
shapes['Kugel']=[[int(a,16),int(b,16)] for a,b in re.findall(r'\$([0-9A-Fa-f]+),\$([0-9A-Fa-f]+)',' '.join(l for l in labelled('Kugel') if l.startswith('dc.w')))]+[[0,0]]
# enemy type: (colour 21, colour 22) in the 1995 source -> on the shipped disk
SHIPPED_ENEMY_COLOURS={'sp1':((0xc97,0xfca),(0xa75,0xca8)),'sp2':((0xccc,0x888),(0xaaa,0x666)),'sp3':((0xccc,0xc97),(0xaaa,0xa75)),
                       'sp6':((0x777,0xc97),(0x555,0xa75)),'sp8':((0xccc,0x888),(0xaaa,0x666))}
tnames=[]; kinds=[]
for ln in lists:
    row=[]
    for sp in dcl(ln):
        if sp not in tnames: tnames.append(sp)
        row.append(tnames.index(sp))
    kinds.append(row)
types=[]
for sp in tnames:
    h=[ev(v) for v in labelled(sp)[0].split('dc.w')[1].split(',')]; assert len(h)==8
    fr=[]
    for f in dcl(sp)[:-1]:
        assert len(shapes[f])>=h[2], (sp,f); fr.append(shapes[f][:h[2]])
    # colours 21/22: the shipped disk's darker values, not the 1995 source's (René 2026-12-05: "Shipped disk"; the
    # rest of the header is identical, docs/game_analysis.md, Enemies). The source values are checked so that a
    # change there is noticed.
    src,adf=SHIPPED_ENEMY_COLOURS[sp]; assert (h[3],h[4])==src,(sp,h[3:5]); h[3],h[4]=adf
    types.append({'name':sp,'ytest1':h[0],'ytest2':h[1],'height':h[2],'c1':h[3],'c2':h[4],'x':h[5],'y':h[6],'speed':h[7],'frames':fr})
P.json('enemy',{'hole':hole,'paths':paths,'kinds':kinds,'types':types})
# the same for the C core (port/core), big-endian 16-bit words: ntypes, 16 path offsets, 16 x 8 type bytes (kinds),
# per type 10 words (ytest1, ytest2, height, c1, c2, x, y, speed, nframes, byte offset of its frames), then the frames
# (per frame `height` rows of 2 words A, B)
eb=bytearray(); eb+=struct.pack('>H',len(types)); eb+=b''.join(struct.pack('>H',p) for p in paths); eb+=bytes(v for r in kinds for v in r)
fo=len(eb)+20*len(types); fdat=bytearray()
for t in types:
    eb+=struct.pack('>9hH',t['ytest1'],t['ytest2'],t['height'],t['c1'],t['c2'],t['x'],t['y'],t['speed'],len(t['frames']),fo+len(fdat))
    fdat+=b''.join(struct.pack('>HH',a_,b_) for fr in t['frames'] for a_,b_ in fr)
eb+=fdat
P.bin('enemy_bin',bytes(eb),'enemy.bin')
P.bin('bahn',bahn,'Bahn.raw')
for n in ['BallStein','BallHolz','BallStock','StockZerfall','Harve','Schuss','ScoreSound','SpritePlopp']:   # SoundFX samples used by the ported events (8 bit unsigned WAV, 19705 Hz = period 180)
    P.bin('sound.'+n,open(f'{root}/converted/sound/effects/{n}.wav','rb').read(),f'{n}.wav','sound')
P.json('frame_data',None,'frame_data.json',raw=open(f'{s}/frame_data.json').read())
P.png('frame_index',open(f'{s}/frame_index.png','rb').read(),'frame_index.png')
# --- the game screen's graphics for the C renderer (port/core/cg_render.c), one file: "CGFX", version, section count
# (16-bit), then the 32-bit offsets of the sections; words big-endian, pixels as colour indices (one byte each):
#  0 frame picture 320x200 | 1 background pictures 8 x 208x194 | 2 their palettes 8 x 32 words | 3 initial colours
#  32 words | 4 copper events: count, then line (word), register, tag (0, 1 = c1, 2 = c2), tag index, 0, value (word)
#  | 5 colour cycling: n1, end1, n2, end2, list1, list2 (words) | 6 brick tiles 10 x 16x8 | 7 flash frames 7 + 7 x 16x8
#  | 8 drops: mask right 15, left 14 words, textures right, left 5 planes x 47 words | 9 paddles: colours, masks,
#  shadows 6 sizes x 48x8 each | 10 life icon: colours, mask 16x8 | 11 explosion 18 x (colours, mask 48x16) | 12 falling
#  bonus 11 frames x 13 rows x 2 words | 13 enemy hole 11 x 48x7 | 14 font (10 bytes per character from ' ')
fd=json.load(open(f'{s}/frame_data.json'))
fi=np.array(Image.open(f'{s}/frame_index.png').convert('L'),np.uint8); assert fi.shape==(200,320)
w16=lambda vs: b''.join(struct.pack('>H',v&0xffff) for v in vs)
TAGS={None:(0,0)}
evb=struct.pack('>H',len(fd['events']))
for e in fd['events']:
    t,ti=(0,0) if e['tag'] is None else ({'c1':1,'c2':2}[e['tag'][0]],e['tag'][1])
    evb+=struct.pack('>HBBBBH',e['line'],e['reg'],t,ti,0,e['val']&0xffff)
secs=[fi.tobytes(), np.vstack(rows).astype(np.uint8).tobytes(), w16(v for p_ in pals for v in p_), w16(fd['init'][:32]), evb,
      struct.pack('>4H',len(fd['list1']),fd['end1'],len(fd['list2']),fd['end2'])+w16(fd['list1'])+w16(fd['list2']),
      bytes(v for t in fd['tiles'] for v in t), bytes(v for k in 'ab' for fr in [flash_frame(d) for d in (range(2,9) if k=='a' else range(150,157))] for v in fr),
      w16(drop['mR'])+w16(drop['mL'])+w16(v for p_ in drop['tR'] for v in p_)+w16(v for p_ in drop['tL'] for v in p_),
      bytes(v for k in ('col','mask','shadow') for sz in pad[k] for v in sz), bytes(icon['col']+icon['mask']),
      bytes(v for e in expl for v in e['col']+e['mask']), w16(v for fr in bframes for r in fr for v in r),
      bytes(v for fr in hole for v in fr), open(f'{root}/converted/data/font.bin','rb').read()]
assert len(secs[1])==8*194*208 and len(secs[6])==1280 and len(secs[13])==11*336
P._w('bin','gfx.bin',cgfx(secs))   # not in the manifest: the HTML page draws itself
print(P.write())
