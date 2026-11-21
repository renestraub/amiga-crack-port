# Crack - build entry points. The real work is in scripts/ (the GitHub workflow calls the same commands).
#   make setup        one-time tool setup (Xcode check, Rust, XcodeGen, iOS simulator)
#   make test         Rust tests (core, screen flow, C interface) + the C header check
#   make desktop      run the desktop version (macOS/Linux/Windows)
#   make ios-lib      Rust core for iOS -> ios/build/CrackCore.xcframework (phone + simulator)
#   make ios-sim      build the iOS app for the simulator (no signing)
#   make ios-run      ios-sim, then start the simulator and launch Crack (SIM="iPhone 17" picks a device,
#                     START=demo skips the intros: intro2|menu|game|demo|hiscore)
#   make ios-device   build signed, install and launch on a connected iPhone (needs ios/Local.xcconfig;
#                     DEVICE="name" picks one, START=demo as for ios-run)
#   make ios-project  generate ios/Crack.xcodeproj (to work in Xcode: open ios/Crack.xcodeproj)
.PHONY: setup test ffi-test desktop ios-lib ios-lib-sim ios-project ios-sim ios-run ios-device

setup:
	scripts/setup.sh

test: ffi-test
	cd rust && cargo test --release

ffi-test:
	scripts/ffi_test.sh

desktop:
	cd rust && cargo run -p crack --release

ios-lib:
	scripts/ios_lib.sh

ios-lib-sim:
	scripts/ios_lib.sh sim

ios-project:
	cd ios && ../.tools/xcodegen/bin/xcodegen generate

ios-sim:
	scripts/ios_build.sh

ios-run:
	scripts/ios_run.sh $(if $(START),--start $(START))

ios-device:
	scripts/ios_device.sh $(if $(START),--start $(START))
