#!/usr/bin/env python3
"""The web version's WebAssembly build (build/web/app/crack.wasm, from port/web/app/crack.c and the C core) against the
Mac build of the same C code (port/core/test/flow_trace.c): the same random input (the same generator), every
frame the screen, a hash of the picture and a hash of 882 audio samples must be the same.

    .buildtools/venv/bin/python port/web/app/test_wasm.py [--seed N] [--frames N] [--start 0..5] [--worklet]
--worklet: the sound as the page plays it with the AudioWorklet (app/audio.js, code review 2026-12-26 L16): a second
instance of the module with only the WAVs and the music renders it, fed with the requests the first one collects
(wa_audio_remote, wa_reqs, wa_apply); the audio hashes must be the same.
Needs `make web-build` (the wasm module) and wasmtime (.buildtools/venv: pip install wasmtime)."""
import argparse, os, subprocess, sys
import wasmtime

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
A = f'{ROOT}/build/assets'
FILES = ([f'game/stages/Stage_{c}.raw' for c in 'ABCDE'] + ['game/bin/Bahn.raw', 'game/bin/enemy.bin',
         'game/bin/gfx.bin', 'intro2/bin/intro2.bin', 'menu/bin/menu.bin', 'hiscore/bin/hiscore.bin']
         + [f'game/sound/{n}.wav' for n in ('BallStein', 'BallHolz', 'BallStock', 'StockZerfall',
         'Harve', 'Schuss', 'ScoreSound', 'SpritePlopp', 'ClockTick')] + ['intro2/sound/music.bin', 'game/stages/Demo.raw',
         'game/stages/Start.raw'])
SCREENS = ['Intro2', 'Menu', 'Game', 'Demo', 'Hiscore', 'Loading']
KEYS = [0, 1, 2, 4, 5, 6, 7, 3]   # Escape, Enter, Space, Up, Down, Left, Right, Backspace (CG_FK_*)
CHARS = 'acdhkxp3A '


class Rnd:
    def __init__(self, s): self.s = s & 0xFFFFFFFF
    def next(self):
        self.s = (self.s * 1664525 + 1013904223) & 0xFFFFFFFF
        return self.s >> 8
    def below(self, n): return self.next() % n
    def f(self, lo, hi): return lo + (hi - lo) * (self.next() / 16777216.0)


def instance(store, module, ids):
    """an instance with the data files `ids`; its exports as functions and its memory"""
    ex = wasmtime.Instance(store, module, []).exports(store)
    fn = lambda name: (lambda *a: ex[name](store, *a))
    mem = ex['memory']
    for i in ids:
        d = open(f'{A}/{FILES[i]}', 'rb').read()
        p = fn('wa_alloc')(len(d))
        mem.write(store, d, p)
        fn('wa_file')(i, p, len(d))
    return fn, mem


def wasm_trace(seed, frames, start, worklet=False):
    store = wasmtime.Store()
    module = wasmtime.Module.from_file(store.engine, f'{ROOT}/build/web/app/crack.wasm')
    fn, mem = instance(store, module, range(len(FILES)))
    assert fn('wa_init')(start, seed, ord('A'), 1, 0, 0, -1), 'wa_init'   # -1: no stored settings
    if worklet:   # audio.js: the sound instance (crack.c wa_file: 11..20 the WAVs and the music; app.js soundFiles)
        first = next(i for i, f in enumerate(FILES) if f.startswith('game/sound/'))
        snd, smem = instance(store, module, range(first, FILES.index('intro2/sound/music.bin') + 1))
        assert snd('wa_audio_init')(44100.0), 'wa_audio_init (worklet)'
        fn('wa_audio_remote')(1)
        size = fn('wa_req_size')()
        sbuf = snd('wa_alloc')(256 * size)
    else:
        assert fn('wa_audio_init')(44100.0), 'wa_audio_init'
    fn('wa_viewport')(960.0, 600.0)
    r, down, out = Rnd(seed), 0, []
    for n in range(frames):
        if r.below(8) == 0:
            k = r.below(9)
            if k in (0, 1):
                x = r.f(0.0, 960.0); y = r.f(0.0, 600.0); fn('wa_pointer')(x, y)
            elif k == 2:
                down ^= 1; fn('wa_button')(0, down)
            elif k == 3:
                key = KEYS[r.below(8)]; d = int(r.below(3) != 0)
                if key != 0 or r.below(5) == 0:
                    fn('wa_key')(key, 0, d, 0)
            elif k == 4:
                c = CHARS[r.below(10)]; d = int(r.below(3) != 0); fn('wa_key')(12, ord(c), d, 0)
            elif k == 5:
                fn('wa_wheel')(r.f(-200.0, 200.0))
            elif k == 6:
                dx = r.f(-20.0, 20.0); dy = r.f(-20.0, 20.0); fn('wa_mouse_motion')(dx, dy)
            elif k == 7:
                fn('wa_pointer_move')(r.f(-30.0, 30.0))
            else:
                x = r.f(0.0, 960.0); y = r.f(0.0, 600.0); fn('wa_drag_begin')(x, y); fn('wa_drag')(r.f(-60.0, 60.0))
        fn('wa_step')()
        if worklet:   # app.js sendSound, audio.js apply: the frame's requests into the sound instance
            k = fn('wa_req_n')()
            assert k <= 256, k
            smem.write(store, mem.read(store, fn('wa_reqs')(), fn('wa_reqs')() + k * size), sbuf)
            fn('wa_req_clear')()
            snd('wa_apply')(sbuf, k)
            ha = snd('wa_audio_hash')(882) & (2 ** 64 - 1)
        else:
            ha = fn('wa_audio_hash')(882) & (2 ** 64 - 1)
        hp = fn('wa_frame_hash')() & (2 ** 64 - 1)
        out.append(f'{n} {SCREENS[fn("wa_screen")()]} {hp:016x} {ha:016x}')
    return out


def main():
    a = argparse.ArgumentParser()
    a.add_argument('--seed', type=int, default=1)
    a.add_argument('--frames', type=int, default=3000)
    a.add_argument('--start', type=int, default=0)
    a.add_argument('--worklet', action='store_true', help='the sound through a second instance, as app/audio.js')
    o = a.parse_args()
    subprocess.run([f'{ROOT}/port/scripts/ctool.sh', 'flow_trace'], check=True, stdout=subprocess.DEVNULL)
    ref = subprocess.run([f'{ROOT}/build/work/ctools/flow_trace', str(o.seed), str(o.frames), str(o.start)],
                         capture_output=True, text=True, check=True).stdout.splitlines()
    got = wasm_trace(o.seed, o.frames, o.start, o.worklet)
    n = next((i for i, (x, y) in enumerate(zip(ref, got)) if x != y), None)
    if n is not None or len(ref) != len(got):
        sys.exit(f'DIFFERENT at frame {n}:\n  Mac  {ref[n] if n is not None else len(ref)}\n  wasm {got[n] if n is not None else len(got)}')
    print(f'wasm = Mac build: {len(got)} frames (seed {o.seed}, start {o.start}; screens {sorted(set(l.split()[1] for l in got))}), '
          'every picture and the audio' + (' (through the worklet\'s instance)' if o.worklet else ''))


if __name__ == '__main__':
    main()
