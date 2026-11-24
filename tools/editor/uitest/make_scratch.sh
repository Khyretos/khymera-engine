#!/usr/bin/env bash
# make_scratch.sh DIR: a small stand-in for the engine's source folder, so the editor's Projects page works on a copy and
# New game / Save never touch the real checkout: games/template (New game copies it), games/uitest_lua (a Lua-only
# game that runs on the built kke_demo), tools/new_game.cmake, and the folders the page looks for.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
D=$1
rm -rf "$D"
mkdir -p "$D/demos" "$D/games" "$D/engine/include/kke" "$D/tools"
cp "$ROOT/tools/new_game.cmake" "$D/tools/"
cp -r "$ROOT/games/template" "$D/games/template"
cp -r "$ROOT/games/first_lua_game" "$D/games/uitest_lua"
rm -rf "$D/games/uitest_lua/assets/unity-store"
sed -i 's/"Break the Targets"/"UI Test Lua Game"/' "$D/games/uitest_lua/game.json"
echo "$D"
