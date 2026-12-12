"""Read a data file of the original game from amiga/data, unpacked: the input of the asset generators (tools/assets)
and the converters (tools/convert). Most graphics are stored the way the game loads them, packed with the game's own
run-length code (unpacked in the game after loading) or with ByteKiller (`Decru` in game.s); load() undoes that, so
the callers get the plain planar bitmap.

    from amiga_data import load
    load('Gfx/BackPic3')      # unpacked, 25284 bytes
    load('Stages/Stage_A')    # stored unpacked: the file as it is

Files the 1995 folder lacks or has in another version are reconstructed from the disk image amiga/disk/Crack.adf
(extract_disk.py extracts it) and added next to it, see docs/PROJECT_STRUCTURE.md "Recovered files"; e.g.
Gfx/Rahmen = the game frame of the released game, from the disk (Gfx/Rahmen.1995 is the folder's 1995 version with
another palette, read by no tool)."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from adf_extract import decrunch as rle_decrunch
from bytekiller import decrunch as bytekiller_decrunch

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DATA = f'{ROOT}/amiga/data'
# packed files: name -> (method, size): 'rle' = the game's run-length code, unpacked size;
# 'bytekiller' = end offset of the crunched data (the ReadC values of the sources)
PACKED = {**{f'Gfx/BackPic{n}': ('rle', 25284) for n in range(1, 9)},
          'Gfx/MenuGfx': ('rle', 51264), 'Gfx/Rahmen': ('rle', 40000),
          'Gfx/HiPic': ('bytekiller', 18924), 'Gfx/HiBobs': ('bytekiller', 29480),
          'Gfx/Intro2_Bobs': ('bytekiller', 29480), 'Gfx/CCNBobs': ('bytekiller', 45448),
          'Gfx/Intro1_Bobs': ('bytekiller', 21900), 'Gfx/Intro1_Gfx': ('bytekiller', 7484)}


def path(name):
    """amiga/data/<name>, e.g. for the generators' change detection (port/scripts/web.sh)"""
    return f'{DATA}/{name}'


def load(name):
    """the file amiga/data/<name>, unpacked if the game stores it packed"""
    raw = open(path(name), 'rb').read()
    if name not in PACKED:
        return raw
    method, n = PACKED[name]
    if method == 'rle':
        return rle_decrunch(raw, n)
    data, ok = bytekiller_decrunch(raw, n)
    assert ok, f'{name}: ByteKiller checksum wrong'
    return data
