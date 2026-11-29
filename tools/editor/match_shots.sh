#!/usr/bin/env bash
# Pictures of task 46d (docs/MOTION_MATCHING.md): the cookbook's motion_matching.lua in the starter game, in the editor,
# with the clip viewer's Matching tab: the asked-for path (orange) against the picked clip's (green) from above, the
# cost per part and the closest frames.
#   1-matching-walk.png    at 4 s (walking)
#   2-matching-sprint.png  at 9 s (sprinting round its circle)
# Usage: tools/editor/match_shots.sh [OUT_DIR] [GAME_BINARY]   (defaults: showcase/editor/matching, build/bin/games/starter_game)
# The recipe is copied into games/template/scripts for the run and removed afterwards.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$ROOT/showcase/editor/matching}
BIN=$(realpath "${2:-$ROOT/build/bin/games/starter_game}")
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
SCRIPT="$ROOT/games/template/scripts/zz_motion_matching_shot.lua"
cp "$ROOT/docs/cookbook/recipes/motion_matching.lua" "$SCRIPT"
trap 'rm -f "$SCRIPT"' EXIT
x=""
[ -z "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ] && x="xvfb-run -a -s '-screen 0 1920x1080x24'"
export KHY_MAIN_MENU=0 KHY_SKIP_INTRO=1 KHY_EDITOR=1 KHY_FIXED_DT=60 KHY_WINDOW=1920x1080 KHY_EDITOR_CLIP="UAL1_Standard #3" KHY_EDITOR_CLIP_TAB=matching KHY_EDITOR_RUN="40:workspace.animation"
shot() { # name frame
    (cd "$(dirname "$BIN")" && KHY_SHOTS="$2:$OUT/$1.png" KHY_QUIT_AT_FRAME=$(($2 + 3)) eval timeout -k 5 600 $x "$BIN" > "$OUT/$1.log" 2>&1) || true
    echo "match_shots: $OUT/$1.png"
}
shot 1-matching-walk 240
shot 2-matching-sprint 540
grep -h "Motion matching\|Matched" "$OUT"/*.log | sed 's/.*\]: //' | sort -u | head -20
