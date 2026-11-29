#!/usr/bin/env bash
# serve.sh [BIN_DIR]: start the editor on a clean profile and keep it up until the file $STOP exists.
# For exploring by hand: `python3 -c "import kkui; e = kkui.Editor(7411); print(e.frame().find('File'))"`.
# Start it through ws7.sh so the window sits on DP-3:  ws7.sh serve /path/to/serve.sh
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../../.." && pwd)
BIN=${1:-${KHY_BIN:-$ROOT/build-release/bin}}
PORT=${KHY_UITEST_PORT:-7411}
STOP=${STOP:-/tmp/khy-uitest.stop}
# ws7.sh starts this through the compositor, which drops the caller's environment: settings go in this file.
[ -f /tmp/khy-uitest.env ] && . /tmp/khy-uitest.env
rm -f "$STOP"
PROFILE=$(mktemp -d "${TMPDIR:-/tmp}/khy-uitest.XXXXXX")
export XDG_DATA_HOME=$PROFILE/data XDG_CONFIG_HOME=$PROFILE/config XDG_STATE_HOME=$PROFILE/state XDG_CACHE_HOME=$PROFILE/cache
export KHY_EDITOR=1 KHY_EDITOR_PAGE=projects KHY_LIVE=$PORT KHY_WINDOW=${KHY_WINDOW:-1920x1080} KHY_REPO=${KHY_REPO:-$ROOT}
rm -f "$BIN/runtime/imgui.ini"
( cd "$BIN/editor" && exec ./khy_editor ) > "${LOG:-/tmp/khy-uitest.log}" 2>&1 &
P=$!
while [ ! -f "$STOP" ] && kill -0 $P 2>/dev/null; do sleep 1; done
kill $P 2>/dev/null; sleep 1; kill -9 $P 2>/dev/null
rm -rf "$PROFILE"
