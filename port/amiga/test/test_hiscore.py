#!/usr/bin/env python3
"""Run the hall of fame name entry (port/amiga/game/hiscore.c) in the machine68k 68000 emulator: built with
-DPROFILE -DHITEST=N (no OS, the hall of fame block and the list preloaded), N frames, prints Herby's position and
the phase every few frames. The emulator has no blitter: this checks the logic, not the picture.

    .buildtools/venv/bin/python port/amiga/test/test_hiscore.py --frames 400
Needs build/work/amiga/hisc.bin and hilist.bin (port/scripts/amiga.sh) and the Amiga tools in .buildtools/amiga (port/scripts/amiga_tools.sh)."""
import argparse, os, re, subprocess
import machine68k as m

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
W, T = f'{ROOT}/build/work/amiga/hitest', f'{ROOT}/.buildtools/amiga'
LOAD, LIST, STACK, RET = 0x1000, 0x7E800, 0xF00, 0xF80   # LIST: main.c HITEST
LD = f'{ROOT}/build/work/amiga/link.ld'   # the build's link script: the regions of memmap.h (make_memmap.py)
PHASES = ['walk', 'name', 'wait', 'jump', 'list', 'hammer']


def run(cmd):
    subprocess.run(cmd, check=True, cwd=ROOT)


def build(frames):
    os.makedirs(W, exist_ok=True)
    objs = []
    for src in ['port/amiga/start.s', 'port/amiga/runtime.s', 'port/amiga/music_irq.s', 'port/amiga/rubble.s']:
        o = f'{W}/{os.path.basename(src)[:-2]}.o'
        run([f'{T}/vasmm68k_mot', '-quiet', '-m68000', '-Fvobj', '-o', o, src])
        objs.append(o)
    for src in ['main', 'hw', 'game', 'menu', 'hiscore', 'intro2', 'rawdisk', 'mfm', 'hilist']:
        base = f'{W}/{src}'
        run([f'{T}/vbccm68k', '-quiet', '-c99', '-cpu=68000', '-O=1', '-DPROFILE=1', f'-DHITEST={frames}',
             '-Iport/core', '-Iport/amiga/game', '-Ibuild/work/amiga', f'port/amiga/game/{src}.c', f'-o={base}.s'])
        run([f'{T}/vasmm68k_mot', '-quiet', '-m68000', '-Fvobj', '-o', f'{base}.o', f'{base}.s'])
        objs.insert(1, f'{base}.o')
    for core in ['cg_game', 'cg_music', 'cg_menu', 'cg_intro2', 'cg_hiscore', 'cg_data']:
        run([f'{T}/vbccm68k', '-quiet', '-c99', '-cpu=68000', '-O=1', '-Iport/core', f'port/core/{core}.c', f'-o={W}/{core}.s'])
        run([f'{T}/vasmm68k_mot', '-quiet', '-m68000', '-Fvobj', '-o', f'{W}/{core}.o', f'{W}/{core}.s'])
        objs.insert(1, f'{W}/{core}.o')
    mp = subprocess.run([f'{T}/vlink', '-brawbin1', '-T', LD, '-M', '-o', f'{W}/hitest.bin'] + objs,
                        check=True, cwd=ROOT, capture_output=True, text=True).stdout
    return {n: int(a, 16) for a, n in re.findall(r'^\s+0x([0-9a-f]+) (_[A-Za-z_0-9]+): global', mp, re.M)}


def main():
    a = argparse.ArgumentParser()
    a.add_argument('--frames', type=int, default=400)
    a.add_argument('--every', type=int, default=20)
    a.add_argument('--keys', default='', help='frame:rawcode,... key presses (raw Amiga key codes, hex)')
    o = a.parse_args()
    DATA = build(o.frames)['_mem_h_data']   # memmap.h MEM_H_DATA (hiscore.c HDATA)
    keys = {}
    for k in filter(None, o.keys.split(',')):
        f, c = k.split(':')
        keys[int(f)] = int(c, 16)
    mc = m.Machine(m.CPUType.M68000, 16384)
    mem, cpu, R = mc.mem, mc.cpu, m.Register
    mem.w_block(LOAD, open(f'{W}/hitest.bin', 'rb').read())
    mem.w_block(DATA, open(f'{ROOT}/build/work/amiga/hisc.bin', 'rb').read())
    mem.w_block(LIST, open(f'{ROOT}/build/work/amiga/hilist.bin', 'rb').read())
    mem.w8(0xBFE001, 0x40)   # left mouse button up
    mem.w16(0xDFF016, 0xFFFF)  # right mouse button up
    mem.w16(RET, 0x60FE)
    mem.w32(STACK, RET)
    cpu.w_reg(R.A7, STACK)
    cpu.w_pc(LOAD)
    last = -1
    while cpu.r_pc() != RET:
        cpu.execute(200)
        f = mem.r32(0x100)
        if f != last:
            last = f
            if f in keys:   # a key in the CIA: ICR bit 3, SDR = ~(code rol 1)
                c = keys[f]
                mem.w8(0xBFEC01, (~((c << 1) | (c >> 7))) & 0xFF)
                mem.w8(0xBFED01, 0x08)
            else:
                mem.w8(0xBFED01, 0)
            if f % o.every == 0 or f in keys:
                ph = mem.r32(0x104)
                print(f'frame {f:4d}: phase {PHASES[ph] if ph < 6 else ph}, x {mem.r32(0x108) & 0xFFFF:4d}, '
                      f'frame of Herby {mem.r32(0x10c) & 0xFFFF:5d}, active {mem.r32(0x110)}, row {mem.r32(0x114)}, cursor {mem.r32(0x118) - (1 << 32) if mem.r32(0x118) >> 31 else mem.r32(0x118)}')


if __name__ == '__main__':
    main()
