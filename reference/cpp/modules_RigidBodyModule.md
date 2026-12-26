# khy/modules/RigidBodyModule.h

The engine module around khy::RigidWorld (Jolt): steps it on the fixed tick, shows its cost in a panel. Games reach the world with app.getModule<RigidBodyModule>()->world(). Rendering stays with the game (bodies usually drive ModelModule instances); debugDraw draws every body's bounds through DebugDrawModule when it's present.

- `class RigidBodyModule : public Module, public IRagdollPhysics, public IPhysicsWorld`: Also a ragdoll provider (IRagdollPhysics: Jolt ragdolls with joint limits and limbs that collide, preferred over FEMFX's by bestRagdollPhysics) and an IPhysicsWorld (khy/PhysicsWorld.h). Ragdolls need something to land on in this world: a static floor or level collision.
- `RigidWorld& world()`: The physics world.
- `bool hasWorld() const`: False before init() (a module that starts earlier, such as ScriptModule in destruction_demo, may ask).
- `RigidWorld& ensureWorld(Application& app)`: The physics world, made now when init() has not run yet: a module that init()s first and needs it (ScriptModule in a game with FEMFX, where this module waits for PhysicsModule) gets the same world init() then keeps.
- `const std::vector<RigidWorld::Contact>& frameContacts() const`: Every contact reported by the steps of this frame (cleared at the start of the next). The one place contacts are taken from the world, so several listeners (audio, particles, damage) can all read them; don't call world().takeContacts() yourself when this module runs.
- `struct Overlap`: A deep start overlap the world found (RigidWorld::takeDeepOverlaps): two things placed or spawned inside each other, by name, and when (the world's simulated seconds).
- `const std::vector<Overlap>& recentOverlaps() const`: The newest deep start overlaps (at most 64), oldest first: the editor marks them in the view.
- `uint32_t addBodyNamer(std::function<std::string(RigidWorld::BodyId)> namer)`: Names a body for an overlap's Problems line: the name, or "" when the body is not one the namer knows. The newest namer is asked first. Returns a number for removeBodyNamer (a module that goes must take its namer away).
- `void removeBodyNamer(uint32_t id)`: Takes a namer away (the number addBodyNamer gave).
- `std::string bodyName(RigidWorld::BodyId body) const`: What a body is called in those lines: a namer's name, else what it is made of and where it is.
- `void addBeforeStep(std::function<void()> fn)`: Runs on every fixed step just before the world steps: forces and impulses given here act in this step (PhysicsBridgeModule: what FEMFX pushed in its step, which with FEMFX in the build runs first).
