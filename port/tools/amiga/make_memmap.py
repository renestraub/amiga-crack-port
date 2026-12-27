#!/usr/bin/env python3
"""Write the link script of the Amiga program: the template port/amiga/link.ld with the addresses of the regions of
port/amiga/game/memmap.h in place of its line "regions". The regions of phase `all` (the track buffers) follow the BSS
(__end), then every screen's regions from __arena, one after the other in the order of memmap.h, each screen from
__arena again; a region of several screens (the music) at the same address in all of them (check_memmap.py layout).
The sizes: numbers in memmap.h or the built blocks (make_gamedata.py, run before). The addresses are link-time
constants: the code uses them as absolute addresses. check_memmap.py checks the result after the link.

Usage: make_memmap.py <memmap.h> <work dir> <template> <output>
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from check_memmap import layout, parse   # noqa: E402

MARK = '  /* regions */\n'


def main():
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    header, work, template, out = sys.argv[1:]
    errors = []
    _, regions, _ = parse(header, work, errors)
    if errors:
        sys.exit('\n'.join(f'memory map: {e}' for e in errors))
    tracks = layout(regions)
    lines = ['  /* regions: written by port/tools/amiga/make_memmap.py from port/amiga/game/memmap.h */']
    placed = [(n, r) for n, r in regions.items() if 'sym' in r]
    for name, r in placed:
        if r['base'] == '__end':
            lines.append(f'  {r["sym"]} = __end + {r["off"]:#x};   /* {name} */')
    lines.append(f'  __arena = __end + {tracks:#x};')
    for name, r in placed:
        if r['base'] == '__arena':
            lines.append(f'  {r["sym"]} = __arena + {r["off"]:#x};   /* {name}, {",".join(r["phases"])} */')
    text = open(template).read()
    assert text.count(MARK) == 1, f'{template}: no line "{MARK.strip()}"'
    new = text.replace(MARK, '\n'.join(lines) + '\n')
    if not os.path.exists(out) or open(out).read() != new:
        open(out, 'w').write(new)


if __name__ == '__main__':
    main()
