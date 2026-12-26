# khy/CrowdShapes.h

Crowd bodies: a capsule while a person walks, its limb wraps while it stands (research/contact-theory.md section 37, 1,000 people on one core: 0.7 to 1.8 ms a step against 0.3 to 0.9 for capsules alone, nothing over 20 mm deep in each other; limb wraps on walkers cost about 18 ms and end 61 mm deep, so walkers never get them).

- `struct StandShapeSettings`: When a person counts as standing.
- `class StandShape`: One person's choice between its capsule and its limb wraps.
- `bool wantWraps(const glm::vec3& feet, const glm::vec3& velocity, bool asksToMove)`: Each step: where its feet are, its speed (m/s, world), and whether its own input asks it to move. True: it should have its limb wraps now; false: its capsule.
- `bool wrapped() const`: What it has now (after a switch that was allowed).
- `void setWrapped(bool on)`: Turns the limb wraps (one hull per limb) on or off for this person.
- `bool standing() const`: True while the person stands at its spot (slower than standSpeed).
- `const glm::vec3& spot() const`: Where the person stands, in world space.
- `std::vector<std::vector<glm::vec3>> limbWraps(const ModelData& model, const std::vector<glm::mat4>& boneWorld, const glm::mat4& toLocal, size_t maxLimbs = 15, size_t maxPoints = 96)`: A skinned model's limb wraps in a pose: its vertices skinned by `boneWorld` (model-space bone transforms, as ModelModule::boneWorld gives), grouped by the bone that moves each most, small groups joined to their parent bone's until at most `maxLimbs` are left, each group's points then taken through `toLocal` (model space to the shape's space, the character's feet). Groups of fewer than 4 points are left out. Each wrap has at most `maxPoints` points (evenly picked): the convex hull is made from them.
