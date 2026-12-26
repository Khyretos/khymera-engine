# khy/ModelRagdoll.h

A model instance gone limp, and pulled along by one of its bodies (row 30): a kill with no death clip falls as a ragdoll, and a hunter drags it home by the neck, the rest of it following through its joints.

- `struct RagdollPull`: How hard a pull is.
- `glm::vec3 ragdollPullChange(const glm::vec3& pos, const glm::vec3& velocity, const glm::vec3& target, float dt, const RagdollPull& pull = {})`: The velocity change that pulls a body at `pos`, moving at `velocity`, towards `target` over `dt` seconds.
- `class ModelRagdoll`: A skinned model's bones as linked bodies: goes limp in its pose (a kill) and can be pulled along (dragged).
- `enum class Kind`: Which skeleton to build: a four-legged animal, a person, or the first that fits (animal, then person).
- `bool start(ModelModule& models, IRagdollPhysics& physics, ModelModule::InstanceId instance, float mass, Kind kind = Kind::Auto, const glm::vec3& velocity = glm::vec3(0.0f), std::string* why = nullptr)`: Goes limp from the instance's pose now, every body moving at `velocity`, `mass` kg in all. False (with `why`) when the model has no skeleton either builder knows, or the physics made no ragdoll.
- `void setQuadrupedBones(QuadrupedBones bones)`: The animal's bone names for the next start() (another rig than the Quaternius farm animals'; khy/Ragdoll.h).
- `void update(float dt)`: Its skeleton follows the bodies; a pull set with pull() acts. Once a frame.
- `bool pull(const std::string& body, const glm::vec3& target, const RagdollPull& settings = {})`: Pulls the body called `body` ("neck", "head", "pelvis"; khy/Ragdoll.h's names) towards `target` from now on (call again to move the target). False when it has no such body.
- `void letGo()`: No more pulling: it lies where it is.
- `void stop()`: Ends the ragdoll; the instance's skeleton is its own again (its clips).
- `bool active() const`: Whether it is limp now.
- `bool bodyPosition(const std::string& name, glm::vec3& out) const`: The body called `name`'s position now; false when there is none (or it isn't active).
- `const RagdollDesc& desc() const`: The bodies as built (names, sizes).
