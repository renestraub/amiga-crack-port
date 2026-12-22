# Crack (Amiga, 1986) – port to macOS/iOS

How to install the tools, build and run the desktop app, the iOS app (simulator) and the HTML version: [docs/BUILD.md](docs/BUILD.md).

Which files are original, converted or new: [docs/PROJECT_STRUCTURE.md](docs/PROJECT_STRUCTURE.md).

## Layout
| Folder | Content |
|---|---|
| `amiga/source/` | Original sources + makefile (also `boot_block.S`, `linel2.S`): `game.s` (main game, 10.4k lines), `intro1.S` (publisher logo), `intro2.S` (Herby Stone / title), `constr.s` + `iff.s` (level editor "Construction"). makefile targets: constr, intro1, intro2, game |
| `amiga/source/include/` | `dos.i exec.i graphics.i intuition.i` (system includes), `iff.i`, `iff.h` |
| `amiga/data/` | Runtime data loaded by the game, in `Gfx/`, `Sound/`, `Stages/`, `Datas/` (the game loads `Gfx/Rahmen`, `Stages/Stage_A`, ..., relative to this folder) |
| `amiga/source/coconut_game/` | Bonus game: `s.S`, `key.s`, `key2.s`, `bigdata.c` + raw data |
| `converted/` | Everything made from `amiga/` by tools: `gfx/` (the game's pictures) and `sprites/` as indexed PNGs, `tables/` (the sources' tables as JSON), `stages/`, `bin/`, `sound/`, `data/` (screen tables) |
| `tools/` | The data pipeline: `convert/` (`amiga/` -> `converted/`), `assets/` (-> `build/assets/`, made by every build) |
| `port/` | The new apps: `web/`, `desktop/`, `ios/`, the C core `core/` (also `amiga/`), their graphics and sound in `assets/`, with `tools/` (web build, Amiga disk, comparisons), `scripts/` |
| `build/` | Everything that is built (not in git, `make clean` deletes it) |
| `_backup/` | Old disk1–disk12 backups, old png_export, loose files. Nothing deleted |

## Latest versions
The files that were in the root folder are the newest (Feb 1995) and replace all copies on the disks:
game.s 1995-02-11 (disk1: 1988, disk4: 1994, disk12: 1988), intro1.S 1995-02-14, intro2.S 1995-02-11,
constr.s 1995-02-09, iff.s/iff.i/iff.h 1994-05-23.

## Dependencies / open points
- Sources use `INCDIR "INCLUDE:"`: assign `INCLUDE:` to `amiga/source/include`. `graphics/gfx.i` there is a small replacement for the Amiga NDK file. File names differ in case (`Dos.i` / `dos.i`); the Amiga ignores that.
- All included and loaded files are present (recovered ones: `docs/PROJECT_STRUCTURE.md`); the sources have not been assembled yet.
- `game.s` line ~8473 includes `Sprites.i`: recovered from `_backup/disk1/game.S`.
- Assembler: Genim2, linker SLink (SAS/C); makefile paths are not adjusted to the new `amiga/source/include/` folder.
- Dragon Slayer images (disk6: BubiTraps, Characters3/4, Schlussbild, SideLast, TitelAnimBackOvers, NewBackOvers352,270, backgroundnew) were not exported.

## ADF disk layout (`amiga/disk/Crack.adf`)
Plain 512-byte block layout, no filesystem. Offsets come from `_backup/disk1/game.S` / `boot.S`
(equates `datadisk, rahmenc, backgroundc, stagebase, picbase, menupic`). A second image, `Crack2.adf`, differed only in the
3 hi-score blocks (185-187); it was removed and is in the git history (`5cc7a21`). Extract with `.buildtools/venv/bin/python -I tools/convert/extract_disk.py` (all files and RGB previews to `build/work/disk`, not in git; the asset tools read `amiga/data`, files it lacks were recovered from here; the pictures as indexed PNGs: `converted/gfx`)
(writes `.raw`, decrunched `.dec`, `.png` and `MAP.csv`).

| Block | Blocks | Content |
|---|---|---|
| 0-21 | | boot block + loader; blocks 2-21 contain the AXXESS & D.M.A. crack intro (added by the crackers) |
| 22 | 78 | Game code (loaded to $12000) |
| 100 | 32 | Editor (Construction) code |
| 132 | 24 | Intro2 code |
| 156 | 11 | Intro1 code |
| 176 / 184 / 185 | 8 / 1 / 3 | CCNFx, CCNDigits, Hiscore |
| 188 | 220 | Music |
| 408 | 50 | Constr_Pic |
| 458 / 469 | 10 / 90 | Intro2_Gfx2 / Intro2_Gfx |
| 559 / 574 | 15 / 43 | Intro1_Gfx / Intro1_Bobs |
| 617 | 10 | Bahn (ball paths) |
| 627 / 723 | 96 / 89 | CCNGfx (crunched, 320x256x5) / CCNBobs |
| 812 / 871 | 58 / 37 | HiBobs / HiPic |
| 910 + 46*n | 46 each | BackPic1-8 (crunched, 208x194x5 + 64 byte palette) |
| 1278 | 50 | Back (crunched, 320x200x5) |
| 1328 | 36 | Rahmen (crunched, 320x200x5) |
| 1364 | 79 | MenuGfx (crunched, 320x256x5 + palette) |
| 1447 + 12*n | 12 each | Stage A-M (6144 bytes each) |
| 1627 | 132 | SoundFX |

Crunch format (`Decruncher` in game.s): byte b with bit 7 set = repeat next byte (b & $7f) times; otherwise copy next b bytes literally.
Gfx are planar, 5 bitplanes stored one after another; palette (32 x $0RGB words) at the end of the file.
Unreferenced non-empty blocks: 167-175, 468, 870, 1443-1446, 1603-1626 (probably padding / leftovers).

### ADF graphics decoding (`tools/convert/adf_extract.py`, then `tools/convert/adf_decode_gfx.py`; both run by `extract_disk.py`)
Two crunchers are used:
1. **RLE** (`Decruncher`): Back, Rahmen, MenuGfx, CCNGfx, BackPic1-8.
2. **ByteKiller** (`Decru`, `tools/convert/bytekiller.py`): HiPic, HiBobs (= Intro2_Bobs), CCNBobs, Intro1_Bobs, Intro1_Gfx.
   Data is read backwards from the end pointer (`ReadC`, e.g. HiPic 18924, HiBobs 29480, CCNBobs 45448, Intro1_Bobs 21900, Intro1_Gfx 7484); trailer = length, checksum, first longword. All checksums verify.

| File | Decoded | Format |
|---|---|---|
| Back, Rahmen | 40000 | 320x200, 5 planes, palette from amiga/data/Gfx/Rahmen |
| MenuGfx | 51264 | 320x256, 5 planes + 64 byte palette |
| CCNGfx | 51200 | 320x256, 5 planes (palette: amiga/source/coconut_game/hszsbackpal) |
| BackPic1-8 | 25284 | 208x194, 5 planes + palette |
| HiPic | 43584 | 3520 byte mask, then 320x200x5 planes, palette at +43520 |
| Intro1_Gfx | 73600 | 512x230, 5 planes (palette in intro1.S copper list) |
| Intro2_Gfx | 46080 | 320x230, 5 planes + 32 palette words at +46000 |
| Constr_Pic | 25600 | plain IFF ILBM |
| HiBobs, CCNBobs, Intro1_Bobs | 86400 / 136632 / 89544 | sprite (bob) sheets, decoded to `.dec`, not yet sliced (bob stride e.g. 3456 bytes in game.s `BobImageList`) |
| Intro2_Gfx2 | 5120 | not a bitplane image (probably a data table), unidentified |

### Stage format
Each `Stage_x` file is 6144 bytes = ~32 levels of 190 bytes (95 words; `HtoZ` copies one level to `ZSpeicher`, `Stufe2` = offset).
Per level: word 0 = header, words 1-6 = the six block colours ($0RGB, copied by `SetBlockCols`), bytes 14.. = block grid, 11 columns x 15 rows (one byte per block, 0 = empty).

## Credits

The original game (1988, published by Linel Software, Switzerland), as listed in its own intro:

| | |
|---|---|
| Programming | R. Straub, Ch. Haller, Ch. Weber |
| Graphics | O. Petermann, M. Grimmer, R. Straub |
| Music | H. Melcher |
| Sound | W. Trumler |
| Concept | R. Straub, M. Grimmer, Reto Straub, René Straub |
| Starring | Herbie Stone |

The coconut game (`amiga/source/coconut_game/`) is by Christian Haller, with graphics by Orlando; the
"Bob Master Routine" in it and in intro 1 ("Chris") is by Christian Haller as well. The 2026 port (C core, desktop,
iOS, web and the new Amiga version) is by René Straub.

## License

- **The port** (everything outside `amiga/`, `converted/` and `custom/`: the C core, the apps, the tools, the
  scripts, the docs): [MIT License](LICENSE).
- **The original game** (`amiga/`: the 68000 sources, graphics, sounds, music, stages, the disk image; and the
  data derived from it in `converted/` and `custom/`): © 1988 René Straub and the contributors above. Linel Software
  no longer exists; the game is treated as abandonware and published here for preservation and non-commercial use.
  The MIT License does not apply to it.
- Kickstart ROMs are not part of this repository.
