#!/usr/bin/env bash
# Run the editor UI tests (README.md). The driver starts the editor itself, on a clean profile, and quits it.
#   tools/editor/uitest/run.sh crawl|scenario|all [OUT_DIR]
# The editor window opens, so start this through the window rule that keeps game windows in the middle of DP-3:
#   bash /media/development/Software/khymera-engine-bundles/scripts/ws7.sh uitest "$PWD/tools/editor/uitest/run.sh all" 3000
# (ws7.sh drops the caller's environment: put KHY_BIN=... or UITEST_ARGS=... in /tmp/khy-uitest.env.)
set -uo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../../.." && pwd)
[ -f /tmp/khy-uitest.env ] && . /tmp/khy-uitest.env
WHAT=${1:-all}
OUT=${2:-$ROOT/showcase/editor/uitest}
SCRATCH=${KHY_UITEST_SCRATCH:-${TMPDIR:-/tmp}/khy-uitest-repo}
"$HERE/make_scratch.sh" "$SCRATCH" > /dev/null
export UITEST_DISPLAY=DP-3   # the driver refuses to run without it; windows go on DP-3 only
exec python3 "$HERE/driver.py" "$WHAT" --out "$OUT" --root "$ROOT" --repo "$SCRATCH" ${KHY_BIN:+--bin "$KHY_BIN"} ${UITEST_ARGS:-}
