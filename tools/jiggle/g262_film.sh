#!/usr/bin/env bash
# G262 proof run: the jiggle demo's body tour (stand, jog, jump at 5 s, sprint) filmed from the side for 11 game
# seconds at a fixed 1/60 s step, with the per-frame trace of the front of her left breast (KHY_JIGGLE_TRACE).
#   tools/jiggle/g262_film.sh BIN_DIR OUT_PREFIX [body.glb]
# Writes OUT_PREFIX.webm, OUT_PREFIX.log (the run) and OUT_PREFIX.csv (t, speed, jump height, seen mm across/up/forward).
# The same command before and after a change gives the comparison (the body file picks the old or new shape).
set -euo pipefail
bin="$1"; out="$2"; body="${3:-}"
cd "$bin/demos"
env KHY_MAIN_MENU=0 KHY_SKIP_INTRO=1 KHY_JIGGLE_SCENE=body KHY_JIGGLE_MOVE=4 KHY_JIGGLE_HAIR=bald KHY_JIGGLE_TRACE=1 KHY_JIGGLE_VIEW="${KHY_JIGGLE_VIEW:-0,-0.05,1.6}" \
    KHY_FIXED_DT=0.016667 KHY_VIDEO_RECORD="$out.webm" KHY_VIDEO_RECORD_SECONDS=11 KHY_VIDEO_RECORD_FPS=30 \
    KHY_QUIT_AT_FRAME=690 ${body:+KHY_JIGGLE_BODY="$body"} \
    ./jiggle_demo > "$out.log" 2>&1 || true
echo "t,speed,jump_m,across_mm,up_mm,forward_mm" > "$out.csv"
sed -n 's/.*t=\([0-9.]*\) speed=\([0-9.]*\) y=\([-0-9.]*\) .*seen_mm=\([-0-9.]*\),\([-0-9.]*\),\([-0-9.]*\).*/\1,\2,\3,\4,\5,\6/p' "$out.log" >> "$out.csv"
echo "$(($(wc -l < "$out.csv") - 1)) frames traced; film $out.webm"
