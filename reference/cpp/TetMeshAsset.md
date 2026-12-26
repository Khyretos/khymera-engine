# khy/TetMeshAsset.h

A tetrahedral mesh as plain data, and the .ktet.json file format to store one. Produced at runtime by khy::voxelizeToTets (VoxelTets.h); the file format is kept for asset cooking — saving pre-built tet meshes so props don't need voxelizing at load time. (The offline CGAL tool that used to write these files was removed; see docs/HISTORY.md.)

- `struct TetMeshData`: A tetrahedral mesh as plain data, and the .ktet.json file format to store one. Produced at runtime by khy::voxelizeToTets (VoxelTets.h); the file format is kept for asset cooking — saving pre-built tet meshes so props don't need voxelizing at load time. (The offline CGAL tool that used to write these files was removed; see docs/HISTORY.md.)
- `TetMeshData loadTetMeshFromFile(const std::string& path)`: Throws std::runtime_error on any failure — missing file, malformed JSON, or an internally inconsistent mesh (a tet index referencing a vertex that doesn't exist). Matches this engine's existing error-handling convention elsewhere (PhysicsModule, GameManifest) rather than returning an optional/null and leaving the caller to guess why.
