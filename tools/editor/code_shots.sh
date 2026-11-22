#!/bin/bash
# Pictures of the editor's Code tab (task 222b): problems underlined, hover docs, completion, clangd, Problems.
#
#   tools/editor/code_shots.sh [OUT_DIR] [GAME_BINARY]
#
# OUT_DIR defaults to showcase/editor/task222b, GAME_BINARY to build/bin/games/kke_demo (the editor is the
# showcase game with KKE_EDITOR=1). Uses the files in tools/editor/code_proof (each has a mistake on purpose).
# Without a display it runs under xvfb-run. clangd on PATH adds the C++ errors; without it those pictures show
# only the engine's own checks.
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$ROOT/showcase/editor/task222b}
BIN=${2:-$ROOT/build/bin/games/kke_demo}
# Absolute from here on: the run changes folder, and OUT and BIN may have been given relative to where you are.
OUT=$(realpath -m "$OUT")
BIN=$(realpath -m "$BIN")
P=$ROOT/tools/editor/code_proof
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
export KKE_MAIN_MENU=0 KKE_SKIP_INTRO=1 KKE_EDITOR=1 KKE_FIXED_DT=60
run() { # name files run frame
    local name=$1 files=$2 steps=$3 frame=$4
    if [ -n "${ONLY:-}" ] && [[ " $ONLY " != *" ${name%%-*} "* ]]; then return; fi # ONLY="10 11": just those pictures
    local x=""
    [ -z "${DISPLAY:-}" ] && x="xvfb-run -a -s '-screen 0 1920x1080x24'"
    if [ "$frame" = 0 ]; then # the steps take the picture (shot=) and quit (app.quit) themselves, after waiting
        (cd "$(dirname "$BIN")" && KKE_EDITOR_CODE="$files" KKE_EDITOR_RUN="${steps//@OUT@/$OUT/$name.png}" \
            eval timeout -k 5 600 $x "$BIN" > "$OUT/$name.log" 2>&1)
    else
        (cd "$(dirname "$BIN")" && KKE_EDITOR_CODE="$files" KKE_EDITOR_RUN="$steps" KKE_SHOTS="$frame:$OUT/$name.png" \
            KKE_QUIT_AT_FRAME=$((frame + 3)) eval timeout -k 5 600 $x "$BIN" > "$OUT/$name.log" 2>&1)
    fi
    echo "$name: $( [ -f "$OUT/$name.png" ] && echo "$OUT/$name.png" || echo "no picture, see $OUT/$name.log")"
}
run 1-lua-problems     "$P/enemy.lua"   "code.hover=3:12"                         120
run 2-lua-hover-api    "$P/enemy.lua"   "code.hover=2:24"                         120
run 3-lua-complete     "$P/enemy.lua"   "code.goto=12:1,code.type=physics.bo"     120
run 4-json-error       "$P/level.json"  ""                                        120
run 5-rml-error        "$P/hud.rml"     "code.hover=7:46"                         120
run 6-rcss-yaml-error  "$P/settings.yaml;$P/hud.rcss" ""                          120
run 7-cpp-clangd       "$P/Player.cpp"  "code.goto=12:20,code.hover=12:28"        400
run 8-cpp-complete     "$P/Player.cpp"  "code.goto=14:1,code.type=    kke::AnimPl" 300
run 9-problems-panel   "$P/enemy.lua;$P/level.json;$P/hud.rml;$P/hud.rcss;$P/Player.cpp" "problems.checkScripts,view.problems" 400
# Quick fixes (158-30): line 3's physics.boxx has a lightbulb in the gutter; code.fix applies it (as a click or Ctrl+.).
run 10-lua-lightbulb   "$P/enemy.lua"   "code.goto=3:1"                           120
run 11-lua-fixed       "$P/enemy.lua"   "code.goto=3:1,90:code.fix="              160
# lua-language-server (158-30): with it installed, line 14's chase shows LuaLS's own hover ("function chase(speed)"), and
# its problems join the Problems list; the status bar says "lua-language-server on". Without it the picture shows the
# built-in checker only.
# code.waitServer holds the steps after it until lua-language-server has loaded the workspace (its "Workspace loading"
# progress is over and its first problems are in; at most 2 minutes), so the hover asks a server that knows the file.
run 12-luals-hover     "$P/enemy.lua"   "30:code.waitServer,40:code.hover=14:4,160:shot=@OUT@,200:app.quit" 0
# The Lua console (158-30): three lines run in the game as typed there; the third is a mistake on purpose (red).
KKE_EDITOR_TALL=1 run 13-lua-console "" '60:console=print("camera at"\c camera.position()),70:console=print(1 + 1),80:console=oops()' 140
# Live pages (task 222): first_lua_game's HUD page, copied, open in the Code view; "Total " typed before Score and saved:
# the script that showed it runs again (the Output says so) and the game's HUD reads "Total Score". The copy shows the HUD
# at any distance from the stand, so it is on screen without walking there.
LIVE=$(mktemp -d)
cp -r "$ROOT/games/first_lua_game/scripts/." "$LIVE/"
sed -i 's/^local SHOW_HUD_METRES = .*/local SHOW_HUD_METRES = 1e6/' "$LIVE/targets.lua"
KKE_SCRIPTS_DIR="$LIVE" run 14-rml-live "$LIVE/targets_hud.rml" "code.goto=28:15,code.type=Total ,100:code.save,130:workspace.scene,140:view.output" 200
rm -rf "$LIVE"
