# khy/BodyProxies.h

Body proxies: a capsule per bone of a skinned character, fitted to the skin that bone moves, that cloth and hair collide with as the character animates (docs/CLOTH.md, "Clothes on a moving body"). The usual game trade (Unreal's and Unity's cloth do the same): a dozen capsules move with the skeleton for a few microseconds a step, where the skin itself is thousands of triangles that change shape every frame and Jolt can't move as one body. A garment kept off its capsules, with the thickness and the back-stops on top, doesn't show the skin through it.

- `struct BodyProxy`: One capsule, in the model's rest (bind) space, moved by bone `bone`'s skin matrix. a and b are the centres of its two end spheres (a == b: a sphere).
- `struct BodyProxyOptions`: How to fit the capsules: which share of the skin they cover.
- `std::vector<BodyProxy> fitBodyProxies(const ModelData& model, const BodyProxyOptions& options = {})`: Capsules for every bone of `model`'s skinned meshes that moves enough of the skin. Empty for a model without bones.
- `void placeBodyProxy(const BodyProxy& proxy, const glm::mat4& modelToWorld, const std::vector<glm::mat4>& skinMatrices, glm::vec3& a, glm::vec3& b)`: A proxy where the bone is now: the two end centres, in the space the skin matrices put the model in (model space), then by `modelToWorld`.
- `class BodyProxyColliders`: The proxies as kinematic capsules in a RigidWorld that only cloth and hair feel (BodyDesc::clothOnly): they don't push the character, props or the player's own controller.
- `void create(RigidWorld& world, const std::vector<BodyProxy>& proxies, const glm::mat4& modelToWorld, const std::vector<glm::mat4>& skinMatrices)`: A capsule body for each proxy, placed where its bone is now (any made before are removed first).
- `void update(RigidWorld& world, const glm::mat4& modelToWorld, const std::vector<glm::mat4>& skinMatrices, float dt)`: Moves every capsule to where its bone is now, with the velocity that takes it there in dt (so cloth is pushed, not teleported through).
- `void remove(RigidWorld& world)`: takes every capsule out of the world
- `size_t size() const`: how many capsules
- `const std::vector<RigidWorld::BodyId>& bodies() const`: their bodies, in the proxies' order
