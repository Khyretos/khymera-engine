#!/usr/bin/env bash
# The constrained run (PF9, docs/PLATFORMS.md "Constrained test"): the demos on a few cores and a RAM cap, as a weak PC
# would run them, with NO target asked for, so the run also shows that auto-detection picks the Low preset.
#
#   tools/benchmarks/constrained.sh BIN_DIR OUT_DIR [--cores 0-1] [--ram 4G] ID...   (ids: profile.sh --list)
#   python3 tools/benchmarks/constrained_table.py OUT_DIR           the table, ms against 16.7 and 33.3
#
# --cores   the CPUs the run may use (taskset list, default 0-1: two threads)
# --ram     the memory cap (systemd-run --user MemoryMax, default 4G); without systemd the cap is skipped and says so
# The program reads its own limits (taskset, cpu.max, memory.max), so it picks "desktop-low" by itself. KKE_TARGET is
# unset here on purpose; set KKE_TARGET=desktop to run the same demos with the normal settings on the same cores.
set -euo pipefail
CORES=0-1
RAM=4G
while [ $# -gt 0 ]; do
    case "$1" in
        --cores) CORES=$2; shift 2 ;;
        --ram) RAM=$2; shift 2 ;;
        *) break ;;
    esac
done
if [ $# -lt 3 ]; then
    sed -n '2,12p' "$0" | sed 's/^# \{0,1\}//'
    exit 2
fi
BIN=$1
OUT=$2
shift 2
HERE=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$OUT"
unset KKE_TARGET
cmd=("$HERE/profile.sh" "$BIN" "$OUT" "$@")
if command -v systemd-run >/dev/null 2>&1 && systemd-run --user --scope -q -p MemoryMax="$RAM" true 2>/dev/null; then
    echo "constrained run: cores $CORES, RAM cap $RAM (systemd scope)"
    exec systemd-run --user --scope -q -p MemoryMax="$RAM" -p MemorySwapMax=0 taskset -c "$CORES" "${cmd[@]}"
fi
echo "constrained run: cores $CORES, NO RAM cap (no systemd user scope here; peak memory is in the table)" >&2
exec taskset -c "$CORES" "${cmd[@]}"
