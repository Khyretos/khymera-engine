#!/usr/bin/env bash
# Ranks the engine's systems on this machine, one demo per call
# (docs/PROFILING.md "Ranking the systems").
#
#   tools/benchmarks/profile.sh BIN_DIR OUT_DIR ID...   measure these demos (ids: --list)
#   tools/benchmarks/profile.sh BIN_DIR OUT_DIR --list  the ids
#   PROFILE_CAPTURE=1 tools/benchmarks/profile.sh ...   also a Perfetto capture of each
#                                                 (300 frames from frame 1200)
#   python3 tools/benchmarks/rank_systems.py OUT_DIR --out PROFILE.md   the ranking
#
# BIN_DIR is the build's bin folder (it holds benchmark/kke_benchmark and the
# demos). Every demo runs at a pinned 1280x720 window (KKE_WINDOW), uncapped,
# with KKE_FIXED_DT=60: every frame advances exactly one 60 Hz frame, so a
# frame's fixed-step work (physics, simulation) is what it costs at 60 fps,
# not a sliver of it as when an uncapped frame takes 2 ms. KKE_QUIT_AT_FRAME
# is only a guard against a demo that never ends. Results land in
# OUT_DIR/<id>/ (a kke-benchmark-*.json each, with the logs and pictures).
set -euo pipefail

if [ $# -lt 3 ]; then
    sed -n '2,17p' "$0" | sed 's/^# \{0,1\}//'
    exit 2
fi
BIN=$(cd "$1" && pwd)
OUT=$2
shift 2
REPO=$(cd "$(dirname "$0")/../.." && pwd)
BENCH="$BIN/benchmark/kke_benchmark"
[ -x "$BENCH" ] || { echo "no $BENCH: build the kke_benchmark target first" >&2; exit 1; }
mkdir -p "$OUT"
SUITE="$OUT/profile_suite.yaml"
sed "s|@REPO@|$REPO|g" "$REPO/tools/benchmarks/profile_suite.yaml" > "$SUITE"

if [ "$1" = "--list" ]; then
    exec "$BENCH" --suite "$SUITE" --list
fi

export KKE_WINDOW="${KKE_WINDOW:-1280x720}"
export KKE_FIXED_DT="${KKE_FIXED_DT:-60}"
export KKE_QUIT_AT_FRAME="${KKE_QUIT_AT_FRAME:-200000}"
export KKE_SKIP_INTRO=1
export KKE_BENCH_SHOTS="${KKE_BENCH_SHOTS:-1}"

status=0
for id in "$@"; do
    dir="$OUT/$id"
    mkdir -p "$dir"
    if [ "${PROFILE_CAPTURE:-0}" = "1" ]; then
        export KKE_PROFILE="$dir/$id-trace.json:300@1200"
    else
        unset KKE_PROFILE
    fi
    echo "== $id (window $KKE_WINDOW, fixed dt $KKE_FIXED_DT)"
    if ! "$BENCH" --suite "$SUITE" --only "$id" --out "$dir" --no-wait --no-open; then
        echo "   $id: kke_benchmark failed (see $dir)" >&2
        status=1
    fi
done
exit $status
