# Building and running Crack

There are three versions of the game for today's machines, all built from this repository. They run the same C core
(`port/core`: the screens, the flow, the renderers, the mixer with the music player; the new Amiga version runs it too):

| Version | Code | Runs on |
|---|---|---|
| Desktop app | `port/desktop/` (C + SDL2) | macOS, Linux (AppImage, Flatpak) |
| iOS app | `port/ios/` (Swift) + the C core through `port/ios/CrackCore/crack.h` | iPhone/iPad, simulator |
| HTML version | `port/web/` (page sources) + the assets (`build/assets`, made from `converted/`) | any browser |

No Rust and no Homebrew are needed (the Rust port was removed on 2026-12-05).

All commands are run from the project root. The `Makefile` lists the entry points. The real work is in `port/scripts/`,
which the GitHub workflow `.github/workflows/build.yml` calls as well (macOS runner: `make setup`, `make build`,
`make test`, `make check-assets`, then `make converted` must leave `converted/` unchanged; it runs for version tags,
pushes to `main` / `v2` that change a tool script or the workflow, and by hand; pull requests get the Linux jobs only.
The results — Amiga disk, web build, macOS desktop app — can be downloaded from the run's page for 14 days).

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
- creates the **Python environment** `.buildtools/venv` with the pinned packages of `tools/requirements.txt`
  (installed with `--require-hashes`: each file's sha256 is in the list);
- downloads **XcodeGen** (a pinned version, checksum-verified) into `.buildtools/`. Homebrew is not needed;
- downloads the **iOS simulator** if none is installed (about 8 GB; this takes a while);
- generates the Xcode project `port/ios/Crack.xcodeproj`.

### Linux (desktop app only)
- `cc`, `make`, `python3` and the development headers SDL needs (Debian/Ubuntu; the list the GitHub workflow uses):
  `sudo apt install build-essential pkg-config libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev
  libxss-dev libxfixes-dev libwayland-dev wayland-protocols libxkbcommon-dev libegl-dev libdecor-0-dev libdrm-dev
  libgbm-dev libasound2-dev libpulse-dev libpipewire-0.3-dev`. Install them before the first build: SDL leaves out
  what it does not find (no window without X11 / Wayland), and the built SDL stays in `.buildtools/` (delete
  `.buildtools/sdl2-*` to build it again).
- `make setup` is macOS only. On Linux, `make desktop-build` builds SDL2 on its first run.
- The GitHub workflow (job `linux`) builds the Linux app in a Debian 12 container (glibc 2.36): it runs on Debian 12+,
  Fedora 37+, Ubuntu 23.04+ (job `linux-test` starts it on Debian 12, Fedora and Ubuntu 24.04), for x86_64 and arm64
  (aarch64; GitHub's `ubuntu-24.04-arm` runner).
- **AppImage** (one of the release's two Linux downloads, next to the Flatpak): `port/scripts/appimage.sh` (after `make desktop-build`; needs
  `mksquashfs`, Debian: `squashfs-tools`) packs `build/linux/crack` with a menu entry and the icon `build/linux/crack.png` (256 × 256 from `art/icon.png`, written by `desktop.sh`) into
  `build/linux/crack-<version>-linux-<x86_64|arm64>.AppImage`: the pinned AppImage runtime (AppImage/type2-runtime,
  checksum in the script, downloaded once into `.buildtools/appimage/`) followed by a squashfs image, which is what
  appimagetool makes. The program inside is the same file: SDL2 static, the data built in, no bundled libraries.
  To run it: `chmod +x crack-*.AppImage`, then start it. It mounts itself with FUSE (most desktops have it); without
  FUSE: `./crack-*.AppImage --appimage-extract-and-run` (or `APPIMAGE_EXTRACT_AND_RUN=1`, as the CI start test);
  `--appimage-extract` unpacks it into `squashfs-root/` (the bare program: `squashfs-root/usr/bin/crack`).
- **Flatpak** (the other Linux download, René 2026-12-25: AppImage and Flatpak, before: AppImage only):
  `port/scripts/flatpak.sh` (after `make desktop-build`; needs `flatpak`, `flatpak-builder`, `appstream`; CI only, job
  `flatpak`) packs the same `build/linux/crack` unchanged into `build/linux/crack-<version>-linux-<x86_64|arm64>.flatpak`,
  app id `io.github.renestraub.Crack`. Manifest, menu entry and AppStream metainfo are in `port/desktop/flatpak/` (the
  script fills in the release: version and commit date); icon `build/linux/crack.png` (from `art/icon.png`; the job `linux` passes it on with the program). Runtime `org.freedesktop.Platform` 25.08
  from Flathub (the bundle names Flathub, so installing it fetches the runtime when it is missing). Permissions only
  Wayland, X11 as fallback (with `--share=ipc` for X11 shared memory), PulseAudio and the GPU (`--device=dri`); no file system access: the hall of fame and the
  settings go to `$XDG_DATA_HOME/crack`, inside the sandbox `~/.var/app/io.github.renestraub.Crack/data/crack/`.
  The CI job installs the bundle on the runner and starts it (`--version`, the demo 10 s with SDL's dummy drivers).
  To install: `flatpak install --user crack-*.flatpak` (Flathub must be a remote: `flatpak remote-add --user
  --if-not-exists flathub https://dl.flathub.org/repo/flathub.flatpakrepo`), start: `flatpak run io.github.renestraub.Crack`
  or the menu entry.

### HTML version (optional)
- Python 3. That is enough to serve the pages.
- To make the assets, the generators also need `numpy` and `pillow` (and `machine68k` for `make converted`).
  `make setup` (or the first build) puts them into `.buildtools/venv` (`tools/requirements.txt`); nothing is
  installed system-wide.
- `make converted` renders and encodes the music MP3s again only when the music changes
  (`converted/sound/music.sha256`). That also needs `ffmpeg` (`brew install ffmpeg`).

## 2. Build and run

`make help` (or just `make`) lists all targets and their options. Every app has two targets: `<app>-build` builds
it, `<app>-run` builds it and starts it (`desktop`, `web`, `amiga`, `ios`); the options are the same for both.
Every app build first makes the assets whose sources changed (`build/assets`, shared by all apps).
`make build` builds everything without running it: web pages (with the WebAssembly app), desktop app, Amiga disk
(`build/amiga/crack.adf`) and iOS simulator app. A fresh clone builds with
`make setup && make build && make test && make check-assets` (checked 2026-12-05, about a minute plus the
downloads; nothing to install by hand except Xcode).
The signed app for a device is built only with `DEVICE=` (`make ios-build DEVICE=1`, `make ios-run DEVICE=1`).
`make check-tools` reports which tools are present or missing and how to get them; it installs nothing.
`make clean` removes all build output, the assets in `build/assets` included; the next build starts from scratch. It
keeps the tools in `.buildtools/` and `port/ios/Local.xcconfig`.

### Desktop app
```sh
make desktop-build          # build -> build/macos (build/linux)
make desktop-run            # build and start
make desktop-run START=menu # skip the intros
make macos-app              # macOS: build/macos/Crack.app + crack.dmg ("Signed macOS app" below)
```
or with options:
```sh
port/scripts/desktop.sh --run --start menu --stage A --level 1
build/macos/crack --help
```
The desktop app is C (`port/desktop/main.c`) on SDL2 around the C core, with the data built in. SDL2 2.32.10 is
built from its source release into `.buildtools/sdl2-2.32.10` (static library, checksum-pinned, `port/scripts/sdl.sh`)
on the first `make desktop-build` or by `make setup`; it needs only `cc` and `make`, no Homebrew. On macOS the program
links only system frameworks. (SDL2, not SDL3: SDL3 builds only with CMake.) Linux needs the X11/Wayland and ALSA/
PulseAudio development headers for the SDL build; there is no Windows version (René 2026-12-24: Linux and macOS only).
Options:
- `--start intro2|menu|game|demo|hiscore|hiscore-demo` (default `intro2`; v2: no intro 1; `hiscore-demo` = the hall of fame as the idle menu shows it)
- `--stage A..O`, `--level 1..32`, `--seed N`
- `--cheat`, `--mute`
- `--resethi` (back to the original hall of fame)

`build/macos/crack --help` lists all options and keys; `--mute` runs without sound.

Display (item 40 of `docs/GAMEPLAY_IMPROVEMENTS.md`): the game steps at 50 Hz, the app presents with vsync at the
display's rate and draws the moving objects of the game in between two steps. Environment switches:
`CRACK_BLEND=0` (no blending: each step's picture until the next, to compare), `CRACK_FPS=1` (once a second to
stderr: renderer, vsync, presents, steps, the longest gap between two presents and where that pass spent its time).
The web app: `?blend=0` in the URL; iOS blends always.

### iOS app in the simulator
```sh
make ios-run                      # build, start the simulator, launch Crack (intro 2)
make ios-run START=demo           # skip the intros: intro2 | menu | game | demo | hiscore | hiscore-demo
make ios-run SIM="iPhone 17"      # another device (list: xcrun simctl list devices available)
```
- The simulator window opens in **DeviceHub** (Xcode 27; older Xcode versions have the Simulator app).
- A mouse click is a tap, and dragging moves the finger. The Mac keyboard also works: Esc, Space, letters.
- Touch: in the game, the paddle moves with the finger's movement. On the iPhone, put the finger on the framed pad
  over the score panel: it is bright while the ball is not in play (waiting on the paddle at the start, after a lost life, at the next
  level) and while paused, faint while the ball is in play. The paddle moves 1.6
  times as far as the finger. Swipes above or beside the pad work too, but touches that start in the bottom 60 points
  are ignored, because swipes there can open the app switcher. The iPad has the same pad, drawn over the score panel
  of the full-size picture (below the SCORE label; bright = dark with a white frame); a full sweep of the paddle
  takes about 160 points of finger travel (about 3 cm; `ipadSweep`).
  While the ball waits on the paddle (the aim pointer swings), touching stops the pointer; the paddle still follows
  the finger, and lifting the finger launches the ball.
  In the menu, the finger points at the entries. A short tap is a click: it fires the laser
  and picks menu entries. In the hall of fame, swipe up and down on the list to scroll it.
- Magnet (hold bonus): while it is on, an "Arm Magnet" zone appears on the other side (iPhone: left of the picture;
  iPad: over the left frame). A second finger resting there holds the button: the magnet catches only then
  (the paddle's ends pulse; the zone fills blue). A tap there or anywhere launches a caught ball. Both zones share
  one look (white frame, bright while the ball waits or paused, faint in play) and a two-line label
  ("Move Paddle" while the pad is bright, "Arm Magnet").
- Laser (v2, 2026-12-24): while the laser bonus is on, the same zone shows "Fire Laser"; a finger resting there holds
  the button and the laser fires on (slower once it is hot; the zone fills orange). A tap anywhere fires one shot.
- Left-handed: Settings app → Crack → Left-handed: the pad on the left, the magnet zone over the score panel.
- Test launch argument `--magnet` (with `--start game`): cheat mode + the magnet bonus at once, to see the zone
  (`make ios-run START=game` passes only `--start`; use `xcrun simctl launch <device> <bundle id> --start game --magnet`).
- Stage: tap the STAGE column in the menu to pick A to O.
- New high score: the game's own name keyboard opens (v2, `NameKeyboard.swift`) over the picture, below the sign:
  QWERTY in five rows of square keys with only the characters a name can hold (A-Z, 0-9, `-`, `.`, space), Backspace
  (repeats while held) and the orange ENTER key (ends the name; then Herby walks in and hammers it into the list),
  labels in the menu font. A tap on the picture brings it back. A hardware keyboard works as before. Test launch argument `--name-entry` (with
  `--start menu`): taps the menu's test area once, which opens the name entry (`xcrun simctl launch <device> <bundle
  id> --start menu --name-entry`).
- On-screen buttons: ✕ = Esc, in the game and the hall of fame; pause / resume, in the game. Always in the top
  right corner: ✕ in the corner, pause left of it. In a new-high-score entry the
  ✕ is dimmed (and does nothing) until the name is done and the list shows (`crack_esc_enabled`).
- The game pauses by itself when the app is left or interrupted (app switcher, call, lock). A tap or the button resumes.
- Sound follows the silent switch, like most games. In the simulator it plays through the Mac's output.

Build only, without starting anything (no Apple account or signing needed):
```sh
make ios-build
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
make ios-run DEVICE=1               # build signed, install and launch on the first paired device
make ios-run DEVICE=1 START=demo    # with a launch argument, as in the simulator
make ios-run DEVICE="iPad (4)"      # a given device (list: xcrun devicectl list devices)
make ios-build DEVICE=1             # build signed only (the device must be connected) -> build/ios/device
```
- **Free Apple ID, first start:** the phone refuses to open the app until you allow it. Go to Settings → General →
  VPN & Device Management → your Apple ID → Trust.
- **7-day limit:** with a free Apple ID the app stops after 7 days. Run `make ios-run DEVICE=1` again to renew it.
- **Wi-Fi:** after the first USB connection, the phone also works over Wi-Fi while it is on the same network.

### HTML version
```sh
make web-build           # make the changed assets, build build/web
make web-run             # web-build, serve build/web/ on http://localhost:8000/, open the app
                         # (/app/: the C core in WebAssembly, like the desktop and iOS apps)
make web-run START=menu  # the app from a screen (also intro2, game, demo, hiscore, hiscore-demo: as for desktop / iOS)
make web-run PAGE=flow   # a page of the HTML reference instead (flow = the full flow; game, intro2, menu,
                         # hiscore, coconut: the original's coconut game, only in the reference)
make web-run PORT=8080   # another port
```
`make web-run` keeps running as the web server; stop it with Ctrl+C. If a server is already running on the port,
`make web-run` only opens the browser.

`build/web` holds the finished HTML version (pages and assets) and can be copied to a web server as it is. Building it
needs only Python. The assets (`build/assets`) are not in git. Every build makes them from `converted/` and
`custom/`. A screen's assets are made again when they are missing or when one of their sources changed: the
generator `tools/assets/make_*.py`, `assetlib.py`, or the data files (needs numpy and pillow, pinned in
`tools/requirements.txt`). The script `port/scripts/web.sh` stores a hash of these sources in `build/work/assets/`.
The desktop, iOS, Amiga and test builds run it too (`web.sh --assets`), so each one starts from current assets.
There is no target to force all assets: the hash covers every input; if something ever looks stale, `make clean`.

The game page takes URL parameters, e.g. http://localhost:8000/game/game_demo.html?stage=A&level=1&seed=7 (all
parameters: `stage=A..O`, `level=1..32`, `pic=1..8`, `coconut=0|1`, `cheat=1`, `demo=1`, `sound=0`, `pan=0`,
`seed=N`; default A, 1, 1, coconut on). The pages need http; `file://` does not work.

Bonus test row in Stage A level 1: `CRACK_TEST_BONUS=all make web-build` (back to the original: `make web-build`).
Another level as level 1: `CRACK_TEST_LEVEL=15 make amiga-run` plays Stage A level 15 first (not together with
`CRACK_TEST_BONUS`; export it for every command of the test run, as the bonus row). `CRACK_TEST_LEVEL=<name>` plays
the test level `tools/assets/test_levels/<name>.json` (level JSON, as the stages and `art/demo_level.json`:
`tools/assets/levels.py`) instead, e.g. `laser` (indestructible top row, grey stones of 8 hits below, a low row of
single bricks: the shots fly far and keep hitting, up to three in flight; `make amiga-bench LASER=1` uses it; `enemy_bench`: `make amiga-bench ENEMY=1`). In cheat mode
(C) key F turns the laser bonus on (as M the magnet, O three balls).
The desktop and iOS apps embed the assets, so rebuild them afterwards (`make desktop-build`, `make ios-build`).

### Amiga version
```sh
make amiga-build                 # -> build/amiga/crack.adf
make amiga-run                   # build, then open it in vAmiga
make amiga-run ADF=other.adf             # another disk, without building (the original's image: on main)
make amiga-run MODEL=A1200       # an Amiga 1200 (AGA, 2 MB chip RAM, Kickstarts/kick31.ROM) instead of the A500
make amiga-run THREEBALL=1       # a test disk: three balls whenever one flies high (as port/scripts/amiga.sh)
```
`make amiga-run` (`port/scripts/amiga_run.sh`, macOS) needs the vAmiga app in `/Applications` (vAmiga 5) and a
Kickstart 1.3 ROM at `Kickstarts/kick13.rom` (copyrighted, git-ignored: bring your own; or `KICK=<rom>`). It writes
a vAmiga workspace `build/amiga/crack.vamiga` (a folder: `config.retrosh` with the machine — A500, OCS, 68000,
512 KB chip RAM, no slow or fast RAM, PAL — plus `rom.bin` and `df0.adf`) and opens it. The workspace is written
fresh every time, so the disk starts as built; a running vAmiga is quit first (one instance at a time). The drive
runs in vAmiga's turbo mode (`paula dc set SPEED $-1`: the screens load about 3 times as fast); `FASTDISK=0` gives the
real drive timing, e.g. to judge the load times of a real Amiga. The mouse velocity is set to 66 % (`MOUSEVEL=<n>`,
vAmiga's own default 100): vAmiga adds the host's movement, after macOS's acceleration, to the Amiga's 8-bit mouse
counter at once, and a fast sweep of over 127 counts in one frame wraps, so the paddle jumped the wrong way. Saved
workspaces (`*.vamiga/`) are git-ignored: they contain the ROM.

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
make build ORIGINAL=1        # the original version: converted/ only, custom/ ignored (also every
make web-run ORIGINAL=1      #   <app>-build and <app>-run target)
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
`vMAJOR.MINOR.PATCH`; the first one is `v0.1.0`. A pre-release is a tag `vMAJOR.MINOR.PATCH-<pre>` (René
2026-12-26): `v2.0.0-beta.1`, `-beta.2`, … for the testing phase, `v2.0.0-rc.1` for a candidate believed final, then
`v2.0.0` (SemVer order: `2.0.0-beta.2` < `2.0.0-rc.1` < `2.0.0`; a number after the dot, so `beta.10` > `beta.9`).

| Build | Version |
|---|---|
| on the tag `v0.1.0` | `0.1.0` |
| 5 commits after it | `0.1.0+5.gabc1234` (SemVer build metadata) |
| on the pre-release tag `v2.0.0-beta.1` / 5 commits after it | `2.0.0-beta.1` / `2.0.0-beta.1+5.gabc1234` |
| with edited copies in `custom/` that differ from `converted/` and are not committed | `...custom` appended (`0.1.0+custom`; not with `ORIGINAL=1`) |
| with uncommitted changes | `...dirty` appended |
| before the first tag | `0.0.0+<commits>.g<hash>` |

Where it shows (never on a game screen): desktop `crack --version`, `--help` and the window title; iOS
`CFBundleShortVersionString` = the last release (`0.1.0`; after a pre-release tag without its pre-release part,
`2.0.0`, as Apple takes only digits and dots), `CFBundleVersion` = the commit count (rises with every
commit, as the App Store requires; it tells the betas apart), via the generated `build/work/ios/Version.xcconfig`; web: the page titles,
`<meta name="version">`, the browser console and `build/web/version.txt`; Amiga: a `$VER: Crack <version>` string in
the boot block of `crack.adf`; the GitHub workflow's download names.

### Making a release
Releases of `v2` are made on the Mac (René 2026-12-27: GitHub's macOS runners queue too long), with
`port/scripts/release.sh`:
```sh
make release VERSION=2.0.0-beta.1 DRY=1    # everything but publishing (any branch; the tag is removed again)
make release VERSION=2.0.0-beta.1          # the release
```
It stops at the first error; the local tag is then removed again and nothing is published:
1. **Checks:** on `v2`, equal to `origin/v2`, tracked files clean; the version `X.Y.Z`, `X.Y.Z-beta.N` or
   `X.Y.Z-rc.N` and above every tag (SemVer order); the tag and its GitHub release not there yet; both certificates
   (Developer ID Application, Apple Distribution) in the keychain, the files of the key file, `gh` logged in, Xcode 26+.
2. **Tag** `vX.Y.Z`, annotated, local only: from here every build carries the version.
3. **Build and check** as the workflow's macOS job: `make clean`, `build`, `test`, `check-assets`, `converted`
   (`converted/` unchanged), the version equal to the tag; the downloads in `build/release/<version>/`:
   `crack-<v>.adf`, `crack-<v>-web.zip`, `crack-<v>-macos.dmg` (signed and notarized, "Signed macOS app").
4. **Publish:** the iOS app to TestFlight first (Apple may refuse it: then nothing else is out; "Signed iOS app"), a
   **draft** GitHub release with the three downloads and generated notes (a pre-release marked as one), the tag pushed.
5. **GitHub:** the tag runs only the Linux jobs; job `release` adds `crack-<v>-linux-{x86_64,arm64}.AppImage` and
   `.flatpak` to the draft and publishes it (a release becomes "Latest"). If a Linux job fails, the release stays a
   draft: fix and run the workflow again, or delete the draft (`gh release delete <tag>`) and the tag.

The keys are read from a file outside the repository, `~/.config/crack/release.env` (or `CRACK_RELEASE_ENV`):
```sh
CRACK_IOS_PROFILE=$HOME/Documents/Apple/Crack_App_Store.mobileprovision
CRACK_NOTARY_KEY=$HOME/Documents/Apple/AuthKey_XXXXXXXXXX.p8   # App Store Connect API key: notarization + upload
CRACK_NOTARY_KEY_ID=XXXXXXXXXX
CRACK_NOTARY_ISSUER=xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx
CRACK_TEAM_ID=XXXXXXXXXX                                       # optional: the signatures must carry it
```
A tag pushed by hand gets no release (job `release` finds no draft and fails). `main` is not released as an app.
A release tag later put on the same commit as a pre-release tag wins (`version.sh`). The downloads: `crack-0.2.0.adf`,
`-web.zip`, `-macos.dmg`, `-linux-x86_64.AppImage`, `-linux-arm64.AppImage`, `-linux-x86_64.flatpak`,
`-linux-arm64.flatpak` (up to v1.0.0: `.tar.gz` with the bare program; a pre-release's Flatpak has the AppStream
release `type="development"`). Releases so far: `v0.1.0`, `v1.0.0` (baseline, 2026-12-09).

### Signed macOS app
`port/scripts/macos_app.sh` (`make macos-app`) builds `build/macos/Crack.app`: the desktop app, universal (arm64 +
x86_64; SDL and the C core are built for both, `sdl.sh`, `cbuild.sh`), macOS 11 or later, bundle id
`ing.straub.crack` (the iOS app's too), the icon from `art/icon.png` (`make_icons.py` -> `Crack.iconset`), its own About
window (`port/desktop/macos_about.m`: icon left, credits right, button License; texts from `make_mac_credits.py` ->
`About.plist`: the ABOUT page's credits and `LICENSE`), and with
`--dmg FILE` the disk image (the app and an alias of `/Applications`). Unsigned it is signed ad-hoc only (runs on this
Mac). `make release` signs and notarizes it on the Mac, the GitHub workflow on a manual run (Actions -> Build -> Run
workflow, any branch): Developer ID Application certificate, hardened runtime, notarized with an App Store Connect API
key, the tickets stapled to the app and the disk image, so it opens on any Mac without a warning, also offline. Pushes
to `main` / `v2` build it unsigned. The script reads the keys from `CRACK_*` variables (see its header); by hand with
the certificate in the login keychain: `CRACK_SIGN_IDENTITY="Developer ID Application" port/scripts/macos_app.sh`.

The repository secrets (Settings -> Secrets and variables -> Actions):

| Secret | What |
|---|---|
| `BUILD_CERTIFICATE_BASE64` | the Developer ID Application certificate with its private key, exported from Keychain Access as `.p12`, base64 (`base64 -i cert.p12 \| gh secret set BUILD_CERTIFICATE_BASE64`) |
| `P12_PASSWORD` | the `.p12` file's password |
| `KEYCHAIN_PASSWORD` | any random text (the workflow's temporary keychain) |
| `TEAM_ID` | the Apple team id (the signature must carry it) |
| `NOTARY_KEY_BASE64` | the App Store Connect API key `AuthKey_<id>.p8` (Users and Access -> Integrations -> Team Keys, role Developer), base64 |
| `NOTARY_KEY_ID`, `NOTARY_ISSUER_ID` | that key's id and the issuer id shown above the key list |

The certificate expires on 2028-01-26: then make a new one (developer.apple.com -> Certificates) and set the first
two secrets again.

### Signed iOS app (TestFlight)
`port/scripts/ios_release.sh` (`make ios-release`) archives the iOS app for devices (Release), signs it with the
**Apple Distribution** certificate and the App Store provisioning profile (manual signing, bundle id
`ing.straub.crack`) and exports `build/ios/release/Crack.ipa`; with `--upload` (`make ios-release UPLOAD=1`) it sends
the build to App Store Connect, where it shows up in TestFlight after Apple's processing (minutes; the app record
"Crack 1986" in App Store Connect). Version = `version.sh --short` (a beta tag `v2.0.0-beta.1` gives `2.0.0`), build
number = `version.sh --build` (the commit count). App Store Connect takes each build number once: an upload needs
clean tracked files, and the same build again counts as done. Builds must use the iOS 26 SDK or newer (Xcode 26+).
`make release` uploads it; the `.ipa` is no release download (it installs only through TestFlight / the App Store).
By hand (certificate in the login keychain, the key file of "Making a release"):
```sh
set -a; . ~/.config/crack/release.env; set +a
make ios-release              # signed .ipa, no upload
make ios-release UPLOAD=1     # and to TestFlight
```
The keys stay on the Mac: the Apple Distribution certificate (Xcode -> Settings -> Apple Accounts -> team -> Manage
Certificates -> + Apple Distribution; a `.p12` export kept as a backup) and the provisioning profile "Crack App Store"
(developer.apple.com -> Profiles -> Distribution, App Store Connect, App ID `ing.straub.crack`, that certificate). The
repository secrets `IOS_DIST_CERT_BASE64`, `IOS_DIST_P12_PASSWORD`, `IOS_PROFILE_BASE64` (set 2026-12-27 for a CI
upload) are not used. Certificate and profile expire after a year (profile: 2027-12-27): renew both (a new profile
must name the new certificate). Testers: App Store Connect -> the app -> TestFlight -> a group (internal testers need
no review; external ones need Apple's beta review and the privacy policy URL).

### Web app on GitHub Pages
The newest `v2` is playable at **https://renestraub.github.io/amiga-crack-port/** (the root forwards to `app/`,
URL parameters included, e.g. `?start=menu`). The workflow `.github/workflows/pages.yml` publishes it on every push
to `v2` that changes more than documentation, and by hand (Actions -> Pages -> Run workflow). It runs on Linux:
`port/scripts/wasi.sh`, then `make web-pages`, which builds `build/web` and copies only the app into `build/pages`
(`app/index.html` with its `app.js`, `app.css` and the sound worklet `audio.js`, `app/crack.wasm`, the 25 data files it fetches, `version.txt`; not the
HTML reference pages; the app page and the site's forwarding page carry a Content-Security-Policy meta tag),
and the apps' privacy policy `privacy.html` (source `port/web/privacy.html`; its URL
https://renestraub.github.io/amiga-crack-port/privacy.html is the "Privacy Policy URL" in App Store Connect: keep
it true when an app starts to store or send data).
The app fetches its files with `?v=<version>`, so a browser does not mix a new page with an old cached
`crack.wasm`. The hall of fame and the settings are kept in the browser's storage of `renestraub.github.io` (keys
`crack.hiscore.v2`, `crack.settings.v1`): shared with no other site, but separate from `localhost:8000`.

One-time setup on GitHub (repository settings, by the owner):
1. Settings -> Pages -> Build and deployment -> Source: **GitHub Actions**.
2. Settings -> Environments -> `github-pages` (created by step 1) -> Deployment branches and tags: add **`v2`**
   (by default only the default branch `main` may deploy).
3. Run the workflow once by hand (Actions -> Pages -> Run workflow, branch `v2`), or merge a PR into `v2`.

Locally: `make web-pages`, then e.g. `python3 -m http.server -d build/pages 8001` and open http://localhost:8001/.

## 3. Test
```sh
make test        # the C core's host tests: screens + flow (port/core/test/flow_test.c), the iOS app's C interface
                 # (port/core/test/ios_bridge_test.c, run on the Mac), both again with ASan + UBSan
make check-assets   # all assets made from scratch; the original version = tools/assets/original.sha256
make converted      # converted/ again from amiga/ (by hand, when the original or a converter changes; checks itself)
make lint           # static checks: clang --analyze, Cppcheck, ShellCheck, pyflakes -> build/work/lint/ (exit 1 on any
                    # report; the tools: port/scripts/lint_tools.sh, pinned, by make setup outside CI; not in CI)
port/scripts/ctool.sh headless --run --seed 7 --frames 100,300 --out /tmp/crack   # PNG dumps (port/core/test/headless.c)
```
- Comparing the C core and HTML pixel by pixel: see `port/tools/compare/README.md`.

### Amiga frame bench
The Amiga version must draw each frame in the 112 raster lines below the picture (`CLAUDE.md`, "Amiga frame
budget"). `make amiga-bench` measures it without playing: it builds the bench disk (the paddle steered by the program,
three balls most of the time), runs it in the vAmiga emulator core for 20,000 frames (about 20 s) and prints the
drawing time per frame in raster lines: over all frames and per number of balls, the sections of the drawing, the
whole frame. It needs a Kickstart 1.3 ROM at `Kickstarts/kick13.rom` (copyrighted, git-ignored: bring your own).
```sh
make amiga-bench                    # the current code
make amiga-bench BASE=HEAD          # uncommitted changes vs the last commit, side by side with the difference
make amiga-bench BASE=v2            # any git ref (built in a temporary worktree) or BASE=<file.adf>
make amiga-bench RUBBLE=1           # the falling rubble of a cleared row every 500 frames; its time per frame in summary.txt
make amiga-bench DEMO=1             # the demo instead of the game (it steers itself, a new seed each time)
make amiga-bench AIM=1              # the waiting ball on EASY (item 71: the aim trace's logic); AIM=2 the same on NORMAL
make amiga-bench FRAMES=5000 SNAP=1000,2000   # shorter; snapshots build/work/bench/snap<f>.ppm
```
Output in `build/work/bench/` (`-demo` with `DEMO=1`, `-rubble` with `RUBBLE=1`, `-aim` with `AIM=`, the base in `...-base/`): `report.txt`,
`summary.txt` (vbench's own: micro benchmark, slowest frames, the logic line), `sections.csv` / `frames.csv` (per
frame), `worst1..3.ppm`. The logic line counts what the colours cannot see (the logic often ends in the vertical blank):
the logic per frame (whole frame less the drawing, from `line()` in `game.c`), the longest whole frame and the frames
over 313 lines (a frame lost).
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

Saved hall of fame (`hiscore.json`) and, v2, the menu's settings (`settings.json`: stage, difficulty, music, effects):
- Desktop, macOS: `~/Library/Application Support/Crack/`
- Desktop, Windows: `%APPDATA%\Crack`
- Desktop, Linux: `~/.local/share/crack` (`$XDG_DATA_HOME/crack`; the Flatpak: `~/.var/app/io.github.renestraub.Crack/data/crack`)
- iOS: the app's Application Support folder
- Web: the browser's localStorage, `crack.hiscore.v2` and `crack.settings.v1`, the same JSON texts

Both files carry a format version (2026-12-24): `{"version":1,"entries":[[name, score / 10], ...]}` (100 entries) and
`{"version":1,"stage":"A","difficulty":"normal","music":true,"effects":true}`. A file of another version, or the
hall of fame's former bare list, is not read (the original list, the start settings). `--resethi` deletes only the hall of fame. On the desktop `--stage` and `--difficulty` win over the stored settings,
on the web `?stage=`.

## 5. Troubleshooting
- **"Xcode not selected"**: run `sudo xcode-select -s /Applications/Xcode.app`.
- **"needs its first-launch setup"**: run `sudo xcodebuild -runFirstLaunch`.
- **"XcodeGen missing"**: run `make setup`.
- **No iPhone simulator found**: run `make setup`, which downloads one. Alternatively, use Xcode → Settings → Components.
- **Changing the SDL2 version**: edit `SDL_VERSION` and `SDL_SHA256` in `port/scripts/sdl.sh` (and the path in
  `port/scripts/desktop.sh`), then `make desktop-build`.
- **Changing the wasi-sdk version**: edit `WASI_VERSION` and the per-platform sha256 in `port/scripts/wasi.sh` and
  `WASI_VERSION` in `port/tools/web/build_web.py` (and the path in `port/scripts/check_tools.sh`), then `make setup`.
- **Changing an Amiga tool version**: edit the version, commit and sha256 in `port/scripts/amiga_tools.sh`, then
  `make setup` and check that `build/amiga/crack.adf` is unchanged. **vbcc checksum mismatch**: www.ibaug.de offers
  only the current vbcc as `vbcc.tar.gz`; a new release needs a new pin.
- **Changing the Python packages**: edit the version in `tools/requirements.txt`, run `tools/pip_hashes.py` (writes the
  new files' hashes from PyPI), then `make check-assets` (the venv is updated automatically).
- **"wasi-sdk missing"** in the web build: run `make setup` (without it the WebAssembly version is skipped).
- **Changing the XcodeGen version**: edit `XCODEGEN_VERSION` and `XCODEGEN_SHA256` in `port/scripts/setup.sh`,
  delete `.buildtools/xcodegen`, then run `make setup`.
- **"no team in port/ios/Local.xcconfig"**: see "iOS app on your iPhone/iPad" above.
- **The signing certificate is not valid** (`security find-identity -v -p codesigning` shows 0 valid identities):
  the intermediate certificate "Apple Worldwide Developer Relations G3" is missing from the keychain.
  - Xcode usually installs it on the first signed build.
  - Otherwise, download https://www.apple.com/certificateauthority/AppleWWDRCAG3.cer and double-click it.
