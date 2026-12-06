#!/usr/bin/env python3
"""The C music player (port/core/cg_music.c) against the original 68000 player (amiga/data/Sound/Music) in the
68000 emulator (machine68k, port/tools/amiga/music_reloc.py): song A for --ticks-a ticks, song B for --ticks-b ticks
(its patterns are all read by tick 9729), the cleanup. Every Paula register write of every call must be the same, in
the same order (an LC value as an offset into the file). The original's audio interrupt does not run in the emulator;
the C player's cm_audio_irq is therefore not part of the comparison. --c-music / --c-base: the file the C player reads
(the original runs on --music); e.g. player.s assembled for another address (vasm -DMUSIC=$24000):

    .buildtools/venv/bin/python port/core/test/compare_music.py [--c-music FILE --c-base 0x24000]
(The Amiga version uses the original file unchanged, with base $20000: the default.)"""
import argparse, os, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
sys.path.insert(0, f'{ROOT}/port/tools/amiga')
import music_reloc as M


def original(d, ta, tb):
    p = M.Player(d, M.BASE)
    seq = [M.INIT_A] + [M.TICK] * ta + [M.INIT_B] + [M.TICK] * tb + [M.CLEANUP]
    for off in seq:
        yield [(reg, width, v) for kind, reg, width, (vk, v) in p.call(off) if kind == 'hw']


def c_player(music, ta, tb, base):
    exe = f'{ROOT}/build/work/music_trace'
    os.makedirs(os.path.dirname(exe), exist_ok=True)
    subprocess.run(['cc', '-O2', '-std=c99', '-Wall', '-Wextra', '-I', f'{ROOT}/port/core', '-o', exe,
                    f'{ROOT}/port/core/cg_music.c', f'{ROOT}/port/core/test/music_trace.c'], check=True)
    out = subprocess.run([exe, music, str(ta), str(tb), hex(base)], check=True, capture_output=True, text=True)
    if out.stderr:
        print('C player:', out.stderr.strip())
    calls = []
    for line in out.stdout.splitlines():
        if line.startswith('call'):
            calls.append([])
        else:
            r, wd, v = line.split()
            calls[-1].append((int(r, 16), int(wd), int(v, 16)))
    return calls


def main():
    a = argparse.ArgumentParser()
    a.add_argument('--music', default=f'{ROOT}/amiga/data/Sound/Music')
    a.add_argument('--ticks-a', type=int, default=899)
    a.add_argument('--c-music', help='the file for the C player (default: --music)')
    a.add_argument('--c-base', type=lambda x: int(x, 0), default=M.BASE, help='its base address')
    a.add_argument('--ticks-b', type=int, default=12000)
    o = a.parse_args()
    d = open(o.music, 'rb').read()
    c = c_player(o.c_music or o.music, o.ticks_a, o.ticks_b, o.c_base)
    n = writes = 0
    for n, x in enumerate(original(d, o.ticks_a, o.ticks_b)):
        y = c[n] if n < len(c) else None
        if x != y:
            k = next((i for i, (p, q) in enumerate(zip(x, y or [])) if p != q), min(len(x), len(y or [])))
            sys.exit(f'DIFFERENT in call {n}, write {k}:\n  original {[(hex(r), w, hex(v)) for r, w, v in x[k:k + 4]]}\n'
                     f'  C        {[(hex(r), w, hex(v)) for r, w, v in (y or [])[k:k + 4]]}')
        writes += len(x)
    if n + 1 != len(c):
        sys.exit(f'DIFFERENT number of calls: original {n + 1}, C {len(c)}')
    print(f'the C player and the original: {n + 1} calls, {writes} Paula register writes, identical')


if __name__ == '__main__':
    main()
