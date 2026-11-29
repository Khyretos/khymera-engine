#!/usr/bin/env bash
# Pictures of task 68b (docs/PATH_TRACE.md): the same frame of three games, real-time and path-traced, side by side,
# plus the editor with the Path traced panel open.
#   <game>-realtime.png, <game>-pathtraced.png, <game>-pair.jpg   for starter_game, climb_race and cookbook (frame 300)
#   editor-pathtraced.png                                          the editor, reference view on, panel open, game paused
# Usage: tools/editor/path_trace_shots.sh [OUT_DIR] [BIN_DIR]   (defaults: showcase/engine/task68b, build/bin)
# Needs ray query (VK_KHR_ray_query): a GPU that has it, or Mesa's llvmpipe (slow but works).
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$ROOT/showcase/engine/task68b}
BIN=$(realpath "${2:-$ROOT/build/bin}")
FRAME=${KHY_PT_FRAME:-300}
WIN=1280x720
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
x=""
[ -z "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ] && x="xvfb-run -a -s '-screen 0 1920x1080x24'"
export KHY_MAIN_MENU=0 KHY_SKIP_INTRO=1 KHY_FIXED_DT=60
run() { # game name path-trace(0/1) frame [extra env...]
    local game=$1 name=$2 pt=$3 frame=$4
    shift 4
    (cd "$BIN" && for kv in "$@"; do export "${kv?}"; done &&
        export KHY_WINDOW=$WIN KHY_PATH_TRACE=$pt KHY_SHOTS="$frame:$OUT/$name.png" KHY_QUIT_AT_FRAME=$((frame + 3)) &&
        eval timeout -k 5 1200 $x ./khy game "$game" > "$OUT/$name.log" 2>&1) || true
    echo "path_trace_shots: $OUT/$name.png"
}
for game in starter_game climb_race cookbook; do
    run "$game" "$game-realtime" 0 "$FRAME"
    run "$game" "$game-pathtraced" 1 "$FRAME"
    python3 - "$OUT/$game-realtime.png" "$OUT/$game-pathtraced.png" "$OUT/$game-pair.jpg" <<'PY' || true
import sys
from PIL import Image, ImageDraw
a, b = Image.open(sys.argv[1]).convert("RGB"), Image.open(sys.argv[2]).convert("RGB")
w, h = a.size
c = Image.new("RGB", (w * 2, h))
c.paste(a, (0, 0))
c.paste(b, (w, 0))
d = ImageDraw.Draw(c)
for x, t in ((10, "real-time"), (w + 10, "path-traced reference")):
    d.rectangle((x - 4, h - 34, x + 8 * len(t) + 8, h - 8), fill=(10, 10, 14))
    d.text((x, h - 28), t, fill=(255, 220, 120))
c.save(sys.argv[3], quality=90)
PY
done
WIN=1920x1080
run starter_game editor-pathtraced 1 "$FRAME" KHY_EDITOR=1 KHY_EDITOR_RUN="40:view.pathTrace,60:run.toggle" # paused: the game camera holds still
grep -h "path trac\|PathTrace" "$OUT"/*.log | sed 's/.*\]: //' | sort -u | head -10
