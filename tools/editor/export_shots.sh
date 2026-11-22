#!/usr/bin/env bash
# Pictures of the editor's Export Game (task 66, docs/EDITOR.md "Export"): File > Export Game on the showcase, Export
# pressed (the export.go step), then the window with what export_game.py printed and "Ready: ...". The export lands
# in the repository's dist/ (not in git).
# Usage: tools/editor/export_shots.sh [OUT_DIR] [GAME_BINARY] [FRAME]   (defaults: showcase/editor/export, build/bin/games/kke_demo, 900)
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$ROOT/showcase/editor/export}
BIN=${2:-$ROOT/build/bin/games/kke_demo}
FRAME=${3:-900}
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
x=""
[ -z "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ] && x="xvfb-run -a -s '-screen 0 1920x1080x24'"
export KKE_MAIN_MENU=0 KKE_SKIP_INTRO=1 KKE_EDITOR=1 KKE_FIXED_DT=60
(cd "$(dirname "$BIN")" && KKE_EDITOR_RUN="60:export.go" KKE_SHOTS="90:$OUT/1-exporting.png,$FRAME:$OUT/2-exported.png" KKE_QUIT_AT_FRAME=$((FRAME + 3)) \
    eval timeout -k 5 1200 $x "$BIN" > "$OUT/export.log" 2>&1) || true
grep -h "export finished" "$OUT/export.log" | sed 's/.*\]: //'
echo "export_shots: $OUT/1-exporting.png $OUT/2-exported.png"
