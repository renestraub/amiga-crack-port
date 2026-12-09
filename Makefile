# Crack - build entry points. The real work is in port/scripts/ (the GitHub workflow calls the same commands).
# `make` or `make help` prints the lines marked ## below; keep them up to date with the targets.
## Usage: make <target> [OPTION=value ...]
##
## General
##   help          this list (default target)
##   setup         one-time tool setup (Xcode check, Python venv, SDL2, wasi-sdk, Amiga tools, XcodeGen,
##                 iOS simulator)
##   check-tools   report which required tools are present or missing (installs nothing)
##   build         build everything without running it: web pages, desktop app, Amiga disk, iOS simulator app
##                 (the iOS part on macOS only; ios-device builds the signed app)
##   test          the C core's host tests (screens, flow, the iOS app's C interface)
##   check-assets  regenerate all assets and fail if they differ from the committed port/assets, or if the
##                 original version differs from tools/assets/original.sha256
##   converted     make converted/ from the original (amiga/data, amiga/source): the generators' input;
##                 by hand when the original or a converter changes, then make web-build / make build
##                 (edited copies go to custom/, same paths; they replace the converted files)
##
##   ORIGINAL=1    with build, web*, assets, desktop, amiga, ios-*: the original version, from converted/ only
##                 (custom/ ignored; assets in build/work/original/assets, the apps in the usual places)
##   clean         remove all build output (build/, the Xcode project); keeps the tools in .buildtools/,
##                 port/ios/Local.xcconfig and the committed assets in port/assets/
##
## Desktop (macOS/Linux; C + SDL2, SDL2 built from source on first use)
##   desktop       build and run the desktop version -> build/macos or build/linux
##                   START=intro2|menu|game|demo|hiscore|coconut   skip the intros
##
## Amiga
##   amiga         build the Amiga version -> build/amiga/crack.adf (vasm, vlink, vbcc built into .buildtools/ first)
##
## HTML version
##   web           web-build, then serve build/web/ and open the browser (Ctrl+C stops)
##                   START=flow|game|intro1|intro2|menu|hiscore|coconut   page to open (default flow)
##                   PORT=8080                                            server port (default 8000)
##   web-build     regenerate changed assets, build the pages -> build/web
##   web-rebuild   regenerate all assets, build the pages
##   assets        only regenerate the changed assets (port/assets, used by all apps)
##                   CRACK_TEST_BONUS=all|"col:type,..."   (web, web-build, web-rebuild, assets) test bonus bricks
##                                                         in Stage A level 1
##
## iOS
##   ios-project   generate port/ios/Crack.xcodeproj (then: open port/ios/Crack.xcodeproj)
##   ios-sim       build the app for the simulator (no signing) -> build/ios/simulator
##   ios-run       ios-sim, then launch in the simulator
##                   SIM="iPhone 17"                           simulator (default: newest iPhone Pro)
##                   START=intro2|menu|game|demo|hiscore|coconut   skip the intros
##   ios-device    build signed, install and launch on a connected device (needs port/ios/Local.xcconfig)
##                   DEVICE="iPad (4)"                         device (default: first paired one)
##                   START=...                                 as for ios-run
.PHONY: help setup check-tools build test check-assets converted amiga clean desktop web web-build web-rebuild assets ios-project ios-sim ios-run ios-device

# ORIGINAL=1: the scripts see CRACK_ORIGINAL=1; the app builds regenerate the original assets first (they are not
# committed, unlike port/assets)
ifneq ($(filter-out 0,$(ORIGINAL)),)
export CRACK_ORIGINAL := 1
ORIGINAL_ASSETS := assets
else
unexport CRACK_ORIGINAL
endif

help:
	@sed -n 's/^## \{0,1\}//p' $(firstword $(MAKEFILE_LIST))

setup:
	port/scripts/setup.sh

check-tools:
	@port/scripts/check_tools.sh

# one after the other, also with make -j: the desktop and iOS builds embed port/assets
build:
	$(MAKE) web-build
	port/scripts/desktop.sh
	port/scripts/amiga.sh
ifeq ($(shell uname),Darwin)
	$(MAKE) ios-sim
endif

test:
	port/scripts/test.sh

check-assets:
	port/scripts/check_assets.sh

converted:
	port/scripts/converted.sh

amiga: $(ORIGINAL_ASSETS)
	port/scripts/amiga.sh

clean: # only git-ignored files that the other targets build again; never port/assets/ (committed, embedded by the apps)
	rm -rf build port/ios/Crack.xcodeproj tools/*/__pycache__ port/tools/*/__pycache__

desktop: $(ORIGINAL_ASSETS)
	port/scripts/desktop.sh --run $(if $(START),--start $(START))

web:
	port/scripts/web.sh $(if $(START),--start $(START))

web-build:
	port/scripts/web.sh --build

assets:
	port/scripts/web.sh --assets

web-rebuild:
	port/scripts/web.sh --rebuild

ios-project:
	cd port/ios && ../../.buildtools/xcodegen/bin/xcodegen generate

ios-sim: $(ORIGINAL_ASSETS)
	port/scripts/ios_build.sh

ios-run: $(ORIGINAL_ASSETS)
	port/scripts/ios_run.sh $(if $(START),--start $(START))

ios-device: $(ORIGINAL_ASSETS)
	port/scripts/ios_device.sh $(if $(START),--start $(START))
