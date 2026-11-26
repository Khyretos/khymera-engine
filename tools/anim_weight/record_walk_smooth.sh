#!/usr/bin/env bash
# Task 238's film: a walk, a run, a walk over a 5 cm kerb and a crouch walk (tools/anim_weight/walk_compare.lua), from the side, each
# as it is now (left) and with KKE_WALK_SMOOTH=1 (right: the flush pull eased in, the pelvis rising over 0.1 s, a hold letting go in
# 0.12 s), one side-by-side video a scene, with the verifier's report in the logs.
#
#   tools/anim_weight/record_walk_smooth.sh BUILD_BIN_DIR OUT_DIR
#
# BUILD_BIN_DIR: the build's bin/ (games/starter_game). Needs ffmpeg; a real GPU for the look. KKE_WINDOW (default 1280x720).
set -euo pipefail
bin=$(cd "$1" && pwd)
out=$(mkdir -p "$2" && cd "$2" && pwd)
here=$(cd "$(dirname "$0")" && pwd)
src=$(cd "$here/../.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/scripts"
cp "$src"/games/template/scripts/*.lua "$work/scripts/"
cp "$here/walk_compare.lua" "$work/scripts/"
rm -f "$work/scripts/guide.lua"
names=(walk run kerb crouch)
frames=(300 240 300 300)
for scene in 1 2 3 4; do
    name=${names[$((scene - 1))]}
    n=${frames[$((scene - 1))]}
    for run in now smooth; do
        dir="$work/$name-$run"
        mkdir -p "$dir"
        shots=""
        for ((f = 2; f < n; f += 2)); do shots+="${f}:$dir/$(printf %05d $f).png,"; done
        smooth=""
        [ "$run" = smooth ] && smooth=1
        # (no screen: XVFB=1 runs it in xvfb-run, software Vulkan; the look needs a real GPU)
        ( cd "$bin/games" && env KKE_SCRIPTS_DIR="$work/scripts" ${smooth:+KKE_WALK_SMOOTH=1} KKE_OPTION_WALK_SCENE=$scene \
            KKE_FIXED_DT=60 KKE_WINDOW=${KKE_WINDOW:-1280x720} KKE_MAIN_MENU=0 KKE_SKIP_INTRO=1 KKE_SHOTS="${shots%,}" \
            KKE_QUIT_AT_FRAME=$((n + 120)) ${XVFB:+xvfb-run -a -s "-screen 0 1280x720x24"} ./starter_game ) > "$out/walk-$name-$run.log" 2>&1 || true
        ffmpeg -y -loglevel error -framerate 30 -pattern_type glob -i "$dir/*.png" -c:v libx264 -pix_fmt yuv420p -crf 18 "$out/walk-$name-$run.mp4"
    done
    ffmpeg -y -loglevel error -i "$out/walk-$name-now.mp4" -i "$out/walk-$name-smooth.mp4" \
        -filter_complex "[0:v]drawtext=text='now':x=20:y=h-50:fontsize=32:fontcolor=white:box=1:boxcolor=black@0.5[a];[1:v]drawtext=text='smoother':x=20:y=h-50:fontsize=32:fontcolor=white:box=1:boxcolor=black@0.5[b];[a][b]hstack" \
        -c:v libx264 -pix_fmt yuv420p -crf 20 "$out/walk-$name-side-by-side.mp4" || echo "side by side: ffmpeg without drawtext? the videos are there"
done
echo "videos in $out"
python3 "$src/tools/ci/check_capture_log.py" "$out"/walk-*.log || { echo "CAPTURE REFUSED: stand-in poses or missing assets in the logs above; do not send these videos"; exit 1; }
