#!/usr/bin/env python3
"""Run the C core as 68000 code (vbcc + vasm + vlink, raw binary at $1000) in the machine68k emulator and compare
it frame by frame with the same C code compiled for the Mac (port/core/test/emu_trace.c). Also reports the 68000
cycles per frame (CPU only: no chip RAM or blitter contention); --steps: the cycles of each cg_step (median, 95 / 99 %,
max; also for the frames with a falling bonus), e.g. --demo --steps for the demo paddle; --profile: cycles per core
function; --profile --worst N: the functions of the N slowest cg_step frames (raster lines).

    .buildtools/venv/bin/python port/core/test/emu_compare.py --seed 7 --frames 3000 --script 0
Needs machine68k (.buildtools/venv) and the Amiga tools in .buildtools/amiga (port/scripts/amiga_tools.sh). Run from the project root."""
import argparse, json, os, struct, subprocess, sys
import machine68k as m

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
W, T = f'{ROOT}/build/work/core', f'{ROOT}/.buildtools/amiga'
NF = 32
VBCC_OPT = ['-O=1']
NAMES = ['frame', 'phase', 'bx', 'by', 'bvx', 'bvy', 'mous_x', 'size', 'score', 'lives', 'power', 'las_heat', 'seed',
         'kept', 'fall', 'fh', 'fv', 'shot_v', 'en_on', 'en.v', 'en.h', 'loch_cnt', 'hole_frame', 'grid+flash', 'pw_col',
         'xballs', 'xb0.x', 'xb0.y', 'place', 'points', 'nsnd', 'lcnt']
PARAMS, LOAD, STAGES, BAHN, ENEMY, HISC, OUT, STACK, RET = 0x70000, 0x1000, 0x80000, 0x97000, 0x98400, 0x9C000, 0x100000, 0x6F000, 0x6FF00
# (v2: enemy.bin 6,824 bytes; until 2026-12-27 HISC was $99400 and overwrote its end: load_all checks the room now)
DEMO, MARK = 0x96000, 0x6FF10   # the demo level; emu_trace.c MARK: 2 f + 1 while frame f's cg_step runs


def run(cmd):
    subprocess.run(cmd, check=True, cwd=ROOT)


def build():
    os.makedirs(W, exist_ok=True)
    hi = [e[1] for e in json.load(open(f'{ROOT}/build/assets/game/data/hiscore_default.json'))]
    open(f'{W}/hiscore.bin', 'wb').write(b''.join(struct.pack('>i', v) for v in hi))
    run(['cc', '-std=c99', '-O2', '-Wall', '-Wextra', '-DHOST', '-Iport/core', 'port/core/cg_game.c', 'port/core/test/emu_trace.c', '-o', f'{W}/emu_trace'])
    objs = []
    for src in ['port/core/cg_game.c', 'port/core/test/emu_trace.c']:
        base = f'{W}/m68k_' + os.path.basename(src)[:-2]
        run([f'{T}/vbccm68k', '-quiet', '-c99', '-cpu=68000', *VBCC_OPT, '-Iport/core', src, f'-o={base}.s'])
        run([f'{T}/vasmm68k_mot', '-quiet', '-m68000', '-Fvobj', '-o', f'{base}.o', f'{base}.s'])
        objs.append(f'{base}.o')
    for src in ['port/amiga/start.s', 'port/amiga/runtime.s']:
        base = f'{W}/m68k_' + os.path.basename(src)[:-2]
        run([f'{T}/vasmm68k_mot', '-quiet', '-m68000', '-Fvobj', '-o', f'{base}.o', src])
        objs.insert(0 if src.endswith('start.s') else len(objs), f'{base}.o')
    run([f'{T}/vlink', '-brawbin1', '-T', f'{ROOT}/port/amiga/link.ld', '-o', f'{W}/emu_trace.bin'] + objs)
    return hi


def profile_build():
    """A copy of the 68000 build without `static` (every function gets a symbol) + its symbol table."""
    import re
    objs = [f'{W}/m68k_start.o']
    for src in ['port/core/cg_game.c', 'port/core/test/emu_trace.c']:
        base = f'{W}/prof_' + os.path.basename(src)[:-2]
        txt = re.sub(r'^static ((const )?[A-Za-z0-9_ ]+\*? *[a-z0-9_]+\()', r'\1', open(f'{ROOT}/{src}').read(), flags=re.M)
        open(f'{base}.c', 'w').write(txt)
        run([f'{T}/vbccm68k', '-quiet', '-c99', '-cpu=68000', *VBCC_OPT, '-Iport/core', f'{base}.c', f'-o={base}.s'])
        run([f'{T}/vasmm68k_mot', '-quiet', '-m68000', '-Fvobj', '-o', f'{base}.o', f'{base}.s'])
        objs.append(f'{base}.o')
    objs.append(f'{W}/m68k_runtime.o')
    mp = subprocess.run([f'{T}/vlink', '-brawbin1', '-T', f'{ROOT}/port/amiga/link.ld', '-M', '-o', f'{W}/prof.bin'] + objs,
                        check=True, cwd=ROOT, capture_output=True, text=True).stdout
    return sorted((int(a, 16), n) for a, n in re.findall(r'^\s+0x([0-9a-f]+) (_[A-Za-z_0-9]+): global', mp, re.M))


def main():
    a = argparse.ArgumentParser()
    a.add_argument('--seed', type=int, default=7)
    a.add_argument('--frames', type=int, default=3000)
    a.add_argument('--script', type=int, default=0, help='0 follow, 1 wave, 2 catch, 3 wait (no launch: the aim pointer '
                   'swings), 4 wait with brick row 0 only (the longest aim traces)')
    a.add_argument('--difficulty', type=int, default=1, help='0 EASY, 1 NORMAL, 2 HARD')
    a.add_argument('--stage', default='A')
    a.add_argument('--level', type=int, default=1)
    a.add_argument('--demo', action='store_true')
    a.add_argument('--profile', action='store_true', help='also sample the program counter: cycles per core function')
    a.add_argument('--opt', default='1', help='vbcc optimisation level (-O=N)')
    a.add_argument('--worst', type=int, default=0, help='with --profile: the functions of the N slowest cg_step frames')
    a.add_argument('--steps', action='store_true', help='also the cycles of each cg_step (worst frames; with a falling bonus)')
    o = a.parse_args()
    VBCC_OPT[0] = f'-O={o.opt}'
    hi = build()
    syms = profile_build() if o.profile else None
    host = f'{W}/emu_host.bin'
    run([f'{W}/emu_trace', '--seed', str(o.seed), '--frames', str(o.frames), '--script', str(o.script), '--stage', o.stage,
         '--level', str(o.level), '--difficulty', str(o.difficulty), '--out', host] + (['--demo'] if o.demo else []))
    ref = open(host, 'rb').read()

    if syms:
        prof, per = run_68k(o, hi, f'{W}/prof.bin', syms)
        if o.worst: report_worst(o, per)
        core = {n: c for n, c in prof.items() if n not in ('_emu_run', '_rot', '_main', 'start')}
        print(f'core: {sum(core.values()) / o.frames:.0f} cycles per frame (test loop excluded)')
        for n, c in sorted(core.items(), key=lambda x: -x[1])[:15]:
            print(f'  {n:22s} {c / o.frames:8.0f}')
    mc = m.Machine(m.CPUType.M68000, 8192)
    mem, cpu, R = mc.mem, mc.cpu, m.Register
    load_all(mem, o, hi, f'{W}/emu_trace.bin')
    cpu.w_reg(R.A7, STACK)
    cpu.w_pc(LOAD)
    cycles = 0
    step = [0] * o.frames   # --steps: the cycles of each frame's cg_step (to CHUNK cycles: the MARK word is polled)
    CHUNK = 100 if o.steps else 100000
    while cpu.r_pc() != RET:
        c = cpu.execute(CHUNK).cycles
        cycles += c
        if o.steps:
            k = mem.r32(MARK)
            if k & 1: step[(k - 1) >> 1] += c
        if cycles > 4_000_000_000:
            sys.exit(f'timeout, pc={cpu.r_pc():x}')
    got = bytes(mem.r_block(OUT, o.frames * NF * 4))
    if o.steps: report_steps(o, step, got)
    for f in range(o.frames):
        a_, b_ = got[f * NF * 4:(f + 1) * NF * 4], ref[f * NF * 4:(f + 1) * NF * 4]
        if a_ != b_:
            va, vb = struct.unpack(f'>{NF}i', a_), struct.unpack(f'>{NF}i', b_)
            diff = [f'{NAMES[k]}: 68000 {va[k]} / Mac {vb[k]}' for k in range(NF) if va[k] != vb[k]]
            sys.exit(f'DIFFERENT at frame {f}: ' + ', '.join(diff))
    print(f'identical: {o.frames} frames ({" ".join(sys.argv[1:])}); 68000: {cycles / o.frames:.0f} cycles per frame on average '
          f'(incl. the test loop; a PAL frame has 141,800 cycles at 7.09 MHz)')


def report_steps(o, step, got):
    """cg_step cycles per frame: all frames and those with a falling bonus (record field 14); 454 CPU cycles = 1 raster line"""
    fall = [struct.unpack('>i', got[f * NF * 4 + 14 * 4:f * NF * 4 + 15 * 4])[0] for f in range(o.frames)]
    for name, fs in (('all frames', range(o.frames)), ('falling bonus', [f for f in range(o.frames) if fall[f]])):
        v = sorted(step[f] for f in fs)
        if not v: print(f'cg_step, {name}: none'); continue
        q = lambda p: v[min(len(v) - 1, int(len(v) * p))]
        print(f'cg_step, {name} ({len(v)} frames): median {q(0.5)}, 95 % {q(0.95)}, 99 % {q(0.99)}, max {v[-1]} cycles '
              f'(max {v[-1] / 454:.0f} raster lines; one PAL frame 141,800 cycles = 313 lines)')
    worst = sorted(range(o.frames), key=lambda f: -step[f])[:5]
    print('worst frames: ' + ', '.join(f'{f} ({step[f]}{" bonus" if fall[f] else ""})' for f in worst))


def load_all(mem, o, hi, binary):
    """Program, game data and parameter words into the emulator's memory; the return address stops the run."""
    def put(addr, data, end):   # a block must end before the next one starts
        if addr + len(data) > end:
            sys.exit(f'emu_compare: {len(data)} bytes at ${addr:x} overrun ${end:x}: move the addresses')
        mem.w_block(addr, data)
    put(LOAD, open(binary, 'rb').read(), STACK)
    for i, f in enumerate([f'Stage_{L}' for L in 'ABCDE'] + ['Start']):   # CG_STAGES (v2: F = the start stage)
        put(STAGES + i * 6144, open(f'{ROOT}/build/assets/game/stages/{f}.raw', 'rb').read(), STAGES + (i + 1) * 6144)
    put(STAGES + 7 * 6144, b'', DEMO)
    put(DEMO, open(f'{ROOT}/build/assets/game/stages/Demo.raw', 'rb').read(), BAHN)
    put(BAHN, open(f'{ROOT}/build/assets/game/bin/Bahn.raw', 'rb').read(), ENEMY)
    put(ENEMY, open(f'{ROOT}/build/assets/game/bin/enemy.bin', 'rb').read(), HISC)
    put(HISC, b''.join(struct.pack('>i', v) for v in hi), OUT)
    words = [STAGES + i * 6144 for i in range(6)] + [0] + [BAHN, ENEMY, HISC, o.seed & 0xffffffff, ord(o.stage), o.level,
                                                      o.frames, o.script, OUT, int(o.demo), DEMO, o.difficulty + 1]
    mem.w_block(PARAMS, b''.join(struct.pack('>I', w) for w in words))
    mem.w16(RET, 0x60FE)   # bra.s * : stop here
    mem.w32(STACK, RET)


def run_68k(o, hi, binary, syms):
    """Run a 68000 build with program counter sampling: cycles per function."""
    import bisect, collections
    addrs = [a for a, _ in syms]
    mc = m.Machine(m.CPUType.M68000, 8192)
    mem, cpu, R = mc.mem, mc.cpu, m.Register
    load_all(mem, o, hi, binary)
    cpu.w_reg(R.A7, STACK)
    cpu.w_pc(LOAD)
    prof = collections.Counter()
    per = collections.defaultdict(collections.Counter)   # --worst: per frame, the functions during its cg_step
    while cpu.r_pc() != RET:
        c = cpu.execute(97).cycles
        i = bisect.bisect_right(addrs, cpu.r_pc()) - 1
        n = syms[i][1] if i >= 0 else 'start'
        prof[n] += c
        if o.worst:
            k = mem.r32(MARK)
            if k & 1: per[(k - 1) >> 1][n] += c
    return prof, per


def report_worst(o, per):
    """The N slowest cg_step frames, each with its functions (454 CPU cycles = 1 raster line, no bitplane DMA)"""
    import collections
    tot = {f: sum(c.values()) for f, c in per.items()}
    worst = sorted(tot, key=lambda f: -tot[f])[:o.worst]
    for f in worst:
        top = ', '.join(f'{n[1:]} {c / 454:.0f}' for n, c in per[f].most_common(8))
        print(f'frame {f}: {tot[f]} cycles ({tot[f] / 454:.0f} lines): {top}')
    agg = collections.Counter()
    for f in worst: agg.update(per[f])
    print(f'the {len(worst)} slowest frames together (lines per frame):')
    for n, c in agg.most_common(15): print(f'  {n[1:]:24s} {c / 454 / len(worst):6.1f}')


if __name__ == '__main__':
    main()
