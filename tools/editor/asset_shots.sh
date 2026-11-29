#!/bin/bash
# Pictures of the editor's Assets view on a sword and a gun: the model's own axes as labelled arrows, forward and
# up set, a grip with its ghost hand. Needs a Synty weapons pack installed (khy_assets).
#
#   tools/editor/asset_shots.sh [OUT_DIR] [GAME_BINARY]
#
# Runs the showcase game (KHY_EDITOR=1) with tools/editor/asset_proof/scripts (weapons.lua places a sword and a
# pistol), copied to a temporary folder first so the grip written there never lands in the repo.
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$ROOT/showcase/editor/assets}
BIN=$(realpath "${2:-$ROOT/build/bin/games/khy_demo}")
TMP=$(mktemp -d)
cp -r "$ROOT/tools/editor/asset_proof/." "$TMP/"
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
export KHY_MAIN_MENU=0 KHY_SKIP_INTRO=1 KHY_EDITOR=1 KHY_FIXED_DT=60 KHY_SCRIPTS_DIR="$TMP/scripts"
run() { # name select steps frame
    local name=$1 select=$2 steps=$3 frame=$4
    local x=""
    [ -z "${DISPLAY:-}" ] && x="xvfb-run -a -s '-screen 0 1920x1080x24'"
    (cd "$(dirname "$BIN")" && KHY_EDITOR_SELECT="$select" KHY_EDITOR_RUN="$steps" KHY_SHOTS="$frame:$OUT/$name.png" \
        KHY_QUIT_AT_FRAME=$((frame + 3)) eval timeout -k 5 600 $x "$BIN" > "$OUT/$name.log" 2>&1)
    echo "$name: $( [ -f "$OUT/$name.png" ] && echo "$OUT/$name.png" || echo "no picture, see $OUT/$name.log")  $(grep -o 'asset_proof: .*' "$OUT/$name.log" | tr '\n' ' ')"
}
run 1-sword-axes  "SM_Wep_S"  "60:workspace.assets,62:scene.frame"                                              120
run 2-sword-grip  "SM_Wep_S"  "60:workspace.assets,62:scene.frame,64:asset.forward=+y,65:asset.addGrip"          140
run 3-gun-axes    "SM_Wep_P"  "60:workspace.assets,62:scene.frame"                                              120
run 4-gun-grip    "SM_Wep_P"  "60:workspace.assets,62:scene.frame,64:asset.forward=+z,65:asset.addGrip"          140
rm -rf "$TMP"
