#!/usr/bin/env bash
# Task 122b's close-up videos on the walking tour (demos/walk_demo): each
# place where the body's limits show, before (the human limits, the stance
# push and the stride match off) and after, with the frame-rate readout, and
# the numbers (KKE_ANIM_STATS=1: twitching, the standing foot, the hand in
# the lantern). Run from anywhere:
#
#   tools/anim_weight/record_122b.sh BUILD_BIN_DIR OUT_DIR
#
# BUILD_BIN_DIR: the build's bin/ (it has demos/walk_demo). OUT_DIR gets,
# per place (dunes: the standing foot; narrow: balancing on the wall top;
# lantern: the pick-up), 122b-<place>-before.mp4, 122b-<place>-after.mp4,
# 122b-<place>-side-by-side.mp4 and the logs. Needs ffmpeg. KKE_WINDOW
# (default 1280x720) sets the size; PLACES (default "dunes narrow lantern")
# picks the places. At the end tools/anim_weight/check_log.py checks each
# "after" log.
set -euo pipefail
bin=$(cd "$1" && pwd)
out=$(mkdir -p "$2" && cd "$2" && pwd)
here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
status=0
for place in ${PLACES:-dunes narrow lantern}; do
    frames=600 # 10 s from the start of the place
    for run in before after; do
        mkdir -p "$work/$place-$run"
        shots=""
        for ((f = 2; f < frames; f += 2)); do shots+="${f}:$work/$place-$run/$(printf %05d $f).png,"; done
        on=1
        [ "$run" = before ] && on=0
        ( cd "$bin" && KKE_OPTION_TOUR=1 KKE_OPTION_START=$place KKE_BODY_LIMITS=$on KKE_STANCE_PUSH=$on KKE_STRIDE_MATCH=$on \
            KKE_ANIM_STATS=1 KKE_FIXED_DT=60 KKE_WINDOW=${KKE_WINDOW:-1280x720} KKE_FPS=1 KKE_MAIN_MENU=0 KKE_SKIP_INTRO=1 \
            KKE_SHOTS="${shots%,}" KKE_QUIT_AT_FRAME=$frames ./demos/walk_demo ) > "$out/122b-$place-$run.log" 2>&1 || true
        ffmpeg -y -loglevel error -framerate 30 -pattern_type glob -i "$work/$place-$run/*.png" -c:v libx264 -pix_fmt yuv420p -crf 18 \
            "$out/122b-$place-$run.mp4"
        grep -h "body limits at the end" "$out/122b-$place-$run.log" || true
    done
    ffmpeg -y -loglevel error -i "$out/122b-$place-before.mp4" -i "$out/122b-$place-after.mp4" \
        -filter_complex "[0:v]drawtext=text='before':x=20:y=h-50:fontsize=32:fontcolor=white:box=1:boxcolor=black@0.5[a];[1:v]drawtext=text='after (122b)':x=20:y=h-50:fontsize=32:fontcolor=white:box=1:boxcolor=black@0.5[b];[a][b]hstack" \
        -c:v libx264 -pix_fmt yuv420p -crf 20 "$out/122b-$place-side-by-side.mp4"
    echo "== $place"
    python3 "$here/check_log.py" "$out/122b-$place-after.log" || status=1
done
# Task 46c: no capture goes out with stand-in poses or missing assets (the logs say so).
python3 "$here/../ci/check_capture_log.py" "$out"/*.log || { echo "CAPTURE REFUSED: stand-in poses or missing assets in the logs above; do not send these videos"; status=1; }
exit $status
