# Building and running Crack

There are three versions of the game, all built from this repository:

| Version | Code | Runs on |
|---|---|---|
| Desktop app | `port/rust/` (Rust) | macOS, Linux, Windows |
| iOS app | `port/ios/` (Swift) + the Rust core | iPhone/iPad simulator; a real phone comes later |
| HTML version | `port/web/` (page sources) + `port/assets/` | any browser |

All commands are run from the project root. The `Makefile` lists the entry points. The real work is in `port/scripts/`,
which the later GitHub workflow will call as well.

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
- installs **rustup** if it is missing (into `~/.cargo`);
- installs the pinned Rust version and the iOS targets from `port/rust/rust-toolchain.toml`;
- downloads **XcodeGen** (a pinned version, checksum-verified) into `.tools/`. Homebrew is not needed;
- downloads the **iOS simulator** if none is installed (about 8 GB; this takes a while);
- generates the Xcode project `port/ios/Crack.xcodeproj`.

### Linux / Windows (desktop app only)
- Install Rust: https://rustup.rs. The right version is picked up from `port/rust/rust-toolchain.toml`.
- Linux also needs the ALSA headers for sound: `sudo apt install libasound2-dev` (Debian/Ubuntu).
- `make setup` is macOS only. On Linux and Windows, use `cargo` directly (see below).

### HTML version (optional)
- Python 3. That is enough to serve the pages.
- To regenerate assets, the generators also need `numpy` and `pillow`. `make web` (and `make setup`) puts them into
  `.tools/venv` the first time an asset must be rebuilt; nothing is installed system-wide.
- The intro 2 music is rendered and encoded again only when its sources change (`port/assets/intro2/music.sha256`).
  That needs `ffmpeg` (`brew install ffmpeg`) and `.tools/venv/bin/python -m pip install machine68k==0.5.2`.

## 2. Build and run

`make help` (or just `make`) lists all targets and their options.
`make build` builds everything without running it: web pages, desktop app, iOS simulator app and iOS library.
The signed app for a device is built by `make ios-device` only.
`make check-tools` reports which tools are present or missing and how to get them; it installs nothing.
`make clean` removes all build output; the next build starts from scratch. It keeps the tools in `.tools/`,
`port/ios/Local.xcconfig` and the committed assets in `port/assets/` (`make web-rebuild` regenerates those).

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
built from its source release into `.tools/sdl2-2.32.10` (static library, checksum-pinned, `port/scripts/sdl.sh`)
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
  over the score panel: it is bright until the game is under way and while paused, then faint. The paddle moves 1.6
  times as far as the finger. Swipes above or beside the pad work too, but touches that start in the bottom 60 points
  are ignored, because swipes there can open the app switcher. The iPad has no pad: the finger can be anywhere (1:1).
  In the menu, the finger points at the entries. A short tap is a click: it launches the ball, fires the laser
  and picks menu entries. In the hall of fame, swipe up and down on the list to scroll it.
- Coconut game (every 3rd level change; for tests: tap the title bar "CRACK CRACK CRACK" in the menu): hold ◀ or ▶ to walk, tap the arrow up to jump (also while walking). ✕ leaves it.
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
In Xcode, pick a simulator and press Cmd+R. The project's "Build Rust core" step rebuilds the Rust part automatically.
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
make web                 # regenerate changed assets, build, serve build/web/ on http://localhost:8000/, open the full flow
make web START=game      # open the game page directly (also intro1, intro2, menu, hiscore, coconut)
make web PORT=8080       # another port
make web-build           # only regenerate the changed assets and build build/web
make web-rebuild         # the same with all assets
make assets              # only regenerate the changed assets (port/assets)
```
`make web` keeps running as the web server; stop it with Ctrl+C. If a server is already running on the port,
`make web` only opens the browser.

`build/web` holds the finished HTML version (pages and assets) and can be copied to a web server as it is. Building it
needs only Python. The assets in `port/assets/` are in git; those of a component are regenerated when one of their
sources changed: the generator `port/tools/assets/make_*.py`, `assetlib.py`, or the data files (needs numpy and
pillow). The script `port/scripts/web.sh` stores a hash of these sources in `build/work/assets/`. On a fresh
clone the committed assets count as up to date.

The game page takes URL parameters, e.g. http://localhost:8000/game/game_demo.html?stage=A&level=1&seed=7 (all
parameters: `docs/PROJECT_STATE.md`). The pages need http; `file://` does not work.

Bonus test row in Stage A level 1: `CRACK_TEST_BONUS=all make web-build` (back to the original: `make web-build`).
The desktop and iOS apps embed the assets from `port/assets`, so rebuild them after regenerating assets
(`make desktop`, `make ios-lib`).

## 3. Test
```sh
make test        # all Rust tests (game core, screen flow, C interface) + C header check
make ffi-test    # only: compile a C program against crack.h and the library
make ios-lib     # Rust core for phone + simulator -> build/ios/CrackCore.xcframework
```
- Comparing Rust and HTML pixel by pixel: see `port/rust/tools/README.md`.
- Screenshot of the running simulator:
  `xcrun simctl io booted screenshot shot.png`

## 4. Where things are
| Path | What |
|---|---|
| `port/rust/crack-core` | Game logic and renderer, no platform code |
| `port/desktop/` | Desktop app: SDL2 front end in C (`main.c`), `embed.py` builds the data in |
| `port/rust/crack-ffi` | C interface for iOS; the header is `include/crack.h`, written by hand |
| `port/ios/project.yml`, `port/ios/Crack/` | iOS project description and Swift code |
| `port/scripts/` | setup, build and run scripts (called by `make`) |
| `.tools/` | Downloaded tools such as XcodeGen, SDL2 built from source (git-ignored) |
| `port/assets/` | Graphics, sound and tables of all apps, generated, in git |
| `build/web`, `build/macos` (`linux`, `windows`), `build/ios` | Finished builds (git-ignored) |
| `build/work/` | Temporary files: Cargo, Xcode (git-ignored) |

Saved hall of fame:
- Desktop, macOS: `~/Library/Application Support/Crack/hiscore.json`
- Desktop, Windows: `%APPDATA%\Crack`
- Desktop, Linux: `~/.local/share/crack`
- iOS: the app's Application Support folder

## 5. Troubleshooting
- **"Xcode not selected"**: run `sudo xcode-select -s /Applications/Xcode.app`.
- **"needs its first-launch setup"**: run `sudo xcodebuild -runFirstLaunch`.
- **"bad CPU type" or a very slow Rust build**: the Intel (x86_64) Rust toolchain is installed.
  Reinstall rustup natively; `rustc -vV` must show `aarch64-apple-darwin`.
- **"XcodeGen missing"**: run `make setup`.
- **No iPhone simulator found**: run `make setup`, which downloads one. Alternatively, use Xcode → Settings → Components.
- **Changing the Rust version**: edit `port/rust/rust-toolchain.toml`. The next `cargo` call installs that version.
- **Changing the XcodeGen version**: edit `XCODEGEN_VERSION` and `XCODEGEN_SHA256` in `port/scripts/setup.sh`,
  delete `.tools/xcodegen`, then run `make setup`.
- **"no team in port/ios/Local.xcconfig"**: see "iOS app on your iPhone/iPad" above.
- **The signing certificate is not valid** (`security find-identity -v -p codesigning` shows 0 valid identities):
  the intermediate certificate "Apple Worldwide Developer Relations G3" is missing from the keychain.
  - Xcode usually installs it on the first signed build.
  - Otherwise, download https://www.apple.com/certificateauthority/AppleWWDRCAG3.cer and double-click it.
