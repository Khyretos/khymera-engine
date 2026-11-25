#!/usr/bin/env bash
# Task 122d's videos: the walking simulator route in walk_demo, in Kees's
# order (up and down the dunes, the beam, the cave, the gap, crawling through
# the low cave, a run and a jump, the lantern, and with it the main light),
# as ONE video with the frame-rate readout; then close-ups: the crawl with
# and without the crawl layer (KKE_CRAWL=0 only crouches) side by side, the
# torches in the cave, and the run, the jump and the brazier. With the
# numbers (KKE_ANIM_STATS=1) and tools/anim_weight/check_log.py on each log.
# Run from anywhere:
#
#   tools/anim_weight/record_122d.sh BUILD_BIN_DIR OUT_DIR
#
# BUILD_BIN_DIR: the build's bin/ (demos/walk_demo). OUT_DIR gets
# 122d-route.mp4 (the whole tour), 122d-crawl-{before,after,side-by-side}.mp4,
# 122d-cave.mp4, 122d-end.mp4, 122d-gaze-* (the lantern pick-up with the
# old head turn and with the gaze, KKE_GAZE), 122d-stairs-* (KKE_FEET_FLUSH
# off and on) and their logs. PARTS (default
# "route crawl cave end gaze stairs") picks what to record; KKE_WINDOW (default
# 1280x720) the size. The route is about 10 000 frames: its PNGs are made
# into video 600 at a time while it runs, so the disk never holds more than
# about a thousand. The shot list goes in a file (KKE_SHOTS=@file): 3800 paths
# are more than one variable may hold ("Argument list too long", task 122e).
# TAG (default 122d) is the files' prefix: TAG=122e for a later round in its own folder.
# Task 122g adds two parts (not in the default PARTS): steps (KKE_STEP_PLAN off and on
# at the stairs, side by side) and throw (a stone at the vases, Reset at 6 s).
# Task 122h adds two more: riser (the stairs with KKE_RISER_EASE off and on: the shaking, a
# foot put up a whole riser in one frame) and settle (the dunes with KKE_GROUND_SETTLE off and
# on: the held feet floating over the sand).
# Task 122i adds stairwalk and stairrun: up the stone stairs (station stairs) and down them
# (START=stairsdown) at a walk and at a run (KKE_OPTION_RUN=1), side view, with the 122h stairs
# (KKE_STAIR_GAIT=0 KKE_STAIR_BODY=0, BEFORE) beside the stair gait; ${TAG}-stairs-walk.mp4 and
# ${TAG}-stairs-run.mp4 are the after takes, up then down, one after the other.
# Needs ffmpeg.
set -euo pipefail
bin=$(cd "$1" && pwd)
out=$(mkdir -p "$2" && cd "$2" && pwd)
here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
tag=${TAG:-122d}
common="KKE_ANIM_STATS=1 KKE_POSE_POPS=1 KKE_FIXED_DT=60 KKE_WINDOW=${KKE_WINDOW:-1280x720} KKE_FPS=1 KKE_MAIN_MENU=0 KKE_SKIP_INTRO=1"
status=0

# Records walk_demo's tour from `start` for `frames` frames, a shot every `step` frames, into
# $out/${tag}-$name.mp4 (at 60/step fps: real time). Extra environment after the name.
record() {
    local name=$1 start=$2 frames=$3 step=$4
    shift 4
    local dir="$work/$name" fps=$((60 / step))
    mkdir -p "$dir/png" "$dir/seg"
    local shots=""
    for ((f = step; f < frames; f += step)); do shots+="${f}:$dir/png/$(printf %06d $f).png,"; done
    printf '%s' "${shots%,}" > "$dir/shots.txt"
    ( cd "$bin" && env $common KKE_QUIT_AT_FRAME=$frames KKE_OPTION_TOUR=1 KKE_OPTION_START=$start KKE_SHOTS="@$dir/shots.txt" "$@" ./demos/walk_demo ) \
        > "$out/${tag}-$name.log" 2>&1 &
    local pid=$! n=0
    # Encode finished PNGs in batches while it runs (the newest few may still be written).
    encode() {
        [ $# -eq 0 ] && return 0
        local seg batch
        seg=$(printf '%s/seg/%04d.mp4' "$dir" "$n")
        batch="$dir/batch"
        rm -rf "$batch" && mkdir -p "$batch"
        mv "$@" "$batch/"
        ffmpeg -y -loglevel error -framerate $fps -pattern_type glob -i "$batch/*.png" -c:v libx264 -pix_fmt yuv420p -crf 18 "$seg"
        rm -rf "$batch"
        n=$((n + 1))
    }
    while kill -0 $pid 2>/dev/null; do
        mapfile -t done_png < <(ls "$dir/png" 2>/dev/null | sort | head -n -20 | sed "s#^#$dir/png/#")
        if [ ${#done_png[@]} -ge 600 ]; then encode "${done_png[@]:0:600}"; else sleep 5; fi
    done
    wait $pid || true
    mapfile -t rest < <(ls "$dir/png" 2>/dev/null | sort | sed "s#^#$dir/png/#")
    while [ ${#rest[@]} -gt 0 ]; do
        encode "${rest[@]:0:600}"
        rest=("${rest[@]:600}")
    done
    ls "$dir"/seg/*.mp4 | sed "s#.*#file '&'#" > "$dir/list.txt"
    ffmpeg -y -loglevel error -f concat -safe 0 -i "$dir/list.txt" -c copy "$out/${tag}-$name.mp4"
    echo "== $name: $out/${tag}-$name.mp4"
    python3 "$here/check_log.py" "$out/${tag}-$name.log" --max-twitch-frames 1000000 || status=1
    grep -E "walk: (station|tour|the main light)" "$out/${tag}-$name.log" || true
}

# Two recordings side by side, labelled.
sidebyside() {
    local a=$1 b=$2 la=$3 lb=$4 name=$5
    ffmpeg -y -loglevel error -i "$out/${tag}-$a.mp4" -i "$out/${tag}-$b.mp4" \
        -filter_complex "[0:v]drawtext=text='$la':x=20:y=h-50:fontsize=32:fontcolor=white:box=1:boxcolor=black@0.5[a];[1:v]drawtext=text='$lb':x=20:y=h-50:fontsize=32:fontcolor=white:box=1:boxcolor=black@0.5[b];[a][b]hstack" \
        -c:v libx264 -pix_fmt yuv420p -crf 20 "$out/${tag}-$name.mp4" || echo "side by side: ffmpeg without drawtext? the videos are there"
}

for part in ${PARTS:-route crawl cave end gaze stairs}; do
    case $part in
    route) record route dunes 11400 3 ;;              # the whole tour (about 190 s), 20 fps
    cave) record cave cave 1500 2 ;;                   # the torches' light in their flames
    end) record end run 2400 2 ;;                      # the run, the jump, the lantern, the brazier
    crawl)
        record crawl-before crawl 1200 2 KKE_CRAWL=0   # crouching only, under a 0.85 m roof
        record crawl-after crawl 1200 2 KKE_CRAWL=1
        ffmpeg -y -loglevel error -i "$out/${tag}-crawl-before.mp4" -i "$out/${tag}-crawl-after.mp4" \
            -filter_complex "[0:v]drawtext=text='before (crouch only)':x=20:y=h-50:fontsize=32:fontcolor=white:box=1:boxcolor=black@0.5[a];[1:v]drawtext=text='after (122d crawl)':x=20:y=h-50:fontsize=32:fontcolor=white:box=1:boxcolor=black@0.5[b];[a][b]hstack" \
            -c:v libx264 -pix_fmt yuv420p -crf 20 "$out/${tag}-crawl-side-by-side.mp4" || echo "side by side: ffmpeg without drawtext? the videos are there"
        grep -E "crawl" "$out/${tag}-crawl-after.log" | tail -3 || true ;;
    gaze) # Kees: "when picking something up, mostly you look at it"
        record gaze-before lantern 900 2 KKE_GAZE=0   # the old head turn
        record gaze-after lantern 900 2 KKE_GAZE=1
        sidebyside gaze-before gaze-after "before (old head turn)" "after (122d gaze)" gaze-side-by-side
        grep -E "gaze [0-9]" "$out/${tag}-gaze-after.log" | tail -4 || true ;;
    stairs) # Kees: "When walking on the stairs, I can clearly see it floating"
        record stairs-before stairs 900 2 KKE_FEET_FLUSH=0
        record stairs-after stairs 900 2 KKE_FEET_FLUSH=1
        sidebyside stairs-before stairs-after "before (no flush feet)" "after (122c + 122d)" stairs-side-by-side ;;
    steps) # Task 122g, Kees: "the feet are not planted under stairs, they're actually floating"
        record steps-before stairs 900 2 KKE_STEP_PLAN=0  # the 122e feet (no step plan)
        record steps-after stairs 900 2 KKE_STEP_PLAN=1   # each step planned onto one tread
        sidebyside steps-before steps-after "before (122e)" "after (122g step plan)" steps-side-by-side ;;
    throw) # Task 122g: a real stone at the vases, then Reset at 6 s puts everything back
        record throw bell 600 2 KKE_OPTION_RESETAT=6
        grep -E "walk: (tour fire|stone thrown|vase [0-9] broken|reset)" "$out/${tag}-throw.log" || true ;;
    riser) # Task 122h, Kees: "you see the character shaking a lot" going up the stairs
        record riser-before stairs 900 2 KKE_RISER_EASE=0  # the 122g feet: up a riser in one frame
        record riser-after stairs 900 2 KKE_RISER_EASE=1
        sidebyside riser-before riser-after "BEFORE (122g)" "after (122h riser eased)" riser-side-by-side ;;
    settle) # Task 122h: the held feet over the dunes' sand (soles 14.5 mm off on average)
        record settle-before dunes 1250 2 KKE_GROUND_SETTLE=0
        record settle-after dunes 1250 2 KKE_GROUND_SETTLE=1
        sidebyside settle-before settle-after "BEFORE (122g)" "after (122h feet settle)" settle-side-by-side ;;
    stairwalk|stairrun) # Task 122i, Kees: "the legs will go each on one step ... it shouldn't stop parallel"
        pace=walk; run=0
        [ "$part" = stairrun ] && pace=run && run=1
        for way in up down; do
            start=stairs; frames=660
            [ $way = down ] && start=stairsdown && frames=600
            record stairs-$pace-$way-before $start $frames 2 KKE_OPTION_RUN=$run KKE_STAIR_GAIT=0 KKE_STAIR_BODY=0
            record stairs-$pace-$way-after $start $frames 2 KKE_OPTION_RUN=$run KKE_STAIR_TRACE=1
            sidebyside stairs-$pace-$way-before stairs-$pace-$way-after "BEFORE (122h)" "after (122i stair gait)" stairs-$pace-$way-side-by-side
            if [ $way = up ]; then
                python3 "$here/stair_trace.py" "$out/${tag}-stairs-$pace-$way-before.log" | sed 's/^/BEFORE /' || true
                python3 "$here/stair_trace.py" "$out/${tag}-stairs-$pace-$way-after.log" | sed 's/^/after  /' || true
            else
                python3 "$here/stair_trace.py" "$out/${tag}-stairs-$pace-$way-after.log" --down | sed 's/^/after (down) /' || true
            fi
        done
        printf "file '%s'\nfile '%s'\n" "$out/${tag}-stairs-$pace-up-after.mp4" "$out/${tag}-stairs-$pace-down-after.mp4" > "$work/stairs-$pace.txt"
        ffmpeg -y -loglevel error -f concat -safe 0 -i "$work/stairs-$pace.txt" -c copy "$out/${tag}-stairs-$pace.mp4"
        echo "== $out/${tag}-stairs-$pace.mp4" ;;
    esac
done
echo "videos in $out"
# Task 46c: no capture goes out with stand-in poses or missing assets (the logs say so).
python3 "$here/../ci/check_capture_log.py" "$out"/*.log || { echo "CAPTURE REFUSED: stand-in poses or missing assets in the logs above; do not send these videos"; status=1; }
exit $status
