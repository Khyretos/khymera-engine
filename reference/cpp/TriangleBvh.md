# khy/TriangleBvh.h

A bounding volume hierarchy over triangles, for rays on the CPU: the light probe bake (ENG-F15) traces the level's own meshes with it, so the light it bakes bounces off the walls and floors players see, in their colours, rather than off the collision boxes standing in for them. Binned surface-area-heuristic build (12 bins per axis), at most 4 triangles a leaf; Möller-Trumbore tests. Not thread-safe to build; intersect() is const and safe from any number of threads.

- `class TriangleBvh`: A bounding volume hierarchy over triangles, for rays on the CPU: the light probe bake (ENG-F15) traces the level's own meshes with it, so the light it bakes bounces off the walls and floors players see, in their colours, rather than off the collision boxes standing in for them. Binned surface-area-heuristic build (12 bins per axis), at most 4 triangles a leaf; Möller-Trumbore tests. Not thread-safe to build; intersect() is const and safe from any number of threads.
- `struct Hit`: 
- `void build(std::vector<glm::vec3> corners)`: `corners`: three per triangle.
- `bool empty() const`: nothing built (or no triangles)
- `size_t triangles() const`: how many it holds
- `Hit intersect(const glm::vec3& origin, const glm::vec3& dir, float maxDistance) const`: The nearest triangle a ray from `origin` along `dir` (unit length) meets within maxDistance m.
- `void overlapping(const glm::vec3& lo, const glm::vec3& hi, std::vector<uint32_t>& out) const`: The triangles whose bounds meet the box [lo, hi], in the order given to build() (ascending), into `out` (cleared).
- `uint32_t nearest(const glm::vec3& at, Score&& score, uint32_t none) const`: The triangle with the lowest score(t) (ties: the lowest index), or `none` if every score is infinite. score(t) must be at least the distance from `at` to triangle t: whole branches farther than the best so far are skipped, so the answer is the same as scoring every triangle in turn (a piece's face finds its model triangle).
- `const glm::vec3* corners(uint32_t triangle) const`: The three corners of triangle `triangle` (its number in the order given to build()).
- `uint32_t TriangleBvh::nearest(const glm::vec3& at, Score&& score, uint32_t none) const`: The triangle with the lowest score near `at`, `none` when there is none (declared in the class above).
