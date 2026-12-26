# khy/ClimbWall.h

A generated mountain face to climb: the rock (a height field standing up, so slabs, vertical bands and overhangs), the holds on it, and rest ledges to stand on. Same seed, same mountain, on every machine, so a race is fair and a time means something.

- `struct ClimbHold`: Pure CPU, no physics: the game turns buildMesh() into a Jolt mesh body and something to draw. Unit-tested in tests/test_climb_wall.cpp.
- `enum class Kind : uint8_t`: 
- `float holdGrip(ClimbHold::Kind kind)`: How good a hold is to hang from (1 = a jug, lower = more tiring).
- `float holdDepth(ClimbHold::Kind kind, float size)`: How far a hold sticks out of the rock (its apex); its `position` is 80% of the way out.
- `const char* holdKindName(ClimbHold::Kind kind)`: the kind's name, for logs and the editor
- `struct ClimbLedge`: A shelf sticking out of the rock: a box, world space. Standing on one is a rest (stamina comes back).
- `float top() const`: The height of the ledge's top.
- `struct ClimbWallDesc`: How to make the wall: seed, size and how hard it is.
- `struct ClimbMesh`: Triangles to draw and collide with (flat shaded: three vertices per triangle, each with its face's normal and a rock or hold colour).
- `class ClimbWall`: A generated rock face to climb, with holds and ledges.
- `static ClimbWall generate(const ClimbWallDesc& desc)`: Makes a wall from a description.
- `const ClimbWallDesc& desc() const`: The description.
- `float surfaceZ(float x, float y) const`: The rock's surface (bilinear on the grid; clamped outside it).
- `glm::vec3 surfaceNormal(float x, float y) const`: the rock's outward normal there (from the slope of surfaceZ)
- `glm::vec3 surfacePoint(float x, float y, float out = 0.0f) const`: A point on the rock at (x, y), pushed `out` metres off it.
- `float leanAt(float y) const`: The band's lean at height y: degrees past vertical (+ overhang, - slab). The steeper, the harder on the arms.
- `const std::vector<ClimbHold>& holds() const`: The holds.
- `const std::vector<ClimbLedge>& ledges() const`: The ledges.
- `float summitY() const`: The height of the summit.
- `float summitZ() const`: The summit plateau's front edge (z of the rock at the top).
- `int nearestHold(const glm::vec3& p, float maxDist, int skip = -1) const`: The nearest hold to `p` within maxDist (-1 = none). Skips `skip`.
- `void holdsNear(const glm::vec3& p, float radius, std::vector<int>& out) const`: Holds within `radius` of p.
- `static float reachDistance(const glm::vec3& a, const glm::vec3& b)`: How far apart two holds are for a reach: along the rock counts in full, out from it (a ledge's lip, a bulge) at half, as the body leans out for it.
- `bool routeExists(float span) const`: Can someone who spans `span` metres between their hands get from a hold near the ground to the summit edge? (Hands leapfrog: a hand can go to any hold within `span` of the other hand's hold.)
- `std::vector<int> route(float span) const`: The shortest such chain of holds, bottom to top (empty if none).
- `const std::vector<int>& line() const`: The line the generator drew (bottom to top, steps of at most routeStep): past every ledge's edge, up to the summit's edge. What the bot climbs, and a hint line for the player.
- `ClimbMesh buildMesh() const`: The rock (with side skirts and the summit's lip) plus every hold that isn't loose. Loose holds are the game's to draw (they fall).
- `static void appendHold(const ClimbHold& hold, uint32_t seed, const glm::vec3& origin, ClimbMesh& mesh)`: One hold's rock, in the same format (for loose holds, at the origin of its own body: positions relative to hold.position).
