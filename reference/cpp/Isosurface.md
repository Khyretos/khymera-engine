# khy/Isosurface.h

Isosurface: turns one chunk of a khy::voxel::Field into triangles (docs/VOXELS.md, docs/PROCEDURAL_WORLDS.md phase P1, task 164). Four meshers, one per look; each reads the chunk's points plus two on every side, so two chunks build the same vertices where they meet, bit for bit (no cracks, no seams in the lighting).

- `enum class Mesher : uint8_t`: The way the surface is made: smooth, sharp, nets or blocks.
- `const char* mesherName(Mesher m)`: "smooth", "sharp", "nets", "blocks"
- `bool mesherFromName(const std::string& name, Mesher& out)`: those names back; false (out untouched) for others
- `struct MeshOptions`: How to mesh a chunk: the mesher and its settings.
- `struct ChunkMesh`: What one chunk's mesher makes, in world space.
- `size_t triangles() const`: How many triangles it has.
- `void clear()`: Empties it.
- `struct ChunkInput`: What is needed to mesh one chunk: its samples and neighbours.
- `void gatherChunk(const Field& field, int index, ChunkInput& out)`: Collects the samples of a chunk from the field.
- `void meshChunk(const ChunkInput& in, const MeshOptions& options, ChunkMesh& out)`: Fills `out` (cleared first). Thread-safe: may run on any thread.
- `const std::vector<std::vector<uint8_t>>& marchingCubesTable()`: Marching cubes' generated table: triangles (as edge numbers, 3 per triangle) for each of the 256 corner cases. Corner k is at (k & 1, k >> 1 & 1, k >> 2 & 1); edge e joins edgeCorners(e).
- `void edgeCorners(int edge, int& a, int& b)`: the two corners (0..7) edge 0..11 joins
