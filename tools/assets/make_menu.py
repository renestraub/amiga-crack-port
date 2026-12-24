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
# v2: the background gradient (colour 13, rows 0..GRAD_ROWS-1) softened as the hall of fame's sky (item 54): a ramp
# through the middle of each step of the original's colour-13 gradient; per row the 3 heaviest 12-bit corners of that
# colour's simplex go into colours 13, 27, 28 (copper events, only where a value changes). The background pixels of
# art/menu_stone.png are dithered among the three (8 x 8 Bayer, baked in, art/README.md).
MENU_H = 200   # rows of the v2 menu picture (keep in step with CG_MENU_H in port/core/cg_menu.h)
GRAD_COLS = (13, 27, 28)
GRAD_ROWS = 168   # below: the ground (the original sets colour 13 back to the palette there)
def gradient_events():
    """the copper events (line, register, colour) with the original's colour-13 steps replaced by the ramp"""
    line, cur = [], cop['palette'][13]
    for y in range(GRAD_ROWS):
        for e in ev:
            if e['line'] == y and e['reg'] == 13: cur = e['color']
        line.append(cur)
    rgb = lambda c: [(c >> s) & 15 for s in (8, 4, 0)]
    keys, a = [], 0
    for y in range(1, GRAD_ROWS + 1):
        if y == GRAD_ROWS or line[y] != line[a]:
            keys.append(((a + y - 1) / 2, rgb(line[a]))); a = y
    def ramp(y):
        if y <= keys[0][0]: return keys[0][1]
        for (y0, c0), (y1, c1) in zip(keys, keys[1:]):
            if y0 <= y <= y1: return [p + (q - p) * (y - y0) / (y1 - y0) for p, q in zip(c0, c1)]
        return keys[-1][1]
    out = [e for e in ev if not (e['reg'] == 13 and 0 <= e['line'] < GRAD_ROWS)]
    last = [None] * 3
    for y in range(GRAD_ROWS):
        g = ramp(y)
        base = [int(v) for v in g]
        f = [v - b for v, b in zip(g, base)]
        order = sorted(range(3), key=lambda i: -f[i])
        corners = [list(base)]
        for i in order:
            c = list(corners[-1]); c[i] += 1 if f[i] > 1e-9 else 0; corners.append(c)
        fs = [f[i] for i in order]
        w = [1 - fs[0], fs[0] - fs[1], fs[1] - fs[2], fs[2]]
        keep = sorted(sorted(range(4), key=lambda k: -w[k])[:3])
        for j, k in enumerate(keep):
            val = corners[k][0] << 8 | corners[k][1] << 4 | corners[k][2]
            if w[k] > 1e-9 and val != last[j]:
                out.append({'line': y, 'reg': GRAD_COLS[j], 'color': val, 'label': ''}); last[j] = val
    return sorted(out, key=lambda e: e['line'])   # stable: the original events first within a line
def stone():
    img = Image.open(f'{ART}/menu_stone.png')
    assert img.mode == 'P' and img.size in ((320, MENU_H), (320, 256)), \
        f'art/menu_stone.png: must be an indexed PNG of 320 x {MENU_H} (or 320 x 256, the rows below {MENU_H} are cut; is {img.mode} {img.size})'
    a = np.array(img)[:MENU_H]
    bad = sorted(set(np.unique(a)) - set(range(26)) - set(GRAD_COLS))
    assert not bad, f'art/menu_stone.png: colours {bad}; 0..25, 27, 28 only (26, 29..31 are set by the menu)'
    return carve(a.astype(np.uint8))
# v2 (René 2026-12-23): the previous / next buttons of STAGE and DIFFICULTY: squares carved into the slab, the menu
# draws the triangles in them. Keep in step with port/core/cg_menu.h (CG_MENU_BTN_*: x, the letters' top row of the
# item - CG_MENU_BTN_UP). The slab's greys (fixed colours, the copper never changes them), dark to light:
BTN_W, BTN_H = 12, 14
BUTTONS = ((167, 92), (201, 92), (167, 112), (257, 112))   # STAGE back / on, DIFFICULTY back / on
GREYS = (0, 21, 22, 23, 24, 25, 12, 19)
def carve(a):
    """each square two greys darker (other colours stay), a black edge top / left, the lightest grey bottom / right"""
    for x0, y0 in BUTTONS:
        for y in range(y0, y0 + BTN_H):
            for x in range(x0, x0 + BTN_W):
                i = int(a[y, x])
                assert i in GREYS, f'menu button at ({x0}, {y0}): pixel ({x}, {y}) is colour {i}, not the slab\'s grey'
                a[y, x] = GREYS[max(0, GREYS.index(i) - 2)]
        a[y0, x0:x0 + BTN_W] = 0; a[y0:y0 + BTN_H, x0] = 0
        a[y0 + BTN_H - 1, x0:x0 + BTN_W] = 19; a[y0:y0 + BTN_H, x0 + BTN_W - 1] = 19
    return a
FONT_CHARS = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:-.'   # keep in step with port/core/cg_menu.c FONT_CHARS
def menu_font():
    """big-endian: header 9 words (chars, cell w, cell h, origin x, origin y, space, label / value / hover colour $RGB),
    adv[chars] and before[chars] (signed bytes), pairs (word count, then a, b, delta bytes + 1 pad byte), then per char
    cell h rows of (letter, outline) longs, bit 31 = cell column 0 (port/core/cg_menu.c cg_menu_font_init; v2
    2026-12-24: the picture has no shadow, cg_menu_font_shadow makes it from letter + outline, 1 px right / down)"""
    spec = json.load(open(f'{ART}/menu_font.json'))
    assert spec['chars'] == FONT_CHARS, 'art/menu_font.json: chars changed (port/core/cg_menu.c FONT_CHARS)'
    cw, ch = spec['cell']; ox, oy = spec['origin']
    img = Image.open(f'{ART}/menu_font.png')
    assert img.mode == 'P' and img.size == (cw * len(FONT_CHARS), ch), \
        f'art/menu_font.png: must be an indexed PNG of {cw * len(FONT_CHARS)} x {ch} (is {img.mode} {img.size})'
    a = np.array(img)
    bad = sorted(set(np.unique(a)) - {0, 26, 32})
    assert not bad, f'art/menu_font.png: colours {bad}; only 26 (letter), 0 (outline), 32 (transparent)'
    assert cw <= 32
    ink = a != 32   # the shadow the menu code adds (1 px right / down) must stay in the cell
    assert not ink[-1].any() and not ink[:, [k * cw + cw - 1 for k in range(len(FONT_CHARS))]].any(), \
        'art/menu_font.png: letter + outline must leave the last row and column of each cell free (the shadow)'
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
# for the C core's menu renderer (port/core/cg_menu_render.c), not in the manifest: 0 picture 320 x 200 colour indices (v2; the HTML pages' menu_index.png stays 320 x 256),
# 1 palette 32 words, 2 copper events: count, then line, register, colour as words, 3 font (big-endian words), 4 the
# menu font (above); v2: 0 = art/menu_stone.png (the HTML pages keep the original picture), 2 = only what the v2 menu
# uses: the softened gradient (gradient_events) and colour 13 back to the palette at the ground (the original's
# 'rightcol'). Not written: the original's initial block (line < 0; the palette is set from section 1) and its item
# highlights for the texts in the picture (much..much5, stagecol, CCNon / CCNoff, mouse / Joystick of PLAYER TWO;
# v2 draws its own texts) and colour 31 (the v2 pointer's)
w16=lambda vs: b''.join(struct.pack('>H',v&0xffff) for v in vs)
gev=[e for e in gradient_events() if 0 <= e['line'] < GRAD_ROWS and e['reg'] in GRAD_COLS]
gev.append({'line': GRAD_ROWS, 'reg': 13, 'color': cop['palette'][13]})
assert any(e['line'] == GRAD_ROWS and e['reg'] == 13 and e['label'] == 'rightcol' for e in ev), 'the ground reset moved'
copb=w16([len(gev)])+b''.join(w16([e['line'],e['reg'],e['color']]) for e in gev)
P._w('bin', 'copper.bin', copb)     # for the Amiga menu block, as pic.bin
P._w('bin','menu.bin',cgfx([STONE.tobytes(),w16(cop['palette']),copb,FONT,MFONT]))
print(P.write())
