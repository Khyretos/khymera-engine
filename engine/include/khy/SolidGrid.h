#pragma once
// SolidGrid: what is inside a mesh, for any mesh, closed or not (G815, SHAPE-1 of the Kontact report). The simple-shape
// fit (ShapeFit) and the distance map (DistanceMap) both counted surfaces along rays, which needs a closed mesh: most
// Synty pieces are open (a crate without its underside, a rail that is one sheet) or made of parts pushed through each
// other, and gave no parts or a map that was wrong inside.
//
// Filled from the outside instead: the faces are marked into a voxel grid (their shell), the outside is flood-filled
// from the grid's border through every voxel the shell leaves free, and inside is what the flood cannot reach. Two
// pieces pushed through each other come out as one solid; a hole smaller than a voxel (or than closeGaps voxels) is
// closed; a bucket open at the top stays hollow (its inside is reached from above), as it should; one open underneath is shut by
// the floor it stands on when asked (closeBottom).
//
//     khy::SolidGrid g = khy::SolidGrid::build(points, indices, 0.02f);   // 2 cm voxels
//     if (g.at(p) != khy::SolidGrid::Outside) ...
//
// Pure maths, same result on every machine (tests/test_solid_grid.cpp).
#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace khy {

// A voxel grid round a mesh, each voxel outside, on a face or shut in by the faces (see above).
class SolidGrid {
public:
    // What a voxel is: reached from outside, crossed by a face, or shut in by the faces.
    enum State : uint8_t { Outside = 0, Shell = 1, Inside = 2 };

    // Fills a mesh (three indices a triangle) on voxels `cell` m wide, with one free voxel all round. closeGaps: holes up to
    // that many voxels wide are closed too (the shell is grown by that much before the fill and the outside grown back after).
    // At most maxCells voxels along the longest side (the cell is widened to keep to it). Empty when there are no faces.
    // closeBottom: the mesh stands on a floor at its lowest point (-y), which shuts what is open underneath: a Synty crate or a car
    // body without its underside is solid, while a skip or a bucket open at the top stays hollow.
    static SolidGrid build(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices, float cell, int closeGaps = 0,
                           int maxCells = 160, bool closeBottom = false);
    // True when nothing was built.
    bool empty() const { return m_s.empty(); }
    // The state of the voxel holding `p` (outside the grid: Outside).
    State at(const glm::vec3& p) const;
    // The state of voxel (x, y, z).
    State at(int x, int y, int z) const { return State(m_s[index(x, y, z)]); }
    // Voxels along each axis.
    glm::ivec3 size() const { return m_n; }
    // The width of a voxel, m.
    float cell() const { return m_cell; }
    // The lowest corner of the grid.
    glm::vec3 origin() const { return m_lo; }
    // The middle of voxel (x, y, z).
    glm::vec3 centre(int x, int y, int z) const { return m_lo + (glm::vec3(float(x), float(y), float(z)) + 0.5f) * m_cell; }
    // Voxels shut in (Inside), crossed by a face (Shell).
    size_t count(State s) const;
    // The solid's volume (m^3): the shut-in voxels and half the shell's (the faces run through their middle on average).
    float volume() const;
    // True when the mesh is closed by where its corners are (each edge shared by an even number of faces, two per closed piece, once corners at the same
    // place to 0.1 mm are counted as one): a mesh split per face for flat shading is closed, an open crate is not.
    static bool watertight(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices);
    // How many separate pieces the faces make (joined by shared corner indices). More than one closed piece may be pushed through
    // another, where counting faces along a ray calls their overlap outside: such a mesh is filled from the outside too.
    static size_t pieces(const std::vector<uint32_t>& indices, size_t pointCount);

private:
    // The voxel's place in m_s.
    size_t index(int x, int y, int z) const { return (size_t(z) * size_t(m_n.y) + size_t(y)) * size_t(m_n.x) + size_t(x); }
    glm::vec3 m_lo{0.0f};
    float m_cell = 0.0f;
    glm::ivec3 m_n{0};
    std::vector<uint8_t> m_s;
};

} // namespace khy
