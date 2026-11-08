#pragma once
// The destruction demo's scenes and tools (games/destruction_demo/README.md):
// walls of brick, concrete, wood and glass to throw a steel ball at, and a
// shooting range where bullets fly for real (kke::Projectiles), leave
// holes (decals that stay on the piece they hit), knock chips off, punch
// through thin things and dent steel plates (kke::Dents). Walls are
// kke::ScriptBreakables structures that carry their own weight.
#include "kke/Decals.h"
#include "kke/Dents.h"
#include "kke/Module.h"
#include "kke/Projectiles.h"
#include "kke/Random.h"
#include "kke/RigidWorld.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace kke {
class DynamicMeshRenderer;
class InputModule;
class ParticleEffects;
class RigidBodyModule;
class ScriptBreakables;
} // namespace kke

namespace kke_destruct {

class DestructionDemoModule : public kke::Module {
public:
    DestructionDemoModule();
    ~DestructionDemoModule() override;
    const char* name() const override { return "DestructionDemo"; }
    std::vector<kke::ModuleDependency> dependencies() const override;
    void init(kke::Application& app) override;
    void update(const kke::UpdateContext& ctx) override;
    void render(const kke::RenderContext& ctx) override;
    void renderTranslucent(const kke::RenderContext& ctx) override;
    void renderShadow(const kke::ShadowRenderContext& ctx) override;
    void shutdown() override;

    enum Scene { kWalls = 0, kRange = 1, kSceneCount };
    enum Tool { kBall = 0, kPistol = 1, kRifle = 2, kToolCount };

    void loadScene(int scene);

private:
    // What a piece is made of, for bullets, marks, chips and dust.
    struct Stuff {
        const char* name;
        kke::ProjectileMaterial shot;
        glm::vec3 chip;      // chip and dust colour (sRGB)
        float holeSize;      // m, a pistol's mark
        bool sparks;         // metal: sparks, no chips
        bool brittle;        // chips fly off
    };
    static const Stuff& stuff(const std::string& name);
    // The material at a hit: the piece of a breakable there, a plate, or the yard.
    const Stuff& stuffAt(kke::RigidWorld::BodyId body, const glm::vec3& point, uint32_t* object, uint32_t* chunk) const;

    void defineInput();
    void buildPanel();
    void clearScene();
    void fire();
    void onHit(const kke::Projectiles::Hit& h);
    void spawnChips(const glm::vec3& at, const glm::vec3& normal, const glm::vec3& incoming, const glm::vec3& color, int count, float size);
    void addWall(const glm::vec3& centre, const glm::vec3& size, const char* material, float chunk, bool framed = false);
    void addPane(const glm::vec3& centre, const glm::vec3& size, uint8_t look, float chunk);
    void addPlate(const glm::vec3& centre, const glm::vec3& size);
    void addCrates(const glm::vec3& at, int count);
    void updateMarks();
    size_t piecesApart() const; // bodies the walls have broken into, past the first
    void rebuildMeshes();

    kke::Application* m_app = nullptr;
    kke::RigidBodyModule* m_rigid = nullptr;
    kke::InputModule* m_input = nullptr;
    std::unique_ptr<kke::ScriptBreakables> m_breakables;
    std::unique_ptr<kke::Projectiles> m_shots;
    std::unique_ptr<kke::ParticleEffects> m_fx;
    std::unique_ptr<kke::DynamicMeshRenderer> m_solid, m_glass, m_chipMesh, m_ballMesh, m_crateMesh, m_tracerMesh, m_crosshair;
    std::unordered_map<uint32_t, std::string> m_objectStuff; // breakables made of one material (panes, planks)
    std::vector<uint32_t> m_objects;                          // every breakable in the scene

    // Steel plates that dent.
    struct Plate {
        kke::Dents dents;
        kke::RigidWorld::BodyId body = kke::RigidWorld::kNoBody;
        glm::mat4 transform{1.0f};
        std::unique_ptr<kke::DynamicMeshRenderer> mesh;
        uint64_t uploaded = 0;
    };
    std::vector<Plate> m_plates;
    // Bullet holes that stay on the piece they hit.
    struct Mark {
        kke::DecalId decal = 0;
        uint32_t object = 0, chunk = 0;   // 0 = on something that never moves
        glm::vec3 local{0.0f}, localNormal{0.0f};
        glm::mat4 placedAt{1.0f};
        kke::Decal look;
    };
    std::vector<Mark> m_marks;
    struct Chip {
        kke::RigidWorld::BodyId body = kke::RigidWorld::kNoBody;
        glm::vec3 size{0.02f}, color{0.5f};
        float age = 0.0f;
    };
    std::vector<Chip> m_chips;
    struct Strike {
        uint32_t object = 0;
        glm::vec3 point{0.0f}, push{0.0f};
    };
    std::vector<Strike> m_strikes; // this step's bullet blows, dealt after the bullets fly
    struct Ball {
        kke::RigidWorld::BodyId body = kke::RigidWorld::kNoBody;
        float age = 0.0f;
        float lastDust = -1.0f; // age at its last dust burst
    };
    std::vector<Ball> m_balls;
    std::vector<kke::RigidWorld::BodyId> m_crates;
    struct Post {
        kke::RigidWorld::BodyId body = kke::RigidWorld::kNoBody;
        glm::vec3 half{0.0f};
    };
    std::vector<Post> m_statics; // the plates' stands

    int m_scene = kWalls;
    int m_tool = kBall;
    float m_ballSpeed = 22.0f;     // m/s
    float m_ballMass = 30.0f;      // kg
    float m_damage = 1.0f;         // x what a bullet does to a wall's joints
    float m_push = 1.0f;           // x the momentum a bullet hands over
    bool m_chipsOn = true;
    bool m_marksOn = true;
    float m_cooldown = 0.0f;
    size_t m_hits = 0;
    double m_ms = 0.0;
    kke::Rng m_rng{ 7u };
};

} // namespace kke_destruct
