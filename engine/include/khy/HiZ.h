#pragma once

// PF7: the depth pyramid GPU occlusion tests boxes against (engine/shaders/hiz_build.comp and the occluded() test
// in gpu_cull.comp), on the CPU, step for step: for tests, and for tools that want the same answer. Depth is
// Vulkan's (0 near, 1 far, LESS_OR_EQUAL), row 0 at the top (clip y -1).
//
// Level 0 is the depth as it is; each level after it holds the farthest depth of the 2x2 texels under it (3 on
// a last row or column when the level above is odd). A box counts as hidden only when its nearest point is
// behind the farthest depth of every pyramid texel its rectangle (one pixel wider each way) touches.
// Hierarchical Z: Greene, Kass and Miller, "Hierarchical Z-Buffer Visibility" (SIGGRAPH 1993).

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace khy {

// A farthest-depth pyramid and the box test against it (PF7), as the GPU does them.
struct HiZPyramid {
    std::vector<std::vector<float>> levels; // levels[l][y * size.x + x]
    std::vector<glm::uvec2> sizes;

    // From a depth image of width x height (row 0 at the top).
    static HiZPyramid build(const std::vector<float>& depth, uint32_t width, uint32_t height);
    // The farthest depth kept at texel (x, y) of `level` (0 = the depth image itself).
    float at(uint32_t level, uint32_t x, uint32_t y) const { return levels[level][y * sizes[level].x + x]; }
    // True when the world box lo..hi is behind the pyramid everywhere it covers, seen through viewProj.
    bool occluded(const glm::mat4& viewProj, const glm::vec3& lo, const glm::vec3& hi) const;
};

} // namespace khy
