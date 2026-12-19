#!/usr/bin/env bash
# The stairs proof (Kees 2026-11-29): walk_demo's stone stairs walked and run up and down, with stops,
# turns about at the top and the bottom, and quick turns while the pace changes (walk.lua
# START=stairsproof), filmed and checked frame by frame. Run from anywhere:
#
#   tools/anim_weight/stairs_proof.sh BUILD_BIN_DIR OUT_DIR [OLD_BUILD_BIN_DIR_OR_PROGRAM]
#
# BUILD_BIN_DIR: the build's bin/ (it has demos/walk_demo). OUT_DIR gets, per run ("new", and "old"
# when a second build or a walk_demo program is given):
#   stairs-proof-<run>.mp4      the run, each frame's part of the scenario and problems written on it
#   stairs-proof-<run>/report.md, timeline.csv   tools/anim_weight/stairs_proof.py's report
#   stairs-proof-<run>/look/index.md + look-NN-*.png  the frames worth a look (G531, tools/animation/frames_worth_a_look.py)
#   stairs-proof-<run>.log      the game's log
# and with an old one stairs-proof-old-vs-new.mp4, the two side by side (same script, same frames).
# KHY_PROOF_START=jumpproof runs the jump proof instead (walk.lua START=jumpproof: the three jumps standing, walking and
# sprinting, onto and off the stairs; KHY_PROOF_FRAMES=1400 covers it); the report then lists each landing too.
# KHY_PROOF_START=runproof (KHY_PROOF_FRAMES=2600): jog and sprint up and down the stone stairs (0.4 m treads) and the everyday
# steps beside them (0.28 m treads); KHY_SOLE_VIEW=1 adds the feet view (what each sole found).
# Falls: the walk falls (ragdoll) on any frame off balance (KHY_PROOF_FALL_AFTER=0, the default; walk.lua FALL_AFTER), so every loss is filmed.
# KHY_PROOF_CAM=feet films close on the feet from the side (a sole on a stair's edge), without the panels. The third argument may also be a
# script that sets an env switch and runs the same walk_demo (e.g. KHY_NO_SOLE_CAST=1) for an old run from one build.
# Needs ffmpeg, Xvfb (headless) and python3 with Pillow. KHY_WINDOW (default 960x540) sets the size; KHY_PROOF_FRAMES
# (default 4800, 80 s) how long it runs. Software-drawn on a machine without a GPU it takes long:
# on a PC with a GPU, add KHY_PROOF_WINDOWED=1 to watch it in a window. KHY_PROOF_FPS (default 60) is the game's fixed
# step: KHY_PROOF_FPS=15 runs the same scenario at 15 fps (Kees watched the walk at 15-19 fps; animation must look the same),
# KHY_PROOF_FRAMES then counts 15 fps frames (default scaled: 1200 for the same 80 s).
set -euo pipefail
bin=$(cd "$1" && pwd)
out=$(mkdir -p "$2" && cd "$2" && pwd)
old=${3:-}
here=$(cd "$(dirname "$0")" && pwd)
fps=${KHY_PROOF_FPS:-60}
frames=${KHY_PROOF_FRAMES:-$((4800 * fps / 60))}
step=$((fps > 30 ? 2 : 1)) # a picture every 2nd frame at 60 fps, every frame at 30 and under: the film plays in real time
size=${KHY_WINDOW:-960x540}

# Runs a program on its own Xvfb server (2026-11-30: xvfb-run once took the desktop's display on Kees's PC, and with
# WAYLAND_DISPLAY set the game may open on the Wayland desktop anyway). A display number from 90 up with no server, no
# socket and no lock, the server started on it alone, Wayland unset for the game, the server stopped after.
headless() {
    local n=89 xpid="" rc=0
    # The old and the new run start together and can pick the same free number: the server that gets it writes its
    # process id in the lock file, so a run takes a number only when the lock names its own server, else the next one.
    while :; do
        n=$((n + 1))
        [ "$n" -lt 200 ] || { echo "no Xvfb display from :90 to :199" >&2; return 1; }
        if [ -e "/tmp/.X$n-lock" ] || [ -e "/tmp/.X11-unix/X$n" ]; then continue; fi
        Xvfb ":$n" -screen 0 "${size}x24" -nolisten tcp > /dev/null 2>&1 &
        xpid=$!
        for _ in $(seq 100); do
            kill -0 "$xpid" 2> /dev/null || break
            [ -e "/tmp/.X11-unix/X$n" ] && [ "$(tr -d ' ' 2> /dev/null < "/tmp/.X$n-lock")" = "$xpid" ] && break 2
            sleep 0.1
        done
        kill "$xpid" 2> /dev/null || true
        wait "$xpid" 2> /dev/null || true
    done
    env -u WAYLAND_DISPLAY DISPLAY=":$n" SDL_VIDEODRIVER=x11 "$@" || rc=$?
    kill "$xpid" 2> /dev/null || true
    wait "$xpid" 2> /dev/null || true
    return "$rc"
}

record() { # record NAME PROGRAM
    local name=$1 exe=$2 dir="$out/stairs-proof-$1"
    rm -rf "$dir" "$dir-frames"
    mkdir -p "$dir" "$dir-frames"
    # The shot list in a file (KHY_SHOTS=@file): thousands of frames are too long for one variable.
    : > "$dir.shots"
    for ((f = step; f < frames; f += step)); do printf '%d:%s/%05d.png,' "$f" "$dir-frames" "$f" >> "$dir.shots"; done
    local run=(env KHY_FIXED_DT="$fps" KHY_WINDOW="$size" KHY_MAIN_MENU=0 KHY_SKIP_INTRO=1 KHY_QUIT_AT_FRAME="$frames" KHY_SHOTS="@$dir.shots"
               KHY_OPTION_TOUR=1 KHY_OPTION_START="${KHY_PROOF_START:-stairsproof}" KHY_OPTION_SKIN="${KHY_OPTION_SKIN:-0}" KHY_OPTION_PROOFCAM="${KHY_PROOF_CAM:-}" KHY_HIDE_UI="${KHY_PROOF_CAM:+1}"
               KHY_OPTION_FALLAFTER="${KHY_PROOF_FALL_AFTER:-0}" KHY_VERIFY_MOTION=1 KHY_STAIR_TRACE=1 KHY_ANIM_STATS=1 "$exe")
    if [ -n "${KHY_PROOF_WINDOWED:-}" ]; then
        (cd "$(dirname "$exe")/.." && "${run[@]}") > "$dir.log" 2>&1 || true
    else
        (cd "$(dirname "$exe")/.." && headless "${run[@]}") > "$dir.log" 2>&1 || true
    fi
    python3 "$here/stairs_proof.py" "$dir.log" "$dir" --frames "$dir-frames" --title "$name" --fps "$fps"
    # G531: the moments the motion verifier flagged, one picture each (the worst frame, as drawn above), before the frames go.
    python3 "$here/../animation/frames_worth_a_look.py" "$dir.log" "$dir/look" --frames "$dir-frames" || true
    ffmpeg -y -loglevel error -framerate $((fps / step)) -pattern_type glob -i "$dir-frames/*.png" -c:v libx264 -pix_fmt yuv420p -crf 20 "$dir.mp4"
    rm -rf "$dir-frames" "$dir.shots"
}

if [ -n "$old" ]; then
    oldExe=$old
    [ -d "$old" ] && oldExe=$(cd "$old" && pwd)/demos/walk_demo
    record new "$bin/demos/walk_demo" &
    record old "$oldExe" &
    wait
    ffmpeg -y -loglevel error -i "$out/stairs-proof-old.mp4" -i "$out/stairs-proof-new.mp4" -filter_complex "[0:v][1:v]hstack" \
        -c:v libx264 -pix_fmt yuv420p -crf 20 "$out/stairs-proof-old-vs-new.mp4"
    echo "$out/stairs-proof-old-vs-new.mp4"
else
    record new "$bin/demos/walk_demo"
fi
echo "$out/stairs-proof-new/report.md"
