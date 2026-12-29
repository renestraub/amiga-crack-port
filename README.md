# Crack

**Crack** is a brick-breaker game for the Commodore Amiga, written by René Straub in 68000 assembler between 1986
and 1995. Herby Stone, a stone-age hero, guides the ball through 5 stages of 32 levels each, over hand-painted
backgrounds, with bonuses, enemies, a power tower that runs down while you play, music and a hall of fame.

This repository brings the game back. It holds the original sources and data and runs the game today on:

- **macOS / Linux** as a desktop app (C + SDL2),
- **iPhone and iPad** (Swift),
- **any web browser** (WebAssembly),
- **the Amiga itself**: a new bare-metal version for an A500 with 512 KB, on a bootable disk image.

**[▶ Play in the browser](https://renestraub.github.io/amiga-crack-port/)**: the newest v2, mouse and keyboard (on a
phone or tablet with simple touch controls).

All of them run one portable C core, so the game plays the same everywhere. The core was ported from the original
assembler source, screen by screen; hand-written HTML pages served as the reference for that port.

| | |
|---|---|
| ![Title screen](docs/screenshots/v2/title.png) | ![Main menu](docs/screenshots/v2/menu.png) |
| ![Game, Stage A](docs/screenshots/v2/game.png) | ![Game, a later level](docs/screenshots/v2/game2.png) |
| ![Hall of fame](docs/screenshots/v2/halloffame.png) | |

## Two versions: v1 and v2

| | **v1: the faithful version** | **v2: the improved version** |
|---|---|---|
| Branch | `main` | `v2` (work on `feature/<name>`, merged by pull request) |
| Goal | the game as it was in 1995, behaviour, timings and quirks included | a better game on today's machines, keeping its look and feel |
| State | released as `v1.0.0`; fixes only | in progress; first beta `v2.0.0-beta.1` (2026-12-27) |

**v1** reproduces the original as closely as possible: the 50 Hz frame timing, the ball physics on hardware-sprite
coordinates, the random numbers, the coconut bonus game, and even the original's oddities.

**v2** changes the game where it helps. So far:
- a new ball model: smooth movement in all directions, a fixed speed, the bounce angle set by where the ball hits
  the paddle and how the paddle moves, aiming before the launch, no more endless ball loops;
- shadows for the ball, bricks and paddle; reworked bricks, backgrounds and game frame;
- a reworked magnet bonus; a cleaner menu; the coconut game removed;
- three difficulties (EASY / NORMAL / HARD), a continue after the game over on EASY and NORMAL (the score stays
  frozen), a multi-ball bonus with up to three balls, falling bonuses that show their type.

The ideas and their state are listed in [docs/GAMEPLAY_IMPROVEMENTS.md](docs/GAMEPLAY_IMPROVEMENTS.md).

Downloads (Amiga disk, web build, macOS app, Linux AppImage and Flatpak for x86_64 and arm64) are on the
[GitHub releases page](https://github.com/renestraub/amiga-crack-port/releases): `v1.0.0` (v1, "Latest") and the
v2 betas (marked "Pre-release"). The iPhone / iPad app of v2 is in beta test through Apple's TestFlight.
Linux AppImage: `chmod +x crack-*.AppImage` and start it (without FUSE: add `--appimage-extract-and-run`). Linux
Flatpak: `flatpak install --user crack-*.flatpak` (the runtime comes from Flathub), then
`flatpak run io.github.renestraub.Crack` or the menu entry.

## Repository layout

| Folder | Content |
|---|---|
| `amiga/` | the original: assembler sources (`amiga/source/`, the game in `game.s`), graphics, sounds, stages and music (`amiga/data/`), the shipped disk image |
| `converted/` | the original data converted to today's formats: indexed PNGs, JSON tables, WAVs, MP3s (generated, never edited) |
| `custom/` | edited copies of converted files for v2 (same paths; they replace the converted files) |
| `art/` | new v2 artwork |
| `tools/` | the data pipeline: `convert/` (`amiga/` → `converted/`) and `assets/` (→ the game data each app uses) |
| `port/` | the new code: the C core `core/`, the apps `desktop/`, `ios/`, `web/`, `amiga/`, plus `scripts/` and `tools/` |
| `docs/` | documentation |
| `build/` | all build output (not in git) |

## Getting started

You need an Apple Silicon Mac with **Xcode** (start it once to accept the license). On Linux only the desktop app
builds; see [docs/BUILD.md](docs/BUILD.md).

```sh
make setup     # once: all tools, pinned, into .buildtools/ (SDL2, wasi-sdk, Amiga compiler, Python, iOS simulator)
make build     # build everything: web, desktop, Amiga disk, iOS simulator app
make test      # the C core's tests
make help      # all targets and options
```

Nothing is installed system-wide; `make clean` removes all build output and keeps the tools.

## Running the apps

Every app has two targets: `<app>-build` only builds it, `<app>-run` builds and starts it. The options are the same
for both.

### Desktop
```sh
make desktop-build          # → build/macos/crack
make desktop-run            # build and start
make desktop-run START=menu # skip the intros: intro2 | menu | game | demo | hiscore
```

### Web browser
```sh
make web-build              # → build/web
make web-run                # build, serve on http://localhost:8000/ and open the game (Ctrl+C stops)
make web-run START=game     # start at a given screen, as for the desktop
make web-run PAGE=game      # open a page of the HTML reference instead
```
`build/web` is a complete static site and can be copied to any web server. `make web-pages` also makes
`build/pages`, only the game, as published at https://renestraub.github.io/amiga-crack-port/ by the workflow
`.github/workflows/pages.yml` (every merge into `v2`).

### iPhone / iPad
```sh
make ios-build              # build for the iOS simulator
make ios-run                # build and launch in the simulator
make ios-run START=demo     # start at a given screen
make ios-run DEVICE=1       # build, install and launch on a connected device (or DEVICE="iPad (4)")
```
A device build needs a (free) Apple ID in Xcode and the file `port/ios/Local.xcconfig` with your team and app ID;
the steps are in [docs/BUILD.md](docs/BUILD.md).

### Amiga
```sh
make amiga-build            # → build/amiga/crack.adf
make amiga-run              # build and open it in vAmiga (needs Kickstarts/kick13.rom)
```
Boot the disk on a real Amiga or in an emulator such as [vAmiga](https://dirkwhoffmann.github.io/vAmiga/): an A500
with Kickstart 1.3, 512 KB chip RAM, PAL. `make amiga-run` sets up vAmiga this way by itself. Kickstart ROMs are
copyrighted and not part of this repository: put your own Kickstart 1.3 at `Kickstarts/kick13.rom`.

### The original version of the assets
```sh
make build ORIGINAL=1       # build with the converted original data only (custom/ ignored)
```
This works for every app target (`desktop`, `web`, `amiga`, `ios-run`, ...). Building without `ORIGINAL=1`
brings back the normal version.

## Converting the original data

The original data in `amiga/` is converted once into `converted/`; every build makes each app's game data from there.

```sh
make converted              # amiga/ → converted/ again (only when the original or a converter changes)
make check-assets           # make all game data from scratch and check the original against its known hashes
```

To change a picture, table or sound for v2, copy it from `converted/` to `custom/` with the same path and edit the
copy; the next build uses it. The rules (size, palette slots that may change) are in
[custom/README.md](custom/README.md), and every build checks them.

## More documentation

- [docs/BUILD.md](docs/BUILD.md): building, running and testing in detail, releases
- [docs/PROJECT_STRUCTURE.md](docs/PROJECT_STRUCTURE.md): which files are original, converted or new
- [docs/C_CORE.md](docs/C_CORE.md): the C core and the Amiga version
- [docs/game_analysis.md](docs/game_analysis.md): how the original game works
- [docs/ORIGINAL_DISK.md](docs/ORIGINAL_DISK.md): the original sources, the disk layout and file formats
- [docs/GAMEPLAY_IMPROVEMENTS.md](docs/GAMEPLAY_IMPROVEMENTS.md): v2 ideas and their state
- [HANDOFF.md](HANDOFF.md): current state and next steps

## Credits

The original game (1988, Switzerland), as listed in its own intro:

| | |
|---|---|
| Programming | R. Straub, Ch. Haller, Ch. Weber |
| Graphics | O. Petermann, R. Straub |
| Music | H. Melcher |
| Sound | W. Trumler |
| Concept | R. Straub |
| Levels | Reto Straub, René Straub |
| Starring | Herbie Stone |

The coconut game (`amiga/source/coconut_game/`) is by Christian Haller, with graphics by Orlando; the
"Bob Master Routine" in it is by Christian Haller as well. The 2026 port (C core, desktop,
iOS, web and the new Amiga version) is by René Straub.

The background pictures of v2 are made from plates by Joseph Smit (1836–1929) in H. N. Hutchinson, *Extinct Monsters*
(London 1897), from [Project Gutenberg eBook 42584](https://www.gutenberg.org/ebooks/42584) (public domain); see
[art/README.md](art/README.md). The original game's eight background pictures are not part of this version.

## License

- **The port** (everything outside `amiga/`, `converted/` and `custom/`: the C core, the apps, the tools, the
  scripts, the docs; in `art/` the new v2 pieces `clock_tick.wav`, `menu_font.json`, `hiscore_sky.json`,
  `hiscore_water.json`): [MIT License](LICENSE).
- **The original game** (`amiga/`: the 68000 sources, graphics, sounds, music, stages; and the
  data derived from it in `converted/`, `custom/` and the other v2 pictures in `art/`, which are reworks of or cut from
  the original pictures): © 1988 René Straub and the contributors above. The
  original publisher no longer exists; the game is treated as abandonware and published here for preservation and non-commercial use.
  The MIT License does not apply to it.
- **The background pictures** (`art/game_pic1..12.png`): public domain plates (see Credits).
- Kickstart ROMs are not part of this repository.
