#!/usr/bin/env bash
# Task 122c's close-up videos: the walk tall and on the ground (Kees: "One
# does not walk with bent knees", "it feels like the character is floating",
# "when walking on the stairs, it walks like a kid"), the hanging body out of
# the wall (Kees: "the rested position of when the player is hanging is
# completely clipping through the wall and the shoulders are dislocated"),
# the lantern lifted without going through the chest and the run's stride.
# Each place before (the task 122c switches off) and after, with the
# frame-rate readout, side by side, and the numbers (KHY_ANIM_STATS=1). Run
# from anywhere:
#
#   tools/anim_weight/record_122c.sh BUILD_BIN_DIR OUT_DIR
#
# BUILD_BIN_DIR: the build's bin/ (demos/walk_demo and games/starter_game).
# OUT_DIR gets 122c-<place>-{before,after,side-by-side}.mp4, the logs and
# stills of the hang (122c-hang-{before,after}-<frame>.png).
# Places (PLACES, default "dunes stairs lantern run hang"): dunes and stairs
# walk the tour from there (KHY_OPTION_START), lantern picks it up and
# carries it, run jogs the dunes (KHY_OPTION_RUN=1), hang is the starter
# game's ledge tour (tools/anim_weight/ledge_fingers_tour.lua, the wall camera: the whole body from the side).
# KHY_WINDOW (default 1280x720) sets the size. Needs ffmpeg. At the end
# tools/anim_weight/check_log.py checks each "after" log.
set -euo pipefail
bin=$(cd "$1" && pwd)
out=$(mkdir -p "$2" && cd "$2" && pwd)
here=$(cd "$(dirname "$0")" && pwd)
src=$(cd "$here/../.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
off="KHY_STAND_TALL=0 KHY_FEET_FLUSH=0 KHY_HANG_FIT=0 KHY_CARRY_CLEAR=0 KHY_STRIDE_WARP=0"
on="KHY_STAND_TALL=1 KHY_FEET_FLUSH=1 KHY_HANG_FIT=1 KHY_CARRY_CLEAR=1 KHY_STRIDE_WARP=1"
mkdir -p "$work/scripts"
cp "$src"/games/template/scripts/*.lua "$work/scripts/"
cp "$here/ledge_fingers_tour.lua" "$work/scripts/"
rm -f "$work/scripts/guide.lua"
status=0
for place in ${PLACES:-dunes stairs lantern run hang}; do
    frames=600 # 10 s
    [ "$place" = hang ] && frames=450
    for run in before after; do
        dir="$work/$place-$run"
        mkdir -p "$dir"
        shots=""
        for ((f = 2; f < frames; f += 2)); do shots+="${f}:$dir/$(printf %05d $f).png,"; done
        switches=$on
        [ "$run" = before ] && switches=$off
        common="KHY_ANIM_STATS=1 KHY_POSE_POPS=1 KHY_FIXED_DT=60 KHY_WINDOW=${KHY_WINDOW:-1280x720} KHY_FPS=1 KHY_MAIN_MENU=0 KHY_SKIP_INTRO=1 KHY_QUIT_AT_FRAME=$frames"
        case $place in
        hang)
            ( cd "$bin/games" && env $switches $common KHY_SCRIPTS_DIR="$work/scripts" KHY_OPTION_FINGERS_CAM=wall KHY_SHOTS="${shots%,}" ./starter_game ) \
                > "$out/122c-$place-$run.log" 2>&1 || true ;;
        run)
            ( cd "$bin" && env $switches $common KHY_OPTION_TOUR=1 KHY_OPTION_START=dunes KHY_OPTION_RUN=1 KHY_SHOTS="${shots%,}" ./demos/walk_demo ) \
                > "$out/122c-$place-$run.log" 2>&1 || true ;;
        *)
            ( cd "$bin" && env $switches $common KHY_OPTION_TOUR=1 KHY_OPTION_START=$place KHY_SHOTS="${shots%,}" ./demos/walk_demo ) \
                > "$out/122c-$place-$run.log" 2>&1 || true ;;
        esac
        ffmpeg -y -loglevel error -framerate 30 -pattern_type glob -i "$dir/*.png" -c:v libx264 -pix_fmt yuv420p -crf 18 "$out/122c-$place-$run.mp4"
        if [ "$place" = hang ]; then # stills of the hanging rest pose
            for f in 00100 00200 00300 00400; do [ -f "$dir/$f.png" ] && cp "$dir/$f.png" "$out/122c-hang-$run-$f.png"; done
        fi
    done
    ffmpeg -y -loglevel error -i "$out/122c-$place-before.mp4" -i "$out/122c-$place-after.mp4" \
        -filter_complex "[0:v]drawtext=text='before':x=20:y=h-50:fontsize=32:fontcolor=white:box=1:boxcolor=black@0.5[a];[1:v]drawtext=text='after (122c)':x=20:y=h-50:fontsize=32:fontcolor=white:box=1:boxcolor=black@0.5[b];[a][b]hstack" \
        -c:v libx264 -pix_fmt yuv420p -crf 20 "$out/122c-$place-side-by-side.mp4" || echo "side by side: ffmpeg without drawtext? the videos are there"
    echo "== $place"
    python3 "$here/check_log.py" "$out/122c-$place-after.log" --max-twitch-frames 1000000 || status=1
done
echo "videos in $out"
# Task 46c: no capture goes out with stand-in poses or missing assets (the logs say so).
python3 "$here/../ci/check_capture_log.py" "$out"/*.log || { echo "CAPTURE REFUSED: stand-in poses or missing assets in the logs above; do not send these videos"; status=1; }
exit $status
