#!/usr/bin/env bash
# Build everything with the free CC0 assets only (task 58, docs/BUILDING.md "Two ways to build").
#
#   build-setup/build-cc0.sh
#
# Works from a fresh clone. Licensed and non-free packs (Synty, Unity Asset Store, Mixamo, your own
# sprite and sound packs) are never looked for, even if they are on this machine. The same thing in
# two CMake commands (this is also what the Windows steps are):
#   cmake --preset cc0
#   cmake --build --preset cc0
set -euo pipefail
cd "$(dirname "$0")/.."
cmake --preset cc0 "$@"
cmake --build --preset cc0
python3 tools/ci/check_cc0_build.py build-cc0
