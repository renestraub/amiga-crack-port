# Crack - build entry points. The real work is in port/scripts/ (the GitHub workflow calls the same commands).
# `make help` prints the lines marked ## below; keep them up to date with the targets. `make` alone = `make build`.
# Scheme: every app has <app>-build (build only) and <app>-run (build, then start); the options are the same for both.
## Usage: make <target> [OPTION=value ...]
##
## General
##   help          this list
##   setup         one-time tool setup (Xcode check, Python venv, SDL2, wasi-sdk, Amiga tools, XcodeGen,
##                 iOS simulator; outside CI also the vAmiga core for amiga-bench)
##   check-tools   report which required tools are present or missing (installs nothing)
##   build         (default target, plain `make`) build all apps without running them: web, desktop, Amiga disk, iOS simulator app
##                 (the iOS part on macOS only)
##   test          the C core's host tests (screens, flow, the iOS app's C interface)
##   check-assets  make all assets from scratch; fail if the original version differs from
##                 tools/assets/original.sha256
##   converted     make converted/ from the original (amiga/data, amiga/source): the generators' input;
##                 by hand when the original or a converter changes, then make build
##                 (edited copies go to custom/, same paths; they replace the converted files)
##   lint          static checks (docs/CODE_REVIEW_GUIDE.md A5, A14): clang --analyze, Cppcheck, ShellCheck,
##                 pyflakes -> build/work/lint/ (tools: port/scripts/lint_tools.sh, by make setup; not in CI)
##   level-report  every level played by the level bot (a skilled, a normal and a perfect player, EASY / MID / HARD),
##                 the rating per level (by the normal player), control and the walled-in bricks -> build/work/levels/
##                 (docs/LEVELS.md; STAGES=ABCDEF, SEEDS=10, HUMAN="$(cat build/work/play/human.txt)": the skilled
##                 player's parameters, NORMAL_K=1.15: the normal player against it)
##   fit-player    the player model from the recordings of make desktop-run ... REC=1 (build/work/play/*.rec): your
##                 figures, the level bot's human player fitted to them -> build/work/play/report.txt, human.txt
##   clean         remove all build output (build/ with the assets, the Xcode project); keeps the tools in
##                 .buildtools/ and port/ios/Local.xcconfig
##   release       VERSION=2.0.0-beta.1: tag, build + check everything, publish the macOS DMG (signed, notarized)
##                 and the iOS app (TestFlight); the GitHub workflow adds Linux (port/scripts/release.sh, macOS,
##                 v2 only)   DRY=1   all but publishing
##
## Every app build first makes the assets whose sources changed (build/assets, shared by all apps).
##   ORIGINAL=1    the original version, from converted/ only (custom/ ignored; assets in build/original/assets,
##                 the apps in the usual places)
##   CRACK_TEST_BONUS=all|"col:type,..."   test bonus bricks in Stage A level 1 (set it for every command of
##                 a test run; a build without it makes the normal assets again)
##   CRACK_TEST_LEVEL=n   Stage A level n is played as level 1 (the same way; not with CRACK_TEST_BONUS)
##
## Desktop (macOS/Linux; C + SDL2, SDL2 built from source on first use)
##   desktop-build build the desktop app -> build/macos or build/linux
##   desktop-run   desktop-build, then start it (a running desktop app is closed first)
##                   START=intro2|menu|game|demo|hiscore|hiscore-demo   skip the intros
##                   TIMER=10         test: the timed bonuses (large paddle, door) last 10 s instead of 60 (1..59)
##                   STAGE=B LEVEL=7 DIFF=easy|normal|hard   the game's start (with START=game: straight into it)
##                   REC=1            record the input -> build/work/play/<date>_<time>_<stage><level>_<diff>.rec
##                                    (the player model: port/tools/levels/fit_player.py, docs/LEVELS.md)
##                   REPLAY=<file.rec>   play a recording back (made by the same build; saves nothing)
##   macos-app     macOS: build/macos/Crack.app and build/macos/crack.dmg (universal, unsigned; make release signs
##                 and notarizes, port/scripts/macos_app.sh)
##
## Web (the C core in WebAssembly, plus the HTML reference pages)
##   web-build     build the web version -> build/web (a static site)
##   web-pages     web-build, then the GitHub Pages site -> build/pages (only the app; .github/workflows/pages.yml)
##   web-run       web-build, then serve build/web/ and open the app (/app/) in the browser (Ctrl+C stops)
##                   START=intro2|menu|game|demo|hiscore|hiscore-demo                  skip the intros
##                   PAGE=flow|game|intro2|menu|hiscore|coconut    open a page of the HTML reference instead
##                   PORT=8080                                            server port (default 8000)
##
## Amiga
##   amiga-build   build the Amiga version -> build/amiga/crack.adf (vasm, vlink, vbcc built into .buildtools/ first)
##   amiga-run     amiga-build, then open the disk in vAmiga (/Applications/vAmiga.app; A500, Kickstart 1.3,
##                 512 KB chip, PAL; workspace build/amiga/crack.vamiga, a running vAmiga is quit first)
##                   MODEL=A1200      an Amiga 1200 (AGA, 2 MB chip, Kickstarts/kick31.ROM) -> crack_a1200.vamiga
##                   KICK=<rom>       Kickstart (default Kickstarts/kick13.rom)
##                   ADF=<file.adf>   run that disk, no build (amiga-run only)
##                   FASTDISK=0       real drive timing (amiga-run; default: vAmiga's turbo drive, loads ~3x faster)
##                   MOUSEVEL=<n>     vAmiga mouse velocity in % (amiga-run; default 66: no wrong-way paddle on fast moves)
##                   THREEBALL=1      test disk: three balls whenever one flies high -> crack_threeball.adf
##   amiga-loadtest  test of the own disk loader (rawdisk.c) in vAmiga at real drive speed -> build/amiga/loadtest.adf
##                 (SPEED=1|2|4|8|-1, FRAMES=3000, KICK=<rom>; tests 8.. fake read errors)
##   amiga-faulttest  faked read errors in the whole game (v2): a FAULT= build per case in vAmiga, the counters and the
##                 error screen checked (port/tools/amiga/faulttest.py; CASES="start-fatal ...", KICK=<rom>)
##   amiga-bench   frame bench: the BENCH disk in the vAmiga core (vbench), report of the drawing time per frame
##                 (needs Kickstarts/kick13.rom; vAmiga core built into .buildtools/ once) -> build/work/bench/
##                   BASE=<git ref>|<file.adf>   also run a base version, report side by side (e.g. BASE=v2)
##                   RUBBLE=1  bench of the falling rubble (item 39)
##                   LASER=1  bench of the laser: test level laser, laser always on, button held, three balls
##                   DEMO=1  the demo   FRAMES=20000   SNAP=f1,f2 (snapshots)   KICK=<rom>
##                   AIM=1  the waiting ball on EASY (item 71: the aim trace), AIM=2 the same on NORMAL
##                   STACK=1  only the stack's high-water mark of the normal disk (intro, menu, demo, hall of fame)
##
## iOS (macOS only)
##   ios-build     build the app for the simulator (no signing) -> build/ios/simulator
##   ios-run       ios-build, then launch it in the simulator
##                   START=intro2|menu|game|demo|hiscore|hiscore-demo   skip the intros
##                   SIM="iPhone 17"                       simulator (default: newest iPhone Pro)
##                   DEVICE=1 | DEVICE="iPad (4)"          a real device instead of the simulator: build signed
##                                                         (needs port/ios/Local.xcconfig) -> build/ios/device;
##                                                         ios-run installs and launches it (1 = first paired one)
##   ios-project   generate port/ios/Crack.xcodeproj (then: open port/ios/Crack.xcodeproj)
##   ios-release   App Store build, signed (Apple Distribution, CRACK_IOS_PROFILE; Xcode 26+) -> build/ios/release/Crack.ipa
##                   UPLOAD=1   and upload it to App Store Connect / TestFlight (docs/BUILD.md "Signed iOS app")
.DEFAULT_GOAL := build
.PHONY: help setup check-tools build test check-assets converted lint clean desktop-build desktop-run macos-app web-build web-pages web-run \
	amiga-build amiga-run amiga-bench amiga-loadtest amiga-faulttest ios-build ios-run ios-project ios-release release level-report fit-player

# ORIGINAL=1: the scripts see CRACK_ORIGINAL=1. The assets are made by the scripts themselves (web.sh --assets in the
# desktop, iOS, Amiga and test builds), so no target needs another one first.
ifneq ($(filter-out 0,$(ORIGINAL)),)
export CRACK_ORIGINAL := 1
else
unexport CRACK_ORIGINAL
endif

START_ARG = $(if $(START),--start $(START))
TIMER_ARG = $(if $(TIMER),--timer $(TIMER))
# desktop-run: the game's start, the recording of the input, a replay (port/host/play_rec.h; the app runs in port/)
PLAY_ARGS = $(if $(STAGE),--stage $(STAGE)) $(if $(LEVEL),--level $(LEVEL)) $(if $(DIFF),--difficulty $(DIFF)) \
	$(if $(REC),--record $(CURDIR)/build/work/play) $(if $(REPLAY),--replay $(abspath $(REPLAY)))

help:
	@sed -n 's/^## \{0,1\}//p' $(firstword $(MAKEFILE_LIST))

setup:
	port/scripts/setup.sh

check-tools:
	@port/scripts/check_tools.sh

# one after the other, also with make -j: web-build makes the assets the others use
build:
	port/scripts/web.sh --build
	port/scripts/desktop.sh
	port/scripts/amiga.sh
ifeq ($(shell uname),Darwin)
	port/scripts/ios_build.sh
endif

test:
	port/scripts/test.sh

check-assets:
	port/scripts/check_assets.sh

lint:
	port/scripts/lint.sh

level-report:
	.buildtools/venv/bin/python -I port/tools/levels/level_report.py $(if $(STAGES),--stages $(STAGES)) $(if $(SEEDS),--seeds $(SEEDS)) $(if $(HUMAN),--human "$(HUMAN)") $(if $(NORMAL_K),--normal-k $(NORMAL_K))

fit-player:
	.buildtools/venv/bin/python -I port/tools/levels/fit_player.py

converted:
	port/scripts/converted.sh

clean: # only git-ignored files that the other targets build again
	rm -rf build port/ios/Crack.xcodeproj tools/*/__pycache__ port/tools/*/__pycache__

release:
	port/scripts/release.sh $(VERSION) $(if $(DRY),--dry-run)

desktop-build:
	port/scripts/desktop.sh

desktop-run:
	$(if $(REC),mkdir -p build/work/play)
	port/scripts/desktop.sh --run $(START_ARG) $(TIMER_ARG) $(PLAY_ARGS)

macos-app:
	port/scripts/macos_app.sh --dmg build/macos/crack.dmg

web-build:
	port/scripts/web.sh --build

web-pages:
	port/scripts/web.sh --pages

web-run:
	port/scripts/web.sh $(START_ARG) $(if $(PAGE),--page $(PAGE))

amiga-build:
	THREEBALL="$(THREEBALL)" port/scripts/amiga.sh

amiga-run:
	MODEL="$(MODEL)" KICK="$(KICK)" ADF="$(ADF)" FASTDISK="$(FASTDISK)" MOUSEVEL="$(MOUSEVEL)" THREEBALL="$(THREEBALL)" \
		port/scripts/amiga_run.sh

amiga-loadtest:
	KICK="$(KICK)" SPEED="$(SPEED)" FRAMES="$(FRAMES)" port/scripts/amiga_loadtest.sh

amiga-faulttest:
	.buildtools/venv/bin/python port/tools/amiga/faulttest.py $(KICK) $(CASES)

amiga-bench:
	FRAMES="$(FRAMES)" RUBBLE="$(RUBBLE)" LASER="$(LASER)" ENEMY="$(ENEMY)" DEMO="$(DEMO)" AIM="$(AIM)" STACK="$(STACK)" SNAP="$(SNAP)" BASE="$(BASE)" KICK="$(KICK)" port/scripts/amiga_bench.sh

ios-build:
ifneq ($(DEVICE),)
	DEVICE="$(DEVICE)" port/scripts/ios_device.sh --build-only
else
	port/scripts/ios_build.sh
endif

ios-run:
ifneq ($(DEVICE),)
	DEVICE="$(DEVICE)" port/scripts/ios_device.sh $(START_ARG)
else
	SIM="$(SIM)" port/scripts/ios_run.sh $(START_ARG)
endif

ios-release:
	port/scripts/ios_release.sh $(if $(UPLOAD),--upload)

ios-project:
	port/scripts/web.sh --assets
	cd port/ios && ../../.buildtools/xcodegen/bin/xcodegen generate
