#include "kke/Dents.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace kke {

Dents::Dents(std::vector<glm::vec3> positions, std::vector<uint32_t> indices) : m_pos(std::move(positions)), m_idx(std::move(indices)) {
    m_rest = m_pos;
    recomputeNormals();
}

Dents Dents::box(const glm::vec3& size, int segments) {
    std::vector<glm::vec3> pos;
    std::vector<uint32_t> idx;
    const glm::vec3 h = size * 0.5f;
    const float step = std::max({ size.x, size.y, size.z }) / float(std::max(segments, 1));
    // One face: origin corner c, edges a and b; its own vertices (hard edges).
    auto face = [&](const glm::vec3& c, const glm::vec3& a, const glm::vec3& b) {
        const int na = std::max(1, int(std::ceil(glm::length(a) / step))), nb = std::max(1, int(std::ceil(glm::length(b) / step)));
        const uint32_t base = uint32_t(pos.size());
        for (int j = 0; j <= nb; ++j)
            for (int i = 0; i <= na; ++i) pos.push_back(c + a * (float(i) / float(na)) + b * (float(j) / float(nb)));
        for (int j = 0; j < nb; ++j)
            for (int i = 0; i < na; ++i) {
                const uint32_t v = base + uint32_t(j * (na + 1) + i);
                idx.insert(idx.end(), { v, v + 1, v + uint32_t(na) + 2, v, v + uint32_t(na) + 2, v + uint32_t(na) + 1 });
            }
    };
    // Counter-clockwise seen from outside (a x b points out).
    face({ -h.x, -h.y, h.z }, { size.x, 0, 0 }, { 0, size.y, 0 });  // +z
    face({ h.x, -h.y, -h.z }, { -size.x, 0, 0 }, { 0, size.y, 0 }); // -z
    face({ h.x, -h.y, h.z }, { 0, 0, -size.z }, { 0, size.y, 0 });  // +x
    face({ -h.x, -h.y, -h.z }, { 0, 0, size.z }, { 0, size.y, 0 }); // -x
    face({ -h.x, h.y, h.z }, { size.x, 0, 0 }, { 0, 0, -size.z });  // +y
    face({ -h.x, -h.y, -h.z }, { size.x, 0, 0 }, { 0, 0, size.z }); // -y
    return Dents(std::move(pos), std::move(idx));
}

float Dents::dent(const glm::vec3& point, const glm::vec3& direction, float radius, float depth) {
    if (radius <= 0.0f || depth <= 0.0f) return 0.0f;
    const glm::vec3 d = glm::normalize(direction);
    float most = 0.0f;
    for (size_t i = 0; i < m_pos.size(); ++i) {
        const glm::vec3 r = m_pos[i] - point;
        const float along = glm::dot(r, d);
        if (std::fabs(along) > radius) continue; // the blow reaches this deep into it
        const float across = glm::length(r - along * d);
        if (across >= radius) continue;
        const float t = 1.0f - (across / radius) * (across / radius);
        glm::vec3 p = m_pos[i] + d * (depth * t * t);
        // No further than maxDepth from where it started.
        const glm::vec3 off = p - m_rest[i];
        const float len = glm::length(off);
        if (len > maxDepth) p = m_rest[i] + off * (maxDepth / len);
        most = std::max(most, glm::length(p - m_pos[i]));
        m_pos[i] = p;
    }
    if (most > 0.0f) {
        recomputeNormals();
        ++m_version;
    }
    return most;
}

void Dents::reset() {
    m_pos = m_rest;
    recomputeNormals();
    ++m_version;
}

float Dents::deepest() const {
    float m = 0.0f;
    for (size_t i = 0; i < m_pos.size(); ++i) m = std::max(m, glm::length(m_pos[i] - m_rest[i]));
    return m;
}

void Dents::recomputeNormals() {
    m_nrm.assign(m_pos.size(), glm::vec3(0.0f));
    for (size_t t = 0; t + 2 < m_idx.size(); t += 3) {
        const uint32_t a = m_idx[t], b = m_idx[t + 1], c = m_idx[t + 2];
        const glm::vec3 n = glm::cross(m_pos[b] - m_pos[a], m_pos[c] - m_pos[a]); // area-weighted
        m_nrm[a] += n;
        m_nrm[b] += n;
        m_nrm[c] += n;
    }
    for (glm::vec3& n : m_nrm) {
        const float l = glm::length(n);
        n = l > 1e-12f ? n / l : glm::vec3(0.0f, 1.0f, 0.0f);
    }
}

} // namespace kke
