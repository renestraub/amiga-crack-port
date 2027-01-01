#!/usr/bin/env python3
"""Build build/assets/game/ (data, img, sound, stages) and common/bin/font.bin from converted/data/frame_data.json + frame_index.png (made by tools/convert/render_game.py).
Every input through src(): converted/<path>, or its edited copy custom/<path>."""
import os, sys, json, io, struct
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from assetlib import Assets, load_jsonc, cgfx, gfx_bytes, src
import levels
from bonus_sym import BONUS_SYM, bonus_tile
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

# --- stage files A..O (32 levels x 190 bytes + 64) from the level JSON (tools/assets/levels.py, v2 2026-12-24):
# converted/stages/Stage_<L>.json = amiga/data/Stages (Stage_A, _N, _O recovered from the ADF; F/G are the 1995 levels,
# the ADF has filler there); the demo level and the test levels in the same format
HERE=os.path.dirname(os.path.abspath(__file__))
for L in 'ABCDEFGHIJKLMNO':
    sb=bytearray(levels.stage_bytes(src(f'stages/Stage_{L}.json')))
    tbonus=os.environ.get('CRACK_TEST_BONUS')   # bonus tests only, default = original ADF data
    tlevel=os.environ.get('CRACK_TEST_LEVEL')   # tests only (René 2026-12-23): CRACK_TEST_LEVEL=n plays Stage A level n as level 1
    if L=='A' and tlevel:   # or CRACK_TEST_LEVEL=<name>: the test level tools/assets/test_levels/<name>.json (level JSON)
        assert not tbonus, 'CRACK_TEST_LEVEL: not together with CRACK_TEST_BONUS (its row is level 1\'s)'
        if tlevel.isdigit():
            n=int(tlevel)
            assert 1<=n<=32, 'CRACK_TEST_LEVEL: 1..32 or the name of a test level'
            sb[0:190]=sb[(n-1)*190:n*190]
        else:   # a test level (level 1) or a test set (several of Stage A's levels; one without "grid" keeps its bricks)
            tpath=os.path.join(HERE,'test_levels',tlevel+'.json')
            assert os.path.isfile(tpath), f'CRACK_TEST_LEVEL={tlevel}: no {tpath}'
            for n,lb in levels.test_levels(tpath):
                if lb is not None: sb[(n-1)*190:n*190]=lb
    if L=='A' and tbonus:   # CRACK_TEST_BONUS="col:type,..." puts bonus bricks into the lowest brick row (row 5) of Stage A level 1 ("all" = types 9..18 in columns 1..10)
        assert list(sb[14+5*11:14+6*11])==[3]*11 and all(v==0 for v in sb[14+6*11:14+176])
        cells=[(1+k,9+k) for k in range(10)] if tbonus=='all' else [tuple(map(int,x.split(':'))) for x in tbonus.split(',')]
        for bcol,btype in cells: sb[14+5*11+bcol]=btype
    assert sb[levels.STG2_AT:levels.STG2_AT+4]!=b'STG2', f'Stage_{L}: its tail would read as the new stage form'
    P.bin('stages.'+L,bytes(sb),f'Stage_{L}.raw','stages')
# v2 (René 2027-01-01): the start stage, the game's Stage F (CG_STAGES; the HTML pages keep the converted F) ->
# stages/Start.raw in the new stage form (16 levels; tools/assets/levels.py), its levels' enemies into enemy.bin
START_STAGE=os.path.join(HERE,'../../art/stages/stage_start.json')
START_NO=5   # the stage index of F in the game (cg_game.h CG_STAGES)
P.bin('stages.Start',levels.stage_bytes(START_STAGE),'Start.raw','stages')
# v2: the demo level (art/demo_level.json, René 2026-12-23) -> stages/Demo.raw, 190 bytes as one level of a stage file
P.bin('stages.Demo',levels.one_level_bytes(os.path.join(HERE,'../../art/demo_level.json')),'Demo.raw','stages')
# --- background pictures (CopyPic of game.s): one gray PNG 208 x (12*194), value = colour index, + 32-colour palette each.
# v2: art/game_pic1..12.png (art/README.md), also on the HTML page.
# The pictures' own colours (PIC_COLS) come from the PNG's palette, the other colour registers from frame_data.json.
PICS=12                                     # cg_game.h CG_PICS, game_demo.html NPICS
PIC_COLS=[16,19,20,*range(23,31)]
def art_palette(name,base):
    p=Image.open(os.path.join(HERE,'../../art',name)).getpalette(); out=list(base)
    for i in PIC_COLS:
        r,g,b=p[3*i:3*i+3]; assert r%17==g%17==b%17==0, f'art/{name}: colour {i} is no 12 bit colour'
        out[i]=(r//17)<<8|(g//17)<<4|b//17
    return out
def art_png(name,w,h):
    im=Image.open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'../../art',name))
    assert im.mode=='P' and im.size==(w,h), f'art/{name}: must be an indexed PNG of {w} x {h} (is {im.mode} {im.size})'
    a=np.array(im,np.uint8); assert a.max()<32, f'art/{name}: colour numbers 0..31 only (has {a.max()})'
    return a
pics=[]
for n in range(1,PICS+1):
    a=art_png(f'game_pic{n}.png',208,194); used=set(np.unique(a).tolist())
    assert used<={0,1,2,3,4,6,7,17,18,*PIC_COLS}, f'art/game_pic{n}.png: colours {sorted(used)}: 5, 8..15, 21, 22 and 31 change during the game'
    pics.append(a)
_init=json.load(open(src('data/frame_data.json')))['init'][:32]
pals=[art_palette(f'game_pic{n}.png',_init) for n in range(1,PICS+1)]
bio=io.BytesIO(); Image.fromarray(np.vstack(pics),'L').save(bio,'PNG',optimize=True)
P.json('backpic_palettes',pals); P.png('backpics',bio.getvalue(),'game_pics_index.png')
# falling bonus sprite (fspr1 of game.s): 11 animation frames, 13 rows each, two words per row (sprite plane A, B: colour = A+2*B -> register 28+colour); frame k starts 60 bytes after frame k-1, frame 0 right after the 4 byte header
brows=GT['fspr1_rows']
bframes=[brows[1+15*k:1+15*k+13] for k in range(11)]; assert len(bframes[10])==13
P.json('bonus',[[list(r) for r in fr] for fr in bframes])
_hd=load_jsonc(src('data/hiscore_data.jsonc'))
assert _hd.get('version')==1, 'data/hiscore_data.jsonc: not version 1'
P.json('hiscore_default',_hd['entries'])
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
# v2 enemies (docs/ENEMIES_V2.md, tools/assets/enemies.json): a block after the original's frames (the core finds it at
# the end of the last type's frames). Big-endian; offsets from the block's start:
#   'FOE3', ntypes, npaths, types offset, paths offset, casts offset, test offset, the loop breaker's type and path,
#     the helper's type and path (0xFFFF = none), then for EASY, NORMAL, HARD its bricks (it comes when no more
#     breakable ones are left; 0 = no helper on that difficulty) and wait (frames of play after that) (words; v2
#     2026-12-30: 'FOE1' had no helper; v2 2026-12-31: 'FOE3', 'FOE2' had one bricks and wait for a difficulty mask)
#   type (13 words): w, h, nframes (+ cracks), anim, hp, body e, body r, speed (1/16 px per frame), flags (1 = the
#     loop breaker, 2 = crack pictures after its frames (a roller, animated only while it moves; all
#     its pictures three times: straight, looking left, looking right), 4 = poses: frames 0, 1
#     glide, 2 wind-up, 3 its flash, 4 swoop (the AIM segment picks them), 8 = the pull (the wisp: frames 0..3 flicker,
#     4, 5 its wide halo while it pulls a ball), 32 = the mason (the beetle: frames 0, 1
#     walk, 2, 3 work, 4..7 the same facing left; BUILD)), colours 1..3 ($RGB), frames offset; a frame = per 16 px column group h rows of 2 words (A, B)
#   paths: per path a word offset; a path = nseg, then nseg segments of 14 bytes: op, 0, 6 words (FOE_* in cg_game.c)
#     (MAGNET: the helper wisp, v2 2026-12-31)
#   casts: EASY, NORMAL, HARD: n, then n x (type, path) bytes
#   frames, then (last, so a test can append its own) test: the difficulty (0xFFFF = the menu's; a game started at
#     Stage A level 1), count, then count entries: stage << 8 | level (the test levels' Stage A = 0: their level 1..32; v2 2027-01-01
#     the start stage's levels as well, Stage F = 5), n (0xFFFF = the cast), flags (1 = "loop": the
#     loop breaker due from the launch; 2 = the level's own cast: picked at random, the difficulty's gap and number at
#     once, the helper; 16 << difficulty = the entry is for that difficulty only, none = all; bits 8..15: the own cast's
#     first enemy after so many s, 0 = the gap), n x (type, path, always, 0) bytes: CRACK_TEST_LEVEL=<name> with the
#     levels' "enemies" (a list: a test list, each at once; v2 2027-01-01, a dict {"NORMAL": [...], "HARD": [...]}: the
#     own cast per difficulty, with "first") / "loop" / "difficulty" (test levels and test sets only,
#     tools/assets/levels.py)
def foe_block(tlevel_obj,start_obj):
    E=load_jsonc(os.path.join(HERE,'enemies.json'))
    tnames=list(E['types']); pnames=list(E['paths'])
    OPS={'MOVE':1,'ARC':2,'HOVER':3,'PATROL':4,'SHADOW':5,'JUMP':6,'LEAVE':7,'AIM':8,'WISP':9,'BUILD':10,'MAGNET':11}
    FIX=16; ATURN=4096; SOLID_Y=134
    def amiga(rgb): return ((rgb[0]+8)//17<<8)|((rgb[1]+8)//17<<4)|((rgb[2]+8)//17)
    types=[]; frames=bytearray()
    for n in tnames:
        t=E['types'][n]; w,h=t['w'],t['h']; nf=(t['frames']+t.get('cracks',0))*(3 if t.get('looks') else 1)
        im=Image.open(os.path.join(HERE,'../../art',t['art']))
        assert im.mode=='P' and im.size==(w*nf,h), f"art/{t['art']}: an indexed PNG of {w*nf} x {h} ({nf} frames of {w} x {h})"
        a=np.array(im,np.uint8); assert a.max()<=3, f"art/{t['art']}: colours 0 (transparent) .. 3 only"
        pal=im.getpalette(); cols=[amiga(pal[3*i:3*i+3]) for i in (1,2,3)]
        assert w<=32 and h<=32, n
        assert bool(t.get('cracks'))==bool(t.get('looks')) and (not t.get('cracks') or (t['frames'],t['cracks'])==(4,t['hp'])), f'{n}: "cracks" (one per hit point) and "looks" go together, with 4 frames'
        assert not t.get('poses') or (t['frames']==5 and not t.get('cracks')), f'{n}: "poses" needs 5 frames, no cracks'
        assert not t.get('pull') or (t['frames']==6 and not t.get('cracks')), f'{n}: "pull" needs 6 frames, no cracks'
        assert not t.get('mason') or (t['frames']==4 and not t.get('cracks')), f'{n}: "mason" needs 4 frames, no cracks'
        if t.get('mason'):   # the frames facing right, then the same mirrored (facing left)
            k=t['frames']; m=a[:,::-1]
            a=np.concatenate([a]+[m[:,(k-1-j)*w:(k-j)*w] for j in range(k)],axis=1); nf=2*k
        types.append((n,t,nf,cols,len(frames)))
        for f in range(nf):
            for s in range(0,w,16):
                for y in range(h):
                    A=B=0
                    for x in range(16):
                        v=int(a[y,f*w+s+x]) if s+x<w else 0
                        A|=(v&1)<<(15-x); B|=(v>>1)<<(15-x)
                    frames+=struct.pack('>HH',A,B)
    def seg(op,args,where):
        if op=='ARC':
            cx,cy,r,deg,turns=args   # the angle's rate per frame from the speed of the type flying it, at run time (foe_seg)
            assert cy+r<SOLID_Y and cy-r>=8, f'{where}: ARC reaches y {cy+r} (solid only above y {SOLID_Y})'
            a0=round(deg*ATURN/360)%ATURN; da=round(turns*ATURN)
            return [cx*FIX,cy*FIX,r,a0,da,0]
        if op=='MOVE':
            x,y=args; assert 32<=x<=207 and y<SOLID_Y, f'{where}: MOVE to {x},{y}'
            return [x*FIX,y*FIX,0,0,0,0]
        if op=='HOVER': return [args[0],0,0,0,0,0]
        if op=='PATROL':
            x0,x1,y,stop,fr=args; assert y<SOLID_Y, where
            return [x0*FIX,x1*FIX,y*FIX,stop,fr,0]
        if op=='SHADOW':
            x0,x1,y,fr=args; assert y<SOLID_Y, where
            return [x0*FIX,x1*FIX,y*FIX,fr,0,0]
        if op=='JUMP':
            to,lo,hi=args; assert 0<=to and lo<=hi, where
            return [to,lo,hi,0,0,0]
        if op=='AIM':   # wind-up frames, then a swoop at the ball (px per frame, its y at most ymax), back to the start
            wind,spd,ymax=args; assert ymax<SOLID_Y and wind>0 and spd>0, where
            return [wind,round(spd*FIX),ymax*FIX,0,0,0]
        if op=='WISP':   # the wisp: drifts from brick to brick among those left, below px under them, for frames
            fr,below=args; assert fr>0 and 8<=below<=24, where
            return [fr,below*FIX,0,0,0,0]
        if op=='MAGNET':   # the helper wisp (René 2026-12-31): sits on the lowest brick nearest the paddle and pulls, for frames
            fr,=args; assert fr>0, where
            return [fr,0,0,0,0,0]
        if op=='BUILD':   # the mason beetle: to a gap next to bricks, builds a 1-hit brick there in frames
            fr,=args; assert fr>0, where
            return [fr,0,0,0,0,0]
        if op=='LEAVE': return [0]*6
        raise SystemExit(f'{where}: unknown segment {op}')
    pdata=[]
    for pn in pnames:
        segs=E['paths'][pn]; b=struct.pack('>H',len(segs))
        for i,s in enumerate(segs):
            vals=seg(s[0],s[1:],f'{pn} {i}')
            if s[0]=='JUMP': assert vals[0]<i, f'{pn} {i}: JUMP back only'
            b+=struct.pack('>BB6h',OPS[s[0]],0,*vals)
        pdata.append(b)
    def cast(lst):
        return struct.pack('>H',len(lst))+bytes(v for tn,pn in lst for v in (tnames.index(tn),pnames.index(pn)))
    casts=b''.join(cast(E['casts'][d]) for d in ('EASY','NORMAL','HARD'))
    diff=0xffff; entries=b''; count=0
    # the levels of a test level / test set (Stage A), then the start stage's (Stage F): the entry's level word =
    # stage << 8 | level (A = 0: a test entry's number is its level)
    for si,lv in [(0,lv) for lv in tlevel_obj or []]+[(START_NO,lv) for lv in start_obj]:
        where=f"test level {lv['level']}" if si==0 else f"start stage level {lv['level']}"
        lw=si<<8|lv['level']
        d=lv.get('difficulty')
        if d is not None:
            assert d in ('EASY','NORMAL','HARD'), f'{where}: difficulty {d!r}'
            diff=('EASY','NORMAL','HARD').index(d)
        if 'enemies' not in lv and not lv.get('loop'): continue
        if isinstance(lv.get('enemies'),dict):   # v2 (René 2027-01-01): the level's own cast per difficulty (the start stage)
            first=lv.get('first',0)   # its first enemy after first s (0: the difficulty's gap)
            assert isinstance(first,int) and 0<=first<=255, f'{where}: first 0..255 s'
            for dn,lst in lv['enemies'].items():
                assert dn in ('EASY','NORMAL','HARD'), f'{where}: enemies of {dn!r}'
                own=[]
                for e in lst:
                    assert set(e)<={'type','path'} and e['type'] in tnames and e['path'] in pnames, f'{where}: enemy {e}'
                    own.append((tnames.index(e['type']),pnames.index(e['path'])))
                assert len(own)<=16, f'{where}: at most 16 in a cast'
                flags=(1 if lv.get('loop') else 0)|2|(16<<('EASY','NORMAL','HARD').index(dn))|(first<<8)
                entries+=struct.pack('>HHH',lw,len(own),flags)+b''.join(bytes([t,p,0,0]) for t,p in own)
                count+=1
            continue
        assert 'first' not in lv, f'{where}: "first" only with the enemies per difficulty'
        forced=None   # None: the cast; [] (an empty "enemies"): no enemies but the loop breaker
        if 'enemies' in lv:
            forced=[]
            for e in lv['enemies']:
                assert e['type'] in tnames and e['path'] in pnames, f'{where}: enemy {e}'
                forced.append((tnames.index(e['type']),pnames.index(e['path']),1 if e.get('always') else 0))
            assert len(forced)<=2, f'{where}: at most 2 enemies'
        flags=1 if lv.get('loop') else 0
        entries+=struct.pack('>HHH',lw,0xffff if forced is None else len(forced),flags)+b''.join(bytes([t,p,al,0]) for t,p,al in forced or [])
        count+=1
    test=struct.pack('>HH',diff,count)+entries
    lt=[n for n in tnames if E['types'][n].get('loop_breaker')]
    assert len(lt)==1 and 'loop' in pnames, 'enemies.json: one type with "loop_breaker" and the path "loop"'
    H=E.get('helper')
    if H:
        assert H['type'] in tnames and H['path'] in pnames, f'enemies.json helper: {H}'
        assert all(d in ('EASY','NORMAL','HARD') for d in H['when']), f"enemies.json helper: difficulties {list(H['when'])}"
        hw=[]
        for d in ('EASY','NORMAL','HARD'):   # bricks 0: no helper on that difficulty
            w=H['when'].get(d,{'bricks':0,'wait':0})
            assert 1<=w['bricks']<=176 and 0<=w['wait']<=30000 or w['bricks']==0, f'enemies.json helper {d}: bricks 1..176, wait 0..30000 frames'
            hw+=[w['bricks'],w['wait']]
        helper=(tnames.index(H['type']),pnames.index(H['path']),*hw)
    else: helper=(0xffff,0xffff,0,0,0,0,0,0)
    o_types=36; o_paths=o_types+26*len(types); o_pdata=o_paths+2*len(pdata)
    poffs=[]; o=o_pdata
    for b in pdata: poffs.append(o); o+=len(b)
    o_casts=o; o_frames=o_casts+len(casts); o_test=o_frames+len(frames)
    blk=bytearray(b'FOE3'+struct.pack('>16H',len(types),len(pdata),o_types,o_paths,o_casts,o_test,tnames.index(lt[0]),pnames.index('loop'),*helper))
    for n,t,nf,cols,fo in types:
        e,r=t['body']
        blk+=struct.pack('>13H',t['w'],t['h'],nf,t['anim'],t['hp'],e,r,round(t['speed']*FIX),
                         (1 if t.get('loop_breaker') else 0)|(2 if t.get('cracks') else 0)|(4 if t.get('poses') else 0)|(8 if t.get('pull') else 0)|(32 if t.get('mason') else 0),
                         *cols,o_frames+fo)
    blk+=b''.join(struct.pack('>H',p) for p in poffs)+b''.join(pdata)+casts+frames+test
    assert len(blk)<0x8000
    assert o_frames%2==0, 'enemy.bin: the v2 frames at an even offset (the Amiga copies them as words, game.c foe_sprite)'
    for n,t,nf,cols,fo in types:   # the Amiga: sprites 2 + 3 (game.c foe_sprites, FOE_HMAX)
        assert t['w']<=32 and t['h']<=16, f'enemies.json {n}: at most 32 x 16 px (the Amiga: two sprites, 16 rows)'
    return bytes(blk)
tlevel_name=os.environ.get('CRACK_TEST_LEVEL')
tlevel_obj=None
if tlevel_name and not tlevel_name.isdigit():
    tlevel_obj=levels.load(os.path.join(HERE,'test_levels',tlevel_name+'.json'))['levels']
assert len(eb)%2==0, 'enemy.bin: the v2 block at an even offset (the Amiga reads it as words)'
eb+=foe_block(tlevel_obj,levels.load(START_STAGE)['levels'])
P.bin('enemy_bin',bytes(eb),'enemy.bin')
P.bin('bahn',bahn,'Bahn.raw')
for n in ['BallStein','BallHolz','BallStock','StockZerfall','Harve','Schuss','ScoreSound','SpritePlopp']:   # SoundFX samples used by the ported events (8 bit unsigned WAV, 19705 Hz = period 180)
    P.bin('sound.'+n,open(src(f'sound/{n}.wav'),'rb').read(),f'{n}.wav','sound')
P.bin('sound.ClockTick',open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'../../art/clock_tick.wav'),'rb').read(),'ClockTick.wav','sound')   # v2: the warning tick-tock (art/clock_tick.wav, synth_clock.py)
P.json('frame_data',None,'frame_data.json',raw=open(src('data/frame_data.json')).read())
P.png('frame_index',open(src('data/frame_index.png'),'rb').read(),'frame_index.png')
# --- the game screen's graphics for the C renderer (port/core/cg_render.c), one file: "CGFX", version, section count
# (16-bit), then the 32-bit offsets of the sections; words big-endian, pixels as colour indices (one byte each):
#  0 frame picture 320x200 | 1 background pictures 12 x 208x194 | 2 their palettes 12 x 32 words | 3 initial colours
#  32 words | 4 copper events: count, then line (word), register, tag (0, 1 = c1, 2 = c2), tag index, 0, value (word)
#  | 5 colour cycling: n1, end1, n2, end2, list1, list2 (words) | 6 brick tiles 51 x 16x8 (10 + 3 crack tiles of the grey brick + 10 bonus symbols + 4 x 7 crack stages) | 7 flash frames 7 + 7 x 16x8
#  (6, 7: v2 widened, bricks.json)
#  | 8 drops: mask right 15, left 14 words, textures right, left 5 planes x 47 words (v2: unused) | 9 paddles: colours, masks,
#  shadows 6 sizes x 48x8 each | 10 life icon (v2 lives.json): colours, mask, shadow 32x9 | 11 explosion 18 x (colours, mask 48x16) | 12 falling
#  bonus (v2: the symbol coins, bonus_coin.json) 53 pictures x 2 sprites x 16 rows x 2 words | 13 enemy hole 11 x 48x7 | 14 font (10 bytes per character from ' ') | 15 v2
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
# v2 (René 2026-12-20, items 37 / 38): the bonus bricks (types 9..18) show their bonus: tiles 13..22 = type + 4, a symbol of
# 12 x 6 pixels in colour 7 on the light face (colour 3); both are the same in every level palette. The glint that runs over
# them is drawn by the core / the Amiga (cg_glint_mask). Tile 9 (the original's brick with the cycling bar) is for the HTML page.
for sy in BONUS_SYM: bricks['tiles'].append(bonus_tile(sy))   # tools/assets/bonus_sym.py
# v2 (René 2026-12-22): a crack step per hit, and not the same crack on every grey brick: tiles 23..50 = CRACK_PATS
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
assert len(bricks['tiles'])==13+len(BONUS_SYM)+CRACK_PATS*CRACK_STAGES
P.json('bricks',bricks)
# v2 (item 7): the falling bonus shows its type: a round 16 x 16 coin with the brick's symbol ('bonus', the original's coin,
# is now for the HTML page only), which turns all the time: pictures of 16, 14 .. 2 px width, the symbol squeezed with the
# coin (cg_game.c cg_fall_pic). 15 colours = two attached hardware sprites on the Amiga (4 / 5): pixel = colour - 16. Colours: 30 outline and
# symbol (dark in every level palette), 17 face (the same in every level), 31 the ring (the copper's colour cycling).
# bonus_coin.json = the sprites' words: 53 pictures (types 9..18 x widths 16, 14, 12, 10, 8, then for all types 6, 4 and 2 px) x (16 rows x planes 0, 1 for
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
assert len(bcoin)==5*len(BONUS_SYM)+3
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
secs=[fi.tobytes(), np.vstack(pics).astype(np.uint8).tobytes(), w16(v for p_ in pals for v in p_), w16(fd['init'][:32]), evb,
      struct.pack('>4H',len(fd['list1']),fd['end1'],len(fd['list2']),fd['end2'])+w16(fd['list1'])+w16(fd['list2']),
      bytes(v for t in bricks['tiles'] for v in t), bytes(v for fr in bricks['flash'] for v in fr),
      w16(drop['mR'])+w16(drop['mL'])+w16(v for p_ in drop['tR'] for v in p_)+w16(v for p_ in drop['tL'] for v in p_),
      bytes(v for k in ('col','mask','shadow') for sz in pad[k] for v in sz), bytes(lives['col']+lives['mask']+lives['shadow']),
      bytes(v for e in expl for v in e['col']+e['mask']), w16(v for t in bcoin for v in t),
      bytes(v for fr in hole for v in fr), FONT, bytes(v for sz in padmag for v in sz)]
assert len(secs[1])==PICS*194*208 and len(secs[6])==51*128 and len(secs[13])==11*336
P._w('bin','gfx.bin',cgfx(secs))   # not in the manifest: the HTML page draws itself
print(P.write())
