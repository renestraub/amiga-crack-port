#!/usr/bin/env python3
"""Data of the new Amiga version (port/amiga/game) from build/assets, as blocks in Amiga format: one per screen.

Each block is loaded from disk in one go (hw.c load_block). It starts with a table of big-endian (offset, length)
pairs (offsets from the start of the block; entry order = enums in port/amiga/game/gamedata.h), then the entries,
each aligned to 4 bytes. Bitplane data: 40 bytes per row (320 px) or 26 bytes (the 208 px pictures), plane after plane.

    make_gamedata.py --out-dir build/work/amiga
writes game.bin (game screen), menu.bin (main menu), hisc.bin (hall of fame), intro2.bin (v2: no
coconut game, ccn.bin, no intro 1, intro1.bin), hilist.bin (the
default hall of fame list, 128 x 12 bytes like the original Hiscore file: 8 name characters, score / 10 as a 32-bit
word), each block also LZ-packed as *.pk (lzpack.py; music.pk = the original music file unchanged, its songs played by
the C player), stage0..5.pk (the stage files A..E and F = the start stage, packed; the game loads the chosen one), pic0..11.pk
(the background pictures, read at a level start), the disk
layout disk.h (disk offsets for the C code) and disk.txt (FILE@OFFSET for make_adf.py).
"""
import argparse, json, os, struct, sys, wave
import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
# build/assets, for the original version (CRACK_ORIGINAL=1) build/original/assets (tools/assets/assetlib.py)
ASSETS = f'{ROOT}/build/original/assets' if os.environ.get('CRACK_ORIGINAL', '') not in ('', '0') else f'{ROOT}/build/assets'
A =f'{ASSETS}/game'
# entry order: keep in step with port/amiga/game/gamedata.h
GAME = ['frame', 'pic_pal', 'init', 'events', 'cycle', 'tiles', 'flash', 'paddle', 'font', 'sound', 'bahn',
        'enemy', 'hiscore', 'bonus', 'icon', 'expl', 'hole', 'padmag', 'demo']   # v2: no drops; magnet paddles; demo level
INTRO2 = ['bg', 'stone', 'bobs', 'pal', 'mask', 'font', 'scroll', 'anim', 'sky', 'hammer']
MENU = ['pic', 'pal', 'copper', 'font', 'sfont', 'cop_about', 'cop_howto', 'pics', 'layout']   # v2 2026-12-27: the pages
HISC = ['pic', 'init', 'events', 'mask', 'font', 'bobs', 'anim']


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


# the sample bank as the original file SoundFX (loaded to BallStein in game.s): the samples back to back in the order of
# the ds.b there, 8 bit signed; the game needs all but NussFangen (the last 1590 bytes, coconut game). Built from the
# effect WAVs in build/assets/game/sound (the same bytes, unsigned: checked 2026-12-06); the offsets of the samples are
# also in port/amiga/game/game.c (SMP), so the lengths are checked here.
SOUNDFX = ['BallStein', 4764, 'BallHolz', 2332, 'BallStock', 5024, 'StockZerfall', 7852, 'Schuss', 7984,
           'SpritePlopp', 8434, 'ScoreSound', 2626, 'Harve', 26978, 'ClockTick', 23600]


def sound_bank():
    """the samples of SOUNDFX from their WAVs (8 bit unsigned -> signed), back to back"""
    out = b''
    for name, n in zip(SOUNDFX[0::2], SOUNDFX[1::2]):
        with wave.open(f'{ASSETS}/game/sound/{name}.wav') as w:
            assert w.getsampwidth() == 1 and w.getnchannels() == 1, name
            d = bytes(b ^ 0x80 for b in w.readframes(w.getnframes()))
        assert len(d) == n, (name, len(d), n)
        out += d
    return out


PICS = 12         # the background pictures (cg_game.h CG_PICS)
PIC_MAX = 24576   # the largest packed one, in whole blocks (hw.c BG_MAX)


def pic_files():
    """the background pictures (5 planes x 26 x 194): separate packed files on the disk, the game reads the current
    one at a level start"""
    a = np.array(Image.open(f'{A}/img/game_pics_index.png'))
    assert a.shape == (194 * PICS, 208), a.shape
    return [planes(a[194 * k:194 * (k + 1)], 5) for k in range(PICS)]


def stage_files():
    """the stage files A..E and F (6144 bytes; v2: not the original's F..O, see CG_STAGES; v2 2027-01-01 F = the start
    stage, stages/Start.raw), in STAGE_DISK order"""
    return [open(f'{A}/stages/{f}.raw', 'rb').read() for f in [f'Stage_{L}' for L in 'ABCDE'] + ['Start']]


def game_block():
    fd = json.load(open(f'{A}/data/frame_data.json'))
    e = {}
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    from lzpack import pack, unpack
    # the frame (5 x 8000, no shadow pixels), packed: unpacked into the screen at a level start
    fr = planes(np.array(Image.open(f'{A}/img/frame_index_v2.png')), 5)
    e['frame'] = pack(fr)
    assert unpack(e['frame'], len(fr))[0] == fr
    e['pic_pal'] = b''.join(words(p) for p in json.load(open(f'{A}/data/backpic_palettes.json')))  # PICS x 32 colours
    e['init'] = words(fd['init'])
    # copper events of the game screen (Rust render): line (0 = first display line), register, kind, value
    # kind 0 = fixed value, 1 = colour cycle 1 entry (value = index), 2 = cycle 2 entry, 3 = power tower band (value = k)
    # v2: with the magnet events (make_game.py: colours 9..12 at the paddle's top row), in line order, as kind 4 =
    # magnet end (value = the plain colour); after the list the 4 armed colours in the same order (item 50: game.c
    # writes plain or armed into these slots every frame), then the laser's 4 colours and its flash's 4 (v2: the laser
    # paddle's ends, the same slots)
    mag = json.load(open(f'{A}/data/magnet.json'))
    ev, n = [], 1
    for x in sorted(fd['events'] + mag['events'], key=lambda x: x['line']):
        if x['tag']:
            ev.append((x['line'], x['reg'], 1 if x['tag'][0] == 'c1' else 2, x['tag'][1]))
        elif x['reg'] == 5:
            ev.append((x['line'], x['reg'], 3, n)); n += 1
        else:
            ev.append((x['line'], x['reg'], 4 if x in mag['events'] else 0, x['val']))
    assert sum(t[2] == 4 for t in ev) == len(mag['armed']) == len(mag['laser']) == len(mag['flash']) == 4
    e['events'] = words([len(ev)]) + b''.join(words(t) for t in ev) + words(mag['armed'] + mag['laser'] + mag['flash'])
    mem1 = fd['list1'] + fd['list2']
    e['cycle'] = words([len(mem1), fd['end1'], len(fd['list2']), fd['end2']]) + words(mem1) + words(fd['list2'])
    bk = json.load(open(f'{A}/data/bricks.json'))   # v2: bricks without the black column (make_game.py)
    e['tiles'] = b''.join(cell_planes(t, 16, 8, 5) for t in bk['tiles'])                         # 51 x 80 bytes
    e['flash'] = b''.join(cell_planes(t, 16, 8, 5) for t in bk['flash'])                          # 7 + 7 x 80 bytes
    pd = json.load(open(f'{A}/data/paddle.json'))
    # v2: the shadow 2 down right (as cg_render.c draw_paddle; the sheet's shadow is the one for 3): the mask shifted 2
    # right, without the paddle 2 rows lower; game.c draws it 2 rows below the paddle
    def pad_shadow(m, d=2):
        assert not any(m[r * 48 + c] for r in range(8) for c in range(48 - d, 48))
        return [int(c >= d and m[r * 48 + c - d] and not (r + d < 8 and m[(r + d) * 48 + c])) for r in range(8) for c in range(48)]
    e['paddle'] = b''.join(cell_planes(pd['col'][s], 48, 8, 5) + cell_planes(pd['mask'][s], 48, 8, 1) +
                           cell_planes(pad_shadow(pd['mask'][s]), 48, 8, 1) for s in range(6))     # 6 x (240 + 48 + 48)
    # v2 magnet paddles (hold bonus on): only the 5 colour planes differ, mask and shadow from 'paddle'
    e['padmag'] = b''.join(cell_planes(c, 48, 8, 5) for c in mag['paddle_col'])                    # 6 x 240
    e['font'] = open(f'{ASSETS}/common/bin/font.bin', 'rb').read()
    # the samples (SoundFX without NussFangen, from the WAVs); the stages are separate files on the disk
    e['sound'] = sound_bank()
    assert len(e['sound']) % 2 == 0
    e['bahn'] = open(f'{A}/bin/Bahn.raw', 'rb').read()
    e['enemy'] = open(f'{A}/bin/enemy.bin', 'rb').read()
    e['demo'] = open(f'{A}/stages/Demo.raw', 'rb').read()   # v2: the demo's level (190 bytes)
    e['hiscore'] = b''.join(struct.pack('>i', x[1]) for x in json.load(open(f'{A}/data/hiscore_default.json')))
    e['bonus'] = b''.join(words(t) for t in json.load(open(f'{A}/data/bonus_coin.json')))   # v2: 53 x 2 x 16 x 2 words
    ic = json.load(open(f'{A}/data/lives.json'))   # v2: 32x9 cell with a drop shadow (make_game.py)
    e['icon'] = (cell_planes(ic['col'], 32, 9, 5) + cell_planes(ic['mask'], 32, 9, 1) +
                 cell_planes(ic['shadow'], 32, 9, 1))   # 7 x 9 rows x 2 words
    # explosion (Explosion): 18 frames of 48 x 16, each only its used rows (the mask's first to last row, all 3 words):
    # a table of 18 x (first row, rows, data offset) words, then per frame 5 colour planes + mask of rows x 3 words (an
    # empty frame has 0 rows)
    ex, tab, data = json.load(open(f'{A}/data/explosion.json')), b'', b''
    for f in ex:
        m = np.array(f['mask'], dtype=np.uint8).reshape(16, 48)
        rows = np.where(m.any(1))[0]
        r0, nr = (int(rows.min()), int(rows.max() - rows.min() + 1)) if len(rows) else (0, 0)
        tab += words([r0, nr, len(data)])
        data += cell_planes(np.array(f['col'], dtype=np.uint8).reshape(16, 48)[r0:r0 + nr].flatten().tolist(), 48, nr, 5) if nr else b''
        data += cell_planes(m[r0:r0 + nr].flatten().tolist(), 48, nr, 1) if nr else b''
    e['expl'] = tab + data
    # enemy hole (DrawLoch): 11 frames of 48 x 7, 5 planes x 7 rows x 3 words
    e['hole'] = b''.join(cell_planes(h, 48, 7, 5) for h in json.load(open(f'{A}/data/enemy.json'))['hole'])
    return e


def menu_block():
    M = f'{ASSETS}/menu'
    # v2 menu: the empty stone picture (art/menu_stone.png via make_menu.py; the HTML pages keep img/menu_index.png)
    pic = np.frombuffer(open(f'{M}/bin/pic.bin', 'rb').read(), np.uint8).reshape(200, 320)
    e = {'pic': planes(pic, 5),                                                                    # 5 x 8000
         'pal': words(json.load(open(f'{M}/data/palette.json')))}
    e['copper'] = open(f'{M}/bin/copper.bin', 'rb').read()   # v2: with the softened gradient (make_menu.py)
    e['font'] = open(f'{M}/bin/menufont.bin', 'rb').read()   # v2: the menu font (make_menu.py, cg_menu_font_init)
    # v2 (René 2026-12-27): the pages ABOUT / HOW TO PLAY (port/core/cg_info.h, port/amiga/game/info.c): the small font,
    # their copper events (the gradients), the pictures (as the C form: drawn by the CPU once per page)
    e['sfont'] = open(f'{M}/bin/smallfont.bin', 'rb').read()
    e['cop_about'] = open(f'{M}/bin/copper_about.bin', 'rb').read()
    e['cop_howto'] = open(f'{M}/bin/copper_howto.bin', 'rb').read()
    e['pics'] = open(f'{M}/bin/pagepics.bin', 'rb').read()
    e['layout'] = open(f'{M}/bin/pagelayout.bin', 'rb').read()   # the texts and places (cg_info_items)
    return e


def cgfx_sections(path):
    """the sections of a C-form container (tools/assets/assetlib.py cgfx)"""
    b = open(path, 'rb').read()
    n = struct.unpack('>H', b[6:8])[0]
    offs = list(struct.unpack(f'>{n}I', b[8:8 + 4 * n])) + [len(b)]
    return [b[offs[i]:offs[i + 1]] for i in range(n)]


def hisc_block():
    H = f'{ASSETS}/hiscore'
    d = json.load(open(f'{H}/data/hiscore_data.json'))
    an = json.load(open(f'{H}/data/anim_tables.json'))
    cs = cgfx_sections(f'{H}/bin/hiscore.bin')   # v2: picture, colours, events, mask of the C form (make_hiscore.py)
    e = {'pic': planes(np.frombuffer(cs[1], dtype=np.uint8).reshape(200, 320), 5),                  # 5 x 8000
         'init': cs[2],
         'events': cs[3],
         'mask': cs[4],
         'font': bytes(d['font']),
         'bobs': trimmed_planar(open(f'{H}/bin/HiBobs_0-22.bin', 'rb').read(), 23, 8, 72)}
    anim = b''
    for k in ('seq1', 'seq2', 'seq3'):
        anim += words([len(an[k])] + an[k])
    for k in ('coord1', 'coord3'):
        anim += words([len(an[k])] + [v for c in an[k] for v in (list(c) + [0, 0, 0])[:3]])
    e['anim'] = anim
    lst = b''.join(n.encode('ascii')[:8].ljust(8, b' ') + struct.pack('>i', sc) for n, sc in d['entries'])
    return e, lst.ljust(1536, b'\0')


def font_bitmap(text, wbytes):
    """a line in the game's font (common/bin/font.bin: 8 x 10 glyphs from ASCII 32 to 'Z', as the hall of fame):
    lores 1-plane bitmap of wbytes x 10 rows, the text centred"""
    font = open(f'{ASSETS}/common/bin/font.bin', 'rb').read()
    bm = np.zeros((10, wbytes * 8), dtype=np.uint8)
    x0 = (wbytes * 8 - 8 * len(text)) // 2
    for i, ch in enumerate(text):
        g = font[(ord(ch) - 32) * 10:(ord(ch) - 32) * 10 + 10]
        for r, bits in enumerate(g):
            for c in range(8):
                if (bits >> (7 - c)) & 1:
                    bm[r, x0 + 8 * i + c] = 1
    return np.packbits(bm, axis=1).tobytes()


def sheet(path, fw, nf):
    """RGBA index sheet (index in R, alpha = mask) of nf frames fw px wide -> per frame 5 planes + mask"""
    im = np.array(Image.open(path).convert('RGBA'))
    out = b''
    for f in range(nf):
        fr = im[:, f * fw:(f + 1) * fw]
        out += planes(fr[:, :, 0], 5) + planes((fr[:, :, 3] > 127).astype(np.uint8), 1)
    return out


def trimmed_sheet(path, fw, nf):
    """like sheet, but each frame only as its used box (the mask's words and rows): first a table of nf x (first word,
    words, first row, rows: 16 bit; offset of the frame data after the table: 32 bit), then per frame 5 planes + mask
    of words x rows. intro2.c blits words + 1 (the shift) with A / B modulo -2 and BLTALWM 0."""
    im = np.array(Image.open(path).convert('RGBA'))
    tab, data = b'', b''
    for f in range(nf):
        fr = im[:, f * fw:(f + 1) * fw]
        m = fr[:, :, 3] > 127
        cols, rows = np.where(m.any(0))[0], np.where(m.any(1))[0]
        assert cols.max() <= fw - 16, (path, f, cols.max())   # the shift (up to 15) stays inside the frame width
        c0, c1, r0, r1 = cols.min() // 16, cols.max() // 16, rows.min(), rows.max()
        box = fr[r0:r1 + 1, 16 * c0:16 * (c1 + 1)]
        tab += struct.pack('>HHHHI', c0, c1 - c0 + 1, r0, r1 - r0 + 1, len(data))
        data += planes(box[:, :, 0], 5) + planes((box[:, :, 3] > 127).astype(np.uint8), 1)
    return tab + data


def trimmed_planar(raw, nf, wbytes, rows):
    """like trimmed_sheet for frames that are already planar: per frame 5 planes, then the mask (6 x rows x wbytes bytes,
    the mask last), each frame only as its used box (table and data as trimmed_sheet)"""
    fs = 6 * rows * wbytes
    assert len(raw) == nf * fs, (len(raw), nf, fs)
    tab, data = b'', b''
    for f in range(nf):
        pl = np.frombuffer(raw[f * fs:(f + 1) * fs], np.uint8).reshape(6, rows, wbytes)
        m = np.unpackbits(pl[5], axis=1) > 0
        cols, rws = np.where(m.any(0))[0], np.where(m.any(1))[0]
        assert cols.max() <= 8 * wbytes - 16, (f, cols.max())   # the shift (up to 15) stays inside the frame width
        c0, c1, r0, r1 = cols.min() // 16, cols.max() // 16, rws.min(), rws.max()
        box = pl[:, r0:r1 + 1, 2 * c0:2 * (c1 + 1)]
        tab += struct.pack('>HHHHI', c0, c1 - c0 + 1, r0, r1 - r0 + 1, len(data))
        data += box.tobytes()
    return tab + data


HAMMER_BYTES = 1600   # intro2.c HAMMER_WORDS * 2


def intro2_block():
    I = f'{ASSETS}/intro2'
    t = json.load(open(f'{I}/data/tables.json'))
    e = {'bg': planes(np.frombuffer(open(f'{I}/bin/bg.bin', 'rb').read(), np.uint8).reshape(230, 320)[:207], 5),  # 5 x 40 x 207 (the rows shown)
         'stone': planes(np.array(Image.open(f'{I}/img/stone.png').convert('RGB'))[:, :, 0], 5),   # 5 x 18 x 36
         'bobs': trimmed_sheet(f'{I}/img/herby_sheet.png', 64, 25),
         'pal': words([(r // 17) << 8 | (g // 17) << 4 | (b // 17) for r, g, b in t['pal']]),
         'mask': bytes(t['mask']), 'font': bytes(t['font'])}
    # the animation tables and the scroller text as the C core reads them, from the C form (make_intro2.py: section 0
    # anim, 1 scroll): v2 (René 2026-12-23) adds Herby 5's walk (sequence and move list 5) and the longer stop after
    # HERBIE STONE there, which tables.json (the HTML reference's) does not have
    cs = cgfx_sections(f'{I}/bin/intro2.bin')
    e['anim'], e['scroll'] = cs[0], cs[1]
    e['sky'] = open(f'{I}/bin/sky.bin', 'rb').read()   # v2: count, then line, colour 29, colour 30 (make_intro2.py)
    e['hammer'] = sound_bank()[:HAMMER_BYTES]   # v2: BallStein (the first sample of the bank): 4 frames at 19705 Hz = 1576 bytes
    return e


MUSIC_BASE = 0x20000   # the address the file's pointers are for: the original loaded it there (cm_init reads them as offsets)


def music_file(out_dir):
    """the music file of the original game unchanged (player code + songs, build/assets/intro2/sound/music.bin =
    amiga/data/Sound/Music): the C player (port/core/cg_music.c) reads its songs, the 68000 code in it is not run.
    Loaded at MUSIC (memmap.h, any address), its pointers are for MUSIC_BASE. Also written as music.bin for the emulator tests."""
    d = open(f'{ASSETS}/intro2/sound/music.bin', 'rb').read()
    open(f'{out_dir}/music.bin', 'wb').write(d)
    return d


# Disk layout for fast loading (the own loader, rawdisk.c: whole tracks of 11 sectors per read, about 215 ms each
# however few sectors are needed; a cylinder step 4 ms + 20 ms settle). What counts is the number of tracks a load
# touches, so a file starts on a track boundary when it would otherwise touch one track more than its size needs; the
# order follows a normal run (fewer and shorter seeks): the music, intro 2 (both under the bootblock's loading screen;
# v2: no intro 1), menu, hall of fame, game block, stage files, pictures 1..12 (one after the other at level changes).
TRACK = 11 * 512
ORDER = ['music', 'intro2', 'menu', 'hisc', 'game'] + [f'stage{k}' for k in range(6)] + [f'pic{k}' for k in range(PICS)]


def disk_order(files):
    d = dict(files)
    assert sorted(d) == sorted(ORDER), 'ORDER must name every file'
    return [(fn, d[fn]) for fn in ORDER]


def track_align(off, n):
    """off, or the next track start if a file of n bytes at off would touch more tracks than it needs"""
    need = (n + TRACK - 1) // TRACK
    return off if (off + n - 1) // TRACK - off // TRACK + 1 <= need else (off + TRACK - 1) // TRACK * TRACK


def load_cost(at, size):
    """tracks read per screen change, with the one-track cache of rawdisk.c (a load's header and the rest of its first
    track: one read); printed so a change of the files or the layout shows its cost"""
    def tracks(fn):
        return (at[fn] + size[fn] - 1) // TRACK - at[fn] // TRACK + 1
    runs = {'start (music, intro 2, menu)': ['music', 'intro2', 'menu'],
            'menu -> game (block, stage A, picture 1)': ['game', 'stage0', 'pic0'],
            'game -> menu (music, menu)': ['music', 'menu'], 'game -> hall of fame (music, hall of fame)': ['music', 'hisc']}
    print('tracks per load: ' + ', '.join(f'{fn} {tracks(fn)}' for fn in ORDER))
    for k, seq in runs.items():
        print(f'  {k}: {sum(tracks(fn) for fn in seq)} tracks')


def hl_sum(img):
    """port/amiga/game/hilist.c hl_sum: Fletcher-like over the words of bytes 4..1551 without 12..15"""
    a, b = 0x4352, 0x4831
    for i in range(4, len(img), 2):
        if i in (12, 14):
            continue
        a = (a + (img[i] << 8 | img[i + 1])) & 0xffff
        b = (b + a) & 0xffff
    return b << 16 | a


def hl_image(lst, seq):
    """a copy of the hall of fame list as on the disk (hilist.h hl_pack): magic, sequence, length, checksum, the list"""
    assert len(lst) == 1536
    img = bytearray(struct.pack('>4sII', b'CRH1', seq, len(lst)) + b'\0\0\0\0' + lst)
    img[12:16] = struct.pack('>I', hl_sum(img))
    return bytes(img)


def main():
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    from lzpack import packed_file
    a = argparse.ArgumentParser()
    a.add_argument('--out-dir', required=True)
    o = a.parse_args()
    os.makedirs(o.out_dir, exist_ok=True)
    he, hilist = hisc_block()
    open(f'{o.out_dir}/hilist.bin', 'wb').write(hilist)
    # v2: the bootblock's loading screen (make_adf.py --boot-text, boot.s s_txt): 160 pixels wide, only the glyph rows
    # 1..7 (the bootblock has no room for the empty ones; each line its own colour there)
    bt = font_bitmap('LOADING. PLEASE WAIT', 20)
    assert not any(bt[:20] + bt[8 * 20:]), 'LOADING. PLEASE WAIT: a glyph in row 0, 8 or 9'
    open(f'{o.out_dir}/boot_text.bin', 'wb').write(bt[20:8 * 20])
    # v2: the disk error screen (hw.c disk_fail) and the other messages in the same place and font, glyph rows 1..7 per
    # character (the screen's text is put together at run time: e.g. the track number, centred)
    font = open(f'{ASSETS}/common/bin/font.bin', 'rb').read()
    def glyph(ch):
        g = font[(ord(ch) - 32) * 10:(ord(ch) - 32) * 10 + 10]
        assert not (g[0] | g[8] | g[9]), f'{ch!r}: a glyph in row 0, 8 or 9'
        return '{' + ', '.join(f'0x{b:02x}' for b in g[1:8]) + '}'
    # v2: the messages of the loading screen's line (hw.c msg_screen): the glyphs of their characters, indexed by
    # character - 32 (the others empty); the texts themselves are in hw.c
    msgs = ('READ ERROR TRACK', 'WRITE ERROR AT', 'DISK WRITE PROTECTED', 'CLICK TO CONTINUE', 'SAVING HALL OF FAME',
            '0123456789')
    used = set(''.join(msgs))
    assert all(32 <= ord(c) < 96 for c in used) and max(len(m) for m in msgs) <= 20, msgs
    rows = ',\n    '.join(glyph(chr(c)) if chr(c) in used else '{0}' for c in range(32, 96))
    open(f'{o.out_dir}/err_font.h', 'w').write(
        '/* generated by port/tools/amiga/make_gamedata.py: the glyphs of the loading screen\'s messages (hw.c msg_screen),\n'
        ' * the game\'s font, rows 1..7 as the loading screen\'s text; character c at [c - 32], only those of the messages */\n'
        f'static const cg_u8 msg_glyph[64][7] = {{\n    {rows}}};\n')
    files = []
    for fn, e, names in (('game', game_block(), GAME), ('menu', menu_block(), MENU), ('hisc', he, HISC),
                         ('intro2', intro2_block(), INTRO2)):
        blob = block(e, names)
        open(f'{o.out_dir}/{fn}.bin', 'wb').write(blob)
        files.append((fn, blob))
        print(f'{fn}.bin: {len(blob)} bytes, ' + ', '.join(f'{nme} {len(e[nme])}' for nme in names))
    files.append(('music', music_file(o.out_dir)))   # the original music file, unchanged
    for k, d in enumerate(stage_files()):
        files.append((f'stage{k}', d))
    for k, d in enumerate(pic_files()):
        files.append((f'pic{k}', d))
        open(f'{o.out_dir}/pic{k}.bin', 'wb').write(d)   # unpacked, for the emulator tests
    files = disk_order(files)
    # the program from $400 up to $23400: code + data $1000..$24000 in memory (make_adf.py PROGMAX, check_memmap.py)
    # v2: the hall of fame list in two copies at the end of the disk, a track each (hilist.h; the program up to $23A00
    # as before: the old place of the list at $23400 stays unused)
    hl_tracks = (159, 158)
    for k, t in enumerate(hl_tracks):
        open(f'{o.out_dir}/hilist{k + 1}.bin', 'wb').write(hl_image(hilist, 0))
    off, lay, hdr = 0x24000, [f'{o.out_dir}/hilist{k + 1}.bin@{t * TRACK:#x}' for k, t in enumerate(hl_tracks)], [
                                                                   f'#define HL_DISK1 {hl_tracks[0] * TRACK:#x}   /* hilist.h: copy 1, track {hl_tracks[0]} */',
                                                                   f'#define HL_DISK2 {hl_tracks[1] * TRACK:#x}   /* copy 2, track {hl_tracks[1]} */',
                                                                   f'#define MUSIC_BASE {MUSIC_BASE:#x}   /* its pointers are for this address */',
                                                                   f'#define MUSIC_LEN {len(dict(files)["music"])}   /* its length */']
    stage_disk, pic_disk, at, pks = [], [], {}, {}
    for fn, blob in files:
        pk = packed_file(blob)
        open(f'{o.out_dir}/{fn}.pk', 'wb').write(pk)
        off = track_align(off, len(pk))
        at[fn], pks[fn] = off, len(pk)
        lay.append(f'{o.out_dir}/{fn}.pk@{off:#x}')
        if fn.startswith('stage'):
            stage_disk.append(off)
        elif fn.startswith('pic'):
            assert (len(pk) + 511) // 512 * 512 <= PIC_MAX, f'{fn}.pk: {len(pk)} bytes, too large for the background load'
            pic_disk.append(off)
        else:
            hdr.append(f'#define {fn.upper()}_DISK {off:#x}   /* {len(blob)} bytes, packed {len(pk)} */')
            hdr.append(f'#define {fn.upper()}_PK {len(pk)}   /* the packed file in bytes */')
            print(f'{fn}.pk: {len(pk)} bytes at disk offset ${off:X}')
        off = (off + len(pk) + 511) & ~511
    assert off <= min(hl_tracks) * TRACK, f'the disk is full: ${off:X} reaches the hall of fame tracks'
    hdr.append(f'#define STAGE_DISK {{{", ".join(f"{x:#x}" for x in stage_disk)}}}   /* the stage files A..F */')
    hdr.append(f'#define PIC_DISK {{{", ".join(f"{x:#x}" for x in pic_disk)}}}   /* the pictures 1..{PICS} */')
    print(f'{len(stage_disk)} stage files from disk offset ${stage_disk[0]:X}, {len(pic_disk)} pictures from ${pic_disk[0]:X}')
    print(f'disk used up to ${off:X} of ${min(hl_tracks) * TRACK:X} (the hall of fame from there)')
    load_cost(at, pks)
    open(f'{o.out_dir}/hilist_def.h', 'w').write(
        '/* generated by port/tools/amiga/make_gamedata.py: the default hall of fame list (main.c: when no copy on the\n'
        ' * disk is good), 128 entries of 12 bytes as the Hiscore file */\n'
        f'static const cg_u8 hl_default[{len(hilist)}] = {{\n'
        + ''.join('    ' + ', '.join(f'0x{b:02x}' for b in hilist[i:i + 12]) + ',\n' for i in range(0, len(hilist), 12))
        + '};\n')
    open(f'{o.out_dir}/disk.h', 'w').write('/* generated by port/tools/amiga/make_gamedata.py: disk offsets of the blocks */\n'
                                            + '\n'.join(hdr) + '\n')
    open(f'{o.out_dir}/disk.txt', 'w').write('\n'.join(lay) + '\n')


if __name__ == '__main__':
    main()
