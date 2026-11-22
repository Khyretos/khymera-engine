#!/usr/bin/env bash
# Pictures of the editor's guided hints (docs/EDITOR.md "Hints"): the showcase mannequin picked, the inspector saying
# "This character has no collider", then the same after its Add collider button (the hint=collider step).
# Usage: tools/editor/hint_shots.sh [OUT_DIR] [GAME_BINARY]   (defaults: showcase/editor/hints, build/bin/games/kke_demo)
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$ROOT/showcase/editor/hints}
BIN=${2:-$ROOT/build/bin/games/kke_demo}
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
x=""
[ -z "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ] && x="xvfb-run -a -s '-screen 0 1920x1080x24'"
export KKE_MAIN_MENU=0 KKE_SKIP_INTRO=1 KKE_EDITOR=1 KKE_FIXED_DT=60 KKE_EDITOR_SELECT="${HINT_SELECT:-UAL1 #2}" # the showcase mannequin that no controller carries (#1 is the player: it has its capsule, so no hint)
shot() { # name steps frame
    (cd "$(dirname "$BIN")" && KKE_EDITOR_RUN="$2" KKE_SHOTS="$3:$OUT/$1.png" KKE_QUIT_AT_FRAME=$(($3 + 3)) \
        eval timeout -k 5 600 $x "$BIN" > "$OUT/$1.log" 2>&1) || true
    echo "hint_shots: $OUT/$1.png"
}
shot 1-no-collider "100:scene.frame" 160
shot 2-collider-added "100:scene.frame,140:hint=collider" 200
