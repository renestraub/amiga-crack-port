#!/usr/bin/env bash
# Builds the Rust core as a static library for iOS (phone + simulator) and packs it with the C header into
# build/ios/CrackCore.xcframework. Swift then uses it with `import CrackCore`.
#   port/scripts/ios_lib.sh                 both platforms (default)
#   port/scripts/ios_lib.sh sim             simulator only (also: iphonesimulator = Xcode's $PLATFORM_NAME)
#   port/scripts/ios_lib.sh device          phone only (also: iphoneos)
# Called by `make ios-lib` and by the "Build Rust core" step of the Xcode project (ios/project.yml).
set -euo pipefail
cd "$(dirname "$0")/.." # port/
target_os=16.0 # keep in step with ios/project.yml (deploymentTarget)

case "${1:-all}" in
    sim | iphonesimulator) targets=(aarch64-apple-ios-sim) ;;
    device | iphoneos) targets=(aarch64-apple-ios) ;;
    all) targets=(aarch64-apple-ios-sim aarch64-apple-ios) ;;
    *) echo "usage: $0 [all|sim|device]" >&2; exit 2 ;;
esac

for t in "${targets[@]}"; do
    # clean environment: inside Xcode, SDKROOT etc. point at the iOS SDK and would break cargo's host build scripts
    (cd rust && env -i HOME="$HOME" PATH="$HOME/.cargo/bin:/usr/bin:/bin:/usr/sbin:/sbin" TERM="${TERM:-dumb}" \
        IPHONEOS_DEPLOYMENT_TARGET="$target_os" cargo build -p crack-ffi --release --target "$t")
done

out=../build/ios
hdr=../build/work/ios_include
mkdir -p "$out" "$hdr"
cp rust/crack-ffi/include/crack.h "$hdr/"
cat > "$hdr/module.modulemap" <<'EOF'
module CrackCore {
    header "crack.h"
    export *
}
EOF

args=()
for t in "${targets[@]}"; do
    args+=(-library "../build/work/cargo/$t/release/libcrack_ffi.a" -headers "$hdr")
done
rm -rf "$out/CrackCore.xcframework"
xcodebuild -create-xcframework "${args[@]}" -output "$out/CrackCore.xcframework" >/dev/null
echo "build/ios/CrackCore.xcframework (${targets[*]})"
