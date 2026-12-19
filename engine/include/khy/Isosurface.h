#pragma once
// Isosurface: turns one chunk of a khy::voxel::Field into triangles
// (docs/VOXELS.md, docs/PROCEDURAL_WORLDS.md phase P1, task 164). Four
// meshers, one per look; each reads the chunk's points plus two on every
// side, so two chunks build the same vertices where they meet, bit for bit
// (no cracks, no seams in the lighting).
//
//   Smooth  marching cubes (Lorensen & Cline 1987). Soft ground: dirt, sand,
//           caves. One vertex on every edge the surface crosses, normals from
//           the field's slope. The case table is not copied from anywhere: it
//           is built at start-up from marching squares on the cube's six
//           faces (one rule for faces with two solid corners across, so
//           neighbouring cubes always agree and the mesh is watertight).
//   Sharp   dual contouring (Ju, Losasso, Schaefer & Warren 2002). One vertex
//           per cell, placed where the planes of its crossings meet (a small
//           least-squares solve, pulled to their middle where they don't pin
//           it: Schaefer & Warren's mass-point bias), so cut stone keeps its
//           corners and edges. Faces of "sharp" materials are drawn flat.
//   Nets    surface nets (Gibson 1998): dual contouring's vertex at the middle
//           of the crossings. Smooth, about the cost of marching cubes, fewer
//           triangles.
//   Blocks  greedy meshing (as in Mikola Lysenko, "Meshing in a Minecraft
//           game", 0fps 2012): a cube per solid point, faces between solid and
//           air only, neighbouring faces of one material merged into big quads.
//
// Pure functions of the samples (no renderer, no physics): tested headless
// in tests/test_voxels.cpp.
#include "khy/VoxelField.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace khy::voxel {

// The way the surface is made: smooth, sharp, nets or blocks.
enum class Mesher : uint8_t { Smooth, Sharp, Nets, Blocks };
const char* mesherName(Mesher m);              // "smooth", "sharp", "nets", "blocks"
bool mesherFromName(const std::string& name, Mesher& out); // those names back; false (out untouched) for others

// How to mesh a chunk: the mesher and its settings.
struct MeshOptions {
    Mesher mesher = Mesher::Smooth;
    // Sharp: how hard a vertex is pulled to the middle of its crossings
    // where the planes leave it free (0 = pure planes, may overshoot; 1 = nets).
    float bias = 0.05f;
    // Sharp: faces of materials with Material::sharp drawn flat (false: all smooth).
    bool flatSharp = true;
};

// What one chunk's mesher makes, in world space.
struct ChunkMesh {
    std::vector<glm::vec3> positions, normals;
    std::vector<uint8_t> materials; // per vertex
    std::vector<uint32_t> indices;  // triangles
    glm::vec3 lo{ 0.0f }, hi{ 0.0f };
    // How many triangles it has.
    size_t triangles() const { return indices.size() / 3; }
    // Empties it.
    void clear();
};

// The points a chunk's mesher reads: from 2 before the chunk to 4 past it.
inline constexpr int kPad = 2;
inline constexpr int kBlock = kChunk + 5;
// What is needed to mesh one chunk: its samples and neighbours.
struct ChunkInput {
    std::vector<Sample> samples; // kBlock^3, x fastest
    glm::ivec3 chunk{ 0 };       // which chunk
    glm::ivec3 points{ 0 };      // the field's points per axis
    glm::vec3 origin{ 0.0f };    // the field's corner
    float cell = 0.5f;
    std::vector<Material> materials; // for sharp-or-not (a copy: the job may run on a worker)
};
// Collects the samples of a chunk from the field.
void gatherChunk(const Field& field, int index, ChunkInput& out);
// Fills `out` (cleared first). Thread-safe: may run on any thread.
void meshChunk(const ChunkInput& in, const MeshOptions& options, ChunkMesh& out);

// Marching cubes' generated table: triangles (as edge numbers, 3 per
// triangle) for each of the 256 corner cases. Corner k is at
// (k & 1, k >> 1 & 1, k >> 2 & 1); edge e joins edgeCorners(e).
const std::vector<std::vector<uint8_t>>& marchingCubesTable();
void edgeCorners(int edge, int& a, int& b); // the two corners (0..7) edge 0..11 joins

} // namespace khy::voxel
