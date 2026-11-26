#!/usr/bin/env bash
# Tasks 44 and 45 (hang, shimmy and climb arms): films and numbers of the ledge tour (drop, catch, hang, shimmy both ways) and of the
# climb tour (a jump while hanging: the climb up over the edge), from three cameras each, and the arm numbers from the log.
# Run it once on the build before the change and once after, with a different LABEL, and compare the two logs and videos:
#
#   tools/anim_weight/record_4445.sh BUILD_BIN_DIR OUT_DIR LABEL
#
# BUILD_BIN_DIR: the build's bin/ (games/starter_game). OUT_DIR gets <LABEL>-<place>.mp4 and <LABEL>-<place>.log.
# Needs ffmpeg and the animation files (assets/animations/UAL2*.fbx and assets/animations/mixamo/, which are not in git).
# Places (PLACES, default "hang shimmy climb"): hang and shimmy are ledge_fingers_tour.lua, climb is climb_tour.lua (arms as the body
# comes over the top). The numbers to compare in the logs:
#   "twitch by joint"            frames past the speed and acceleration limits, per joint (the climb's arms)
#   "pose pop"                   one-frame turns of a bone made after the clip (the arm pops)
#   "hanging N frames, a hand or forearm over 1 cm inside the ledge in M of them"
# KKE_WINDOW (default 1280x720) sets the size.
set -euo pipefail
bin=$(cd "$1" && pwd)
out=$(mkdir -p "$2" && cd "$2" && pwd)
label=${3:?label}
here=$(cd "$(dirname "$0")" && pwd)
src=$(cd "$here/../.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
export KKE_ANIMATIONS_DIR=${KKE_ANIMATIONS_DIR:-$src/assets/animations}
on="KKE_STAND_TALL=1 KKE_FEET_FLUSH=1 KKE_HANG_FIT=1 KKE_CARRY_CLEAR=1 KKE_STRIDE_WARP=1"
for place in ${PLACES:-hang shimmy climb}; do
    mkdir -p "$work/$place/scripts" "$work/$place/png"
    cp "$src"/games/template/scripts/*.lua "$work/$place/scripts/"
    rm -f "$work/$place/scripts/guide.lua"
    case $place in
    climb) cp "$here/climb_tour.lua" "$work/$place/scripts/ledge_fingers_tour.lua"; cam=climb; frames=300 ;;
    shimmy) cp "$here/ledge_fingers_tour.lua" "$work/$place/scripts/"; cam=side; frames=400 ;;
    *) cp "$here/ledge_fingers_tour.lua" "$work/$place/scripts/"; cam=wall; frames=450 ;;
    esac
    shots=""
    for ((f = 2; f < frames; f += 2)); do shots+="${f}:$work/$place/png/$(printf %05d $f).png,"; done
    ( env $on KKE_ANIM_STATS=1 KKE_POSE_POPS=1 KKE_MAIN_MENU=0 KKE_SKIP_INTRO=1 KKE_OPTION_FINGERS_CAM=$cam KKE_WINDOW=${KKE_WINDOW:-1280x720} \
        KKE_SCRIPTS_DIR="$work/$place/scripts" KKE_QUIT_AT_FRAME=$frames KKE_FIXED_DT=60 KKE_SHOTS="${shots%,}" \
        bash -c "cd '$bin/games' && ./starter_game" ) > "$out/$label-$place.log" 2>&1 || true
    ffmpeg -y -loglevel error -framerate 30 -pattern_type glob -i "$work/$place/png/*.png" -c:v libx264 -pix_fmt yuv420p -crf 18 "$out/$label-$place.mp4"
    echo "== $label $place"
    grep -E "twitch by joint|hanging [0-9]+ frames" "$out/$label-$place.log" | sed 's/.*\]: //' || true
    echo "pose pops: $(grep -c 'pose pop' "$out/$label-$place.log")"
done
echo "videos and logs in $out"
