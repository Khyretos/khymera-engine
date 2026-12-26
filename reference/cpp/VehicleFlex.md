# khy/VehicleFlex.h

Car bodies that dent like metal and tyres that flex (task 200, step 1: the cheap version that runs on every device). Kees 2026-11-15: "in racing the wheels do not deform like tyres and crashes do not dent like metal", without rebuilding every model by hand.

- `std::vector<ModelVertex> refineToSoup(const ModelMesh& mesh, float maxEdge, size_t maxTriangles)`: One mesh part cut finer: every triangle split (on its longest edge, and on any edge a neighbour split) until no edge is longer than `maxEdge`, as a triangle soup (three vertices a triangle, no indices); positions, normals, UVs and weights are carried along each split. Past `maxTriangles` no new long edge is split (the shared ones still are).
- `struct DentedBody`: A body as a triangle soup that dents (model space, one entry per ModelData::meshes part, three vertices a triangle).
- `size_t triangles() const`: in all parts
- `bool empty() const`: nothing to dent
- `DentedBody makeDentedBody(const ModelData& body)`: `body` (a vehicle's body, model space) as a soup to dent, its own triangles (cut finer only where dents land).
- `size_t refineNear(DentedBody& body, const glm::vec3& point, float reach, float maxEdge, size_t maxTriangles = 40000)`: Cuts the body finer within `reach` of `point` (model space) until no edge there is longer than `maxEdge`, keeping its dents (a new corner sits on its edge as dented). No new long edge is cut once the body has `maxTriangles`. Returns the triangles it added. Skinned parts are left as they are.
- `float metalDentShape(float distance, float radius)`: How much of a dent's depth a point `distance` from the hit takes: 1 over its flat bottom (the inner 40% of the radius), falling steeply to 0 at `radius` (smoothstep), 0 beyond.
- `bool dentMetal(DentedBody& body, const glm::vec3& point, const glm::vec3& direction, float depth, float radius, float maxDepth, float maxEdge = 0.0f, size_t maxTriangles = 40000)`: Presses a dent `depth` deep into the body at `point` along `direction` (model space, the body's units), over `radius`, after cutting it finer there (refineNear, `maxEdge`; 0 = as it is); no point ends up more than `maxDepth` from where it was made. Points at one place (the soup's copies of a corner) move together. False when nothing was in reach.
- `struct TyreFlex`: How a tyre gives under load (docs/VEHICLES.md "Metal that dents, tyres that flex").
- `float tyreDeflection(const TyreFlex& flex, float load, float pressureBar, float radius)`: Metres a tyre of `radius` m squashes under `load` N at `pressureBar` (0 = flat: the carcass alone).
- `struct WheelShape`: A wheel model's measure (model space, centred on the wheel, axle along X): its tread's radius and half its width.
- `WheelShape measureWheel(const ModelData& wheel)`: Measures a wheel model (every part's vertices).
- `bool flexTyre(const ModelData& wheel, const WheelShape& shape, const TyreFlex& flex, const glm::vec3& down, float deflection, std::vector<std::vector<glm::vec3>>& positions)`: The wheel's tread flattened `deflection` (model units) in from its radius on the side `down` points to (model space; its part along the axle is ignored), and its sidewalls bulged out along the axle there; the rim stays. Writes every part's positions (sized to the parts' vertices). False when there is nothing to flex (no squash, or no way down).
