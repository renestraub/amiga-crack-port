#!/usr/bin/env python3
"""The game's pictures as indexed PNGs (colour type 3) in converted/gfx: every pixel = its colour number, the PLTE
chunk = the original 32-colour palette (lossless also where the palette has the same colour twice), so the files can
be viewed and edited in real colours (GrafX2, Aseprite in indexed mode, Pillow mode "P"). Input: amiga/data
(amiga_data.py, unpacked) and the palettes from the data files or the sources (amiga/source, converted/data).

    converted/gfx/<Name>.png    one picture, or the frames of a bob file side by side (sheet)
    converted/gfx/gfx.json      per PNG: source file, size, bitplanes, frames (offset, size), palette source,
                                transparent slot, extra parts (HiPic's list window mask), the palette slots an
                                edited copy in custom/gfx may change (palette_editable), edit_instead for the
                                pictures the ports take from another file (checked by tools/assets/assetlib.py)

Bobs (Herby, snake, coconut, logo): the mask plane becomes palette slot 32 = transparent (tRNS); every pixel the mask
hides has colour 0 in all bob files (checked 2026-12-08), so the mask is lossless in the same PNG. The copper colour
changes during a frame are not in the pictures (they stay in the tables).
Saved without Pillow's optimize (it may drop or renumber palette slots).

    .buildtools/venv/bin/python -I tools/convert/make_gfx.py           write converted/gfx
    .buildtools/venv/bin/python -I tools/convert/make_gfx.py --check   the PNGs give back the original bitplanes"""
import os, re, sys, json
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from amiga_data import load

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = f'{ROOT}/converted/gfx'
TRANSPARENT = 32   # palette slot of the bobs' masked-out pixels
# pictures whose file holds the palette after the planes ($0RGB words): byte offset (= the PNG's PLTE)
PALETTE_AT = {**{f'BackPic{n}': 25220 for n in range(1, 9)}, 'MenuGfx': 51200, 'Intro2_Gfx': 46000, 'HiPic': 43520}


# ---- palettes ($0RGB words)
def words(d, off, n=32):
    return [int.from_bytes(d[off + 2 * i:off + 2 * i + 2], 'big') for i in range(n)]


def intro1_palette():
    """intro1.S as the page is seen once it has faded in: the copper list from ColorMap (colour registers $182..
    written in order: colours 1-15, fadecol 16-23, ...; colours it does not set are 0), then the last row of the fade
    tables: o1 (15 rows) -> colours 16-23 (the page), c5 (10 rows) -> colours 24-26 ("PRESENTS"). At the start these
    slots are $222 and fade in at run time (the pixels' colour numbers are the same)."""
    text = open(f'{ROOT}/amiga/source/intro1.S', encoding='latin-1').read().replace('\r', '')
    src = text.split('\n')
    i = next(k for k, l in enumerate(src) if l.startswith('ColorMap:'))
    pal = [0] * 32
    for l in src[i:]:
        m = re.search(r'dc\.w\s+\$(01[89ab][0-9a-f]),\$([0-9a-f]{4})', l, re.I)
        if not m:
            if l.strip() and not re.match(r'^\w+:', l): break   # end of the colour writes
            continue
        reg = int(m.group(1), 16)
        if 0x180 <= reg <= 0x1be: pal[(reg - 0x180) // 2] = int(m.group(2), 16)
    o1 = [[int(x, 16) for x in re.findall(r'\$?([0-9a-fA-F]{3})', l)]
          for l in re.search(r'^o1:(.*?)\n\n', text, re.S | re.M).group(1).split('\n') if 'dc.w' in l or l.strip().startswith('$')]
    c5 = [[int(x, 16) for x in re.findall(r'\$([0-9a-fA-F]{3})', l)]
          for l in re.search(r'^c5:(.*?)Starlist', text, re.S | re.M).group(1).split('\n') if 'dc.w' in l]
    assert len(o1) == 15 and len(o1[-1]) == 8 and len(c5) == 10 and len(c5[-1]) == 3, (len(o1), len(c5))
    pal[16:24] = o1[-1]
    pal[24:27] = c5[-1]
    return pal


def coconut_palette():
    """game.s ColorMap2: 32 colours as dc.L pairs"""
    src = open(f'{ROOT}/amiga/source/game.s', encoding='latin-1').read().split('\n')
    i = next(k for k, l in enumerate(src) if l.startswith('ColorMap2:'))
    ws = []
    for l in src[i:i + 4]:
        for v in re.findall(r'\$([0-9A-Fa-f]{8})', l): ws += [int(v[:4], 16), int(v[4:], 16)]
    assert len(ws) == 32
    return ws


def game_palette():
    """the colours of the game screen at the top of the frame (converted/data/frame_data.json, from game.s)"""
    return json.load(open(f'{ROOT}/converted/data/frame_data.json'))['init'][:32]


# ---- bitplanes <-> colour numbers
def planar(d, off, w, h, planes):
    """planes after each other (w/8 bytes per row): colour numbers h x w"""
    wb = w // 8
    a = np.frombuffer(d[off:off + planes * wb * h], np.uint8).reshape(planes, h, wb)
    bits = np.unpackbits(a, axis=2)
    return sum(bits[p].astype(np.uint8) << p for p in range(planes)), bits


def to_planar(idx, planes):
    return b''.join(np.packbits(((idx >> p) & 1).astype(np.uint8), axis=1).tobytes() for p in range(planes))


# ---- the pictures: name -> (source, width, height, planes, frames [(offset, w, h)] or None, palette, notes)
def pictures():
    hipic, intro2, menu = load('Gfx/HiPic'), load('Gfx/Intro2_Gfx'), load('Gfx/MenuGfx')
    game, intro1, ccn = game_palette(), intro1_palette(), coconut_palette()
    p = {
        'Back': ('Gfx/Back', 320, 200, 5, None, game, 'game.s: bricks, paddles, explosion, drops, hole, ...; palette: the game screen (frame_data.json)'),
        'Rahmen.shipped': ('Gfx/Rahmen.shipped', 320, 200, 5, None, game, 'the released game frame; palette: the game screen (frame_data.json)'),
        'MenuGfx': ('Gfx/MenuGfx', 320, 256, 5, None, words(menu, 51200), 'main menu; palette: appended to the file'),
        'HiPic': ('Gfx/HiPic', 320, 200, 5, None, words(hipic, 43520), 'hall of fame; planes at 3520 (after the list window mask, HiPic_mask.png); palette: appended to the file'),
        'HiBobs': ('Gfx/HiBobs', 64, 72, 5, [(i * 3456, 64, 72) for i in range(25)], words(hipic, 43520), "Herby's 25 frames (= Intro2_Bobs; hall of fame and intro 2); palette: HiPic's"),
        'Intro1_Gfx': ('Gfx/Intro1_Gfx', 512, 230, 5, None, intro1, 'intro 1 page; palette: intro1.S ColorMap, colours 16-26 as faded in (last row of o1 / c5; $222 at the start)'),
        'Intro1_Bobs': ('Gfx/Intro1_Bobs', 176, 72, 5, [(0, 176, 50)] + [(6600 + i * 5184, 96, 72) for i in range(16)], intro1, "logo 176 x 50, then Herby's 16 frames 96 x 72; palette: intro1.S ColorMap, colours 16-26 as faded in (last row of o1 / c5)"),
        'Intro2_Gfx': ('Gfx/Intro2_Gfx', 320, 230, 5, None, words(intro2, 46000), 'intro 2 picture; palette: appended to the file'),
        'Intro2_Gfx2': ('Gfx/Intro2_Gfx2', 144, 36, 5, None, words(intro2, 46000), "intro 2 stone; palette: Intro2_Gfx's"),
        'CCNGfx': ('Gfx/CCNGfx', 320, 256, 5, None, ccn, 'coconut game background; palette: game.s ColorMap2'),
        'CCNBobs': ('Gfx/CCNBobs', 112, 57, 5, [(i * 4788, 112, 57) for i in range(26)] + [(26 * 4788 + i * 1680, 80, 28) for i in range(7)] + [(26 * 4788 + 7 * 1680, 32, 16)], ccn, "Herby's 26 frames 112 x 57, the snake's 7 frames 80 x 28, the coconut 32 x 16; palette: game.s ColorMap2"),
        'CCNDigits': ('Gfx/CCNDigits', 16, 256, 1, None, [0x000, 0xfff], 'coconut game digit strip, 1 bitplane (a hardware sprite: the colour comes from the copper list)'),
    }
    for n in range(1, 9):
        bp = load(f'Gfx/BackPic{n}')
        p[f'BackPic{n}'] = (f'Gfx/BackPic{n}', 208, 194, 5, None, words(bp, 25220), 'background picture; palette: appended to the file')
    return p


def editable_slots():
    """per picture: the palette slots whose colour an edited copy (custom/gfx) may change. Only BackPic1-8 and
    Intro2_Gfx bring their colours to the screen (the generators read the palette at palette_offset); the others get
    theirs from the tables (frame_data.json, menu_copper.json, intro1.S, ColorMap2, ...), so their PNG palette is only
    for viewing and stays as it is. Not editable either: the slots the game changes at run time.
      game screen (BackPic1-8): the level's picture sets colours 0-7 and 16-30 (load_level); the copper list writes
      colour 5 (power tower) and the level colours 8-15 / 31 per line (frame_data.json events), the enemies set 21 / 22
      intro 2 (Intro2_Gfx): COLOR00 = $222, colour 29 = the sky gradient, colour 31 = the scroller letters
      (cg_intro2_render.c); 25-27 are the vine's colours (taken from the palette, so editable)"""
    frame = json.load(open(f'{ROOT}/converted/data/frame_data.json'))
    game_dynamic = {e['reg'] for e in frame['events']} | {21, 22}
    back = sorted((set(range(8)) | set(range(16, 31))) - game_dynamic)
    return {**{f'BackPic{n}': back for n in range(1, 9)}, 'Intro2_Gfx': [i for i in range(32) if i not in (0, 29, 31)]}


# pictures that no generator reads: the ports take them from another converted file, which is the one to edit
EDIT_INSTEAD = {'Rahmen.shipped': 'data/frame_index.png (the game frame as the ports use it, render_game.py)',
                'HiPic': 'data/hi_index.png (the hall of fame picture, render_hiscore.py)',
                'HiPic_mask': 'data/hiscore_data.jsonc "mask" (render_hiscore.py)'}


def plte(pal, transparent):
    rgb = [((c >> s) & 15) * 17 for c in pal for s in (8, 4, 0)]
    if transparent: rgb += [255, 0, 255]   # slot 32: shown as magenta where transparency is not supported
    return rgb


def write():
    os.makedirs(OUT, exist_ok=True)
    meta = {}
    editable = editable_slots()
    for name, (src, w, h, planes, frames, pal, note) in pictures().items():
        d = load(src)
        info = {'source': f'amiga/data/{src}', 'note': note, 'planes': planes, 'palette': [f'${c:03X}' for c in pal],
                'palette_editable': editable.get(name, [])}
        if name in EDIT_INSTEAD: info['edit_instead'] = EDIT_INSTEAD[name]
        if frames is None:
            off = 3520 if name == 'HiPic' else 0
            idx, _ = planar(d, off, w, h, planes)
            img = Image.fromarray(idx, 'P'); img.putpalette(plte(pal, False))
            info.update(width=w, height=h, offset=off)
            if name in PALETTE_AT:   # the file holds its palette after the planes: the generators read it there
                info['palette_offset'] = PALETTE_AT[name]
        else:   # bob file: frames side by side, mask -> slot 32 (transparent)
            sw, sh = sum(f[1] for f in frames), max(f[2] for f in frames)
            sheet = np.full((sh, sw), TRANSPARENT, np.uint8); x = 0; info['frames'] = []
            for off, fw, fh in frames:
                idx, bits = planar(d, off, fw, fh, 6)
                idx = idx & 31; m = bits[5]
                sheet[:fh, x:x + fw] = np.where(m == 1, idx, TRANSPARENT)
                info['frames'].append({'offset': off, 'x': x, 'width': fw, 'height': fh}); x += fw
            img = Image.fromarray(sheet, 'P'); img.putpalette(plte(pal, True))
            img.info['transparency'] = TRANSPARENT
            info.update(width=sw, height=sh, transparent=TRANSPARENT)
        save(img, f'{OUT}/{name}.png', TRANSPARENT if frames else None)
        meta[f'{name}.png'] = info
    # HiPic: the list window mask (1 bit per pixel, 176 x 160, before the planes)
    m, _ = planar(load('Gfx/HiPic'), 0, 176, 160, 1)
    img = Image.fromarray(m, 'P'); img.putpalette([0, 0, 0, 255, 255, 255])
    save(img, f'{OUT}/HiPic_mask.png', None)
    meta['HiPic_mask.png'] = {'source': 'amiga/data/Gfx/HiPic', 'note': 'hall of fame: list window mask, 1 = the scrolling list is visible', 'planes': 1, 'width': 176, 'height': 160, 'offset': 0,
                              'palette_editable': [], 'edit_instead': EDIT_INSTEAD['HiPic_mask']}
    json.dump(meta, open(f'{OUT}/gfx.json', 'w'), indent=1)
    print(f'converted/gfx: {len(meta)} PNGs + gfx.json')


def save(img, path, transparent):
    kw = {'transparency': transparent} if transparent is not None else {}
    img.save(path, 'PNG', optimize=False, **kw)


def check():
    """the PNGs give back the original bitplanes byte for byte (and the mask planes of the bobs)"""
    meta = json.load(open(f'{OUT}/gfx.json')); bad = 0
    for png, info in meta.items():
        img = Image.open(f'{OUT}/{png}'); assert img.mode == 'P', png
        idx = np.array(img); d = load(info['source'][len('amiga/data/'):])
        if 'frames' in info:
            for f in info['frames']:
                part = idx[:f['height'], f['x']:f['x'] + f['width']]
                mask = (part != TRANSPARENT).astype(np.uint8)
                back = to_planar(np.where(mask == 1, part, 0), 5) + to_planar(mask, 1)
                n = len(back); ok = back == d[f['offset']:f['offset'] + n]
                bad += not ok
        else:
            back = to_planar(idx, info['planes'])
            ok = back == d[info['offset']:info['offset'] + len(back)]
            bad += not ok
        pal = img.getpalette()[:96]
        want = [((int(c[1:], 16) >> s) & 15) * 17 for c in info.get('palette', ['$000', '$FFF']) for s in (8, 4, 0)]
        if 'palette' in info and pal[:len(want)] != want: print(f'{png}: palette differs'); bad += 1
        print(f"{png:22} {'ok' if ok else 'DIFFERS'}")
    print('all PNGs give back the original data' if not bad else f'{bad} problem(s)')
    return bad == 0


if __name__ == '__main__':
    if '--check' in sys.argv: sys.exit(0 if check() else 1)
    write()
