# khy/FracturePattern.h

Credit: see khy/VoronoiFracture.h.

- `enum class FracturePattern : uint8_t`: Decided when the object is created (baked, like Chaos's pre-fractured geometry collections), costs nothing at runtime — and fewer, bigger pieces are also *cheaper* to simulate than a cloud of single tets.
- `const char* fracturePatternName(FracturePattern p)`: The pattern's name.
- `std::vector<uint32_t> fractureChunks(const TetMeshData& mesh, FracturePattern pattern, float chunkSize, uint32_t seed)`: Chunk id per tet. `chunkSize` is the rough chunk diameter in metres; `seed` makes it repeatable (same seed, same cracks).
- `std::vector<uint16_t> fractureFlagsFromChunks(const TetMeshData& mesh, const std::vector<uint32_t>& chunkOfTet)`: FEMFX tet flags from chunk ids: FACEn_FRACTURE_DISABLED on every face shared by two tets of the same chunk (face n = the face opposite corner n, FEMFX's convention).
- `void jitterInteriorVertices(TetMeshData& mesh, float amount, uint32_t seed)`: Moves every vertex that isn't on the outer surface by up to `amount` (metres) in random directions, rejecting moves that would change a tet's volume by more than -40%/+60% (FEMFX's solver blows up on badly shaped tets). Keep `amount` <= ~12% of the cell size. Crack faces then look rough instead of following the voxel grid, and the outer shape is unchanged.
- `std::vector<uint32_t> faceConnectedComponents(const TetMeshData& mesh)`: Face-connected components: component id per tet. Two tets are connected only if they share a whole face (FEMFX can't hold tets together through a shared edge or corner).
- `size_t chunkCount(const std::vector<uint32_t>& chunkOfTet)`: Number of distinct chunks (for stats and tests).
