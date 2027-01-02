# Project structure

Crack is a 1986 Amiga game (68000 assembly) that is being ported to HTML/JavaScript and to a portable C core (`port/core`)
that the desktop (macOS, Linux), iOS, web and new Amiga versions run (the Rust port until 2026-12-05 is gone). This file says which files are the Amiga originals, which are converted from them, and where the new code is.

## Overview

| Folder | Content | Edit by hand? |
|---|---|---|
| `amiga/` | **original** Amiga sources (`source/`) and data (`data/`; v2: the disk image `disk/` is on `main` only) | no, reference only |
| `converted/` | **made from** `amiga/`: the game's pictures (`gfx/`) and hardware sprites (`sprites/`) as indexed PNGs, the sources' tables as JSON (`tables/`), stages (`stages/`), enemy paths, music file and intro 2 mask (`bin/`), sound effects and the music as MP3 (`sound/`), screen tables (`data/`) | no, made by `tools/convert/` |
| `custom/` | **edited copies** of `converted/` files, same paths (`gfx/MenuGfx.png`: the menu without "COCONUT-GAME: ON / OFF", v2); the generators take them instead; `make ... ORIGINAL=1` ignores them (`custom/README.md`) | yes |
| `art/` | **v2 artwork** not in the original (hand-editable indexed PNGs, e.g. the menu's stage letters), read by the generators in every build (`art/README.md`) | yes |
| `tools/` | **new**: the data pipeline from the original to the apps' assets: `convert/` (`amiga/` -> `converted/`), `assets/` (-> `build/assets/`), `requirements.txt` (their Python packages) | yes |
| `port/` | **new**: everything to build the apps | yes |
| `build/` | everything that is built, the apps' assets included; can be deleted at any time (`make clean`) | no, not in git |
| `docs/` | documentation, reference screenshots (`docs/screenshots/`) | yes |
| `Makefile`, `README.md`, `CLAUDE.md` | build entry points, overview, working rules | yes |
| `_backup/`, `Kickstarts/`, `.buildtools/` | not in git | see [below](#not-in-git) |

```
tools/
  convert/         amiga/ -> converted/ (pictures, sprites, tables, data copies, sounds, music MP3s; ADF extraction; run by hand)
  assets/          converted/ (+ custom/, + art/) -> build/assets/ (make_*.py, one per component; every build); they read nothing else
  requirements.txt the pinned Python packages of the pipeline, with their hashes (pip_hashes.py writes them)
port/
  web/             the HTML version: page sources
  core/            the C core: screens, flow, renderers, mixer, music (all platforms); core/test: host tests and tools
  host/            shared by the host apps: built-in data (embed.py), hall of fame JSON
  desktop/ ios/    the desktop app (C + SDL2; desktop/flatpak: the Flatpak's manifest, menu entry, metainfo) and the iOS
                   app (Swift + the C bridge ios/CrackCore)
  amiga/           the new Amiga version on the C core
  tools/web/       port/web/ + build/assets/ -> build/web/
  tools/amiga/     build/assets/ -> the Amiga data blocks and build/amiga/crack.adf
  tools/compare/   pixel comparison C core vs HTML pages
  scripts/         build scripts, called by the Makefile (appimage.sh / flatpak.sh: the Linux AppImage / Flatpak, called by the GitHub workflow)
build/
  assets/          graphics, sound and tables of all apps, by component (from converted/ + custom/)
  original/assets/ the same for the original version (converted/ only, make ... ORIGINAL=1)
  web/             pages and their assets, ready to serve or publish
  macos/ linux/ windows/   desktop app (built on that system)
  ios/             simulator/ and device/ Crack.app
  previews/        pictures made by the converters, for viewing
  work/            temporary files: C objects (cobj), test tools (ctools), Xcode, hashes
```

## How the parts connect

```
ORIGINAL (amiga/)     tools/convert/ (make converted, by hand)   CONVERTED (converted/, in git)   tools/assets/ (every build)   APP ASSETS (build/, not in git) -> port/

data/Gfx ──────────── make_gfx.py ──────────────► gfx/*.png (indexed) ─────┐
source/game.s, Sprites.i ── slice_sprites.py ───► sprites/*.png (viewing)  │
source/*.s, maske ─── extract_tables.py ────────► tables/*.json, bin/ ─────┤
source/game.s + data ─ render_*.py ─────────────► data/ (screen tables) ───┼─ make_*.py ─► build/assets ─┬─► web/ HTML pages (copied to build/web)
data/Stages, Datas/Bahn, Sound/Music ─ copy_data.py ─► stages/, bin/ ──────┤                             ├─► web/app (WebAssembly; loads the C form from build/web/assets)
data/Sound/SoundFX ── cut_sounds.py ────────────► sound/*.wav ─────────────┤                             ├─► desktop/, ios/ (embedded, host/embed.py)
data/Sound/Music ──── encode_music.py ──────────► sound/*.mp3 ─────────────┘                             └─► amiga/ (Amiga-format blocks, tools/amiga/)
```

The original is the data in `amiga/data` (the 1995 folder) and the sources in `amiga/source` (René 2026-12-06:
"from the data and where needed from the source"); what the folder lacks or has in another version was reconstructed
from the disk image and added to `amiga/data` (see "Recovered files"). `make converted` (`port/scripts/converted.sh`)
makes `converted/` from it, by hand, and checks that the pictures, copies and sounds give back the original data; the
asset generators read `converted/` only (since 2026-12-08, René: "I later want the generators to work from converted
only"), so `converted/` is the editable source of the apps' data.

Edits never go into `converted/` (René 2026-12-07, "option A"). An edited copy goes to `custom/` with the same path, and
the generators take it instead (`src()` in `tools/assets/assetlib.py`, rules in `custom/README.md`, checked before
every asset build). The default build and the released apps are this version: `converted/` plus `custom/`. The
original version (`make build ORIGINAL=1`) uses `converted/` only and writes its assets to `build/original/assets`;
`make check-assets` checks them against `tools/assets/original.sha256`.

```
converted/ ─┬─────────────► tools/assets ─► build/assets ──────────► the apps (default)
custom/ ────┘ (preferred)
converted/ only (ORIGINAL=1) ► tools/assets ─► build/original/assets ─► the apps (original version)
```

The assets are not in git (since 2026-12-09, René: "do it as proposed"): every build makes them from `converted/` and
`custom/`, which needs only the pinned Python packages. Each component has two forms, made by the same generator: the
HTML form (`data/*.json`, `img/*.png`, `sound/*.wav|mp3`, listed in `manifest.json`) for the HTML pages, and the C
form (one `bin/<component>.bin` per screen plus the stage files, `Bahn.raw`, `enemy.bin`, the effect WAVs and
`music.bin`) for the C core. The web build copies it, the desktop and iOS apps embed it at compile time, the Amiga
build packs it; each of these builds brings the assets up to date first (`port/scripts/web.sh --assets`).

## 1. Original files

### Sources
| Path | Content | Date |
|---|---|---|
| `amiga/source/game.s` | main game, menu, hall of fame, coconut game | 1995 |
| `amiga/source/intro1.S` | intro 1 (the publisher's logo; not ported on v2) | 1995 |
| `amiga/source/intro2.S` | intro 2 (Herby carves the logo) | 1995 |
| `amiga/source/constr.s`, `amiga/source/iff.s` | level editor "Construction", IFF loader | 1995, 1994 |
| `amiga/source/makefile` | Amiga makefile | 1995 |
| `amiga/source/Sprites.i` | enemy sprite data. **Recovered**: the include file was missing and was taken from `game.S` on an old disk | 1988 data, file new |
| `amiga/source/coconut_game/` | earlier stand-alone coconut game: source and raw data | 1988, 1994 |
| `amiga/source/include/` | include files for the assembler | 1994-95 |
| `amiga/source/boot_block.S`, `amiga/source/linel2.S` | boot block, logo helper | old |

Apart from the recovered and new files below, these files are unchanged since the project's first commits. `game.s` is the 1995 state with some
debug leftovers; the shipped disk may differ.

### Recovered files, to recreate an Amiga version
Everything the sources include or load is now in `amiga/`:

| File | Needed by | Where it comes from |
|---|---|---|
| `source/Sprites.i` | `game.s` | `game.S` on an old disk (`_backup/disk1`) |
| `source/back2` | `constr.s` | `_backup/disk12`; byte-identical inside the editor code on `Crack.adf` |
| `source/maske` | `intro2.S` | `_backup/loose_files`; its 360 bytes are identical in the intro 2 code on `Crack.adf` |
| `source/include/graphics/gfx.i` | `iff.s`, `constr.s` | **new**: a small replacement for the Amiga developer kit file |
| `data/Sound/Music`, `Intro2_Song` | `game.s`, `intro2.S` | `Crack.adf` |
| `data/Sound/CCNFx` | `game.s` | `Crack.adf` (IFF sample). The 1995 file had only zeros |
| `data/Datas/Hiscore` | `game.s` | new: the 100 scores of `Crack.adf`, all names ` CRACK  ` (the same list as in the port) |
| `data/Stages/Stage_A` | `game.s` | `Crack.adf`. The 1995 file had other bricks in level 1; it is the same as `Stage_H` |
| `data/Stages/Stage_N`, `_O` | `game.s` | `Crack.adf` |
| `data/Gfx/Rahmen` | the asset pipeline (`render_game.py`) | `Crack.adf`, packed as on the disk (2026-12-06, named `Rahmen.shipped` until 2026-12-12): the game frame of the released game. The folder's 1995 version is now `data/Gfx/Rahmen.1995` (unpacked, own palette with other colour numbers, drops drawn in), kept as part of the original tree, read by no tool |

- The background pictures `game.s` loads are not in v2 (licence, `art/README.md`).
- `boot_block.S` is identical to `_backup/disk1/boot.S`. It starts the parts from fixed disk blocks, the same ones as on
  `Crack.adf`. The boot block on that disk was changed by the crackers.
- The 1995 sources load their data as **files** (DOS version), so they need an AmigaDOS disk, not this boot block.
  Their music calls are switched off: loading is commented out in `intro2.S` (`SongFlag` = 0) and `game.s`.
- Not assembled yet: so far it is only checked that all files exist.

### Data
| Path | Content |
|---|---|
| `amiga/data/Gfx/` | graphics as the game loads them: planar Amiga bitmaps, mostly crunched |
| `amiga/data/Sound/SoundFX` | sound effects, one bank of 8 bit samples |
| `amiga/data/Sound/Music`, `Intro2_Song` | music with its 68000 player (both the same file, loaded at $20000). **Recovered** from the disk |
| `amiga/data/Sound/Intro2_Song.1995` | the `Intro2_Song` of the 1995 folder: not usable, no player code (a stale graphics dump) |
| `amiga/data/Sound/CCNFx` | coconut game samples |
| `amiga/data/Stages/Stage_A` ... `_O` | levels, 32 per stage |
| `amiga/data/Datas/Bahn`, `amiga/data/Datas/Hiscore` | paths of the enemies, high scores |

`amiga/data/Gfx/Intro2_Bobs` and `amiga/data/Gfx/HiBobs` are the same file.

### Folder or disk?
Most data exists twice: in these folders (1995) and on the disk image (the released game). The asset pipeline reads
`amiga/data` (`tools/convert/amiga_data.py`, which unpacks the packed files). Compared on 2026-12-06: the folder files
are byte copies of the disk files (packed ones included), except:

| Data | Difference | Used |
|---|---|---|
| `Stage_F`, `Stage_G` | the disk has only filler levels (= `Stage_H`) | folder (the HTML reference; v2 plays A..E, its own F = the start stage `art/stages/stage_start.json`) |
| `Rahmen` (frame) | folder: unpacked with palette, as the 1995 `game.s` loads it, other colour numbers, drops drawn in; disk: packed, the released frame | disk, as `Gfx/Rahmen`; the folder's file kept as `Gfx/Rahmen.1995` (René 2026-12-06 / 12-12) |
| `CCNGfx` (coconut background) | folder: unpacked, as the 1995 `game.s` loads it; disk: packed, the last 2 bytes differ (7 pixels in row 255, bottom right) | folder (René 2026-12-06) |
| `Hiscore` | same scores; the folder file has the names replaced by ` CRACK  `, the disk the original ones | folder (the port shows ` CRACK  ` anyway) |
| `Music`, `CCNFx`, `Stage_A`, `_N`, `_O` | missing or unusable in the folder | recovered from the disk into `amiga/data` |

## 2. Converted files

### The disk image: `build/work/disk`
(On `main`; v2 has neither the disk image nor these tools since 2026-12-25.) `tools/convert/extract_disk.py` extracted every file of `Crack.adf` into `build/work/disk` (not in git; `adf_extract.py`,
then `adf_decode_gfx.py` with `bytekiller.py`): `.raw` = the bytes from the disk, `.dec` = unpacked, `.png` = RGB
previews, `MAP.csv` = which disk blocks each file came from. Nothing of it is kept (`converted/images`, the previews,
was removed 2026-12-08: `converted/gfx` has the pictures as indexed PNGs). The extraction is for comparing the released game with the 1995 folder and for recovering files into
`amiga/data`; nothing else reads the ADF (the asset pipeline and the other converters use `amiga/data` and
`amiga/source` only). A second image, `Crack2.adf`, differed only
in the high scores and was removed.

### Images and tables
| Output | Made from | Tool | Used by the port |
|---|---|---|---|
| `converted/gfx/*.png`, `gfx.json` | `amiga/data/Gfx` (unpacked), palettes from the files, `amiga/source` (`game.s` `ColorMap2`) and `converted/data/frame_data.json` | `make_gfx.py` (`--check`: the PNGs give back the original bitplanes byte for byte) | **yes** (since 2026-12-08): the generators get the original bitplane bytes back from them (`assetlib.py` `gfx_bytes`; `gfx.json` `palette_offset` = where a file holds its palette). Indexed PNGs (colour type 3): pixel = colour number, `PLTE` = the original palette; bob files as sheets (frames side by side, the mask = slot 32 transparent); `HiPic_mask.png` = the hall of fame's list window. The copper colour changes during a frame are not in the pictures. Editable in GrafX2 / Aseprite (indexed): keep the palette slots |
| `converted/sprites/*.png`, `sprites.json` | `amiga/source/game.s`, `amiga/source/Sprites.i` | `slice_sprites.py` (`--check`: the PNGs give back the sprite words) | no, for viewing (the generators take the sprite words from `converted/tables/game.json`). Indexed PNGs, one sheet per sprite set (balls, shot, bomb, bonus, enemy types), pixel = sprite colour 0-3 (0 transparent), `PLTE` = the colours the game gives the sprite (enemies: the shipped colours) |
| `converted/tables/*.json`, `converted/bin/maske.bin` | `amiga/source` (`game.s`, `Sprites.i`, `intro2.S`, `maske`) | `extract_tables.py` | **yes** (since 2026-12-08: the generators read no source any more). One JSON per screen (`game`, `hiscore`, `coconut`, `intro1`, `intro2`) with the tables as in the sources: explosion offsets, falling bonus and enemy sprite words, enemy paths / lists / headers, Herby's animations, colour fades, stars, scroller text and font |
| `converted/stages/Stage_A-O.json` | `amiga/data/Stages` as level JSON (v2, 2026-12-24: `tools/assets/levels.py`, one grid row per line; they give back the same bytes) | `copy_data.py` (`--check`) | **yes** |
| `converted/bin/Bahn.bin`, `Music.bin` | `amiga/data` (`Datas/Bahn`, `Sound/Music`), unchanged | `copy_data.py` (`--check`) | **yes** (since 2026-12-08) |
| `converted/data/frame_index.png`, `frame_data.json` | `amiga/data` (`Gfx/Rahmen`, `Back`, `Stages/Stage_A`), `amiga/source/game.s` | `render_game.py` | **yes** |
| `converted/data/font.bin`, `menu_copper.json` | `amiga/data/Gfx/MenuGfx`, `amiga/source/game.s` | `render_menu.py` | **yes** |
| `converted/data/hi_index.png`, `hiscore_data.jsonc` | `amiga/data` (`Gfx/HiPic`, `Datas/Hiscore`), `amiga/source/game.s` | `render_hiscore.py` | **yes** |
| `build/previews/` (not in git) | the same | `render_menu.py`, `render_hiscore.py`, `ccn_preview.py`, `slice_back.py` | no, for viewing |
| (removed 2026-12-06) `converted/images/old_disks/` | the IFF pictures of the old disks (drafts, earlier versions) as PNG: only on the developer Mac, `_backup/png_export/` (originals in `_backup/disk*`), and in the git history before 2026-12-06 | — | no |

### Sound
| Output | Made from | Tool |
|---|---|---|
| `converted/sound/*.wav` (9 effects) | `amiga/data/Sound/SoundFX`, cut into samples at the `ds.b` sizes of `game.s` (8 bit, 19705 Hz, `Harve` 20864 Hz) | `cut_sounds.py` (`--check`: the WAVs give back `SoundFX`; byte-identical to the former hand-cut WAVs) |
| `converted/sound/music_songA.mp3`, `music_songB.mp3` (music, HTML pages) | `amiga/data/Sound/Music` | `encode_music.py`, only when the music changes (`converted/sound/music.sha256`; every encoding gives another file): `render_music.py` runs the original player in a 68000 emulator (machine68k), ffmpeg encodes. The WAVs in between go to `build/work/audio` |
| `converted/bin/Music.bin` (music, desktop / iOS / web app / Amiga: the C player) | `amiga/data/Sound/Music` (the player + songs, recovered from the disk) | `copy_data.py`, unchanged |

`NussFangen` (the coconut game's catch sound, the last sample of `SoundFX`) is not converted any more: the coconut game is gone from v2.

### `build/assets/`: the files of the apps
Made from `converted/` (and `custom/`) by every build, one generator per component. Not in git (until 2026-12-09 they
were committed as `port/assets`).

| Component | Page source (**new**) | Asset generator |
|---|---|---|
| `intro2` | `port/web/intro2/index.html` | `tools/assets/make_intro2.py` |
| `menu` | `port/web/menu/index.html` | `tools/assets/make_menu.py` |
| `game` | `port/web/game/game_demo.html` | `tools/assets/make_game.py` |
| `hiscore` | `port/web/hiscore/index.html` | `tools/assets/make_hiscore.py` |
| `coconut` | `port/web/coconut/index.html` | `tools/assets/make_coconut.py` |
| `common` | - | shared file (`font.bin`), written by `make_game.py` and `make_menu.py` |

The app icons are not a component: `tools/assets/make_icons.py` (run by `web.sh` with the assets) makes them from
`art/icon.png` into `build/work/icons/` (Linux 256, web favicons, `apple-touch-icon.png`) and the iOS asset catalog
`build/work/ios/Assets.xcassets` (`art/README.md`). The macOS About window's `About.plist` is no component either:
`tools/assets/make_mac_credits.py`, run by `macos_app.sh`.

- In each component: `data/` (JSON tables), `img/` (PNGs holding colour **numbers** instead of colours, so they look dark),
  `sound/`, `bin/`, for the game `stages/`, and `manifest.json` (the files the page loads).
- `port/web/game/cycle_demo.html` is an old experiment; the web build copies it unchanged.
- `build/web/coconut/coconut_standalone.html` is the coconut game as one file, made by the web build.

## 3. New sources

### C core (`port/core`) and the new Amiga version (`port/amiga`)
| Path | Content |
|---|---|
| `port/desktop/main.c` | the desktop app (C + SDL2, 2026-12-05): window, picture, input, sound, hall of fame file |
| `port/host/` | shared by the host apps: `embed.py` writes the data into `build/work/cobj/assets.c` (ids in `assets_embed.h`), `flow_data.c` (the flow's data with lengths), `hiscore_json.c`, `settings_json.c` (v2) |
| `port/ios/CrackCore/` | the iOS app's C interface (`crack.h`, `crack.c`, `module.modulemap`: Swift `import CrackCore`) |
| `port/core/cg_game.c/.h` | the game screen logic (all platforms) |
| `port/core/cg_flow.c/.h`, `cg_mixer.c/.h` | screen flow and sound output (desktop, iOS, web) |
| `port/core/cg_render.c/.h` | software renderer of the game screen (desktop, iOS, web) |
| `port/core/cg_intro2`, `cg_menu`, `cg_hiscore` (`main` also `cg_intro1`, `cg_coconut`; v2 has neither) | the other screens (logic, all platforms) and their software renderers (`*_render.c`) |
| `build/assets/<screen>/bin/<screen>.bin` | the screens' data for the C renderers (the generators, "CGFX" container; not in git) |
| `port/core/cg_music.c/.h` | the music player (all platforms) |
| `port/core/test/` | host tests (`flow_test.c`, `ios_bridge_test.c`: `make test`), headless PNG dumps (`headless.c`), the web test's reference (`flow_trace.c`), comparisons: 68000 vs Mac build, music against the original, benchmarks; built by `port/scripts/ctool.sh` |
| `port/amiga/` | the Amiga program (see `docs/C_CORE.md`); `music_irq.s` = the music's level 4 handler |
| `build/assets/game/bin/gfx.bin` | the game screen's graphics for `cg_render.c` (`make_game.py`; not in git) |

### iOS
| Path | Content |
|---|---|
| `port/ios/Crack/GameView.swift` | picture, 50 Hz clock, touch, thumb pad, keyboard, stage picker |
| `port/ios/Crack/NameKeyboard.swift` | v2: the hall of fame name entry's own on-screen keyboard (labels in the menu font, `crack_font_text`) |
| `port/ios/Crack/CoconutPad.swift` | buttons of the coconut game |
| `port/ios/Crack/GameAudio.swift`, `CrackApp.swift` | sound output, app start |
| `port/ios/project.yml` | Xcode project as text; `Crack.xcodeproj` is generated from it |
| `port/ios/Signing.xcconfig`, `Local.xcconfig.example` | signing; personal values go into `Local.xcconfig` (not in git) |

### HTML/JavaScript, tools and build
| Path | Content |
|---|---|
| `port/web/` | the HTML version of the game: one page source per screen, `index.html` chains them |
| `tools/convert/`, `tools/assets/` | the data pipeline: converters and asset generators (`assetlib.py` = shared helper) |
| `port/tools/web/`, `port/tools/amiga/`, `port/tools/compare/` | build and test tools of the ports: web build, Amiga data and disk, pixel comparison |
| `Makefile`, `port/scripts/` | build commands (`make help`); `version.sh` = the build version from git (tags `vX.Y.Z`); `release.sh` = `make release` (a release from the Mac: build, checks, signed DMG, iOS to TestFlight, draft GitHub release, tag) |
| `.github/workflows/build.yml`, `pages.yml` | GitHub workflows: build and test (macOS on manual runs / cache pushes, Linux on PRs); a version tag adds the Linux downloads to the draft release of `make release` and publishes it; `pages.yml` publishes the web app and `privacy.html` on GitHub Pages |
| `docs/`, `CLAUDE.md` (index of the docs + rules), `README.md` | documentation |

### Which original became which new code?
| Amiga | HTML (`port/web`) | C core |
|---|---|---|
| `intro2.S` | `intro2/index.html` | `port/core/cg_intro2.c` |
| `game.s`: menu | `menu/index.html` | `port/core/cg_menu.c` |
| `game.s`: game | `game/game_demo.html` | `port/core/cg_game.c` |
| `game.s`: hall of fame | `hiscore/index.html` | `port/core/cg_hiscore.c` |
| `game.s`: coconut game (`CCNut`, `CCNInt`) | `coconut/index.html` | `port/core/cg_coconut.c` |
| `game.s`: enemies (`DoLoch`) | `game/game_demo.html` | `port/core/cg_game.c` |
| `constr.s` (level editor) | not ported | not ported |

The HTML version was made first from the assembly source and is the reference; the C core follows it function by function
(via the former Rust port, checked frame by frame at each step).

## Where do I change ...?
| I want to change | File | Then |
|---|---|---|
| game behaviour | `port/web/game/game_demo.html` **and** `port/core/cg_game.c` (all apps) | `make web-build`, compare (`port/tools/compare/README.md`), Amiga: `port/scripts/amiga.sh` |
| touch control, iOS layout | `port/ios/Crack/*.swift` | `make ios-run DEVICE=1` |
| desktop window, keys | `port/desktop/main.c` | `make desktop-run` |
| an image, sound or table (an improved version) | a copy in `custom/` (same path as in `converted/`, `custom/README.md`) | `make web-build`, then rebuild the apps; `ORIGINAL=1` builds without it |
| how an image, sound or table is made | its generator (`tools/assets/`) or converter (`tools/convert/`) | `make web-build`, then rebuild the apps |
| level data | the stage files are originals; patch them in `tools/assets/make_game.py` | `make web-build`, then rebuild the apps |

## Not in git
| Path | Content |
|---|---|
| `_backup/` | contents of the old disks and loose files. **Never delete anything here** |
| `Kickstarts/` | Amiga ROMs (copyrighted) |
| `.buildtools/` | XcodeGen, SDL2, wasi-sdk, Python environment (`make setup`) |
| `build/`, `port/ios/Crack.xcodeproj` | build output (`make clean` removes it) |
| `port/ios/Local.xcconfig` | personal signing settings |

## More
Build and run: [BUILD.md](BUILD.md). Disk layout and file formats: [ORIGINAL_DISK.md](ORIGINAL_DISK.md),
[game_analysis.md](game_analysis.md). C core: [C_CORE.md](C_CORE.md).

## Runtime asset pipeline (moved from CLAUDE.md, 2026-12-30)
`amiga/data` + `amiga/source` → `make converted` (by hand; `tools/convert/`) → **`converted/`** (in git, never edited):
`gfx/*.png` indexed PNG (pixel = colour number, PLTE = original palette, bob sheets slot 32 = transparent) +
`gfx.json` (offsets, `palette_editable`), `tables/*.json` (source tables), `stages/Stage_A-O.json` (level JSON, `tools/assets/levels.py`; also
`art/demo_level.json`, `tools/assets/test_levels/*.json`), `bin/` (Bahn, Music,
maske), `sound/*.wav` + `music_song{A,B}.mp3`, `data/` (frame / menu / hall-of-fame tables and index PNGs).
`custom/<same path>` overrides a converted file (checked: size, mode, editable palette slots). `art/`: v2 artwork, new
(`menu_stone.png`, `menu_font.png` + `.json`: the v2 menu draws its texts at run time) or v2 reworks the HTML reference does not use (`game_frame.png`, `game_lives.png`; `game_pic1..12.png` = the v2 backgrounds, public-domain plates in sepia with their own palettes, made by `tools/convert/make_backgrounds.py`; never bring the original game's background pictures to v2: licence),
hand-edited, read by the generators (`art/README.md`).
→ `tools/assets/make_*.py` (every build, hash-stamped) → **`build/assets/<screen>/`** (not in git): HTML form
(`data/*.json`, `img/*.png`, `sound/*`, `manifest.json`) and C form (`bin/<screen>.bin` = "CGFX" container of sections,
stage files, `Bahn.raw`, `enemy.bin`, effect WAVs, `music.bin`).
Consumers: web — `build_web.py` copies, the WASM app loads the C form at run time; desktop / iOS — `embed.py` compiles
the C form into the binary; Amiga — `port/tools/amiga/make_gamedata.py` converts to planar Amiga blocks, LZ-packed on
the ADF (`disk.h` layout), loaded per screen by `hw.c` (`load_block` / `load_packed`).
`ORIGINAL=1` builds from `converted/` only into `build/original/assets`; `make check-assets` checks it against
`tools/assets/original.sha256`.

## Architecture: core vs. platform (moved from CLAUDE.md, 2026-12-30)
| Layer | Path | Notes |
|---|---|---|
| Portable C core (C99, no libc, no platform calls) | `port/core/cg_*.c/.h` | logic per screen: `cg_game` (game), `cg_intro2`, `cg_menu`, `cg_info` (v2: the menu's pages ABOUT / HOW TO PLAY), `cg_hiscore` (v2: no coconut game, no intro 1; `main` keeps `cg_coconut`, `cg_intro1`); `cg_flow` (screen sequence), `cg_mixer` (Paula-like 4-channel mix), `cg_music` (C port of the original 68000 music player); software renderers `cg_*render.c` → 320×200/256 `0x00RRGGBB` (game: `cg_render.c`); `cg_crt` (v2: CRT colour curve, gamma 2.8 → 2.2; desktop, web and the iOS bridge pass each displayed frame through it, the renderers and test frames stay raw); `cg_data` (v2, code review L20: the data's counts, offsets and image numbers checked against their section's length once at load: `cg_flow_init` on the hosts, each screen's block load on the Amiga) |
| Host glue (desktop, iOS, tests) | `port/host/` | `embed.py` compiles the assets into `assets.c` (ids in `assets_embed.h`), `flow_data.c` (`CgFlowData` with lengths), `hiscore_json.c`, `settings_json.c` (menu settings) |
| Desktop | `port/desktop/main.c` | C + SDL2 (built from source into `.buildtools/`, static); steps `cg_flow` on a 20 ms timer, no vsync; macOS: universal (arm64 + x86_64, macOS 11+), release = `Crack.app` in a DMG, signed + notarized by `make release` on the Mac (`port/scripts/macos_app.sh`, `make macos-app`; bundle id `ing.straub.crack`); Linux release = AppImage and Flatpak (`port/scripts/appimage.sh`, `flatpak.sh` + `port/desktop/flatpak/`, CI only; no Windows version) |
| iOS | `port/ios/` | Swift app over the C bridge `port/ios/CrackCore` (`crack.h`); project from `project.yml` (XcodeGen) |
| Web | `port/web/app/crack.c` + `index.html` | WebAssembly via **wasi-sdk** (clang + wasm-ld, `-nostdlib -mbulk-memory`), JS host loads the C-form assets from `build/web/assets` |
| Amiga (bare metal) | `port/amiga/` (`game/*.c`, `start.s`, `runtime.s`, `music_irq.s`, `link.ld`) | C core compiled with vbcc for 68000, own boot block + trackloader, takes over the machine (no OS); draws with copper / blitter / sprites itself (`game.c`), not with `cg_render.c` |
| Tests | `port/core/test/` | `flow_test.c`, `ios_bridge_test.c` (`make test`), `headless.c` (PNG dumps, scripted input), `emu_compare.py` (68000 vs host build) |

Rule: logic changes go into the core (and, on `main`, the HTML reference first, then `cg_game.c`); visual changes into
`cg_*render.c` **and** the Amiga drawing code (`port/amiga/game/*.c`), which are separate implementations.

## Build & run, the long form (moved from CLAUDE.md, 2026-12-30)
- Scheme: `<app>-build` / `<app>-run` for `desktop`, `web`, `amiga`, `ios` (run = build + start, same options).
- Once: `make setup` (Xcode check, Python venv from `tools/requirements.txt`, SDL2, wasi-sdk 34, vasm/vlink/vbcc,
  XcodeGen, iOS simulator — all pinned into `.buildtools/`).
- `make build` (web + desktop + Amiga + iOS sim) · `make test` · `make check-assets` · `make clean` · `make lint` (static checks, not in CI).
- Amiga: `make amiga-build` → `build/amiga/crack.adf` (vbcc `-c99 -cpu=68000 -O=1`, vasm, vlink `-brawbin1` with
  `port/amiga/link.ld`: code + data + BSS one piece from $1000 (code + data ≤ $24000: the program's room on the disk), then the track
  buffers, then each screen's regions of `memmap.h` placed at link time from `__arena` up to `LOAD_TOP` $7FF00
  (`make_memmap.py` → `build/work/amiga/link.ld`; `check_memmap.py` checks, prints the free bytes per screen). Run in vAmiga:
  A500, Kickstart 1.3, 512 KB chip, PAL — `make amiga-run` (`amiga_run.sh`: writes the workspace
  `build/amiga/crack.vamiga`, quits a running vAmiga, opens it; `ADF=`, `KICK=`, `THREEBALL=1`).
- Desktop: `make desktop-run START=menu|game|demo|hiscore|hiscore-demo` (→ `build/macos/crack`);
  `STAGE=A LEVEL=n DIFF=normal` the level to start, `REC=1` records the play (`docs/LEVELS.md`).
- Web: `make web-run` (serve `build/web` on :8000, opens the app `/app/`; `START=menu|game|...` as desktop, `PAGE=flow|game|...`
  opens an HTML reference page instead), `make web-build`.
- iOS: `make ios-build`, `make ios-run START=demo` (simulator); with `DEVICE=1` or `DEVICE="name"` the signed device
  build (needs `port/ios/Local.xcconfig`).
- Original version without `custom/`: any target with `ORIGINAL=1`.
- Headless: `port/scripts/ctool.sh headless --run --seed 7 --script catch --frames 100,300 --out /tmp/c`.
- Bonus test row: `CRACK_TEST_BONUS=all` (or `"col:type,..."`) — export it for every command of the run (each build
  re-makes the assets and drops it otherwise). `CRACK_TEST_LEVEL=n`: Stage A level n played as level 1 (the same way;
  not with `CRACK_TEST_BONUS`); `CRACK_TEST_LEVEL=<name>`: the test level `tools/assets/test_levels/<name>.json` (e.g. `laser`).
