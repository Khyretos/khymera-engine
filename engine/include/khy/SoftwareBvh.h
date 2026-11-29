#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <utility>
#include <vector>

namespace khy {

// Software ray tracing (ENG-F86): what khy::RayScene builds on the CPU when
// the GPU has no ray query, for the compute shaders in engine/shaders/sw_rays.glsl
// to trace. Each function here has the shader's own loop as a CPU twin, so
// the layouts are tested without a GPU (tests/test_software_bvh.cpp).

// Triangles that don't move, as tinybvh's compressed 8-wide BVH (CWBVH:
// Ylitie et al. 2017, "Efficient Incoherent Ray Traversal on GPUs Through
// Compressed Wide BVHs"): 80 bytes a node, the children's boxes quantized
// to 8 bits per side, at most 3 triangles a leaf.
struct CompressedBvh {
    std::vector<glm::vec4> nodes; // 5 per node, the root first
    std::vector<glm::vec4> tris;  // 4 per triangle: Baldwin-Weber's transform, its number in [3].w
    glm::vec3 lo{ 0.0f }, hi{ 0.0f };
};
// `indices`: three per triangle. Degenerate triangles (no area, or a
// position that isn't finite) are left out. No triangles: empty nodes.
CompressedBvh buildCompressedBvh(const std::vector<glm::vec3>& positions, const std::vector<uint32_t>& indices);
// Whether anything is hit between t = 0 and tMax along origin + t * dir
// (dir need not be unit length): the CPU twin of sw_rays.glsl's cwbvhOccluded.
bool compressedBvhOccluded(const CompressedBvh& bvh, const glm::vec3& origin, const glm::vec3& dir, float tMax);

// Triangles that move (a skinned character): a binary BVH built once from
// one pose, whose boxes the GPU refits every frame from the vertices as
// they are then (engine/shaders/sw_refit.comp), level by level from the leaves.
// The tree's shape stays, so it gets looser as the pose drifts from the
// one it was built from; the hit test stays exact.
struct RefitBvh {
    std::vector<glm::vec4> nodes;  // 2 per node: (lo, leftFirst as bits), (hi, triangle count as bits; 0: inner)
    std::vector<uint32_t> prims;   // triangle numbers, grouped by leaf
    std::vector<uint32_t> order;   // node numbers by depth, the root first
    std::vector<uint32_t> levels;  // order[levels[d] .. levels[d + 1]) are the nodes at depth d
    glm::vec3 lo{ 0.0f }, hi{ 0.0f };
};
// Builds a tree of boxes over triangles that can be refitted.
RefitBvh buildRefitBvh(const std::vector<glm::vec3>& positions, const std::vector<uint32_t>& indices);
// New boxes for the vertices now at `positions` (same count): the CPU twin of sw_refit.comp.
void refitBvh(RefitBvh& bvh, const std::vector<glm::vec3>& positions, const std::vector<uint32_t>& indices);
// The CPU twin of sw_rays.glsl's refitOccluded.
bool refitBvhOccluded(const RefitBvh& bvh, const std::vector<glm::vec3>& positions, const std::vector<uint32_t>& indices,
                      const glm::vec3& origin, const glm::vec3& dir, float tMax);

// Which instances a ray towards the sun may meet. All sun rays are
// parallel, so in a frame whose third axis points at the sun a ray is one
// point of the other two: a grid over that plane, each cell listing the
// instances whose box covers it, answers "what is above this point" with
// one look-up. It stands in for a top-level BVH for sun shadows (the
// "per-tile caster lists" of docs/GAPS.md ENG-F86). The grid covers
// `radius` metres round `centre`; instances covering more than an eighth of
// it go in one list that every ray checks.
struct SunGrid {
    glm::vec3 u{ 1, 0, 0 }, v{ 0, 0, 1 }, s{ 0, 1, 0 }; // s: towards the sun
    float u0 = 0.0f, v0 = 0.0f, cell = 1.0f;           // the grid's corner, and its cell size, in metres
    uint32_t size = 0;                                  // cells per side
    std::vector<uint32_t> cells;                        // 2 per cell: first entry, count
    std::vector<uint32_t> entries;                      // instance numbers
    uint32_t everywhereFirst = 0, everywhereCount = 0;  // the big instances, in entries too
};
// `bounds`: each instance's world box (lo, hi).
SunGrid buildSunGrid(const std::vector<std::pair<glm::vec3, glm::vec3>>& bounds, const glm::vec3& towardsSun, const glm::vec3& centre,
                     float radius, uint32_t size = 128);
// The instances a ray from `p` towards the sun may meet: its cell's and
// the big ones (sw_rays.glsl's loop over them).
void sunGridCandidates(const SunGrid& grid, const glm::vec3& p, std::vector<uint32_t>& out);
// The axes buildSunGrid uses for `towardsSun`.
void sunAxes(const glm::vec3& towardsSun, glm::vec3& u, glm::vec3& v, glm::vec3& s);

} // namespace khy
