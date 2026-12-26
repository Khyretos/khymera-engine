# khy/HandheldFit.h

Where a hand holds a model it was never told about: a gun's grip and muzzle, a breaker's handles and chisel tip, measured from the mesh's own points. Art packs ship guns and tools as plain meshes (Synty's SM_Wep_Pistol_Heavy_01, SM_Tool_Concrete_Breaker_Jackhammer_01) with no sockets, so a game that wants to hold one has to find these places itself. Pure CPU, unit-tested in tests/test_handheld_fit.cpp.

- `struct GunFit`: Where a gun's grip and muzzle are, found from its points.
- `GunFit fitGun(const std::vector<glm::vec3>& points)`: Finds the grip and muzzle of a gun from its points.
- `struct BreakerFit`: Where a breaker's tip and handle are.
- `BreakerFit fitBreaker(const std::vector<glm::vec3>& body, const std::vector<glm::vec3>& bit = {})`: `bit` may be empty (the chisel is part of the body's mesh); otherwise its points: either already under the body (the parts share one origin), or round a pivot of its own (see bitOffset). tip, height and the rest count the bit where bitOffset puts it.
- `bool pointBounds(const std::vector<glm::vec3>& points, glm::vec3& lo, glm::vec3& hi)`: The box round `points` (lo, hi), for anything held in a palm: a grenade, a charge, a detonator. False if there are none.
- `void edgePoints(const std::vector<glm::vec3>& vertices, const std::vector<uint32_t>& indices, float spacing, std::vector<glm::vec3>& out)`: A low-poly mesh has vertices only at its corners: a stock 25 cm long is two ends and nothing between, so slices along it look empty. Appends to `out` the vertices of the triangles `indices` (a triangle list into `vertices`) and points along their edges every `spacing` m, for the fits above.
