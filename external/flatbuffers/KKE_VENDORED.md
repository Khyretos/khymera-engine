# FlatBuffers in kke

From https://github.com/google/flatbuffers at tag v25.2.10, commit
1c514626e83c20fffa8557e75641848e1e15cd5e (2025-02-10), Apache-2.0
(LICENSE).

Kept: the header-only runtime, `include/flatbuffers/flatbuffers.h` and the
headers it includes (builder, verifier, tables, vectors, strings). That is
all kke uses: the readers generated from engine/schemas/ are committed
(engine/generated/baked/, tools/bakedata/regen_schemas.sh), so no build needs
flatc. Left out: flatc and its code generators, flexbuffers, reflection,
grpc, the other languages, the tests and the build files.

No changes to Google's files.
