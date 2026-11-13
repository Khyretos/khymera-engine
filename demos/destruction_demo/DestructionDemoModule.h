#pragma once
// The destruction demo's scenes and tools (demos/destruction_demo/README.md):
// walls of brick, concrete, wood and glass to throw a steel ball at, and a
// shooting range where bullets fly for real (kke::Projectiles), leave
// holes (decals that stay on the piece they hit), knock chips off, punch
// through thin things and dent steel plates (kke::Dents). Walls are
// kke::ScriptBreakables structures that carry their own weight.
#include "Demolition.h"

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

namespace starter {
class PlayerModule;
}

namespace kke {
class DemoControlsModule;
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

    enum Scene { kWalls = 0, kRange = 1, kCrane = 2, kImplode = 3, kStreet = 4, kCar = 5, kBreach = 6, kSceneCount };
    enum Tool { kBall = 0, kPistol = 1, kRifle = 2, kJackhammer = 3, kFifty = 4, kGrenade = 5, kC4 = 6, kToolCount };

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
        float toughness;     // J per m^3 of a piece that crumble it (bullets, blows); 0 = never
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
    // A concrete frame building: floors of columns and slabs, brick walls
    // between the outside columns (from floor `wallsFrom` up). The feet
    // of its columns (world space, floor by floor) go to `columns`.
    void addBuilding(const glm::vec3& origin, int floors, int bays, float span, int wallsFrom, float wallChunk, bool steel = false);
    void addHouse(const glm::vec3& centre);
    void updateCrane(float dt);
    void detonate();
    void updateCharges(float dt);
    void addStreet(const glm::vec3& centre);
    void addShop(const glm::vec3& centre);
    void jackhammer(float dt);
    void launchCar();
    void updateCar();
    // Wear on a piece (a bullet's energy, a hammer blow): past its toughness
    // it crumbles (ScriptBreakables::crumble) and the bits fly off the face.
    void wear(uint32_t object, uint32_t chunk, float energy, const glm::vec3& point, const glm::vec3& dir, const glm::vec3& normal);
    uint32_t crumbleChunk(uint32_t object, uint32_t chunk, float spread, const glm::vec3& push);
    void throwGrenade();
    void explode(const glm::vec3& at);
    void placeC4();
    void breach();
    void dustAt(kke::RigidWorld::BodyId hitter, float& lastDust, float now, float size);
    size_t piecesApart() const; // bodies the walls have broken into, past the first
    void rebuildMeshes();

    kke::Application* m_app = nullptr;
    kke::RigidBodyModule* m_rigid = nullptr;
    kke::InputModule* m_input = nullptr;
    kke::DemoControlsModule* m_controls = nullptr; // the shared controls and their bar (may be missing in tests)
    starter::PlayerModule* m_player = nullptr;
    bool m_inCrane = false;                           // in the crane's cab: the sticks drive it
    bool grabClick(const char* action) const;
    bool pressed(const char* action) const;
    bool held(const char* action) const;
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
    struct Wear {
        uint32_t object = 0, chunk = 0;
        float energy = 0.0f;
        glm::vec3 point{0.0f}, dir{0.0f}, normal{0.0f};
    };
    std::vector<Wear> m_wears;                       // this step's, dealt after the bullets fly
    std::unordered_map<uint64_t, float> m_worn;      // (object << 32 | chunk) -> J taken so far
    struct Grenade {
        kke::RigidWorld::BodyId body = kke::RigidWorld::kNoBody;
        float fuse = 0.0f;
    };
    std::vector<Grenade> m_grenades;
    struct C4 {
        uint32_t object = 0, chunk = 0;      // stuck to a piece (0: to something that never moves)
        glm::vec3 local{0.0f}, localNormal{0.0f}, at{0.0f}, normal{0.0f};
    };
    std::vector<C4> m_c4;
    std::unique_ptr<kke::DynamicMeshRenderer> m_kitMesh; // grenades and charges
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

    // The crane: a mast, a boom that turns, a trolley along it and a
    // wrecking ball on a rope from the trolley (a kinematic body).
    struct Crane {
        kke::RigidWorld::BodyId trolley = kke::RigidWorld::kNoBody, ball = kke::RigidWorld::kNoBody;
        kke::RigidWorld::JointId rope = 0;
        glm::vec3 mast{0.0f};
        float height = 19.0f;    // m, the boom
        float yaw = 180.0f;      // degrees, 180 = the boom points along -x
        float reach = 9.0f;      // m, the trolley out along the boom
        float ropeLength = 11.0f;
        float lastDust = -1.0f;
    } m_crane;
    float m_craneBallMass = 2500.0f; // kg
    float m_craneTurn = 20.0f;       // degrees per second
    float m_craneBallRadius = 0.6f;
    // Charges on the columns, set off from the inside out so it falls in on itself.
    std::vector<kke_destruct::Charge> m_charges;
    kke_destruct::FrameBuilding m_frame; // the last frame building put up (its columns: where the charges go)
    glm::vec3 m_frameOrigin{ 0.0f };
    float m_sinceDetonate = -1.0f;   // s; < 0: not yet
    float m_chargePower = 1.0f;      // x
    float m_outerDelay = 0.15f;      // s after the core
    int m_chargedFloors = 2;
    float m_landingCrush = 0.005f; // the frame building's RigidBreakables::Options::landingCrush (0: lands whole)
    float m_time = 0.0f;
    float m_sceneTime = 0.0f;        // s since the scene was built
    // The jackhammer: held, it strikes where you look (within reach) a
    // few times a second, wearing down the joints there.
    float m_hammerClock = 0.0f;
    int m_hammerBlows = 0; // headless runs: where in the spiral round the hole
    float m_hammerRate = 15.0f;      // blows per second
    float m_hammerPower = 1.0f;      // x
    // The stunt car: a box body whose shell dents where it hits (kke::Dents).
    struct Car {
        kke::RigidWorld::BodyId body = kke::RigidWorld::kNoBody;
        kke::Dents shell;
        std::unique_ptr<kke::DynamicMeshRenderer> mesh;
        uint64_t uploaded = 0;
        glm::vec3 size{4.2f, 1.2f, 1.8f};
        glm::vec3 start{0.0f};
        bool launched = false;
        float lastDent = -1.0f;
    } m_car;
    std::vector<uint32_t> m_shattered; // panes the car has diced
    float m_carSpeed = 20.0f;        // m/s at launch (72 km/h)
    float m_carMass = 1300.0f;       // kg
    float m_carSoftness = 1.0f;      // x how deep it dents
    float m_fuse = 2.5f;             // s, a grenade's
    float m_grenadePower = 1.0f;     // x
    float m_breachSize = 1.2f;       // m, the C4 hole's width (1.35x as tall)
    float m_crumbleSpeed = 7.0f;     // m/s: loose pieces hitting faster break up (0 = never)
    float m_toughness = 1.0f;        // x how much wear a piece takes before it crumbles
    bool m_steelFrame = true;        // the crane's building: a steel frame (else concrete)
    int m_scene = kWalls;
    int m_tool = kBall;
    float m_ballSpeed = 22.0f;     // m/s
    float m_ballMass = 30.0f;      // kg
    float m_damage = 1.0f;         // x what a bullet does to a wall's joints
    float m_push = 1.0f;           // x the momentum a bullet hands over
    bool m_chipsOn = true;
    bool m_marksOn = true;
    float m_holeScale = 1.0f;      // x a bullet hole's size
    float m_cooldown = 0.0f;
    size_t m_hits = 0;
    double m_ms = 0.0;
    kke::Rng m_rng{ 7u };
};

} // namespace kke_destruct
