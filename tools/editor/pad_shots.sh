#!/usr/bin/env bash
# Pictures of level editing from Lua and on a controller (task 79, docs/EDITOR.md "On a controller"). The blockout kit
# (assets/blockout) is imported into a scratch project (nothing lands in the repository), then:
#   1-lua-level.png   tools/editor/build_level.lua builds a room with editor.* calls only
#   2-pad-card.png    a controller (a virtual one, KHY_EDITOR_PAD) wakes the editor: crosshair and the button card
#   3-pad-built.png   the same pad alone chose models, placed, picked, moved, turned, copied, undid and saved
# Usage: tools/editor/pad_shots.sh [OUT_DIR] [GAME_BINARY]   (defaults: showcase/editor/pad, build/bin/games/khy_demo)
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$ROOT/showcase/editor/pad}
BIN=$(realpath "${2:-$ROOT/build/bin/games/khy_demo}")
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
x=""
[ -z "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ] && x="xvfb-run -a -s '-screen 0 1920x1080x24'"
export KHY_MAIN_MENU=0 KHY_SKIP_INTRO=1 KHY_EDITOR=1 KHY_FIXED_DT=60 KHY_WINDOW=1920x1080
# The window may open without focus (a test desktop): SDL drops pad events then, so let the tape pad through anyway.
export SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS=1
IMPORT=""
for f in "$ROOT"/assets/blockout/*.obj; do IMPORT="${IMPORT}50:import=$f,"; done
shot() { # name steps frame [pad tape]
    (cd "$(dirname "$BIN")" && KHY_EDITOR_RUN="$2" KHY_EDITOR_PAD="${4:-}" KHY_SHOTS="$3:$OUT/$1.png" KHY_QUIT_AT_FRAME=$(($3 + 3)) \
        eval timeout -k 5 600 $x "$BIN" > "$OUT/$1.log" 2>&1) || true
    echo "pad_shots: $OUT/$1.png"
}
PROJECT=$(mktemp -d)
export KHY_PROJECT_DIR=$PROJECT
# Save writes the game's editor_placed.json in its runtime scripts folder: the game's own one is put back at the end.
PLACED=$(cd "$(dirname "$BIN")/.." && pwd)/runtime/scripts/editor_placed.json
[ -f "$PLACED" ] && cp "$PLACED" "$PROJECT/placed.kept"
restore() { rm -f "$PLACED"; [ -f "$PROJECT/placed.kept" ] && cp "$PROJECT/placed.kept" "$PLACED"; rm -rf "$PROJECT"; }
trap restore EXIT
rm -f "$PLACED"
shot 1-lua-level "${IMPORT}60:lua=$ROOT/tools/editor/build_level.lua,70:view.scene" 120
rm -f "$PLACED" # the Lua level out again: the pad starts from the bare scene

# The pad: wake it (the right stick looks right and down, away from the mannequin), then build: Left x4 steps from the last
# import (wall_4m) back to block_1m (a big model library follows the kit, so Right would leave it), Y
# places it (and picks it), Up Up moves it away, RB+Left Left turns it, X X copies it twice, B lets go, Right Right chooses
# another, Y places it, View undoes that, Y places it again, Menu saves.
p() { echo -n "$1:$2=1,$(($1 + 2)):$2=0,"; }
TAPE="40:RX=0.6,40:RY=0.4,58:RX=0,58:RY=0,"
TAPE+="$(p 60 Left)$(p 64 Left)$(p 68 Left)$(p 72 Left)$(p 76 Y)$(p 82 Up)$(p 88 Up)"
TAPE+="92:RB=1,$(p 96 Left)$(p 102 Left)106:RB=0,"
TAPE+="$(p 112 X)$(p 118 X)$(p 124 B)$(p 130 Right)$(p 136 Right)$(p 142 Y)$(p 148 Back)$(p 154 Y)$(p 160 Start)"
shot 2-pad-card "${IMPORT}" 66 "$TAPE"
shot 3-pad-built "${IMPORT}" 175 "$TAPE"
grep -h "build_level:\|controller:\|KHY_EDITOR_PAD\|Saved\|Placed" "$OUT"/*.log | sed 's/.*\]: //' | sort -u
