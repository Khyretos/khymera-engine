#!/bin/bash
# Pictures of the editor's views (the left icon bar: Scene, Code, Graph, Procedural, Animation, Assets, UI).
#
#   tools/editor/view_shots.sh [OUT_DIR] [GAME_BINARY]
#
# OUT_DIR defaults to showcase/editor/views, GAME_BINARY to build/bin/games/kke_demo (the showcase game with
# KKE_EDITOR=1). Each picture opens one view through KKE_EDITOR_RUN (the workspace.* commands). The Code
# pictures use tools/editor/code_proof (files with mistakes on purpose). Without a display it runs under xvfb-run.
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$ROOT/showcase/editor/views}
BIN=$(realpath "${2:-$ROOT/build/bin/games/kke_demo}")
P=$ROOT/tools/editor/code_proof
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
export KKE_MAIN_MENU=0 KKE_SKIP_INTRO=1 KKE_EDITOR=1 KKE_FIXED_DT=60
run() { # name files steps frame
    local name=$1 files=$2 steps=$3 frame=$4
    local x=""
    [ -z "${DISPLAY:-}" ] && x="xvfb-run -a -s '-screen 0 1920x1080x24'"
    (cd "$(dirname "$BIN")" && KKE_EDITOR_CODE="$files" KKE_EDITOR_RUN="$steps" KKE_SHOTS="$frame:$OUT/$name.png" \
        KKE_QUIT_AT_FRAME=$((frame + 3)) eval timeout -k 5 600 $x "$BIN" > "$OUT/$name.log" 2>&1)
    echo "$name: $( [ -f "$OUT/$name.png" ] && echo "$OUT/$name.png" || echo "no picture, see $OUT/$name.log")"
}
run 1-scene        ""               "workspace.scene"                                       120
run 2-code-lua     "$P/enemy.lua"   "code.hover=3:12"                                       120
run 3-code-typing  "$P/enemy.lua"   "code.goto=12:1,code.type=physics.bo"                   120
run 4-code-tabs    "$P/enemy.lua;$P/level.json;$P/hud.rml;$P/Player.cpp" "code.goto=8:1"     160
run 5-graph        ""               "workspace.graph,graph.example.bat"                     120
run 6-dependencies ""               "view.dependencies"                                     160
run 7-procedural   ""               "workspace.procedural"                                  120
run 8-animation    ""               "workspace.animation"                                   120
run 9-assets       ""               "workspace.assets"                                      120
run 10-ui          ""               "workspace.ui"                                          160
