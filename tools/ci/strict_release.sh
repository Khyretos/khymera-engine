#!/usr/bin/env bash
# The strict Release build: optimised (-O3), every warning in the engine's own
# code is an error, and afterwards no warning may be left in the logs at all,
# third-party code included. Run it before a hand-off, with the newest
# compiler you have: optimised builds see more than debug builds do (the
# compiler follows the code further), and a newer GCC sees more than an older
# one. CI runs the same steps as the job "release-build" (.forgejo/workflows/ci.yml).
#
#   tools/ci/strict_release.sh [BUILD_DIR] [extra cmake arguments...]
#
# BUILD_DIR defaults to build-strict. KHY_JOBS sets the parallel compiles
# (default: all cores). KHY_STRICT_TARGETS limits what is built, for example
# KHY_STRICT_TARGETS="khy_engine khy_demo" for a quick pass.
set -euo pipefail
cd "$(dirname "$0")/../.."
dir=${1:-build-strict}
[ $# -gt 0 ] && shift
jobs=${KHY_JOBS:-$(nproc)}
mkdir -p "$dir"
cmake -S . -B "$dir" -G Ninja -DCMAKE_BUILD_TYPE=Release -DKHY_WARNINGS_AS_ERRORS=ON "$@" 2>&1 | tee "$dir/strict-configure.log"
targets=()
for t in ${KHY_STRICT_TARGETS:-}; do targets+=(--target "$t"); done
cmake --build "$dir" -j "$jobs" "${targets[@]}" 2>&1 | tee "$dir/strict-build.log"
tools/ci/check_warnings.sh "$dir/strict-configure.log" "$dir/strict-build.log"
# Citations block a release (Kees 2026-11-22, task 60c): every idea and library names its source and licence.
python3 -W error tools/ci/check_credits.py --release
python3 -W error tools/ci/check_licences.py
