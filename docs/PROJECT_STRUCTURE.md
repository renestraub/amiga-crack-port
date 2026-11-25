# Project structure

Crack is a 1986 Amiga game (68000 assembly) that is being ported to HTML/JavaScript and Rust (macOS, iOS, Linux,
Windows). This file says which files are the Amiga originals, which are converted from them, and where the new code is.

## Overview

| Kind | Where | Edit by hand? |
|---|---|---|
| **Original** Amiga sources | `src/`, `coconut_game/`, `include/`, `tools/*.S` | no, reference only |
| **Original** Amiga data | `ADF/`, `Gfx/`, `Sound/`, `Stages/`, `Datas/` | no, reference only |
| **Converted** from the originals | `adf_extract/`, `assets/`, `png/` | no, made by the tools in `tools/` |
| **Generated** web pages and their assets | `web/` (except `web/index.html`) | no, rebuild with `make web-build` |
| **New** sources | `rust/`, `ios/`, `tools/` (Python, templates), `scripts/`, `Makefile`, `web/index.html` | **yes** |
| Documentation, reference screenshots | `docs/`, `screenshots/` | `docs/` yes |
| Not in git | `_backup/`, `Kickstarts/`, `.tools/`, build output | see [below](#not-in-git) |

## How the parts connect

```
ORIGINAL                     CONVERTED                   GENERATED                NEW CODE THAT USES IT

ADF/Crack.adf ─ adf_extract ─► adf_extract/Crack ─┐
src/*.s ──── tables, fonts, copper lists ─────────┤
Gfx/Back, Gfx/Maske ──────────────────────────────┼─ make_*.py ─► web/*/assets ─┬─► HTML pages in web/
Stages/Stage_F, _G ───────────────────────────────┤      ▲                      └─► rust/crack-core (embedded)
Sound/SoundFX ──► assets/game/sound ──────────────┤      │                              ├─► rust/crack-app  (desktop)
Music (ADF) ────► assets/sound ───────────────────┘      │                              └─► rust/crack-ffi ─► ios/
                                          tools/*_template.html (new page code)
```

`web/*/assets` is the only asset set the programs use. The Rust core embeds these files at compile time, so the order
is always: regenerate the web assets, then rebuild Rust.

## 1. Original files

### Sources
| Path | Content | Date |
|---|---|---|
| `src/game.s` | main game, menu, hall of fame, coconut game | 1995 |
| `src/intro1.S` | intro 1 (Linel logo) | 1995 |
| `src/intro2.S` | intro 2 (Herby carves the logo) | 1995 |
| `src/constr.s`, `src/iff.s` | level editor "Construction", IFF loader | 1995, 1994 |
| `src/makefile` | Amiga makefile | 1995 |
| `src/Sprites.i` | enemy sprite data. **Recovered**: the include file was missing and was taken from `game.S` on an old disk | 1988 data, file new |
| `coconut_game/` | earlier stand-alone coconut game: source and raw data | 1988, 1994 |
| `include/` | include files for the assembler | 1994-95 |
| `tools/boot_block.S`, `tools/linel2.S` | boot block, Linel logo helper (they only share the folder with the new tools) | old |

Apart from `Sprites.i`, these files are unchanged since the project's first commits. `game.s` is the 1995 state with some
debug leftovers; the shipped disk may differ (`docs/TODO.md`).

### Data
| Path | Content |
|---|---|
| `ADF/Crack.adf`, `Crack2.adf` | disk images of the game, as spread by a cracker group (with their intro on blocks 2-21). Differ only in the high scores |
| `Gfx/` | graphics as the game loads them: planar Amiga bitmaps, mostly crunched |
| `Sound/SoundFX` | sound effects, one bank of 8 bit samples |
| `Sound/Intro2_Song`, `Sound/CCNFx` | music with its 68000 player, coconut game samples |
| `Stages/Stage_A` ... `_O` | levels, 32 per stage |
| `Datas/Bahn`, `Datas/Hiscore` | paths of the enemies, high scores |

`Gfx/Maske` was copied from `_backup/` in 2026, `Stages/Stage_N` and `_O` from the disk image. `Gfx/Intro2_Bobs` and `Gfx/HiBobs` are the same file.

### Folder or disk?
Most data exists twice: in these folders (1995) and on the disk image (the released game). Most graphics, `SoundFX`,
`Bahn` and most stages are identical. Where they differ, the port uses:

| Data | Difference | Used |
|---|---|---|
| `Stage_A` | the folder has a 1995 template | disk |
| `Stage_F`, `Stage_G` | differ | folder |
| `Stage_H` ... `_O` | disk and folder identical, all copies of the 1995 template `Stages/Stage_A` | disk |
| `Rahmen` (frame) | differs | disk |
| `CCNGfx` (coconut background) | 2 bytes | disk |
| music | different data | disk |
| high scores | differ | disk, with neutral names |
| `CCNFx` | differs | not used |

## 2. Converted files

### `adf_extract/`: files taken from the disk images
Made by `tools/adf_extract.py`, then `tools/adf_decode_gfx.py` (with `tools/bytekiller.py`). One folder per disk; the port
only uses `adf_extract/Crack`.

| Ending | Meaning |
|---|---|
| `.raw` | the bytes from the disk, unchanged |
| `.dec` | decrunched (RLE or ByteKiller) |
| `.png`, `.iff` | preview picture |
| `MAP.csv` | which disk blocks each file came from |

### Images
| Output | Made from | Tool | Used by the port |
|---|---|---|---|
| `assets/game/back/` | `Gfx/Back` | `slice_back.py` | no, for viewing |
| `assets/game/sprites/` | `src/game.s`, `src/Sprites.i` | `slice_sprites.py` | no, for viewing (the enemies are not ported yet) |
| `assets/game/screens/frame_index.png`, `frame_data.json` | `adf_extract`, `src/game.s` | `render_game.py` | **yes** |
| `assets/game/menu/font.bin`, `menu_copper.json` | `adf_extract`, `src/game.s` | `render_menu.py` | **yes** |
| `assets/game/hiscore/hi_index.png`, `hiscore_data.jsonc` | `adf_extract`, `src/game.s` | `render_hiscore.py` | **yes** |
| other files in `assets/game/{screens,menu,hiscore,coconut,preview}` | the same | the same, `ccn_preview.py` | no, previews and comparisons |
| `assets/intro2/` | intro 2 graphics | no script kept | no, for viewing |
| `png/` | IFF pictures of the old disks (list: `png/MANIFEST.csv`), copies of the disk pictures in `png/adf/` | no script kept | no, for viewing |

### Sound
| Output | Made from | Tool |
|---|---|---|
| `assets/game/sound/*.wav` (9 effects) | `Sound/SoundFX`, cut into samples (8 bit, 19705 Hz, `Harve` 20864 Hz) | no script kept; positions in `docs/game_analysis.md` |
| `assets/sound/music_songA`, `music_songB` (`.wav`, `.mp3`) | `adf_extract/Crack/Music.raw` | `render_music.py` runs the original player in a 68000 emulator. The `.mp3` were made from the `.wav` |
| `web/intro2/assets/sound/*.mp3` | `assets/sound/*.wav` | `make_intro2_web.py` (ffmpeg, smaller files) |

`NussFangen.wav` and `SpritePlopp.wav` are converted but not used yet.

### `web/`: generated pages
One generator and one template per page. Everything in `web/` is overwritten by the generators, except the files named
below the table.

| Page | Template (page code, **new source**) | Generator |
|---|---|---|
| `web/intro1/` | `tools/intro1_template.html` | `tools/make_intro1_web.py` |
| `web/intro2/` | `tools/intro2_template.html` | `tools/make_intro2_web.py` |
| `web/menu/` | `tools/menu_template.html` | `tools/make_menu_web.py` |
| `web/game/` | `tools/game_anim_template.html` | `tools/make_game_anim.py` |
| `web/hiscore/` | `tools/hiscore_template.html` | `tools/make_hiscore_web.py` |
| `web/coconut/` | `tools/coconut_template.html` | `tools/make_coconut_web.py` |

- In each page folder: `index.html` + `index.js` (game: `game_demo.*`) and `assets/` with `data/` (JSON tables), `img/`
  (PNGs holding colour **numbers** instead of colours, so they look dark), `sound/`, `bin/` and, for the game, `stages/`.
- `web/index.html` is written by hand: it chains the pages to the full game.
- `web/coconut/coconut_standalone.html` is made by `tools/make_coconut_standalone.py`, which `make web` does not run.
- `web/game/cycle_demo.html` is an old experiment, not generated any more.

## 3. New sources

### Rust: the game for desktop and iOS
| Path | Content |
|---|---|
| `rust/crack-core/src/` | the whole game, without platform code |
| - `game.rs` | main game: ball, bricks, paddle, bonuses, levels, drawing |
| - `intro1.rs`, `intro2.rs`, `menu.rs`, `hiscore.rs`, `coconut.rs` | the other screens |
| - `flow.rs` | order of the screens, input routing |
| - `mixer.rs` | sound mixer |
| - `assets.rs` | embeds the files from `web/*/assets` |
| - `topaz.rs` | Amiga system font for the intros |
| `rust/crack-app/src/` | desktop program: window, sound output, keyboard and mouse |
| `rust/crack-ffi/` | C interface for Swift (`src/lib.rs`, `include/crack.h`) |
| `rust/*/tests/`, `rust/tools/` | tests; pixel comparison Rust against HTML |

### iOS
| Path | Content |
|---|---|
| `ios/Crack/GameView.swift` | picture, 50 Hz clock, touch, thumb pad, keyboard, stage picker |
| `ios/Crack/CoconutPad.swift` | buttons of the coconut game |
| `ios/Crack/GameAudio.swift`, `CrackApp.swift` | sound output, app start |
| `ios/project.yml` | Xcode project as text; `Crack.xcodeproj` is generated from it |
| `ios/Signing.xcconfig`, `Local.xcconfig.example` | signing; personal values go into `Local.xcconfig` (not in git) |

### HTML/JavaScript, tools and build
| Path | Content |
|---|---|
| `tools/*_template.html`, `web/index.html` | the HTML version of the game |
| `tools/*.py` | converters and page generators (`webassets.py` = shared helper) |
| `Makefile`, `scripts/` | build commands (`make help`) |
| `docs/`, `CLAUDE.md`, `README.md` | documentation |

### Which original became which new code?
| Amiga | HTML | Rust (`crack-core/src`) |
|---|---|---|
| `intro1.S` | `intro1_template.html` | `intro1.rs` |
| `intro2.S` | `intro2_template.html` | `intro2.rs` |
| `game.s`: menu | `menu_template.html` | `menu.rs` |
| `game.s`: game | `game_anim_template.html` | `game.rs` |
| `game.s`: hall of fame | `hiscore_template.html` | `hiscore.rs` |
| `game.s`: coconut game (`CCNut`, `CCNInt`) | `coconut_template.html` | `coconut.rs` |
| `game.s`: enemies (`DoLoch`) | not ported yet | not ported yet |
| `constr.s` (level editor) | not ported | not ported |

The HTML version was made first from the assembly source and is the reference; the Rust code follows it function by function.

## Where do I change ...?
| I want to change | File | Then |
|---|---|---|
| game behaviour | `tools/game_anim_template.html` **and** `rust/crack-core/src/game.rs` | `make web-build`, compare (`rust/tools/README.md`) |
| touch control, iOS layout | `ios/Crack/*.swift` | `make ios-device` |
| desktop window, keys | `rust/crack-app/src/main.rs` | `make desktop` |
| an image, sound or table | its generator or converter in `tools/` | `make web-build`, then rebuild Rust |
| level data | the stage files are originals; patch them in `tools/make_game_anim.py` | `make web-build`, then rebuild Rust |

## Not in git
| Path | Content |
|---|---|
| `_backup/` | contents of the old disks and loose files. **Never delete anything here** |
| `Kickstarts/` | Amiga ROMs (copyrighted) |
| `.tools/` | XcodeGen, Python environment (`make setup`) |
| `rust/target/`, `ios/build/`, `ios/Crack.xcodeproj` | build output (`make clean` removes it) |
| `ios/Local.xcconfig` | personal signing settings |

## More
Build and run: [BUILD.md](BUILD.md). Disk layout and file formats: [../README.md](../README.md),
[game_analysis.md](game_analysis.md). Rust: [RUST_PORT.md](RUST_PORT.md). Open work: [TODO.md](TODO.md).
