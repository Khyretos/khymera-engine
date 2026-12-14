#!/usr/bin/env bash
# G262 r2 proof run: the jiggle demo's woman filmed at a fixed 1/60 s step, with the [g262] numbers lines (every 2 s:
# the solver's ms per frame, its points, how far breasts and buttocks moved each way, the stick's press).
#   tools/jiggle/g262r2_film.sh BIN_DIR OUT_PREFIX [SOLVER] [MODE] [BODY]
#     SOLVER  springs (default) | jolt | femfx
#     MODE    tour (default: stand, jog, jump, sprint, stop dead, jump, walk; 17 s, from the side)
#             stick (she stands; a stick passes in front of her breasts left to right and back, then behind her
#             buttocks, pressing 1.2 cm in and pushing the parts; 7 s) | dent (the same, the stick only dents the skin)
#     BODY    left out: the binary's own (r2: the UBC woman; before r2: Vitruvian) | ubc | vitruvian | a file
# Writes OUT_PREFIX.webm and OUT_PREFIX.log. Run on a binary from before r2 (MODE tour, no BODY) for the "before" film: that binary
# ignores SOLVER and shows the Vitruvian woman.
set -euo pipefail
bin="$1"; out="$2"; solver="${3:-springs}"; mode="${4:-tour}"; body="${5:-}"
seconds=17; stick=0; stickmode=push; view="${KHY_JIGGLE_VIEW:-0,-0.05,1.6}"
case "$mode" in
    tour) ;;
    stick) seconds=7; stick=1 ;;
    dent) seconds=7; stick=1; stickmode=dent ;;
    *) echo "MODE: tour, stick or dent" >&2; exit 2 ;;
esac
frames=$((seconds * 60))
cd "$bin/demos"
env KHY_MAIN_MENU=0 KHY_SKIP_INTRO=1 KHY_JIGGLE_SCENE=body KHY_JIGGLE_MOVE=4 KHY_JIGGLE_HAIR=bald KHY_JIGGLE_VIEW="$view" \
    KHY_JIGGLE_SOLVER="$solver" KHY_JIGGLE_STICK="$stick" KHY_JIGGLE_STICK_MODE="$stickmode" ${body:+KHY_JIGGLE_BODY="$body"} \
    KHY_FIXED_DT=0.016667 KHY_VIDEO_RECORD="$out.webm" KHY_VIDEO_RECORD_SECONDS="$seconds" KHY_VIDEO_RECORD_FPS=30 \
    KHY_QUIT_AT_FRAME="$((frames + 30))" ./jiggle_demo > "$out.log" 2>&1 || true
echo "$(grep -c '\[g262\]' "$out.log" || true) numbers lines; film $out.webm"
grep '\[g262\]' "$out.log" | tail -3 || true
