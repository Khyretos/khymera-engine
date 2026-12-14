#!/bin/bash
# tests/run.sh NAME [frames]: runs one of KD's scripted tests (tests/NAME.lua) in the game, headless, and prints its
# TEST lines. From the repo root: games/kreative_destruction/tests/run.sh carry_walk
# The game's scripts and the test go in a scratch folder (deleted after) with the game's other folders linked beside
# them. KHY_ANIMATIONS_DIR defaults to the repo's assets/animations. Window: KHY_RUN_WINDOW (default 1280x720). Add --shots "100:a.png,200:b.png" etc. after frames
# to save pictures, or run the game itself with KHY_OPTION_SIDECAM=1 to watch it.
set -euo pipefail
NAME=${1:?test name, e.g. carry_walk}
# The frames: the second argument, else the test's own "tests/run.sh <name> <frames>" line, else 480.
OWN=$(grep -m1 -oE "tests/run.sh $NAME [0-9]+" "$(dirname "$0")/$NAME.lua" 2>/dev/null | grep -oE "[0-9]+$" || true)
FRAMES=${2:-${OWN:-480}}
shift $(( $# >= 2 ? 2 : 1 ))
HERE=$(cd "$(dirname "$0")/.." && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
T=$(mktemp -d)
trap 'rm -rf "${T:?}"' EXIT
mkdir -p "$T/scripts"
cp "$HERE"/scripts/*.lua "$HERE"/scripts/*.json "$T/scripts/" # the editor's placements (editor_placed.json) too
# Everything else the game reads (models, ui, levels, assets, interactions.json...) linked beside the scripts.
for x in "$HERE"/*; do
  n=$(basename "$x")
  [ "$n" = scripts ] || [ "$n" = tests ] || ln -s "$x" "$T/$n"
done
cp "$HERE/tests/$NAME.lua" "$T/scripts/zz_test.lua"
# Every test runs on the game's own shed (G635: the Synty-plank shed, building_shed.lua; the plank hut is gone from them).
ENVS=(KHY_OPTION_SAVE=off KHY_SKIP_INTRO=1 $([ "$NAME" = home ] || echo KHY_OPTION_HOME=off) $([ "$NAME" != speedbumps ] || echo KHY_OPTION_SPEED_BUMPS=1) "KHY_WINDOW=${KHY_RUN_WINDOW:-1280x720}"
      "KHY_ANIMATIONS_DIR=${KHY_ANIMATIONS_DIR:-$(cd "$HERE/../.." && pwd)/assets/animations}") # UAL1/UAL2: no stand-in poses
case "$NAME" in
  sledge_shed) ENVS+=(KHY_OPTION_GIVE=sledge) ;;
  shed_model) ENVS+=(KHY_OPTION_SHED=cut) ;; # the small Synty shed cut into its parts
  crowbar_pry) ENVS+=(KHY_OPTION_GIVE=crowbar KHY_OPTION_HUT_MODEL=none) ;; # G175: on the plank hut (its nails)
  carry_throw) ENVS+=(KHY_OPTION_HUT_MODEL=none) ;; # G281: a wall plank of the plank hut
  fresh_start) ENVS+=(KHY_OPTION_SAVE=on) ;; # G354: it saves, and the next start reads it back or not
  intro|intro_gift|skip_tutorial|phone_portrait) ENVS+=(KHY_OPTION_INTRO=on) ;;
  home) ENVS+=(KHY_OPTION_HOME=on KHY_OPTION_INTRO=on) ;; # G426: the morning at home, then the contractor (G654: both off elsewhere)
  # The old town's road to the yard: your pickup parks there (B.yard.pickup 184, 7.8), the road strips (B.yard.road), the
  # pond and the G439 speed bumps are on it. Since G645 r2 town 1 is the town and the old placeholder (its ground and
  # road floor) is no longer built, so these tests run on it as when they passed (G439 phone run on b10a04365: the
  # pickup hit something at x 211 before the bump). Moving the pickup, road, pond and bumps into town 1 is its own row.
  # (G439 speedbumps runs on town 1: its drempel on the yard avenue; BUILD be78b53e6: forced old here, the test measured the
  # old town and its road's bump, not town 1.)
  pickup_drive|pickup_load|pickup_load_limit|pickup_ramp|trailer_drag|trailer_look|trailer_ramp|trailer_sizes|trailer_tow|vehicle_care|vehicle_park|town_look|fade_pickup|paint_look|paint_shop|shop_yard|yard)
    ENVS+=(KHY_OPTION_TOWN_LAYOUT=old) ;;
  yard_intro|tool_haul) ENVS+=(KHY_OPTION_YARD_INTRO=1) ;; # G427/G661: Leo and the pickup gift (G654: off in other runs) # G654: the intro is off in every other test run
  *) ;;
esac
cd "$ROOT"
env "${ENVS[@]}" tools/check_game kreative_destruction --frames "$FRAMES" --seconds 3000 --scripts "$T/scripts" --log "$T/log.txt" "$@" | tee "$T/out.txt" | grep -E 'TEST|^OK|FAILED|rror' || true
