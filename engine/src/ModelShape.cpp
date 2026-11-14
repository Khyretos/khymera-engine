// See kke/ModelShape.h (task 133h).
#include "kke/ModelShape.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <utility>
#include <vector>

namespace kke {

glm::vec3 modelCentreAt(const ModelData& d, float from, float to) {
    const glm::vec3 lo = d.boundsMin, hi = d.boundsMax;
    if (from > to) std::swap(from, to);
    const float h = hi.y - lo.y;
    const float y0 = lo.y + from * h, y1 = lo.y + to * h;
    glm::dvec3 sum(0.0);
    size_t n = 0;
    for (const ModelMesh& m : d.meshes) {
        if (m.skinned) continue;
        for (const ModelVertex& v : m.vertices) {
            if (v.position.y < y0 || v.position.y > y1) continue;
            sum += glm::dvec3(v.position);
            ++n;
        }
    }
    if (n == 0) return { (lo.x + hi.x) * 0.5f, (y0 + y1) * 0.5f, (lo.z + hi.z) * 0.5f };
    return glm::vec3(sum / double(n));
}

float modelWalkTop(const ModelData& d) {
    std::vector<std::pair<float, float>> faces; // height, area
    double total = 0.0;
    for (const ModelMesh& m : d.meshes) {
        if (m.skinned) continue;
        for (size_t i = 0; i + 2 < m.indices.size(); i += 3) {
            const uint32_t a = m.indices[i], b = m.indices[i + 1], c = m.indices[i + 2];
            if (a >= m.vertices.size() || b >= m.vertices.size() || c >= m.vertices.size()) continue;
            const glm::vec3 pa = m.vertices[a].position, pb = m.vertices[b].position, pc = m.vertices[c].position;
            const glm::vec3 n = glm::cross(pb - pa, pc - pa);
            const float twiceArea = glm::length(n);
            if (twiceArea <= 1e-12f || n.y < 0.7f * twiceArea) continue; // not facing up
            faces.emplace_back((pa.y + pb.y + pc.y) / 3.0f, twiceArea * 0.5f);
            total += double(twiceArea) * 0.5;
        }
    }
    if (faces.empty()) return d.boundsMax.y;
    std::sort(faces.begin(), faces.end());
    double below = 0.0;
    for (const auto& [y, area] : faces) {
        below += double(area);
        if (below >= total * 0.5) return y;
    }
    return faces.back().first;
}

} // namespace kke
