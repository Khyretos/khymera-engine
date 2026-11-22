#pragma once
// Dents: a mesh that bends where it's hit and stays bent (steel plates,
// car panels, a bin lid), without a soft-body solver.
//
// Every vertex near the hit moves along the blow, most at the middle and
// smoothly less out to `radius` (a dimple, not a spike), measured from the
// line of the blow, so both faces of a thin plate move together. Each
// vertex can only go `maxDepth` from where it started (metal tears or
// stops bending; games then swap in a broken piece). Normals are worked
// out again so the dent catches the light. With FEMFX a game can bend the
// real thing instead; this is the cheap, everywhere version.
//
//   kke::Dents plate = kke::Dents::box(glm::vec3(1.0f, 1.0f, 0.01f), 24);
//   plate.dent(localHit, localDirection, 0.08f, 0.01f);   // a bullet
//   mesh.upload(...plate.positions(), plate.normals(), plate.indices()...);
#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace kke {

// A mesh that bends where it is hit and stays bent.
class Dents {
public:
    Dents() = default;
    // Any mesh (vertices may be shared or split at hard edges).
    Dents(std::vector<glm::vec3> positions, std::vector<uint32_t> indices);
    // A box of `size` (centred) whose faces are cut into squares about
    // max(size) / segments wide, so it has vertices to bend.
    static Dents box(const glm::vec3& size, int segments);

    float maxDepth = 0.15f; // m any vertex may move from where it started

    // Pushes the surface near `point` along `direction` (unit) by up to
    // `depth`, fading to nothing at `radius`. Returns how far the most
    // moved vertex went this time.
    float dent(const glm::vec3& point, const glm::vec3& direction, float radius, float depth);
    void reset();

    // The points.
    const std::vector<glm::vec3>& positions() const { return m_pos; }
    // The normals.
    const std::vector<glm::vec3>& normals() const { return m_nrm; }
    // The indices.
    const std::vector<uint32_t>& indices() const { return m_idx; }
    float deepest() const; // the most any vertex has moved, m
    uint64_t version() const { return m_version; }

private:
    void recomputeNormals();
    std::vector<glm::vec3> m_pos, m_rest, m_nrm;
    std::vector<uint32_t> m_idx;
    uint64_t m_version = 1;
};

} // namespace kke
