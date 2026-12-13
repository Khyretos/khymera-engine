#!/bin/bash
# Proves refresh-playable.sh refuses while a playable game runs (and goes on once it has gone), on throw-away folders.
# A stand-in process is started from play-games/chaos_buddies. Exit 0 = the guard works.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../.." && pwd)
tmp=$(mktemp -d)
pid=
trap '[ -z "$pid" ] || kill "$pid" 2>/dev/null || true; rm -rf "$tmp"' EXIT
game="$tmp/builds/play-games/chaos_buddies"
mkdir -p "$game" "$tmp/bin/games" "$tmp/bin/runtime"
cp "$(command -v sleep)" "$game/chaos_buddies"
git -C "$repo" rev-parse claude/integration >"$tmp/bin/build-stamp.txt"
refresh() { KHY_REPO="$repo" KHY_BUILDS="$tmp/builds" bash "$here/refresh-playable.sh" "$tmp/bin" >"$tmp/out" 2>&1; }

"$game/chaos_buddies" 60 &
pid=$!
sleep 0.2
got=0; refresh || got=$?
[ "$got" = 3 ] || { echo "FAILED: a game is running and refresh ended $got, not 3"; cat "$tmp/out"; exit 1; }

kill "$pid"; wait "$pid" 2>/dev/null || true; pid=
got=0; refresh || got=$?
# A real game elsewhere does not count: these are throw-away folders.
[ "$got" = 0 ] || { echo "FAILED: no game is running and refresh ended $got, not 0"; cat "$tmp/out"; exit 1; }
echo "OK: refuses with a game running (exit 3), goes on without one (exit 0)"
