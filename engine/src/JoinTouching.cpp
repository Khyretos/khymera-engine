// Joints where a structure's parts touch (khy/JoinTouching.h, G326).
#include "khy/JoinTouching.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace khy {

void joinBounds(const JoinBox& box, glm::vec3& lo, glm::vec3& hi) {
    const glm::vec3 r = box.right, u = box.up;
    const glm::vec3 f = glm::cross(r, u);
    const glm::vec3 h = box.size * 0.5f;
    const glm::vec3 e(std::abs(r.x) * h.x + std::abs(u.x) * h.y + std::abs(f.x) * h.z,
                      std::abs(r.y) * h.x + std::abs(u.y) * h.y + std::abs(f.y) * h.z,
                      std::abs(r.z) * h.x + std::abs(u.z) * h.y + std::abs(f.z) * h.z);
    lo = box.centre - e;
    hi = box.centre + e;
}

const std::vector<std::string>* joinTypesFor(const JoinRules& rules, const std::string& a, const std::string& b) {
    if (a.empty() || b.empty()) return nullptr;
    for (const std::string& key : { a + "|" + b, b + "|" + a, std::string("*") })
        if (const auto it = rules.map.find(key); it != rules.map.end()) return &it->second;
    return nullptr;
}

std::vector<JoinPlan> planJoints(const std::vector<JoinBox>& parts, const JoinRules& rules, const JointLibrary& types,
                                 std::vector<std::string>* unknown) {
    std::vector<JoinPlan> out;
    const size_t n = parts.size();
    std::vector<glm::vec3> lo(n), hi(n);
    for (size_t i = 0; i < n; ++i) joinBounds(parts[i], lo[i], hi[i]);
    const float gap = std::max(0.0f, rules.gap);
    // Sweep along x: only boxes whose x ranges come within `gap` can touch (a house of 1024 parts: a few thousand pairs).
    std::vector<uint32_t> order(n);
    std::iota(order.begin(), order.end(), 0u);
    std::sort(order.begin(), order.end(), [&](uint32_t p, uint32_t q) { return lo[p].x < lo[q].x || (lo[p].x == lo[q].x && p < q); });
    std::vector<std::pair<uint32_t, uint32_t>> pairs;
    for (size_t s = 0; s < n; ++s) {
        const uint32_t i = order[s];
        for (size_t t = s + 1; t < n; ++t) {
            const uint32_t j = order[t];
            if (lo[j].x > hi[i].x + gap) break;
            if (lo[j].y > hi[i].y + gap || lo[i].y > hi[j].y + gap || lo[j].z > hi[i].z + gap || lo[i].z > hi[j].z + gap) continue;
            pairs.emplace_back(std::min(i, j), std::max(i, j));
        }
    }
    std::sort(pairs.begin(), pairs.end());
    for (const auto& [a, b] : pairs) {
        const std::vector<std::string>* names = joinTypesFor(rules, parts[a].material, parts[b].material);
        if (!names) continue;
        const glm::vec3 o0 = glm::max(lo[a], lo[b]), o1 = glm::min(hi[a], hi[b]);
        const glm::vec3 s = o1 - o0;
        const float along = std::max({ s.x, s.y, s.z, 0.0f }); // the touch's longest side
        for (const std::string& name : *names) {
            const JointType* type = types.find(name);
            if (!type) {
                if (unknown && std::find(unknown->begin(), unknown->end(), name) == unknown->end()) unknown->push_back(name);
                continue;
            }
            JoinPlan p;
            p.a = a;
            p.b = b;
            p.type = type->name;
            p.point = (o0 + o1) * 0.5f;
            if (type->kind == JointKind::Point)
                if (const auto sp = rules.spacing.find(name); sp != rules.spacing.end() && sp->second > 0.0f)
                    p.count = std::max(1.0f, std::floor(along / sp->second + 0.5f));
            out.push_back(std::move(p));
        }
    }
    return out;
}

} // namespace khy
