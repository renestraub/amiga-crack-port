# Shared by desktop.sh and ctool.sh (sourced, not run): compiles the C core, port/host and the built-in data for this machine.
#   cbuild_core          -> CORE_OBJS: the objects of port/core/cg_*.c, port/host/*.c and the data (assets.c from port/assets)
#   cbuild_obj src.c obj.o [cflags...]   compile one file when it, a header of port/core, port/host or this script is newer
# Objects in build/work/cobj; run from port/.
CFLAGS_HOST="-O2 -std=c99 -ffp-contract=off -Wall -Wextra -Wno-unused-parameter"
COBJ=../build/work/cobj

cbuild_obj() {
    local src=$1 obj=$2; shift 2
    if [[ ! -f $obj || $src -nt $obj || scripts/cbuild.sh -nt $obj ]] || [[ -n $(find core host -name '*.h' -newer "$obj") ]]; then
        cc $CFLAGS_HOST -Icore -Ihost "$@" -c "$src" -o "$obj"
    fi
}

cbuild_core() {
    mkdir -p "$COBJ"
    python3 host/embed.py "$COBJ/assets.c"
    CORE_OBJS=()
    local src obj
    for src in core/cg_*.c host/*.c "$COBJ/assets.c"; do
        obj=$COBJ/$(basename "${src%.c}").o
        CORE_OBJS+=("$obj")
        cbuild_obj "$src" "$obj"
    done
}
