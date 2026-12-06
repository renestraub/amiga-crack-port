#!/usr/bin/env python3
"""The C music player (port/core/cg_music.c) on the 68000: built with vbcc -O=1 like the Amiga program (with
music_bench.c, port/amiga/start.s and runtime.s) and run in the machine68k emulator, intro 2's sequence: song A 899
ticks, song B 3000 ticks. Prints the code size and the cycles per tick (average, maximum) and checks every Paula
register write against the Mac build (music_trace.c). --profile: cycles per routine (a copy without `static`) and
the most expensive ticks with their routine calls. --original: the same ticks of the original 68000 player
(player.s at $20000). -D...: passed to vbcc (e.g. -DCM_DIRECT=0 for the callback, -DCG_BIG_ENDIAN=0).

    .buildtools/venv/bin/python port/core/test/bench_music.py [--profile] [--original] [-DNAME=VALUE ...]
Needs the Amiga tools in .buildtools/amiga (port/scripts/amiga_tools.sh). The emulator counts CPU cycles only (no DMA contention)."""
import argparse, bisect, collections, os, re, subprocess, sys
import machine68k as m

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
T, W = f'{ROOT}/.buildtools/amiga', f'{ROOT}/build/work/musicbench'
MUSIC = f'{ROOT}/amiga/data/Sound/Music'
LOAD, STACK, RET, AT = 0x12000, 0x11F00, 0x11F80, 0x40000
TA, TB = 899, 3000


def run(cmd, **kw):
    return subprocess.run(cmd, check=True, cwd=ROOT, **kw)


def build(defs, nostatic=False):
    """vbcc build of the player + music_bench.c; returns (binary, symbol list, code size of the player)"""
    src = f'{ROOT}/port/core/cg_music.c'
    if nostatic:   # every function gets a symbol (for the profile)
        src = f'{W}/cg_music_prof.c'
        txt = open(f'{ROOT}/port/core/cg_music.c').read().replace('#include "cg_music.h"', f'#include "{ROOT}/port/core/cg_music.h"')
        open(src, 'w').write(re.sub(r'^static (?=[a-z])', '', txt, flags=re.M))
    objs = []
    for s in ['port/amiga/start.s', 'port/amiga/runtime.s']:
        o = f'{W}/{os.path.basename(s)[:-2]}.o'
        run([f'{T}/vasmm68k_mot', '-quiet', '-m68000', '-Fvobj', '-o', o, s])
        objs.append(o)
    for s in [src, f'{ROOT}/port/core/test/music_bench.c']:
        b = f'{W}/{os.path.basename(s)[:-2]}'
        run([f'{T}/vbccm68k', '-quiet', '-c99', '-cpu=68000', '-O=1', '-Iport/core'] + defs + [s, f'-o={b}.s'])
        run([f'{T}/vasmm68k_mot', '-quiet', '-m68000', '-Fvobj', '-o', f'{b}.o', f'{b}.s'])
        objs.insert(1, f'{b}.o')
    mp = run([f'{T}/vlink', '-brawbin1', '-T', 'port/amiga/link.ld', '-M', '-o', f'{W}/bench.bin'] + objs,
             capture_output=True, text=True).stdout
    size = int(re.search(r'cg_music(?:_prof)?\.o:\s+CODE [0-9a-f]+\(([0-9a-f]+)\)', mp).group(1), 16)
    syms = sorted((int(a, 16), n[1:]) for a, n in re.findall(r'^\s+0x([0-9a-f]+) (_[A-Za-z_0-9]+):', mp, re.M))
    return open(f'{W}/bench.bin', 'rb').read(), syms, size


def machine(binary):
    mc = m.Machine(m.CPUType.M68000, 16384)
    mc.mem.w_block(LOAD, binary[:0x78000 - LOAD])
    mc.mem.w_block(AT, open(MUSIC, 'rb').read())
    mc.mem.w16(RET, 0x60FE)
    mc.mem.w32(STACK, RET)
    mc.cpu.w_reg(m.Register.A7, STACK)
    mc.cpu.w_pc(LOAD)
    return mc


def measure(binary):
    """cycles of each tick, and the Paula writes (reg, width 1/2, value; LC as an offset in the file)"""
    mc = machine(binary)
    mem, cpu, writes = mc.mem, mc.cpu, []

    def tr(mode, width, addr, val):
        if 0xDFF000 <= addr < 0xDFF200 and mode == 'W':
            writes.append((addr - 0xDFF000, 2 if width == 2 else 1, val - AT if width == 2 else val))
    mem.set_trace_func(tr)
    mem.set_trace_mode(True)
    ticks, cur, was = [], 0, 0
    while cpu.r_pc() != RET:
        c = cpu.execute(4).cycles
        on = mem.r32(0x100)
        if on or was:
            cur += c
        if was and not on:
            ticks.append(cur)
            cur = 0
        was = on
    return ticks, writes


def host_writes():
    run(['cc', '-O2', '-std=c99', '-DCM_DIRECT=0', '-Iport/core', 'port/core/test/music_trace.c', 'port/core/cg_music.c',
         '-o', f'{W}/music_trace'])
    out = run([f'{W}/music_trace', MUSIC, str(TA), str(TB)], capture_output=True, text=True).stdout
    w = [tuple(int(x, 16) if i != 1 else int(x) for i, x in enumerate(l.split())) for l in out.splitlines()
         if not l.startswith('call')]
    return w[:-2]   # music_bench.c does not call cm_cleanup


def profile(binary, syms, top=5):
    addrs = [a for a, _ in syms]
    start = dict(syms)
    mc = machine(binary)
    mem, cpu = mc.mem, mc.cpu
    total, ticks, calls, cur, cc, was = collections.Counter(), [], [], collections.Counter(), collections.Counter(), 0
    while cpu.r_pc() != RET:
        pc = cpu.r_pc()
        c = cpu.execute(1).cycles
        on = mem.r32(0x100)
        if on or was:
            f = syms[bisect.bisect_right(addrs, pc) - 1][1]
            cur[f] += c
            total[f] += c
            if pc in start:
                cc[start[pc]] += 1
        if was and not on:
            ticks.append(cur)
            calls.append(cc)
            cur, cc = collections.Counter(), collections.Counter()
        was = on
    n, s = len(ticks), sum(total.values())
    print(f'profile: {s / n:.0f} cycles per tick')
    for f, c in total.most_common(8):
        print(f'  {f:16s} {c / n:6.0f}  {100 * c / s:4.1f} %')
    tot = [sum(t.values()) for t in ticks]
    print(f'most expensive ticks ({sum(1 for x in tot if x > 10000)} over 10,000 cycles):')
    loops = ('do_patterns', 'do_paula', 'do_modulators', 'do_sequences', 'cm_tick', 'main')
    for i in sorted(range(n), key=lambda i: -tot[i])[:top]:
        song = f'A {i}' if i < TA else f'B {i - TA}'
        print(f'  song {song}: {tot[i]}  ' + ', '.join(f'{f} {c}' for f, c in ticks[i].most_common(6)))
        print('    calls: ' + ', '.join(f'{f} {c}' for f, c in sorted(calls[i].items()) if f not in loops))


def original():
    """the original player (player.s assembled at $20000 = the original file): cycles per tick"""
    mc = m.Machine(m.CPUType.M68000, 16384)
    mem, cpu = mc.mem, mc.cpu
    mem.w_block(0x20000, open(MUSIC, 'rb').read())
    mem.w16(0x1FF00, 0x60FE)
    out = []

    def call(off):
        mem.w32(0x1EFFC, 0x1FF00)
        cpu.w_reg(m.Register.A7, 0x1EFFC)
        cpu.w_pc(0x20000 + off)
        c = 0
        while cpu.r_pc() != 0x1FF00:
            c += cpu.execute(4).cycles
        return c
    call(4)
    out += [call(0xC) for _ in range(TA)]
    call(8)
    out += [call(0xC) for _ in range(TB)]
    print(f'original: {len(out)} ticks, average {sum(out) / len(out):.0f} cycles, max {max(out)}')


def main():
    a = argparse.ArgumentParser()
    a.add_argument('--profile', action='store_true')
    a.add_argument('--original', action='store_true')
    o, defs = a.parse_known_args()
    assert all(d.startswith('-D') for d in defs), defs
    os.makedirs(W, exist_ok=True)
    binary, _, size = build(defs)
    ticks, writes = measure(binary)
    print(f'C player {" ".join(defs)}: code {size} bytes; {len(ticks)} ticks, average {sum(ticks) / len(ticks):.0f} '
          f'cycles, max {max(ticks)}')
    host = host_writes()
    n = next((i for i, (x, y) in enumerate(zip(host, writes)) if x != y), None)
    if n is not None or len(host) != len(writes):
        sys.exit(f'DIFFERENT from the Mac build at write {n}: {host[n:n + 3] if n is not None else len(host)} / '
                 f'{writes[n:n + 3] if n is not None else len(writes)}')
    print(f'{len(writes)} Paula writes, identical to the Mac build')
    if o.profile:
        binary, syms, _ = build(defs, nostatic=True)
        profile(binary, syms)
    if o.original:
        original()


if __name__ == '__main__':
    main()
