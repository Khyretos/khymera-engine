#!/usr/bin/env bash
# Task 121c's close videos of the hands on the braced ledge: the starter
# player on ledge_fingers_tour.lua with the fingers as the clip has them
# (KHY_EDGE_FINGERS=0, before) and placed on the edge (after), each with
# the frame-rate readout, a side by side, and the logs (KHY_ANIM_STATS=1:
# "fingers on the edge" and the pose pops). Run from anywhere:
#
#   tools/anim_weight/record_121c.sh BUILD_BIN_DIR OUT_DIR
#
# OUT_DIR gets 121c-fingers-{before,after}-{front,side}.mp4,
# 121c-fingers-side-by-side-{front,side}.mp4 and the logs. Needs ffmpeg.
# KHY_WINDOW (default 1280x720) sets the size.
set -euo pipefail
bin=$(cd "$1" && pwd)
out=$(mkdir -p "$2" && cd "$2" && pwd)
here=$(cd "$(dirname "$0")" && pwd)
src=$(cd "$here/../.." && pwd)
frames=${KHY_FINGERS_FRAMES:-450} # 7.5 s at 60 fps: catch, hang, shimmy both ways
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/scripts"
cp "$src"/games/template/scripts/*.lua "$work/scripts/"
cp "$here/ledge_fingers_tour.lua" "$work/scripts/"
rm -f "$work/scripts/guide.lua" # the on-screen guide would cover the view
for cam in front side; do
    for run in before after; do
        dir="$work/$cam-$run"
        mkdir -p "$dir"
        shots=""
        for ((f = 2; f < frames; f += 2)); do shots+="${f}:$dir/$(printf %05d $f).png,"; done
        fingers=1
        [ "$run" = before ] && fingers=0
        ( cd "$bin/games" && KHY_SCRIPTS_DIR="$work/scripts" KHY_EDGE_FINGERS=$fingers KHY_OPTION_FINGERS_CAM=$cam KHY_ANIM_STATS=1 KHY_POSE_POPS=1 \
            KHY_FIXED_DT=60 KHY_WINDOW=${KHY_WINDOW:-1280x720} KHY_FPS=1 KHY_MAIN_MENU=0 KHY_SKIP_INTRO=1 KHY_SHOTS="${shots%,}" \
            KHY_QUIT_AT_FRAME=$frames ./starter_game ) > "$out/121c-fingers-$run-$cam.log" 2>&1 || true
        ffmpeg -y -loglevel error -framerate 30 -pattern_type glob -i "$dir/*.png" -c:v libx264 -pix_fmt yuv420p -crf 18 "$out/121c-fingers-$run-$cam.mp4"
        grep -h "fingers on the edge at the end" "$out/121c-fingers-$run-$cam.log" | tail -1 || true
    done
    ffmpeg -y -loglevel error -i "$out/121c-fingers-before-$cam.mp4" -i "$out/121c-fingers-after-$cam.mp4" \
        -filter_complex "[0:v]drawtext=text='before (the clip fingers)':x=20:y=h-50:fontsize=32:fontcolor=white:box=1:boxcolor=black@0.5[a];[1:v]drawtext=text='after (fingers on the edge)':x=20:y=h-50:fontsize=32:fontcolor=white:box=1:boxcolor=black@0.5[b];[a][b]hstack" \
        -c:v libx264 -pix_fmt yuv420p -crf 20 "$out/121c-fingers-side-by-side-$cam.mp4" || echo "side by side: ffmpeg without drawtext? the videos are there"
done
echo "videos in $out"
# Task 46c: no capture goes out with stand-in poses or missing assets (the logs say so).
python3 "$here/../ci/check_capture_log.py" "$out"/*.log || { echo "CAPTURE REFUSED: stand-in poses or missing assets in the logs above; do not send these videos"; exit 1; }
