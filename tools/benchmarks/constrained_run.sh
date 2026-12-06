#!/usr/bin/env bash
# PF9: the constrained run. Each demo under `taskset` to N cores, a few seconds of frames, the hardware target the engine
# picked and the milliseconds a frame (two runs of different length, the difference). Prints a markdown table.
#   tools/benchmarks/constrained_run.sh <build dir> <cores: 0-1 or 0-3> demo [demo ...]
# In the cloud the GPU is a CPU (lavapipe), so the numbers are a CPU stand-in for a weak machine, not an iGPU's: they rank
# the demos against each other and show what starts; the real-iGPU check is on a weak PC or the Mac Air.
set -u
build=$1; cores=$2; shift 2
echo "| demo | cores | target picked | ms a frame | fps | 16.7 ms | 33.3 ms |"
echo "|---|---|---|---|---|---|---|"
# Frame cost = (wall time of a run of B frames - wall time of a run of A frames) / (B - A): the start-up cost cancels out.
A=${CR_A:-20}; B=${CR_B:-60}
run() { # demo frames -> seconds, and the target line in $log
  local t0 t1; t0=$(date +%s.%N)
  KHY_WINDOW=960x540 KHY_QUIT_AT_FRAME=$2 timeout 900 taskset -c "$cores" xvfb-run -a -s "-screen 0 1280x720x24" "$1" > "$log" 2>&1
  t1=$(date +%s.%N); python3 -c "print($t1-$t0)"
}
for demo in "$@"; do
  exe=$(ls "$build"/bin/demos/"$demo" "$build"/bin/games/"$demo" 2>/dev/null | head -1)
  log=$(mktemp)
  ta=$(run "$exe" $A); tb=$(run "$exe" $B)
  target=$(grep -o "Hardware target: [a-z-]*" "$log" | head -1 | sed 's/Hardware target: //')
  if ! grep -q "Hardware target" "$log"; then echo "| $demo | $cores | ? | did not finish | | | |"; rm -f "$log"; continue; fi
  ms=$(python3 -c "print(round(($tb-$ta)*1000/($B-$A),1))")
  fps=$(python3 -c "print(round(1000/$ms,1))")
  ok16=$(python3 -c "print('yes' if $ms<=16.7 else 'no')"); ok33=$(python3 -c "print('yes' if $ms<=33.3 else 'no')")
  echo "| $demo | $cores | $target | $ms | $fps | $ok16 | $ok33 |"
  rm -f "$log"
done
