#!/usr/bin/env bash
# Pictures of task 46b round 1 (docs/EDITOR.md "The clip viewer", Warp): the clip viewer on the starter game's vault
# (SafetyVault, UAL2) with its motion-warp windows and hand and foot contacts on the timeline and its path in the scene.
#   1-warp-lanes.png   the Warp tab and lanes as the game baked them, the path drawn through the character
#   2-warp-moved.png   the same after clip.warp=frontLedge:<from>-<to> (as a drag of the window's end)
#   3-warp-holds.png   a mantle (ClimbUp_1m, WARP_HOLDS_CLIP): its hand and foot holds as lanes ("hand_l holds") and rings
#                      (a vault has no holds: the game pins hands only on mantles and climbs)
# Usage: tools/editor/warp_shots.sh [OUT_DIR] [GAME_BINARY]   (defaults: showcase/editor/warp, build/bin/games/starter_game)
# Without UAL2 (the cloud): WARP_CLIP=Jump_Start WARP_MOVE=window:4-30 places a window by hand (the clip's own path); WARP_FIND=1 tries Find vault windows first.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$ROOT/showcase/editor/warp}
BIN=$(realpath "${2:-$ROOT/build/bin/games/starter_game}")
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
x=""
[ -z "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ] && x="xvfb-run -a -s '-screen 0 1920x1080x24'"
export KKE_MAIN_MENU=0 KKE_SKIP_INTRO=1 KKE_EDITOR=1 KKE_FIXED_DT=60 KKE_WINDOW=1920x1080
export KKE_EDITOR_CLIP="Player:${WARP_CLIP:-SafetyVault}" KKE_EDITOR_CLIP_FRAME=${WARP_FRAME:-10} KKE_EDITOR_CLIP_TAB=warp
FIND=""
[ "${WARP_FIND:-0}" = 1 ] && FIND="120:clip.warp=find,"
MOVE=${WARP_MOVE:-frontLedge:2-14}
shot() { # name steps frame
    (cd "$(dirname "$BIN")" && KKE_EDITOR_RUN="$2" KKE_SHOTS="$3:$OUT/$1.png" KKE_QUIT_AT_FRAME=$(($3 + 3)) \
        eval timeout -k 5 600 $x "$BIN" > "$OUT/$1.log" 2>&1) || true
    echo "warp_shots: $OUT/$1.png"
}
shot 1-warp-lanes "40:workspace.animation,${FIND}" 220
shot 2-warp-moved "40:workspace.animation,${FIND}170:clip.warp=$MOVE" 240
KKE_EDITOR_CLIP="Player:${WARP_HOLDS_CLIP:-ClimbUp_1m}" shot 3-warp-holds "40:workspace.animation" 220
grep -h "vault warp\|clip.warp\|KKE_EDITOR_RUN" "$OUT"/*.log | sed 's/.*\]: //' | sort -u
# The moves are only in memory: nothing is saved (Save in the clip viewer writes editor_animation.json).
