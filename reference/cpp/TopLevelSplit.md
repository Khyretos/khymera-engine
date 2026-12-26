# khy/TopLevelSplit.h

Task 126: which of a frame's ray-tracing instances go into the top level's still part, built only when it changes, and which into its moving part, built every frame (khy::RayScene). Each instance comes as a key: a hash of what it is, where it stands and how it looks (geometry, transform, mask, material). An instance whose key was there for `settleFrames` frames in a row joins the still part; the still part is kept, positions and all, until one of its instances is missing (moved, changed or gone), then made again from the instances still there plus the settled ones. Settled instances not in it yet join when there are at least `promoteAt` of them (or an eighth of the still part), so one settling box doesn't rebuild a town every frame. Task 126c: with `holes` on, a still instance that goes (a person who stood still walks off) leaves a hole at its position instead: the still part keeps its positions, the hole is hidden (mask 0) and the part is refitted, not built again. It is built again, without holes, when it grows or when holes pass an eighth of it.

- `class TopLevelSplit`: Pure bookkeeping, no GPU, linear in the instances (a 30,000-instance town: about 0.12 ms a frame on the cloud machine, where sorting the keys took 4.2): unit-tested in tests/test_top_level_split.cpp.
- `struct Result`: 
- `const Result& sort(std::span<const uint64_t> keys)`: Splits this frame's instances, given as keys in list order (the result lives until the next call).
- `void reset()`: Forgets everything (the next frame starts with nothing still).
- `size_t stillCount() const`: Instances in the still part as last built.
- `uint32_t holeCount() const`: Holes in it (hidden positions) since it was last built.
