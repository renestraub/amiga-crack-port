#!/usr/bin/env bash
# HTML version: regenerate the assets whose sources changed, build build/web, serve it and open it in the browser.
#   port/scripts/web.sh                 build, serve on http://localhost:8000/, open the app (/app/: the C core, WASM)
#   port/scripts/web.sh --start menu    the app from a screen: intro2 | menu | game | demo | hiscore (as the
#                                       desktop / iOS START; /app/?start=...)
#   port/scripts/web.sh --page flow     a page of the HTML reference instead: flow | game | intro2 | menu |
#                                       hiscore | coconut (the original's coconut game: only here, v2 has none)
#   port/scripts/web.sh --build         only build, no server
#   port/scripts/web.sh --pages         build, then the GitHub Pages site build/pages (only the app; make web-pages,
#                                       .github/workflows/pages.yml)
#   port/scripts/web.sh --assets        only make the assets that changed (build/assets), no web build; also run
#                                       by the desktop, iOS, Amiga and test builds before they use the assets
#   port/scripts/web.sh --all-assets    make all assets, no web build (make check-assets)
#   port/scripts/web.sh --setup         only create the Python environment for the asset generators (.buildtools/venv)
#   PORT=8080 port/scripts/web.sh       another port
# Assets (build/assets, not in git): a component is made again when it is missing or when the hash of its sources
# (generator, converted/ files, the edited copies in custom/) differs from the last time
# (build/work/assets/<component>.sha). The web build itself needs only Python. Called by `make web-run`, `make web-build`, `make build`.
#   CRACK_ORIGINAL=1 (make ... ORIGINAL=1): the original version, from converted/ only (custom/ is ignored), into
#   build/original/assets instead of build/assets; build/web is built from there.
set -euo pipefail
cd "$(dirname "$0")/../.." # project root
say() { printf '\033[1m==> %s\033[0m\n' "$*"; }
fail() { printf '\033[31merror:\033[0m %s\n' "$*" >&2; exit 1; }

mode=serve start="" page=""
while [[ $# -gt 0 ]]; do
    case $1 in
        --start) start=${2:?--start needs a screen}; shift ;;
        --page) page=${2:?--page needs a page}; shift ;;
        --build) mode=build ;;
        --pages) mode=pages ;;
        --assets) mode=assets ;;
        --all-assets) mode=all-assets ;;
        --setup) mode=setup ;;
        *) fail "unknown argument: $1" ;;
    esac
    shift
done
PORT=${PORT:-8000}

# --- Python for the generators (numpy + pillow, pinned in tools/requirements.txt), kept in .buildtools/venv
# (git-ignored); installed again when the requirements file changes (its hash is kept in the venv)
VENV=.buildtools/venv REQ=tools/requirements.txt
req_hash() { shasum "$REQ" | cut -d' ' -f1; }
python_env() {
    if [[ -x $VENV/bin/python && "$(cat $VENV/requirements.sha 2>/dev/null)" == "$(req_hash)" ]]; then PY=$VENV/bin/python; return; fi
    say "Python environment for the asset generators ($VENV: $REQ)"
    command -v python3 >/dev/null || fail "python3 not found"
    [[ -x $VENV/bin/python ]] || python3 -m venv $VENV
    $VENV/bin/python -m pip install -q --disable-pip-version-check --require-hashes -r "$REQ"
    req_hash >$VENV/requirements.sha
    PY=$VENV/bin/python
}
if [[ $mode == setup ]]; then python_env; $PY -I -c 'import numpy, PIL; print("numpy", numpy.__version__, "pillow", PIL.__version__)'; exit; fi

# --- assets: component | generator | sources (globs; the generator and assetlib.py are added below). The generators
# read converted/ only (made by `make converted`, port/scripts/converted.sh)
G=converted/gfx
components=(
  "game|tools/assets/make_game.py|converted/tables/game.json converted/stages/Stage_?.json tools/assets/levels.py tools/assets/test_levels/*.json $G/Back.png $G/gfx.json converted/bin/Bahn.bin converted/data/frame_data.json converted/data/frame_index.png converted/data/font.bin converted/sound/*.wav converted/data/hiscore_data.jsonc art/game_pic*.png art/game_frame.png art/game_lives.png art/demo_level.json art/stages/*.json art/enemy_*.png tools/assets/enemies.json tools/assets/bonus_sym.py"
  "menu|tools/assets/make_menu.py|$G/MenuGfx.png $G/gfx.json converted/data/font.bin converted/data/menu_copper.json art/menu_stone.png art/menu_font.png art/menu_font.json art/menu_small_font.png art/menu_small_font.json tools/assets/bonus_sym.py converted/data/frame_data.json $G/Back.png art/enemy_*.png tools/assets/enemies.json"
  "hiscore|tools/assets/make_hiscore.py|converted/tables/hiscore.json $G/HiBobs.png $G/gfx.json converted/data/hi_index.png converted/data/hiscore_data.jsonc art/hiscore_sky.json art/hiscore_water.json art/hiscore_pic.png"
  "intro2|tools/assets/make_intro2.py|converted/tables/intro2.json $G/HiBobs.png $G/Intro2_Gfx.png $G/Intro2_Gfx2.png $G/gfx.json converted/bin/maske.bin converted/bin/Music.bin converted/sound/music_song?.mp3 art/intro2_scroll.json"
  "coconut|tools/assets/make_coconut.py|converted/tables/coconut.json $G/CCNBobs.png $G/CCNDigits.png $G/CCNGfx.png $G/gfx.json"
)
original=""
[[ ${CRACK_ORIGINAL:-0} != 0 ]] && original=1
custom=() # the edited copies (custom/<path> replaces converted/<path>, tools/assets/assetlib.py src())
if [[ ! $original ]]; then
    while IFS= read -r f; do custom+=("$f"); done < <(find custom -type f ! -name '.*' ! -path custom/README.md 2>/dev/null | sort)
fi
if [[ ${#custom[@]} -gt 0 ]]; then
    [[ ${PY:-} ]] || python_env
    say "custom/: ${#custom[@]} edited file(s) replace converted/"
    "$PY" -I tools/assets/assetlib.py --check-custom || fail "custom/: see above (docs/BUILD.md, \"Edited graphics\")"
fi
if [[ $original ]]; then
    out=build/original/assets stamps=build/work/original/stamps
    say "original version: converted/ only -> $out"
else
    out=build/assets stamps=build/work/assets
fi
mkdir -p "$stamps"
built=0
for p in "${components[@]}"; do
    IFS='|' read -r name gen srcs <<<"$p"
    # shellcheck disable=SC2206 # the globs are meant to expand
    files=($gen tools/assets/assetlib.py $srcs ${custom[@]+"${custom[@]}"})
    for f in "${files[@]}"; do
        [[ -e $f ]] || fail "$name: source missing: $f"
    done
    extra=""
    [[ $name == game ]] && extra="CRACK_TEST_BONUS=${CRACK_TEST_BONUS:-} CRACK_TEST_LEVEL=${CRACK_TEST_LEVEL:-}" # test patches change the stage files
    hash=$( { shasum "${files[@]}"; echo "$extra"; } | shasum | cut -d' ' -f1)
    stamp=$stamps/$name.sha
    if [[ $mode != all-assets && -f $out/$name/manifest.json ]]; then
        [[ -f $stamp && $(cat "$stamp") == "$hash" ]] && continue
    fi
    [[ ${PY:-} ]] || python_env
    say "assets: $out/$name ($gen)"
    "$PY" -I "$gen" >/dev/null
    echo "$hash" >"$stamp"
    built=$((built + 1))
done
[[ $built -gt 0 ]] && echo "$built component(s) made in $out"
# the app icons from art/icon.png (tools/assets/make_icons.py: build/work/icons, the iOS asset catalog in
# build/work/ios; the same for the original version, not part of build/assets)
icon_files=(tools/assets/make_icons.py art/icon.png)
hash=$(shasum "${icon_files[@]}" | shasum | cut -d' ' -f1)
if [[ $mode == all-assets || ! -f build/work/icons/favicon-32.png || ! -f build/work/ios/Assets.xcassets/AppIcon.appiconset/icon_1024.png ||
      "$(cat build/work/icons.sha 2>/dev/null)" != "$hash" ]]; then
    [[ ${PY:-} ]] || python_env
    say "icons: build/work/icons, build/work/ios/Assets.xcassets (tools/assets/make_icons.py)"
    "$PY" -I tools/assets/make_icons.py >/dev/null
    echo "$hash" >build/work/icons.sha
fi
[[ $mode == assets || $mode == all-assets ]] && exit 0
command -v python3 >/dev/null || fail "python3 not found"
python3 -I port/tools/web/build_web.py ${mode/#pages/--pages}
[[ $mode == serve ]] || exit 0

# --- serve and open
if [[ $page ]]; then   # a page of the HTML reference
    case $page in
        flow) path=/ ;;
        game) path=/game/game_demo.html ;;
        intro2|menu|hiscore|coconut) path=/$page/ ;;
        *) fail "unknown page '$page' (flow game intro2 menu hiscore coconut)" ;;
    esac
else                  # the app (port/web/app: the C core in WebAssembly)
    case $start in
        "") path=/app/ ;;
        intro2|menu|game|demo|hiscore|hiscore-demo) path="/app/?start=$start" ;;
        *) fail "unknown screen '$start' (intro2 menu game demo hiscore hiscore-demo)" ;;
    esac
fi
url=http://localhost:$PORT$path
opener=open; command -v open >/dev/null || opener=xdg-open
# A server already on the port: ours from this checkout (it serves build/web from the disk, so a new build shows
# without a restart) is used again; ours from another checkout / worktree is stopped and started here; anything else
# is an error with its name (no Python "address already in use" traceback).
pid=$(lsof -nP -iTCP:"$PORT" -sTCP:LISTEN -t 2>/dev/null | head -1 || true)
if [[ $pid ]]; then
    cmd=$(ps -o command= -p "$pid" 2>/dev/null || true)
    cwd=$(lsof -a -p "$pid" -d cwd -Fn 2>/dev/null | sed -n 's/^n//p' || true)
    if [[ $cmd == *http.server*build/web* && $cwd == "$PWD" ]]; then
        say "already served on port $PORT (process $pid): $url"
        $opener "$url"
        exit 0
    elif [[ $cmd == *http.server*build/web* ]]; then
        say "stopping the web server of $cwd on port $PORT (process $pid)"
        kill "$pid"
        for _ in $(seq 30); do kill -0 "$pid" 2>/dev/null || break; sleep 0.1; done
    else
        fail "port $PORT is used by another program (process $pid: ${cmd%% *}); stop it or use PORT=8080"
    fi
fi
say "serving build/web/ on http://localhost:$PORT/ (Ctrl+C stops): $url"
(sleep 1 && $opener "$url") &
# no-store: the browser would otherwise keep crack.wasm and the assets of an earlier build (no request at all).
# Quiet: no traceback for a connection the browser dropped, none for Ctrl+C, one line if the port is taken.
exec python3 -c '
import errno, functools, http.server, sys
class H(http.server.SimpleHTTPRequestHandler):
    def end_headers(self):
        self.send_header("Cache-Control", "no-store")
        super().end_headers()
class S(http.server.ThreadingHTTPServer):
    def handle_error(self, request, client_address):
        if not isinstance(sys.exc_info()[1], (ConnectionError, TimeoutError)):
            super().handle_error(request, client_address)
try:
    S(("127.0.0.1", int(sys.argv[1])), functools.partial(H, directory="build/web")).serve_forever()
except KeyboardInterrupt:
    print("\nweb server stopped")
except OSError as e:
    if e.errno != errno.EADDRINUSE:
        raise
    sys.exit(f"error: port {sys.argv[1]} is already in use (PORT=8080 for another one)")
' "$PORT"
