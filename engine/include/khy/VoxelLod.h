#pragma once
// VoxelLod: smooth voxel ground meshed coarser far away, without cracks where a coarse block meets a
// finer one (docs/PROCEDURAL_WORLDS.md phase P2, docs/VOXELS.md "Far ground").
//
// The Transvoxel algorithm (Eric Lengyel, "Voxel-Based Terrain for Real-Time Virtual Simulations",
// 2010, https://transvoxel.org/): a block at level `lod` reads every 2^lod-th point, so it has 1/8
// the cells of the level below per step. Its regular cells use Lengyel's modified marching cubes
// (his tables, MIT: engine/src/TransvoxelTables.inc). On a side that meets a block one level finer,
// a thin slab of transition cells joins the coarse cells to the fine side's points: the fine side
// gets exactly the vertices the finer block makes there, and the coarse cells next to that side are
// pulled in by `transitionWidth` to make room (his section 4.4). Two blocks that meet share every
// vertex bit for bit, the same as Isosurface's chunks do.
//
// Pure function of the field's samples (no renderer, no physics): tests/test_voxel_lod.cpp.
#include "khy/Isosurface.h"
#include "khy/VoxelField.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace khy::voxel {

// One block to mesh at one level of detail.
struct LodBlock {
    glm::ivec3 lo{ 0 };       // the field point at the block's lowest corner
    int lod = 0;              // 0 = every point, 1 = every 2nd, 2 = every 4th...
    int cells = 16;           // cells per side; the block spans cells * 2^lod points
    // Sides that meet a block one level finer (bit f: 0 -x, 1 +x, 2 -y, 3 +y, 4 -z, 5 +z). Only
    // for lod >= 1; the finer neighbour does nothing special on its side.
    uint8_t finerSides = 0;
    float transitionWidth = 0.5f; // of a cell: how far the coarse cells move in for the slab
};

// The side bit of a block that lies on the -axis (side 0) or +axis (side 1).
constexpr uint8_t lodSide(int axis, int side) { return uint8_t(1u << (axis * 2 + side)); }

// What meshing one block reads: a copy of the field's points round it (every point, one block step
// of margin for the slope), so a worker can mesh it while the game edits the field.
struct LodInput {
    LodBlock block;
    std::vector<Sample> samples; // side^3, x fastest
    glm::ivec3 first{ 0 };       // the field point of samples[0]
    int side = 0;
    glm::ivec3 points{ 0 };      // the field's points per axis
    glm::vec3 origin{ 0.0f };
    float cell = 0.5f;
};
// Copies what `block` needs from the field (on the thread that owns the field).
void gatherLod(const Field& field, const LodBlock& block, LodInput& out);
// Meshes it into `out` (cleared first): world positions, unit normals from the samples' slope, the
// material of the solid end. Thread-safe: may run on any thread.
void meshLod(const LodInput& in, ChunkMesh& out);
// Both at once.
void meshLodBlock(const Field& field, const LodBlock& block, ChunkMesh& out);

} // namespace khy::voxel
