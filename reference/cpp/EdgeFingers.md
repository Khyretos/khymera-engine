# khy/EdgeFingers.h

Fingers on an edge (task 121c): a hand that holds a ledge, a wall top or a crate's rim puts each finger's pads on the top and over the lip, instead of leaving the clip's fingers a little above it or in it.

- `struct EdgeSolid`: The held corner, in model space.
- `float distance(const glm::vec3& p) const`: Signed distance to the block: > 0 outside, < 0 inside.
- `struct EdgeFingerSettings`: How the fingers sit on an edge: how far they press in and more.
- `class EdgeFingers`: Puts the fingers of a hand on an edge.
- `struct Contact`: How one hand's fingers sit.
- `EdgeFingerSettings& settings()`: The settings, to change.
- `const EdgeFingerSettings& settings() const`: The settings.
- `void apply(const ModelData& model, Pose& pose, const HandRig& hand, int side, const EdgeSolid& edge, float hold, float dt, std::vector<glm::mat4>& world)`: After the arm IK. `side` 0 left, 1 right. `hold` 0..1: how much the hand holds the edge (0: the clip's fingers come back, at the joints' speed limits). `world` = poseToModel(model, pose), kept up to date.
- `void reset()`: A jump (teleport): the next apply starts from the clip's fingers.
- `const Contact& contact(int side) const`: The contact of a side.
- `static std::array<std::array<float, 3>, 5> solve(const HandRig& hand, const EdgeSolid& edge, const std::vector<glm::mat4>& world, const EdgeFingerSettings& s)`: Where the fingers would go with no speed limit and full hold: the corrections (rad, + curls) per finger and joint. For tests and the editor's inspector.
- `static Contact measure(const HandRig& hand, const EdgeSolid& edge, const std::vector<glm::mat4>& world)`: How the fingers of a posed hand sit on `edge` (placed stays false).
