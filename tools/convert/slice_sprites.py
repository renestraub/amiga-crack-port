#!/usr/bin/env python3
"""The hardware sprites of game.s (+ amiga/source/Sprites.i) as indexed PNGs (colour type 3) in converted/sprites:
one sheet per sprite set, the frames side by side (16 px each), every pixel = the sprite colour number (a line is two
words, DATA A and DATA B: colour = A bit + 2 * B bit), 0 = transparent (tRNS), PLTE = the three colours the game
gives the sprite (slot 0 shown as magenta where transparency is not supported).

    converted/sprites/<set>.png     balls, shot, bomb, bonus (falling bonus, 11 frames), enemy_<type>
    converted/sprites/sprites.json  per sheet: the source labels in frame order, rows per frame, colour registers

Enemy colours: colour 23 is fixed ($640), 21 / 22 are set per type by DoLoch; the shipped game's values for the five
types it uses (sp1 leaf, sp2 CRACK, sp3 spear, sp6 man, sp8 ball; tools/assets/make_game.py SHIPPED_ENEMY_COLOURS),
the 1995 source's for sp4 (GKUGEL) and Sp5 (Rotate, Battle mode only), which the game does not use in the one player
game. The shot / bonus colours 29-31: $1BE is copper-cycled per line in the game; the PNG shows the base values.

    .buildtools/venv/bin/python -I tools/convert/slice_sprites.py           write converted/sprites
    .buildtools/venv/bin/python -I tools/convert/slice_sprites.py --check   the PNGs give back the sprite words"""
import re, os, sys, json, numpy as np
from PIL import Image
root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
out = f'{root}/converted/sprites'


def parse(path):
    """label -> its dc.w words (labels whose dc.w lines hold only numbers)"""
    labs = {}; cur = None
    for line in open(path, encoding='latin-1'):
        line = line.split(';')[0].rstrip()
        m = re.match(r'^([A-Za-z0-9_]+):\s*(.*)$', line)
        if m: cur = m.group(1); labs[cur] = []; line = m.group(2)
        m = re.match(r'^\s*dc\.w\s+(.*)$', line, re.I)
        if m and cur:
            for t in m.group(1).split(','):
                t = t.strip()
                if re.fullmatch(r'\$[0-9a-fA-F]+', t): labs[cur].append(int(t[1:], 16))
                elif re.fullmatch(r'\d+', t): labs[cur].append(int(t))
                else: labs[cur] = None; cur = None; break
        elif line.strip() and not m and cur and not re.match(r'^\s*dc\.', line, re.I): cur = None
    return {k: v for k, v in labs.items() if v}


L = parse(f'{root}/amiga/source/game.s'); L.update(parse(f'{root}/amiga/source/Sprites.i'))
BALL, BONUS = (0xddd, 0xaaa, 0x113), (0xa71, 0xd93, 0xfff)   # colours 17-19 (sprites 0/1), 29-31 (sprites 6/7)
enemy = lambda c1, c2: (c1, c2, 0x640)                        # colours 21-23 (sprites 2/3)
# sheet -> (labels in frame order, skip the 2 control words, colours, colour registers, note)
SETS = {
    'balls': (['sprite1', 'sprite2'], True, BALL, '17-19', 'ball, second ball (sprites 0 / 1)'),
    'shot': (['shoot1'], True, BONUS, '29-31', 'laser shot (sprite 6)'),
    'bomb': (['fspr3'], True, enemy(0x310, 0x850), '21-23', 'bomb of the Battle mode (sprite 3; not ported)'),
    'bonus': (['fspr1'] + [f'fs{k}' for k in range(2, 12)], True, BONUS, '29-31', 'falling bonus, 11 frames (sprite 7)'),
    'enemy_leaf': ([f'Blatt{k}' for k in range(1, 7)], False, enemy(0xa75, 0xca8), '21-23', 'sp1, shipped colours'),
    'enemy_crack': ([f'CRACK{k}' for k in range(1, 30)], False, enemy(0xaaa, 0x666), '21-23', 'sp2, shipped colours'),
    'enemy_spear': (['LANZE1'], False, enemy(0xaaa, 0xa75), '21-23', 'sp3, shipped colours'),
    'enemy_man': (['MAN1', 'MAN2'], False, enemy(0x555, 0xa75), '21-23', 'sp6, shipped colours'),
    'enemy_ball': (['Kugel'], False, enemy(0xaaa, 0x666), '21-23', 'sp8, shipped colours'),
    'enemy_gkugel': (['GKUGEL1'], False, enemy(0xfca, 0xc97), '21-23', 'sp4, not used by the game; source colours'),
    'enemy_rotate': ([f'Rotate{k}' for k in range(1, 11)], False, enemy(0xa00, 0xf00), '21-23', 'Sp5, Battle mode only (not ported); source colours'),
}


def rows_of(lab, skip):
    w = L[lab][2:] if skip else L[lab]
    return [(w[i], w[i + 1]) for i in range(0, len(w) - 1, 2)]


def write():
    os.makedirs(out, exist_ok=True)
    meta = {}
    for name, (labs, skip, cols, regs, note) in SETS.items():
        frames = [rows_of(lab, skip) for lab in labs]
        h = max(len(f) for f in frames)
        a = np.zeros((h, 16 * len(frames)), np.uint8)
        for k, rows in enumerate(frames):
            for y, (A, B) in enumerate(rows):
                for x in range(16):
                    a[y, 16 * k + x] = ((A >> (15 - x)) & 1) | (((B >> (15 - x)) & 1) << 1)
        img = Image.fromarray(a, 'P')
        img.putpalette([255, 0, 255] + [((c >> s) & 15) * 17 for c in cols for s in (8, 4, 0)])
        img.save(f'{out}/{name}.png', 'PNG', optimize=False, transparency=0)
        meta[f'{name}.png'] = {'labels': labs, 'rows': [len(f) for f in frames], 'control_words': skip,
                               'colours': [f'${c:03X}' for c in cols], 'registers': regs, 'note': note}
    json.dump(meta, open(f'{out}/sprites.json', 'w'), indent=1)
    print(f'converted/sprites: {len(meta)} sheets + sprites.json')


def check():
    """every frame of every sheet gives back its sprite words"""
    meta = json.load(open(f'{out}/sprites.json')); bad = 0
    for png, info in meta.items():
        a = np.array(Image.open(f'{out}/{png}'))
        for k, (lab, n) in enumerate(zip(info['labels'], info['rows'])):
            back = []
            for y in range(n):
                px = a[y, 16 * k:16 * k + 16]
                back += [int(''.join(str(v & 1) for v in px), 2), int(''.join(str(v >> 1) for v in px), 2)]
            want = [w for row in rows_of(lab, info['control_words']) for w in row]
            if back != want: print(f'{png} {lab}: DIFFERS'); bad += 1
        print(f"{png:20} {len(info['labels'])} frames")
    print('all sheets give back the sprite words' if not bad else f'{bad} problem(s)')
    return bad == 0


if __name__ == '__main__':
    if '--check' in sys.argv: sys.exit(0 if check() else 1)
    write()
