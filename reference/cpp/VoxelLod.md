# khy/VoxelLod.h

VoxelLod: smooth voxel ground meshed coarser far away, without cracks where a coarse block meets a finer one (docs/PROCEDURAL_WORLDS.md phase P2, docs/VOXELS.md "Far ground").

- `struct LodBlock`: One block to mesh at one level of detail.
- `constexpr uint8_t lodSide(int axis, int side)`: The side bit of a block that lies on the -axis (side 0) or +axis (side 1).
- `struct LodInput`: What meshing one block reads: a copy of the field's points round it (every point, one block step of margin for the slope), so a worker can mesh it while the game edits the field.
- `void gatherLod(const Field& field, const LodBlock& block, LodInput& out)`: Copies what `block` needs from the field (on the thread that owns the field).
- `void meshLod(const LodInput& in, ChunkMesh& out)`: Meshes it into `out` (cleared first): world positions, unit normals from the samples' slope, the material of the solid end. Thread-safe: may run on any thread.
- `void meshLodBlock(const Field& field, const LodBlock& block, ChunkMesh& out)`: Both at once.
