#!/usr/bin/env bash
# HTML version: regenerate the pages whose sources changed, serve port/web/ and open it in the browser.
#   port/scripts/web.sh                 build if needed, serve on http://localhost:8000/, open the game flow
#   port/scripts/web.sh --start game    open one page: flow (default) | game | intro1 | intro2 | menu | hiscore | coconut
#   port/scripts/web.sh --build         only build (if needed), no server
#   port/scripts/web.sh --rebuild       regenerate all pages, no server
#   port/scripts/web.sh --setup         only create the Python environment for the generators (.tools/venv)
#   PORT=8080 scripts/web.sh       another port
# A page is rebuilt when the hash of its sources (template, generator, data files) differs from the last build
# (.tools/web/<page>.sha). Without a stamp (fresh clone) the committed pages count as up to date as long as
# git shows no local changes in their sources. Called by `make web` / `make web-build`.
set -euo pipefail
cd "$(dirname "$0")/../.." # project root
say() { printf '\033[1m==> %s\033[0m\n' "$*"; }
fail() { printf '\033[31merror:\033[0m %s\n' "$*" >&2; exit 1; }

mode=serve start=flow
while [[ $# -gt 0 ]]; do
    case $1 in
        --start) start=${2:?--start needs a page}; shift ;;
        --build) mode=build ;;
        --rebuild) mode=rebuild ;;
        --setup) mode=setup ;;
        *) fail "unknown argument: $1" ;;
    esac
    shift
done
PORT=${PORT:-8000}

# --- Python for the generators (numpy + pillow), kept in .tools/venv (git-ignored)
VENV=.tools/venv
py_ok() { "$1" -I -c 'import numpy, PIL' >/dev/null 2>&1; }
python_env() {
    if [[ -x $VENV/bin/python ]] && py_ok $VENV/bin/python; then PY=$VENV/bin/python; return; fi
    say "Python environment for the page generators ($VENV: numpy, pillow)"
    command -v python3 >/dev/null || fail "python3 not found"
    python3 -m venv $VENV
    $VENV/bin/python -m pip install -q --disable-pip-version-check numpy pillow
    PY=$VENV/bin/python
}
if [[ $mode == setup ]]; then python_env; $PY -I -c 'import numpy, PIL; print("numpy", numpy.__version__, "pillow", PIL.__version__)'; exit; fi

# --- pages: name | generator | sources (globs; generator, template and port/tools/web/webassets.py are added below)
A=converted/disk/Crack
pages=(
  "game|port/tools/web/make_game_anim.py|port/templates/game_anim_template.html amiga/source/game.s $A/Stage_*.raw amiga/data/Stages/Stage_F amiga/data/Stages/Stage_G $A/BackPic*.dec amiga/data/Gfx/Back converted/data/frame_data.json converted/data/frame_index.png converted/data/font.bin converted/sound/effects/*.wav converted/data/hiscore_data.jsonc"
  "menu|port/tools/web/make_menu_web.py|port/templates/menu_template.html $A/MenuGfx.dec converted/data/font.bin converted/data/menu_copper.json"
  "hiscore|port/tools/web/make_hiscore_web.py|port/templates/hiscore_template.html amiga/source/game.s $A/HiBobs.dec converted/data/hi_index.png converted/data/hiscore_data.jsonc"
  "intro1|port/tools/web/make_intro1_web.py|port/templates/intro1_template.html amiga/source/intro1.S $A/Intro1_Bobs.dec $A/Intro1_Gfx.dec"
  "intro2|port/tools/web/make_intro2_web.py|port/templates/intro1_template.html port/templates/intro2_template.html amiga/source/intro2.S $A/HiBobs.dec $A/Intro2_Gfx.raw $A/Intro2_Gfx2.raw amiga/data/Gfx/Maske converted/sound/music/*.wav"
  "coconut|port/tools/web/make_coconut_web.py|port/templates/coconut_template.html amiga/source/game.s $A/CCNBobs.dec $A/CCNDigits.raw $A/CCNGfx.dec"
)
mkdir -p .tools/web
built=0
for p in "${pages[@]}"; do
    IFS='|' read -r name gen srcs <<<"$p"
    # shellcheck disable=SC2086 # the globs are meant to expand
    files=($gen port/tools/web/webassets.py $srcs)
    missing=""
    for f in "${files[@]}"; do
        [[ -e $f ]] && continue
        git check-ignore -q -- "$f" 2>/dev/null || fail "$name: source missing: $f"
        missing=$f
    done
    if [[ $missing ]]; then # git-ignored source (_backup/), absent on a fresh clone: the committed page is used
        printf '\033[33mwarning:\033[0m port/web/%s not rebuilt: %s is not in git; the committed page stays\n' "$name" "$missing" >&2
        continue
    fi
    extra=""
    [[ $name == game ]] && extra="CRACK_TEST_BONUS=${CRACK_TEST_BONUS:-}" # bonus test patch changes the stage files
    hash=$( { shasum "${files[@]}"; echo "$extra"; } | shasum | cut -d' ' -f1)
    stamp=.tools/web/$name.sha
    if [[ $mode != rebuild ]]; then
        [[ -f $stamp && $(cat "$stamp") == "$hash" ]] && continue
        if [[ ! -f $stamp && -z ${extra#*=} && -z $(git status --porcelain -- "${files[@]}" "port/web/$name" 2>/dev/null) ]]; then
            echo "$hash" >"$stamp"; continue # fresh clone: the committed page matches its committed sources
        fi
    fi
    [[ ${PY:-} ]] || python_env
    if [[ $name == intro2 ]] && ! command -v ffmpeg >/dev/null; then
        printf '\033[33mwarning:\033[0m port/web/intro2 not rebuilt: needs ffmpeg (brew install ffmpeg); the old page stays\n' >&2
        continue
    fi
    say "build port/web/$name ($gen)"
    "$PY" -I "$gen" >/dev/null
    echo "$hash" >"$stamp"
    built=$((built + 1))
done
[[ $built -gt 0 ]] && echo "$built page(s) rebuilt; the Rust apps embed port/web/*/assets: rebuild them too (make desktop, make ios-lib)"
[[ $mode == serve ]] || exit 0

# --- serve and open
case $start in
    flow) path=/ ;;
    game) path=/game/game_demo.html ;;
    intro1|intro2|menu|hiscore|coconut) path=/$start/ ;;
    *) fail "unknown page '$start' (flow game intro1 intro2 menu hiscore coconut)" ;;
esac
url=http://localhost:$PORT$path
opener=open; command -v open >/dev/null || opener=xdg-open
if curl -sf "http://localhost:$PORT/index.html" 2>/dev/null | grep -q 'CRACK - game flow'; then
    say "already served on port $PORT: $url"
    $opener "$url"
    exit 0
fi
say "serving port/web/ on http://localhost:$PORT/ (Ctrl+C stops): $url"
(sleep 1 && $opener "$url") &
exec python3 -m http.server "$PORT" --bind 127.0.0.1 -d port/web
