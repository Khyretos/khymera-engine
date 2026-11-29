#!/usr/bin/env bash
# Idle soak of the editor: open it, touch nothing, sample memory and CPU every minute, fail when memory keeps growing.
#
#   tools/benchmarks/editor_soak.sh [--minutes 30] [--game bin/games/sandbox] [--out soak.csv]
#
# Needs a display (the cloud uses Xvfb :77; the PC its own). Columns: minute, rss_mb, cpu_percent_of_one_core (over that minute),
# threads, fds. The idle cap (KHY_EDITOR_IDLE_AFTER, 120 s by default here too) shows as the CPU column dropping after minute 2.
# Fails (exit 1) when, after a 5 minute warm-up, RSS grows by more than 5% or 20 MB between minute 5 and the end,
# or when descriptors or threads grow. The verdict says which.
set -u
minutes=30
game=bin/games/sandbox
out=soak.csv
while [ $# -gt 0 ]; do
    case "$1" in
        --minutes) minutes=$2; shift 2 ;;
        --game) game=$2; shift 2 ;;
        --out) out=$2; shift 2 ;;
        *) echo "unknown option $1" >&2; exit 2 ;;
    esac
done
KHY_EDITOR=1 "$game" >/dev/null 2>&1 &
pid=$!
trap 'kill $pid 2>/dev/null' EXIT
sleep 20 # start-up and first layouts
tck=$(getconf CLK_TCK)
echo "minute,rss_mb,cpu_percent,threads,fds" > "$out"
prev=$(awk '{print $14+$15}' /proc/$pid/stat 2>/dev/null || echo 0)
for m in $(seq 1 "$minutes"); do
    sleep 60
    [ -d /proc/$pid ] || { echo "the editor exited at minute $m" >&2; exit 1; }
    now=$(awk '{print $14+$15}' /proc/$pid/stat)
    rss=$(awk '/VmRSS/{printf "%.1f", $2/1024}' /proc/$pid/status)
    thr=$(awk '/Threads/{print $2}' /proc/$pid/status)
    fds=$(ls /proc/$pid/fd | wc -l)
    cpu=$(awk -v a="$now" -v b="$prev" -v t="$tck" 'BEGIN{printf "%.1f", (a-b)/t/60*100}')
    echo "$m,$rss,$cpu,$thr,$fds" >> "$out"
    prev=$now
done
python3 - "$out" <<'P'
import csv, sys
rows = list(csv.DictReader(open(sys.argv[1])))
if len(rows) < 6:
    print("too short to judge (need at least 6 minutes)"); sys.exit(1)
base, last = rows[4], rows[-1]
rss0, rss1 = float(base["rss_mb"]), float(last["rss_mb"])
bad = []
if rss1 - rss0 > max(20.0, rss0 * 0.05): bad.append(f"RSS grew {rss0:.0f} -> {rss1:.0f} MB")
if int(last["fds"]) > int(base["fds"]) + 2: bad.append(f"descriptors grew {base['fds']} -> {last['fds']}")
if int(last["threads"]) > int(base["threads"]) + 1: bad.append(f"threads grew {base['threads']} -> {last['threads']}")
print(f"minute 5: {rss0:.0f} MB, {base['cpu_percent']}% CPU; minute {last['minute']}: {rss1:.0f} MB, {last['cpu_percent']}% CPU")
print("FAIL: " + "; ".join(bad) if bad else "PASS: no growth")
sys.exit(1 if bad else 0)
P
