#!/usr/bin/env bash
# G614's proof: four players in split screen, each behind a wall of a walled square with its partner nearer its
# camera (tools/split_cutout/g614_walls.lua), filmed before (KHY_VIEW_CUTOUT=nearest: each view cuts the hole round
# the player nearest its camera) and after (each view cuts round its own player), same binary. Run from anywhere:
#
#   tools/split_cutout/record_g614.sh BUILD_BIN_DIR OUT_DIR [GAME]
#
# BUILD_BIN_DIR: the build's bin/ (games/<GAME> and runtime/). GAME: chaos_buddies by default (any game whose
# scripts use the template's local players). OUT_DIR gets g614-{before,after}.mp4, g614-side-by-side.mp4,
# g614-{before,after}-f<frame>.png stills, g614-sheet.png (before above after) and the logs. KHY_WINDOW (default
# 1600x900) sets the size. Needs ffmpeg. The game's art and assets are linked, not copied; only its scripts are
# copied, with the scene added.
set -euo pipefail
bin=$(cd "$1" && pwd)
out=$(mkdir -p "$2" && cd "$2" && pwd)
game=${3:-chaos_buddies}
here=$(cd "$(dirname "$0")" && pwd)
src=$(cd "$here/../.." && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# The game's folder: everything linked, scripts copied, the scene added.
mkdir -p "$work/game"
for f in "$src/games/$game"/* "$src/games/$game"/.khy; do
    [ -e "$f" ] || continue
    [ "$(basename "$f")" = scripts ] && continue
    ln -s "$f" "$work/game/$(basename "$f")"
done
cp -r "$src/games/$game/scripts" "$work/game/scripts"
cp "$here/g614_walls.lua" "$work/game/scripts/zz_g614_walls.lua"
first=130 last=250 # the players are placed by frame 120
for run in before after; do
    mode=own
    [ "$run" = before ] && mode=nearest
    plan="$work/$run.plan"
    : > "$plan"
    mkdir -p "$work/$run"
    for ((f = first; f <= last; f += 2)); do printf '%d:%s/%05d.png\n' "$f" "$work/$run" "$f" >> "$plan"; done
    echo "G614 $run (KHY_VIEW_CUTOUT=$mode)"
    (cd "$bin/runtime" && env KHY_VIEW_CUTOUT=$mode KHY_MAIN_MENU=0 KHY_SKIP_INTRO=1 KHY_OPTION_HOUR=12 \
        KHY_WINDOW="${KHY_WINDOW:-1600x900}" KHY_FULL_SPEED_IN_BACKGROUND=1 KHY_SCRIPTS_DIR="$work/game/scripts" \
        KHY_SHOTS="@$plan" KHY_QUIT_AT_FRAME=$((last + 5)) "$bin/games/$game" > "$out/g614-$run.log" 2>&1) || true
    ffmpeg -loglevel error -y -framerate 15 -pattern_type glob -i "$work/$run/*.png" -c:v libx264 -pix_fmt yuv420p "$out/g614-$run.mp4"
    for f in 160 240; do cp "$work/$run/$(printf '%05d' $f).png" "$out/g614-$run-f$f.png"; done
done
ffmpeg -loglevel error -y -i "$out/g614-before.mp4" -i "$out/g614-after.mp4" \
    -filter_complex "[0]drawtext=text='before (nearest player)':x=20:y=20:fontsize=36:fontcolor=white:box=1:boxcolor=black[a];[1]drawtext=text='after G614 (own player)':x=20:y=20:fontsize=36:fontcolor=white:box=1:boxcolor=black[b];[a][b]hstack" \
    -c:v libx264 -pix_fmt yuv420p "$out/g614-side-by-side.mp4"
ffmpeg -loglevel error -y -i "$out/g614-before-f240.png" -i "$out/g614-after-f240.png" -filter_complex vstack "$out/g614-sheet.png"
echo "G614: $out"
grep -h "G614\|zz_g614" "$out"/g614-*.log | head -5 || true
