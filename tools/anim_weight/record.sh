#!/usr/bin/env bash
# Task 121's before/after videos: the starter player on weight_tour.lua with
# the weight layers off (KKE_ANIM_WEIGHT=0, the old look) and on, with the
# frame-rate readout, and the numbers (foot slide, pose pops, pose ms) from
# KKE_ANIM_STATS=1. Run from anywhere:
#
#   tools/anim_weight/record.sh BUILD_BIN_DIR OUT_DIR
#
# BUILD_BIN_DIR: the build's bin/ (it has games/starter_game). OUT_DIR gets
# 121-weight-before.mp4, 121-weight-after.mp4, 121-weight-side-by-side.mp4
# and the two logs. Needs ffmpeg. KKE_WINDOW (default 1280x720) sets the size.
# KKE_TOUR_TAG (default 121) is the start of the file names (121b: 121b-weight-*).
# At the end tools/anim_weight/check_log.py checks the "after" numbers.
set -euo pipefail
bin=$(cd "$1" && pwd)
out=$(mkdir -p "$2" && cd "$2" && pwd)
here=$(cd "$(dirname "$0")" && pwd)
src=$(cd "$here/../.." && pwd)
frames=2400        # 40 s at 60 fps: the whole tour
tag=${KKE_TOUR_TAG:-121}
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/scripts"
cp "$src"/games/template/scripts/*.lua "$work/scripts/"
cp "$here/weight_tour.lua" "$work/scripts/"
rm -f "$work/scripts/guide.lua" # the on-screen guide would cover the view
for run in before after; do
    mkdir -p "$work/$run"
    shots=""
    for ((f = 60; f < frames; f += 2)); do shots+="${f}:$work/$run/$(printf %05d $f).png,"; done
    weight=1
    [ "$run" = before ] && weight=0
    ( cd "$bin/games" && KKE_SCRIPTS_DIR="$work/scripts" KKE_ANIM_WEIGHT=$weight KKE_ANIM_STATS=1 KKE_POSE_POPS=1 KKE_FIXED_DT=60 \
        KKE_WINDOW=${KKE_WINDOW:-1280x720} KKE_FPS=1 KKE_MAIN_MENU=0 KKE_SKIP_INTRO=1 KKE_SHOTS="${shots%,}" KKE_QUIT_AT_FRAME=$frames \
        ./starter_game ) > "$out/${tag}-weight-$run.log" 2>&1 || true
    ffmpeg -y -loglevel error -framerate 30 -pattern_type glob -i "$work/$run/*.png" -c:v libx264 -pix_fmt yuv420p -crf 18 "$out/${tag}-weight-$run.mp4"
    grep -h "anim weight" "$out/${tag}-weight-$run.log" | tail -1 || true
done
ffmpeg -y -loglevel error -i "$out/${tag}-weight-before.mp4" -i "$out/${tag}-weight-after.mp4" \
    -filter_complex "[0:v]drawtext=text='before (weight off)':x=20:y=h-50:fontsize=32:fontcolor=white:box=1:boxcolor=black@0.5[a];[1:v]drawtext=text='after (weight on)':x=20:y=h-50:fontsize=32:fontcolor=white:box=1:boxcolor=black@0.5[b];[a][b]hstack" \
    -c:v libx264 -pix_fmt yuv420p -crf 20 "$out/${tag}-weight-side-by-side.mp4" || echo "side by side: ffmpeg without drawtext? the two videos are there"
echo "videos in $out"
python3 "$here/check_log.py" "$out/${tag}-weight-after.log" || echo "check_log: the after numbers miss the targets (see above)"
# Task 46c: no capture goes out with stand-in poses or missing assets (the logs say so).
python3 "$src/tools/ci/check_capture_log.py" "$out"/*.log || { echo "CAPTURE REFUSED: stand-in poses or missing assets in the logs above; do not send these videos"; exit 1; }
