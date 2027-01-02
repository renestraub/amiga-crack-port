#!/usr/bin/env python3
"""Profile the Amiga game (port/amiga/game/game.c + the C core) in the machine68k 68000 emulator: build with
-DPROFILE=N (no OS, data block preloaded, scripted mouse, N frames), sample the program counter, print the 68000
cycles per frame of each function. CPU cycles only: on a real Amiga the bitplane DMA slows the CPU down further.

    .buildtools/venv/bin/python port/amiga/test/profile_game.py --frames 1500
Needs build/work/amiga/game.bin (port/scripts/amiga.sh) and the Amiga tools in .buildtools/amiga (port/scripts/amiga_tools.sh)."""
import argparse, bisect, collections, os, re, subprocess
import machine68k as m

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
W, T = f'{ROOT}/build/work/amiga/prof', f'{ROOT}/.buildtools/amiga'
LOAD, STACK, RET = 0x1000, 0xF00, 0xF80
LD = f'{ROOT}/build/work/amiga/link.ld'   # the build's link script: the regions of memmap.h (make_memmap.py)


def run(cmd):
    subprocess.run(cmd, check=True, cwd=ROOT)


def build(frames, opt, lose=0, door=0, extra=()):
    """non-static copies (every function gets a symbol) built with -DPROFILE; returns the symbol table"""
    os.makedirs(W, exist_ok=True)
    objs = []
    for src in ['port/amiga/start.s', 'port/amiga/runtime.s', 'port/amiga/music_irq.s', 'port/amiga/rubble.s']:
        o = f'{W}/{os.path.basename(src)[:-2]}.o'
        run([f'{T}/vasmm68k_mot', '-quiet', '-m68000', '-Fvobj', '-o', o, src])
        objs.append(o)
    # as port/scripts/amiga.sh links them (v2: info = the menu's pages; version.c: the build version it writes)
    for src in ['port/amiga/game/main.c', 'port/amiga/game/hw.c', 'port/amiga/game/game.c', 'port/amiga/game/menu.c',
                'port/amiga/game/info.c', 'port/amiga/game/hiscore.c', 'port/amiga/game/rawdisk.c', 'port/amiga/game/mfm.c',
                'port/amiga/game/hilist.c', 'port/amiga/game/intro2.c', 'build/work/amiga/version.c', 'port/core/cg_game.c',
                'port/core/cg_music.c', 'port/core/cg_menu.c', 'port/core/cg_info.c', 'port/core/cg_intro2.c',
                'port/core/cg_hiscore.c', 'port/core/cg_data.c']:
        mod = os.path.basename(src)[:-2]
        base = f'{W}/{mod}'
        txt = open(f'{ROOT}/{src}').read()
        static = set(re.findall(r'^static [^(=;\n]*?\b([A-Za-z_]\w*)\(', txt, flags=re.M))   # the static functions
        static -= set(re.findall(r'^#define (\w+)', txt, flags=re.M))   # a macro of that name (cg_hiscore.c compose)
        txt = re.sub(r'^static ((const )?[A-Za-z0-9_ ]+\*? *[a-z0-9_]+\()', r'\1', txt, flags=re.M)
        # global now: the module as prefix, as modules share static names (fadec, rdw, div10, ...); by the preprocessor,
        # so the headers the file includes are renamed too (rubble.h calls game.c's shade_around)
        txt = ''.join(f'#define {n} {mod}__{n}\n' for n in sorted(static)) + txt
        open(f'{base}.c', 'w').write(txt)
        run([f'{T}/vbccm68k', '-quiet', '-c99', '-cpu=68000', f'-O={opt}', f'-DPROFILE={frames}', *([f'-DPROFILE_LOSE={lose}'] if lose else []), *([f'-DPROFILE_DOOR={door}'] if door else []), *extra, '-Iport/core',
             '-Iport/amiga/game', '-Ibuild/work/amiga', f'{base}.c', f'-o={base}.s'])
        run([f'{T}/vasmm68k_mot', '-quiet', '-m68000', '-Fvobj', '-o', f'{base}.o', f'{base}.s'])
        objs.insert(1, f'{base}.o')
    mp = subprocess.run([f'{T}/vlink', '-brawbin1', '-T', LD, '-M', '-o', f'{W}/game.bin'] + objs,
                        check=True, cwd=ROOT, capture_output=True, text=True).stdout
    return sorted((int(a, 16), n) for a, n in re.findall(r'^\s+0x([0-9a-f]+) (_[A-Za-z_0-9]+): global', mp, re.M))


def main():
    a = argparse.ArgumentParser()
    a.add_argument('--frames', type=int, default=1500)
    a.add_argument('--opt', default='1')
    a.add_argument('--top', type=int, default=20)
    a.add_argument('--lose', type=int, default=0, help='from this frame on the paddle stays left (game over, restart)')
    a.add_argument('--door', type=int, default=0, help='at this frame the door opens and the paddle goes left (slide-out)')
    a.add_argument('--slow', type=int, nargs='?', const=141800, default=0,
                   help='frames over this many cycles (default one PAL frame): count, game phases, hot functions; '
                        'and the enemy spawn frames')
    a.add_argument('--balls', action='store_true', help='three balls whenever ball 1 flies high (as the bench)')
    a.add_argument('--hard', action='store_true', help='difficulty HARD (4 ball sub-steps, enemies) instead of NORMAL')
    a.add_argument('--laser', action='store_true', help='the laser always on, the button held (as make amiga-bench LASER=1)')
    a.add_argument('--stage', default=f'{ROOT}/build/assets/game/stages/Stage_A.raw',
                   help='the stage file (e.g. one made with CRACK_TEST_LEVEL=laser)')
    o = a.parse_args()
    syms = build(o.frames, o.opt, o.lose, o.door, ['-DPROFILE_BALLS'] * o.balls + ['-DPROFILE_HARD'] * o.hard + ['-DPROFILE_LASER'] * o.laser)
    addrs = [x for x, _ in syms]
    mc = m.Machine(m.CPUType.M68000, 16384)   # 16 MB: the custom chip and CIA addresses are plain memory here
    mem, cpu, R = mc.mem, mc.cpu, m.Register
    mem.w_block(LOAD, open(f'{W}/game.bin', 'rb').read())
    at = {n: a for a, n in syms}   # the regions of memmap.h
    mem.w_block(at['_mem_g_data'], open(f'{ROOT}/build/work/amiga/game.bin', 'rb').read())   # GDATA
    mem.w_block(at['_mem_g_stage'], open(o.stage, 'rb').read())   # STAGEBUF (game.c)
    mem.w_block(at['_mem_g_tmp'], open(f'{ROOT}/build/work/amiga/pic0.bin', 'rb').read())   # MEM_G_TMP: picture 1 (no disk)
    mem.w8(0xBFE001, 0x40)   # CIA-A PRA: left mouse button not pressed
    mem.w16(RET, 0x60FE)
    mem.w32(STACK, RET)
    cpu.w_reg(R.A7, STACK)
    cpu.w_pc(LOAD)
    prof, total, per_frame, phase_of, frame_fn = collections.Counter(), 0, collections.Counter(), {}, collections.Counter()
    while cpu.r_pc() != RET:
        c = cpu.execute(97).cycles
        total += c
        per_frame[mem.r32(0x100)] += c   # main.c writes the frame number to $100 (PROFILE build)
        phase_of[mem.r32(0x100)] = mem.r32(0x104) & 15   # and the phase of the frame to $104
        i = bisect.bisect_right(addrs, cpu.r_pc()) - 1
        fn = syms[i][1] if i >= 0 else '?'
        prof[fn] += c
        if o.slow:
            frame_fn[(mem.r32(0x100), fn)] += c
    fr = sorted(v for k, v in per_frame.items() if k > 0)   # frame 0 includes the start (screen build)
    if o.slow:
        names = ['play', 'explode', 'slide', 'flashall', 'pdown', 'prestore', 'lfade', 'hell', 'gameover', 'fade', 'black']
        slow = collections.Counter(names[phase_of[k]] for k, v in per_frame.items() if k > 0 and v > o.slow)
        print(f'frames over {o.slow} cycles: {sum(slow.values())} of {o.frames}, by phase:', dict(slow))
        hot = collections.Counter()
        nslow = 0
        for k, v in per_frame.items():
            if k > 0 and v > o.slow:
                nslow += 1
                for (f2, fn), c in frame_fn.items():
                    if f2 == k:
                        hot[fn] += c
        print('in these frames, cycles per frame:', ', '.join(f'{fn} {c // max(nslow, 1)}' for fn, c in hot.most_common(8)))
        # the frames an enemy may come in (foe_spawn) or the mason beetle picks its gap: the whole frame, the enemy code
        spawn = sorted({k for (k, fn) in frame_fn if fn in ('_cg_game__foe_spawn', '_cg_game__foe_build_to')})
        for k in spawn:
            fc = [(c, fn.replace('_cg_game__', '').replace('_game__', 'game:')) for (f2, fn), c in frame_fn.items()
                  if f2 == k and 'foe' in fn]
            print(f'enemy spawn frame {k}: {per_frame[k]} cycles, enemy code {sum(c for c, _ in fc)}:',
                  ', '.join(f'{fn} {c}' for c, fn in sorted(fc, reverse=True)[:6]))
    print(f'{total / o.frames:.0f} cycles per frame on average ({o.frames} frames; a PAL frame has 141,800 at 7.09 MHz); '
          f'slowest frames: {fr[-1]}, {fr[-2]}, {fr[-3]}; 99 %: {fr[len(fr) * 99 // 100]}')
    for n, c in prof.most_common(o.top):
        print(f'  {n:24s} {c / o.frames:8.0f}  {100 * c / total:5.1f} %')


if __name__ == '__main__':
    main()
