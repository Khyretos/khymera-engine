#!/usr/bin/env bash
# Regenerates the committed FlatBuffers readers from engine/schemas/*.fbs
# (docs/BAKING_DATA.md). Needs flatc of the version vendored in
# third_party/flatbuffers (v25.12.19; the generated headers check it). Only the
# runtime is vendored; no flatc yet? Build one from that tag:
#   git clone --depth 1 -b v25.12.19 https://github.com/google/flatbuffers /tmp/flatbuffers
#   cmake -S /tmp/flatbuffers -B /tmp/flatc -DCMAKE_BUILD_TYPE=Release \
#         -DFLATBUFFERS_BUILD_TESTS=OFF && cmake --build /tmp/flatc --target flatc -j8
#   FLATC=/tmp/flatc/flatc tools/bakedata/regen_schemas.sh
set -euo pipefail
cd "$(dirname "$0")/../.."
FLATC=${FLATC:-flatc}
want="flatc version 25.12.19"
have=$("$FLATC" --version)
if [ "$have" != "$want" ]; then
    echo "need $want, found: $have" >&2
    exit 1
fi
for schema in engine/schemas/*.fbs; do
    "$FLATC" --cpp --scoped-enums --no-emit-min-max-enum-values -o engine/generated/baked "$schema"
    # The readers use std::vector; tools/ci/check_std_includes.py wants it named.
    out="engine/generated/baked/$(basename "$schema" .fbs)_generated.h"
    sed -i 's|^#include "flatbuffers/flatbuffers.h"$|#include "flatbuffers/flatbuffers.h"\n\n#include <vector>|' "$out"
    echo "regenerated from $schema"
done
