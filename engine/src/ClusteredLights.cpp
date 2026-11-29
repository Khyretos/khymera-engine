// Credit: see khy/ClusteredLights.h.
#include "khy/ClusteredLights.h"

#include "khy/Index.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace khy {

std::optional<ClusterGrid> parseClusterGrid(const std::string& text) {
    // A whole number of 1..max made of digits only.
    const auto count = [](const std::string& t, uint32_t lowest) -> std::optional<uint32_t> {
        if (t.empty() || t.size() > 3 || t.find_first_not_of("0123456789") != std::string::npos) return std::nullopt;
        const uint32_t v = static_cast<uint32_t>(std::stoul(t));
        if (v < lowest || v > 128) return std::nullopt;
        return v;
    };
    ClusterGrid g;
    const size_t at = text.find('@');
    const std::string cells = text.substr(0, at);
    const size_t a = cells.find('x'), b = a == std::string::npos ? a : cells.find('x', a + 1);
    if (b == std::string::npos) return std::nullopt;
    const auto x = count(cells.substr(0, a), 1), y = count(cells.substr(a + 1, b - a - 1), 1), z = count(cells.substr(b + 1), 2);
    if (!x || !y || !z) return std::nullopt;
    g.x = *x;
    g.y = *y;
    g.z = *z;
    if (at != std::string::npos) {
        const std::string m = text.substr(at + 1);
        char* end = nullptr;
        const float first = std::strtof(m.c_str(), &end);
        if (m.empty() || end != m.c_str() + m.size() || !(first > 0.0f && first < g.farDistance)) return std::nullopt;
        g.firstSlice = first;
    }
    return g;
}

int clusterSlice(const ClusterGrid& grid, float viewDepth) {
    if (viewDepth < 0.0f || viewDepth >= grid.farDistance) return -1;
    if (viewDepth < grid.firstSlice) return 0;
    const float s = 1.0f + static_cast<float>(grid.z - 1) * std::log(viewDepth / grid.firstSlice) / std::log(grid.farDistance / grid.firstSlice);
    return std::min(static_cast<int>(s), static_cast<int>(grid.z) - 1);
}

float clusterSliceDepth(const ClusterGrid& grid, float s) {
    if (s <= 0.0f) return 0.0f;
    return grid.firstSlice * std::pow(grid.farDistance / grid.firstSlice, (s - 1.0f) / static_cast<float>(grid.z - 1));
}

int clusterIndex(const ClusterGrid& grid, const glm::vec2& pixel, const glm::vec2& screen, float viewDepth) {
    const int z = clusterSlice(grid, viewDepth);
    if (z < 0) return -1;
    const int x = std::clamp(static_cast<int>(pixel.x / screen.x * static_cast<float>(grid.x)), 0, static_cast<int>(grid.x) - 1);
    const int y = std::clamp(static_cast<int>(pixel.y / screen.y * static_cast<float>(grid.y)), 0, static_cast<int>(grid.y) - 1);
    return (z * static_cast<int>(grid.y) + y) * static_cast<int>(grid.x) + x;
}

ClusterPlanes clusterTilePlanes(const ClusterGrid& grid, uint32_t cx, uint32_t cy, const glm::mat4& proj) {
    // A view-space point (x, y, -d) is right of the tile's left edge when x >= x0 * d, x0 the edge's
    // slope; as a plane through the eye: dot((1, 0, x0), p) >= 0.
    const auto edge = [](uint32_t c, uint32_t n, float p) { return (static_cast<float>(c) / static_cast<float>(n) * 2.0f - 1.0f) / p; };
    const float x0 = edge(cx, grid.x, proj[0][0]), x1 = edge(cx + 1, grid.x, proj[0][0]);
    const float y0 = edge(cy, grid.y, proj[1][1]), y1 = edge(cy + 1, grid.y, proj[1][1]);
    ClusterPlanes p;
    p.n[0] = glm::normalize(glm::vec3(1.0f, 0.0f, x0));
    p.n[1] = glm::normalize(glm::vec3(-1.0f, 0.0f, -x1));
    // Down the screen is +y in NDC, and proj[1][1] < 0 (Vulkan's flipped Y) turns the inequality round.
    const float sy = proj[1][1] < 0.0f ? -1.0f : 1.0f;
    p.n[2] = glm::normalize(glm::vec3(0.0f, sy, sy * y0));
    p.n[3] = glm::normalize(glm::vec3(0.0f, -sy, -sy * y1));
    return p;
}

bool clusterLightInView(const ClusterGrid& grid, const glm::mat4& view, const glm::mat4& proj, const glm::vec3& position, float range) {
    const glm::vec3 c(view * glm::vec4(position, 1.0f));
    if (-c.z + range < 0.0f || -c.z - range >= grid.farDistance) return false;
    const ClusterGrid whole{ 1, 1, grid.z, grid.firstSlice, grid.farDistance, grid.maxPerCluster };
    return clusterTilePlanes(whole, 0, 0, proj).reaches(c, range);
}

std::vector<std::vector<uint32_t>> clusterLights(const ClusterGrid& grid, const std::vector<ClusterLight>& lights, const glm::mat4& view,
                                                 const glm::mat4& proj) {
    std::vector<std::vector<uint32_t>> cells(static_cast<size_t>(grid.x * grid.y * grid.z));
    std::vector<glm::vec3> centres(lights.size());
    for (size_t i = 0; i < lights.size(); ++i) centres[i] = glm::vec3(view * glm::vec4(lights[i].position, 1.0f));
    for (uint32_t cz = 0; cz < grid.z; ++cz)
        for (uint32_t cy = 0; cy < grid.y; ++cy)
            for (uint32_t cx = 0; cx < grid.x; ++cx) {
                // The cell's corners in view space: its screen tile between its two depths.
                glm::vec3 lo(1e30f), hi(-1e30f);
                for (int k = 0; k < 8; ++k) {
                    const float nx = (static_cast<float>(cx + (k & 1)) / static_cast<float>(grid.x)) * 2.0f - 1.0f;
                    const float ny = (static_cast<float>(cy + ((k >> 1) & 1)) / static_cast<float>(grid.y)) * 2.0f - 1.0f;
                    const float d = clusterSliceDepth(grid, static_cast<float>(cz + ((k >> 2) & 1)));
                    const glm::vec3 p(nx * d / proj[0][0], ny * d / proj[1][1], -d);
                    lo = glm::min(lo, p);
                    hi = glm::max(hi, p);
                }
                // Its four side planes through the eye, facing in: a far cell is a long thin wedge, much
                // smaller than its box, so a light must also be on the inside of (or within reach of) each.
                const ClusterPlanes planes = clusterTilePlanes(grid, cx, cy, proj);
                std::vector<uint32_t>& list = cells[toIndex((cz * grid.y + cy) * grid.x + cx)];
                for (size_t i = 0; i < lights.size() && list.size() < grid.maxPerCluster; ++i) {
                    const glm::vec3 nearest = glm::clamp(centres[i], lo, hi);
                    const glm::vec3 d = centres[i] - nearest;
                    const float r = lights[i].range;
                    if (glm::dot(d, d) > r * r) continue;
                    if (!planes.reaches(centres[i], r)) continue;
                    list.push_back(static_cast<uint32_t>(i));
                }
            }
    return cells;
}

} // namespace khy
