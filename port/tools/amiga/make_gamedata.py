#!/usr/bin/env python3
"""Data of the new Amiga version (port/amiga/game) from port/assets, as blocks in Amiga format: one per screen.

Each block is loaded from disk in one go (hw.c load_block). It starts with a table of big-endian (offset, length)
pairs (offsets from the start of the block; entry order = enums in port/amiga/game/gamedata.h), then the entries,
each aligned to 4 bytes. Bitplane data: 40 bytes per row (320 px) or 26 bytes (the 208 px pictures), plane after plane.

    make_gamedata.py --out-dir build/work/amiga
writes game.bin (game screen), menu.bin (main menu), hisc.bin (hall of fame) and hilist.bin (the default hall of fame
list, 128 x 12 bytes like the original Hiscore file: 8 name characters, score / 10 as a 32-bit word).
"""
import argparse, json, os, struct
import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
A = f'{ROOT}/port/assets/game'
# entry order: keep in step with port/amiga/game/gamedata.h
GAME = ['frame', 'pics', 'pic_pal', 'init', 'events', 'cycle', 'tiles', 'flash', 'paddle', 'font', 'stages', 'bahn',
        'enemy', 'hiscore', 'bonus', 'icon', 'stage_map', 'expl', 'drop', 'hole']
MENU = ['pic', 'pal', 'copper', 'font']
HISC = ['pic', 'init', 'events', 'mask', 'font', 'bobs', 'anim']
MENU_LABELS = ['much', 'much1', 'much2', 'much3', 'much4', 'much5', 'stagecol', 'mouse', 'Joystick', 'CCNon', 'CCNoff',
               'rightcol']


def planes(idx, n):
    """index image (h, w), w a multiple of 8 -> n bitplanes, plane after plane"""
    h, w = idx.shape
    return b''.join(np.packbits(((idx >> p) & 1).astype(np.uint8), axis=1).tobytes() for p in range(n))


def words(vals):
    return b''.join(struct.pack('>H', v & 0xFFFF) for v in vals)


def cell_planes(pix, w, h, n):
    """a small index block (list, row-major, w a multiple of 16) -> n planes of h rows of w/16 words"""
    return planes(np.array(pix, dtype=np.uint8).reshape(h, w), n)


def block(e, names):
    """table of (offset, length) pairs, then the entries (each padded to 4 bytes)"""
    head = 8 * len(names)
    out, table, off = b'', b'', head
    for nme in names:
        d = e[nme] + b'\0' * (-len(e[nme]) % 4)
        table += struct.pack('>II', off, len(e[nme]))
        out += d
        off += len(d)
    return table + out


def game_block():
    fd = json.load(open(f'{A}/data/frame_data.json'))
    e = {}
    e['frame'] = planes(np.array(Image.open(f'{A}/img/frame_index.png')), 5)                      # 5 x 8000 (no shadow pixels)
    e['pics'] = b''.join(planes(np.array(Image.open(f'{A}/img/BackPic1-8_index.png'))[194 * k:194 * (k + 1)], 5)
                         for k in range(8))                                                         # 8 x 5 x 26 x 194
    e['pic_pal'] = b''.join(words(p) for p in json.load(open(f'{A}/data/backpic_palettes.json')))  # 8 x 32 colours
    e['init'] = words(fd['init'])
    # copper events of the game screen (Rust render): line (0 = first display line), register, kind, value
    # kind 0 = fixed value, 1 = colour cycle 1 entry (value = index), 2 = cycle 2 entry, 3 = power tower band (value = k)
    ev, n = [], 1
    for x in fd['events']:
        if x['tag']:
            ev.append((x['line'], x['reg'], 1 if x['tag'][0] == 'c1' else 2, x['tag'][1]))
        elif x['reg'] == 5:
            ev.append((x['line'], x['reg'], 3, n)); n += 1
        else:
            ev.append((x['line'], x['reg'], 0, x['val']))
    e['events'] = words([len(ev)]) + b''.join(words(t) for t in ev)
    mem1 = fd['list1'] + fd['list2']
    e['cycle'] = words([len(mem1), fd['end1'], len(fd['list2']), fd['end2']]) + words(mem1) + words(fd['list2'])
    e['tiles'] = b''.join(cell_planes(t, 16, 8, 5) for t in fd['tiles'])                         # 10 x 80 bytes
    fl = json.load(open(f'{A}/data/flash.json'))
    e['flash'] = b''.join(cell_planes(t, 16, 8, 5) for t in fl['a'] + fl['b'])                    # 7 + 7 x 80 bytes
    pd = json.load(open(f'{A}/data/paddle.json'))
    e['paddle'] = b''.join(cell_planes(pd['col'][s], 48, 8, 5) + cell_planes(pd['mask'][s], 48, 8, 1) +
                           cell_planes(pd['shadow'][s], 48, 8, 1) for s in range(6))               # 6 x (240 + 48 + 48)
    e['font'] = open(f'{ROOT}/port/assets/common/bin/font.bin', 'rb').read()
    # stages: each different file once (H..O are copies of the same template), stage_map: stage A..O -> index
    uniq, smap = [], []
    for L in 'ABCDEFGHIJKLMNO':
        d = open(f'{A}/stages/Stage_{L}.raw', 'rb').read()
        if d not in uniq:
            uniq.append(d)
        smap.append(uniq.index(d))
    e['stages'] = b''.join(uniq)
    e['stage_map'] = bytes(smap)
    e['bahn'] = open(f'{A}/bin/Bahn.raw', 'rb').read()
    e['enemy'] = open(f'{A}/bin/enemy.bin', 'rb').read()
    e['hiscore'] = b''.join(struct.pack('>i', x[1]) for x in json.load(open(f'{A}/data/hiscore_default.json')))
    e['bonus'] = b''.join(words(r) for fr in json.load(open(f'{A}/data/bonus.json')) for r in fr)  # 11 x 13 x 2 words
    ic = json.load(open(f'{A}/data/icon.json'))
    e['icon'] = cell_planes(ic['col'], 16, 8, 5) + cell_planes(ic['mask'], 16, 8, 1)
    # explosion (Explosion): 18 frames of 48 x 16: 5 colour planes + mask, 16 rows x 3 words each
    e['expl'] = b''.join(cell_planes(f['col'], 48, 16, 5) + cell_planes(f['mask'], 48, 16, 1)
                         for f in json.load(open(f'{A}/data/explosion.json')))
    # drops (MakeBlitz): mask right (15 rows), mask left (14), texture right / left (5 planes x 47 rows), 16-bit words
    dr = json.load(open(f'{A}/data/drop.json'))
    e['drop'] = words(dr['mR']) + words(dr['mL']) + b''.join(words(t) for t in dr['tR']) + b''.join(words(t) for t in dr['tL'])
    # enemy hole (DrawLoch): 11 frames of 48 x 7, 5 planes x 7 rows x 3 words
    e['hole'] = b''.join(cell_planes(h, 48, 7, 5) for h in json.load(open(f'{A}/data/enemy.json'))['hole'])
    return e


def menu_block():
    M = f'{ROOT}/port/assets/menu'
    e = {'pic': planes(np.array(Image.open(f'{M}/img/menu_index.png')), 5),                        # 5 x 10240
         'pal': words(json.load(open(f'{M}/data/palette.json')))}
    cop = json.load(open(f'{M}/data/copper.json'))
    e['copper'] = words([len(cop)]) + b''.join(
        words([c['line'], c['reg'], c['color'], MENU_LABELS.index(c['label']) if c['label'] in MENU_LABELS else 255])
        for c in cop)
    e['font'] = open(f'{ROOT}/port/assets/common/bin/font.bin', 'rb').read()
    return e


def hisc_block():
    H = f'{ROOT}/port/assets/hiscore'
    d = json.load(open(f'{H}/data/hiscore_data.json'))
    an = json.load(open(f'{H}/data/anim_tables.json'))
    e = {'pic': planes(np.array(Image.open(f'{H}/img/hi_index.png')), 5),                           # 5 x 8000
         'init': words(d['init']),
         'events': words([len(d['events'])]) + b''.join(words([v['y'], v['reg'], v['val']]) for v in d['events']),
         'mask': bytes(d['mask']),
         'font': bytes(d['font']),
         'bobs': open(f'{H}/bin/HiBobs_0-22.bin', 'rb').read()}
    anim = b''
    for k in ('seq1', 'seq2', 'seq3'):
        anim += words([len(an[k])] + an[k])
    for k in ('coord1', 'coord3'):
        anim += words([len(an[k])] + [v for c in an[k] for v in (list(c) + [0, 0, 0])[:3]])
    e['anim'] = anim
    lst = b''.join(n.encode('ascii')[:8].ljust(8, b' ') + struct.pack('>i', sc) for n, sc in d['entries'])
    return e, lst.ljust(1536, b'\0')


def main():
    a = argparse.ArgumentParser()
    a.add_argument('--out-dir', required=True)
    o = a.parse_args()
    os.makedirs(o.out_dir, exist_ok=True)
    he, hilist = hisc_block()
    for fn, e, names in (('game.bin', game_block(), GAME), ('menu.bin', menu_block(), MENU), ('hisc.bin', he, HISC)):
        blob = block(e, names)
        open(f'{o.out_dir}/{fn}', 'wb').write(blob)
        print(f'{fn}: {len(blob)} bytes, ' + ', '.join(f'{nme} {len(e[nme])}' for nme in names))
    open(f'{o.out_dir}/hilist.bin', 'wb').write(hilist)


if __name__ == '__main__':
    main()
