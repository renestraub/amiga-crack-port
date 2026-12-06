#!/usr/bin/env python3
"""Refresh converted/files and converted/images from the disk image amiga/disk/Crack.adf.

Extracts every file of the disk (adf_extract.py: the disk bytes as *.raw, the RLE-packed pictures unpacked as *.dec,
MAP.csv = where each file sits) and unpacks the ByteKiller files (adf_decode_gfx.py) into build/work/disk, then copies
    converted/files/    the disk files the tools read (USED_RAW below, all *.dec, MAP.csv)
    converted/images/   the preview pictures of the disk graphics (*.png; for viewing, slice_back.py compares with one)
The other *.raw files (program code, boot block, the packed form of pictures that are kept unpacked, Stage_F/_G which
the port takes from the 1995 folder, ...) stay in build/work/disk only.
Run from the project root:  .buildtools/venv/bin/python -I tools/convert/extract_disk.py
(Constr_Pic.png additionally needs netpbm's ilbmtoppm and ImageMagick; without them it is skipped.)"""
import os, sys, glob, shutil
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import adf_extract, adf_decode_gfx

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
WORK, FILES, IMAGES = f'{ROOT}/build/work/disk', f'{ROOT}/converted/files', f'{ROOT}/converted/images'
# the *.raw files read by tools/assets and tools/convert (the *.dec files are all used)
USED_RAW = ['CCNDigits', 'Hiscore', 'Intro2_Gfx', 'Intro2_Gfx2', 'Music'] + [f'Stage_{c}' for c in 'ABCDEHIJKLMNO']


def main():
    os.chdir(ROOT)   # adf_extract reads amiga/data/Gfx/Rahmen for the preview palette
    shutil.rmtree(WORK, ignore_errors=True)
    adf_extract.main(f'{ROOT}/amiga/disk/Crack.adf', WORK)
    adf_decode_gfx.main(WORK)
    os.makedirs(FILES, exist_ok=True); os.makedirs(IMAGES, exist_ok=True)
    keep = [f'{WORK}/{n}.raw' for n in USED_RAW] + sorted(glob.glob(f'{WORK}/*.dec')) + [f'{WORK}/MAP.csv']
    for f in keep: shutil.copyfile(f, f'{FILES}/{os.path.basename(f)}')
    pngs = sorted(glob.glob(f'{WORK}/*.png'))
    for f in pngs: shutil.copyfile(f, f'{IMAGES}/{os.path.basename(f)}')
    print(f'converted/files: {len(keep)} files, converted/images: {len(pngs)} pictures (all of the disk: build/work/disk)')


if __name__ == '__main__':
    main()
