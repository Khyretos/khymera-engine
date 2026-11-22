#!/usr/bin/env bash
# Pictures of the Projects page's New game and of long lists (158-29, tasks 113 and the launcher; docs/EDITOR.md
# "The Projects page"):
#   1-bad-name.png    New game with "My Game": the window says why that name won't do
#   2-made.png        New game with "zz_picture_game": made, picked in the list, "Build it next" (removed again at the end)
#   3-many-files.png  the Files view on a scratch folder of 3,000 scripts, and the Output log (both draw only the rows in view)
# Usage: tools/editor/projects_shots.sh [OUT_DIR] [GAME_BINARY]   (defaults: showcase/editor/projects, build/bin/games/kke_demo)
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$ROOT/showcase/editor/projects}
BIN=$(realpath "${2:-$ROOT/build/bin/games/kke_demo}")
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
x=""
[ -z "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ] && x="xvfb-run -a -s '-screen 0 1920x1080x24'"
export KKE_MAIN_MENU=0 KKE_SKIP_INTRO=1 KKE_EDITOR=1 KKE_FIXED_DT=60 KKE_WINDOW=1920x1080
NAME=zz_picture_game
SCRATCH=$(mktemp -d)
cp "$ROOT/games/my_games.cmake" "$SCRATCH/my_games.cmake.kept"
cleanup() { rm -rf "$ROOT/games/$NAME" "$SCRATCH/files"; cp "$SCRATCH/my_games.cmake.kept" "$ROOT/games/my_games.cmake"; rm -rf "$SCRATCH"; }
trap cleanup EXIT
shot() { # name steps frame [extra env]
    (cd "$(dirname "$BIN")" && eval env ${4:-} KKE_EDITOR_RUN="'$2'" KKE_SHOTS="$3:$OUT/$1.png" KKE_QUIT_AT_FRAME=$(($3 + 3)) \
        timeout -k 5 600 $x "$BIN" > "$OUT/$1.log" 2>&1) || true
    echo "projects_shots: $OUT/$1.png"
}
shot 1-bad-name "60:project.new=My Game" 110 "KKE_EDITOR_PAGE=projects"
shot 2-made "60:project.new=$NAME" 110 "KKE_EDITOR_PAGE=projects"
mkdir -p "$SCRATCH/files"
for i in $(seq -w 1 3000); do echo "-- $i" > "$SCRATCH/files/s$i.lua"; done
shot 3-many-files "40:view.files,60:view.output" 150 "KKE_PROJECT_DIR=$SCRATCH/files"
grep -h "made games\|can't make" "$OUT"/*.log | sed 's/.*\]: //' | sort -u
