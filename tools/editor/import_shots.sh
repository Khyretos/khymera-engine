#!/usr/bin/env bash
# Pictures of the editor's Import and the asset browser's pictures (task 66, docs/EDITOR.md "Import"): two files from the
# repository are imported into a scratch project's assets/ (the import= step), then the Assets view shows them as pictures,
# then the Import window with three files waiting (import.ask=): one already there (Replace or rename), one new, one
# the engine does not read.
# Usage: tools/editor/import_shots.sh [OUT_DIR] [GAME_BINARY]   (defaults: showcase/editor/import, build/bin/games/khy_demo)
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$ROOT/showcase/editor/import}
BIN=$(realpath "${2:-$ROOT/build/bin/games/khy_demo}")
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
x=""
[ -z "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ] && x="xvfb-run -a -s '-screen 0 1920x1080x24'"
export KHY_MAIN_MENU=0 KHY_SKIP_INTRO=1 KHY_EDITOR=1 KHY_FIXED_DT=60
LANTERN=$ROOT/demos/walk_demo/models/lantern.obj
BODY=$ROOT/assets/bodies/vitruvian_voluptuous.glb
TORCH=$ROOT/demos/dungeon_demo/models/torch.obj
shot() { # name steps frame
    (cd "$(dirname "$BIN")" && KHY_EDITOR_RUN="$2" KHY_SHOTS="$3:$OUT/$1.png" KHY_QUIT_AT_FRAME=$(($3 + 3)) \
        eval timeout -k 5 600 $x "$BIN" > "$OUT/$1.log" 2>&1) || true
    echo "import_shots: $OUT/$1.png"
}
# A scratch project folder (KHY_PROJECT_DIR, as ./khy open sets it): nothing lands in the repository.
PROJECT=$(mktemp -d)
export KHY_PROJECT_DIR=$PROJECT
shot 1-imported-pictures "60:import=$LANTERN,62:import=$BODY,64:import=$TORCH,70:workspace.assets" 400
rm -rf "$PROJECT"/* # a fresh project for the window: lantern imported first, so it shows as already there
shot 2-import-window "60:workspace.assets,62:import=$LANTERN,70:import.ask=$LANTERN,72:import.ask=$ROOT/assets/bodies/vitruvian_voluptuous.glb,74:import.ask=$ROOT/README.md" 140
grep -h "Imported\|import:" "$OUT"/*.log | sed 's/.*\]: //' | sort -u
find "$PROJECT" -type f | sed "s|$PROJECT/||" | sort
rm -rf "$PROJECT"
