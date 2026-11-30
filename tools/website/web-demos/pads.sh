#!/usr/bin/env bash
# pads.sh BASE [ID] [PAD...]: emulated controllers and keys against a running site (the preview's address or the public
# one), in Chromium and Firefox. ID: the demo played (default template). Results in $WORK/results/pads-BROWSER.jsonl,
# screenshots in $WORK/results/pads/; exit 1 when a case fails.
. "$(dirname "$0")/common.sh"
set -o pipefail
base=${1:?usage: pads.sh BASE [ID] [PAD...]}; shift
id=${1:-template}; [ $# -eq 0 ] || shift
mkdir -p "$WORK/results"; chmod 777 "$WORK/results"
status=0
for b in chromium firefox; do
    BROWSER=$b browser pads.js "${PADS_NETWORK:-host}" "$base" "$id" "$@" | tee "$WORK/results/pads-$b.jsonl" || status=1
done
exit $status
