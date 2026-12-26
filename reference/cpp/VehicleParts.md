# khy/VehicleParts.h

A car's doors and bumpers, which a crash bends loose and then tears off (task 200, step 2). Kees 2026-11-15: crashes should look like crashes; the plan: "only detachable parts (doors, bumpers, hood) are split off", with no hand rebuild of the models.

- `struct VehiclePart`: One door or bumper of a vehicle's body (body space, metres).
- `enum class Kind : uint8_t`: What it is.
- `enum class State : uint8_t`: Where it is.
- `struct VehiclePartsOptions`: When parts hang and come off: m of dent added up near them (VehicleDamage dents: about 0.12 m at 10 m/s).
- `struct VehicleShape`: The body's measures the parts are found from (body space, metres; khy::VehicleModelParts at the vehicle's scale).
- `std::vector<VehiclePart> findVehicleParts(const ModelData& body, float scale, const VehicleShape& shape)`: The doors and bumpers of `body` (model space, drawn `scale` times its size). None for a body without four or more wheels or with a side too short for a door.
- `bool partHasTriangle(const VehiclePart& part, int mesh, const glm::vec3& middle, const glm::vec3& normal)`: True when a triangle of mesh part `mesh` with its middle at `middle` and facing `normal` (body space, metres) is the part's own.
- `std::vector<std::vector<int16_t>> partsOfTriangles(const std::vector<VehiclePart>& parts, const DentedBody& body, float scale)`: Which part each triangle of the body's rest soup is (-1: none), per mesh part, per triangle.
- `std::vector<size_t> harmParts(std::vector<VehiclePart>& parts, const glm::vec3& at, float depth, const VehiclePartsOptions& options = {})`: A hit `depth` m deep at `at` (body space, metres): its harm added to the parts it reaches. Returns the parts whose state changed (On to Hanging, either to Off).
- `struct PartHinge`: Where a hanging part turns: a door on a hinge up its front edge (it swings out: degrees `minDeg`..`maxDeg` about `axis`, the start 0); a bumper from the end away from `hitAt`, about the way forward, its free end dropping.
- `PartHinge partHinge(const VehiclePart& part, const glm::vec3& hitAt)`: The hinge `part` hangs on after a hit at `hitAt` (body space, metres).
- `const char* partStateName(VehiclePart::State state)`: "on", "hanging", "off"
