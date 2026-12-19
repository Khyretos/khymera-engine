#pragma once
// ImpactFracture: pieces cut where an object is hit, at run time (task 144,
// docs/BREAKABLES.md "Real fracture: cut where it is hit").
//
// Learned from, written anew (nothing copied):
// - Müller, Chentanez, Kim 2013, "Real Time Dynamic Fracture with Volumetric
//   Approximate Convex Decompositions" (ACM TOG 32(4), SIGGRAPH 2013): a
//   fracture pattern is a split of all of space into convex cells, placed
//   at the impact (origin on the hit, turned to it); intersecting it with
//   the object's convex pieces gives convex pieces again, which is fast and
//   exact with plane clipping of polygons (not triangles). Partial
//   fracture: only pieces near the impact are cut. Welding: a piece that
//   lies in one cell stays as it was. Cells get finer towards the impact
//   (Voronoi with falling node density), a spider web for glass.
// - Hahn, Wojtan 2016, "Fast Approximations for Boundary Element Based
//   Brittle Fracture Simulation" (ACM TOG 35(4), SIGGRAPH 2016): cracks
//   start across the largest principal stress; an impact's impulse becomes
//   a traction through the contact time from Hertz theory; tiny fragments
//   don't fracture again. Their boundary-element solve itself takes
//   seconds a hit, far over a game's frame, so only these estimates are
//   used here: they size and turn the pattern.
#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

namespace khy {

// A convex solid as convex polygons (counter-clockwise seen from outside),
// each with a tag the caller chooses (what the face is: outside, a crack
// towards a neighbour, a new cut towards a sibling).
struct ConvexPolygon {
    std::vector<glm::vec3> corners;
    uint32_t tag = 0;
};
// A solid made of flat faces.
struct ConvexSolid {
    std::vector<ConvexPolygon> faces;
    // True when it has too few faces to be a solid.
    bool empty() const { return faces.size() < 4; }
    // Its volume.
    float volume() const;
    // Its centre.
    glm::vec3 centre() const;
    // Corners without repeats (within 1e-5 m).
    std::vector<glm::vec3> corners() const;
    void bounds(glm::vec3& lo, glm::vec3& hi) const; // the box round its corners
};

// What is left where dot(n, x) <= d; the cut is closed with a face tagged
// `capTag`. Faces are clipped as polygons, so a cut adds no slivers
// (Müller 2013, figure 9).
ConvexSolid clipSolid(const ConvexSolid& solid, const glm::vec3& n, float d, uint32_t capTag);
// A polygon (or triangle) clipped to dot(n, x) <= d.
std::vector<glm::vec3> clipPolygon(const std::vector<glm::vec3>& poly, const glm::vec3& n, float d);
// The box round `points` cut down by planes moved in from outside until
// they touch a point (Müller 2013 §4.2: an approximate convex hull with
// fixed directions): 6 (a box), 14 or 26 directions, faces tagged `tag`.
ConvexSolid dopSolid(const std::vector<glm::vec3>& points, int directions = 26, uint32_t tag = 0);
// The solid inside every plane (n, d: dot(n, x) <= d), within the box lo..hi.
ConvexSolid planesSolid(const std::vector<glm::vec4>& planes, const glm::vec3& lo, const glm::vec3& hi, uint32_t tag = 0);
// An axis-aligned box.
ConvexSolid boxSolid(const glm::vec3& lo, const glm::vec3& hi, uint32_t tag = 0);
// A flat polygon's area (either winding).
float polygonArea(const std::vector<glm::vec3>& poly);
// The part of a polygon over a triangle lying in about the same plane
// (where two faces touch: Müller 2013 §3.1, pieces bonded where coplanar
// faces with opposite normals overlap). Either winding of the triangle.
std::vector<glm::vec3> overlapOnTriangle(std::vector<glm::vec3> poly, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c);
// A box cut exactly into Voronoi cells round `seeds` (inside it): one solid
// per seed, outside faces tagged `outsideTag`, cuts tagged kSiblingTag | the
// seed on the other side. Empty cells are left out (cells[i] = its seed).
std::vector<ConvexSolid> voronoiCells(const ConvexSolid& box, const std::vector<glm::vec3>& seeds, std::vector<uint32_t>& cells);
// A flat polygon's centre of area.
glm::vec3 polygonCentre(const std::vector<glm::vec3>& poly);

// The shapes a hit cuts.
enum class ImpactPatternKind : uint8_t {
    Shards,    // Voronoi cells, small at the hit and growing away from it: stone, brick, concrete, ceramic
    Splinters, // the same, stretched along the grain: wood
    Web,       // spokes from the hit and rings round it: glass
};

// A fracture pattern placed at a hit (Müller 2013 §3.1 step 1). Cells are
// convex: Voronoi cells of `seeds` (Shards, Splinters) or spoke x ring
// sectors (Web). Everything is in the pattern's own space, where the hit
// is at the origin; `toPattern` takes object space there (a rotation to
// the hit, a stretch along the grain or across the stress), so the cells
// stay convex in object space too.
struct ImpactPattern {
    ImpactPatternKind kind = ImpactPatternKind::Shards;
    glm::mat3 toPattern{1.0f};    // object -> pattern, linear part
    glm::vec3 origin{0.0f};       // the hit, object space
    std::vector<glm::vec3> seeds; // pattern space (Shards, Splinters)
    // Web: spoke angles (radians, ascending, round the z axis) and the
    // rings' radii at each spoke (ring r, spoke i: rings[r * spokes + i]).
    std::vector<float> spokes;
    std::vector<float> rings;
    // How many cells the pattern has.
    size_t cellCount() const;
};

// How the pattern is made: its kind and the smallest and biggest pieces.
struct ImpactPatternOptions {
    ImpactPatternKind kind = ImpactPatternKind::Shards;
    float smallest = 0.04f;   // m: cell size at the hit
    float growth = 0.45f;     // cells grow by this many m per m away from the hit
    float reach = 0.3f;       // m: the crater, where cells stay small; past it they grow faster
    float extent = 1.0f;      // m: no cells past this (the rest of a cut piece is the outermost cells)
    size_t maxCells = 64;
    glm::vec3 direction{0.0f, 0.0f, 1.0f}; // into the object (pattern z)
    // Stretch: cells this many times longer along `grain` (wood; Hahn 2016:
    // cracks run across the largest tension, so pieces are long across it).
    glm::vec3 grain{0.0f};
    float stretch = 1.0f;
    uint32_t seed = 1;        // same seed, same pattern
};
// Makes a pattern of cracks around where something was hit.
ImpactPattern makeImpactPattern(const glm::vec3& origin, const ImpactPatternOptions& options);

// One convex piece cut by a pattern: the cells it reaches, each the piece
// clipped to it (object space). New cut faces are tagged
// kSiblingTag | cell index (the cell on the other side); faces the piece
// had keep their tags. Cells that miss it are left out; a piece inside
// one cell comes back as one solid (Müller's welding: it is not cut).
static constexpr uint32_t kSiblingTag = 0x80000000u;
// The pieces after a cut, and which cell each came from.
struct ImpactCut {
    std::vector<ConvexSolid> pieces;
    std::vector<uint32_t> cell; // pattern cell of each piece
    // The planes each piece was clipped by (object space, n.x <= d inside),
    // to clip other geometry of the parent (its drawn faces) the same way.
    std::vector<std::vector<glm::vec4>> planes;
};
// Cuts a solid along a pattern.
ImpactCut cutWithPattern(const ConvexSolid& piece, const ImpactPattern& pattern);

// Hertz contact (Hahn 2016 §5.1): how long a hit lasts, s, for two bodies of
// Young's moduli e1, e2 (Pa), Poisson ratios nu1, nu2, reduced mass m (kg),
// contact radius r (m) and approach speed v (m/s).
float hertzContactTime(float e1, float nu1, float e2, float nu2, float mass, float radius, float speed);
// The crater a hit makes, m: where the impact's stress (peak force over a
// half sphere) is over the material's tensile strength, and no bigger than
// the volume the hit's energy can crush (J per m^3).
float impactReach(float impulse, float contactTime, float tensileStrength, float energy, float crushEnergy);

// The direction of the largest principal value of a symmetric 3x3 tensor
// (Jacobi rotations), and that value.
glm::vec3 largestPrincipal(const glm::mat3& symmetric, float* value = nullptr);

} // namespace khy
