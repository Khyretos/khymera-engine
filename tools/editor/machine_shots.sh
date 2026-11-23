#!/usr/bin/env bash
# Pictures of tasks 158-36 and 158-36b (docs/EDITOR.md "Saved machines: edit and save"): the State Machine panel editing a
# new saved machine, made by KKE_EDITOR_MACHINE_STEP (one edit every 10 frames) on the starter game.
#   1-arrow-condition.png  the Patrol -> Combat arrow picked: its event, and "Only when" health < 30 after 0.5 s
#   2-drag-to-link.png     an arrow being dragged from Rest onto Defend (the target box lights up)
#   3-new-arrow.png        after the drop: the new arrow "defend", picked in the inspector
#   4-state-tags.png       Patrol picked, with the tag ui = hud
#   guard.fsm.json         the saved file
# Usage: tools/editor/machine_shots.sh [OUT_DIR] [GAME_BINARY]   (defaults: showcase/editor/machine, build/bin/games/starter_game)
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$ROOT/showcase/editor/machine}
BIN=$(realpath "${2:-$ROOT/build/bin/games/starter_game}")
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
x=""
[ -z "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ] && x="xvfb-run -a -s '-screen 0 1920x1080x24'"
export KKE_MAIN_MENU=0 KKE_SKIP_INTRO=1 KKE_EDITOR=1 KKE_FIXED_DT=60 KKE_WINDOW=1920x1080 KKE_EDITOR_TALL=1
BUILD="new,add,kid,transition,rename,anim,guard"
shot() { # name steps frame
    (cd "$(dirname "$BIN")" && KKE_EDITOR_MACHINE_DOC="$OUT/guard.fsm.json" KKE_EDITOR_MACHINE_STEP="$2" KKE_SHOTS="$3:$OUT/$1.png" \
        KKE_QUIT_AT_FRAME=$(($3 + 3)) eval timeout -k 5 600 $x "$BIN" > "$OUT/$1.log" 2>&1) || true
    echo "machine_shots: $OUT/$1.png"
}
shot 1-arrow-condition "$BUILD,arrow" 260
shot 2-drag-to-link "$BUILD,drag" 260
shot 3-new-arrow "$BUILD,drag,drop" 270
shot 4-state-tags "$BUILD,drag,drop,tag,pick,save" 300
grep -h "State machine" "$OUT"/*.log | sed 's/.*\]: //' | sort -u
