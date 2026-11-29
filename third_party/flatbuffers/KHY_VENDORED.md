# FlatBuffers in khy

From https://github.com/google/flatbuffers at tag v25.12.19, commit
7e163021e59cca4f8e1e35a7c828b5c6b7915953 (2025-12-19), Apache-2.0
(LICENSE).

Kept: the header-only runtime, `include/flatbuffers/flatbuffers.h` and the
headers it includes (builder, verifier, tables, vectors, strings). That is
all khy uses: the readers generated from engine/schemas/ are committed
(engine/generated/baked/, tools/bakedata/regen_schemas.sh), so no build needs
flatc. Left out: flatc and its code generators, flexbuffers, reflection,
grpc, the other languages, the tests and the build files.

No changes to Google's files.
