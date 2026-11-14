// See kke/ModelShape.h (task 133h).
#include "kke/ModelShape.h"

#include "kke/PlayBlocks.h"

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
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

HeldShape modelHeldShape(const ModelData& d, float grip, float lyingRatio) {
    HeldShape out;
    std::vector<glm::vec3> points;
    for (const ModelMesh& m : d.meshes) {
        if (m.skinned) continue;
        for (const ModelVertex& v : m.vertices) points.push_back(v.position);
    }
    const glm::vec3 size = d.boundsMax - d.boundsMin;
    const float g = std::clamp(grip, 0.0f, 1.0f);
    const LongAxis la = points.empty() ? LongAxis{} : findLongAxis(points);
    const bool lying = !points.empty() && std::fabs(la.axis.y) < 0.5f && la.length > lyingRatio * std::max(size.y, 1e-4f);
    if (!lying) { // as it stands: height is length (task 133h)
        const glm::vec3 handle = modelCentreAt(d, std::max(0.0f, g - 0.05f), std::min(1.0f, g + 0.05f));
        const glm::vec3 head = modelCentreAt(d, 0.9f, 1.0f);
        out.grip = glm::translate(glm::mat4(1.0f), glm::vec3(handle.x, d.boundsMin.y + g * size.y, handle.z));
        out.top = glm::vec3(head.x, d.boundsMax.y, head.z);
        out.length = size.y;
        return out;
    }
    // A turn that takes the long axis (handle -> head) to +y: a quarter turn about up x axis.
    const glm::vec3 up = la.axis, y(0.0f, 1.0f, 0.0f);
    const glm::vec3 about = glm::normalize(glm::cross(up, y));
    const glm::mat4 toUp = glm::rotate(glm::mat4(1.0f), glm::half_pi<float>(), about); // model -> upright
    const glm::mat4 fromUp = glm::transpose(toUp);                                     // upright -> model
    // Measured upright, as for a standing piece.
    glm::vec3 qlo(1e30f), qhi(-1e30f);
    std::vector<glm::vec3> q;
    q.reserve(points.size());
    for (const glm::vec3& p : points) {
        q.push_back(glm::vec3(toUp * glm::vec4(p, 1.0f)));
        qlo = glm::min(qlo, q.back());
        qhi = glm::max(qhi, q.back());
    }
    const float lo = qlo.y, hi = qhi.y, h = std::max(hi - lo, 1e-6f);
    auto centreAt = [&](float from, float to) {
        const float y0 = lo + from * h, y1 = lo + to * h;
        glm::dvec3 sum(0.0);
        size_t n = 0;
        for (const glm::vec3& p : q)
            if (p.y >= y0 && p.y <= y1) {
                sum += glm::dvec3(p);
                ++n;
            }
        // No vertex in the band: the (turned) box's middle there, as modelCentreAt does.
        return n ? glm::vec3(sum / double(n)) : glm::vec3((qlo.x + qhi.x) * 0.5f, (y0 + y1) * 0.5f, (qlo.z + qhi.z) * 0.5f);
    };
    const glm::vec3 handle = centreAt(std::max(0.0f, g - 0.05f), std::min(1.0f, g + 0.05f));
    const glm::vec3 head = centreAt(0.9f, 1.0f);
    out.grip = fromUp * glm::translate(glm::mat4(1.0f), glm::vec3(handle.x, lo + g * h, handle.z));
    out.top = glm::vec3(fromUp * glm::vec4(head.x, hi, head.z, 1.0f));
    out.up = up;
    out.length = h;
    out.turned = true;
    return out;
}

} // namespace kke
