#!/usr/bin/env python3
"""Run the coconut game (port/amiga/game/coconut.c) in the machine68k 68000 emulator: built with -DPROFILE -DCCNTEST
(no OS, no blitter, no raster beam), the block preloaded. The input comes from the test, with the formulas of the Rust
headless example (port/rust/crack-core/examples/headless.rs, `--screen coconut`): chase the coconut, every 5th
stretch walk blindly, a jump now and then, every third stretch the mouse instead of the keys. Prints the coconuts
caught at --every frames and compares them with the Rust coconut game (cargo, same seed) unless --no-rust.

    .tools/venv/bin/python port/amiga/test/test_coconut.py --seed 7
Needs build/work/amiga/ccn.bin (port/scripts/amiga.sh) and the tools in .tools/src."""
import argparse, os, re, subprocess
import machine68k as m

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
W, T = f'{ROOT}/build/work/amiga/ccntest', f'{ROOT}/.tools/src'
LOAD, STACK, RET, CDATA = 0x12000, 0x11F00, 0x11F80, 0x3EA00
LAST = 1640   # 1583 frames + the 40 frame hold + a little


def run(cmd):
    subprocess.run(cmd, check=True, cwd=ROOT)


def build():
    os.makedirs(W, exist_ok=True)
    objs = []
    for src in ['port/amiga/start.s', 'port/amiga/runtime.s', 'port/amiga/music_irq.s']:
        o = f'{W}/{os.path.basename(src)[:-2]}.o'
        run([f'{T}/vasm/vasmm68k_mot', '-quiet', '-m68000', '-Fvobj', '-o', o, src])
        objs.append(o)
    for src in ['main', 'hw', 'game', 'menu', 'hiscore', 'intro1', 'intro2', 'coconut']:
        base = f'{W}/{src}'
        run([f'{T}/vbcc/bin/vbccm68k', '-quiet', '-c99', '-cpu=68000', '-O=1', '-DPROFILE=1', '-DCCNTEST',
             '-Iport/core', '-Iport/amiga/game', '-Ibuild/work/amiga', f'port/amiga/game/{src}.c', f'-o={base}.s'])
        run([f'{T}/vasm/vasmm68k_mot', '-quiet', '-m68000', '-Fvobj', '-o', f'{base}.o', f'{base}.s'])
        objs.insert(1, f'{base}.o')
    for core in ['cg_game', 'cg_music']:
        run([f'{T}/vbcc/bin/vbccm68k', '-quiet', '-c99', '-cpu=68000', '-O=1', '-Iport/core', f'port/core/{core}.c', f'-o={W}/{core}.s'])
        run([f'{T}/vasm/vasmm68k_mot', '-quiet', '-m68000', '-Fvobj', '-o', f'{W}/{core}.o', f'{W}/{core}.s'])
        objs.insert(1, f'{W}/{core}.o')
    run([f'{T}/vlink/vlink', '-brawbin1', '-T', 'port/amiga/link.ld', '-o', f'{W}/ccntest.bin'] + objs)


def rust_nuts(seed, frames):
    out = subprocess.run(['cargo', 'run', '-q', '-p', 'crack-core', '--release', '--example', 'headless', '--', '--seed',
                          str(seed), '--screen', 'coconut', '--frames', ','.join(map(str, frames)), '--out',
                          f'{W}/rust'], cwd=f'{ROOT}/port/rust', check=True, capture_output=True, text=True).stdout
    return {int(f): int(n) for f, n in re.findall(r'frame (\d+): nuts (\d+)', out)}


def main():
    a = argparse.ArgumentParser()
    a.add_argument('--seed', type=int, default=7)
    a.add_argument('--every', type=int, default=100)
    a.add_argument('--no-rust', action='store_true')
    o = a.parse_args()
    build()
    mc = m.Machine(m.CPUType.M68000, 16384)
    mem, cpu, R = mc.mem, mc.cpu, m.Register
    mem.w_block(LOAD, open(f'{W}/ccntest.bin', 'rb').read()[:0x78000 - LOAD])
    mem.w_block(CDATA, open(f'{ROOT}/build/work/amiga/ccn.bin', 'rb').read())
    mem.w8(0xBFE001, 0x40)   # left mouse button up
    mem.w32(0x11C, o.seed)
    mem.w16(RET, 0x60FE)
    mem.w32(STACK, RET)
    cpu.w_reg(R.A7, STACK)
    cpu.w_pc(LOAD)
    s32 = lambda v: v - (1 << 32) if v & 0x80000000 else v
    f, nuts = 0, {}
    while cpu.r_pc() != RET:
        cpu.execute(2000)
        if mem.r32(0x120) != f + 1:   # coconut.c asks for the input of frame f (request f + 1)
            continue
        cc = mem.r32(0x10C)   # struct cc: h (x, y, img), w, n, ... (ints); nut_counter after 14 more ints
        hx, himg, nx, nimg = s32(mem.r32(cc)), s32(mem.r32(cc + 8)), s32(mem.r32(cc + 24)), s32(mem.r32(cc + 32))
        if f % o.every == 0 or f == LAST:
            nuts[f] = s32(mem.r32(cc + 4 * (9 + 5 + 6)))
            print(f'frame {f:5d}: Herby x {hx:3d} image {himg:2d}, coconut x {nx:3d} image {nimg}, nuts {nuts[f]}')
        k = f // 70   # the formulas of headless.rs
        dr, mouse = (k * 7 + k * k) % 5, k % 3 == 2
        d = nx - (hx + 21 + (50 if himg >= 10 else 0))
        r, l = ((dr in (0, 3), dr in (1, 4)) if k % 5 == 4 else (nimg == 33 and d > 8, nimg == 33 and d < -8))
        mem.w8(0x124, int(r and not mouse)); mem.w8(0x125, int(l and not mouse)); mem.w8(0x126, int(f % 390 == 320))
        mem.w8(0x127, (3 if r else -3 if l else 0) & 0xff if mouse else 0)
        mem.w32(0x114, f + 1)
        f += 1
    print(f'the game ended after {f} frames with {mem.r32(0x108)} coconuts')
    if not o.no_rust:
        rn = rust_nuts(o.seed, sorted(nuts))
        bad = [x for x in sorted(nuts) if rn.get(x) != nuts[x]]
        print('Rust: ' + ('the same coconut counts at all ' + str(len(nuts)) + ' frames' if not bad else
                          'different at frames ' + ', '.join(f'{x} (C {nuts[x]}, Rust {rn.get(x)})' for x in bad)))


if __name__ == '__main__':
    main()
