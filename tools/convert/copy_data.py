#!/usr/bin/env python3
"""The game's data files that need no conversion, from amiga/data into converted/ (the generators read converted/
only):

    converted/stages/Stage_A.json .. Stage_O.json the 15 stage files (32 levels x 190 bytes + 64; A, N, O recovered
                                                  from the ADF, F / G the 1995 levels) as level JSON (v2,
                                                  tools/assets/levels.py: they give back the same bytes)
    converted/bin/Bahn.bin                        the 10 enemy paths (Datas/Bahn, 5120 bytes), copied
    converted/bin/Music.bin                       the music file: the 68000 player with its songs (Sound/Music; the C
                                                  player reads its songs, made for $20000), copied

    .buildtools/venv/bin/python -I tools/convert/copy_data.py           write them
    .buildtools/venv/bin/python -I tools/convert/copy_data.py --check   they give back amiga/data"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'assets'))
from amiga_data import load
import levels

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
STAGES = {f'stages/Stage_{c}.json': (c, f'Stages/Stage_{c}') for c in 'ABCDEFGHIJKLMNO'}
FILES = {'bin/Bahn.bin': 'Datas/Bahn', 'bin/Music.bin': 'Sound/Music'}


def write():
    for dst, (letter, src) in STAGES.items():
        path = f'{ROOT}/converted/{dst}'
        os.makedirs(os.path.dirname(path), exist_ok=True)
        open(path, 'w', encoding='utf-8').write(levels.stage_text(load(src), letter))
    for dst, src in FILES.items():
        path = f'{ROOT}/converted/{dst}'
        os.makedirs(os.path.dirname(path), exist_ok=True)
        open(path, 'wb').write(load(src))
    print(f'converted: {len(STAGES)} stage files (stages/), {len(FILES)} files (bin/)')


def check():
    bad = [dst for dst, (letter, src) in STAGES.items() if levels.stage_bytes(f'{ROOT}/converted/{dst}') != load(src)]
    bad += [dst for dst, src in FILES.items() if open(f'{ROOT}/converted/{dst}', 'rb').read() != load(src)]
    print('all stages and copies give back amiga/data' if not bad else f'different: {bad}')
    return not bad


if __name__ == '__main__':
    if '--check' in sys.argv: sys.exit(0 if check() else 1)
    write()
