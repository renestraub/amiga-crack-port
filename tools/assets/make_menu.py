#!/usr/bin/env python3
"""Build build/assets/menu/ and common/bin/font.bin from converted/gfx/MenuGfx.png, menu_copper.json and the Font data."""
import os, sys, json, io, numpy as np
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
from assetlib import Assets, cgfx, gfx_bytes, src
import struct
from PIL import Image
dec=gfx_bytes('MenuGfx')
H,PL=256,40*256
planes=[np.unpackbits(np.frombuffer(dec[i*PL:(i+1)*PL],np.uint8)).reshape(H,320) for i in range(5)]
idx=sum(planes[i].astype(np.uint8)<<i for i in range(5))
b=io.BytesIO(); Image.fromarray(idx,'L').save(b,'PNG',optimize=True)
cop=json.load(open(src('data/menu_copper.json')))
FONT=open(src('data/font.bin'),'rb').read()
ev=[{'line':e['line'],'reg':e['reg'],'color':e['color'],'label':e['label']} for e in cop['copper_events']]
P=Assets('menu')
P.png('pic',b.getvalue(),'menu_index.png'); P.json('palette',cop['palette'],'palette.json'); P.json('copper',ev,'copper.json')
P.bin('font',FONT,'font.bin',component='common')
# v2: the stage letter A..O in the menu's own font (instead of the sprite with the game font), from the hand-editable
# sheet art/menu_stage_letters.png (art/README.md): 15 cells of 24 x 11 pixels, a cell = screen x 236..259, rows
# 81..91; colour 27 = the letter, 0 = its shadow, 32 = transparent. Packed per letter STAGE_ROWS rows, each 3 letter
# words then 3 shadow words, bit 15 of word 0 = x STAGE_X (keep in step with port/core/cg_menu.h CG_MENU_STAGE_*).
STAGE_X, STAGE_Y, STAGE_ROWS, STAGE_W = 224, 81, 11, 3
CELL_W, CELL_X = 24, 236
def stage_letters():
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../art/menu_stage_letters.png')
    img = Image.open(path)
    assert img.mode == 'P' and img.size == (15 * CELL_W, STAGE_ROWS), \
        f'art/menu_stage_letters.png: must be an indexed PNG of {15 * CELL_W} x {STAGE_ROWS} (is {img.mode} {img.size})'
    a = np.array(img)
    bad = sorted(set(np.unique(a)) - {0, 27, 32})
    assert not bad, f'art/menu_stage_letters.png: colours {bad}; only 27 (letter), 0 (shadow), 32 (transparent)'
    out = b''
    for k in range(15):
        cell = a[:, k * CELL_W:(k + 1) * CELL_W]
        for r in range(STAGE_ROWS):
            for col in (27, 0):
                bits = 0
                for x in range(CELL_W):
                    if cell[r, x] == col: bits |= 1 << (16 * STAGE_W - 1 - (CELL_X - STAGE_X + x))
                out += b''.join(struct.pack('>H', (bits >> (16 * (STAGE_W - 1 - w))) & 0xffff) for w in range(STAGE_W))
    return out
STAGE = stage_letters()
P._w('bin', 'stage.bin', STAGE)   # for the Amiga menu block (port/tools/amiga/make_gamedata.py)
# for the C core's menu renderer (port/core/cg_menu_render.c), not in the manifest: 0 picture 320x256 colour indices,
# 1 palette 32 words, 2 copper events: count, then line (signed), register, colour, label (the list below, 255 = none)
# as words, 3 font (big-endian words), 4 the stage letters (above)
LABELS=['much','much1','much2','much3','much4','much5','stagecol','mouse','Joystick','CCNon','CCNoff','rightcol']
w16=lambda vs: b''.join(struct.pack('>H',v&0xffff) for v in vs)
copb=w16([len(ev)])+b''.join(w16([e['line'],e['reg'],e['color'],LABELS.index(e['label']) if e['label'] in LABELS else 255]) for e in ev)
P._w('bin','menu.bin',cgfx([idx.astype(np.uint8).tobytes(),w16(cop['palette']),copb,FONT,STAGE]))
print(P.write())
