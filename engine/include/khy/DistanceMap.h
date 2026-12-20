#pragma once

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace khy {

// A distance map of one model: a small 3D grid around it where every cell holds how far that spot is from the
// model's nearest face, negative inside. Baked once per model from its real faces (32 cells a side = 128 KB,
// about 0.1 s for a few hundred faces), then one lookup says for any point "how deep in, and which way is out".
//
// What it is for (research/contact-theory.md, the contact theory tests of 2026-11-30): two moving bodies touch on
// their real faces without a hand-made collision shape. Each body's own points are looked up in the other body's
// map (RigidWorld::Shape::DistanceMap). A ring keeps its hole and a cup its inside, where a convex hull closes
// both. Measured against hulls on Jolt 5.6.0: finding one touch 1.3 us against 3.6 us, and piles of rings, rocks
// and balls 1.3 to 2.3 times faster. Not for shapes without dents (a crate, a plank): their hull already is their
// faces and is cheaper.
//
// The idea is not new: signed distance fields for collision go back to Frisken et al., "Adaptively Sampled
// Distance Fields" (SIGGRAPH 2000) and Guendelman, Bridson and Fedkiw, "Nonconvex Rigid Bodies with Stacking"
// (SIGGRAPH 2003), which also tests one body's points against the other's field. This file is written from those
// descriptions; no code is taken from anywhere.
class DistanceMap {
public:
    // Bakes the map of a triangle mesh. A closed one (SolidGrid::watertight) is signed by counting faces along rays; any other (an
    // open Synty piece, parts pushed through each other) is filled from the outside (khy::SolidGrid, G815), shut underneath by the
    // floor it stands on, and near its faces signed by their winding. `cells` per
    // side is clamped to 8..128. `padding` (m) is how far outside the model's box the map still answers, so it
    // must be at least the distance at which a touch should already be seen. Empty when there are no faces.
    static DistanceMap bake(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices, int cells = 32, float padding = 0.03f);

    // True when nothing was baked (no faces).
    bool empty() const { return m_d.empty(); }
    // The distance (m) from `p` (model space) to the nearest face, negative inside. False outside the map's box.
    bool sample(const glm::vec3& p, float& distance) const;
    // The way out at `p`: the unit direction in which the distance grows fastest.
    glm::vec3 wayOut(const glm::vec3& p) const;
    // sample() and the way out from the same 8 corners (G442): the gradient of the cell's blend, unit length
    // ((0, 1, 0) where it is flat). One read of the cell instead of sample() plus wayOut()'s six more; the
    // direction can differ from wayOut() by a little, since that compares samples half a cell either side.
    bool sample(const glm::vec3& p, float& distance, glm::vec3& wayOut) const;

    // Cells along each side of the grid.
    int cells() const { return m_n; }
    // The width of one cell, m.
    float cellSize() const { return m_cell; }
    // The lowest corner of the box the map answers in (model space).
    glm::vec3 boxMin() const { return m_lo; }
    // The highest corner of that box.
    glm::vec3 boxMax() const { return m_lo + glm::vec3(m_cell * float(m_n - 1)); }
    // The memory the distances take, in bytes.
    size_t bytes() const { return m_d.size() * sizeof(float); }
    // How far inside the model its deepest spot is (m): half the thickness of its thickest part. For a cup that is half
    // its wall, not half its width, which is what a fast body has to be checked against to not pass through it.
    float deepest() const;

    // Presses a ball-shaped dent into the model, in place: what was inside the ball (model space, m) is outside
    // afterwards. One comparison per cell near the ball instead of baking the map again (32 cells a side: about
    // 35 us against 80 ms; 64 cells: 0.3 ms against 0.5 s; research/contact-theory.md section 48). Returns how many cells changed; 0 when the
    // ball does not reach the model. Distances near the dent's rim are an upper estimate (never deeper than true),
    // as usual when two distance fields are cut from each other.
    int dent(const glm::vec3& centre, float radius);

    // True when every edge is used by exactly two faces: only then is "inside" defined everywhere. Corners are
    // compared by index, so a mesh with its corners split per face (for flat shading) must be welded first.
    static bool closed(const std::vector<uint32_t>& indices);
    // The volume the faces enclose (m^3; a closed mesh wound counter-clockwise seen from outside gives a positive one).
    static float volume(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices);
    // The points a body is felt with: its corners, plus points sprinkled over its faces so that no spot on a face
    // is farther than about `spacing` (m) from one. spacing <= 0: the corners only. A model made of small faces
    // needs none; a big flat face has no points in its middle and would let a corner of another body in unseen.
    static std::vector<glm::vec3> shellPoints(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices, float spacing);
    // How deep (m) the deepest of body A's points sits inside body B, both placed in the world; 0 when none is
    // inside. The honest overlap of two bodies on their real faces, whatever shapes the physics used for them.
    static float deepestInside(const std::vector<glm::vec3>& pointsA, const glm::mat4& placeA, const DistanceMap& mapB, const glm::mat4& placeB);

private:
    glm::vec3 m_lo{0.0f};
    float m_cell = 0.0f, m_inv = 0.0f;
    int m_n = 0;
    std::vector<float> m_d;
    mutable float m_deepest = -1.0f; // deepest(), kept once asked (< 0: not known); read and written between steps only
};

// Whether cloth on a body's real faces reads its way out from the same cell read as its distance (G442, the
// default: one read of 8 corners, about 6% less physics time in the raid, fewer points inside on average) or from
// wayOut()'s six extra samples, as before. `setting` is KHY_KONTACT_CLOTH_NORMAL: "old" turns it off, anything
// else (or nullptr, not set) keeps it on. docs/KONTACT.md "In a fight".
bool clothWayOutFromOneRead(const char* setting);

} // namespace khy
