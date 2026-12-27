#!/usr/bin/env python3
"""Check the Amiga memory map (port/amiga/game/memmap.h) against a build and write it as a table.

Reads the `map` and `load` annotations of memmap.h (format: see its header), the sizes of the built blocks and packed
files from the work folder, and the link map (vlink -M): the ends of code + data and of the BSS, and the region
symbols. The placed regions get their addresses as make_memmap.py gave them to the linker (layout() below; a symbol the
map lists must agree). Checks:
  - code + data + BSS below the regions, every fixed region inside MEM_LOW..MEM_TOP, every placed one inside
    __arena..LOAD_TOP (the track buffers: __end..__arena);
  - per phase: no two regions overlap (regions of phase `all` belong to every phase);
  - a region of several phases has the same address in each;
  - per load: the destination region ends below LOAD_TOP, and the read area of the packed file (LOAD_TOP minus its
    size .. LOAD_TOP) misses every region the load keeps and every region of phase `all`.
Writes <work>/memmap.txt (per phase the regions and the free gaps) and prints a summary line. Exit 1 on an error.

Usage: check_memmap.py <memmap.h> <work dir> <link map>
"""
import glob
import os
import re
import sys

FIXED = re.compile(r'#define\s+(\w+)\s+(.*?)\s*/\*\s*map\s+(\S+)\s+(\S+?):\s*(.*?)\s*\*/')
PLAIN = re.compile(r'#define\s+(\w+)\s+(0x[0-9a-fA-F]+)\b')
LOAD = re.compile(r'/\*\s*load\s+(\S+)\s+(\S+)\s+->\s+(\w+)\s+keep\b\s*(.*?)\s*\*/')
PHASES = ['intro2', 'menu', 'hiscore', 'game']
ALIGN = 8
PROGMAX = 0x23000   # make_adf.py: the program's room on the disk ($400..$23400), $1000..$24000 in memory


def align(n):
    return (n + ALIGN - 1) & ~(ALIGN - 1)


def parse(header, work, errors):
    """the constants, the regions in file order {name: dict(addr | sym, size, phases, desc)}, the load lines"""
    text = open(header).read()
    consts = {}   # plain numeric defines (memmap.h, disk.h)
    for path in (header, os.path.join(work, 'disk.h')):
        for name, val in PLAIN.findall(open(path).read()):
            consts[name] = int(val, 16)

    def size_of(name, spec):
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

    regions = {}
    for name, value, phases, spec, desc in FIXED.findall(text):
        if spec in ('code', 'bss'):
            continue   # from the link map
        r = {'size': size_of(name, spec), 'phases': phases.split(','), 'desc': desc}
        m = re.search(r'0x[0-9a-fA-F]+', value)
        if m:
            r['addr'] = int(m.group(0), 16)
        elif re.fullmatch(r'[a-z_]\w*', value):
            r['sym'] = '_' + value   # vbcc's name of the C symbol
        else:
            errors.append(f'{name}: neither an address nor a symbol in "{value}"')
            continue
        regions[name] = r
    return consts, regions, LOAD.findall(text)


def layout(regions):
    """offsets of the placed regions: phase `all` from __end (returns their total), the others from __arena, one after
    the other per phase in file order; a region of several phases at the first offset free in all of them"""
    tracks, cur = 0, {p: 0 for p in PHASES}
    for name, r in regions.items():
        if 'sym' not in r:
            continue
        if r['phases'] == ['all']:
            r['base'], r['off'] = '__end', tracks
            tracks += align(r['size'])
            continue
        off = max(cur[p] for p in r['phases'])
        r['base'], r['off'] = '__arena', off
        for p in r['phases']:
            cur[p] = off + align(r['size'])
    return tracks


def link_map(path):
    """section (start, size) and the global absolute symbols of a vlink -M map"""
    txt = open(path).read()
    secs = {n: (int(a, 16), int(s, 16)) for a, n, s in re.findall(r'^\s+([0-9a-f]+) (\.\w+)\s+\(size ([0-9a-f]+)', txt, re.M)}
    syms = {n: int(a, 16) for a, n in re.findall(r'^\s+0x([0-9a-f]+) (_\w+): global', txt, re.M)}
    return secs, syms


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    header, work, mapfile = sys.argv[1:]
    errors = []
    consts, regions, loads = parse(header, work, errors)
    for p in {p for r in regions.values() for p in r['phases']} - {'all'} - set(PHASES):
        errors.append(f'unknown phase {p}')
    tracks = layout(regions)
    secs, syms = link_map(mapfile)
    code = consts['MEM_CODE']
    code_end = sum(secs.get('.data', secs['.text']))
    bss, bss_n = secs.get('.bss', (code_end, 0))
    end = syms.get('__end', align(bss + bss_n))   # link.ld aligns it (the size in the map leaves the alignment out)
    arena = end + tracks
    low, top, load_top = consts['MEM_LOW'], consts['MEM_TOP'], consts['LOAD_TOP']
    regions = {'MEM_CODE': {'addr': code, 'size': code_end - code, 'phases': ['all'], 'desc': 'code + data (link.ld)'},
               'MEM_BSS': {'addr': bss, 'size': bss_n, 'phases': ['all'], 'desc': 'the BSS (link.ld)'}, **regions}
    for name, r in regions.items():
        if 'sym' in r:
            r['addr'] = (end if r['base'] == '__end' else arena) + r['off']
            if r['sym'] in syms and syms[r['sym']] != r['addr']:
                errors.append(f'{name}: the link put it at ${syms[r["sym"]]:X}, the layout at ${r["addr"]:X} (link script out of date?)')
            lo, hi = (end, arena) if r['base'] == '__end' else (arena, load_top)
        else:
            lo, hi = low, top
        a, n = r['addr'], r['size']
        if a < lo or a + n > hi:
            errors.append(f'{name} ${a:X}..${a + n:X} outside ${lo:X}..${hi:X}')
    if code_end - code > PROGMAX:
        errors.append(f'code + data: {code_end - code} bytes, more than the {PROGMAX} of the program\'s room on the disk')

    def in_phase(p):
        return sorted((r['addr'], r['size'], name, r['desc']) for name, r in regions.items()
                      if p in r['phases'] or 'all' in r['phases'])

    out, free = [], {}
    for p in PHASES:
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
        free[p] = load_top - max([arena] + [a + n for a, n, name, _ in rs if a >= arena and a < load_top])

    out.append('loads (packed file read below LOAD_TOP):')
    for p, pattern, dest, keep in loads:
        files = sorted(glob.glob(os.path.join(work, pattern)))
        if not files:
            errors.append(f'load {p} {pattern}: no file')
            continue
        if dest not in regions:
            errors.append(f'load {p} {pattern}: unknown region {dest}')
            continue
        a, n = regions[dest]['addr'], regions[dest]['size']
        if a + n > load_top:
            errors.append(f'load {p} {pattern}: {dest} ends at ${a + n:X}, beyond LOAD_TOP')
        biggest = max(os.path.getsize(f) for f in files)
        start = load_top - ((biggest + 511) & ~511)   # hw.c raw_try_packed: whole blocks
        out.append(f'  {p:8s} {pattern:10s} -> {dest:12s} read ${start:05X}..${load_top:05X} ({biggest} bytes)')
        kept = keep.split() + [r for r, v in regions.items() if 'all' in v['phases']]
        for k in kept:
            if k not in regions:
                errors.append(f'load {p} {pattern}: unknown region {k}')
                continue
            ka, kn = regions[k]['addr'], regions[k]['size']
            if ka < load_top and ka + kn > start:
                errors.append(f'load {p} {pattern}: the read area ${start:X}..${load_top:X} overwrites {k} '
                              f'${ka:X}..${ka + kn:X}')

    with open(os.path.join(work, 'memmap.txt'), 'w') as f:
        f.write('\n'.join(out) + '\n')
    tight = min(free, key=free.get)
    print(f'memory: code + data ${code:X}..${code_end:X} ({PROGMAX - (code_end - code)} bytes free on the disk), '
          f'BSS ..${end:X}, track buffers ..${arena:X}; screens ${arena:X}..${load_top:X}, free: '
          + ', '.join(f'{p} {free[p]}' for p in PHASES) + f' (tightest: {tight})')
    for e in errors:
        print('memory map:', e, file=sys.stderr)
    sys.exit(1 if errors else 0)


if __name__ == '__main__':
    main()
