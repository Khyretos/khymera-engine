# khy/ai/NavMesh.h

Learned from, uses as a library: Mononen, Recast and Detour (https://github.com/recastnavigation/recastnavigation, zlib).

- `struct NavMeshSettings`: Queries are not thread-safe (Detour's query keeps a node pool); use one NavMesh per thread or lock around it. Unit-tested in tests/test_ai.cpp.
- `struct AreaBox`: Areas (ENG-F70): boxes of the level whose ground costs more (or less) to walk, by area id 1-62 (NavMesh::setAreaCost; 63 is plain ground).
- `enum class LinkKind : uint8_t`: Off-mesh links (ENG-F70): a jump, a ladder, a drop, a teleporter: from one point on the mesh to another the mesh doesn't join. Both ends must be within `radius` of the mesh. Crowds cross them by themselves; AiWorld creatures cross them the way `kind` says (a jump arcs over, a ladder is climbed, a drop is a fall).
- `struct Link`: One off-mesh link.
- `const char* linkKindName(NavMeshSettings::LinkKind k)`: A navmesh that changes while the game runs (buildDynamic): the level is cut into square tiles, and an obstacle (a crate pushed into a doorway, a closed door, a parked cart) rebuilds only the tiles it touches.
- `bool linkKindFromName(const std::string& name, NavMeshSettings::LinkKind& out)`: false for an unknown name
- `struct DynamicNavSettings`: How the navmesh is made in tiles: tile size and more.
- `class NavMesh`: A navigation mesh: where agents can walk and the paths across it.
- `[[nodiscard]] bool build(std::span<const glm::vec3> vertices, std::span<const uint32_t> indices, const NavMeshSettings& settings = {}, std::string* error = nullptr)`: Builds from triangles (three indices each). False with a reason when nothing walkable came out or Recast failed.
- `bool valid() const`: 
- `const NavMeshSettings& settings() const`: what it was built with
- `[[nodiscard]] bool buildDynamic(std::span<const glm::vec3> vertices, std::span<const uint32_t> indices, const NavMeshSettings& settings = {}, const DynamicNavSettings& dynamic = {}, std::string* error = nullptr)`: The same level as tiles that obstacles can change (DynamicNavSettings). Queries work as on a built one. False with a reason as build().
- `bool dynamic() const`: built with buildDynamic (obstacles work)
- `ObstacleId addCylinderObstacle(const glm::vec3& base, float radius, float height)`: An upright cylinder standing on `base` (its bottom centre).
- `ObstacleId addBoxObstacle(const glm::vec3& centre, const glm::vec3& halfExtents, float yawRadians = 0.0f)`: A box turned `yawRadians` about y; `centre` is its middle.
- `bool removeObstacle(ObstacleId id)`: false when unknown, or too many changes wait (update() first)
- `size_t obstacleCount() const`: obstacles in now
- `bool update()`: Rebuilds what obstacles changed, a few tiles per call (call every frame). True when the mesh is up to date. updateAll() loops until then.
- `bool updateAll(int maxSteps = 1000)`: update() until done, at most maxSteps times
- `uint32_t revision() const`: Goes up by one whenever the walkable surface changed (an obstacle went in or out): paths found before may run through something now.
- `size_t tileCount() const`: tiles with mesh in them
- `std::vector<uint8_t> save() const`: Detour's own binary (fast to load; cache it next to a level). Built meshes only: a dynamic one is empty (build it again from the level).
- `[[nodiscard]] bool load(std::span<const uint8_t> data, std::string* error = nullptr)`: what save() wrote; false with a reason
- `bool nearestPoint(const glm::vec3& p, glm::vec3& out, const glm::vec3& searchExtents = { 2.0f, 4.0f, 2.0f }) const`: The closest point on the mesh within `searchExtents` (half sizes).
- `struct Path`: Corners of the shortest path (start and end included, snapped to the mesh). When `to` can't be reached, the path goes to the closest reachable point and `partial` is set. False when either end is off the mesh.
- `bool findPath(const glm::vec3& from, const glm::vec3& to, Path& out) const`: Finds a path between two points; false when there is none.
- `glm::vec3 moveAlongSurface(const glm::vec3& from, const glm::vec3& to) const`: Slides from `from` towards `to` along the surface, stopping at walls (with the height of the ground there). Cheap: for per-frame movement.
- `bool walkable(const glm::vec3& from, const glm::vec3& to, float* hitFraction = nullptr) const`: Can you walk in a straight line from `from` to `to`? When not, `hitFraction` is how far along (0..1) the first wall is.
- `bool randomPointNear(const glm::vec3& centre, float radius, const std::function<float()>& random01, glm::vec3& out) const`: A random reachable point roughly within `radius` of `centre`. `random01` returns numbers in [0, 1).
- `void debugTriangles(std::vector<glm::vec3>& out, float lift = 0.05f) const`: The mesh as triangles for debug drawing (lifted a little off the ground).
- `size_t polygonCount() const`: polygons over all tiles
- `dtNavMesh* detour() const`: Detour's own mesh (khy::ai::Crowd steers on it); null when not built.
- `void setAreaCost(uint8_t area, float cost)`: What a metre of area `area` (1-63) costs a path, 1 = plain ground: 3 for mud keeps paths out of it unless the detour is long; a big number nearly forbids it.
- `float areaCost(uint8_t area) const`: 1 for an id out of range
- `size_t linkCount() const`: Off-mesh links in the mesh (built from NavMeshSettings::links).
