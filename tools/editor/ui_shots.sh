#!/usr/bin/env bash
# Pictures of the editor's UI tab additions (task 75, docs/EDITOR.md "The UI tab"): climb_race's HUD with an element
# picked, its box model as coloured bands and numbers, the Layers list, and the values its page declares to show
# (picked, never typed); the lobby's title with its margin, border, padding and content as coloured bands; then the
# same page previewed as a phone (ui.profile=phone: khy-phone, the phone's safe margin).
# Usage: tools/editor/ui_shots.sh [OUT_DIR] [BIN_DIR]   (defaults: showcase/editor/ui, build/bin)
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$ROOT/showcase/editor/ui}
BIN=$(realpath "${2:-$ROOT/build/bin}")
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
x=""
[ -z "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ] && x="xvfb-run -a -s '-screen 0 1920x1080x24'"
export KHY_MAIN_MENU=0 KHY_SKIP_INTRO=1 KHY_EDITOR=1 KHY_FIXED_DT=60 KHY_EDITOR_UI_PICK=${UI_PICK:-climb_hud#hint} KHY_WINDOW=1920x1080
shot() { # name steps frame [env]
    (cd "$BIN/games" && for kv in ${4:-}; do export "${kv?}"; done && KHY_EDITOR_RUN="$2" KHY_SHOTS="$3:$OUT/$1.png" KHY_QUIT_AT_FRAME=$(($3 + 3)) \
        eval timeout -k 5 600 $x ./climb_race > "$OUT/$1.log" 2>&1) || true
    echo "ui_shots: $OUT/$1.png"
}
shot 1-box-layers-values "60:workspace.ui" 200
shot 2-box-model "60:workspace.ui" 200 "KHY_EDITOR_UI_PICK=khy_lobby#@padded"
shot 3-phone "60:workspace.ui,70:ui.profile=phone" 200 "KHY_EDITOR_UI_SCREEN=3 KHY_EDITOR_UI_PICK=khy_lobby#title"
