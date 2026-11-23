#!/usr/bin/env bash
# Pictures of the editor's Export Game (task 66, docs/EDITOR.md "Export"): File > Export Game on the showcase, Export
# pressed (the export.go step), then the window with what export_game.py printed and "Ready: ..." (taken when the export
# has finished, KKE_EDITOR_EXPORT_SHOT, however long it takes). The export lands in the repository's dist/ (not in git).
# Usage: [FOR=windows|android] tools/editor/export_shots.sh [OUT_DIR] [GAME_BINARY] [MAX_FRAMES]   (defaults: showcase/editor/export, build/bin/games/kke_demo, 200000)
# FOR presets the window's For choice (KKE_EDITOR_EXPORT_FOR): a Windows or Android export built in Docker (allowed 2 hours).
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$ROOT/showcase/editor/export}
BIN=$(realpath "${2:-$ROOT/build/bin/games/kke_demo}")
FRAME=${3:-200000}
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
x=""
[ -z "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ] && x="xvfb-run -a -s '-screen 0 1920x1080x24'"
limit=1800
[ -z "${FOR:-}" ] || { export KKE_EDITOR_EXPORT_FOR="$FOR"; limit=7200; }
export KKE_MAIN_MENU=0 KKE_SKIP_INTRO=1 KKE_EDITOR=1 KKE_FIXED_DT=60
(cd "$(dirname "$BIN")" && KKE_EDITOR_RUN="60:export.go" KKE_SHOTS="90:$OUT/1-exporting.png" KKE_EDITOR_EXPORT_SHOT="$OUT/2-exported.png" KKE_QUIT_AT_FRAME=$FRAME \
    eval timeout -k 5 $limit $x "$BIN" > "$OUT/export.log" 2>&1) || true
grep -h "export finished" "$OUT/export.log" | sed 's/.*\]: //'
echo "export_shots: $OUT/1-exporting.png $OUT/2-exported.png"
