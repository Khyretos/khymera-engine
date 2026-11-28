#pragma once

#include "kke/Module.h"
#include "kke/RigidWorld.h"

#include <string>

struct lua_State;

namespace kke {
class RigidBreakables;
class ScriptModule;
} // namespace kke

namespace starter {

// Carrying broken pieces (docs/SPEC.md M4, docs/DECISIONS.md D-46). Lua gets a `carry` table:
//   carry.aim(from, dir, max)  -> the loose piece the ray meets, or nil:
//                                 {body, object, mass, material, size, pos}
//   carry.pickUp(body)          -> true when it is now carried
//   carry.held()                -> the carried piece (same table) or nil
//   carry.drop() / carry.throw(speed)
//   carry.inside(min, max)      -> loose pieces whose centre of mass is in the box (a list of tables)
//   carry.take(body)            -> mass, material: the piece is removed (it went in the skip)
//   carry.materialOf(body)      -> the material most of the piece is made of
//   carry.materialAt(body, pos) -> the material of the piece of that body nearest pos (standing parts too)
// The piece stays a physics body while carried: each frame its velocity pulls it to a point in front
// of the chest, so it still bumps walls and can't go through them. Only loose pieces of breakables
// count (not the parts still standing).
class CarryModule : public kke::Module {
public:
    const char* name() const override { return "Carry"; }
    // Runs on the GL tier too: moves bodies and models: no drawing of its own.
    bool drawsOnGlTier() const override { return true; }
    std::vector<kke::ModuleDependency> dependencies() const override;
    void init(kke::Application& app) override;
    void update(const kke::UpdateContext& ctx) override;

    float ahead = 0.75f;   // m in front of the chest
    float chestUp = 1.15f; // m above the feet
    float maxSpeed = 9.0f; // m/s the pull may reach
    float letGoAt = 2.5f;  // m: stuck further than this behind a wall -> dropped
    float lift = 0.0f;     // m over chestUp, set from Lua (carry.lift): skip.lua raises the piece over the skip's rim

private:
    struct Piece {
        kke::RigidWorld::BodyId body = kke::RigidWorld::kNoBody;
        uint32_t object = 0;
        float mass = 0.0f;
        float volume = 0.0f; // m^3 (job.lua weighs what is left of the hut by volume, as breakable.standing does)
        std::string material;
        glm::vec3 size{0.0f};
        glm::vec3 pos{0.0f};
    };
    kke::RigidBreakables* breakables();
    bool describe(kke::RigidWorld::BodyId body, Piece& out);
    void push(lua_State* L, const Piece& p);
    void registerLua();

    kke::Application* m_app = nullptr;
    kke::ScriptModule* m_scripts = nullptr;
    kke::RigidWorld* m_world = nullptr;
    kke::RigidWorld::BodyId m_held = kke::RigidWorld::kNoBody;
};

} // namespace starter
