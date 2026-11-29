#!/usr/bin/env bash
# Task 46b's films: a vault, a mantle, a climb and a jump over a gap on the course in
# tools/anim_weight/contact_course.lua, from the side, each before (KHY_VAULT_PIN=0: the vault's
# clip hand, as before) and after, one video a move, and the before/after side by side.
#
#   tools/anim_weight/record_46b.sh BUILD_BIN_DIR OUT_DIR
#
# BUILD_BIN_DIR: the build's bin/ (games/starter_game). Needs ffmpeg and a real GPU for the look.
# KHY_WINDOW (default 1280x720). Logs (with the verifier's report per move) go next to the videos.
set -euo pipefail
bin=$(cd "$1" && pwd)
out=$(mkdir -p "$2" && cd "$2" && pwd)
here=$(cd "$(dirname "$0")" && pwd)
src=$(cd "$here/../.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/scripts"
cp "$src"/games/template/scripts/*.lua "$work/scripts/"
cp "$here/contact_course.lua" "$work/scripts/"
rm -f "$work/scripts/guide.lua"
names=(vault mantle climb jump)
frames=(300 360 420 300)
for scene in 1 2 3 4; do
    name=${names[$((scene - 1))]}
    n=${frames[$((scene - 1))]}
    for run in before after; do
        pin=1
        [ "$run" = before ] && pin=0
        dir="$work/$name-$run"
        mkdir -p "$dir"
        shots=""
        for ((f = 2; f < n; f += 2)); do shots+="${f}:$dir/$(printf %05d $f).png,"; done
        ( cd "$bin/games" && KHY_SCRIPTS_DIR="$work/scripts" KHY_VAULT_PIN=$pin KHY_OPTION_COURSE_SCENE=$scene KHY_OPTION_COURSE_CAM=side \
            KHY_FIXED_DT=60 KHY_WINDOW=${KHY_WINDOW:-1280x720} KHY_MAIN_MENU=0 KHY_SKIP_INTRO=1 KHY_SHOTS="${shots%,}" \
            KHY_QUIT_AT_FRAME=$((n + 120)) ./starter_game ) > "$out/46b-$name-$run.log" 2>&1 || true
        ffmpeg -y -loglevel error -framerate 30 -pattern_type glob -i "$dir/*.png" -c:v libx264 -pix_fmt yuv420p -crf 18 "$out/46b-$name-$run.mp4"
    done
    ffmpeg -y -loglevel error -i "$out/46b-$name-before.mp4" -i "$out/46b-$name-after.mp4" \
        -filter_complex "[0:v]drawtext=text='before':x=20:y=h-50:fontsize=32:fontcolor=white:box=1:boxcolor=black@0.5[a];[1:v]drawtext=text='after':x=20:y=h-50:fontsize=32:fontcolor=white:box=1:boxcolor=black@0.5[b];[a][b]hstack" \
        -c:v libx264 -pix_fmt yuv420p -crf 20 "$out/46b-$name-side-by-side.mp4" || echo "side by side: ffmpeg without drawtext? the videos are there"
done
echo "videos in $out"
python3 "$src/tools/ci/check_capture_log.py" "$out"/46b-*.log || { echo "CAPTURE REFUSED: stand-in poses or missing assets in the logs above; do not send these videos"; exit 1; }
