#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace khy {

// A bounding volume hierarchy over triangles, for rays on the CPU: the
// light probe bake (ENG-F15) traces the level's own meshes with it, so
// the light it bakes bounces off the walls and floors players see, in
// their colours, rather than off the collision boxes standing in for
// them. Binned surface-area-heuristic build (12 bins per axis), at most 4
// triangles a leaf; Möller-Trumbore tests. Not thread-safe to build;
// intersect() is const and safe from any number of threads.
class TriangleBvh {
public:
    struct Hit {
        bool hit = false;
        float distance = 0.0f;
        glm::vec3 normal{0.0f, 1.0f, 0.0f}; // geometric, facing the ray's origin
        uint32_t triangle = 0;               // index in the order given to build()
        glm::vec2 barycentric{0.0f};         // of corners 1 and 2
        bool front = true;                   // the ray met the side its corners wind counter-clockwise round (its front)
    };

    // `corners`: three per triangle.
    void build(std::vector<glm::vec3> corners);
    bool empty() const { return m_nodes.empty(); } // nothing built (or no triangles)
    size_t triangles() const { return m_corners.size() / 3; } // how many it holds
    // The nearest triangle a ray from `origin` along `dir` (unit length) meets within maxDistance m.
    Hit intersect(const glm::vec3& origin, const glm::vec3& dir, float maxDistance) const;
    // The triangles whose bounds meet the box [lo, hi], in the order given to build() (ascending), into `out` (cleared).
    void overlapping(const glm::vec3& lo, const glm::vec3& hi, std::vector<uint32_t>& out) const;
    // The triangle with the lowest score(t) (ties: the lowest index), or `none` if every score is infinite.
    // score(t) must be at least the distance from `at` to triangle t: whole branches farther than the best so far are
    // skipped, so the answer is the same as scoring every triangle in turn (a piece's face finds its model triangle).
    template <class Score> uint32_t nearest(const glm::vec3& at, Score&& score, uint32_t none) const;
    // The three corners of triangle `triangle` (its number in the order given to build()).
    const glm::vec3* corners(uint32_t triangle) const { return &m_corners[size_t(triangle) * 3]; }

private:
    struct Node {
        glm::vec3 lo, hi;
        uint32_t first = 0; // leaf: first triangle (in m_order); inner: left child (right = left + 1)
        uint32_t count = 0; // triangles in a leaf; 0 for an inner node
    };
    std::vector<glm::vec3> m_corners;
    std::vector<uint32_t> m_order; // triangle indices, grouped by leaf
    std::vector<Node> m_nodes;
};

// The triangle with the lowest score near `at`, `none` when there is none (declared in the class above).
template <class Score> uint32_t TriangleBvh::nearest(const glm::vec3& at, Score&& score, uint32_t none) const {
    uint32_t best = none;
    float bestScore = 1e30f;
    if (m_nodes.empty()) return best;
    auto boxDistance = [&](const Node& nd) { return glm::length(glm::max(glm::max(nd.lo - at, at - nd.hi), glm::vec3(0.0f))); };
    std::vector<uint32_t> stack{ 0 }; // grows as deep as the tree is
    while (!stack.empty()) {
        const Node& nd = m_nodes[stack.back()];
        stack.pop_back();
        // Equal is still searched (a lower index may tie), and 10 um more: a closest point found in floats may sit
        // a hair outside its own box.
        if (boxDistance(nd) > bestScore + 1e-5f) continue;
        if (nd.count > 0) {
            for (uint32_t i = nd.first; i < nd.first + nd.count; ++i) {
                const uint32_t t = m_order[i];
                const float s = score(t);
                if (s < bestScore || (s == bestScore && t < best)) {
                    bestScore = s;
                    best = t;
                }
            }
            continue;
        }
        // The nearer child last, so it is searched first.
        const float dl = boxDistance(m_nodes[nd.first]), dr = boxDistance(m_nodes[nd.first + 1]);
        if (dl < dr) {
            stack.push_back(nd.first + 1);
            stack.push_back(nd.first);
        } else {
            stack.push_back(nd.first);
            stack.push_back(nd.first + 1);
        }
    }
    return best;
}

} // namespace khy
