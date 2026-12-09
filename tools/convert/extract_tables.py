#!/usr/bin/env python3
"""The tables of the 68000 sources as JSON in converted/tables (step 3 of the plan in docs/TODO.md: the generators read
converted/ only). The values are as in the sources (labels, numbers); what the ports make of them (e.g. the shipped
enemy colours) stays in the generators. The parsing code was moved here from tools/assets/make_*.py (2026-12-08).

    converted/tables/game.json      game.s + Sprites.i: expltable (explosion frame offsets), fspr1 (the falling bonus
                                    sprite rows), the enemy paths (Bahn1..10 sizes, Bahnen_tabelle, Bahnen_tabelle2 with
                                    its lists), the enemy headers sp1.. (8 values) with their frame lists, the sprite
                                    shapes of Sprites.i and Kugel
    converted/tables/hiscore.json   game.s: Herby's animation of the new-high-score screen (AnimSeq1-3, AnimCoord1/3)
    converted/tables/coconut.json   game.s: HupfTab2, AnimSeq22, MovePrg22, ColorMap2
    converted/tables/intro1.json    intro1.S: o1, c5 (colour fades), Starlist, stern0-7
    converted/tables/intro2.json    intro2.S: Animseq1-3, Animcoord1-4, the scroller text, the font
    converted/bin/maske.bin         amiga/source/maske: the scroller mask of intro 2 (360 bytes)

    .buildtools/venv/bin/python -I tools/convert/extract_tables.py"""
import os, re, json

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SRC = f'{ROOT}/amiga/source'
OUT = f'{ROOT}/converted/tables'


def read(name):
    return open(f'{SRC}/{name}', encoding='latin-1').read()


# ---------------------------------------------------------------- game.s, Sprites.i (from make_game.py)
def game():
    src = read('game.s').split('\n')
    # explosion frames: byte offsets into the Back sheet (the generator takes the first 18)
    i0 = next(i for i, l in enumerate(src) if l.startswith('expltable:'))
    expl = []
    for l in src[i0:]:
        if not l.strip() or l.startswith('tabelle'): break
        expl += [int(v) for v in re.findall(r'\d+', l.split('dc.w')[1])]
    # falling bonus sprite fspr1: the rows (A, B words) of its 11 frames, as in the source (header row first)
    gi = next(n for n, l in enumerate(src) if re.match(r'fspr1:', l)); brows = []
    for l in src[gi + 1:gi + 200]:
        m = re.match(r'\s*dc\.w\s+\$([0-9a-fA-F]+),\$([0-9a-fA-F]+)', l)
        if m: brows.append([int(m.group(1), 16), int(m.group(2), 16)])
        elif re.match(r'\s*(fs\d+:)?\s*$', l): continue
        else: break
    # enemies: paths, lists of types, type headers and frames
    gtxt = [l.split(';')[0].rstrip() for l in src]

    def labelled(name):   # lines of a label: the label line (rest after the colon) and the following lines up to the next label
        i = next(n for n, l in enumerate(gtxt) if re.match(rf'{name}:', l)); out = [gtxt[i].split(':', 1)[1]]
        for l in gtxt[i + 1:]:
            if re.match(r'\w+:', l): break
            out.append(l)
        return [l.strip() for l in out if l.strip()]

    def ev(e): return int(eval(e.replace('$', '0x')))
    dcl = lambda name: [l.split('dc.l')[1].strip() for l in labelled(name) if l.startswith('dc.l')]
    bahn_sizes = [ev(labelled(f'Bahn{n}')[0].split('ds.b')[1]) for n in range(1, 11)]
    paths, lists = dcl('Bahnen_tabelle'), dcl('Bahnen_tabelle2')
    list_entries = {ln: dcl(ln) for ln in dict.fromkeys(lists)}
    types = list(dict.fromkeys(sp for ln in lists for sp in list_entries[ln]))
    headers = {sp: [ev(v) for v in labelled(sp)[0].split('dc.w')[1].split(',')] for sp in types}
    frames = {sp: dcl(sp) for sp in types}
    # sprite shapes: Sprites.i (label -> rows of A, B words) and Kugel (in game.s, followed by dc.l 0 = an empty row)
    shapes = {}; cur = None
    for l in read('Sprites.i').split('\n') + labelled('Kugel')[:1]:
        m = re.match(r'(\w+):', l)
        if m: cur = m.group(1); shapes[cur] = []; continue
        m = re.match(r'\s*dc\.w\s+\$([0-9A-Fa-f]+),\$([0-9A-Fa-f]+)\s*$', l)
        if m and cur: shapes[cur].append([int(m.group(1), 16), int(m.group(2), 16)])
    shapes['Kugel'] = [[int(a, 16), int(b, 16)] for a, b in re.findall(r'\$([0-9A-Fa-f]+),\$([0-9A-Fa-f]+)', ' '.join(l for l in labelled('Kugel') if l.startswith('dc.w')))] + [[0, 0]]
    return {'expltable': expl, 'fspr1_rows': brows, 'bahn_sizes': bahn_sizes, 'Bahnen_tabelle': paths,
            'Bahnen_tabelle2': lists, 'lists': list_entries,
            'enemy_headers': {'_fields': ['ytest1', 'ytest2', 'height', 'colour21', 'colour22', 'hstart', 'vstart', 'speed'], **headers},
            'enemy_frames': frames, 'shapes': shapes}


# ---------------------------------------------------------------- game.s: hall of fame (from make_hiscore.py)
def hiscore():
    src = read('game.s').split('\n')

    def table(label):
        i = next(n for n, l in enumerate(src) if re.match(label + r':', l)); vals = []
        for l in src[i:]:
            l0 = l.split(';')[0]
            m = re.search(r'dc\.w\s+(.*)', l0)
            if not m:
                if vals and l0.strip() == '': break
                continue
            for v in m.group(1).split(','):
                v = v.strip(); vals.append(eval(v) if re.fullmatch(r'[-\d+ ]+', v) else None)
            if vals and vals[-1] in (-3,) and label.startswith('AnimSeq'): break
            if label.startswith('AnimSeq2') and vals[-1] == -1 and len(vals) > 20: break
            if label.startswith('AnimCoord') and len(vals) >= 2 and vals[-2:] == [0, 0]: break
        return vals
    seq1, seq2, seq3 = table('AnimSeq1'), table('AnimSeq2'), table('AnimSeq3')
    cut = lambda v, stop: v[:v.index(stop) + 1] if stop in v else v   # AnimSeq3 stops at -2,-3; AnimSeq1 at -3
    seq1 = cut(seq1, -3); seq2 = cut(seq2, -1); seq3 = seq3[:seq3.index(-3) + 1]

    def coords(v):
        out = []; i = 0
        while i < len(v):
            if v[i] == -2: out.append(v[i:i + 3]); i += 3
            else: out.append(v[i:i + 2]); i += 2
        return out
    return dict(seq1=seq1, seq2=seq2, seq3=seq3, coord1=coords(table('AnimCoord1')), coord3=coords(table('AnimCoord3')))


# ---------------------------------------------------------------- game.s: coconut game (from make_coconut.py)
def coconut():
    src = read('game.s').split('\n')

    def table(label):
        """numbers of the consecutive 'dc.w' lines starting at <label>: up to and including the first -1"""
        i = next(n for n, l in enumerate(src) if l.startswith(label + ':')); vals = []
        for l in src[i:]:
            m = re.search(r'dc\.w\s+([^;]*)', l)
            if not m: break
            vals += [int(v) for v in m.group(1).replace('\t', ' ').split(',') if v.strip()]
            if vals and vals[-1] == -1: break
        return vals
    i = next(n for n, l in enumerate(src) if l.startswith('ColorMap2:'))
    words = []
    for l in src[i:i + 4]:
        for v in re.findall(r'\$([0-9A-Fa-f]{8})', l.split('dc.L')[-1] if 'dc.L' in l else l): words += [int(v[:4], 16), int(v[4:], 16)]
    assert len(words) == 32, words
    return {'hupf': table('HupfTab2'), 'anim': table('AnimSeq22'), 'move': table('MovePrg22'), 'palette': words}


# ---------------------------------------------------------------- intro1.S (from make_intro1.py)
def intro1():
    src = read('intro1.S').replace('\r', '')
    o1 = [[int(x, 16) for x in re.findall(r'\$?([0-9a-fA-F]{3})', l)] for l in re.search(r'^o1:(.*?)\n\n', src, re.S | re.M).group(1).split('\n') if 'dc.w' in l or l.strip().startswith('$')]
    c5 = [[int(x, 16) for x in re.findall(r'\$([0-9a-fA-F]{3})', l)] for l in re.search(r'^c5:(.*?)Starlist', src, re.S | re.M).group(1).split('\n') if 'dc.w' in l]
    star = [list(map(int, re.findall(r'\d+', l))) for l in re.search(r'^Starlist:(.*?)StList', src, re.S | re.M).group(1).split('\n') if 'dc.w' in l][:-1]
    stern = []
    for i in range(8):
        blk = re.search(rf'^stern{i}:(.*?)(?=^stern{i+1}:|^\S)', src, re.S | re.M | re.I)
        words = [int(x, 16) for x in re.findall(r'\$([0-9A-Fa-f]{4})', blk.group(1))]
        stern.append([words[k] for k in range(0, 50, 2)])   # plane A word per line (A==B in all tables)
    return dict(o1=o1, c5=c5, stars=star, stern=stern)


# ---------------------------------------------------------------- intro2.S (from make_intro2.py)
def intro2():
    src = read('intro2.S').replace('\r', '')

    def words(label, nxt):
        m = re.search(rf'^{label}:(.*?)(?=^{nxt}:|^bob\d:|^font:)', src, re.S | re.M)
        out = []
        for l in m.group(1).split('\n'):
            l = l.split(';')[0]
            l = re.sub(r'\s\*.*$', '', l)
            if 'dc.w' in l.lower():
                for t in l.lower().split('dc.w', 1)[1].split(','):
                    t = t.strip()
                    if t: out.append(eval(t, {'d': 360}))
        return out
    seq = {1: words('Animseq1', 'Animcoord1'), 2: words('Animseq2', 'Animcoord2'), 3: words('Animseq3', 'Animcoord3')}
    mov = {1: words('Animcoord1', 'bob2'), 2: words('Animcoord2', 'bob3'), 3: words('Animcoord3', 'Animseq3'), 4: words('Animcoord4', 'font')}
    # scroller text: list of ints (chars) and [-1,n] pauses, 0 terminated
    tm = re.search(r'^text:(.*?)\n\n', src, re.S | re.M).group(1)
    text = []
    for l in tm.split('\n'):
        l = re.sub(r'^\s*text:', '', l); l = l.strip()
        l = re.sub(r'^dc\.b', '', l, flags=re.I).strip()
        if not l: continue
        for m in re.finditer(r"'([^']*)'|(-?\d+)", l):
            if m.group(1) is not None: text += [ord(c) for c in m.group(1)]
            else: text.append(int(m.group(2)))
    assert text[-1] == 0
    # font (10 bytes per char, starts at ' ')
    fm = re.search(r'^font:(.*?)^sourcemask:', src, re.S | re.M).group(1).split('\n')
    font = []; i = 0

    def vals(l):
        l = l.split(';')[0]; l = re.sub(r'(?i)^\s*dc\.b', '', l)
        return [int(t.strip().replace('$', '0x'), 0) for t in l.split(',') if t.strip()]
    while i < len(fm):
        l = fm[i].strip()
        if l.upper().startswith('REPT'):
            n = int(l.split()[1]); body = []; i += 1
            while not fm[i].strip().upper().startswith('ENDR'): body += vals(fm[i]); i += 1
            font += body * n
        elif l.lower().startswith('dc.b'): font += vals(l)
        i += 1
    assert len(font) % 10 == 0, len(font)
    return dict(seq=seq, mov=mov, text=text, font=font)


def main():
    os.makedirs(OUT, exist_ok=True)
    for name, f in (('game', game), ('hiscore', hiscore), ('coconut', coconut), ('intro1', intro1), ('intro2', intro2)):
        json.dump(f(), open(f'{OUT}/{name}.json', 'w'), indent=None, separators=(',', ':'))
    os.makedirs(f'{ROOT}/converted/bin', exist_ok=True)
    open(f'{ROOT}/converted/bin/maske.bin', 'wb').write(open(f'{SRC}/maske', 'rb').read()[:360])
    print('converted/tables: game, hiscore, coconut, intro1, intro2 (.json); converted/bin/maske.bin')


if __name__ == '__main__':
    main()
