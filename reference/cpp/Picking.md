# khy/Picking.h

Mouse picking math: screen point -> world ray -> what it hits. Pure functions, unit-tested (tests/test_picking.cpp). Matches the engine's camera exactly: glm::lookAt + glm::perspective with Vulkan's Y flip (see Application.cpp).

- `struct Ray`: Mouse picking math: screen point -> world ray -> what it hits. Pure functions, unit-tested (tests/test_picking.cpp). Matches the engine's camera exactly: glm::lookAt + glm::perspective with Vulkan's Y flip (see Application.cpp).
- `glm::vec3 at(float t) const`: The point along the ray at a distance.
- `Ray screenToRay(const glm::vec2& pixel, const glm::vec2& viewport, const glm::mat4& view, const glm::mat4& proj)`: `pixel` in framebuffer pixels, top-left origin; `viewport` in pixels. `proj` must include the Vulkan Y flip, i.e. exactly what's rendered with.
- `glm::mat4 engineProjection(float fovDegrees, float aspect, float nearPlane, float farPlane)`: Projection the engine renders with, for a given camera setup: fovDegrees is vertical, or horizontal on a screen taller than wide (vert+).
- `float rayPlaneY(const Ray& ray, float planeY)`: Distance along the ray to the horizontal plane y = planeY, or a negative value if it's parallel or behind the origin.
- `float rayAabb(const Ray& ray, const glm::vec3& boxMin, const glm::vec3& boxMax)`: Slab test against an axis-aligned box. Returns the entry distance (0 if the origin is inside), or a negative value on a miss.
- `float rayTriangle(const Ray& ray, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c)`: Moller-Trumbore: the distance along the ray to the triangle a, b, c (either face), or a negative value on a miss (or a triangle with no area). The direction need not be normalized: the distance is counted in its lengths, so a ray taken into a model's own space keeps the world's distances.
- `void transformAabb(const glm::vec3& localMin, const glm::vec3& localMax, const glm::mat4& m, glm::vec3& outMin, glm::vec3& outMax)`: World-space AABB of a local box after an arbitrary affine transform (Arvo's method: exact bounds of the 8 transformed corners, no loop over them).
- `struct Frustum`: View frustum as 6 planes (Gribb-Hartmann, from proj * view), for culling: an object whose bounds are entirely outside one plane can't be on screen, so it isn't drawn (or skinned, or uploaded).
- `static Frustum fromViewProj(const glm::mat4& viewProj)`: Makes a frustum from a view-projection matrix.
- `bool intersectsAabb(const glm::vec3& mn, const glm::vec3& mx) const`: Conservative: true if the box might be visible.
- `float snapTo(float value, float step)`: Snap to a grid step (step <= 0 returns the value unchanged).
