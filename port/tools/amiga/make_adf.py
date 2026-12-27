#!/usr/bin/env python3
"""Build a bootable Amiga disk image (ADF, 880 KB) for the new Amiga version (port/amiga).

Like the original Crack disk (amiga/source/boot_block.S): no file system, the bootblock loads the program
from fixed blocks into free chip memory (AllocMem), shuts the OS down, copies the program to its address and jumps to it.

    make_adf.py --program build/work/amiga/colours.bin --out build/amiga/colours.adf

The program is a raw binary linked for LOADADR (vlink -brawbin1 -T port/amiga/link.ld). Plain Python; needs vasm
(.buildtools/amiga/vasmm68k_mot or --vasm)."""
import argparse, os, re, shutil, struct, subprocess, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
DISK_SIZE = 80 * 2 * 11 * 512            # DD floppy: 80 cylinders, 2 heads, 11 sectors of 512 bytes
TRACK = 11 * 512
LOADADR = 0x1000                         # link.ld, MEM_CODE in memmap.h; over the memory of the OS (until 2026-12-20 $11000)
STACKTOP = 0x1000                        # the stack's top (MEM_STACK .. here)
PROGMAX = 0x23000                        # the program's room on the disk ($400..$23400, make_gamedata.py): code + data $1000..$24000 (check_memmap.py)
OFFSET = 2 * 512                         # program from block 2, right after the bootblock
TEXT_BYTES = 20 * 7                      # the loading screen's text: 20 bytes x 7 rows (boot.s s_txt: the glyph rows 1..7)


def memmap():
    """the boot code's addresses from port/amiga/game/memmap.h (the program uses the same)"""
    src = open(f'{ROOT}/port/amiga/game/memmap.h').read()
    v = {k: int(n, 0) for k, n in re.findall(r'^#define (\w+) \(?(?:\(cg_u8 \*\))?(0x[0-9a-fA-F]+|\d+)\)?\s', src, re.M)}
    return {'STACKLO': v['MEM_BOOT_END'], 'STACKFILL': v['MEM_STACK'], 'BOOTSCR': v['MEM_BOOTSCR'],
            'BOOTCOP': v['BOOT_COP'], 'BOOTPX': v['BOOT_BAR_PX']}


def boot_checksum(block):
    """Bootblock checksum: sum of the 256 longs with end-around carry, stored inverted at offset 4."""
    s = 0
    for (v,) in struct.iter_unpack('>I', bytes(block)):
        s += v
        if s > 0xFFFFFFFF:
            s = (s & 0xFFFFFFFF) + 1
    return (~s) & 0xFFFFFFFF


def bootblock(vasm, loadsize, version='', text=None):
    """the boot code; with a version, the Amiga version string "$VER: Crack <version>" (found by the AmigaDOS
    Version command and disk tools) in the free end of the block, behind the code. text: the loading screen's text
    (TEXT_BYTES, make_gamedata.py boot_text.bin; without it the screen shows the bar only)"""
    src = f'{ROOT}/port/amiga/boot/boot.s'
    assert OFFSET < TRACK
    reads = 1 + max(0, -(-(loadsize - (TRACK - OFFSET)) // TRACK))   # the first read to the end of track 0, then one per track
    with tempfile.TemporaryDirectory() as t:
        out = f'{t}/boot.bin'
        if text:
            shutil.copy(text, f'{t}/boot_text.bin')
            assert os.path.getsize(text) == TEXT_BYTES, f'{text}: not {TEXT_BYTES} bytes'
        else:
            open(f'{t}/boot_text.bin', 'wb').write(bytes(TEXT_BYTES))
        defs = {'LOADADR': LOADADR, 'LOADSIZE': loadsize, 'OFFSET': OFFSET, 'STACKTOP': STACKTOP, **memmap()}
        defs['BOOTSTEP'] = defs['BOOTPX'] * 256 // reads
        cmd = [vasm, '-quiet', '-m68000', '-Fbin', '-o', out, src] + [f'-D{k}={v}' for k, v in defs.items()]
        subprocess.run(cmd, check=True, cwd=t)   # incbin "boot_text.bin" from here
        code = open(out, 'rb').read()
    assert len(code) <= 1024, f'bootblock too long: {len(code)} bytes'
    block = bytearray(code.ljust(1024, b'\0'))
    if version:
        ver = f'$VER: Crack {version}'.encode('ascii') + b'\0'
        assert len(code) + len(ver) <= 1024, 'no room for the version string in the bootblock'
        block[1024 - len(ver):] = ver
    block[4:8] = b'\0\0\0\0'
    block[4:8] = struct.pack('>I', boot_checksum(block))
    return block


def main():
    a = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    a.add_argument('--program', required=True, help='raw binary, linked for $1000')
    a.add_argument('--out', required=True, help='ADF to write')
    a.add_argument('--vasm', default=f'{ROOT}/.buildtools/amiga/vasmm68k_mot')
    a.add_argument('--version', default='', help='build version for the $VER string in the bootblock')
    a.add_argument('--boot-text', help="the loading screen's text (make_gamedata.py boot_text.bin)")
    a.add_argument('--data', help='data block for the program (it loads it itself)')
    a.add_argument('--data-offset', type=lambda v: int(v, 0), default=0x10000, help='disk byte offset of --data')
    a.add_argument('--blob', action='append', default=[], metavar='FILE@OFFSET',
                   help='more data at a disk byte offset (multiple of 512), e.g. build/work/amiga/menu.bin@0x70000')
    o = a.parse_args()
    prog = open(o.program, 'rb').read()
    loadsize = (len(prog) + 511) // 512 * 512
    assert loadsize <= PROGMAX, 'program too long'
    assert OFFSET + loadsize <= DISK_SIZE, 'program does not fit on the disk'
    disk = bytearray(DISK_SIZE)
    disk[0:1024] = bootblock(o.vasm, loadsize, o.version, o.boot_text)
    disk[OFFSET:OFFSET + len(prog)] = prog
    extra = ''
    if o.data:
        data = open(o.data, 'rb').read()
        assert OFFSET + loadsize <= o.data_offset, 'program overlaps the data block'
        assert o.data_offset + len(data) <= DISK_SIZE, 'data block does not fit on the disk'
        disk[o.data_offset:o.data_offset + len(data)] = data
        extra = f', data {len(data)} bytes at disk offset ${o.data_offset:X}'
    used = [(0, OFFSET + loadsize, 'program')]
    if o.data:
        used.append((o.data_offset, o.data_offset + len(data), o.data))
    for b in o.blob:
        fn, off = b.rsplit('@', 1)
        off = int(off, 0)
        d = open(fn, 'rb').read()
        assert off % 512 == 0 and off + len(d) <= DISK_SIZE, f'{fn}: offset ${off:X} not usable'
        for lo, hi, nm in used:
            assert off + len(d) <= lo or off >= hi, f'{fn} overlaps {nm}'
        used.append((off, off + len(d), fn))
        disk[off:off + len(d)] = d
        extra += f', {os.path.basename(fn)} {len(d)} bytes at ${off:X}'
    os.makedirs(os.path.dirname(os.path.abspath(o.out)), exist_ok=True)
    with open(o.out, 'wb') as f:
        f.write(disk)
    print(f'{o.out}: program {len(prog)} bytes ({loadsize // 512} blocks from block {OFFSET // 512}), load address ${LOADADR:X}{extra}')


if __name__ == '__main__':
    main()
