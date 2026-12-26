# khy/HiZ.h

PF7: the depth pyramid GPU occlusion tests boxes against (engine/shaders/hiz_build.comp and the occluded() test in gpu_cull.comp), on the CPU, step for step: for tests, and for tools that want the same answer. Depth is Vulkan's (0 near, 1 far, LESS_OR_EQUAL), row 0 at the top (clip y -1).

- `struct HiZPyramid`: A farthest-depth pyramid and the box test against it (PF7), as the GPU does them.
- `static HiZPyramid build(const std::vector<float>& depth, uint32_t width, uint32_t height)`: From a depth image of width x height (row 0 at the top).
- `float at(uint32_t level, uint32_t x, uint32_t y) const`: The farthest depth kept at texel (x, y) of `level` (0 = the depth image itself).
- `bool occluded(const glm::mat4& viewProj, const glm::vec3& lo, const glm::vec3& hi) const`: True when the world box lo..hi is behind the pyramid everywhere it covers, seen through viewProj.
