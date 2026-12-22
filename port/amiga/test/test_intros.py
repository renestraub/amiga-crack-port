#!/usr/bin/env python3
"""Run intro 1 and intro 2 (port/amiga/game/intro1.c, intro2.c) in the machine68k 68000 emulator: built with
-DPROFILE -DINTROTEST (no OS, no blitter, no raster beam), the data preloaded (intro 1 at the start, the music when the program
enters music_load at intro 1's end, intro 2's block at its load_block). Prints the phases and counters; a left click ends intro 2 at --click.
Checks the logic and that nothing hangs (no picture).

    .buildtools/venv/bin/python port/amiga/test/test_intros.py --click 1300
Needs build/work/amiga/intro1.bin, intro2.bin (port/scripts/amiga.sh) and the Amiga tools in .buildtools/amiga (port/scripts/amiga_tools.sh)."""
import argparse, os, re, subprocess
import machine68k as m

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
W, T = f'{ROOT}/build/work/amiga/introtest', f'{ROOT}/.buildtools/amiga'
LOAD, STACK, RET = 0x1000, 0xF00, 0xF80
I1, MUSIC, I2 = 0x24000, 0x24000, 0x3FC80
P1 = ['fade', 'main', 'presents', 'delay', 'wait', 'fadeout', 'done']
P2 = ['boot', 'reveal', 'main', 'fade', 'done']


def run(cmd):
    subprocess.run(cmd, check=True, cwd=ROOT)


def build():
    os.makedirs(W, exist_ok=True)
    objs = []
    for src in ['port/amiga/start.s', 'port/amiga/runtime.s', 'port/amiga/music_irq.s', 'port/amiga/rubble.s']:
        o = f'{W}/{os.path.basename(src)[:-2]}.o'
        run([f'{T}/vasmm68k_mot', '-quiet', '-m68000', '-Fvobj', '-o', o, src])
        objs.append(o)
    for src in ['port/amiga/game/main.c', 'port/amiga/game/hw.c', 'port/amiga/game/game.c', 'port/amiga/game/menu.c',
                'port/amiga/game/hiscore.c', 'port/amiga/game/intro1.c', 'port/amiga/game/intro2.c', 'port/amiga/game/rawdisk.c',
                'port/core/cg_game.c', 'port/core/cg_music.c', 'port/core/cg_menu.c', 'port/core/cg_intro1.c', 'port/core/cg_intro2.c', 'port/core/cg_hiscore.c']:
        base = f'{W}/{os.path.basename(src)[:-2]}'
        run([f'{T}/vbccm68k', '-quiet', '-c99', '-cpu=68000', '-O=1', '-DPROFILE=1', '-DINTROTEST',
             '-Iport/core', '-Iport/amiga/game', '-Ibuild/work/amiga', src, f'-o={base}.s'])
        run([f'{T}/vasmm68k_mot', '-quiet', '-m68000', '-Fvobj', '-o', f'{base}.o', f'{base}.s'])
        objs.insert(1, f'{base}.o')
    mp = subprocess.run([f'{T}/vlink', '-brawbin1', '-T', 'port/amiga/link.ld', '-M', '-o', f'{W}/introtest.bin'] + objs,
                        check=True, cwd=ROOT, capture_output=True, text=True).stdout
    return {n: int(a, 16) for a, n in re.findall(r'^\s+0x([0-9a-f]+) (_[A-Za-z_0-9]+): global', mp, re.M)}


def main():
    a = argparse.ArgumentParser()
    a.add_argument('--click', type=int, default=1300, help='intro 2 counter at which the left button is pressed')
    a.add_argument('--every', type=int, default=100)
    o = a.parse_args()
    syms = build()
    mc = m.Machine(m.CPUType.M68000, 16384)
    mem, cpu, R = mc.mem, mc.cpu, m.Register
    mem.w_block(LOAD, open(f'{W}/introtest.bin', 'rb').read()[:0x78000 - LOAD])
    mem.w_block(I1, open(f'{ROOT}/build/work/amiga/intro1.bin', 'rb').read())
    mem.w8(0xBFE001, 0x40)   # left mouse button up
    mem.w16(0xDFF016, 0xFFFF)
    mem.w16(RET, 0x60FE)
    mem.w32(STACK, RET)
    cpu.w_reg(R.A7, STACK)
    cpu.w_pc(LOAD)
    i2, lb, last, halt, steps = syms['_music_load'], syms['_load_block'], -1, syms['_halt'], 0
    loaded = 0   # 1: the music preloaded, 2: intro 2's block too
    while cpu.r_pc() != RET:
        fine = loaded < 2 and mem.r32(0x104) >= 5   # intro 1 fades out: one instruction at a time (catch music_load)
        cpu.execute(1 if fine else 100)
        steps += 1
        pc = cpu.r_pc()
        if loaded == 0 and pc == i2:   # the music when intro 1's end sets it up (the original file; its pointers are for $20000)
            mem.w_block(MUSIC, open(f'{ROOT}/build/work/amiga/music.bin', 'rb').read())
            loaded = 1
        elif loaded == 1 and pc == lb:   # the block when it is loaded (as the program does)
            mem.w_block(I2, open(f'{ROOT}/build/work/amiga/intro2.bin', 'rb').read())
            loaded = 2
            print('intro 2: data preloaded')
        if halt <= pc < halt + 16:
            print(f'halt() reached, colour ${mem.r16(0xDFF180):03X}')
            return
        f = mem.r32(0x100)
        if f != last:
            last = f
            ph, c = mem.r32(0x104), mem.r32(0x108)
            name = P1[ph] if ph < 16 else P2[ph - 16]
            if ph >= 16 and ph - 16 == 2 and c >= o.click:
                mem.w8(0xBFE001, 0x00)   # left button down
            if f % o.every == 0 or name in ('done', 'fadeout') and f % 5 == 0:
                print(f'frame {f:5d}: intro {1 if ph < 16 else 2} {name:8s} counter {c}')
    print(f'both intros ended after {mem.r32(0x100)} frames; music volume ${mem.r16(syms["_music_player"] + 12):02X} (CmPlayer.volume), '
          f'vector $70 = ${mem.r32(0x70):X}')


if __name__ == '__main__':
    main()
