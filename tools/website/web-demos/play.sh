#!/usr/bin/env bash
# play.sh BASE [chromium|firefox...]: press every Play button on a running site as a visitor would (BASE like the
# preview's address or the public one). Screenshots in $WORK/results/; exit 1 when one fails.
. "$(dirname "$0")/common.sh"
base=${1:?usage: play.sh BASE [browsers]}; shift
mkdir -p "$WORK/results"; chmod 777 "$WORK/results"
browser play.js "${PLAY_NETWORK:-host}" "$base" "$@"
