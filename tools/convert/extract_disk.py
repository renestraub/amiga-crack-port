#!/usr/bin/env python3
"""Extract the disk image amiga/disk/Crack.adf: every file of the disk into build/work/disk (adf_extract.py: the disk
bytes as *.raw, the RLE-packed pictures unpacked as *.dec, MAP.csv = where each file sits; adf_decode_gfx.py: the
ByteKiller files unpacked, preview pictures *.png), and the previews to converted/images.

The tools read the original data from amiga/data (amiga_data.py), not from here. Use the extraction to compare the
released game with the 1995 folder and to reconstruct files the folder lacks or has in another version: copy the
*.raw (as the game stores it) into amiga/data and add it to the "Recovered files" table in docs/PROJECT_STRUCTURE.md
(e.g. Gfx/Rahmen.shipped = build/work/disk/Rahmen.raw).
Run from the project root:  .buildtools/venv/bin/python -I tools/convert/extract_disk.py
(Constr_Pic.png additionally needs netpbm's ilbmtoppm and ImageMagick; without them it is skipped.)"""
import os, sys, glob, shutil
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import adf_extract, adf_decode_gfx

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
WORK, IMAGES = f'{ROOT}/build/work/disk', f'{ROOT}/converted/images'


def main():
    os.chdir(ROOT)   # adf_extract reads amiga/data/Gfx/Rahmen for the preview palette
    shutil.rmtree(WORK, ignore_errors=True)
    adf_extract.main(f'{ROOT}/amiga/disk/Crack.adf', WORK)
    adf_decode_gfx.main(WORK)
    os.makedirs(IMAGES, exist_ok=True)
    pngs = sorted(glob.glob(f'{WORK}/*.png'))
    for f in pngs: shutil.copyfile(f, f'{IMAGES}/{os.path.basename(f)}')
    print(f'build/work/disk: {len(os.listdir(WORK))} files; converted/images: {len(pngs)} previews')


if __name__ == '__main__':
    main()
