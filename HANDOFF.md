# Handoff (2026-12-28: first v2 beta `v2.0.0-beta.1` released with `make release`; next: René picks)

Per-PR detail: the PR descriptions (`renestraub/amiga-crack-port`), `docs/`, the done log in `TODO.md` (top folder,
git-ignored). Older forms of this file: `git log -p -- HANDOFF.md`.

## Current status
- **Repo:** `~/prj/amiga-crack-port`, `origin` = public `renestraub/amiga-crack-port`; rulesets protect `main` / `v2`
  and `v*` tags. `~/prj/amiga-crack-port-old` = old private repo: never push from there.
- **Branches:** `main` = faithful `v1.0.0`; `v2` = improved, `origin/v2` = `1418aee` (#94). New work:
  `feature/<name>` from `origin/v2`, one PR each, base `v2` (squash merge). **No commit / push / PR without René's
  OK.** Local only: `feature/code-review` (report `docs/CODE_REVIEW_2026-12-26.md`). Merged, can go (René deletes):
  `origin/feature/ios-testflight`, `origin/feature/privacy-page`.
- Merged since the last handoff: #82..#91 (gameplay, iOS, menu, test tools), **#92** signed + notarized macOS DMG,
  **#93** privacy page (https://renestraub.github.io/amiga-crack-port/privacy.html), **#94** `make release`.
- **Released 2026-12-27: `v2.0.0-beta.1`** (pre-release; `v1.0.0` stays "Latest"): 7 downloads (DMG signed +
  notarized, ADF, web zip, 2 AppImages, 2 Flatpaks), iOS 2.0.0 in TestFlight (installed on René's iPad).

## Release flow (verified end to end with the beta; docs/BUILD.md "Making a release")
- `make release VERSION=X.Y.Z[-beta.N|-rc.N] [DRY=1]` on the Mac (`port/scripts/release.sh`): checks → local tag →
  `make clean/build/test/check-assets/converted` → ADF, web zip, DMG (Developer ID, notarized) → iOS to TestFlight
  (`ios_release.sh --upload`) → draft GitHub release → tag pushed. GitHub on the tag: Linux jobs only; job `release`
  adds AppImages + Flatpaks to the draft and publishes it. Tags are never pushed by hand (no draft = job fails).
- Keys only on René's Mac: `~/.config/crack/release.env` (profile path, `.p8` API key path + key id + issuer, team);
  Developer ID Application + Apple Distribution certificates in the login keychain; profile "Crack App Store" in
  `~/Documents/Apple/` (expires 2027-12-27). App Store Connect app record "Crack 1986", bundle id `ing.straub.crack`,
  TestFlight internal group with automatic distribution. GitHub secrets: the 7 macOS ones stay (manual-run signing,
  fallback; decision open), `IOS_*` deleted.

## Key technical findings (verified, do not re-investigate)
- **GitHub macOS runners** (macos-15): queue long, once not acquired at all ("capacity constraints") → why releases
  are made on the Mac. Default Xcode there is 16.4; App Store Connect needs the iOS 26 SDK (Xcode 26+).
- **`xcodebuild -version | head -1` crashes** under Xcode 26 (`writeData: Broken pipe`, exit 134, with pipefail):
  use `| sed -n 1p` (also noted in `setup.sh`).
- **`version.sh` "+custom"** counts only uncommitted custom/ files: v2 commits `custom/gfx/MenuGfx.png`, before the
  fix every v2 build (a tag's too) was `+custom` and failed the tag check.
- **iOS upload** works with the Developer-role API key; build number = commit count (each only once; the same build
  again counts as done). `ITSAppUsesNonExemptEncryption = NO` in `project.yml`. TestFlight version = `--short`
  (beta → 2.0.0).
- GitHub: a **pre-release cannot be "Latest"** (sidebar shows only Latest); a draft's URL is `untagged-…` until
  published; `gh release create --draft --target <sha>` works before the tag is pushed.
- Bash on macOS is 3.2: an empty array under `set -u` aborts (`${a[@]+"${a[@]}"}`).
- Earlier findings (Amiga memory map, About pages, kerning, vbcc rules): `git show 5eeadb4:HANDOFF.md`, or
  `docs/C_CORE.md`, CLAUDE.md.

## Exact next step
René picks the next v2 item from `TODO.md` "Open". Candidates:
- Colleagues as TestFlight testers: App Store Connect → TestFlight → Test Information (privacy URL above, feedback
  email, contact), external group + public link (Apple's beta review, about a day).
- The About dialog (René 2026-12-27, to be specified: macOS app menu panel, store texts, or the in-game page).
- Gameplay: the levels check (reachability, headless play per level / difficulty); the iPad keyboard touchpad.
- Next beta: `git switch v2 && git pull && make release VERSION=2.0.0-beta.2` (only when René asks).
