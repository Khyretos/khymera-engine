#pragma once

#include "khy/Capabilities.h"
#include "khy/Module.h"
#include "khy/RigidWorld.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace khy {

// The engine module around khy::RigidWorld (Jolt): steps it on the fixed
// tick, shows its cost in a panel. Games reach the world with
// app.getModule<RigidBodyModule>()->world(). Rendering stays with the game
// (bodies usually drive ModelModule instances); debugDraw draws every
// body's bounds through DebugDrawModule when it's present.
//
// Also a ragdoll provider (IRagdollPhysics: Jolt ragdolls with joint
// limits and limbs that collide, preferred over FEMFX's by
// bestRagdollPhysics) and an IPhysicsWorld (khy/PhysicsWorld.h).
// Ragdolls need something to land on in this world: a static floor or
// level collision.
class RigidBodyModule : public Module, public IRagdollPhysics, public IPhysicsWorld {
public:
    // `settings` are the world's (backend, threads, gravity...); the world is made in init() or ensureWorld().
    explicit RigidBodyModule(const RigidWorld::Settings& settings = RigidWorld::Settings{});
    const char* name() const override { return "RigidBodies"; }
    bool drawsOnGlTier() const override { return true; } // draws nothing; cloth pairs on the CPU there
    std::vector<ModuleDependency> dependencies() const override; // with FEMFX: PhysicsModule first (optional)
    void init(Application& app) override;                 // the world (ensureWorld); cloth pairs on the GPU where it can
    void frameStart(const UpdateContext& ctx) override;    // clears frameContacts()
    void fixedUpdate(const FixedUpdateContext& ctx) override; // addBeforeStep() callbacks, one step, bench parts, contacts kept
    void renderUi() override;                              // the "Rigid bodies (Jolt)" panel: bodies, step time
    // A hash of every moving body's place, turn and speed (replay state checks).
    uint64_t stateHash() const override { return m_world ? m_world->stateHash() : 0; }

    // The physics world.
    RigidWorld& world() { return *m_world; }
    // False before init() (a module that starts earlier, such as ScriptModule in destruction_demo, may ask).
    bool hasWorld() const { return m_world != nullptr; }
    // The physics world, made now when init() has not run yet: a module that init()s first and needs it (ScriptModule in
    // a game with FEMFX, where this module waits for PhysicsModule) gets the same world init() then keeps.
    RigidWorld& ensureWorld(Application& app);
    // Every contact reported by the steps of this frame (cleared at the
    // start of the next). The one place contacts are taken from the world,
    // so several listeners (audio, particles, damage) can all read them;
    // don't call world().takeContacts() yourself when this module runs.
    const std::vector<RigidWorld::Contact>& frameContacts() const { return m_frameContacts; }
    bool paused = false; // true: fixedUpdate() leaves the world as it is

    // A deep start overlap the world found (RigidWorld::takeDeepOverlaps): two things placed or spawned inside each
    // other, by name, and when (the world's simulated seconds).
    struct Overlap {
        // The two and where.
        RigidWorld::DeepOverlap where;
        // bodyName of each.
        std::string a, b;
        // When it was found.
        double seconds = 0.0;
    };
    // The newest deep start overlaps (at most 64), oldest first: the editor marks them in the view.
    const std::vector<Overlap>& recentOverlaps() const { return m_overlaps; }
    // Names a body for an overlap's Problems line: the name, or "" when the body is not one the namer knows. The newest
    // namer is asked first. Returns a number for removeBodyNamer (a module that goes must take its namer away).
    uint32_t addBodyNamer(std::function<std::string(RigidWorld::BodyId)> namer);
    // Takes a namer away (the number addBodyNamer gave).
    void removeBodyNamer(uint32_t id);
    // What a body is called in those lines: a namer's name, else what it is made of and where it is.
    std::string bodyName(RigidWorld::BodyId body) const;
    // Runs on every fixed step just before the world steps: forces and
    // impulses given here act in this step (PhysicsBridgeModule: what FEMFX
    // pushed in its step, which with FEMFX in the build runs first).
    void addBeforeStep(std::function<void()> fn) { m_beforeStep.push_back(std::move(fn)); }

    // ---- IRagdollPhysics (khy/Ragdoll.h)
    RagdollHandle createRagdoll(const RagdollDesc& desc, const glm::vec3& initialVelocity) override; // the bodies and joints in the world (0: refused, logged)
    void destroyRagdoll(RagdollHandle handle) override;    // removes them
    bool ragdollBodyTransforms(RagdollHandle handle, std::vector<glm::mat4>& out) const override; // each body's world transform
    void pushRagdollBody(RagdollHandle handle, int body, const glm::vec3& deltaVelocity) override; // adds velocity to one body
    bool driveRagdoll(RagdollHandle handle, const RagdollDrive& drive) override; // passes the drive to the world's ragdoll
    bool ragdollFloorHeight(const glm::vec3& at, float& y) const override; // static ground under `at` (ray from 1.5 m above, 4 m down)
    int ragdollQuality() const override { return 1; }     // full Jolt ragdolls

    // ---- IPhysicsWorld (khy/PhysicsWorld.h)
    const char* physicsEngineName() const override { return "Jolt"; } // for stats and logs
    Stats physicsStats() const override;                   // body counts and step time
    Hit physicsRaycast(const glm::vec3& origin, const glm::vec3& direction, float maxDistance) const override; // nearest body hit
    size_t physicsBlast(const glm::vec3& center, float radius, float speed) override; // pushes dynamic bodies out from center; how many
    bool physicsImpulse(uint64_t body, const glm::vec3& point, const glm::vec3& impulse, float radius) override; // an impulse at a point of one body (radius unused)
    // Boxes of the moving bodies in [min, max] (statics left out).
    void physicsBoundsInBox(const glm::vec3& min, const glm::vec3& max, std::vector<std::pair<glm::vec3, glm::vec3>>& out) const override;

private:
    RigidWorld::Settings m_settings;                    // from the constructor, for ensureWorld()
    std::unique_ptr<RigidWorld> m_world;                // null before ensureWorld()
    std::vector<RigidWorld::Contact> m_frameContacts;   // frameContacts()
    std::vector<std::function<void()>> m_beforeStep;    // addBeforeStep()
    double m_msAvg = 0.0, m_msMax = 0.0;                // step time, ms: running average and slowly falling peak
    double m_waitAvg = 0.0; // the main thread waited for physics workers, ms per step (G823)
    Application* m_app = nullptr; // the benchmark report's parts (fixedUpdate)
    // The deep start overlaps after a step: named, kept, and warned about (the Problems list).
    void noteOverlaps();
    // recentOverlaps.
    std::vector<Overlap> m_overlaps;
    // addBodyNamer's namers, with their numbers.
    std::vector<std::pair<uint32_t, std::function<std::string(RigidWorld::BodyId)>>> m_namers;
    // The number the next namer gets.
    uint32_t m_nextNamer = 1;
    // Overlaps warned about one by one so far (then one line for the rest), and every one seen.
    size_t m_overlapsWarned = 0, m_overlapsSeen = 0;
};

} // namespace khy
