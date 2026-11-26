#!/usr/bin/env bash
# Build everything with your own assets (task 58, docs/BUILDING.md "Two ways to build").
#
#   build-setup/build-own.sh /path/that/holds/assets
#
# The folder is the one that holds assets/ (assets/synty, assets/sprites, ...), see docs/ASSETS.md. It is
# baked in as the default KKE_ASSET_ROOT; setting KKE_ASSET_ROOT yourself still wins. The same thing in two
# CMake commands (also the Windows steps):
#   cmake --preset own-assets -DKKE_OWN_ASSETS_DIR=/path/that/holds/assets
#   cmake --build --preset own-assets
set -euo pipefail
if [ $# -lt 1 ] || [ ! -d "$1" ]; then
    echo "usage: build-setup/build-own.sh /path/that/holds/assets   (a folder that exists)" >&2
    exit 2
fi
root="$(cd "$1" && pwd)"
shift
cd "$(dirname "$0")/.."
cmake --preset own-assets -DKKE_OWN_ASSETS_DIR="$root" "$@"
cmake --build --preset own-assets
