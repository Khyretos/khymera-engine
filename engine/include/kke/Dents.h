#pragma once
// Dents: a mesh that bends where it's hit and stays bent (steel plates,
// car panels, a bin lid), without a soft-body solver.
//
// Every vertex near the hit moves along the blow, most at the middle and
// smoothly less out to `radius` (a dimple, not a spike), measured from the
// line of the blow, so both faces of a thin plate move together. Each
// vertex can only go `maxDepth` from where it started (metal stops
// bending). Normals are worked out again so the dent catches the light.
// With FEMFX a game can bend the real thing instead; this is the cheap,
// everywhere version.
//
// A big blow folds the plate (fold(): a sharp crease along a line through
// the hit, the whole plate bent, not a dimple). Metal stretches as it
// bends; once a triangle's side is stretched past `tearStretch` (a share
// of its length, MaterialInfo::stretch: steel 1.0, aluminium 0.7) that
// triangle tears away, so a hole opens where it was pushed hardest.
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

    float maxDepth = 0.15f; // m any vertex may move from where it started (a dent; a fold bends past it)
    // How far a side of the surface may stretch before it tears, as a share of its length (MaterialInfo::stretch:
    // steel 1.0, aluminium 0.7). 0: it never tears.
    float tearStretch = 0.0f;

    // Pushes the surface near `point` along `direction` (unit) by up to
    // `depth`, fading to nothing at `radius`. Returns how far the most
    // moved vertex went this time.
    float dent(const glm::vec3& point, const glm::vec3& direction, float radius, float depth);
    // Folds it: everything within `width` of the line through `point` along `along` moves along `direction` (unit),
    // `depth` at the line and less straight out to nothing at `width`: a sharp crease, the plate bent. A fold moves
    // where later dents measure from (maxDepth), so it stays. Returns how far the most moved vertex went.
    float fold(const glm::vec3& point, const glm::vec3& direction, const glm::vec3& along, float width, float depth);
    // Puts it back as it was made: no dents, folds or tears.
    void reset();
    // Triangles torn away so far (tearStretch).
    size_t tornTriangles() const { return m_torn; }
    // The middle of the last tear, in mesh space (where to put sparks).
    const glm::vec3& lastTear() const { return m_lastTear; }

    // The points.
    const std::vector<glm::vec3>& positions() const { return m_pos; }
    // The normals.
    const std::vector<glm::vec3>& normals() const { return m_nrm; }
    // The indices.
    const std::vector<uint32_t>& indices() const { return m_idx; }
    float deepest() const; // the deepest dent, m (from the folded shape: folds don't count)
    uint64_t version() const { return m_version; }

private:
    void recomputeNormals();
    size_t tear(); // tears the triangles stretched past tearStretch away; how many
    std::vector<glm::vec3> m_pos, m_rest, m_made, m_nrm; // now, where dents measure from (folds move it), as made
    std::vector<uint32_t> m_idx, m_madeIdx;
    size_t m_torn = 0;
    glm::vec3 m_lastTear{ 0.0f };
    uint64_t m_version = 1;
};

} // namespace kke
