#!/usr/bin/env python3
"""Run the C core as 68000 code (vbcc + vasm + vlink, raw binary at $12000) in the machine68k emulator and compare
it frame by frame with the same C code compiled for the Mac (port/core/test/emu_trace.c). Also reports the 68000
cycles per frame (CPU only: no chip RAM or blitter contention).

    .tools/venv/bin/python port/core/test/emu_compare.py --seed 7 --frames 3000 --script 0
Needs machine68k (.tools/venv) and the Amiga tools in .tools/src. Run from the project root."""
import argparse, json, os, struct, subprocess, sys
import machine68k as m

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
W, T = f'{ROOT}/build/work/core', f'{ROOT}/.tools/src'
NF = 32
NAMES = ['frame', 'phase', 'bx', 'by', 'bdx', 'bdy', 'mous_x', 'size', 'score', 'lives', 'power', 'power_soll', 'seed',
         'kept', 'fall', 'fh', 'fv', 'shot_v', 'en_on', 'en.v', 'en.h', 'loch_cnt', 'hole_frame', 'grid+flash', 'pw_col',
         'twoball', 'b2x', 'b2y', 'place', 'points', 'nsnd', 'lcnt']
PARAMS, LOAD, STAGES, BAHN, ENEMY, HISC, OUT, STACK, RET = 0x70000, 0x12000, 0x80000, 0x97000, 0x98400, 0x99400, 0x100000, 0x6F000, 0x6FF00


def run(cmd):
    subprocess.run(cmd, check=True, cwd=ROOT)


def build():
    os.makedirs(W, exist_ok=True)
    hi = [e[1] for e in json.load(open(f'{ROOT}/port/assets/game/data/hiscore_default.json'))]
    open(f'{W}/hiscore.bin', 'wb').write(b''.join(struct.pack('>i', v) for v in hi))
    run(['cc', '-std=c99', '-O2', '-Wall', '-Wextra', '-DHOST', '-Iport/core', 'port/core/cg_game.c', 'port/core/test/emu_trace.c', '-o', f'{W}/emu_trace'])
    objs = []
    for src in ['port/core/cg_game.c', 'port/core/test/emu_trace.c']:
        base = f'{W}/m68k_' + os.path.basename(src)[:-2]
        run([f'{T}/vbcc/bin/vbccm68k', '-quiet', '-c99', '-cpu=68000', '-O=1', '-Iport/core', src, f'-o={base}.s'])
        run([f'{T}/vasm/vasmm68k_mot', '-quiet', '-m68000', '-Fvobj', '-o', f'{base}.o', f'{base}.s'])
        objs.append(f'{base}.o')
    for src in ['port/amiga/start.s', 'port/amiga/runtime.s']:
        base = f'{W}/m68k_' + os.path.basename(src)[:-2]
        run([f'{T}/vasm/vasmm68k_mot', '-quiet', '-m68000', '-Fvobj', '-o', f'{base}.o', src])
        objs.insert(0 if src.endswith('start.s') else len(objs), f'{base}.o')
    run([f'{T}/vlink/vlink', '-brawbin1', '-Ttext', hex(LOAD), '-o', f'{W}/emu_trace.bin'] + objs)
    return hi


def main():
    a = argparse.ArgumentParser()
    a.add_argument('--seed', type=int, default=7)
    a.add_argument('--frames', type=int, default=3000)
    a.add_argument('--script', type=int, default=0, help='0 follow, 1 wave, 2 catch')
    a.add_argument('--stage', default='A')
    a.add_argument('--level', type=int, default=1)
    a.add_argument('--demo', action='store_true')
    o = a.parse_args()
    hi = build()
    host = f'{W}/emu_host.bin'
    run([f'{W}/emu_trace', '--seed', str(o.seed), '--frames', str(o.frames), '--script', str(o.script), '--stage', o.stage,
         '--level', str(o.level), '--out', host] + (['--demo'] if o.demo else []))
    ref = open(host, 'rb').read()

    mc = m.Machine(m.CPUType.M68000, 8192)
    mem, cpu, R = mc.mem, mc.cpu, m.Register
    mem.w_block(LOAD, open(f'{W}/emu_trace.bin', 'rb').read())
    for i, L in enumerate('ABCDEFGHIJKLMNO'):
        mem.w_block(STAGES + i * 6144, open(f'{ROOT}/port/assets/game/stages/Stage_{L}.raw', 'rb').read())
    mem.w_block(BAHN, open(f'{ROOT}/port/assets/game/bin/Bahn.raw', 'rb').read())
    mem.w_block(ENEMY, open(f'{ROOT}/port/assets/game/bin/enemy.bin', 'rb').read())
    mem.w_block(HISC, b''.join(struct.pack('>i', v) for v in hi))
    words = [STAGES + i * 6144 for i in range(15)] + [BAHN, ENEMY, HISC, o.seed & 0xffffffff, ord(o.stage), o.level,
                                                      o.frames, o.script, OUT, int(o.demo)]
    mem.w_block(PARAMS, b''.join(struct.pack('>I', w) for w in words))
    mem.w16(RET, 0x60FE)   # bra.s * : stop here
    mem.w32(STACK, RET)
    cpu.w_reg(R.A7, STACK)
    cpu.w_pc(LOAD)
    cycles = 0
    while cpu.r_pc() != RET:
        cycles += cpu.execute(100000).cycles
        if cycles > 4_000_000_000:
            sys.exit(f'timeout, pc={cpu.r_pc():x}')
    got = bytes(mem.r_block(OUT, o.frames * NF * 4))
    for f in range(o.frames):
        a_, b_ = got[f * NF * 4:(f + 1) * NF * 4], ref[f * NF * 4:(f + 1) * NF * 4]
        if a_ != b_:
            va, vb = struct.unpack(f'>{NF}i', a_), struct.unpack(f'>{NF}i', b_)
            diff = [f'{NAMES[k]}: 68000 {va[k]} / Mac {vb[k]}' for k in range(NF) if va[k] != vb[k]]
            sys.exit(f'DIFFERENT at frame {f}: ' + ', '.join(diff))
    print(f'identical: {o.frames} frames ({" ".join(sys.argv[1:])}); 68000: {cycles / o.frames:.0f} cycles per frame on average '
          f'(incl. the test loop; a PAL frame has 141,800 cycles at 7.09 MHz)')


if __name__ == '__main__':
    main()
