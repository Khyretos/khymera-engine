#!/usr/bin/env bash
# Pictures of task 54 (docs/EDITOR.md "The clip viewer" and "The inspector"):
#   1-bone-rings.png    the clip viewer on the starter game's Player, the right upper arm picked: its turning rings
#   2-bone-turned.png   the same after clip.turn=z:40 (as a drag of the blue ring): a fix made, the arm turned, its numbers
#   3-model-props.png   the Player picked: the inspector's new rows (Group to type, Made by, Model file, Drawn)
# Usage: tools/editor/clip_shots.sh [OUT_DIR] [GAME_BINARY]   (defaults: showcase/editor/clip, build/bin/games/starter_game:
# the starter game names its Player for the clip viewer)
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$ROOT/showcase/editor/clip}
BIN=$(realpath "${2:-$ROOT/build/bin/games/starter_game}")
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
x=""
[ -z "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ] && x="xvfb-run -a -s '-screen 0 1920x1080x24'"
export KKE_MAIN_MENU=0 KKE_SKIP_INTRO=1 KKE_EDITOR=1 KKE_FIXED_DT=60 KKE_WINDOW=1920x1080
shot() { # name steps frame [env]
    (cd "$(dirname "$BIN")" && for kv in ${4:-}; do export "${kv?}"; done && KKE_EDITOR_RUN="$2" KKE_SHOTS="$3:$OUT/$1.png" KKE_QUIT_AT_FRAME=$(($3 + 3)) \
        eval timeout -k 5 600 $x "$BIN" > "$OUT/$1.log" 2>&1) || true
    echo "clip_shots: $OUT/$1.png"
}
CLIP="KKE_EDITOR_CLIP=${CLIP_PLAYER:-Player:Idle_Loop} KKE_EDITOR_CLIP_FRAME=12 KKE_EDITOR_CLIP_BONE=${CLIP_BONE:-upperarm_r} KKE_EDITOR_CLIP_TAB=fixes"
shot 1-bone-rings "40:workspace.animation" 200 "$CLIP"
shot 2-bone-turned "40:workspace.animation,180:clip.turn=z:40" 220 "$CLIP"
shot 3-model-props "" 200 "KKE_EDITOR_SELECT=@player"
grep -h "clip.turn\|clip viewer" "$OUT"/*.log | sed 's/.*\]: //' | sort -u
