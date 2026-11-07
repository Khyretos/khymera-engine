#pragma once

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace kke {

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
    bool empty() const { return m_nodes.empty(); }
    size_t triangles() const { return m_corners.size() / 3; }
    Hit intersect(const glm::vec3& origin, const glm::vec3& dir, float maxDistance) const;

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

} // namespace kke
