# khy/CarryFit.h

How well a carried thing sits on the body in one pose: how deep the arms cut into it, on how many spots it rests, and whether those spots are under its weight. Kees 2026-12-01: "you try the three main poses and compare which sits better for each thing you pick up ... try to make the item clip the least ... the plank rests flush on both [palms and forearms] and make 4 contact points". A game tries each grip and keeps the one with the lowest score.

- `struct CarryPart`: The thing is its distance map (khy/DistanceMap.h, baked once per model); the body is a list of parts, each the points of one bone's shape. Every point of every part is looked up in the thing's map: inside by more than the tolerance is a clip; within a thin band of the surface, on a part that may carry, where the thing's surface faces down, is a spot it rests on. No physics world is needed and nothing is moved.
- `struct CarryFitOptions`: What counts as a clip or a touch, and what the score weighs.
- `struct CarryFit`: The result of one grip: clip depth, rest spots, overhang and the score that sums them.
- `struct Rest`: One spot the thing rests on.
- `CarryFit carryFit(const DistanceMap& thing, const glm::mat4& thingPlace, std::span<const CarryPart> parts, const CarryFitOptions& options = {})`: Scores one pose of a thing given as a distance map against the body parts.
- `struct CarryHull`: The same for a thing made of bulging pieces (a plank, a crate, a breakable's chunks): exact at any size, where a map of a 2 m plank has cells of 3 cm. Each piece is its flat faces; carryHull makes one from a closed mesh that bulges everywhere, carryBox from a box.
- `CarryHull carryHull(const std::vector<glm::vec3>& points, const std::vector<uint32_t>& indices)`: Builds a piece from a closed bulging mesh; carryBox from a box; carryFit scores pieces like the map version.
- `CarryHull carryBox(const glm::vec3& halfSize, const glm::vec3& centre = glm::vec3(0.0f))`: A carry hull from a box: half size and centre, in the item's own space.
- `CarryFit carryFit(std::span<const CarryHull> thing, const glm::mat4& thingPlace, std::span<const CarryPart> parts, const CarryFitOptions& options = {})`: 
- `struct CarryCapsule`: A body part as the capsule the player's body already has for it: from a to b in the world, radius r.
- `std::vector<CarryPart> carryParts(std::span<const CarryCapsule> capsules, float spacing = 0.015f)`: Turns body capsules into parts with surface points about `spacing` apart.
- `CarryFit fitGrip(const DistanceMap& thing, const glm::mat4& thingPlace, std::span<const CarryCapsule> body, const CarryFitOptions& options = {})`: One grip of one thing: call it for each grip and keep the lowest score.
- `CarryFit fitGrip(std::span<const CarryHull> thing, const glm::mat4& thingPlace, std::span<const CarryCapsule> body, const CarryFitOptions& options = {})`: 
- `std::vector<glm::vec3> capsulePoints(float radius, float halfHeight, float spacing = 0.02f)`: Points on a capsule along its own y axis (a limb's shape), about `spacing` apart, for CarryPart::points.
- `std::vector<glm::vec3> boxPoints(const glm::vec3& halfSize, float spacing = 0.02f)`: Points on a box (a palm), about `spacing` apart.
