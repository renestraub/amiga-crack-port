# Building and running Crack

There are three versions of the game, all built from this repository:

| Version | Code | Runs on |
|---|---|---|
| Desktop app | `rust/` (Rust) | macOS, Linux, Windows |
| iOS app | `ios/` (Swift) + the Rust core | iPhone/iPad simulator; a real phone comes later |
| HTML version | `web/`, generated from `tools/` | any browser |

All commands are run from the project root. The `Makefile` lists the entry points. The real work is in `scripts/`,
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
- installs the pinned Rust version and the iOS targets from `rust/rust-toolchain.toml`;
- downloads **XcodeGen** (a pinned version, checksum-verified) into `.tools/`. Homebrew is not needed;
- downloads the **iOS simulator** if none is installed (about 8 GB; this takes a while);
- generates the Xcode project `ios/Crack.xcodeproj`.

### Linux / Windows (desktop app only)
- Install Rust: https://rustup.rs. The right version is picked up from `rust/rust-toolchain.toml`.
- Linux also needs the ALSA headers for sound: `sudo apt install libasound2-dev` (Debian/Ubuntu).
- `make setup` is macOS only. On Linux and Windows, use `cargo` directly (see below).

### HTML version (optional)
- Python 3 with `numpy` and `pillow` (`pip install numpy pillow`). This is only needed to regenerate the pages.
- Python 3 alone is enough to serve them.

## 2. Build and run

### Desktop app
```sh
make desktop
```
or with options:
```sh
cd rust
cargo run -p crack --release -- --start menu --stage A --level 1
```
Options:
- `--start intro1|intro2|menu|game|demo|hiscore` (default `intro1`)
- `--stage A..O`, `--level 1..32`, `--seed N`
- `--cheat`, `--mute`
- `--resethi` (back to the original hall of fame)

`cargo run -p crack --release -- --help` lists all options and keys.
Builds without sound: add `--no-default-features`.

### iOS app in the simulator
```sh
make ios-run                      # build, start the simulator, launch Crack (intro 1)
make ios-run START=demo           # skip the intros: intro2 | menu | game | demo | hiscore
make ios-run SIM="iPhone 17"      # another device (list: xcrun simctl list devices available)
```
- The simulator window opens in **DeviceHub** (Xcode 27; older Xcode versions have the Simulator app).
- A mouse click is a tap, and dragging moves the finger. The Mac keyboard also works: Esc, Space, letters.
- Touch: in the game, the paddle moves with the finger's movement; the finger can be anywhere on the screen.
  In the menu, the finger points at the entries. A short tap is a click: it launches the ball, fires the laser
  and picks menu entries. In the hall of fame, swipe up and down on the list to scroll it.
- On-screen buttons: ✕ (top left) = Esc, in the game and the hall of fame; pause (top right), in the game only.
- Sound follows the silent switch, like most games. In the simulator it plays through the Mac's output.

Build only, without starting anything (no Apple account or signing needed):
```sh
make ios-sim
```
The app is written to `ios/build/dd/Build/Products/Debug-iphonesimulator/Crack.app`.

To work in Xcode:
```sh
make ios-project
open ios/Crack.xcodeproj
```
In Xcode, pick a simulator and press Cmd+R. The project's "Build Rust core" step rebuilds the Rust part automatically.
Change the project in `ios/project.yml`, then run `make ios-project` again. Never edit the generated
`ios/Crack.xcodeproj`; it is git-ignored and gets overwritten.

### iOS app on your iPhone/iPad
One-time setup:
1. **Apple ID in Xcode**: Xcode → Settings → Apple Accounts → sign in. A free Apple ID is enough. Xcode then
   shows a "Personal Team".
2. **Signing certificate**: in the same pane, click "Manage Certificates…", then "+" → "Apple Development".
3. **Team ID and app ID**: copy `ios/Local.xcconfig.example` to `ios/Local.xcconfig`, which is git-ignored, and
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
python3 -m http.server -d web
```
Then open http://localhost:8000/ for the full flow, or
http://localhost:8000/game/game_demo.html?stage=A&level=1&seed=7 for the game only.
The pages need http; `file://` does not work.
To regenerate the game page after changing `tools/game_anim_template.html` or `tools/make_game_anim.py`:
```sh
python3 tools/make_game_anim.py
```
The other pages are listed in `docs/PROJECT_STATE.md` under "Rebuild the web pages".
The Rust app embeds the assets from `web/*/assets`, so rebuild it after regenerating them.

## 3. Test
```sh
make test        # all Rust tests (game core, screen flow, C interface) + C header check
make ffi-test    # only: compile a C program against crack.h and the library
make ios-lib     # Rust core for phone + simulator -> ios/build/CrackCore.xcframework
```
- Comparing Rust and HTML pixel by pixel: see `rust/tools/README.md`.
- Screenshot of the running simulator:
  `xcrun simctl io booted screenshot shot.png`

## 4. Where things are
| Path | What |
|---|---|
| `rust/crack-core` | Game logic and renderer, no platform code |
| `rust/crack-app` | Desktop front end (window, sound, hall of fame file) |
| `rust/crack-ffi` | C interface for iOS; the header is `include/crack.h`, written by hand |
| `ios/project.yml`, `ios/Crack/` | iOS project description and Swift code |
| `scripts/` | setup, build and run scripts (called by `make`) |
| `.tools/` | Downloaded tools such as XcodeGen (git-ignored) |
| `ios/build/` | iOS build output (git-ignored) |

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
- **Changing the Rust version**: edit `rust/rust-toolchain.toml`. The next `cargo` call installs that version.
- **Changing the XcodeGen version**: edit `XCODEGEN_VERSION` and `XCODEGEN_SHA256` in `scripts/setup.sh`,
  delete `.tools/xcodegen`, then run `make setup`.
- **"no team in ios/Local.xcconfig"**: see "iOS app on your iPhone/iPad" above.
- **The signing certificate is not valid** (`security find-identity -v -p codesigning` shows 0 valid identities):
  the intermediate certificate "Apple Worldwide Developer Relations G3" is missing from the keychain.
  - Xcode usually installs it on the first signed build.
  - Otherwise, download https://www.apple.com/certificateauthority/AppleWWDRCAG3.cer and double-click it.
