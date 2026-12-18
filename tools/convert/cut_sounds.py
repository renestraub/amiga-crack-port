#!/usr/bin/env python3
"""The sound effects as WAV files in converted/sound (step 4 of the plan in docs/TODO.md), cut from the sample bank
amiga/data/Sound/SoundFX: the game loads that file to BallStein, so the samples are the ds.b buffers of game.s from
BallStein on, in their order and sizes (BallStein, BallHolz, BallStock, StockZerfall, Schuss, SpritePlopp,
ScoreSound, Harve, NussFangen = 67584 bytes = the file). NussFangen (the coconut game's catch sound) is not
written: the coconut game is gone from v2 and nothing reads it.

    converted/sound/<name>.wav   8 bit mono; the Amiga's signed samples as WAV's unsigned bytes (+128); sample rate =
                                 the PAL clock 3546895 Hz / the Paula period the game plays the sample at: 180, Harve
                                 170 (SoundOn7, the caught falling bonus; the level change plays it at 180)

    .buildtools/venv/bin/python -I tools/convert/cut_sounds.py           write converted/sound
    .buildtools/venv/bin/python -I tools/convert/cut_sounds.py --check   the WAVs give back the sample bank"""
import os, re, sys, wave
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from amiga_data import load

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = f'{ROOT}/converted/sound'
PAL = 3546895
PERIOD = {'Harve': 170}   # all others 180
SKIP = {'NussFangen'}     # coconut game only; the last sample of the bank


def samples():
    """(name, length) of the ds.b buffers of game.s from BallStein on, as long as they fill the sample bank"""
    src = open(f'{ROOT}/amiga/source/game.s', encoding='latin-1').read().split('\n')
    i = next(k for k, l in enumerate(src) if l.startswith('BallStein:'))
    out, total, size = [], 0, len(load('Sound/SoundFX'))
    for l in src[i:]:
        m = re.match(r'^(\w+):\s+ds\.b\s+(\d+)\s*$', l)
        if not m or total >= size: break
        out.append((m.group(1), int(m.group(2)))); total += int(m.group(2))
    assert total == size, (total, size)
    return out


def write():
    os.makedirs(OUT, exist_ok=True)
    bank, off = load('Sound/SoundFX'), 0
    for name, n in samples():
        if name in SKIP:
            off += n; continue
        with wave.open(f'{OUT}/{name}.wav', 'wb') as w:
            w.setnchannels(1); w.setsampwidth(1); w.setframerate(round(PAL / PERIOD.get(name, 180)))
            w.writeframes(bytes(b ^ 0x80 for b in bank[off:off + n]))
        off += n
    print(f'converted/sound: {len(samples()) - len(SKIP)} WAVs')


def check():
    back, skipped = b'', 0
    for name, n in samples():
        if name in SKIP:
            skipped += n; continue
        with wave.open(f'{OUT}/{name}.wav') as w:
            back += bytes(b ^ 0x80 for b in w.readframes(w.getnframes()))
    ok = back == load('Sound/SoundFX')[:len(back)] and len(back) + skipped == len(load('Sound/SoundFX'))
    print('the WAVs give back the sample bank' if ok else 'the WAVs DIFFER from the sample bank')
    return ok


if __name__ == '__main__':
    if '--check' in sys.argv: sys.exit(0 if check() else 1)
    write()
