#!/bin/bash
# Flaky-test hunt (G630, G679): runs khy_tests RUNS times, each time SHARDS processes at once (gtest sharding, so the
# tests run under the load of a gate), and says which tests failed in which run. Run from anywhere:
#
#   ops/scripts/suite-repeat.sh KHY_TESTS RUNS [SHARDS] [FILTER] [OUT_DIR]
#
# KHY_TESTS: the khy_tests binary (it must stay in bin/tests for its libraries). SHARDS default 4, FILTER default '*',
# OUT_DIR default ./suite-repeat (one log per run and shard). Exit 1 when any run had a failing shard.
set -uo pipefail
bin=$(cd "$(dirname "${1:?KHY_TESTS}")" && pwd)/$(basename "$1")
runs=${2:?RUNS}
shards=${3:-4}
filter=${4:-*}
out=$(mkdir -p "${5:-suite-repeat}" && cd "${5:-suite-repeat}" && pwd)
cd "$(dirname "$bin")" || exit 2
bad=0
for r in $(seq 1 "$runs"); do
  pids=()
  for s in $(seq 0 $((shards - 1))); do
    GTEST_TOTAL_SHARDS=$shards GTEST_SHARD_INDEX=$s "$bin" --gtest_brief=1 --gtest_filter="$filter" > "$out/r$r-s$s.log" 2>&1 &
    pids+=($!)
  done
  fails=0
  for p in "${pids[@]}"; do wait "$p" || fails=$((fails + 1)); done
  failed=$(grep -h '^\[  FAILED  \] [A-Za-z]' "$out"/r"$r"-s*.log | grep -v 'listed below' | sed 's/ (.*//' | sort -u | tr '\n' ' ')
  echo "run $r: $fails of $shards shards failed $failed"
  [ "$fails" -gt 0 ] && bad=$((bad + 1))
done
echo "$bad of $runs runs had a failing shard"
[ "$bad" -eq 0 ]
