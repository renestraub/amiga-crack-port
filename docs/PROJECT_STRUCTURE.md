# Project structure

Crack is a 1986 Amiga game (68000 assembly) that is being ported to HTML/JavaScript and Rust (macOS, iOS, Linux,
Windows). This file says which files are the Amiga originals, which are converted from them, and where the new code is.

## Overview

| Folder | Content | Edit by hand? |
|---|---|---|
| `amiga/` | **original** Amiga sources (`source/`), data (`data/`) and disk image (`disk/`) | no, reference only |
| `converted/` | **made from** `amiga/`: disk files (`disk/`), pictures (`images/`), sound (`sound/`), tables (`data/`) | no, made by `port/tools/convert/` |
| `port/` | **new**: everything to build the apps | **yes**, except the generated `port/assets/` |
| `build/` | everything that is built, can be deleted at any time (`make clean`) | no, not in git |
| `docs/` | documentation, reference screenshots (`docs/screenshots/`) | yes |
| `Makefile`, `README.md`, `CLAUDE.md` | build entry points, overview, working rules | yes |
| `_backup/`, `Kickstarts/`, `.tools/` | not in git | see [below](#not-in-git) |

```
port/
  assets/          graphics, sound and tables of all apps, by component; generated, but in git
  web/             the HTML version: page sources
  rust/  ios/      the Rust and iOS apps
  tools/convert/   amiga/ -> converted/
  tools/assets/    amiga/ + converted/ -> port/assets/
  tools/web/       port/web/ + port/assets/ -> build/web/
  scripts/         build scripts, called by the Makefile
build/
  web/             pages and their assets, ready to serve or publish
  macos/ linux/ windows/   desktop app (built on that system)
  ios/             CrackCore.xcframework, simulator/ and device/ Crack.app
  work/            temporary files: Cargo, Xcode, hashes
```

## How the parts connect

```
ORIGINAL (amiga/)            CONVERTED (converted/)      APP ASSETS               NEW CODE THAT USES IT (port/)

disk/Crack.adf ─ adf_extract ─► disk/Crack ───────┐
source/*.s ── tables, fonts, copper ──► data/ ────┤
source/*.s ── tables, read directly ──────────────┤
data/Gfx/Back, Maske ─────────────────────────────┼─ make_*.py ─► port/assets ──┬─► web/ (copied to build/web)
data/Stages/Stage_F, _G ──────────────────────────┤                             └─► rust/crack-core (embedded)
data/Sound/SoundFX ──► sound/effects ─────────────┤                                     ├─► rust/crack-app  (desktop)
Music (disk) ────────► sound/music ───────────────┘                                     └─► rust/crack-ffi ─► ios/
```

`port/assets` is the only asset set the programs use. The web build copies it, the Rust core embeds it at compile time, so
the order is always: regenerate the assets, then rebuild (`make build` does both).

## 1. Original files

### Sources
| Path | Content | Date |
|---|---|---|
| `amiga/source/game.s` | main game, menu, hall of fame, coconut game | 1995 |
| `amiga/source/intro1.S` | intro 1 (Linel logo) | 1995 |
| `amiga/source/intro2.S` | intro 2 (Herby carves the logo) | 1995 |
| `amiga/source/constr.s`, `amiga/source/iff.s` | level editor "Construction", IFF loader | 1995, 1994 |
| `amiga/source/makefile` | Amiga makefile | 1995 |
| `amiga/source/Sprites.i` | enemy sprite data. **Recovered**: the include file was missing and was taken from `game.S` on an old disk | 1988 data, file new |
| `amiga/source/coconut_game/` | earlier stand-alone coconut game: source and raw data | 1988, 1994 |
| `amiga/source/include/` | include files for the assembler | 1994-95 |
| `amiga/source/boot_block.S`, `amiga/source/linel2.S` | boot block, Linel logo helper | old |

Apart from `Sprites.i`, these files are unchanged since the project's first commits. `game.s` is the 1995 state with some
debug leftovers; the shipped disk may differ (`docs/TODO.md`).

### Data
| Path | Content |
|---|---|
| `amiga/disk/Crack.adf` | disk image of the game, as spread by a cracker group (with their intro on blocks 2-21) |
| `amiga/data/Gfx/` | graphics as the game loads them: planar Amiga bitmaps, mostly crunched |
| `amiga/data/Sound/SoundFX` | sound effects, one bank of 8 bit samples |
| `amiga/data/Sound/Intro2_Song`, `amiga/data/Sound/CCNFx` | `Intro2_Song`: not usable, no player code (a stale graphics dump); the real music is `Music` on the disk. `CCNFx`: coconut game samples |
| `amiga/data/Stages/Stage_A` ... `_O` | levels, 32 per stage |
| `amiga/data/Datas/Bahn`, `amiga/data/Datas/Hiscore` | paths of the enemies, high scores |

`amiga/data/Gfx/Maske` was copied from `_backup/` in 2026, `amiga/data/Stages/Stage_N` and `_O` from the disk image. `amiga/data/Gfx/Intro2_Bobs` and `amiga/data/Gfx/HiBobs` are the same file.

### Folder or disk?
Most data exists twice: in these folders (1995) and on the disk image (the released game). Most graphics, `SoundFX`,
`Bahn` and most stages are identical. Where they differ, the port uses:

| Data | Difference | Used |
|---|---|---|
| `Stage_A` | the folder has a 1995 template | disk |
| `Stage_F`, `Stage_G` | differ | folder |
| `Stage_H` ... `_O` | disk and folder identical, all copies of the 1995 template `amiga/data/Stages/Stage_A` | disk |
| `Rahmen` (frame) | differs | disk |
| `CCNGfx` (coconut background) | 2 bytes | disk |
| music | different data | disk |
| high scores | differ | disk, with neutral names |
| `CCNFx` | differs | not used |

## 2. Converted files

### `converted/disk/`: files taken from the disk image
Made by `port/tools/convert/adf_extract.py`, then `port/tools/convert/adf_decode_gfx.py` (with `port/tools/convert/bytekiller.py`). The files
of `Crack.adf` are in `converted/disk/Crack`. A second image, `Crack2.adf`, differed only in the high scores and was removed.

| Ending | Meaning |
|---|---|
| `.raw` | the bytes from the disk, unchanged |
| `.dec` | decrunched (RLE or ByteKiller) |
| `.png`, `.iff` | preview picture |
| `MAP.csv` | which disk blocks each file came from |

### Images
| Output | Made from | Tool | Used by the port |
|---|---|---|---|
| `converted/images/back/` | `amiga/data/Gfx/Back` | `slice_back.py` | no, for viewing |
| `converted/images/sprites/` | `amiga/source/game.s`, `amiga/source/Sprites.i` | `slice_sprites.py` | no, for viewing (the enemies are not ported yet) |
| `converted/data/frame_index.png`, `frame_data.json` | `converted/disk/Crack`, `amiga/source/game.s` | `render_game.py` | **yes** |
| `converted/data/font.bin`, `menu_copper.json` | `converted/disk/Crack`, `amiga/source/game.s` | `render_menu.py` | **yes** |
| `converted/data/hi_index.png`, `hiscore_data.jsonc` | `converted/disk/Crack`, `amiga/source/game.s` | `render_hiscore.py` | **yes** |
| `converted/images/{menu,hiscore,coconut,preview}/` | the same | the same, `ccn_preview.py` | no, previews and comparisons |
| `converted/images/intro2/` | intro 2 graphics | no script kept | no, for viewing |
| `converted/images/old_disks/` | IFF pictures of the old disks: drafts and earlier versions (list: `converted/images/old_disks/MANIFEST.csv`; the originals are in `_backup/`, not in git) | no script kept | no, for viewing |

### Sound
| Output | Made from | Tool |
|---|---|---|
| `converted/sound/effects/*.wav` (9 effects) | `amiga/data/Sound/SoundFX`, cut into samples (8 bit, 19705 Hz, `Harve` 20864 Hz) | no script kept; positions in `docs/game_analysis.md` |
| `converted/sound/music/music_songA`, `music_songB` (`.wav`, `.mp3`) | `converted/disk/Crack/Music.raw` | `render_music.py` runs the original player in a 68000 emulator. The `.mp3` were made from the `.wav` |
| `port/assets/intro2/sound/*.mp3` | `converted/sound/music/*.wav` | `make_intro2.py` (ffmpeg, smaller files) |

`NussFangen.wav` and `SpritePlopp.wav` are converted but not used yet.

### `port/assets/`: the files of the apps
Generated from `amiga/` and `converted/`, one generator per component. In git, so that the apps build without Python
packages and ffmpeg.

| Component | Page source (**new**) | Asset generator |
|---|---|---|
| `intro1` | `port/web/intro1/index.html` | `port/tools/assets/make_intro1.py` |
| `intro2` | `port/web/intro2/index.html` | `port/tools/assets/make_intro2.py` |
| `menu` | `port/web/menu/index.html` | `port/tools/assets/make_menu.py` |
| `game` | `port/web/game/game_demo.html` | `port/tools/assets/make_game.py` |
| `hiscore` | `port/web/hiscore/index.html` | `port/tools/assets/make_hiscore.py` |
| `coconut` | `port/web/coconut/index.html` | `port/tools/assets/make_coconut.py` |
| `common` | - | shared file (`font.bin`), written by `make_game.py` and `make_menu.py` |

- In each component: `data/` (JSON tables), `img/` (PNGs holding colour **numbers** instead of colours, so they look dark),
  `sound/`, `bin/`, for the game `stages/`, and `manifest.json` (the files the page loads).
- `port/web/game/cycle_demo.html` is an old experiment; the web build copies it unchanged.
- `build/web/coconut/coconut_standalone.html` is the coconut game as one file, made by the web build.

## 3. New sources

### Rust: the game for desktop and iOS
| Path | Content |
|---|---|
| `port/rust/crack-core/src/` | the whole game, without platform code |
| - `game.rs` | main game: ball, bricks, paddle, bonuses, levels, drawing |
| - `intro1.rs`, `intro2.rs`, `menu.rs`, `hiscore.rs`, `coconut.rs` | the other screens |
| - `flow.rs` | order of the screens, input routing |
| - `mixer.rs` | sound mixer |
| - `assets.rs` | embeds the files from `port/assets` |
| - `topaz.rs` | Amiga system font for the intros |
| `port/rust/crack-app/src/` | desktop program: window, sound output, keyboard and mouse |
| `port/rust/crack-ffi/` | C interface for Swift (`src/lib.rs`, `include/crack.h`) |
| `port/rust/*/tests/`, `port/rust/tools/` | tests; pixel comparison Rust against HTML |

### iOS
| Path | Content |
|---|---|
| `port/ios/Crack/GameView.swift` | picture, 50 Hz clock, touch, thumb pad, keyboard, stage picker |
| `port/ios/Crack/CoconutPad.swift` | buttons of the coconut game |
| `port/ios/Crack/GameAudio.swift`, `CrackApp.swift` | sound output, app start |
| `port/ios/project.yml` | Xcode project as text; `Crack.xcodeproj` is generated from it |
| `port/ios/Signing.xcconfig`, `Local.xcconfig.example` | signing; personal values go into `Local.xcconfig` (not in git) |

### HTML/JavaScript, tools and build
| Path | Content |
|---|---|
| `port/web/` | the HTML version of the game: one page source per screen, `index.html` chains them |
| `port/tools/convert/`, `port/tools/assets/`, `port/tools/web/` | converters, asset generators (`assetlib.py` = shared helper), web build |
| `Makefile`, `port/scripts/` | build commands (`make help`) |
| `docs/`, `CLAUDE.md`, `README.md` | documentation |

### Which original became which new code?
| Amiga | HTML (`port/web`) | Rust (`crack-core/src`) |
|---|---|---|
| `intro1.S` | `intro1/index.html` | `intro1.rs` |
| `intro2.S` | `intro2/index.html` | `intro2.rs` |
| `game.s`: menu | `menu/index.html` | `menu.rs` |
| `game.s`: game | `game/game_demo.html` | `game.rs` |
| `game.s`: hall of fame | `hiscore/index.html` | `hiscore.rs` |
| `game.s`: coconut game (`CCNut`, `CCNInt`) | `coconut/index.html` | `coconut.rs` |
| `game.s`: enemies (`DoLoch`) | not ported yet | not ported yet |
| `constr.s` (level editor) | not ported | not ported |

The HTML version was made first from the assembly source and is the reference; the Rust code follows it function by function.

## Where do I change ...?
| I want to change | File | Then |
|---|---|---|
| game behaviour | `port/web/game/game_demo.html` **and** `port/rust/crack-core/src/game.rs` | `make web-build`, compare (`port/rust/tools/README.md`) |
| touch control, iOS layout | `port/ios/Crack/*.swift` | `make ios-device` |
| desktop window, keys | `port/rust/crack-app/src/main.rs` | `make desktop` |
| an image, sound or table | its generator or converter in `port/tools/` | `make web-build`, then rebuild Rust |
| level data | the stage files are originals; patch them in `port/tools/assets/make_game.py` | `make web-build`, then rebuild Rust |

## Not in git
| Path | Content |
|---|---|
| `_backup/` | contents of the old disks and loose files. **Never delete anything here** |
| `Kickstarts/` | Amiga ROMs (copyrighted) |
| `.tools/` | XcodeGen, Python environment (`make setup`) |
| `build/`, `port/ios/Crack.xcodeproj` | build output (`make clean` removes it) |
| `port/ios/Local.xcconfig` | personal signing settings |

## More
Build and run: [BUILD.md](BUILD.md). Disk layout and file formats: [../README.md](../README.md),
[game_analysis.md](game_analysis.md). Rust: [RUST_PORT.md](RUST_PORT.md). Open work: [TODO.md](TODO.md).
