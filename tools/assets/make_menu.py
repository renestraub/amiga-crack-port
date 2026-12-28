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
    return ramp_events(keys, [e for e in ev if not (e['reg'] == 13 and 0 <= e['line'] < GRAD_ROWS)])
def ramp_events(keys, out):
    """keys [(row, [r, g, b] 0..15)], top to bottom: the ramp through them; per row the 3 heaviest 12-bit corners of
    the colour's simplex into colours 13, 27, 28 (copper events appended to out, only where a value changes)"""
    out = list(out)
    def ramp(y):
        if y <= keys[0][0]: return list(keys[0][1])
        for (y0, c0), (y1, c1) in zip(keys, keys[1:]):
            if y0 <= y <= y1: return [p + (q - p) * (y - y0) / (y1 - y0) for p, q in zip(c0, c1)]
        return list(keys[-1][1])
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
    return a.astype(np.uint8)
# v2 (René 2026-12-23): the previous / next buttons (STAGE, DIFFICULTY; v2 2026-12-27 also the pages' BACK line) are
# squares carved into the slab; since 2026-12-27 the menu code carves them (cg_menu.h cg_menu_carve), so the menu and
# its pages can have them in different places: the picture here is the plain stone.
def font_block(name, chars):
    """art/<name>.png + .json -> the font block (big-endian): header 9 words (chars, cell w, cell h, origin x, origin y,
    space, label / value / hover colour $RGB), the chars (bytes, padded to even), adv[chars] and before[chars] (signed
    bytes, padded), pairs (word count, then a, b, delta bytes + 1 pad byte), then per char cell h rows of (letter,
    outline) longs, bit 31 = cell column 0 (port/core/cg_menu.c cg_menu_font_init; v2 2026-12-24: the picture has no
    shadow, cg_menu_font_shadow makes it from letter + outline, 1 px right / down). v2 2026-12-27: the chars are in the
    block (the menu font and the pages' small font have different sets), `adjust_default` in the JSON"""
    spec = json.load(open(f'{ART}/{name}.json'))
    assert spec['chars'] == chars, f'art/{name}.json: chars changed (keep in step with the C side)'
    cw, ch = spec['cell']; ox, oy = spec['origin']
    img = Image.open(f'{ART}/{name}.png')
    assert img.mode == 'P' and img.size == (cw * len(chars), ch), \
        f'art/{name}.png: must be an indexed PNG of {cw * len(chars)} x {ch} (is {img.mode} {img.size})'
    a = np.array(img)
    bad = sorted(set(np.unique(a)) - {0, 26, 32})
    assert not bad, f'art/{name}.png: colours {bad}; only 26 (letter), 0 (outline), 32 (transparent)'
    assert cw <= 32
    ink = a != 32   # the shadow the menu code adds (1 px right / down) must stay in the cell
    assert not ink[-1].any() and not ink[:, [k * cw + cw - 1 for k in range(len(chars))]].any(), \
        f'art/{name}.png: letter + outline must leave the last row and column of each cell free (the shadow)'
    adv, before, rows = [], [], b''
    for k, c in enumerate(chars):
        cell = a[:, k * cw:(k + 1) * cw]
        cols = np.nonzero((cell == 26).any(0))[0]
        assert len(cols), f'art/{name}.png: no letter in cell {c}'
        adv.append(int(cols.max()) - ox + spec['adjust'].get(c, spec.get('adjust_default', 0)))
        before.append(spec['adjust_before'].get(c, 0))
        for r in range(ch):
            for col in (26, 0):
                bits = 0
                for x in range(cw):
                    if cell[r, x] == col: bits |= 1 << (31 - x)
                rows += struct.pack('>I', bits)
    rgb = lambda s: int(s, 16)
    col = spec['colours']
    head = struct.pack('>9H', len(chars), cw, ch, ox, oy, spec['space'], rgb(col['label']['rgb']),
                       rgb(col['value']['rgb']), rgb(col['hover']['rgb']))
    sb = lambda v: struct.pack('b', v)
    pairs = spec['kerning']
    assert len(pairs) <= 96, f'art/{name}.json: {len(pairs)} kerning pairs, at most 96 (CG_MENU_FONT_MAXPAIRS)'
    body = chars.encode('ascii')
    if len(body) & 1: body += b'\0'
    body += b''.join(sb(v) for v in adv) + b''.join(sb(v) for v in before)
    if len(body) & 1: body += b'\0'
    body += struct.pack('>H', len(pairs)) + b''.join(
        bytes([chars.index(k[0]), chars.index(k[1])]) + sb(v) + b'\0' for k, v in pairs.items())
    return head + body + rows
FONT_CHARS = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:-.'   # the menu font
SMALL_CHARS = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:-.,/()!'+*=%?"   # the pages' small font (v2 2026-12-27)
def menu_font(): return font_block('menu_font', FONT_CHARS)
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

# ---------------------------------------------------------------- v2 (René 2026-12-27): the pages ABOUT and HOW TO PLAY
# They reuse the menu picture (no other picture to load) with their own gradient, texts in the menu font and the small
# font (art/menu_small_font.png), and pictures: the bonus bricks, the enemies, the paddle and the ball.
SFONT = font_block('menu_small_font', SMALL_CHARS)
P._w('bin', 'smallfont.bin', SFONT)
PAGE_GRADIENTS = {   # rows 0..GRAD_ROWS-1, colour components 0..15, top to bottom (René 2026-12-27: g2 night, g6 earth)
    'about': [(0, (0, 0, 3)), (80, (2, 1, 7)), (167, (5, 3, 10))],
    'howto': [(0, (2, 1, 0)), (80, (7, 3, 1)), (167, (12, 8, 4))],
}
def page_copper(keys):
    out = [e for e in ramp_events(keys, []) if e['reg'] in GRAD_COLS]
    out.append({'line': GRAD_ROWS, 'reg': 13, 'color': cop['palette'][13]})
    return w16([len(out)]) + b''.join(w16([e['line'], e['reg'], e['color']]) for e in out)
pcop = {k: page_copper(v) for k, v in PAGE_GRADIENTS.items()}
for k, v in pcop.items(): P._w('bin', f'copper_{k}.bin', v)

# The pictures, in true colours (desktop, web, iOS) and with the colour the Amiga draws each in. The menu picture uses
# colours 14..18 only in the ground (rows 176..199): on the pages the copper gives them other values from row
# PAGE_COL_Y and back before row PAGE_COL_END (cg_info.h CG_INFO_COL_*): 17 = $DDD, 18 = $FFF for the bright pixels and
# texts, and 14, 15, 16 per enemy row its own three colours (exact; the rows of two enemies do not overlap; René
# 2026-12-27; colours 20, 30, 31 are the mouse pointer's). The other pictures take the nearest of the fixed colours:
# the picture's 0..12, 19, 21..25 (not 13: the gradient) and 17 / 18. Order (cg_info.h CG_PP_*): the bonus bricks
# 9..17, the enemies bat, turtle, wisp, boulder, hawk, beetle, the paddle (NORMAL, 30 px), the ball.
from bonus_sym import BONUS_SYM, bonus_tile
GAMEPAL = json.load(open(src('data/frame_data.json')))['init'][:32]   # the game's colours 0..7 are the same in every level
PAGE_COL = {17: 0xDDD, 18: 0xFFF}
FOE_COLS = (14, 15, 16)
FIXED = {i: cop['palette'][i] for i in [*range(13), 19, *range(21, 26)]}
FIXED.update(PAGE_COL)
def c12(rgb): return (rgb[0] // 17) << 8 | (rgb[1] // 17) << 4 | rgb[2] // 17
def cdist(a, b):
    ca = [(a >> s) & 15 for s in (8, 4, 0)]; cb = [(b >> s) & 15 for s in (8, 4, 0)]
    return 3 * (ca[0] - cb[0]) ** 2 + 4 * (ca[1] - cb[1]) ** 2 + 2 * (ca[2] - cb[2]) ** 2
def nearest(c): return min(sorted(FIXED), key=lambda i: (cdist(c, FIXED[i]), i in PAGE_COL, i))   # a tie: the picture's own colour
def picture(rows, foe=False):
    """rows: per row a list of $RGB or None (transparent) -> the picture record"""
    h, w = len(rows), len(rows[0])
    cols = []
    for r in rows:
        for c in r:
            if c is not None and c not in cols: cols.append(c)
    if foe:
        assert len(cols) <= len(FOE_COLS), f'an enemy picture has {len(cols)} colours, at most {len(FOE_COLS)}'
        amiga = list(FOE_COLS[:len(cols)])
    else:
        amiga = [nearest(c) for c in cols]
    rec = w16([w, h, len(cols)]) + w16(cols) + bytes(amiga)
    if len(rec) & 1: rec += b'\0'
    return rec + bytes(0 if c is None else cols.index(c) + 1 for r in rows for c in r)
pics = []
for sy in BONUS_SYM:   # 9..17
    t = bonus_tile(sy); pics.append(picture([[GAMEPAL[t[r * 16 + c]] for c in range(16)] for r in range(8)]))
FOES = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'enemies.json')))['types']
for name in ('bat', 'turtle', 'wisp', 'boulder', 'hawk', 'beetle'):   # frame 0, colour 0 = transparent
    im = Image.open(f'{ART}/enemy_{name}.png'); a = np.array(im); pal = im.getpalette(); w = FOES[name]['w']
    pics.append(picture([[None if not a[r, c] else c12(pal[3 * a[r, c]:3 * a[r, c] + 3]) for c in range(w)]
                         for r in range(a.shape[0])], foe=True))
B = gfx_bytes('Back')   # the paddle (DrawSchlaeger, make_game.py): size 3 = NORMAL, 30 px; the cell's rows 0..6
def bpx(plane, y, x): return (B[plane * 8000 + y * 40 + x // 8] >> (7 - x % 8)) & 1
PSZ, PW = 3, 30
pics.append(picture([[GAMEPAL[sum(bpx(q, 26 + r, 48 * PSZ + c) << q for q in range(5))] if bpx(0, 34 + r, 48 * PSZ + c) else None
                      for c in range(PW)] for r in range(7)]))
BALLCOL = [[None, 2, 1, 1, 2, None], [2, 1, 1, 2, 3, 7], [1, 1, 2, 3, 3, 7],   # keep in step with port/core/cg_render.c
           [2, 2, 3, 3, 7, 7], [3, 3, 3, 7, 7, 0], [None, 7, 7, 7, 0, None]]   # BALLCOL (the v2 ball, colours 0..7)
pics.append(picture([[None if v is None else GAMEPAL[v] for v in r] for r in BALLCOL]))
offs, o = [], 2 + 4 * len(pics)
for rec in pics:
    offs.append(o); o += len(rec) + (len(rec) & 1)
PPICS = w16([len(pics)]) + b''.join(struct.pack('>I', v) for v in offs) + b''.join(r + (b'\0' if len(r) & 1 else b'') for r in pics)
P._w('bin', 'pagepics.bin', PPICS)
# The pages' layout (port/core/cg_info.h: the draw items; v2 2026-12-27, data instead of code: the Amiga's program
# has no room for it). Per page a list of items (kind, colour, align, arg, hit, flags, x, y, x1, y1, text); flags 1 =
# 5 rows lower when the version has a pre-release line, 2 = only then; texts '$TITLE' / '$BETA' = the version's lines.
# Keep the hit areas in step with cg_info.h (CG_INFO_*: BACK and the page buttons; flow_test checks them).
BIG, SMALL, PIC, PATH, ARROW, BUTTON = range(6)            # CG_II_*
LABEL, VALUE, BRIGHT = range(3)                            # CG_IC_*
LEFT, CENTRE, RIGHT, AFTER = range(4)                      # CG_IA_*
NOHIT, H_BACK, H_PREV, H_NEXT = -1, 0, 1, 2                # CG_IH_*
PP_BONUS, PP_BAT, PP_TURTLE, PP_WISP, PP_BOULDER, PP_HAWK, PP_BEETLE, PP_PADDLE, PP_BALL = 0, 9, 10, 11, 12, 13, 14, 15, 16
L, CX, R, TY, BACK_Y = 68, 167, 264, 35, 163               # CG_INFO_L, _CX, _R, _TITLE_Y, _BACK_Y
BTN_Y = BACK_Y - 2                                         # CG_INFO_BTN_Y (CG_MENU_BTN_UP 2)
def it(kind, col=LABEL, align=LEFT, arg=0, hit=NOHIT, x=0, y=0, x1=0, y1=0, text=None, flags=0):
    return (kind, col, align, arg, hit, flags, x, y, x1, y1, text)
def text(x, y, t, col=LABEL, align=LEFT, flags=0): return it(SMALL, col, align, x=x, y=y, text=t, flags=flags)
def title(t): return it(BIG, VALUE, LEFT, x=L, y=TY, text=t)
BOTTOM = [it(BUTTON, VALUE, arg=0, hit=H_PREV, x=CX - 46, y=BTN_Y), it(BIG, LABEL, CENTRE, hit=H_BACK, x=CX, y=BACK_Y, text='BACK'),
          it(BUTTON, VALUE, arg=1, hit=H_NEXT, x=CX + 34, y=BTN_Y)]
def credits(x, dy, t, col=VALUE, align=LEFT): return text(x, 58 + dy, t, col, align, flags=1)
# the credits again in the macOS About panel: tools/assets/make_mac_credits.py (keep the two in step)
ABOUT = [it(BIG, VALUE, CENTRE, x=CX, y=TY, text='$TITLE'), it(SMALL, LABEL, CENTRE, x=CX, y=49, text='$BETA', flags=2),
         credits(76, 0, 'PROGRAMMING', LABEL), credits(76, 11, 'R.STRAUB'), credits(76, 22, 'CH.HALLER'), credits(76, 33, 'CH.WEBER'),
         credits(76, 46, 'LEVELS', LABEL), credits(76, 57, 'RETO STRAUB'), credits(76, 68, 'RENE STRAUB'),
         credits(174, 0, 'GRAPHICS', LABEL), credits(174, 11, 'O.PETERMANN'), credits(174, 22, 'R.STRAUB'),
         credits(174, 35, 'MUSIC', LABEL), credits(5, 35, 'H.MELCHER', VALUE, AFTER),
         credits(174, 46, 'SOUND', LABEL), credits(5, 46, 'W.TRUMLER', VALUE, AFTER),
         credits(174, 59, 'PICTURES', LABEL), credits(174, 70, 'J.SMIT 1836-1929'),
         it(SMALL, LABEL, CENTRE, x=CX, y=144, text='AMIGA ORIGINAL (C) 1988-95', flags=4),   # with BETA 3 rows lower
         BOTTOM[1]]
# page 1: the ball comes in from the upper left and leaves off the paddle; moving with the ball makes it steeper,
# against it flatter (docs/BALL_MODEL.md: the sticky bend)
HOWTO1 = [title('PADDLE AND BALL'),
          text(L, 53, 'BREAK ALL BRICKS TO CLEAR A LEVEL.'), text(L, 64, 'GREY STONES NEED MORE HITS.'),
          text(L, 78, 'THE POINTER AIMS, A CLICK LAUNCHES.'), text(L, 92, 'THE BALL BOUNCES AS IT CAME IN.'),
          text(L, 103, 'MOVE THE PADDLE AS IT HITS:'),
          it(PATH, LABEL, x=71, y=119, x1=88, y1=136), it(PATH, BRIGHT, x=88, y=136, x1=95, y1=117),
          it(PIC, arg=PP_BALL, x=68, y=115), it(PIC, arg=PP_PADDLE, x=73, y=138), it(ARROW, VALUE, arg=1, x=81, y=150),
          text(120, 119, 'WITH THE', VALUE), text(120, 130, 'BALL:', VALUE), text(120, 141, 'STEEPER', BRIGHT),
          it(PATH, LABEL, x=169, y=119, x1=186, y1=136), it(PATH, BRIGHT, x=186, y=136, x1=209, y1=126),
          it(PIC, arg=PP_BALL, x=166, y=115), it(PIC, arg=PP_PADDLE, x=171, y=138), it(ARROW, VALUE, arg=0, x=179, y=150),
          text(218, 119, 'AGAINST', VALUE), text(218, 130, 'THE BALL:', VALUE), text(218, 141, 'FLATTER', BRIGHT)] + BOTTOM
# page 2: the bonus bricks in two columns (13 rows apart); * = timed on MID / HARD (cg_game.c timer_start)
def bonus(k, x, y, t): return [it(PIC, arg=PP_BONUS + k, x=x, y=y - 1), text(x + 20, y, t, VALUE)]
HOWTO2 = [title('BONUSES'), text(L, 53, 'BREAK A BONUS BRICK, CATCH THE COIN:'),
          *bonus(0, L, 68, 'LASER *'), *bonus(1, L, 81, 'EXTRA LIFE'), *bonus(2, L, 94, 'WIDE PADDLE *'),
          *bonus(3, L, 107, 'MAGNET'), *bonus(4, L, 120, 'AUTO PADDLE'),
          *bonus(6, L + 102, 68, 'EXIT DOOR *'), *bonus(7, L + 102, 81, 'TWO MORE BALLS'),
          *bonus(8, L + 102, 94, 'ONE MORE BALL'), *bonus(5, L + 102, 107, 'CLEARS ITS ROW'),
          text(L, 135, '* 60 SECONDS ON MID AND HARD.'), text(L, 146, 'MAGNET: HOLD THE BUTTON TO CATCH.')] + BOTTOM
# page 3: the enemies, one row each (16 rows apart): picture, name, what it does, difficulty (docs/ENEMIES_V2.md 4)
def foe(k, pic, name, what, diff):
    y = 56 + 16 * k
    return [it(PIC, align=CENTRE, arg=pic, x=L + 12, y=y + 3), text(L + 28, y, name, VALUE), text(L + 76, y, what),
            text(R, y, diff, LABEL, RIGHT)]
HOWTO3 = [title('ENEMIES'), *foe(0, PP_BAT, 'BAT', 'BOUNCES BALLS', 'ALL'), *foe(1, PP_TURTLE, 'TURTLE', 'SAVES BALLS', 'EASY'),
          *foe(2, PP_WISP, 'WISP', 'PULLS BALLS', 'MID'), *foe(3, PP_BOULDER, 'BOULDER', 'GUARDS BRICKS', 'HARD'),
          *foe(4, PP_HAWK, 'HAWK', 'SWOOPS ACROSS', 'HARD'), *foe(5, PP_BEETLE, 'BEETLE', 'BUILDS BRICKS', 'HARD')] + BOTTOM
def layout_block(pages):
    """word pages, per page a word offset (from the block's start) to: word n, n x 16 bytes (kind, col, align, arg,
    hit, flags bytes; x, y, x1, y1 words; text offset word: 0 none, 1 '$TITLE', 2 '$BETA', else from the block's
    start), then the texts (0-terminated)"""
    strs, heads = {}, []
    blob = bytearray()
    for pg in pages:
        assert len(pg) <= 64, f'a page has {len(pg)} items, at most 64 (CG_INFO_MAXITEMS)'
    base = 2 + 2 * len(pages)
    lists = []
    for pg in pages:
        lists.append(pg)
    size = base + sum(2 + 16 * len(pg) for pg in lists)
    tblob = bytearray()
    def toff(t):
        if t is None: return 0
        if t == '$TITLE': return 1
        if t == '$BETA': return 2
        for ch in t: assert ch == ' ' or ch in (FONT_CHARS + SMALL_CHARS), f'no glyph for {ch!r} in {t!r}'
        if t not in strs: strs[t] = size + len(tblob); tblob.extend(t.encode('ascii') + b'\0')
        return strs[t]
    out = bytearray(struct.pack('>H', len(lists)))
    o = base
    for pg in lists:
        out += struct.pack('>H', o); o += 2 + 16 * len(pg)
    for pg in lists:
        out += struct.pack('>H', len(pg))
        for (kind, col, align, arg, hit, flags, x, y, x1, y1, t) in pg:
            out += struct.pack('>BBBBbBhhhhH', kind, col, align, arg, hit, flags, x, y, x1, y1, toff(t))
    assert len(out) == size
    return bytes(out + tblob)
LAYOUT = layout_block([ABOUT, HOWTO1, HOWTO2, HOWTO3])   # CG_PAGE_ABOUT, _HOWTO1..3
P._w('bin', 'pagelayout.bin', LAYOUT)
# menu.bin sections: 0..4 as above, v2 2026-12-27: 5 the small font, 6 / 7 the pages' copper events (ABOUT, HOW TO
# PLAY; the same form as section 2), 9 the pages' layout (layout_block), 8 the pictures (count, offsets as longs from the section's start; per picture
# w, h, colours n, n x $RGB, n bytes the Amiga's colour number (padded to even), w x h bytes: 0 = transparent,
# k = colour k)
P._w('bin','menu.bin',cgfx([STONE.tobytes(),w16(cop['palette']),copb,FONT,MFONT,SFONT,pcop['about'],pcop['howto'],PPICS,LAYOUT]))
print(P.write())
