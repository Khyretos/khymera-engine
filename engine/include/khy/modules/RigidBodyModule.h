#pragma once

#include "khy/Capabilities.h"
#include "khy/Module.h"
#include "khy/RigidWorld.h"

#include <functional>
#include <memory>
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
    explicit RigidBodyModule(const RigidWorld::Settings& settings = RigidWorld::Settings{});
    const char* name() const override { return "RigidBodies"; }
    bool drawsOnGlTier() const override { return true; } // draws nothing; cloth pairs on the CPU there
    std::vector<ModuleDependency> dependencies() const override;
    void init(Application& app) override;
    void frameStart(const UpdateContext& ctx) override;
    void fixedUpdate(const FixedUpdateContext& ctx) override;
    void renderUi() override;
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
    bool paused = false;
    // Runs on every fixed step just before the world steps: forces and
    // impulses given here act in this step (PhysicsBridgeModule: what FEMFX
    // pushed in its step, which with FEMFX in the build runs first).
    void addBeforeStep(std::function<void()> fn) { m_beforeStep.push_back(std::move(fn)); }

    // ---- IRagdollPhysics (khy/Ragdoll.h)
    RagdollHandle createRagdoll(const RagdollDesc& desc, const glm::vec3& initialVelocity) override;
    void destroyRagdoll(RagdollHandle handle) override;
    bool ragdollBodyTransforms(RagdollHandle handle, std::vector<glm::mat4>& out) const override;
    void pushRagdollBody(RagdollHandle handle, int body, const glm::vec3& deltaVelocity) override;
    bool driveRagdoll(RagdollHandle handle, const RagdollDrive& drive) override;
    bool ragdollFloorHeight(const glm::vec3& at, float& y) const override;
    int ragdollQuality() const override { return 1; }

    // ---- IPhysicsWorld (khy/PhysicsWorld.h)
    const char* physicsEngineName() const override { return "Jolt"; }
    Stats physicsStats() const override;
    Hit physicsRaycast(const glm::vec3& origin, const glm::vec3& direction, float maxDistance) const override;
    size_t physicsBlast(const glm::vec3& center, float radius, float speed) override;
    bool physicsImpulse(uint64_t body, const glm::vec3& point, const glm::vec3& impulse, float radius) override;
    void physicsBoundsInBox(const glm::vec3& min, const glm::vec3& max, std::vector<std::pair<glm::vec3, glm::vec3>>& out) const override;

private:
    RigidWorld::Settings m_settings;
    std::unique_ptr<RigidWorld> m_world;
    std::vector<RigidWorld::Contact> m_frameContacts;
    std::vector<std::function<void()>> m_beforeStep;
    double m_msAvg = 0.0, m_msMax = 0.0;
    double m_waitAvg = 0.0; // the main thread waited for physics workers, ms per step (G823)
    Application* m_app = nullptr; // the benchmark report's parts (fixedUpdate)
};

} // namespace khy
