#!/usr/bin/env bash
# The launch proof (Kees 2026-11-30): in Kreative Destruction the player swings the sledgehammer at the hut's wall until
# pieces come off, then walks over them (games/kreative_destruction/tests/splinter_launch.lua). Run from the repository:
#
#   tools/anim_weight/launch_proof.sh BUILD_BIN_DIR OUT_DIR
#
# OUT_DIR gets launch-proof.mp4 (the game camera), launch-proof.log (the game's log with the engine's "character trace" lines:
# every frame he stands on a loose piece or rises faster than 2 m/s, what he stands on, its speed, every contact) and
# report.md (the TEST lines: per walk the highest he rose over the start and his fastest climb, and the trace's frames
# with the fastest climb). A launch shows as a highest of metres and a climb of several m/s; walking over the pieces
# without one, the highest stays under 0.5 m. Needs ffmpeg. KHY_PROOF_HEADLESS=1 runs it in Xvfb.
set -euo pipefail
bin=$(cd "$1" && pwd)
out=$(mkdir -p "$2" && cd "$2" && pwd)
repo=$(cd "$(dirname "$0")/../.." && pwd)
game=$repo/games/kreative_destruction
scratch=$(mktemp -d)
trap 'rm -rf "$scratch"' EXIT
cp -r "$game/scripts" "$scratch/scripts"
cp "$game/tests/splinter_launch.lua" "$scratch/scripts/zz_splinter_launch.lua"
for d in levels models assets ui; do [ -e "$game/$d" ] && ln -s "$game/$d" "$scratch/$d"; done
[ -e "$game/interactions.json" ] && ln -s "$game/interactions.json" "$scratch/interactions.json"
frames=900
shots=""
mkdir -p "$out/frames"
for ((f = 2; f < frames; f += 2)); do shots+="$f:$out/frames/$(printf %05d $f).png,"; done
headless=()
[ -n "${KHY_PROOF_HEADLESS:-}" ] && headless=(--headless)
KHY_OPTION_GIVE=sledge KHY_OPTION_SAVE=off KHY_CHARACTER_TRACE=1 \
    python3 "$repo/tools/check_game" kreative_destruction --bin "$bin" --scripts "$scratch/scripts" --frames "$frames" --seconds 900 \
    --shots "${shots%,}" --log "$out/launch-proof.log" "${headless[@]}" || true
ffmpeg -y -loglevel error -framerate 30 -pattern_type glob -i "$out/frames/*.png" -c:v libx264 -pix_fmt yuv420p -crf 20 "$out/launch-proof.mp4" || true
rm -rf "$out/frames"
{
    echo "# Launch proof"
    echo
    grep -o "TEST .*" "$out/launch-proof.log" | grep -v "TEST frame" || true
    echo
    echo "## The fastest climbs in the character trace (what he stood on)"
    echo
    grep -o "character trace: .*" "$out/launch-proof.log" | awk '{ for (i = 1; i <= NF; i++) if ($i == "now") { print $(i + 2) " | " $0; break } }' | sort -gr | head -15 | cut -c1-600 || true
} > "$out/report.md"
cat "$out/report.md" | head -30
