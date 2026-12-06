#!/usr/bin/env python3
"""Relocation table of the original music player (amiga/data/Sound/Music: player + songs, absolute code for $20000),
so the program can load it anywhere and patch it (hw.c music_load).

File layout: entry branches $0..$17 (PC-relative), variables $18..$2D7, player code $2D8..$933, patterns $934..$175F,
lists of pattern pointers from $1760, the samples from $19B4 to the end.
The long words to patch:
  - absolute long operands of the code that point into the file (linear disassembly of $2D8..$933),
  - long words of the data that the player reads as pointers into the file before it writes there itself
    (variables it sets first need no patch), collected while both songs play until
    they end (a scan by value is not enough: in the patterns two words can look like a pointer). Song A ends after
    649 ticks (every channel on the end pattern $934, wait 65535 ticks); song B repeats its patterns for a long time:
    its last new pointer is read at tick 9729, nothing new in the next 790,000 ticks (checked 2026-12-04).
The table is checked by running the original at $20000 and a relocated copy at $60000 in the 68000 emulator
(machine68k, one after the other: it has one 68000): song A to its end (+ 250 ticks), song B 12,000 ticks, the cleanup. Every memory access inside the file
(including the instruction fetches) and every write to the custom chips must be the same, addresses taken relative
to the load address.

    .buildtools/venv/bin/python port/tools/amiga/music_reloc.py --out build/work/amiga/music_reloc.bin
writes the table: count (32 bit), then the offsets of the long words to patch (32 bit each)."""
import argparse, re, struct, sys
import machine68k as m

ROOT = __file__.rsplit('/port/tools/', 1)[0]
BASE, OTHER = 0x20000, 0x60000
CODE = (0x2D8, 0x934)
SAMPLES = 0x19B4
INIT_A, INIT_B, TICK, CLEANUP = 4, 8, 0xC, 0x14
END, MARGIN = 0x934, 250    # the end pattern (wait 65535 ticks); ticks played after all channels reached it
R = m.Register


def code_refs(d):
    """offsets of the absolute long operands of the code that point into the file"""
    mc = m.Machine(m.CPUType.M68000, 1024)
    mc.mem.w_block(BASE, d)
    out, pc = set(), BASE + CODE[0]
    while pc < BASE + CODE[1]:
        n, t = mc.cpu.disassemble(pc)
        for v in re.findall(r'\$([0-9a-f]{5,6})\b', t):   # (a PC-relative target is not stored as a long)
            a = int(v, 16)
            if BASE <= a < BASE + len(d):
                ins = d[pc - BASE:pc - BASE + n]
                for i in range(2, n - 3, 2):   # the extension word(s) holding this value
                    if struct.unpack('>I', ins[i:i + 4])[0] == a:
                        out.add(pc - BASE + i)
        pc += n
    return out


class Player:
    """the player at base in its own 68000; call() returns the accesses of one call: (kind, offset relative to base
    or custom register, width, value relative to base where it points into the file)"""
    def __init__(self, img, base):
        self.mc = m.Machine(m.CPUType.M68000, 16384)
        self.mem, self.cpu, self.base, self.end, self.log = self.mc.mem, self.mc.cpu, base, base + len(img), []
        self.mem.w_block(base, img)
        self.mem.w16(0x1ff00, 0x60fe)
        self.mem.set_trace_func(self.trace)
        self.mem.set_trace_mode(True)

    def norm(self, v):
        return ('p', v - self.base) if self.base <= v < self.end else ('v', v)

    def trace(self, mode, width, addr, val):
        if self.base <= addr < self.end:
            self.log.append((mode, addr - self.base, width, self.norm(val)))
        elif 0xdff000 <= addr < 0xdff200 and mode in ('W', 2, 'w'):
            self.log.append(('hw', addr - 0xdff000, width, self.norm(val)))

    def call(self, off):
        self.log = []
        sp = 0x1f000 - 4
        self.mem.w32(sp, 0x1ff00)
        self.cpu.w_reg(R.A7, sp)
        self.cpu.w_pc(self.base + off)
        for _ in range(4000):
            self.cpu.execute(20000)
            if self.cpu.r_pc() == 0x1ff00:
                return self.log
        return self.log[:2000] + [('HANG', self.cpu.r_pc() - self.base, 0, ('v', 0))]

    def ended(self):   # every channel's pattern list has reached the end pattern $934 (wait 65535 ticks)
        return all(self.mem.r32(self.mem.r32(self.base + 0xba + 0xa4 * q) - 4) == self.base + END for q in range(4))


def song_lengths(d, ticks_b):
    """ticks of song A to its end (+ MARGIN) and of song B (ticks_b; its patterns repeat for a long time, see the
    module text), the long words read as pointers into the file (outside the code), the tick of the last new one"""
    p, reads, last, written = Player(d, BASE), set(), [0, 0], bytearray(len(d))

    def note(log, k, n):   # a pointer from the file: read before the player wrote anything there
        for kind, off, width, (vk, v) in log:
            if kind == 'W':
                written[off:off + (1 << width)] = b'\1' * (1 << width)
            elif (kind == 'R' and width == 2 and vk == 'p' and not CODE[0] <= off < CODE[1] and off not in reads
                  and not any(written[off:off + 4])):
                reads.add(off)
                last[k] = n
    note(p.call(INIT_A), 0, 0)
    end, n = None, 0
    while end is None or n < end + MARGIN:
        n += 1
        note(p.call(TICK), 0, n)
        if end is None and p.ended():
            end = n
        assert n < 20000, 'song A did not end'
    note(p.call(INIT_B), 1, 0)
    for k in range(1, ticks_b + 1):
        note(p.call(TICK), 1, k)
    return [n, ticks_b], reads, last


def calls(img, base, seq, keep=None):
    """runs the sequence of entry calls; returns a hash of every call's accesses (and the accesses of call keep)"""
    p, out, kept = Player(img, base), [], None
    for n, off in enumerate(seq):
        log = p.call(off)
        out.append(hash(tuple(log)))
        if n == keep:
            kept = log
            break
    return out, kept


def compare(d, img, ticks):
    """the original, then the relocated copy (machine68k has one 68000: not side by side); returns None or a
    description of the first difference"""
    seq = [INIT_A] + [TICK] * ticks[0] + [INIT_B] + [TICK] * ticks[1] + [CLEANUP]
    ha, _ = calls(d, BASE, seq)
    hb, _ = calls(img, OTHER, seq)
    n = next((i for i, (x, y) in enumerate(zip(ha, hb)) if x != y), None)
    if n is None:
        print(f'check: {len(seq)} calls, original and relocated copy identical')
        return None
    x, y = calls(d, BASE, seq, n)[1], calls(img, OTHER, seq, n)[1]
    k = next((i for i, (p, q) in enumerate(zip(x, y)) if p != q), min(len(x), len(y)))
    return (f'call {n} (entry +${seq[n]:X}), access {k}:\n  before {x[max(0, k - 4):k]}\n'
            f'  original {x[k:k + 3]}\n  relocated {y[k:k + 3]}')


def main():
    a = argparse.ArgumentParser()
    a.add_argument('--music', default=f'{ROOT}/amiga/data/Sound/Music')
    a.add_argument('--ticks-b', type=int, default=12000, help='ticks of song B (its pointers are all read by 9729)')
    a.add_argument('--out')
    o = a.parse_args()
    d = open(o.music, 'rb').read()
    code = code_refs(d)
    ticks, reads, last = song_lengths(d, o.ticks_b)
    print(f'song A: {ticks[0] - MARGIN} ticks to its end (+ {MARGIN}), last new pointer at tick {last[0]}; '
          f'song B: {ticks[1]} ticks, last new pointer at tick {last[1]}')
    assert last[1] < ticks[1] - 2000, 'song B still reads new pointers: more ticks'
    assert all(r < SAMPLES for r in reads), 'a pointer read in the samples'
    rel = sorted(code | reads)
    print(f'{len(code)} code operands, {len(reads)} data pointers read: {len(rel)} long words to patch')
    img = bytearray(d)
    for i in rel:
        img[i:i + 4] = struct.pack('>I', struct.unpack('>I', img[i:i + 4])[0] - BASE + OTHER)
    diff = compare(d, bytes(img), ticks)
    if diff:
        sys.exit('DIFFERENT in ' + diff)
    if o.out:
        open(o.out, 'wb').write(struct.pack('>I', len(rel)) + b''.join(struct.pack('>I', i) for i in rel))
        print(f'{o.out}: {len(rel)} offsets')


if __name__ == '__main__':
    main()
