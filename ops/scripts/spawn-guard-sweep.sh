#!/bin/bash
# G649: runs every Kreative Destruction scripted test (games/kreative_destruction/tests/*.lua) and every Chaos Buddies
# proof scene (KHY_OPTION_PROOF=<name> of games/chaos_buddies/scripts/zz_*.lua) with the spawn guard (khy/SpawnGuard.h:
# on in any test run) and lists the bad spawns. Two game runs at a time. Run from the repository:
#
#   ops/scripts/spawn-guard-sweep.sh BIN_DIR [OUT_DIR]
#
# BIN_DIR: a build's bin folder (games/kreative_destruction, games/chaos_buddies). OUT_DIR (default ./spawn-guard-sweep):
# one log per run and summary.txt ("<name> exit <code> bad <n> <first bad spawn>"). Exit 1 when any run had a bad spawn.
# KHY_SWEEP_ONLY=kd|cb runs one game; KHY_SWEEP_WINDOW (default 480x270) the window.
set -uo pipefail
bin=${1:?BIN_DIR, e.g. build/bin}
bin=$(cd "$bin" && pwd)
out=$(mkdir -p "${2:-spawn-guard-sweep}" && cd "${2:-spawn-guard-sweep}" && pwd)
root=$(cd "$(dirname "$0")/../.." && pwd)
win=${KHY_SWEEP_WINDOW:-480x270}
: > "$out/summary.txt"
note() { # NAME LOG CODE
  local bad first
  bad=$(grep -c 'bad spawn:' "$2" || true)
  first=$(grep -m1 -oE 'bad spawn: .*' "$2" | cut -c1-220)
  echo "$1 exit $3 bad $bad $first" >> "$out/summary.txt"
}
kd() { # TEST
  local f
  f=$(grep -m1 -oE "tests/run.sh $1 [0-9]+" "$root/games/kreative_destruction/tests/$1.lua" | grep -oE '[0-9]+$')
  KHY_RUN_WINDOW=$win "$root/games/kreative_destruction/tests/run.sh" "$1" "${f:-480}" --bin "$bin" > "$out/kd_$1.log" 2>&1
  note "kd_$1" "$out/kd_$1.log" $?
}
cb() { # PROOF
  (cd "$bin/games" && KHY_OPTION_PROOF=$1 KHY_MAIN_MENU=0 KHY_FIXED_DT=60 KHY_WINDOW=$win KHY_QUIT_AT_FRAME=1500 \
    timeout 3000 xvfb-run -a -s "-screen 0 ${win}x24" ./chaos_buddies > "$out/cb_$1.log" 2>&1)
  note "cb_$1" "$out/cb_$1.log" $?
}
jobs_=()
if [ "${KHY_SWEEP_ONLY:-}" != cb ]; then
  for t in "$root"/games/kreative_destruction/tests/*.lua; do jobs_+=("kd $(basename "$t" .lua)"); done
fi
if [ "${KHY_SWEEP_ONLY:-}" != kd ]; then
  # every name a zz_ file compares the proof option with ("proof") == "x", mode ~= "x", proof == "x"
  for p in $(grep -h 'proof\|mode' "$root"/games/chaos_buddies/scripts/zz_*.lua | grep -oE '[=~]= *"[a-z][a-z0-9_]*"' | grep -oE '"[a-z0-9_]+"' | tr -d '"' | sort -u); do
    jobs_+=("cb $p")
  done
fi
i=0
for j in "${jobs_[@]}"; do
  $j &
  i=$((i + 1))
  [ $((i % 2)) -eq 0 ] && wait
done
wait
bad=$(awk '$5 > 0' "$out/summary.txt" | wc -l)
echo "$((${#jobs_[@]})) runs, $bad with a bad spawn (summary: $out/summary.txt)"
awk '$5 > 0' "$out/summary.txt"
[ "$bad" -eq 0 ]
