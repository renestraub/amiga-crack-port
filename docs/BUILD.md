# Building and running Crack

There are three versions of the game for today's machines, all built from this repository. They run the same C core
(`port/core`: the screens, the flow, the renderers, the mixer with the music player; the new Amiga version runs it too):

| Version | Code | Runs on |
|---|---|---|
| Desktop app | `port/desktop/` (C + SDL2) | macOS, Linux (Windows not yet) |
| iOS app | `port/ios/` (Swift) + the C core through `port/ios/CrackCore/crack.h` | iPhone/iPad, simulator |
| HTML version | `port/web/` (page sources) + the assets (`build/assets`, made from `converted/`) | any browser |

No Rust and no Homebrew are needed (the Rust port was removed on 2026-12-05).

All commands are run from the project root. The `Makefile` lists the entry points. The real work is in `port/scripts/`,
which the GitHub workflow `.github/workflows/build.yml` calls as well (macOS runner: `make setup`, `make build`,
`make test`, `make check-assets` on pushes to `main`, pull requests and by hand; the results — Amiga disk, web build,
macOS desktop app — can be downloaded from the run's page for 14 days).

## 1. Install (once)

### macOS (desktop app + iOS)
You need:
- An Apple Silicon Mac. Simulator builds are arm64 only.
- About 25 GB of free disk space: Xcode is about 10 GB, and one iOS simulator is about 8 GB.
- **Xcode**, from the App Store or developer.apple.com. Start it once, or run
  `sudo xcodebuild -runFirstLaunch`, to accept the license.

Then run:
```sh
make setup
```
`make setup` installs only what is missing and can be run again at any time. It:
- checks that Xcode is selected and set up;
- builds **SDL2** from its pinned source release into `.buildtools/` (for the desktop app, `port/scripts/sdl.sh`);
- downloads **wasi-sdk** 34 (clang + wasm-ld for the web version on WebAssembly, pinned, checksum-verified, about
  180 MB) into `.buildtools/` (`port/scripts/wasi.sh`; on Linux run it by hand);
- builds the **Amiga tools** vasm 2.0f, vlink 0.17a and vbcc 0.9i from pinned, checksum-verified sources into
  `.buildtools/` (`port/scripts/amiga_tools.sh`, a few seconds; links in `.buildtools/amiga/`);
- builds the **vAmiga core** (pinned source, with a pinned CMake) and `vbench` for the Amiga frame bench into
  `.buildtools/vamiga-<commit>/` (`port/scripts/vamiga.sh`, a few minutes once; not in CI);
- creates the **Python environment** `.buildtools/venv` with the pinned packages of `tools/requirements.txt`;
- downloads **XcodeGen** (a pinned version, checksum-verified) into `.buildtools/`. Homebrew is not needed;
- downloads the **iOS simulator** if none is installed (about 8 GB; this takes a while);
- generates the Xcode project `port/ios/Crack.xcodeproj`.

### Linux (desktop app only; Windows: not yet)
- `cc`, `make`, `python3` and the development headers SDL needs, e.g. `sudo apt install build-essential
  libasound2-dev libpulse-dev libx11-dev libxext-dev libwayland-dev libxkbcommon-dev` (Debian/Ubuntu).
- `make setup` is macOS only. On Linux, `make desktop` builds SDL2 on its first run.

### HTML version (optional)
- Python 3. That is enough to serve the pages.
- To make the assets, the generators also need `numpy` and `pillow` (and `machine68k` for `make converted`).
  `make setup` (or the first build) puts them into `.buildtools/venv` (`tools/requirements.txt`); nothing is
  installed system-wide.
- `make converted` renders and encodes the music MP3s again only when the music changes
  (`converted/sound/music.sha256`). That also needs `ffmpeg` (`brew install ffmpeg`).

## 2. Build and run

`make help` (or just `make`) lists all targets and their options.
`make build` builds everything without running it: web pages (with the WebAssembly app), desktop app, Amiga disk
(`build/amiga/crack.adf`, also alone: `make amiga`) and iOS simulator app. A fresh clone builds with
`make setup && make build && make test && make check-assets` (checked 2026-12-05, about a minute plus the
downloads; nothing to install by hand except Xcode).
The signed app for a device is built by `make ios-device` only.
`make check-tools` reports which tools are present or missing and how to get them; it installs nothing.
`make clean` removes all build output, the assets in `build/assets` included; the next build starts from scratch. It
keeps the tools in `.buildtools/` and `port/ios/Local.xcconfig`.

### Desktop app
```sh
make desktop                # build -> build/macos (build/linux), start
make desktop START=menu     # skip the intros
```
or with options:
```sh
port/scripts/desktop.sh --run --start menu --stage A --level 1
build/macos/crack --help
```
The desktop app is C (`port/desktop/main.c`) on SDL2 around the C core, with the data built in. SDL2 2.32.10 is
built from its source release into `.buildtools/sdl2-2.32.10` (static library, checksum-pinned, `port/scripts/sdl.sh`)
on the first `make desktop` or by `make setup`; it needs only `cc` and `make`, no Homebrew. On macOS the program
links only system frameworks. (SDL2, not SDL3: SDL3 builds only with CMake.) Linux needs the X11/Wayland and ALSA/
PulseAudio development headers for the SDL build; Windows is not done yet.
Options:
- `--start intro1|intro2|menu|game|demo|hiscore|coconut` (default `intro1`)
- `--stage A..O`, `--level 1..32`, `--seed N`
- `--cheat`, `--mute`
- `--resethi` (back to the original hall of fame)

`build/macos/crack --help` lists all options and keys; `--mute` runs without sound.

### iOS app in the simulator
```sh
make ios-run                      # build, start the simulator, launch Crack (intro 1)
make ios-run START=demo           # skip the intros: intro2 | menu | game | demo | hiscore | coconut
make ios-run SIM="iPhone 17"      # another device (list: xcrun simctl list devices available)
```
- The simulator window opens in **DeviceHub** (Xcode 27; older Xcode versions have the Simulator app).
- A mouse click is a tap, and dragging moves the finger. The Mac keyboard also works: Esc, Space, letters.
- Touch: in the game, the paddle moves with the finger's movement. On the iPhone, put the finger on the framed pad
  over the score panel: it is bright while the ball is not in play (waiting on the paddle at the start, after a lost life, at the next
  level) and while paused, faint while the ball is in play. The paddle moves 1.6
  times as far as the finger. Swipes above or beside the pad work too, but touches that start in the bottom 60 points
  are ignored, because swipes there can open the app switcher. The iPad has no pad: the finger can be anywhere (1:1).
  The page that adds the coconut game's bonus to the score has no pad either (picture centred).
  In the menu, the finger points at the entries. A short tap is a click: it launches the ball, fires the laser
  and picks menu entries. In the hall of fame, swipe up and down on the list to scroll it.
- Coconut game (every 3rd level change; for tests: tap the title bar "CRACK CRACK CRACK" in the menu): hold ◀ or ▶ to walk, tap the arrow up to jump (also while walking). ◀ and ▶ are wide and apart (the
  gap on the picture's left edge) so two fingers can rest on them: the one pressed last decides. ✕ leaves it.
- Stage: tap the STAGE column in the menu to pick A to O.
- New high score: the on-screen keyboard opens for the name; Return ends it. A tap brings a closed keyboard back.
- On-screen buttons: ✕ = Esc, in the game, the coconut game and the hall of fame; pause / resume, in the game and
  the coconut game. Always in the top right corner: ✕ in the corner, pause left of it. In a new-high-score entry the
  ✕ is dimmed (and does nothing) until the name is done and the list shows (`crack_esc_enabled`).
- The game pauses by itself when the app is left or interrupted (app switcher, call, lock). A tap or the button resumes.
- Sound follows the silent switch, like most games. In the simulator it plays through the Mac's output.

Build only, without starting anything (no Apple account or signing needed):
```sh
make ios-sim
```
The app is written to `build/ios/simulator/Crack.app`.

To work in Xcode:
```sh
make ios-project
open port/ios/Crack.xcodeproj
```
In Xcode, pick a simulator and press Cmd+R. The C core is part of the project; its "Built-in data" step brings
`build/assets` up to date and writes the data (`build/work/ios/assets.c`).
Change the project in `port/ios/project.yml`, then run `make ios-project` again. Never edit the generated
`port/ios/Crack.xcodeproj`; it is git-ignored and gets overwritten.

### iOS app on your iPhone/iPad
One-time setup:
1. **Apple ID in Xcode**: Xcode → Settings → Apple Accounts → sign in. A free Apple ID is enough. Xcode then
   shows a "Personal Team".
2. **Signing certificate**: in the same pane, click "Manage Certificates…", then "+" → "Apple Development".
3. **Team ID and app ID**: copy `port/ios/Local.xcconfig.example` to `port/ios/Local.xcconfig`, which is git-ignored, and
   fill it in.
   - `DEVELOPMENT_TEAM` is the OU field printed by:
     `security find-certificate -c "Apple Development" -p | openssl x509 -noout -subject`
   - `PRODUCT_BUNDLE_IDENTIFIER` is a unique app ID, for example `ch.yourname.crack`.
4. **Connect the phone by USB**, unlock it and tap "Trust this computer".
5. **Developer Mode** on the phone: Settings → Privacy & Security → Developer Mode, then restart. The switch
   appears only after the Mac has seen the phone.

Then:
```sh
make ios-device                   # build signed, install and launch on the connected phone
make ios-device START=demo        # with a launch argument, as for ios-run
make ios-device DEVICE="iPad (4)" # a given device (list: xcrun devicectl list devices)
```
- **Free Apple ID, first start:** the phone refuses to open the app until you allow it. Go to Settings → General →
  VPN & Device Management → your Apple ID → Trust.
- **7-day limit:** with a free Apple ID the app stops after 7 days. Run `make ios-device` again to renew it.
- **Wi-Fi:** after the first USB connection, the phone also works over Wi-Fi while it is on the same network.

### HTML version
```sh
make web                 # make the changed assets, build, serve build/web/ on http://localhost:8000/, open the app
                         # (/app/: the C core in WebAssembly, like the desktop and iOS apps)
make web START=menu      # the app from a screen (also intro2, game, demo, hiscore, coconut: as for desktop / iOS)
make web PAGE=flow       # a page of the HTML reference instead (flow = the full flow; game, intro1, intro2, menu,
                         # hiscore, coconut)
make web PORT=8080       # another port
make web-build           # only make the changed assets and build build/web
make web-rebuild         # the same with all assets
make assets              # only make the changed assets (build/assets)
```
`make web` keeps running as the web server; stop it with Ctrl+C. If a server is already running on the port,
`make web` only opens the browser.

`build/web` holds the finished HTML version (pages and assets) and can be copied to a web server as it is. Building it
needs only Python. The assets (`build/assets`) are not in git. Every build makes them from `converted/` and
`custom/`. A screen's assets are made again when they are missing or when one of their sources changed: the
generator `tools/assets/make_*.py`, `assetlib.py`, or the data files (needs numpy and pillow, pinned in
`tools/requirements.txt`). The script `port/scripts/web.sh` stores a hash of these sources in `build/work/assets/`.
The desktop, iOS, Amiga and test builds run it too (`web.sh --assets`), so each one starts from current assets.

The game page takes URL parameters, e.g. http://localhost:8000/game/game_demo.html?stage=A&level=1&seed=7 (all
parameters: `docs/PROJECT_STATE.md`). The pages need http; `file://` does not work.

Bonus test row in Stage A level 1: `CRACK_TEST_BONUS=all make web-build` (back to the original: `make web-build`).
The desktop and iOS apps embed the assets, so rebuild them afterwards (`make desktop`, `make ios-sim`).

### Edited graphics (`custom/`) and the original version
`converted/` is the faithful conversion and is never edited. To change a picture, table or sound, copy it to `custom/`
with the same path (`converted/gfx/MenuGfx.png` -> `custom/gfx/MenuGfx.png`) and edit the copy. `make web-build` /
`make build` then use the copy. Commit the copy. The rules are in
`custom/README.md`:
- the same size and image mode;
- colour numbers 0-31;
- the palette changes only in the slots of `palette_editable` in `converted/gfx/gfx.json`;
- some pictures must be edited in another file.

Every asset build checks the copies and stops with a message that names the problem.

```sh
make build ORIGINAL=1        # the original version: converted/ only, custom/ ignored (also web, web-build,
make web ORIGINAL=1          #   desktop, amiga, ios-sim, ios-run, ios-device)
```
The original version's assets go to `build/original/assets`. The apps go to the usual places and replace the
normal build until you build again without `ORIGINAL`.

`make check-assets` (also in the GitHub workflow) makes both versions from scratch:
- the original version must match `tools/assets/original.sha256`: the hash of every file, and of a PNG its pixels.
  After an intended change of the original, rewrite that file with
  `port/scripts/check_assets.sh --update-original` and commit it;
- the default version (with `custom/`) must build.

### Branches
| Branch | What |
|---|---|
| `main` | the faithful version (baseline `v1.0.0`); fixes only |
| `v2` | the improved version (René 2026-12-09), started from `main` after `v1.0.0` |
| `feature/<name>` | one change for the improved version, branched from `v2`, merged back by a pull request (the GitHub workflow builds and tests it first) |

Fixes on `main` are merged into `v2` from time to time (`git switch v2 && git merge main`), never the other way.
The GitHub workflow builds pushes to `main` and `v2`, every pull request and the version tags.

### Versions and releases
All apps carry one version from git (`port/scripts/version.sh`, SemVer; René 2026-12-05). A release is a tag
`vMAJOR.MINOR.PATCH`; the first one is `v0.1.0`.

| Build | Version |
|---|---|
| on the tag `v0.1.0` | `0.1.0` |
| 5 commits after it | `0.1.0+5.gabc1234` (SemVer build metadata) |
| with edited copies in `custom/` that differ from `converted/` | `...custom` appended (`0.1.0+custom`; not with `ORIGINAL=1`) |
| with uncommitted changes | `...dirty` appended |
| before the first tag | `0.0.0+<commits>.g<hash>` |

Where it shows (never on a game screen): desktop `crack --version`, `--help` and the window title; iOS
`CFBundleShortVersionString` = the last release (`0.1.0`), `CFBundleVersion` = the commit count (rises with every
commit, as the App Store requires), via the generated `build/work/ios/Version.xcconfig`; web: the page titles,
`<meta name="version">`, the browser console and `build/web/version.txt`; Amiga: a `$VER: Crack <version>` string in
the boot block of `crack.adf`; the GitHub workflow's download names.

Making a release:
```sh
git tag -a v0.2.0 -m "Crack 0.2.0"
git push origin v0.2.0
```
The GitHub workflow builds and tests the tag and publishes a GitHub release with `crack-0.2.0.adf`,
`crack-0.2.0-web.zip` and `crack-0.2.0-macos.zip`. Releases so far: `v0.1.0`, `v1.0.0` (baseline, 2026-12-09).

The desktop app is not signed or notarized, so macOS 15 blocks its first start ("cannot be opened"); right
click -> Open no longer helps there. Either allow it once in System Settings -> Privacy & Security -> "Open
Anyway" (after the first blocked start), or remove the quarantine flag of the download before starting it:
```sh
xattr -d com.apple.quarantine crack        # in the unpacked crack-X.Y.Z-macos folder
```

## 3. Test
```sh
make test        # the C core's host tests: screens + flow (port/core/test/flow_test.c), the iOS app's C interface
                 # (port/core/test/ios_bridge_test.c, run on the Mac)
make check-assets   # all assets made from scratch; the original version = tools/assets/original.sha256
make converted      # converted/ again from amiga/ (by hand, when the original or a converter changes; checks itself)
port/scripts/ctool.sh headless --run --seed 7 --frames 100,300 --out /tmp/crack   # PNG dumps (port/core/test/headless.c)
```
- Comparing the C core and HTML pixel by pixel: see `port/tools/compare/README.md`.

### Amiga frame bench
The Amiga version must draw each frame in the 112 raster lines below the picture (`CLAUDE.md`, "Amiga frame
budget"). `make amiga-bench` measures it without playing: it builds the bench disk (the paddle steered by the program,
two balls most of the time), runs it in the vAmiga emulator core for 20,000 frames (about 20 s) and prints the
drawing time per frame in raster lines: over all frames and per number of balls, the sections of the drawing, the
whole frame. It needs a Kickstart 1.3 ROM at `Kickstarts/kick13.rom` (copyrighted, git-ignored: bring your own).
```sh
make amiga-bench                    # the current code
make amiga-bench BASE=HEAD          # uncommitted changes vs the last commit, side by side with the difference
make amiga-bench BASE=v2            # any git ref (built in a temporary worktree) or BASE=<file.adf>
make amiga-bench BALL3=1            # with a dummy third ball (drawn only)
make amiga-bench FRAMES=5000 SNAP=1000,2000   # shorter; snapshots build/work/bench/snap<f>.ppm
```
Output in `build/work/bench/` (`-ball3` with `BALL3=1`, the base in `...-base/`): `report.txt`, `summary.txt`
(vbench's own: micro benchmark, slowest frames), `sections.csv` / `frames.csv` (per frame), `worst1..3.ppm`.
The vAmiga core (GPL v3) is a test tool only and never part of the game.
- Screenshot of the running simulator:
  `xcrun simctl io booted screenshot shot.png`

## 4. Where things are
| Path | What |
|---|---|
| `port/core` | The C core: game logic and software renderers of all screens, flow, mixer, music; no platform code |
| `port/core/test` | Host tests and tools (headless PNG dumps, flow trace for the web test) |
| `port/host` | Shared by the host apps: the built-in data (`embed.py`, `assets_embed.h`), the hall of fame as JSON |
| `port/desktop/` | Desktop app: SDL2 front end in C (`main.c`) |
| `port/ios/CrackCore` | C interface for Swift (`crack.h`, `crack.c`; `import CrackCore`) |
| `port/ios/project.yml`, `port/ios/Crack/` | iOS project description and Swift code |
| `port/scripts/` | setup, build and run scripts (called by `make`) |
| `.buildtools/` | Downloaded tools such as XcodeGen and wasi-sdk, SDL2 built from source (git-ignored) |
| `converted/`, `custom/` | The data of all apps in current formats (PNG, JSON, WAV, MP3), made from `amiga/` by `make converted`, and the edited copies |
| `build/assets/` | Graphics, sound and tables of all apps, made from `converted/` + `custom/` by every build (git-ignored) |
| `build/web`, `build/macos` (`linux`, `windows`), `build/ios` | Finished builds (git-ignored) |
| `build/work/` | Temporary files: C objects, test tools, Xcode (git-ignored) |

Saved hall of fame:
- Desktop, macOS: `~/Library/Application Support/Crack/hiscore.json`
- Desktop, Windows: `%APPDATA%\Crack`
- Desktop, Linux: `~/.local/share/crack`
- iOS: the app's Application Support folder

## 5. Troubleshooting
- **"Xcode not selected"**: run `sudo xcode-select -s /Applications/Xcode.app`.
- **"needs its first-launch setup"**: run `sudo xcodebuild -runFirstLaunch`.
- **"XcodeGen missing"**: run `make setup`.
- **No iPhone simulator found**: run `make setup`, which downloads one. Alternatively, use Xcode → Settings → Components.
- **Changing the SDL2 version**: edit `SDL_VERSION` and `SDL_SHA256` in `port/scripts/sdl.sh` (and the path in
  `port/scripts/desktop.sh`), then `make desktop`.
- **Changing the wasi-sdk version**: edit `WASI_VERSION` and the per-platform sha256 in `port/scripts/wasi.sh` and
  `WASI_VERSION` in `port/tools/web/build_web.py` (and the path in `port/scripts/check_tools.sh`), then `make setup`.
- **Changing an Amiga tool version**: edit the version, commit and sha256 in `port/scripts/amiga_tools.sh`, then
  `make setup` and check that `build/amiga/crack.adf` is unchanged. **vbcc checksum mismatch**: www.ibaug.de offers
  only the current vbcc as `vbcc.tar.gz`; a new release needs a new pin.
- **Changing the Python packages**: edit `tools/requirements.txt`, then `make check-assets` (the venv is
  updated automatically).
- **"wasi-sdk missing"** in the web build: run `make setup` (without it the WebAssembly version is skipped).
- **Changing the XcodeGen version**: edit `XCODEGEN_VERSION` and `XCODEGEN_SHA256` in `port/scripts/setup.sh`,
  delete `.buildtools/xcodegen`, then run `make setup`.
- **"no team in port/ios/Local.xcconfig"**: see "iOS app on your iPhone/iPad" above.
- **The signing certificate is not valid** (`security find-identity -v -p codesigning` shows 0 valid identities):
  the intermediate certificate "Apple Worldwide Developer Relations G3" is missing from the keychain.
  - Xcode usually installs it on the first signed build.
  - Otherwise, download https://www.apple.com/certificateauthority/AppleWWDRCAG3.cer and double-click it.
