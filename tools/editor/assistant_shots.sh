#!/usr/bin/env bash
# Pictures of the editor's AI assistant (task 227c, docs/ASSISTANT.md) with the stand-in model
# (tools/agent/standin_model.py): the panel in the right side bar, a question sent, the tools it ran (it opens the
# Timeline through the live link and searches the manual) and its answer. With your own model instead: MODEL_CONFIG=
# <your assistant.yaml> tools/editor/assistant_shots.sh.
# Usage: tools/editor/assistant_shots.sh [OUT_DIR] [GAME_BINARY] [FRAME]   (defaults: showcase/editor/assistant, build/bin/games/khy_demo, 400)
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=${1:-$ROOT/showcase/editor/assistant}
BIN=$(realpath "${2:-$ROOT/build/bin/games/khy_demo}")
FRAME=${3:-400}
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
SAY=${SAY:-How do I make a cutscene with the camera?}
config=${MODEL_CONFIG:-}
standin=""
if [ -z "$config" ]; then
    config="$OUT/standin-config.json"
    python3 "$ROOT/tools/agent/standin_model.py" --config "$config" > "$OUT/standin.log" 2>&1 &
    standin=$!
    trap 'kill $standin 2>/dev/null || true' EXIT
    for _ in $(seq 50); do [ -s "$config" ] && break; sleep 0.1; done
    # A fresh conversation for the pictures (the old one is kept as chat-<time>.json).
    KHY_ASSISTANT_CONFIG="$config" python3 "$ROOT/tools/agent/khy_assistant.py" --forget --project "$ROOT/${PROJECT:-games/showcase}" > /dev/null || true
fi
x=""
[ -z "${DISPLAY:-}" ] && x="xvfb-run -a -s '-screen 0 1920x1080x24'"
export KHY_MAIN_MENU=0 KHY_SKIP_INTRO=1 KHY_EDITOR=1 KHY_LIVE=1 KHY_FIXED_DT=60 KHY_WINDOW=${KHY_WINDOW:-1920x1080}
(cd "$(dirname "$BIN")" && KHY_ASSISTANT_CONFIG="$config" KHY_EDITOR_ASSISTANT=1 KHY_EDITOR_ASSISTANT_SAY="$SAY" \
    KHY_SHOTS="60:$OUT/1-asked.png,$FRAME:$OUT/2-answered.png" KHY_QUIT_AT_FRAME=$((FRAME + 3)) \
    eval timeout -k 5 900 $x "$BIN" > "$OUT/assistant.log" 2>&1) || true
grep -h "assistant turn finished" "$OUT/assistant.log" | sed 's/.*\]: //' || true
echo "assistant_shots: $OUT/1-asked.png $OUT/2-answered.png"
