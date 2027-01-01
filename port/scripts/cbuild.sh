# shellcheck shell=bash
# Shared by desktop.sh and ctool.sh (sourced, not run): compiles the C core, port/host and the built-in data for this machine.
#   cbuild_core          -> CORE_OBJS: the objects of port/core/cg_*.c, port/host/*.c and the data (assets.c from build/assets)
#   cbuild_obj src.c obj.o [cflags...]   compile one file when it, a header of port/core, port/host or this script is newer
# Objects in build/work/cobj; run from port/.
# macOS: universal objects (clang compiles arm64 and x86_64 into one file; the desktop app links with $ARCH_FLAGS too),
# running on macOS 11 and later (the SDL build, scripts/sdl.sh, uses the same target)
ARCH_FLAGS=
if [[ $(uname -s) == Darwin ]]; then
    ARCH_FLAGS="-arch arm64 -arch x86_64"
    export MACOSX_DEPLOYMENT_TARGET=11.0
fi
# -Werror (René 2027-01-01): a warning stops the build (GCC on Linux sees more than the Mac's clang)
CFLAGS_HOST="-O2 -std=c99 -ffp-contract=off -Wall -Wextra -Werror -Wno-unused-parameter $ARCH_FLAGS"
COBJ=../build/work/cobj
# CBUILD_SANITIZE=1 (make test): AddressSanitizer + UndefinedBehaviorSanitizer, stop at the first report; this
# machine's architecture only, objects in build/work/cobj-asan (link with $SANITIZE_FLAGS)
SANITIZE_FLAGS=
if [[ ${CBUILD_SANITIZE:-} == 1 ]]; then
    SANITIZE_FLAGS="-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer"
    CFLAGS_HOST="-O1 -g -std=c99 -ffp-contract=off -Wall -Wextra -Werror -Wno-unused-parameter $SANITIZE_FLAGS"
    COBJ=../build/work/cobj-asan
fi

cbuild_obj() {
    local src=$1 obj=$2; shift 2
    if [[ ! -f $obj || $src -nt $obj || scripts/cbuild.sh -nt $obj ]] || [[ -n $(find core host -name '*.h' -newer "$obj") ]]; then
        # shellcheck disable=SC2086 # CFLAGS_HOST: a list of flags, split on purpose
        cc $CFLAGS_HOST -Icore -Ihost "$@" -c "$src" -o "$obj"
    fi
}

# the build version as $COBJ/version.c -> $COBJ/version.o (host/version.h); the file is rewritten only when the
# version changes, so the object is rebuilt only then
cbuild_version() {
    mkdir -p "$COBJ"
    local v c
    v=$(scripts/version.sh)
    c="const char crack_version[] = \"$v\";"
    [[ -f $COBJ/version.c && $(cat "$COBJ/version.c") == "$c" ]] || echo "$c" >"$COBJ/version.c"
    cbuild_obj "$COBJ/version.c" "$COBJ/version.o"
}

cbuild_core() {
    mkdir -p "$COBJ"
    scripts/web.sh --assets >&2 # build/assets (not in git): made or brought up to date first
    python3 host/embed.py "$COBJ/assets.c"
    CORE_OBJS=()
    local src obj
    for src in core/cg_*.c host/*.c "$COBJ/assets.c"; do
        obj=$COBJ/$(basename "${src%.c}").o
        CORE_OBJS+=("$obj")
        cbuild_obj "$src" "$obj"
    done
}
