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
# v2 menu (René 2026-12-12): the empty stone picture art/menu_stone.png (no texts) and the menu font art/menu_font.png
# with its spacing and colours art/menu_font.json (art/README.md); the menu code draws all texts (labels and values)
# at run time. The HTML reference keeps the original picture (img/menu_index.png above).
ART = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../art')
def stone():
    img = Image.open(f'{ART}/menu_stone.png')
    assert img.mode == 'P' and img.size == (320, 256), f'art/menu_stone.png: must be an indexed PNG of 320 x 256 (is {img.mode} {img.size})'
    a = np.array(img)
    bad = sorted(set(np.unique(a)) - set(range(26)))
    assert not bad, f'art/menu_stone.png: colours {bad}; 0..25 only (26..31 are the text colours set by the menu)'
    return a.astype(np.uint8)
FONT_CHARS = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:-.'   # keep in step with port/core/cg_menu.c FONT_CHARS
def menu_font():
    """big-endian: header 9 words (chars, cell w, cell h, origin x, origin y, space, label / value / hover colour $RGB),
    adv[chars] and before[chars] (signed bytes), pairs (word count, then a, b, delta bytes + 1 pad byte), then per char
    cell h rows of (letter, shadow) longs, bit 31 = cell column 0 (port/core/cg_menu.c cg_menu_font_init)"""
    spec = json.load(open(f'{ART}/menu_font.json'))
    assert spec['chars'] == FONT_CHARS, 'art/menu_font.json: chars changed (port/core/cg_menu.c FONT_CHARS)'
    cw, ch = spec['cell']; ox, oy = spec['origin']
    img = Image.open(f'{ART}/menu_font.png')
    assert img.mode == 'P' and img.size == (cw * len(FONT_CHARS), ch), \
        f'art/menu_font.png: must be an indexed PNG of {cw * len(FONT_CHARS)} x {ch} (is {img.mode} {img.size})'
    a = np.array(img)
    bad = sorted(set(np.unique(a)) - {0, 26, 32})
    assert not bad, f'art/menu_font.png: colours {bad}; only 26 (letter), 0 (outline / shadow), 32 (transparent)'
    assert cw <= 32
    adv, before, rows = [], [], b''
    for k, c in enumerate(FONT_CHARS):
        cell = a[:, k * cw:(k + 1) * cw]
        cols = np.nonzero((cell == 26).any(0))[0]
        assert len(cols), f'art/menu_font.png: no letter in cell {c}'
        adv.append(int(cols.max()) - ox + spec['adjust'].get(c, 0))
        before.append(spec['adjust_before'].get(c, 0))
        for r in range(ch):
            for col in (26, 0):
                bits = 0
                for x in range(cw):
                    if cell[r, x] == col: bits |= 1 << (31 - x)
                rows += struct.pack('>I', bits)
    rgb = lambda s: int(s, 16)
    col = spec['colours']
    head = struct.pack('>9H', len(FONT_CHARS), cw, ch, ox, oy, spec['space'], rgb(col['label']['rgb']),
                       rgb(col['value']['rgb']), rgb(col['hover']['rgb']))
    sb = lambda v: struct.pack('b', v)
    pairs = spec['kerning']
    body = b''.join(sb(v) for v in adv) + b''.join(sb(v) for v in before)
    if len(body) & 1: body += b'\0'
    body += struct.pack('>H', len(pairs)) + b''.join(
        bytes([FONT_CHARS.index(k[0]), FONT_CHARS.index(k[1])]) + sb(v) + b'\0' for k, v in pairs.items())
    return head + body + rows
STONE = stone()
MFONT = menu_font()
P._w('bin', 'pic.bin', STONE.tobytes())     # for the Amiga menu block (port/tools/amiga/make_gamedata.py)
P._w('bin', 'menufont.bin', MFONT)
# for the C core's menu renderer (port/core/cg_menu_render.c), not in the manifest: 0 picture 320x256 colour indices,
# 1 palette 32 words, 2 copper events: count, then line (signed), register, colour, label (the list below, 255 = none)
# as words, 3 font (big-endian words), 4 the menu font (above); v2: 0 = art/menu_stone.png (the HTML pages keep the
# original picture)
LABELS=['much','much1','much2','much3','much4','much5','stagecol','mouse','Joystick','CCNon','CCNoff','rightcol']
w16=lambda vs: b''.join(struct.pack('>H',v&0xffff) for v in vs)
copb=w16([len(ev)])+b''.join(w16([e['line'],e['reg'],e['color'],LABELS.index(e['label']) if e['label'] in LABELS else 255]) for e in ev)
P._w('bin','menu.bin',cgfx([STONE.tobytes(),w16(cop['palette']),copb,FONT,MFONT]))
print(P.write())
