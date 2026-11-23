#!/bin/bash
# Pictures of the editor UI overhaul (docs/editor-ui-guidelines.md): one picture per audited panel.
#
#   tools/editor/overhaul_shots.sh [OUT_DIR] [GAME_BINARY]
#
# OUT_DIR defaults to showcase/editor/ui-overhaul, GAME_BINARY to build/bin/games/kke_demo (the showcase game
# with KKE_EDITOR=1). KKE_SHOTS turns on the white (monochrome) icons; KKE_EDITOR_ICONS=colour and
# KKE_EDITOR_DENSITY=compact pick the other looks (names get -colour / -compact). Without a display it runs
# under xvfb-run at 1920x1080. ONLY=<regex> takes only the pictures whose name matches (ONLY='^1[5-9]').
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$ROOT/showcase/editor/ui-overhaul}
BIN=$(realpath "${2:-$ROOT/build/bin/games/kke_demo}")
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
SUF=""
[ "${KKE_EDITOR_ICONS:-}" = colour ] && SUF="$SUF-colour"
[ "${KKE_EDITOR_DENSITY:-}" = compact ] && SUF="$SUF-compact"
export KKE_MAIN_MENU=0 KKE_SKIP_INTRO=1 KKE_EDITOR=1 KKE_FIXED_DT=60 KKE_WINDOW=${KKE_WINDOW:-1920x1080}
run() { # name frame steps [VAR=value ...]
    local name=$1$SUF frame=$2 steps=$3
    shift 3
    [ -n "${ONLY:-}" ] && ! [[ $name =~ $ONLY ]] && return 0
    local x=""
    [ -z "${DISPLAY:-}" ] && x="xvfb-run -a -s '-screen 0 1920x1080x24'"
    (cd "$(dirname "$BIN")" && { [ $# -eq 0 ] || export "$@"; } && KKE_EDITOR_RUN="$steps" KKE_SHOTS="$frame:$OUT/$name.png" \
        KKE_QUIT_AT_FRAME=$((frame + 3)) eval timeout -k 5 600 $x "$BIN" > "$OUT/$name.log" 2>&1)
    echo "$name: $( [ -f "$OUT/$name.png" ] && echo "$OUT/$name.png" || echo "no picture, see $OUT/$name.log")"
}
SOUND='new,add:filter,pick:filter,set:filter.cutoff=1200,set:tone.wave=square,link:shape>filter.cutoff,move:filter=190,150'
run 01-procedural-tools 120 "workspace.procedural"
run 02-graph-tools      120 "workspace.graph"
run 03-sound-graph      200 "" "KKE_EDITOR_SOUND=$TMP/pluck.sound.json" "KKE_EDITOR_SOUND_STEP=$SOUND"
run 04-effects          160 "" "KKE_EDITOR_EFFECTS=explosion" "KKE_EDITOR_EFFECTS_STEP=set:spread=120,add:glow"
run 05-level-problems   480 "" "KKE_EDITOR_LEVEL=1" "KKE_EDITOR_LEVEL_STEP=room,leak,post,door,window,problems"
run 06-problems         160 "view.problems"
run 07-settings         120 "view.settings"
run 08-assets           160 "workspace.assets"
run 09-inspector        160 "" "KKE_EDITOR_SELECT=Sun"
run 10-lighting         160 "view.lighting"
run 11-timeline         160 "view.timeline"
run 12-machine          160 "view.machine"
run 13-city             160 "view.city"
run 14-welcome          120 "view.welcome"
run 15-lighting-weather  200 "" "KKE_EDITOR_WEATHER=rain"
run 16-lighting-colour   200 "" "KKE_EDITOR_LOOK=1:colour"
run 17-ui-tab           160 "workspace.ui"
run 18-projects         160 "view.projects"
run 19-console          160 "view.console"
run 20-systems          160 "view.systems"
run 21-files            160 "view.files"
run 22-inspector-model  200 "" "KKE_EDITOR_SELECT=UAL1"
run 23-zoom-140         160 "workspace.procedural" "KKE_EDITOR_ZOOM=1.4"
run 24-palette          120 "palette.open"
# The N-Z panels next to the others, for the consistency pass (same icons, density and size).
run 25-docs             200 "" "KKE_EDITOR_DOCS=timer.Create"
run 26-zones            300 "" "KKE_EDITOR_ZONES=1" "KKE_EDITOR_ZONES_STEP=add,sphere"
run 27-wires            400 "" "KKE_EDITOR_WIRES=1" "KKE_EDITOR_WIRES_STEP=zones,wire"
run 28-things           300 "" "KKE_EDITOR_THINGS=1" "KKE_EDITOR_THINGS_STEP=demo"
# The last consistency pass (158-40h): Export Game's For choice, and the older panels on label-first fields and icon buttons.
run 29-export-windows   160 "file.export" "KKE_EDITOR_EXPORT_FOR=windows"
run 30-timeline         200 "view.timeline"
run 31-world            200 "view.world"
run 32-terrain          200 "view.terrain"
run 33-city             200 "view.city"
run 34-voxels           200 "view.voxels"
# Search Everything (158-40i): words typed into the big search box, then the top hit picked (the panel opens, the control outlined).
run 35-search-theme     160 "palette.goto" "KKE_EDITOR_SEARCH=theme"
run 36-search-picked    74  "60:palette.goto" "KKE_EDITOR_SEARCH=icons" "KKE_EDITOR_SEARCH_PICK=8"
run 37-search-spawn     160 "palette.goto" "KKE_EDITOR_SEARCH=spawn"
run 38-search-sidebar   200 "view.search" "KKE_EDITOR_SEARCH=lod"
