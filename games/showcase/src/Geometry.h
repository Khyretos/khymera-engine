#pragma once

#include "khy/Mesh.h"

#include <glm/glm.hpp>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <vector>

// Plain shapes for khy_demo's level and props, vertex-coloured (the
// renderer colours by vertex), appended to one mesh so a whole group is
// one draw.
namespace khy_showcase {

// A box of half extents `half`, placed by `m`. Tops are a little lighter
// than the sides and the bottom, so shape reads without textures.
void appendBox(const glm::mat4& m, const glm::vec3& half, const glm::vec3& color, std::vector<khy::Vertex>& v, std::vector<uint32_t>& idx);
// A sphere of `radius` around `m`'s origin.
void appendSphere(const glm::mat4& m, float radius, const glm::vec3& color, std::vector<khy::Vertex>& v, std::vector<uint32_t>& idx);
// A cylinder standing on its axis (local Y), `halfHeight` up and down
// from `m`'s origin; `bands` (0..1) darkens two rings (a barrel's hoops).
void appendCylinder(const glm::mat4& m, float radius, float halfHeight, const glm::vec3& color, std::vector<khy::Vertex>& v,
                    std::vector<uint32_t>& idx, bool bands = false);
// The points of that cylinder's outline (for a convex hull body).
std::vector<glm::vec3> cylinderPoints(float radius, float halfHeight, int sides = 12);

// What a batch (one mesh of many loose things) was last built from, to
// skip building it again while nothing it shows has moved (PF4: the
// supply table's items cost 0.26 ms a frame lying still; the cars' mesh
// uses addNear(), because their wheels never quite come to rest). Add everything the mesh depends on (where each thing is, its
// size and colour, which mesh it uses), then ask unchanged():
//
//   m_itemInputs.begin();
//   for (...) m_itemInputs.add(w.transform(it.body));
//   if (m_itemInputs.unchanged()) return; // the mesh on the GPU is still right
//
// Compared bit for bit, so anything that moved at all rebuilds.
class BatchInputs {
public:
    void begin() { m_now.clear(); }
    template <typename T> void add(const T& value) {
        static_assert(std::is_trivially_copyable_v<T>, "BatchInputs::add: plain values only");
        const size_t at = m_now.size();
        m_now.resize(at + sizeof(T));
        std::memcpy(m_now.data() + at, &value, sizeof(T));
    }
    // A matrix to within `step` (0.1 mm by default, and as little for a turn at a metre's radius): a body that has settled but
    // never quite stops (a car's wheels on their springs) counts as not having moved, so its mesh is not built again for a
    // shift nobody can see (PF4b). A shift across one of the steps rebuilds, so the picture can only be a step off.
    void addNear(const glm::mat4& m, float step = 1e-4f) {
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r) add(static_cast<int32_t>(std::lround(m[c][r] / step)));
    }
    void addNear(const glm::vec3& v, float step = 1e-4f) {
        for (int c = 0; c < 3; ++c) add(static_cast<int32_t>(std::lround(v[c] / step)));
    }
    void addNear(float v, float step = 1e-4f) { add(static_cast<int32_t>(std::lround(v / step))); }
    // True when this is what the last call saw too. Remembers it either way.
    bool unchanged() {
        const bool same = m_built && m_now == m_last;
        m_last.swap(m_now);
        m_built = true;
        return same;
    }
    void forget() { m_built = false; } // the next unchanged() says no

private:
    std::vector<unsigned char> m_now, m_last;
    bool m_built = false;
};

} // namespace khy_showcase
