#!/usr/bin/env bash
# Pictures of task 125 (docs/EDITOR.md "Levels of detail"): the LOD panel's picked model, its levels and its card.
#   1-lod-levels.png   an 80k-triangle body picked, lod.build: its triangles per level and the distance each starts at
#   2-lod-card.png     a pillar picked, lod.bakeCard: "Baked and in use", the table ends with its card
# Usage: tools/editor/lod_shots.sh [OUT_DIR] [GAME_BINARY]   (defaults: showcase/editor/lod, build/bin/games/starter_game)
# The two models are copied into the game's models/ folder for the run (LOD_BODY, LOD_PROP: other files under assets/);
# they, and the card written to the game's impostors/ folder, are removed again at the end.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$ROOT/showcase/editor/lod}
BIN=$(realpath "${2:-$ROOT/build/bin/games/starter_game}")
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
x=""
[ -z "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ] && x="xvfb-run -a -s '-screen 0 1920x1080x24'"
export KHY_MAIN_MENU=0 KHY_SKIP_INTRO=1 KHY_EDITOR=1 KHY_FIXED_DT=60 KHY_WINDOW=1920x1080 KHY_EDITOR_TALL=1
GAME=$ROOT/games/template
BODY=${LOD_BODY:-bodies/vitruvian_voluptuous.glb}
PROP=${LOD_PROP:-blockout/pillar_3m.obj}
had_models=0
[ -d "$GAME/models" ] && had_models=1
mkdir -p "$GAME/models"
cp "$ROOT/assets/$BODY" "$GAME/models/lodshot_body.${BODY##*.}"
cp "$ROOT/assets/$PROP" "$GAME/models/lodshot_prop.${PROP##*.}"
cleanup() {
    rm -f "$GAME"/models/lodshot_body.* "$GAME"/models/lodshot_prop.* "$GAME"/impostors/lodshot_prop.impostor*
    [ "$had_models" = 1 ] || rmdir "$GAME/models" 2>/dev/null || true
    rmdir "$GAME/impostors" 2>/dev/null || true
}
trap cleanup EXIT
shot() { # name select steps frame
    (cd "$(dirname "$BIN")" && KHY_EDITOR_SELECT="$2" KHY_EDITOR_RUN="$3" KHY_SHOTS="$4:$OUT/$1.png" KHY_QUIT_AT_FRAME=$(($4 + 3)) \
        eval timeout -k 5 600 $x "$BIN" > "$OUT/$1.log" 2>&1) || true
    echo "lod_shots: $OUT/$1.png"
}
shot 1-lod-levels lodshot_body "40:console=models.spawn(models.load(\"lodshot_body\")\c{pos=Vec(2\c0\c3)}),60:view.lod,200:lod.build,210:scene.frame" 260
shot 2-lod-card lodshot_prop "40:console=models.spawn(models.load(\"lodshot_prop\")\c{pos=Vec(2\c0\c3)}),60:view.lod,200:lod.build,205:lod.bakeCard,210:scene.frame" 260
grep -h "lod.bakeCard\|KHY_EDITOR_RUN\|KHY_EDITOR_SELECT" "$OUT"/*.log | sed 's/.*\]: //' | sort -u
