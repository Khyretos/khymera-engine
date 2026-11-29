#pragma once
// The destruction demo's scenes and tools (demos/destruction_demo/README.md):
// walls of brick, concrete, wood and glass to throw a steel ball at, and a
// shooting range where bullets fly for real (kke::Projectiles), leave
// holes (decals that stay on the piece they hit), knock chips off, punch
// through thin things and dent steel plates (kke::Dents). Walls are
// kke::ScriptBreakables structures that carry their own weight.
#include "Arsenal.h"
#include "Demolition.h"
#include "Sledge.h"

#include "kke/WorldSigns.h"
#include "kke/AudioMixer.h"
#include "kke/Decals.h"
#include "kke/Dents.h"
#include "kke/Equipment.h"
#include "kke/Magazine.h"
#include "kke/Module.h"
#include "kke/Projectiles.h"
#include "kke/Random.h"
#include "kke/RigidWorld.h"
#include "kke/ShotTrails.h"
#include "kke/GunAim.h"
#include "kke/StuckRounds.h"
#include "kke/modules/ModelModule.h"

#include <glm/glm.hpp>

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <functional>
#include <vector>

namespace starter {
class PlayerModule;
}

namespace kke {
class AudioModule;
class DemoControlsModule;
class DynamicMeshRenderer;
class InputModule;
class ParticleEffects;
class ParticleLibrary;
class RigidBodyModule;
class ScriptBreakables;
class SphereImpostorRenderer;
} // namespace kke

namespace kke_destruct {

class DestructionDemoModule : public kke::Module {
public:
    DestructionDemoModule();
    ~DestructionDemoModule() override;
    const char* name() const override { return "DestructionDemo"; }
    bool drawsOnGlTier() const override { return true; } // meshes and spheres through the RHI
    std::vector<kke::ModuleDependency> dependencies() const override;
    void init(kke::Application& app) override;
    void update(const kke::UpdateContext& ctx) override;
    void fixedUpdate(const kke::FixedUpdateContext& ctx) override; // the crane's trolley (218-15)
    void render(const kke::RenderContext& ctx) override;
    void renderTranslucent(const kke::RenderContext& ctx) override;
    void renderShadow(const kke::ShadowRenderContext& ctx) override;
    void shutdown() override;
    void frameEnd() override; // the material range's signs follow the camera

    enum Scene { kWalls = 0, kRange = 1, kCrane = 2, kImplode = 3, kStreet = 4, kCar = 5, kBreach = 6, kSlab = 7, kMaterials = 8, kModes = 9, kSceneCount };
    // The scenes that are parts of the one open field (they only pick where you start).
    static bool fieldScene(int s) { return s == kWalls || s == kRange || s == kMaterials || s == kModes || s == kBreach; }
    enum Tool { kBall = 0, kPistol = 1, kRifle = 2, kJackhammer = 3, kFifty = 4, kGrenade = 5, kC4 = 6, kImpact = 7, kSledge = 8, kToolCount };

    void loadScene(int scene);
    void buildMaterialRange(const glm::vec3& origin);
    // The material at a hit by name ("brick", "aluminium"; "ground" for the yard): the shared library's id.
    std::string materialAt(kke::RigidWorld::BodyId body, const glm::vec3& point, uint32_t* object, uint32_t* chunk) const;
    static constexpr size_t kMaxBalls = 12;  // thrown balls kept
    static constexpr size_t kMaxMarks = 600; // holes, cracks, scorches kept

private:
    // What a piece is made of, for bullets, marks, chips and dust.
    struct Stuff {
        const char* name;
        kke::ProjectileMaterial shot;
        glm::vec3 chip;      // chip and dust colour (sRGB)
        float holeSize;      // m, a pistol's mark
        bool sparks;         // metal: sparks, no chips
        bool brittle;        // chips fly off
        uint32_t sound;      // kke::AudioMaterial id: what a hit on it sounds like
    };
    static const Stuff& stuff(const std::string& name);
    // The material at a hit: the piece of a breakable there, a plate, or the yard.
    const Stuff& stuffAt(kke::RigidWorld::BodyId body, const glm::vec3& point, uint32_t* object, uint32_t* chunk) const;

    void defineInput();
    void buildPanel();
    void clearScene();
    void fire();
    void sledgeHit(); // the sledgehammer's head lands: kke::RigidBreakables::crackHit
    void onHit(const kke::Projectiles::Hit& h);
    // Tools.cpp: the tools in the hands, the shots, the throws, the C4 and
    // the jackhammer, and what they look and sound like.
    void loadTools();
    void holdTools(const std::vector<glm::mat4>& bones, const glm::mat4& toWorld); // PlayerBody::beforeIk
    void closeHands(const kke::ModelData& rig, kke::Pose& pose, const glm::mat4& toWorld); // PlayerBody::afterIk: fingers round the breaker's grips
    void buildBreakerGrips();               // m_breakerGrip from the arsenal's fit and the squeeze
    void updateBreakerBody(float dt);       // the breaker's height on the ground and the lean over it, at human speed
    void placeHeld();                       // after the player's pose: the models where the hands are
    void updateTools(float dt);             // aiming, pending throws and detonations, casings, flashes
    bool cosmetic(kke::RigidWorld::BodyId b) const; // a chip or spent case (only for show)
    std::function<bool(kke::RigidWorld::BodyId, kke::RigidWorld::Motion)> solidOnly() const;
    // What the middle of the screen is made of: "Aiming at Brick: 1900 kg/m3. Crumbles ..." (task 220).
    std::string lookingAt() const;
    glm::vec3 aimPoint() const;             // what the crosshair is on (or 400 m out)
    glm::vec3 handPoint(int side) const;    // a palm, world (the camera when there's no body)
    glm::vec3 throwVelocity(const glm::vec3& from) const;
    bool c4Spot(glm::vec3& at, glm::vec3& normal) const; // where a charge would stick now
    void armCharges();                      // X: a beep, then the charges go off
    void ejectCase(float size);
    void flash(const glm::vec3& at, const glm::vec3& color, float intensity, float range, float seconds);
    void playSound(const kke::SoundHandle& s, const glm::vec3& at, float gain, float range, float pitch = 1.0f);
    // A sound event of the sound library (Kees's recordings, assets/sounds/sound_events.yaml);
    // the generated `fallback` only where this machine's library has no file for it (the cloud).
    void playEvent(std::string_view event, const kke::SoundHandle& fallback, const glm::vec3& at, float gain, float range, float pitch = 1.0f,
                   float intensity = 0.5f);
    void scorch(const glm::vec3& at, float size);
    void mark(const glm::vec3& at, const glm::vec3& normal, const std::string& texture, float size, kke::RigidWorld::BodyId body);
    bool gunTool() const { return m_tool == kPistol || m_tool == kRifle || m_tool == kFifty; }
    bool grenadeTool() const { return m_tool == kGrenade || m_tool == kImpact; }
    bool thrownTool() const { return m_tool == kBall || grenadeTool() || m_tool == kC4; }
    void hitscan(const glm::vec3& muzzle, const glm::vec3& dir, float speed, float mass); // the instant-hit option
    void updateFlyingC4(float dt);
    Arsenal::Item gunItem() const { return m_tool == kRifle ? Arsenal::Rifle : m_tool == kFifty ? Arsenal::Fifty : Arsenal::Pistol; }
    void spawnChips(const glm::vec3& at, const glm::vec3& normal, const glm::vec3& incoming, const glm::vec3& color, int count, float size);
    void addWall(const glm::vec3& centre, const glm::vec3& size, const char* material, float chunk, bool framed = false);
    void addPane(const glm::vec3& centre, const glm::vec3& size, uint8_t look, float chunk);
    void addPlate(const glm::vec3& centre, const glm::vec3& size, const char* material = "steel", float backing = 0.0f);
    // A stone pillar (a wide foot, a thin waist low down, a thick column on it) in exact pieces; with fracture modes
    // (kke/FractureModes.h) a hit high on the column breaks it at the waist.
    void addPillar(const glm::vec3& centre, bool modes);
    void addCrates(const glm::vec3& at, int count);
    void updateMarks();
    // A concrete frame building: floors of columns and slabs, brick walls
    // between the outside columns (from floor `wallsFrom` up). The feet
    // of its columns (world space, floor by floor) go to `columns`.
    void addBuilding(const glm::vec3& origin, int floors, int bays, float span, int wallsFrom, float wallChunk, bool steel = false);
    void addHouse(const glm::vec3& centre);
    void updateCrane(float dt);
    void moveTrolley(float dt);
    void detonate();
    void updateCharges(float dt);
    void addStreet(const glm::vec3& centre);
    void addSlab(const glm::vec3& centre, float side, float thick);
    void addShop(const glm::vec3& centre);
    void jackhammer(float dt);
    void streetWalk(float dt); // headless street runs: walk the breaker over the whole street
    glm::mat4 breakerPlace(const glm::vec3& feet, const glm::vec3& facing); // where the breaker stands, its tip on the ground
    void launchCar();
    void updateCar();
    // Wear on a piece (a bullet's energy, a hammer blow): past its toughness
    // it crumbles (kke_destruct::Wear) and the bits fly off the face, in dust.
    void wear(uint32_t object, uint32_t chunk, float energy, const glm::vec3& point, const glm::vec3& dir, const glm::vec3& normal);
    void dustFrom(const std::vector<Wear::Broke>& broke, const glm::vec3& normal);
    uint32_t crumbleChunk(uint32_t object, uint32_t chunk, float spread, const glm::vec3& push);
    void explode(const glm::vec3& at);
    void boomAt(const glm::vec3& at, const glm::vec3& normal, float power);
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
    std::unique_ptr<Wear> m_wear;            // what pieces have taken; their materials (panes, planks)
    std::unique_ptr<kke::Projectiles> m_shots;
    std::unique_ptr<kke::ParticleEffects> m_fx;
    std::unique_ptr<kke::ParticleLibrary> m_fxLib;
    // m_solid: the pieces still held (a street, standing walls); m_loose: the moving ones; m_rest: loose ones at rest (ScriptBreakables::meshLists).
    std::unique_ptr<kke::DynamicMeshRenderer> m_solid, m_loose, m_rest, m_glass, m_chipMesh, m_ballMesh, m_crateMesh, m_tracerMesh, m_crosshair, m_caseMesh, m_roundMesh;
    std::unique_ptr<kke::SphereImpostorRenderer> m_glowBalls; // bullets' heads, fuse and C4 lights, the throw's arc
    std::vector<uint32_t> m_objects;                          // every breakable in the scene
    kke::WorldSigns m_signs;                                  // the material range's signs (task 220)

    // The tools in the hands (Tools.cpp).
    kke::ModelModule* m_models = nullptr;
    kke::AudioModule* m_audio = nullptr;
    Arsenal m_arsenal;
    // The sledgehammer (Sledge.cpp): KD's shared two-handed swing in this demo's hands.
    Sledge m_sledge;
    float m_sledgeDt = 1.0f / 60.0f;
    bool sledgeOut() const;
    void sledgeSwing(bool overhead);
    void sledgeUpdate(float dt);
    void sledgeLand();
    kke::Equipment m_equip;                    // the body's palms
    bool m_equipBuilt = false;
    std::array<kke::Equippable, Arsenal::kCount> m_items{}; // how each is held (grips from the arsenal's fits)
    std::array<kke::ModelModule::InstanceId, Arsenal::kCount> m_held{}; // one instance of each, shown when held
    kke::ModelModule::InstanceId m_ghost = 0;  // where the next C4 charge would go
    std::vector<kke::ModelModule::InstanceId> m_grenadeModels, m_c4Models, m_bulletModels; // pools
    glm::mat4 m_rightItem{ 1.0f }, m_leftItem{ 1.0f }, m_breakerWorld{ 1.0f }; // world, this frame
    bool m_holding = false, m_holdingLeft = false;
    glm::vec3 m_palm[2]{ glm::vec3(0.0f), glm::vec3(0.0f) };
    float m_aimHold = 0.0f;        // s the gun stays up after a shot from the hip
    // The gun pointed at the crosshair, the hands with it (kke/GunAim.h, task
    // 188): weight 0..1 as the gun comes up; a shot waits for the barrel.
    float m_gunPoint = 0.0f;
    kke::ShotGate m_shotGate;
    bool m_gateOpen = false;       // fire() from the gate: the barrel is on the line
    kke::StuckRounds m_rounds;     // bullets left where they stopped
    float m_throwIn = -1.0f;       // s until the ball or grenade leaves the hand (< 0: none)
    float m_sledgeIn = -1.0f;      // s until the sledgehammer's head lands (< 0: no swing)
    float m_sledgePower = 1.0f;    // x the sledgehammer's blow
    int m_sledgeHits = 0;          // blows that landed on something breakable (headless checks)
    int m_throwTool = kBall;
    float m_detonateIn = -1.0f;    // s until the armed charges go off
    float m_breakerLift = 0.0f;    // m the breaker is off the ground now (a blow's rebound)
    // Task 132e: both hands on the breaker's grips, the way a person holds
    // one. The palms on top of the grips (kke::Equipment::handFor: the
    // wrist where the palm lands, not the wrist on the handle), the fingers
    // closed round them (kke::wrapFingers), the body leaning over when the
    // handles are lower or further than the arms reach, and nothing moving
    // faster than a person can (the lean, the breaker riding up a lump).
    kke::Equippable m_breakerGrip;         // grips[0] the left hand's, [1] the right's (breaker model space)
    float m_breakerAhead = 0.48f;          // m from the feet to the chisel
    float m_gripSqueezeMm = 2.0f;          // mm a palm presses into a grip (skin gives; 0 = just touching)
    float m_maxLean = 35.0f;               // degrees the body may bend over the breaker
    float m_lean = 0.0f, m_leanSpeed = 0.0f;         // degrees, degrees/s
    float m_gripClose = 0.0f;              // 0 open .. 1 closed round the grips
    float m_breakerGround = 0.0f, m_breakerGroundSpeed = 0.0f; // m, m/s: where the chisel stands, following the ground at human speed
    bool m_breakerGroundSet = false;
    float chiselGround(const glm::vec3& spot, float fallback); // task 189: the top of what is under the chisel's foot
    float m_chiselMiddleY = 0.0f, m_chiselSurfaceY = 0.0f;     // the last look under the foot: middle ray, highest of the ring
    int m_chiselSunkFrames = 0, m_chiselFrames = 0;           // KKE_DESTRUCT_DEBUG: frames the drawn tip was more than 5 mm under that surface
    glm::vec3 m_wristGoal[2]{ glm::vec3(0.0f), glm::vec3(0.0f) }; // world, this frame
    float m_gripGapMm[2] = { 0.0f, 0.0f }; // each palm's distance off its grip's surface (- = pressed in), measured after the IK
    float m_gripAlongMm[2] = { 0.0f, 0.0f }; // and along the grip from its middle
    int m_gripLogFrame = 0;
    bool m_hammering = false;
    float m_gameSpeed = 1.0f;      // slow motion: watch the bullets fly (Application::setTimeScale)
    struct Case {
        kke::RigidWorld::BodyId body = kke::RigidWorld::kNoBody;
        glm::vec3 half{ 0.005f };
        float age = 0.0f;
    };
    std::vector<Case> m_cases;     // spent cases on the ground
    kke::ShotTrails m_trails;      // the bullets' streaks
    int m_flashSlot = -1;          // a light slot of our own for muzzle flashes and blasts
    float m_flashLeft = 0.0f, m_flashTime = 0.0f, m_flashPeak = 0.0f;
    kke::SoundHandle m_sndPistol, m_sndRifle, m_sndFifty, m_sndBoom, m_sndBeep, m_sndArm, m_sndClick, m_sndThrow;
    std::array<kke::SoundHandle, 3> m_sndHammer;
    int m_hammerSound = 0;
    struct Glow {
        glm::vec3 at{ 0.0f };
        float radius = 0.01f;
        glm::vec3 color{ 1.0f };
        float glow = 1.0f;
    };
    std::vector<Glow> m_glows; // this frame's: bullets' heads, fuse and C4 lights, the throw's arc
    void spawnThrown(int tool);
    void drawGlows(const kke::RenderContext& ctx);
    int heldItem() const;      // the Arsenal::Item in the right hand now, -1 none

    // Steel plates that dent.
    struct Plate {
        kke::Dents dents;
        kke::RigidWorld::BodyId body = kke::RigidWorld::kNoBody;
        glm::mat4 transform{1.0f};
        std::unique_ptr<kke::DynamicMeshRenderer> mesh;
        uint64_t uploaded = 0;
        std::string material = "steel"; // a kke::MaterialLibrary material that dents (MaterialInfo::dent)
        glm::vec3 halfSize{ 0.0f };     // m, as made
        float behind = 0.0f;            // m its body reaches past the back face (catches a fast ball)
        size_t bodyTears = 0;           // dents.tears() its body was made with
    };
    std::vector<Plate> m_plates;
    // After a hit: if the plate tore (more triangles gone than `before`), sparks where it tore and a log line.
    void tornBy(Plate& p, size_t before, const char* by);
    // The plate's static body: a box, or once torn the plate without its holes (kke::Dents::solidParts).
    kke::RigidWorld::BodyId plateBody(const Plate& p, const glm::vec3& centre);
    // Plates that tore since their body was made get a new one with the hole open; at the start of update(), not
    // while contacts or bullets are being handled.
    void reshapeTornPlates();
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
        float speed = 0.0f; // the bullet's, m/s: real fracture cuts round where it hit
    };
    std::vector<Strike> m_strikes; // this step's bullet blows, dealt after the bullets fly
    struct PendingWear {
        uint32_t object = 0, chunk = 0;
        float energy = 0.0f;
        glm::vec3 point{0.0f}, dir{0.0f}, normal{0.0f};
    };
    std::vector<PendingWear> m_wears;                // this step's, dealt after the bullets fly
    struct Grenade {
        kke::RigidWorld::BodyId body = kke::RigidWorld::kNoBody;
        float fuse = 0.0f;
        float beep = 0.0f; // s to its next beep (faster as the fuse burns)
        bool impact = false; // goes off when it hits something (after a moment in the air)
        float age = 0.0f;
    };
    std::vector<Grenade> m_grenades;
    struct C4 {
        uint32_t object = 0, chunk = 0;      // stuck to a piece (0: to something that never moves)
        glm::vec3 local{0.0f}, localNormal{0.0f}, at{0.0f}, normal{0.0f};
    };
    std::vector<C4> m_c4;
    struct FlyingC4 {
        kke::RigidWorld::BodyId body = kke::RigidWorld::kNoBody;
        float age = 0.0f;
    };
    std::vector<FlyingC4> m_flyingC4; // thrown charges, stuck where they first touch
    std::vector<kke::ModelModule::InstanceId> m_c4FlyModels;
    bool m_hitscan = false;           // guns hit instantly along the aim (no flight, no drop, no ricochet)
    double m_shotMs = 0.0;            // the bullets' flight this frame (Projectiles::step), smoothed
    struct Ball {
        kke::RigidWorld::BodyId body = kke::RigidWorld::kNoBody;
        float age = 0.0f;
        float lastDust = -1.0f; // age at its last dust burst
        glm::vec3 velocity{0.0f}; // last frame's: how fast it came in when it hits something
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
    // Synty's tower crane (POLYGON_Construction SM_Bld_Crane_*, the wrecking ball from SK_Veh_Crane_01): drawn on the
    // crane's bodies every frame; without the pack the yellow boxes stay (showCraneModels).
    struct CraneLook {
        bool tried = false, have = false;
        kke::ModelModule::ModelId section = 0, top = 0, slide = 0, wire = 0, ball = 0;
        std::vector<kke::ModelModule::InstanceId> sections;
        kke::ModelModule::InstanceId topInst = 0, slideInst = 0, wireInst = 0, ballInst = 0;
    } m_craneLook;
    float m_craneJibDrop = 0.0f; // m from the mast's top up to where the trolley runs (Synty's jib; 0 with the boxes)
    void showCraneModels();
    void hideCraneModels();
    // In the cab, a third-person camera orbits the crane (the mouse turns it, the wheel brings it in and out);
    // the stick moves the ball the way the camera looks (craneCamera).
    void craneCamera(float dt);
    float m_craneCamYaw = 0.0f;     // degrees, round the crane
    float m_craneCamPitch = 22.0f;  // degrees above level
    float m_craneCamDist = 34.0f;   // m from what it looks at
    float m_craneBallSpeed = 4.0f;  // m/s the stick moves the trolley at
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
    float m_hammerRate = 8.0f;       // blows per second (the breaker lifts and drops: you see each blow)
    float m_hammerPower = 1.0f;      // x
    // The camera swings to your side while you hold the breaker (from
    // behind, your body hides it). KKE_DESTRUCT_SIDECAM=0/1 overrides.
    bool m_breakerSideView = true;
    bool m_breakerHandView = false; // a close look at the hands on the grips (KKE_DESTRUCT_HANDCAM=1)
    glm::vec3 m_streetCentre{0.0f, 0.0f, 4.2f};
    int m_walkSpot = 0;          // headless street runs: the spot being hammered
    float m_walkHold = 0.0f;     // s hammered there so far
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
    // The slab scene (task 218-14): the ground is one concrete block to break, a rain of explosions on it.
    bool m_chainOn = false;
    float m_chainRate = 4.0f;        // explosions a second
    float m_chainReach = 9.0f;       // m round the player
    float m_chainLeft = 0.0f;
    float m_slabTop = 1.3f;          // m, where the player stands on it
    size_t m_slabPieces = 0;
    float m_breachBlast = 3.0f;      // m, how far a C4's blast works the joints and throws things (0 = just the hole)
    float m_crumbleSpeed = 7.0f;     // m/s: loose pieces hitting faster break up (0 = never)
    // Loose single pieces kept at most (RigidBreakables::maxDebris; past it the
    // oldest at rest go). The jackhammer street keeps fewer: each blow crumbles
    // a lump into a dozen bits, and on soucouyant's 132b run up to 600 lay
    // awake in the holes under the chisel (task 132c).
    float m_debrisKept = 600.0f, m_streetDebrisKept = float(kke_destruct::kStreetDebris);
    float m_toughness = 1.0f;        // x how much wear a piece takes before it crumbles
    bool m_steelFrame = true;        // the crane's building: a steel frame (else concrete)
    // Real fracture (task 144, docs/BREAKABLES.md "Real fracture"): hits cut the
    // pieces round them with a pattern placed on the hit (RigidBreakables::
    // Options::fracture), and walls are cut exactly into flat-faced pieces
    // (StructureOptions::exact). KKE_DESTRUCT_FRACTURE=0/1 and KKE_DESTRUCT_EXACT=0/1
    // for before/after recordings.
    bool m_fractureOn = true;
    bool m_exactCut = true;
    float m_craterScale = 1.0f;      // x the crater a hit cuts
    float m_smallestPiece = 0.04f;   // m, the pieces at the hit
    void fractureOptions(kke::RigidBreakables::Options& o, kke::StructureOptions& so, bool blasts = true) const;
    int m_scene = kRange; // the open field, from its middle (Kees 2026-11-26: no five-panel first scene)
    int m_placedFor = -1; // the field part you were last placed in front of (loadScene)
    int m_tool = kBall;
    float m_ballSpeed = 22.0f;     // m/s
    float m_ballMass = 30.0f;      // kg
    float m_damage = 1.0f;         // x what a bullet does to a wall's joints
    float m_push = 1.0f;           // x the momentum a bullet hands over
    bool m_chipsOn = true;
    bool m_marksOn = true;
    float m_holeScale = 1.0f;      // x a bullet hole's size
    float m_cooldown = 0.0f;
    // Each gun's magazine (kke::Magazine, the same as the showcase's guns):
    // the rounds never run out here, but a magazine does: it reloads by
    // itself when empty, or with the second action (F, X on a controller).
    // Headless autofire runs skip it (their shot counts stay the same).
    std::array<kke::Magazine, 3> m_mags{ kke::Magazine(15, 1.2f), kke::Magazine(30, 1.8f), kke::Magazine(10, 2.6f) };
    kke::Magazine* gunMag(); // the gun in hand's, nullptr for other tools
    void reloadGun();
    void updateMags(float dt);
    size_t m_hits = 0;
    double m_ms = 0.0;
    // rebuildMeshes this frame (KKE_DESTRUCT_PROFILE): the pieces' triangles, sending them to the GPU, how many vertices.
    double m_piecesMs = 0.0, m_uploadMs = 0.0;
    size_t m_pieceVertices = 0;
    uint32_t m_soundSeed = 1;            // playEvent: which of an event's recordings
    unsigned m_listsSent = 0;            // ScriptBreakables::meshLists bits sent this frame
    // KKE_DESTRUCT_PROFILE: sums over the frames since the last line (averages, not one frame's luck).
    struct ProfileSums {
        double physics = 0.0, breakables = 0.0, meshes = 0.0, pieces = 0.0, upload = 0.0, demo = 0.0, worst = 0.0;
        int frames = 0, heldSent = 0, looseSent = 0, restSent = 0;
    } m_prof;
    std::vector<uint32_t> m_soupIndices; // 0, 1, 2, ...: the pieces' lists are triangle soups
    kke::Rng m_rng{ 7u };
};

} // namespace kke_destruct
