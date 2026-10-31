#!/usr/bin/env bash
# Regenerates the committed FlatBuffers readers from engine/schemas/*.fbs
# (docs/BAKING_DATA.md). Needs flatc of the same version the build fetches
# (v25.2.10; the generated headers check it). No flatc yet? Build one:
#   cmake -S build/_deps/flatbuffers-src -B build/flatc -DCMAKE_BUILD_TYPE=Release \
#         -DFLATBUFFERS_BUILD_TESTS=OFF && cmake --build build/flatc --target flatc -j8
#   FLATC=build/flatc/flatc tools/bakedata/regen_schemas.sh
set -euo pipefail
cd "$(dirname "$0")/../.."
FLATC=${FLATC:-flatc}
want="flatc version 25.2.10"
have=$("$FLATC" --version)
if [ "$have" != "$want" ]; then
    echo "need $want, found: $have" >&2
    exit 1
fi
for schema in engine/schemas/*.fbs; do
    "$FLATC" --cpp --scoped-enums --no-emit-min-max-enum-values -o engine/src/baked "$schema"
    # The readers use std::vector; tools/ci/check_std_includes.py wants it named.
    out="engine/src/baked/$(basename "$schema" .fbs)_generated.h"
    sed -i 's|^#include "flatbuffers/flatbuffers.h"$|#include "flatbuffers/flatbuffers.h"\n\n#include <vector>|' "$out"
    echo "regenerated from $schema"
done
