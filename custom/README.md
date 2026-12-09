# custom/ — edited copies of converted files

`converted/` is the faithful conversion of the original (made by `make converted`, never edited by hand).
To change something for an improved version, copy the converted file here **with the same path** and edit
the copy:

    converted/gfx/MenuGfx.png   ->   custom/gfx/MenuGfx.png

The asset generators (`tools/assets`) take the copy instead of the converted file (`src()` in
`tools/assets/assetlib.py`). Then `make web-build` / `make build` make the assets (`build/assets`, not in git) and
the apps from it. Commit the copy.

- **The original version:** `make build ORIGINAL=1` (also `web`, `web-build`, `desktop`, `amiga`, `ios-*`) ignores
  `custom/` and builds from `converted/` only. Its assets go to `build/original/assets`, the apps to the usual
  places. `make check-assets` checks it against `tools/assets/original.sha256`.
- **Version:** builds with copies here that differ from `converted/` get `custom` in their version (`0.1.0+custom`,
  `port/scripts/version.sh`).

## Rules (checked before every asset build; the build stops with a message)

- A copy must replace an existing converted file.
- **Pictures** (`gfx/*.png`, `data/frame_index.png`, `data/hi_index.png`): the same size and image mode
  (`gfx/`: an indexed / 8-bit PNG). Pixel values are colour numbers: 0-31, and 32 (transparent) in the bob sheets.
- **Palette:** a copy may change only the slots listed in `palette_editable` of `converted/gfx/gfx.json`:
  - `BackPic1-8`: 0-4, 6, 7, 16-20 and 23-30. Colour 5 is the power tower and colours 21/22 are the enemies; the copper changes those while the game runs.
  - `Intro2_Gfx`: every slot except 0, 29 (the sky gradient) and 31 (the scroller letters).
  - All other pictures: none. They get their colours from the tables, not from the picture, so their PNG palette only shows the colours. To change the colours, edit the table copy (e.g. `data/menu_copper.json` for the menu).

  A new colour needs a free slot whose colour you can change.
- **Files the ports do not read:** `gfx/Rahmen.shipped.png`, `gfx/HiPic.png`, `gfx/HiPic_mask.png` (edit
  `data/frame_index.png`, `data/hi_index.png`, `data/hiscore_data.jsonc` instead), `sprites/` (for viewing only;
  the sprites come from `tables/game.json`).
- **Music:** a copy of `bin/Music.bin` also needs `sound/music_songA.mp3` and `music_songB.mp3` (the HTML pages
  play those; render them as `tools/convert/encode_music.py` does).
- An edit that needs other program logic (e.g. a different menu entry) also needs the code change; see
  `docs/TODO.md`.
