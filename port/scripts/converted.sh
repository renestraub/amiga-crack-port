#!/usr/bin/env bash
# Makes converted/ from the original (amiga/data, amiga/source): everything the asset generators (tools/assets) read.
# Run by hand when the original or a converter changes (`make converted`), then `make web-build` / `make build`
# regenerate the assets from it. The converters, in the order of their inputs:
#   render_menu.py      converted/data/font.bin, menu_copper.json        (game.s, MenuGfx)
#   render_game.py      converted/data/frame_data.json, frame_index.png  (game.s, the game frame, Back, BackPic1, Stage A)
#   render_hiscore.py   converted/data/hiscore_data.jsonc, hi_index.png  (game.s, HiPic, Hiscore)
#   make_gfx.py         converted/gfx: the pictures as indexed PNGs     (amiga/data/Gfx; frame_data.json for the palette)
#   slice_sprites.py    converted/sprites: the hardware sprites          (game.s, Sprites.i)
#   extract_tables.py   converted/tables/*.json, converted/bin/maske.bin (game.s, Sprites.i, intro1.S, intro2.S, maske)
#   copy_data.py        converted/stages, converted/bin/Bahn.bin, Music.bin
#   cut_sounds.py       converted/sound/*.wav                            (SoundFX, the ds.b sizes of game.s)
#   encode_music.py     converted/sound/music_song{A,B}.mp3              (Music.bin; only when it changed: ffmpeg)
# then the checks: the PNGs, copies and WAVs give back the original data. Edited versions of these files go to
# custom/ (docs/TODO.md, step 6), never into converted/.
set -euo pipefail
cd "$(dirname "$0")/../.." # project root
port/scripts/web.sh --setup >/dev/null   # the Python environment with the pinned packages
P=".buildtools/venv/bin/python -I"
C=tools/convert
$P $C/render_menu.py >/dev/null
DUMP=1 NOPADDLE=1 NOLIVES=1 NOBRICKS=1 $P $C/render_game.py amiga/data/Stages/Stage_A 1 1 build/previews/game_frame.png >/dev/null
$P $C/render_hiscore.py >/dev/null
$P $C/make_gfx.py
$P $C/slice_sprites.py
$P $C/extract_tables.py
$P $C/copy_data.py
$P $C/cut_sounds.py
$P $C/encode_music.py
$P $C/make_gfx.py --check | tail -1
$P $C/slice_sprites.py --check | tail -1
$P $C/copy_data.py --check
$P $C/cut_sounds.py --check
$P $C/encode_music.py --check
