#pragma once

#include "kke/ModelAsset.h"

namespace kke {

// Cheaper copies of a model for crowds and distance (meshoptimizer, MIT).
// Skinned models stay skinned: simplification only drops vertices, so
// every vertex that's left keeps its own bone weights. Unit-tested in
// tests/test_mesh_lod.cpp.
//
//   kke::ModelData goblin = kke::loadSidekickCharacter(...); // 18k triangles
//   kke::weldModel(goblin);                      // shared vertices merged
//   kke::ModelData far = kke::simplifyModel(goblin, 0.15f); // ~2.7k

// Merges vertices that are identical in every attribute (FBX files store
// one vertex per triangle corner), per mesh part, and optimizes the
// index order for the GPU's vertex cache. Returns vertices removed.
size_t weldModel(ModelData& model);

// How much to simplify: the biggest error allowed and more.
struct SimplifyOptions {
    // Largest allowed deviation, as a fraction of the mesh's size
    // (0.02 = 2%). The target isn't met when it would take more than this.
    float maxError = 0.02f;
    // Keep the edges of open mesh parts where they are (seams between
    // separately modelled pieces, like a Sidekick character's parts).
    bool lockBorders = false;
    // Weight of normals and UVs against positions (0 = shape only).
    float attributeWeight = 0.5f;
    // Let collapses cross UV and normal seams (hard edges, texture
    // islands). Far more reduction on low-poly art whose every face is its
    // own island (Synty), for a little colour bleed at the seams.
    bool acrossSeams = false;
    // Remove small disconnected pieces (rivets, teeth) once they'd be
    // smaller than the error allows.
    bool prune = false;
};

// A copy with about `ratio` of each mesh part's triangles (0..1), welded
// first. Parts too small to simplify (under 64 triangles) are kept.
ModelData simplifyModel(const ModelData& model, float ratio, const SimplifyOptions& options = {});

// About `ratio` of a mesh part's triangles as a new index list into the
// part's own, unchanged vertices (corners at the same position count as
// one, so an unwelded FBX part simplifies too): what KKE ray tracing traces
// over a skinned part's skinned vertices (ENG-F02). Shape only; seams and
// small pieces may go. Parts under 64 triangles come back whole.
std::vector<uint32_t> simplifyIndices(const ModelMesh& mesh, float ratio, float maxError = 0.05f);

// The same, for a level of detail that is DRAWN (kke::buildLodChain): every
// triangle left keeps corners whose normal and UV belong to it, because
// collapses never cross a normal or UV seam (corners identical in every
// attribute count as one vertex, so an unwelded FBX part still simplifies).
// Flat-shaded low-poly art (Synty: every face its own normals) hardly
// simplifies this way, and that is right: simplifyIndices' shape-only
// collapse would hand a face the normals and palette UVs of its neighbours,
// the faceted "triangle look" and odd shadows of task 194. Normals and UVs
// also weigh in on where it collapses. Parts under 64 triangles come back whole.
std::vector<uint32_t> simplifyIndicesKeepSeams(const ModelMesh& mesh, float ratio, float maxError = 0.05f);

// Task 194b: the far levels of flat-shaded art, which simplifyIndicesKeepSeams leaves whole (every face its own
// normals, so every edge is a seam): corners at one position with one palette colour (UV within 1/256) count as one
// vertex, so collapses happen inside a colour area and never across a colour border, and every corner of a triangle
// that is left is then, of the original corners at that point, the one whose normal is closest to the triangle's
// own. A merged flat face is lit as itself (no neighbour's light or colour: the 194 look), and the 51k copies of a
// Synty town get real levels again. `badShare` (optional) is the share of the level's area with a corner more than
// `badDegrees` off its face (curved art simplified too far); buildLodChain drops a level with too much of it.
std::vector<uint32_t> simplifyIndicesFaceted(const ModelMesh& mesh, float ratio, float maxError = 0.05f, float* badShare = nullptr,
                                             float badDegrees = 20.0f);

} // namespace kke
