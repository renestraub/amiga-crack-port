#!/usr/bin/env python3
"""DIV128 of the music player (port/core/cg_music.c) against the real division, on the host and on the 68000:
div128_test.c is built with cc and with vbcc (-O=1 as the Amiga build, linked with port/amiga/start.s and
runtime.s: its v / 128 calls __divs) and run in the machine68k emulator, which also times both forms.

    .buildtools/venv/bin/python port/core/test/test_div128.py
Needs the Amiga tools in .buildtools/amiga (port/scripts/amiga_tools.sh)."""
import os, subprocess, sys
import machine68k as m

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
T, W = f'{ROOT}/.buildtools/amiga', f'{ROOT}/build/work/div128'
SRC = f'{ROOT}/port/core/test/div128_test.c'
LOAD, STACK, RET = 0x11000, 0x10F00, 0x10F80


def run(cmd):
    subprocess.run(cmd, check=True, cwd=ROOT)


def host():
    run(['cc', '-O2', '-std=c99', '-Wall', '-Iport/core', SRC, '-o', f'{W}/div128_host'])
    r = subprocess.run([f'{W}/div128_host'], capture_output=True, text=True)
    print('host:', r.stdout.strip())
    return r.returncode == 0


def m68k():
    objs = []
    for src in ['port/amiga/start.s', 'port/amiga/runtime.s']:
        o = f'{W}/{os.path.basename(src)[:-2]}.o'
        run([f'{T}/vasmm68k_mot', '-quiet', '-m68000', '-Fvobj', '-o', o, src])
        objs.append(o)
    run([f'{T}/vbccm68k', '-quiet', '-c99', '-cpu=68000', '-O=1', '-Iport/core', SRC, f'-o={W}/div128.s'])
    run([f'{T}/vasmm68k_mot', '-quiet', '-m68000', '-Fvobj', '-o', f'{W}/div128.o', f'{W}/div128.s'])
    objs.insert(1, f'{W}/div128.o')
    run([f'{T}/vlink', '-brawbin1', '-T', 'port/amiga/link.ld', '-o', f'{W}/div128.bin'] + objs)
    mc = m.Machine(m.CPUType.M68000, 16384)
    mem, cpu = mc.mem, mc.cpu
    mem.w_block(LOAD, open(f'{W}/div128.bin', 'rb').read())
    mem.w16(RET, 0x60FE)
    mem.w32(STACK, RET)
    cpu.w_reg(m.Register.A7, STACK)
    cpu.w_pc(LOAD)
    cyc = [0, 0, 0, 0]
    while cpu.r_pc() != RET:
        ph = mem.r32(0x10C)
        cyc[ph] += cpu.execute(200 if ph else 100000).cycles
    n, bad, first = mem.r32(0x100), mem.r32(0x104), mem.r32(0x108)
    first -= (1 << 32) if first >> 31 else 0
    print(f'68000: {n} values, {bad} different' + (f', first {first}' if bad else ''))
    loop = cyc[3] / 10000
    print(f'68000 per division (vbcc -O=1, loop of {loop:.0f} cycles subtracted): __divs {cyc[1] / 10000 - loop:.0f} cycles, '
          f'DIV128 {cyc[2] / 10000 - loop:.0f} cycles')
    return bad == 0


def main():
    os.makedirs(W, exist_ok=True)
    ok = host()
    ok = m68k() and ok
    sys.exit(0 if ok else 'DIV128 differs from the division')


if __name__ == '__main__':
    main()
