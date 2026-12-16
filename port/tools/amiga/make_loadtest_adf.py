#!/usr/bin/env python3
"""Disk of the loader test (port/amiga/test/loadtest.c): the program as on the game disk, plus a pattern from $10000
to the end of the disk: sector n (n = byte offset / 512) holds 128 longs of a xorshift sequence seeded by n
(the same as loadtest.c)."""
import subprocess, sys

DISK, BASE = 901120, 0x10000
M = 0xFFFFFFFF


def pattern():
    out = bytearray()
    for n in range(BASE // 512, DISK // 512):
        x = (((n << 16) | n) ^ 0x9E3779B9) & M
        for _ in range(128):
            x ^= (x << 13) & M
            x ^= x >> 17
            x ^= (x << 5) & M
            out += x.to_bytes(4, 'big')
    return out


if __name__ == '__main__':
    prog, adf, blob = sys.argv[1:4]
    open(blob, 'wb').write(pattern())
    subprocess.check_call([sys.executable, 'port/tools/amiga/make_adf.py', '--program', prog, '--out', adf,
                           '--blob', f'{blob}@{BASE:#x}'])
