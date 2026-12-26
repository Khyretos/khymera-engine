# khy/Capabilities.h

A "capability" is a small interface a module can optionally implement so other* modules can discover and use it without either side depending on the other's concrete type. This is how "recognize each other if both are present, work fine standalone if not" actually gets implemented: NetworkModule never #includes DestructionModule.h, and DestructionModule never #includes NetworkModule.h — both only know about INetworkReplicable. Multiply-inherit it alongside Module:

- `class INetworkReplicable`: Add more capability interfaces the same way for other cross-cutting concerns — e.g. an ISaveable for save-game state, or an IDebugDrawable for a debug-draw module that wants to overlay every physics shape without physics knowing debug-draw exists.
- `virtual std::string replicationChannelName() const = 0`: A short, stable routing key for this stream of state (e.g. "destruction.crate_01"). Whatever transport eventually moves this data uses this to route it to the matching object on the other end.
- `virtual std::vector<uint8_t> serializeReplicatedState() = 0`: Serialize whatever this module considers its authoritative, must-reach-every-peer state. Deliberately NOT "serialize everything" — the whole point of a capability like this is that each implementer decides how little it can get away with sending. DestructionModule, for example, serializes an 8-byte seed and a trigger tick — not the fragment geometry that seed deterministically produces on the receiving end.
- `virtual void deserializeReplicatedState(const std::vector<uint8_t>& data) = 0`: Apply state received from a peer (or a replay/save file).
- `class ISettingsListener`: Something that wants to hear when the settings change.
- `virtual void onSettingsChanged(const EngineSettings& settings) = 0`: Called with the new settings.
- `struct RaySceneContext`: What a ray contributor is told: the mode, command buffer and frame.
- `class IRayContributor`: Something that adds objects to the ray-traced scene.
- `virtual void addToRayScene(RayScene& scene, std::vector<RayMaterial>& materials, const RaySceneContext& context) = 0`: Adds the object's triangles and materials to the scene.
- `class IRagdollPhysics`: What a physics world offers for ragdolls.
- `virtual RagdollHandle createRagdoll(const RagdollDesc& desc, const glm::vec3& initialVelocity) = 0`: Every body starts moving at `initialVelocity` (world, m/s).
- `virtual void destroyRagdoll(RagdollHandle handle) = 0`: removes a ragdoll createRagdoll made
- `virtual bool ragdollBodyTransforms(RagdollHandle handle, std::vector<glm::mat4>& out) const = 0`: Current world transform of each body, in RagdollDesc::bodies order.
- `virtual void pushRagdollBody(RagdollHandle handle, int body, const glm::vec3& deltaVelocity) = 0`: Adds a velocity change to one body (a punch, a bullet, an explosion).
- `virtual int ragdollQuality() const`: How good this module's ragdolls are, for picking one when several offer them: FEMFX 0 (no joint limits, limbs pass through each other), Jolt 1 (cone/twist limits, limbs collide).
- `virtual bool driveRagdoll(RagdollHandle, const RagdollDrive&)`: Active ragdolls (khy/ProceduralAnim.h): joint motors pull the bodies toward drive.targets this step, as strong as drive.jointStrength. Stays in force until the next call. False = this physics has no motors (FEMFX): the ragdoll stays limp.
- `virtual bool ragdollFloorHeight(const glm::vec3& at, float& y) const`: The static floor's height under `at` (a ray down from 1.5 m above it), for a ragdoll's hands getting up off an uneven floor (PoweredRagdoll::setFloorQuery). False = this physics doesn't say: the floor is taken as flat.
- `inline IRagdollPhysics* bestRagdollPhysics(const std::vector<IRagdollPhysics*>& providers)`: The best ragdoll provider among `providers` (e.g. app.findCapability<IRagdollPhysics>()), or nullptr if there are none.
- `class IPhysicsWorld`: Implemented by every physics module: FEMFX's PhysicsModule (soft, breakable objects) and Jolt's RigidBodyModule (rigid bodies, the character, ragdolls, debris). Game code that asks "what's there?" or "blow this up" asks all of them through this (khy/PhysicsWorld.h: khy::physicsRaycast(), khy::physicsBlast()), without knowing which engine holds a thing. Issue #31.
- `struct Stats`: What the engine holds now (physicsStats()).
- `struct Hit`: What a ray found: whether it hit, where and the surface direction.
- `virtual const char* physicsEngineName() const = 0`: The name of the physics engine.
- `virtual Stats physicsStats() const = 0`: Counts of what the physics world did.
- `virtual Hit physicsRaycast(const glm::vec3& origin, const glm::vec3& direction, float maxDistance) const = 0`: Closest hit along the ray, up to maxDistance (m).
- `virtual size_t physicsBlast(const glm::vec3& center, float radius, float speed) = 0`: A blast: everything movable within `radius` of `center` gets a velocity change away from it, `speed` m/s at the centre fading linearly to 0 at the radius. Wakes what it touches. Returns how many bodies (FEMFX: pieces) it pushed.
- `virtual bool physicsImpulse(uint64_t , const glm::vec3& , const glm::vec3& , float )`: A push at one spot: `impulse` (N s, world) on `body` (a Hit::body of this world) at `point`. A rigid body takes it whole at the point; a soft one (FEMFX) on its corners within `radius` m of it, shared by their mass, so a bullet dents and cracks it there rather than shoving it as one (task 188). False when nothing took it (static, unknown). bodypointimpulseradius
- `virtual bool physicsWear(uint64_t , const glm::vec3& , float , float )`: Wear (task 188b): `energy` J a hit put into `body` at `point` adds up in the piece it landed in (Material::wearEnergy), on what breaks: the next hits break it sooner, and enough of them knock the piece loose, so several rifle rounds break a plank. `radius` is for worlds that wear by distance (FEMFX wears the whole piece). False when nothing there wears. bodypointenergyradius
- `virtual void physicsBoundsInBox(const glm::vec3& min, const glm::vec3& max, std::vector<std::pair<glm::vec3, glm::vec3>>& out) const = 0`: World bounds of every movable thing overlapping min..max, appended.
