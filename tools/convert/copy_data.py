#!/usr/bin/env python3
"""The game's data files that need no conversion, copied unchanged from amiga/data into converted/ (step 2 of the plan
in docs/TODO.md: the generators shall read converted/ only):

    converted/stages/Stage_A.raw .. Stage_O.raw   the 15 stage files (32 levels x 190 bytes + 64; A, N, O recovered
                                                  from the ADF, F / G the 1995 levels)
    converted/bin/Bahn.bin                        the 10 enemy paths (Datas/Bahn, 5120 bytes)
    converted/bin/Music.bin                       the music file: the 68000 player with its songs (Sound/Music; the C
                                                  player reads its songs, made for $20000)

    .buildtools/venv/bin/python -I tools/convert/copy_data.py           write them
    .buildtools/venv/bin/python -I tools/convert/copy_data.py --check   they equal amiga/data"""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from amiga_data import load

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
FILES = {**{f'stages/Stage_{c}.raw': f'Stages/Stage_{c}' for c in 'ABCDEFGHIJKLMNO'},
         'bin/Bahn.bin': 'Datas/Bahn', 'bin/Music.bin': 'Sound/Music'}


def write():
    for dst, src in FILES.items():
        path = f'{ROOT}/converted/{dst}'
        os.makedirs(os.path.dirname(path), exist_ok=True)
        open(path, 'wb').write(load(src))
    print(f'converted: {len(FILES)} files (stages/, bin/)')


def check():
    bad = [dst for dst, src in FILES.items() if open(f'{ROOT}/converted/{dst}', 'rb').read() != load(src)]
    print('all copies equal amiga/data' if not bad else f'different: {bad}')
    return not bad


if __name__ == '__main__':
    if '--check' in sys.argv: sys.exit(0 if check() else 1)
    write()
