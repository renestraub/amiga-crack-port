#!/usr/bin/env python3
"""Build build/assets/game/ (data, img, sound, stages) and common/bin/font.bin from converted/data/frame_data.json + frame_index.png (made by tools/convert/render_game.py).
Every input through src(): converted/<path>, or its edited copy custom/<path>."""
import os, sys, json, re, io, struct
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from assetlib import Assets, load_jsonc, cgfx, gfx_bytes, src
import numpy as np
from PIL import Image
P=Assets('game')
# drop data from the Back sheet (MakeBlitz): 5 planes x 8000 bytes, 40 bytes per row
B=gfx_bytes('Back')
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
GT=json.load(open(src('tables/game.json')))   # the tables of game.s / Sprites.i (tools/convert/extract_tables.py)
offs=GT['expltable'][:18]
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
# v2 (René 2026-12-10): the C core and the Amiga draw changed copies; icon.json / flash.json / frame_data.json stay the
# original for the HTML reference page.
# Bricks: every 16x8 cell of the Back sheet has colour 0 in column 0 (DrawBlock copies the whole cell, so a black line
# shows between the bricks; there is none between the rows). v2 drops that column and repeats column 8, so the brick
# fills its cell with the 1 pixel bevel all round (light 1 top / left, dark 6 bottom / right).
def widen(t): return [v for r in range(8) for v in t[r*16+1:r*16+9]+t[r*16+8:r*16+16]]
assert all(t[r*16]==0 for t in [flash_frame(d) for d in list(range(2,9))+list(range(150,157))] for r in range(8))
# Life icons (v2): art/game_lives.png, the icon 15x7 (pixel = colour number 0..31, 32 = transparent; made from rows
# 1..7 / columns 1..15 of the original 16x8 icon, René 2026-12-11: without its black pixel at the top of the right cap)
# at the top left of a 32x9 cell, with a drop shadow 2 pixels down right (EHB shadow plane: the mask shifted, without
# the icon itself), so icon + shadow are 17x9; drawn at x 191 - 17 n, y 191 (cg_render.c, Amiga draw_lives)
LIVES_SH=2
_lv=Image.open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'../../art/game_lives.png'))
assert _lv.mode=='P' and _lv.size==(15,7), f'art/game_lives.png: must be an indexed PNG of 15 x 7 (is {_lv.mode} {_lv.size})'
_lv=np.array(_lv,np.uint8)
assert all(v<32 or v==32 for v in _lv.flat), 'art/game_lives.png: colour numbers 0..31, 32 = transparent'
lives={'col':[int(_lv[r,c]) if r<7 and c<15 and _lv[r,c]<32 else 0 for r in range(9) for c in range(32)],
       'mask':[int(r<7 and c<15 and _lv[r,c]<32) for r in range(9) for c in range(32)]}
lives['shadow']=[int(r>=LIVES_SH and c>=LIVES_SH and lives['mask'][(r-LIVES_SH)*32+c-LIVES_SH] and not lives['mask'][r*32+c])
                 for r in range(9) for c in range(32)]
assert not any(lives['shadow'][r*32+c] for r in range(9) for c in range(17,32))
P.json('lives',lives)
FONT=open(src('data/font.bin'),'rb').read()
P.bin('font',FONT,'font.bin',component='common')

# --- v2: the demo level (art/demo_level.txt, René 2026-12-23) -> stages/Demo.raw, 190 bytes as one level of a stage file
def demo_level(path):
    lv=bytearray(190); rows=[]; cols=None
    for n,line in enumerate(open(path),1):
        line=line.split('#')[0].strip()
        if not line: continue
        if line.startswith('colours:'):
            cols=[int(c,16) for c in line[8:].split()]
            assert len(cols)==6 and all(c<0x1000 for c in cols), f'{path}:{n}: 6 colours $RGB'
            continue
        cells=line.split(); assert len(cells)==11, f'{path}:{n}: 11 cells per row (has {len(cells)})'
        row=[]
        for c in cells:
            if c=='.': v=0
            elif c=='X': v=8
            elif c=='E': v=11
            elif c in '123456': v=int(c)
            elif c[0]=='G' and c[1:].isdigit() and 1<=int(c[1:])<=8: v=7+((int(c[1:])&7)<<5)   # hits in bits 5..7, 0 = 8
            elif c[0]=='B' and c[1:].isdigit() and 9<=int(c[1:])<=17: v=int(c[1:])
            else: raise SystemExit(f'{path}:{n}: unknown cell {c!r}')
            row.append(v)
        rows.append(row)
    assert cols and 1<=len(rows)<=16, f'{path}: a colours line and 1..16 grid rows'
    for i,c in enumerate(cols): lv[2+2*i:4+2*i]=c.to_bytes(2,'big')
    for r,row in enumerate(rows): lv[14+r*11:25+r*11]=bytes(row)
    return bytes(lv)
# --- stage files A..O (32 levels x 190 bytes + 64), converted/stages = amiga/data/Stages (Stage_A, _N, _O recovered from the ADF; F/G are
# the 1995 levels, the ADF has filler there)
for L in 'ABCDEFGHIJKLMNO':
    sb=bytearray(open(src(f'stages/Stage_{L}.raw'),'rb').read())
    tbonus=os.environ.get('CRACK_TEST_BONUS')   # bonus tests only, default = original ADF data
    tlevel=os.environ.get('CRACK_TEST_LEVEL')   # tests only (René 2026-12-23): CRACK_TEST_LEVEL=n plays Stage A level n as level 1
    if L=='A' and tlevel:   # or CRACK_TEST_LEVEL=<name>: the test level tools/assets/test_levels/<name>.txt (the demo level's format)
        assert not tbonus, 'CRACK_TEST_LEVEL: not together with CRACK_TEST_BONUS (its row is level 1\'s)'
        if tlevel.isdigit():
            n=int(tlevel)
            assert 1<=n<=32, 'CRACK_TEST_LEVEL: 1..32 or the name of a test level'
            sb[0:190]=sb[(n-1)*190:n*190]
        else:
            tpath=os.path.join(os.path.dirname(os.path.abspath(__file__)),'test_levels',tlevel+'.txt')
            assert os.path.isfile(tpath), f'CRACK_TEST_LEVEL={tlevel}: no {tpath}'
            sb[0:190]=demo_level(tpath)
    if L=='A' and tbonus:   # CRACK_TEST_BONUS="col:type,..." puts bonus bricks into the lowest brick row (row 5) of Stage A level 1 ("all" = types 9..17 in columns 1..9)
        assert list(sb[14+5*11:14+6*11])==[3]*11 and all(v==0 for v in sb[14+6*11:14+176])
        cells=[(1+k,9+k) for k in range(9)] if tbonus=='all' else [tuple(map(int,x.split(':'))) for x in tbonus.split(',')]
        for bcol,btype in cells: sb[14+5*11+bcol]=btype
    P.bin('stages.'+L,bytes(sb),f'Stage_{L}.raw','stages')
P.bin('stages.Demo',demo_level(os.path.join(os.path.dirname(os.path.abspath(__file__)),'../../art/demo_level.txt')),'Demo.raw','stages')
# --- background pictures BackPic1..8 (CopyPic of game.s): one gray PNG 208 x (8*194), value = colour index, + 32-colour palette each
pals=[]; rows=[]; rows_v2=[]
def index_rows(bp):
    planes=[np.unpackbits(np.frombuffer(bytes(bp[p_*5044:(p_+1)*5044]),np.uint8)).reshape(194,208) for p_ in range(5)]
    return sum(planes[p_].astype(np.uint8)<<p_ for p_ in range(5))
# v2: the C core and the Amiga draw the pictures and the frame of art/ (art/README.md: game_pic1..8.png, game_frame.png;
# made once on 2026-12-11 from these originals: left bamboo 1 pixel left, picture from x 32 and up to the top bamboo,
# bamboo openings of the drops closed). The PNG's palette is for viewing only: the colours come from the originals.
def art_png(name,w,h):
    im=Image.open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'../../art',name))
    assert im.mode=='P' and im.size==(w,h), f'art/{name}: must be an indexed PNG of {w} x {h} (is {im.mode} {im.size})'
    a=np.array(im,np.uint8); assert a.max()<32, f'art/{name}: colour numbers 0..31 only (has {a.max()})'
    return a
for n in range(1,9):
    bp=bytearray(gfx_bytes(f'BackPic{n}'))
    rows_v2.append(art_png(f'game_pic{n}.png',208,194))
    for p_ in range(5):
        for r in (1,2):
            o=p_*5044+r*26+2; bp[o:o+22]=bytes(22)          # CopyPic: clear 11 words in rows 1 and 2
    for p_ in range(5):
        for r in range(194): bp[p_*5044+r*26+2]&=0b10011111  # and.b #%10011111 on byte 2 of every row
    pals.append([int.from_bytes(bp[25220+2*i:25222+2*i],'big') for i in range(32)])
    rows.append(index_rows(bp))
bio=io.BytesIO(); Image.fromarray(np.vstack(rows),'L').save(bio,'PNG',optimize=True)
P.json('backpic_palettes',pals); P.png('backpics',bio.getvalue(),'BackPic1-8_index.png')
bio=io.BytesIO(); Image.fromarray(np.vstack(rows_v2),'L').save(bio,'PNG',optimize=True)
P.png('backpics_v2',bio.getvalue(),'BackPic1-8_index_v2.png')   # C core and Amiga (the HTML page: the one above)
# falling bonus sprite (fspr1 of game.s): 11 animation frames, 13 rows each, two words per row (sprite plane A, B: colour = A+2*B -> register 28+colour); frame k starts 60 bytes after frame k-1, frame 0 right after the 4 byte header
brows=GT['fspr1_rows']
bframes=[brows[1+15*k:1+15*k+13] for k in range(11)]; assert len(bframes[10])==13
P.json('bonus',[[list(r) for r in fr] for fr in bframes])
P.json('hiscore_default',load_jsonc(src('data/hiscore_data.jsonc'))['entries'])
# --- enemies (DoLoch / DrawLoch / MoveF2Spr of game.s), one player only (Battle: Sp5 and the bombs are not exported)
# hole: DrawLoch blits 48x7 px (5 planes) from the Back sheet x=272, y=42+8*LochCnt (LochCnt 0..10) to the top border at x=96, y=0
# (destination Screen1+13: the blitter ignores bit 0 of the address -> byte 12); frame 0 = the closed border
hole=[[sum(px(p,42+8*k+r,272+c)<<p for p in range(5)) for r in range(7) for c in range(48)] for k in range(11)]
# flight paths: Datas/Bahn (5120 bytes) is loaded to Bahn1, Bahn2..Bahn10 follow in memory (ds.b sizes of game.s); Bahnen_tabelle picks one of 16
boff={}; o=0
for n,size in enumerate(GT['bahn_sizes'],1):
    boff[f'Bahn{n}']=o; o+=size
bahn=open(src('bin/Bahn.bin'),'rb').read(); assert len(bahn)==o==5120
paths=[boff[n] for n in GT['Bahnen_tabelle']]; lists=GT['Bahnen_tabelle2']; assert len(paths)==len(lists)==16
# enemy types (sp1, sp2, sp3, sp6, sp8): ytest1, ytest2, yhoehe, colour 21, colour 22, hstart, vstart, Speed (-1 = no animation), then the frame list
# frames: sprite words (A,B) per row, yhoehe rows copied to fspr2 (Sprites.i; Kugel is in game.s and is followed by dc.l 0 = an empty row)
shapes=GT['shapes']
# enemy type: (colour 21, colour 22) in the 1995 source -> on the shipped disk
SHIPPED_ENEMY_COLOURS={'sp1':((0xc97,0xfca),(0xa75,0xca8)),'sp2':((0xccc,0x888),(0xaaa,0x666)),'sp3':((0xccc,0xc97),(0xaaa,0xa75)),
                       'sp6':((0x777,0xc97),(0x555,0xa75)),'sp8':((0xccc,0x888),(0xaaa,0x666))}
tnames=[]; kinds=[]
for ln in lists:
    row=[]
    for sp in GT['lists'][ln]:
        if sp not in tnames: tnames.append(sp)
        row.append(tnames.index(sp))
    kinds.append(row)
types=[]
for sp in tnames:
    h=list(GT['enemy_headers'][sp]); assert len(h)==8
    fr=[]
    for f in GT['enemy_frames'][sp][:-1]:
        assert len(shapes[f])>=h[2], (sp,f); fr.append(shapes[f][:h[2]])
    # colours 21/22: the shipped disk's darker values, not the 1995 source's (René 2026-12-05: "Shipped disk"; the
    # rest of the header is identical, docs/game_analysis.md, Enemies). The source values are checked so that a
    # change there is noticed.
    orig,adf=SHIPPED_ENEMY_COLOURS[sp]; assert (h[3],h[4])==orig,(sp,h[3:5]); h[3],h[4]=adf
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
    P.bin('sound.'+n,open(src(f'sound/{n}.wav'),'rb').read(),f'{n}.wav','sound')
P.bin('sound.ClockTick',open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'../../art/clock_tick.wav'),'rb').read(),'ClockTick.wav','sound')   # v2: the warning tick-tock (art/clock_tick.wav, synth_clock.py)
P.json('frame_data',None,'frame_data.json',raw=open(src('data/frame_data.json')).read())
P.png('frame_index',open(src('data/frame_index.png'),'rb').read(),'frame_index.png')
# --- the game screen's graphics for the C renderer (port/core/cg_render.c), one file: "CGFX", version, section count
# (16-bit), then the 32-bit offsets of the sections; words big-endian, pixels as colour indices (one byte each):
#  0 frame picture 320x200 | 1 background pictures 8 x 208x194 | 2 their palettes 8 x 32 words | 3 initial colours
#  32 words | 4 copper events: count, then line (word), register, tag (0, 1 = c1, 2 = c2), tag index, 0, value (word)
#  | 5 colour cycling: n1, end1, n2, end2, list1, list2 (words) | 6 brick tiles 50 x 16x8 (10 + 3 crack tiles of the grey brick + 9 bonus symbols + 4 x 7 crack stages) | 7 flash frames 7 + 7 x 16x8
#  (6, 7: v2 widened, bricks.json)
#  | 8 drops: mask right 15, left 14 words, textures right, left 5 planes x 47 words (v2: unused) | 9 paddles: colours, masks,
#  shadows 6 sizes x 48x8 each | 10 life icon (v2 lives.json): colours, mask, shadow 32x9 | 11 explosion 18 x (colours, mask 48x16) | 12 falling
#  bonus (v2: the symbol coins, bonus_coin.json) 48 pictures x 2 sprites x 16 rows x 2 words | 13 enemy hole 11 x 48x7 | 14 font (10 bytes per character from ' ') | 15 v2
#  magnet paddles: colours 6 sizes x 48x8 (masks, shadows: section 9)
fd=json.load(open(src('data/frame_data.json')))
assert all(t[r*16]==0 for t in fd['tiles'] for r in range(8))
# v2: softer bevel, top / left edge colour 1 ($FFF) -> 2 ($DDD), bottom / right edge 6 ($C97) -> 7 ($777); colours
# 0..7 are the same in every level palette. The flash's white inside the brick stays.
def bevel(t):
    e=lambda r,c,v: 2 if v==1 and (r==0 or c==0) else 7 if v==6 and (r==7 or c==15) else v
    return [e(i>>4,i&15,v) for i,v in enumerate(t)]
bricks={'tiles':[bevel(widen(t)) for t in fd['tiles']],
        'flash':[bevel(widen(flash_frame(d))) for d in list(range(2,9))+list(range(150,157))]}
# v2 (René 2026-12-20): the grey brick (type 7) is flat as the regular bricks (tile 3's edges), no raised trapezoid any more: the
# face in colour 14 (#AAB; colour 17, #BBC, was too light for René), darker than the bonus bricks' face (colour 3). Colour 14 is the
# same in every level; the copper changes it only from picture line 172 on, below the bricks (they end at line 134).
GREY=14
bricks['tiles'][7]=[GREY if v==10 else v for v in bricks['tiles'][3]]
# v2 (René 2026-12-20): cracks on the grey brick (type 7) by the hits it still needs: tiles 10..12 = tile 7 with a crack of
# colour 7 (dark grey, the same in every level palette), growing: 1 = small, 2 = large, 3 = nearly broken. cg_game.h
# cg_brick_tile picks the tile (hits left 1 -> 3, 2..3 -> 2, 4..5 -> 1, more -> tile 7).
CRACK=[[(1,9),(2,8),(3,8),(4,7)],
       [(4,6),(5,6),(6,5),(2,9),(3,10),(3,11)],
       [(1,4),(2,4),(3,3),(4,9),(5,10),(6,10),(5,12),(4,12),(6,13)]]
for k in range(3):
    t=list(bricks['tiles'][7])
    for pts in CRACK[:k+1]:
        for r,c in pts: t[r*16+c]=7
    bricks['tiles'].append(t)
# v2 (René 2026-12-20, items 37 / 38): the bonus bricks (types 9..17) show their bonus: tiles 13..21 = type + 4, a symbol of
# 12 x 6 pixels in colour 7 on the light face (colour 3); both are the same in every level palette. The glint that runs over
# them is drawn by the core / the Amiga (cg_glint_mask). Tile 9 (the original's brick with the cycling bar) is for the HTML page.
BONUS_SYM=[
    ['..#......#..','.###....###.','..#......#..','..#......#..','............','..#......#..'],   # 9 laser: two shots
    ['...##..##...','..########..','..########..','...######...','....####....','.....##.....'],   # 10 extra life: heart
    ['..#......#..','.##......##.','############','############','.##......##.','..#......#..'],   # 11 enlarge: double arrow
    ['...######...','..########..','..##....##..','..##....##..','............','..##....##..'],   # 12 magnet: horseshoe
    ['....####....','...##..##...','...##..##...','...######...','...##..##...','...##..##...'],   # 13 auto paddle: A
    ['.#...##...#.','..#..##..#..','....####....','###.####.###','..#..##..#..','.#...##...#.'],   # 14 row clear: burst
    ['......#####.','..#.......#.','..##......#.','######....#.','..##......#.','..#...#####.'],   # 15 door: arrow into a doorway
    ['.....##.....','....####....','.##.####.##.','####.##.####','####....####','.##......##.'],   # 16 three balls (v2, René 2026-12-23: the same 4 x 4 balls as 17)
    ['............','..##....##..','.####..####.','.####..####.','..##....##..','............'],   # 17 one more ball: two balls (was the second paddle)
]
for sy in BONUS_SYM:
    assert len(sy)==6 and all(len(r)==12 for r in sy)
    bricks['tiles'].append([7 if r==7 or c==15 else 2 if r==0 or c==0 else 7 if 2<=c<14 and sy[r-1][c-2]=='#' else 3
                            for r in range(8) for c in range(16)])
# v2 (René 2026-12-22): a crack step per hit, and not the same crack on every grey brick: tiles 22..49 = CRACK_PATS
# patterns x CRACK_STAGES stages (cg_game.h CG_CRACK_TILE), each = tile 7 with a crack of colour 7 that grows from its
# point of impact: 3..4 rays walking out to the face's edge, two short branches late (no 2 x 2 blob). The pixels in the
# order they grew; stage s shows the first CRACK_FR[s] of them. Made from a fixed seed (the first that gives a crack
# wide and tall enough), so a build always gives the same tiles. Tiles 10..12 stay (the rubble's crack, cg_render.c).
import math, random
CRACK_PATS,CRACK_STAGES=4,7
CRACK_IMP=[(5,3),(10,4),(7,4),(11,3)]   # point of impact (x, y) per pattern
CRACK_FR=[0.15,0.28,0.42,0.56,0.7,0.85,1.0]
def crack_walk(seed,cx,cy):
    R=random.Random(seed)
    order=[(cy,cx)]; seen={(cy,cx)}
    def blob(r,c): return any(all(q in seen for q in ((r+i,c),(r,c+j),(r+i,c+j))) for i in (-1,1) for j in (-1,1))
    n=R.choice((3,4)); a0=R.uniform(0,2*math.pi)
    rays=[[float(cx),float(cy),a0+k*2*math.pi/n+R.uniform(-0.5,0.5)] for k in range(n)]
    alive=list(range(n))
    while alive:
        for k in list(alive):
            x,y,a=rays[k]
            a+=R.uniform(-0.6,0.6)
            dx,dy=math.cos(a),math.sin(a)*0.8
            m=max(abs(dx),abs(dy)); x+=dx/m; y+=dy/m
            rays[k]=[x,y,a]
            c,r=int(round(x)),int(round(y))
            if not(1<=c<=14 and 1<=r<=6): alive.remove(k); continue
            if (r,c) in seen or blob(r,c): continue
            seen.add((r,c)); order.append((r,c))
    for b in range(2):   # late branches from the outer half
        r,c=order[R.randint(len(order)//2,len(order)-1)]
        dr,dc=R.choice((-1,1)),R.choice((-1,1))
        for i in range(R.randint(2,3)):
            r+=dr if R.random()<0.6 else 0; c+=dc
            if not(1<=c<=14 and 1<=r<=6) or (r,c) in seen or blob(r,c): break
            seen.add((r,c)); order.append((r,c))
    return order
def crack_good(o):
    cs=[c for r,c in o]; rs=[r for r,c in o]
    return 20<=len(o)<=30 and max(cs)-min(cs)>=9 and max(rs)-min(rs)>=4
for cx,cy in CRACK_IMP:
    o=next(o for o in (crack_walk(sd*7+cx,cx,cy) for sd in range(1,999)) if crack_good(o))
    for f in CRACK_FR:
        t=list(bricks['tiles'][7])
        for r,c in o[:max(2,round(len(o)*f))]: t[r*16+c]=7
        bricks['tiles'].append(t)
assert len(bricks['tiles'])==22+CRACK_PATS*CRACK_STAGES
P.json('bricks',bricks)
# v2 (item 7): the falling bonus shows its type: a round 16 x 16 coin with the brick's symbol ('bonus', the original's coin,
# is now for the HTML page only), which turns all the time: pictures of 16, 14 .. 2 px width, the symbol squeezed with the
# coin (cg_game.c cg_fall_pic). 15 colours = two attached hardware sprites on the Amiga (4 / 5): pixel = colour - 16. Colours: 30 outline and
# symbol (dark in every level palette), 17 face (the same in every level), 31 the ring (the copper's colour cycling).
# bonus_coin.json = the sprites' words: 48 pictures (types 9..17 x widths 16, 14, 12, 10, 8, then for all types 6, 4 and 2 px) x (16 rows x planes 0, 1 for
# the even sprite, 16 rows x planes 2, 3 for the odd one)
assert all(p_[17]==pals[0][17] for p_ in pals)
def squeeze(row,n):   # a symbol row of 12 pixels in n: a pixel is set when at least 40 % of it is covered
    k=12/n
    return [sum(max(0,min(c+1,(i+1)*k)-max(c,i*k)) for c in range(12) if row[c]=='#')>=0.4*k-1e-9 for i in range(n)]
def bonus_coin(w,sy=None):
    n=w-4   # the symbol's width
    sq=[squeeze(r,n) for r in sy] if sy else None
    def inside(x,y,r):   # the ellipse w x 16, r px smaller on every side
        a,b=w/2-r,8-r
        return a>0 and ((x-7.5)/a)**2+((y-7.5)/b)**2<=(1.005 if w==16 else 1.02)
    def pix(x,y):
        if w==2: return 0 if x not in (7,8) else 31-16 if 1<=y<15 else 30-16
        if not inside(x,y,0): return 0
        if not inside(x,y,1): return 30-16
        if w<=4 or not inside(x,y,2): return 31-16
        return 30-16 if sy and 5<=y<11 and 8-n//2<=x<8+n//2 and sq[y-5][x-8+n//2] else 17-16
    return [sum((pix(x,y)>>pl&1)<<(15-x) for x in range(16)) for p0 in (0,2) for y in range(16) for pl in (p0,p0+1)]
bcoin=[bonus_coin(w,sy) for sy in BONUS_SYM for w in (16,14,12,10,8)]+[bonus_coin(w) for w in (6,4,2)]
assert len(bcoin)==48
P.json('bonus_coin',bcoin)
fi=art_png('game_frame.png',320,200)   # v2 frame (art/)
bio=io.BytesIO(); Image.fromarray(fi,'L').save(bio,'PNG',optimize=True)
P.png('frame_index_v2',bio.getvalue(),'frame_index_v2.png')
w16=lambda vs: b''.join(struct.pack('>H',v&0xffff) for v in vs)
# v2 magnet (hold bonus 12) indicator (René 2026-12-11): while the bonus is on, the paddle's ends are blue (left) and
# red (right), as on a magnet: each end with its ring (left columns 0..4, right the last 4) in a light and a dark shade
# (the paddle's light colours 1, 4, 17 -> light, 6, 7 -> dark). Colours 9..12: the brick row colours, which nothing
# uses below the bricks (no picture, frame or bob has colours 8..15 there); four copper events set them at the paddle's
# top row (y 181). magnet.json: the events and the paddles' colours for port/tools/amiga/make_gamedata.py.
MAG_Y=181
MAG_COL={9:0x6AF,10:0x24A,11:0xF66,12:0xA22}   # blue light, dark; red light, dark
# item 50 (René 2026-12-11): while the magnet is armed (it would catch now: the button held, cg_magnet_armed) the ends
# glow brighter. Events tagged 'arm' (kind 4 in gfx.bin) after the plain ones on the same line: the renderer applies
# them only while armed; the Amiga writes its four magnet copper slots every frame (magnet.json 'armed').
MAG_ARMED={9:0xADF,10:0x58F,11:0xFBB,12:0xF44}
# v2 laser (bonus 9, René 2026-12-23): the laser draws the same paddle picture (no narrower laser paddle, no gun
# pixel), its ends in a hot orange (both ends alike), at each shot a bright flash fading in 4 frames (cg_laser_flash).
# Events tagged 'las' (kind 5: replace while the laser is on) and 'lfl' (kind 6: mixed in by the flash level) after
# the armed ones; the Amiga writes them into the magnet's four copper slots (magnet.json 'laser', 'flash').
LAS_COL={9:0xFA4,10:0xC52,11:0xFA4,12:0xC52}     # light, dark; the same on the right
LAS_FLASH={9:0xFFE,10:0xFD8,11:0xFFE,12:0xFD8}
def magnet_paddle(col,mask):
    w=max(c+1 for r in range(8) for c in range(48) if mask[r*48+c])
    def m(r,c,v):
        if not mask[r*48+c] or 4<c<w-4: return v
        light=v in (1,4,17)
        return (9 if light else 10) if c<=4 else (11 if light else 12)
    return [m(i//48,i%48,v) for i,v in enumerate(col)]
padmag=[magnet_paddle(pad['col'][s],pad['mask'][s]) for s in range(6)]
mag_events=[{'line':MAG_Y,'reg':r,'val':v,'tag':None} for r,v in sorted(MAG_COL.items())]
arm_events=[{'line':MAG_Y,'reg':r,'val':v,'tag':['arm',i]} for i,(r,v) in enumerate(sorted(MAG_ARMED.items()))]
las_events=[{'line':MAG_Y,'reg':r,'val':v,'tag':['las',i]} for i,(r,v) in enumerate(sorted(LAS_COL.items()))]
lfl_events=[{'line':MAG_Y,'reg':r,'val':v,'tag':['lfl',i]} for i,(r,v) in enumerate(sorted(LAS_FLASH.items()))]
assert sorted(MAG_ARMED)==sorted(MAG_COL)==sorted(LAS_COL)==sorted(LAS_FLASH)
v2_events=mag_events+arm_events+las_events+lfl_events
events=sorted(fd['events']+v2_events,key=lambda e:e['line'])   # stable: the original order within a line
assert [e for e in events if e not in v2_events]==fd['events']
P.json('magnet',{'events':mag_events,'armed':[e['val'] for e in arm_events],'laser':[e['val'] for e in las_events],
                 'flash':[e['val'] for e in lfl_events],'paddle_col':padmag})
evb=struct.pack('>H',len(events))
for e in events:
    t,ti=(0,0) if e['tag'] is None else ({'c1':1,'c2':2,'arm':4,'las':5,'lfl':6}[e['tag'][0]],e['tag'][1])
    evb+=struct.pack('>HBBBBH',e['line'],e['reg'],t,ti,0,e['val']&0xffff)
secs=[fi.tobytes(), np.vstack(rows_v2).astype(np.uint8).tobytes(), w16(v for p_ in pals for v in p_), w16(fd['init'][:32]), evb,
      struct.pack('>4H',len(fd['list1']),fd['end1'],len(fd['list2']),fd['end2'])+w16(fd['list1'])+w16(fd['list2']),
      bytes(v for t in bricks['tiles'] for v in t), bytes(v for fr in bricks['flash'] for v in fr),
      w16(drop['mR'])+w16(drop['mL'])+w16(v for p_ in drop['tR'] for v in p_)+w16(v for p_ in drop['tL'] for v in p_),
      bytes(v for k in ('col','mask','shadow') for sz in pad[k] for v in sz), bytes(lives['col']+lives['mask']+lives['shadow']),
      bytes(v for e in expl for v in e['col']+e['mask']), w16(v for t in bcoin for v in t),
      bytes(v for fr in hole for v in fr), FONT, bytes(v for sz in padmag for v in sz)]
assert len(secs[1])==8*194*208 and len(secs[6])==50*128 and len(secs[13])==11*336
P._w('bin','gfx.bin',cgfx(secs))   # not in the manifest: the HTML page draws itself
print(P.write())
