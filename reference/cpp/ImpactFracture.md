# khy/ImpactFracture.h

ImpactFracture: pieces cut where an object is hit, at run time (task 144, docs/BREAKABLES.md "Real fracture: cut where it is hit").

- `struct ConvexPolygon`: A convex solid as convex polygons (counter-clockwise seen from outside), each with a tag the caller chooses (what the face is: outside, a crack towards a neighbour, a new cut towards a sibling).
- `struct ConvexSolid`: A solid made of flat faces.
- `bool empty() const`: True when it has too few faces to be a solid.
- `float volume() const`: Its volume.
- `glm::vec3 centre() const`: Its centre.
- `std::vector<glm::vec3> corners() const`: Corners without repeats (within 1e-5 m).
- `void bounds(glm::vec3& lo, glm::vec3& hi) const`: the box round its corners
- `ConvexSolid clipSolid(const ConvexSolid& solid, const glm::vec3& n, float d, uint32_t capTag)`: What is left where dot(n, x) <= d; the cut is closed with a face tagged `capTag`. Faces are clipped as polygons, so a cut adds no slivers (Müller 2013, figure 9).
- `std::vector<glm::vec3> clipPolygon(const std::vector<glm::vec3>& poly, const glm::vec3& n, float d)`: A polygon (or triangle) clipped to dot(n, x) <= d.
- `ConvexSolid dopSolid(const std::vector<glm::vec3>& points, int directions = 26, uint32_t tag = 0)`: The box round `points` cut down by planes moved in from outside until they touch a point (Müller 2013 §4.2: an approximate convex hull with fixed directions): 6 (a box), 14 or 26 directions, faces tagged `tag`.
- `ConvexSolid planesSolid(const std::vector<glm::vec4>& planes, const glm::vec3& lo, const glm::vec3& hi, uint32_t tag = 0)`: The solid inside every plane (n, d: dot(n, x) <= d), within the box lo..hi.
- `ConvexSolid boxSolid(const glm::vec3& lo, const glm::vec3& hi, uint32_t tag = 0)`: An axis-aligned box.
- `float polygonArea(const std::vector<glm::vec3>& poly)`: A flat polygon's area (either winding).
- `std::vector<glm::vec3> overlapOnTriangle(std::vector<glm::vec3> poly, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c)`: The part of a polygon over a triangle lying in about the same plane (where two faces touch: Müller 2013 §3.1, pieces bonded where coplanar faces with opposite normals overlap). Either winding of the triangle.
- `std::vector<ConvexSolid> voronoiCells(const ConvexSolid& box, const std::vector<glm::vec3>& seeds, std::vector<uint32_t>& cells)`: A box cut exactly into Voronoi cells round `seeds` (inside it): one solid per seed, outside faces tagged `outsideTag`, cuts tagged kSiblingTag | the seed on the other side. Empty cells are left out (cells[i] = its seed).
- `glm::vec3 polygonCentre(const std::vector<glm::vec3>& poly)`: A flat polygon's centre of area.
- `enum class ImpactPatternKind : uint8_t`: The shapes a hit cuts.
- `struct ImpactPattern`: A fracture pattern placed at a hit (Müller 2013 §3.1 step 1). Cells are convex: Voronoi cells of `seeds` (Shards, Splinters) or spoke x ring sectors (Web). Everything is in the pattern's own space, where the hit is at the origin; `toPattern` takes object space there (a rotation to the hit, a stretch along the grain or across the stress), so the cells stay convex in object space too.
- `size_t cellCount() const`: How many cells the pattern has.
- `struct ImpactPatternOptions`: How the pattern is made: its kind and the smallest and biggest pieces.
- `ImpactPattern makeImpactPattern(const glm::vec3& origin, const ImpactPatternOptions& options)`: Makes a pattern of cracks around where something was hit.
- `struct ImpactCut`: The pieces after a cut, and which cell each came from.
- `ImpactCut cutWithPattern(const ConvexSolid& piece, const ImpactPattern& pattern)`: Cuts a solid along a pattern.
- `float hertzContactTime(float e1, float nu1, float e2, float nu2, float mass, float radius, float speed)`: Hertz contact (Hahn 2016 §5.1): how long a hit lasts, s, for two bodies of Young's moduli e1, e2 (Pa), Poisson ratios nu1, nu2, reduced mass m (kg), contact radius r (m) and approach speed v (m/s).
- `float impactReach(float impulse, float contactTime, float tensileStrength, float energy, float crushEnergy)`: The crater a hit makes, m: where the impact's stress (peak force over a half sphere) is over the material's tensile strength, and no bigger than the volume the hit's energy can crush (J per m^3).
- `glm::vec3 largestPrincipal(const glm::mat3& symmetric, float* value = nullptr)`: The direction of the largest principal value of a symmetric 3x3 tensor (Jacobi rotations), and that value.
