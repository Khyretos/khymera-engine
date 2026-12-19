#include "khy/Dents.h"

// Folds and tears (task 220c-C). A fold moves the shape later dents measure from, so a crease stays: the plastic
// rest-shape update. A triangle whose side stretched past a share of its length tears away.
// Learned from Narain, Pfaff and O'Brien 2013, "Folding and Crumpling Adaptive Sheets" (ACM TOG 32(4)): bending
// plasticity by moving the rest shape; and Pfaff, Narain, de Joya and O'Brien 2014, "Adaptive Tearing and Cracking of
// Thin Sheets" (ACM TOG 33(4)): tearing where the sheet is strained past its limit. Ideas only, much simplified (no
// remeshing, no fracture front): written anew.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace khy {

Dents::Dents(std::vector<glm::vec3> positions, std::vector<uint32_t> indices) : m_pos(std::move(positions)), m_idx(std::move(indices)) {
    m_rest = m_made = m_pos;
    m_madeIdx = m_idx;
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
        tear();
        recomputeNormals();
        ++m_version;
    }
    return most;
}

float Dents::fold(const glm::vec3& point, const glm::vec3& direction, const glm::vec3& along, float width, float depth) {
    if (width <= 0.0f || depth <= 0.0f) return 0.0f;
    const glm::vec3 d = glm::normalize(direction);
    const glm::vec3 across = glm::cross(d, along);
    if (glm::length(across) < 1e-6f) return 0.0f; // a line along the blow folds nothing
    const glm::vec3 a = glm::normalize(across);
    std::vector<float> share(m_pos.size(), 0.0f); // how much of `depth` each vertex moves
    for (size_t i = 0; i < m_pos.size(); ++i) {
        const float off = std::fabs(glm::dot(m_pos[i] - point, a)); // how far from the crease's line
        if (off < width) share[i] = 1.0f - off / width;            // straight sides: a crease, not a dimple
    }
    // A fold bends, it doesn't stretch (row 220, cardboard 179adf965): its straight sides lean over the whole width, so
    // a deep one (or a 2nd on top) stretched every triangle there past tearStretch at once and the whole band tore away.
    // It goes only as deep as keeps the sides it bends under foldStretchShare of tearStretch; dents still tear.
    if (foldStretchShare > 0.0f && tearStretch > 0.0f) {
        const float limit = 1.0f + foldStretchShare * tearStretch;
        auto over = [&](float k) {
            for (size_t t = 0; t + 2 < m_idx.size(); t += 3)
                for (int e = 0; e < 3; ++e) {
                    const uint32_t p = m_idx[t + size_t(e)], q = m_idx[t + size_t((e + 1) % 3)];
                    if (share[p] == share[q]) continue; // moved alike: not stretched by this fold
                    const float made = glm::length(m_made[q] - m_made[p]);
                    if (made <= 1e-6f) continue;
                    const glm::vec3 pp = m_pos[p] + d * (k * depth * share[p]), qq = m_pos[q] + d * (k * depth * share[q]);
                    const float was = glm::length(m_pos[q] - m_pos[p]) / made, now = glm::length(qq - pp) / made;
                    if (now > limit && now > was + 1e-5f) return true; // this fold stretches it past the limit
                }
            return false;
        };
        if (over(1.0f)) {
            float lo = 0.0f, hi = 1.0f;
            for (int i = 0; i < 12; ++i) {
                const float mid = 0.5f * (lo + hi);
                (over(mid) ? hi : lo) = mid;
            }
            depth *= lo;
        }
    }
    float most = 0.0f;
    for (size_t i = 0; i < m_pos.size(); ++i) {
        if (share[i] <= 0.0f) continue;
        const glm::vec3 move = d * (depth * share[i]);
        m_pos[i] += move;
        m_rest[i] += move; // bent for good: later dents measure from the folded shape
        most = std::max(most, glm::length(move));
    }
    if (most > 0.0f) {
        tear();
        recomputeNormals();
        ++m_version;
    }
    return most;
}

size_t Dents::tear() {
    if (tearStretch <= 0.0f) return 0;
    size_t n = 0, kept = 0;
    glm::vec3 sum(0.0f);
    for (size_t t = 0; t + 2 < m_idx.size(); t += 3) {
        const uint32_t v[3] = { m_idx[t], m_idx[t + 1], m_idx[t + 2] };
        bool stretched = false;
        for (int e = 0; e < 3 && !stretched; ++e) {
            const uint32_t p = v[e], q = v[(e + 1) % 3];
            const float made = glm::length(m_made[q] - m_made[p]);
            stretched = made > 1e-6f && glm::length(m_pos[q] - m_pos[p]) > made * (1.0f + tearStretch);
        }
        if (stretched) {
            sum += (m_pos[v[0]] + m_pos[v[1]] + m_pos[v[2]]) / 3.0f;
            m_tears.push_back((m_made[v[0]] + m_made[v[1]] + m_made[v[2]]) / 3.0f);
            ++n;
            continue;
        }
        for (uint32_t i : v) m_idx[kept++] = i; // the rest close up, in their order
    }
    m_idx.resize(kept);
    if (n > 0) m_lastTear = sum / float(n);
    m_torn += n;
    return n;
}

std::vector<std::vector<glm::vec3>> Dents::solidParts(float cell, float behind, bool bent) const {
    std::vector<std::vector<glm::vec3>> parts;
    if (m_made.empty() || cell <= 0.0f) return parts;
    glm::vec3 lo = m_made[0], hi = m_made[0];
    for (const glm::vec3& p : m_made) {
        lo = glm::min(lo, p);
        hi = glm::max(hi, p);
    }
    const int cols = std::max(1, int(std::ceil((hi.x - lo.x) / cell - 1e-4f)));
    const int rows = std::max(1, int(std::ceil((hi.y - lo.y) / cell - 1e-4f)));
    const float cw = (hi.x - lo.x) / float(cols), ch = (hi.y - lo.y) / float(rows);
    std::vector<uint8_t> open(size_t(cols) * size_t(rows), 0);
    for (const glm::vec3& t : m_tears) {
        const int c = std::clamp(int((t.x - lo.x) / cw), 0, cols - 1), r = std::clamp(int((t.y - lo.y) / ch), 0, rows - 1);
        open[size_t(r) * size_t(cols) + size_t(c)] = 1;
    }
    // G780: how far each row moved, on average (y and z; x is along the row): a fold bends the plate row by row.
    std::vector<glm::vec2> shift(size_t(rows), glm::vec2(0.0f));
    if (bent) {
        std::vector<int> count(size_t(rows), 0);
        const size_t n = std::min(m_pos.size(), m_made.size()); // a tear may add points past the made ones
        for (size_t i = 0; i < n; ++i) {
            const int r = std::clamp(int((m_made[i].y - lo.y) / ch), 0, rows - 1);
            shift[size_t(r)] += glm::vec2(m_pos[i].y - m_made[i].y, m_pos[i].z - m_made[i].z);
            ++count[size_t(r)];
        }
        for (int r = 0; r < rows; ++r)
            if (count[size_t(r)] > 0) shift[size_t(r)] /= float(count[size_t(r)]);
    }
    const float front = hi.z, back = lo.z - std::max(behind, 0.0f);
    for (int r = 0; r < rows; ++r)
        for (int c = 0; c < cols;) {
            if (open[size_t(r) * size_t(cols) + size_t(c)]) {
                ++c;
                continue;
            }
            const int from = c;
            while (c < cols && !open[size_t(r) * size_t(cols) + size_t(c)]) ++c;
            const glm::vec2 m = shift[size_t(r)];
            const glm::vec3 a(lo.x + cw * float(from), lo.y + ch * float(r) + m.x, back + m.y),
                b(lo.x + cw * float(c), lo.y + ch * float(r + 1) + m.x, front + m.y);
            parts.push_back({ { a.x, a.y, a.z }, { b.x, a.y, a.z }, { a.x, b.y, a.z }, { b.x, b.y, a.z },
                              { a.x, a.y, b.z }, { b.x, a.y, b.z }, { a.x, b.y, b.z }, { b.x, b.y, b.z } });
        }
    return parts;
}

void Dents::reset() {
    m_pos = m_rest = m_made;
    m_idx = m_madeIdx;
    m_torn = 0;
    m_tears.clear();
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

bool pushVertices(std::vector<glm::vec3>& vertices, const std::vector<glm::vec3>& made, const glm::vec3& point, const glm::vec3& direction,
                  float depth, float radius, float maxDepth) {
    bool moved = false;
    for (size_t i = 0; i < vertices.size(); ++i) {
        const float d = glm::length(vertices[i] - point);
        if (d >= radius) continue;
        const float f = (1.0f - d / radius) * (1.0f - d / radius);
        glm::vec3 next = vertices[i] + direction * (depth * f);
        if (i < made.size()) {
            const glm::vec3 off = next - made[i];
            const float len = glm::length(off);
            if (len > maxDepth) next = made[i] + off * (maxDepth / len);
        }
        vertices[i] = next;
        moved = true;
    }
    return moved;
}

void bentNormals(const std::vector<glm::vec3>& positions, const std::vector<uint32_t>& indices, std::vector<glm::vec3>& normals) {
    std::vector<glm::vec3> sum(positions.size(), glm::vec3(0.0f));
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        const uint32_t a = indices[i], b = indices[i + 1], c = indices[i + 2];
        if (a >= positions.size() || b >= positions.size() || c >= positions.size()) continue;
        const glm::vec3 face = glm::cross(positions[b] - positions[a], positions[c] - positions[a]);
        sum[a] += face;
        sum[b] += face;
        sum[c] += face;
    }
    for (size_t i = 0; i < positions.size() && i < normals.size(); ++i) {
        const float len = glm::length(sum[i]);
        if (len > 1e-12f) normals[i] = sum[i] / len;
    }
}

} // namespace khy
