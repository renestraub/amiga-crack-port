# Crack - build entry points. The real work is in port/scripts/ (the GitHub workflow calls the same commands).
# `make` or `make help` prints the lines marked ## below; keep them up to date with the targets.
## Usage: make <target> [OPTION=value ...]
##
## General
##   help          this list (default target)
##   setup         one-time tool setup (Xcode check, Rust, Python venv, SDL2, XcodeGen, iOS simulator)
##   check-tools   report which required tools are present or missing (installs nothing)
##   build         build everything without running it: web pages, desktop app, iOS simulator app and
##                 iOS library (the iOS parts on macOS only; ios-device builds the signed app)
##   test          all Rust tests (core, screen flow, C interface) + the C header check
##   ffi-test      only the C header check
##   clean         remove all build output (build/, the Xcode project); keeps the tools in .tools/,
##                 port/ios/Local.xcconfig and the committed assets in port/assets/
##
## Desktop (macOS/Linux; C + SDL2, SDL2 built from source on first use)
##   desktop       build and run the desktop version -> build/macos or build/linux
##                   START=intro2|menu|game|demo|hiscore|coconut   skip the intros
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
##   ios-lib       Rust core for iOS -> build/ios/CrackCore.xcframework (device + simulator)
##   ios-lib-sim   the same, simulator only (faster)
##   ios-project   generate port/ios/Crack.xcodeproj (then: open port/ios/Crack.xcodeproj)
##   ios-sim       build the app for the simulator (no signing) -> build/ios/simulator
##   ios-run       ios-sim, then launch in the simulator
##                   SIM="iPhone 17"                           simulator (default: newest iPhone Pro)
##                   START=intro2|menu|game|demo|hiscore|coconut   skip the intros
##   ios-device    build signed, install and launch on a connected device (needs port/ios/Local.xcconfig)
##                   DEVICE="iPad (4)"                         device (default: first paired one)
##                   START=...                                 as for ios-run
.PHONY: help setup check-tools build test ffi-test clean desktop web web-build web-rebuild assets ios-lib ios-lib-sim ios-project ios-sim ios-run ios-device

help:
	@sed -n 's/^## \{0,1\}//p' $(firstword $(MAKEFILE_LIST))

setup:
	port/scripts/setup.sh

check-tools:
	@port/scripts/check_tools.sh

# one after the other, also with make -j: the Rust builds embed port/assets, and ios-sim leaves a simulator-only
# CrackCore.xcframework, so ios-lib (device + simulator) comes last
build:
	$(MAKE) web-build
	port/scripts/desktop.sh
ifeq ($(shell uname),Darwin)
	$(MAKE) ios-sim
	$(MAKE) ios-lib
endif

test: ffi-test
	cd port/rust && cargo test --release

ffi-test:
	port/scripts/ffi_test.sh

clean: # only git-ignored files that the other targets build again; never port/assets/ (committed, embedded by Rust)
	rm -rf build port/ios/Crack.xcodeproj port/tools/*/__pycache__

desktop:
	port/scripts/desktop.sh --run $(if $(START),--start $(START))

web:
	port/scripts/web.sh $(if $(START),--start $(START))

web-build:
	port/scripts/web.sh --build

assets:
	port/scripts/web.sh --assets

web-rebuild:
	port/scripts/web.sh --rebuild

ios-lib:
	port/scripts/ios_lib.sh

ios-lib-sim:
	port/scripts/ios_lib.sh sim

ios-project:
	cd port/ios && ../../.tools/xcodegen/bin/xcodegen generate

ios-sim:
	port/scripts/ios_build.sh

ios-run:
	port/scripts/ios_run.sh $(if $(START),--start $(START))

ios-device:
	port/scripts/ios_device.sh $(if $(START),--start $(START))
