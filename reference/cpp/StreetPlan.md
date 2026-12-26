# khy/StreetPlan.h

StreetPlan (G485, Kees 2026-12-08: "mass town generation ... part of our general town making system inside of the engine"): a street generator on top of the house kit (khy/HouseKit.h). It lays many houses along streets, a side at a time, each facing its street, and says whether every one of them is livable (the house kit's rule, from the street to every room, stair and fixture), with numbers: pieces, joints, plot area and the time it took. Pure CPU: no world, no window. A game turns each placement's house into pieces of its own at the placement's spot.

- `struct Building`: One building to place: a row, a semi or a villa, with the seed its sizes come from.
- `struct Params`: What the generator lays out.
- `struct Placement`: A building at its place: which way it faces and the ground it owns.
- `struct Street`: A street: a straight road along x.
- `struct Town`: The laid out town.
- `struct Summary`: What generating every house of a town says.
- `Params sampleParams(uint32_t seed = 1)`: A small TEST town on one straight street with the home mix of town 1 (4 rows of 3, 2 semis, 2 villas: 18 homes). It is NOT town 1: the approved layout v8 (ring road, park, lake, drempels) is a layout file a later step feeds into layout().
- `Town layout(const Params& params)`: Lays `params.buildings` out along streets.
- `Town sampleTown(uint32_t seed = 1)`: layout(sampleParams(seed)).
- `Params massParams(int count, uint32_t seed = 1)`: A town of `count` buildings in the home mix of town 1 (2/3 rows, 1/6 semis, 1/6 villas): the mass test.
- `housekit::House houseFor(const Town& town, size_t lot)`: The house kit's House for a placement (its seed made from the town's when the building has none).
- `bool parseLayout(const std::string& text, Town* town, std::string* why)`: Lots and streets from a layout file's text (levels/town1.layout.json). Keys beyond these are the game's own and ignored. {"streets":[{"id":"ring","width":8,"points":[[x,z],...]}], "lots":[{"building":"row"|"semi"|"villa","units":3,"seed":7,"pos":[x,z],"yaw":degrees,"street":"ring"}]} pos is where the house kit's origin (its front wall's corner) stands; yaw turns the house about the vertical, 0 = its front faces -z, 180 = faces +z. False with `why` when the text is not that. Plots and grounds are made from the generated houses.
- `std::string toLayoutJson(const Town& town)`: G485: a town as a layout file's text (the format parseLayout reads), so a generated town is saved, edited and loaded like a drawn one: every street as {id, width, points}, every lot as {building, units, seed (the one its house was made from), roof, pos, yaw, street}. parseLayout(toLayoutJson(t)) gives the same houses at the same places.
- `struct GenerateParams`: G485 mass generation: `count` buildings in a mix (weights of row, semi and villa; rows of `rowUnits` homes) laid along streets of `streetLength` m, and the cross streets that close every block at the streets' two ends, so the town is a grid of blocks a car can drive round. Same seed, same town.
- `Town generate(const GenerateParams& params)`: G485: a whole town from GenerateParams: the mix spread evenly, layout() along the streets, and a cross street at each end.
- `Summary build(const Town& town)`: Generates every house, checks the layout and counts what it all needs.
- `glm::mat4 lotFrame(const glm::vec3& origin, const glm::vec2& pos, float yawDegrees)`: The editor's Town layout panel (G899: a level's houses edited as their plan, seed and place). `origin` is where the game puts the town's (0, 0) in the world (a layout file's "origin": [x, y, z], 0 when it has none). A lot's place in the world: its origin (the front wall's corner) at pos, turned by yaw (degrees) about +y as the file means it.
- `void lotFromFrame(const glm::mat4& frame, const glm::vec3& origin, glm::vec2& pos, float& yawDegrees)`: Back from such a frame (a gizmo dragged it): pos to the centimetre, yaw in degrees 0..360 to a tenth.
- `void groundCorners(const Placement& lot, glm::vec2 out[4])`: A placement's ground as its four corners in the town (x, z), turned any way.
