#!/usr/bin/env python3
"""Check the Amiga memory map (port/amiga/game/memmap.h) against a build and write it as a table.

Reads the `map` and `load` annotations of memmap.h (format: see the header), takes the sizes of the built blocks and
packed files from the work folder and the code / BSS ends from the link, then checks:
  - every region inside MEM_LOW..MEM_TOP, code + data below MEM_CODE_TOP, the BSS below MEM_BSS_TOP;
  - per phase: no two regions overlap (regions of phase `all` belong to every phase);
  - per load: the destination region ends below LOAD_TOP, and the read area of the packed file (LOAD_TOP minus its
    size .. LOAD_TOP) misses every region the load keeps and every region of phase `all`.
Writes <work>/memmap.txt (per phase the regions and the free gaps). Exit 1 on an error.

Usage: check_memmap.py <memmap.h> <work dir> <code end> <bss end>   (ends as numbers, e.g. 0x21f90)
"""
import glob
import os
import re
import sys

DEF = re.compile(r'#define\s+(\w+)\s+(.*?)\s*/\*\s*map\s+(\S+)\s+(\S+?):\s*(.*?)\s*\*/')
PLAIN = re.compile(r'#define\s+(\w+)\s+(0x[0-9a-fA-F]+)\b')
LOAD = re.compile(r'/\*\s*load\s+(\S+)\s+(\S+)\s+->\s+(\w+)\s+keep\b\s*(.*?)\s*\*/')


def main():
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    header, work = sys.argv[1], sys.argv[2]
    code_end, bss_end = int(sys.argv[3], 0), int(sys.argv[4], 0)
    text = open(header).read()

    consts = {}   # plain numeric defines (memmap.h, disk.h)
    for path in (header, os.path.join(work, 'disk.h')):
        for name, val in PLAIN.findall(open(path).read()):
            consts[name] = int(val, 16)

    errors = []

    def address(name, value):
        m = re.search(r'0x[0-9a-fA-F]+', value)
        if m:
            return int(m.group(0), 16)
        for ident in re.findall(r'[A-Za-z_]\w*', value):
            if ident in consts:
                return consts[ident]
        errors.append(f'{name}: no address in "{value}"')
        return 0

    def size_of(name, spec):
        if spec == 'code':
            return code_end - consts['MEM_CODE']
        if spec == 'bss':
            return bss_end - consts['MEM_BSS']
        if re.fullmatch(r'[0-9*]+', spec):
            n = 1
            for f in spec.split('*'):
                n *= int(f)
            return n
        path = os.path.join(work, spec)
        if not os.path.exists(path):
            errors.append(f'{name}: {spec} not built')
            return 0
        return os.path.getsize(path)

    regions = {}   # name -> (start, size, phases, text)
    for name, value, phases, spec, desc in DEF.findall(text):
        regions[name] = (address(name, value), size_of(name, spec), phases.split(','), desc)

    low, top, load_top = consts['MEM_LOW'], consts['MEM_TOP'], consts['LOAD_TOP']
    if code_end > consts['MEM_CODE_TOP']:
        errors.append(f'code + data end at ${code_end:X}, beyond MEM_CODE_TOP ${consts["MEM_CODE_TOP"]:X}')
    if bss_end > consts['MEM_BSS_TOP']:
        errors.append(f'the BSS ends at ${bss_end:X}, beyond MEM_BSS_TOP ${consts["MEM_BSS_TOP"]:X}')
    for name, (a, n, _, _) in regions.items():
        if a < low or a + n > top:
            errors.append(f'{name} ${a:X}..${a + n:X} outside ${low:X}..${top:X}')

    phases = sorted({p for r in regions.values() for p in r[2]} - {'all'},
                    key=['intro1', 'intro2', 'menu', 'hiscore', 'game', 'coconut'].index)

    def in_phase(p):
        return sorted(((a, n, name, d) for name, (a, n, ph, d) in regions.items() if p in ph or 'all' in ph))

    out = []
    for p in phases:
        rs = in_phase(p)
        out.append(f'{p}:')
        pos = low
        for a, n, name, d in rs:
            if a > pos and a - pos >= 256:
                out.append(f'  ${pos:05X}..${a:05X} {a - pos:7d}  -- free --')
            out.append(f'  ${a:05X}..${a + n:05X} {n:7d}  {name}: {d}')
            pos = max(pos, a + n)
        if top - pos >= 256:
            out.append(f'  ${pos:05X}..${top:05X} {top - pos:7d}  -- free --')
        for (a1, n1, r1, _), (a2, n2, r2, _) in zip(rs, rs[1:]):
            if a1 + n1 > a2:
                errors.append(f'{p}: {r1} ${a1:X}..${a1 + n1:X} overlaps {r2} ${a2:X}..${a2 + n2:X}')

    out.append('loads (packed file read below LOAD_TOP):')
    for p, pattern, dest, keep in LOAD.findall(text):
        files = sorted(glob.glob(os.path.join(work, pattern)))
        if not files:
            errors.append(f'load {p} {pattern}: no file')
            continue
        if dest not in regions:
            errors.append(f'load {p} {pattern}: unknown region {dest}')
            continue
        a, n = regions[dest][:2]
        if a + n > load_top:
            errors.append(f'load {p} {pattern}: {dest} ends at ${a + n:X}, beyond LOAD_TOP')
        biggest = max(os.path.getsize(f) for f in files)
        start = load_top - biggest
        out.append(f'  {p:8s} {pattern:10s} -> {dest:12s} read ${start:05X}..${load_top:05X} ({biggest} bytes)')
        kept = keep.split() + [r for r, v in regions.items() if 'all' in v[2]]
        for r in kept:
            if r not in regions:
                errors.append(f'load {p} {pattern}: unknown region {r}')
                continue
            ka, kn = regions[r][:2]
            if ka < load_top and ka + kn > start:
                errors.append(f'load {p} {pattern}: the read area ${start:X}..${load_top:X} overwrites {r} '
                              f'${ka:X}..${ka + kn:X}')

    with open(os.path.join(work, 'memmap.txt'), 'w') as f:
        f.write('\n'.join(out) + '\n')
    for e in errors:
        print('memory map:', e, file=sys.stderr)
    sys.exit(1 if errors else 0)


if __name__ == '__main__':
    main()
