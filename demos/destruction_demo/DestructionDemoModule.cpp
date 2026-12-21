#include "DestructionDemoModule.h"
#include "SimFrames.h"
#include "khy/Parse.h"
#include "PlayerModule.h"

#include "khy/Application.h"
#include "khy/FractureModes.h"
#include "khy/MaterialLibrary.h"
#include "khy/Mesh.h"
#include "khy/ParticleEffects.h"
#include "khy/ParticleLibrary.h"
#include "khy/Profiler.h"
#include "khy/RigidBreakables.h"
#include "khy/RigidFracture.h"
#include "khy/ScriptBreakables.h"
#include "khy/SphereImpostors.h"
#include "khy/DemoControls.h"
#include "khy/modules/DemoControlsModule.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/ModelModule.h"
#if KHY_ENABLE_FEMFX
#include "khy/modules/PhysicsModule.h"
#endif
#include "khy/modules/ScriptModule.h"
#include "khy/Log.h"
#include "khy/ModelAsset.h"
#include "khy/Window.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/UiModule.h"
#include "khy/net/ScriptSpawns.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <array>
#include <iterator>
#include <cmath>
#include <cctype>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <numeric>
#include <string>
#include <typeindex>
#include <utility>
#include <vector>

namespace khy_destruct {

namespace {

constexpr float kChipLife = 6.0f;   // s a chip lies before it goes
constexpr size_t kMaxChips = 250;

void appendSphere(std::vector<khy::Vertex>& v, std::vector<uint32_t>& idx, float r, const glm::vec3& color) {
    const int seg = 16, rings = 10;
    const uint32_t base = uint32_t(v.size());
    for (int j = 0; j <= rings; ++j)
        for (int i = 0; i <= seg; ++i) {
            const float th = 3.14159265f * float(j) / float(rings), ph = 6.2831853f * float(i) / float(seg);
            const glm::vec3 n(std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph));
            v.push_back(khy::Vertex{ n * r, color, n, glm::vec2(0.0f) });
        }
    for (int j = 0; j < rings; ++j)
        for (int i = 0; i < seg; ++i) {
            const uint32_t a = base + uint32_t(j * (seg + 1) + i), b = a + uint32_t(seg + 1);
            idx.insert(idx.end(), { a, a + 1, b, a + 1, b + 1, b });
        }
}

// What a wall's pieces look like, by material (sRGB).
glm::vec3 colorOf(const std::string& name) {
    // The shared materials' colours (khy/MaterialLibrary.h); the ground layers are this demo's own.
    if (const khy::MaterialInfo* m = khy::MaterialLibrary::shared().find(name)) return m->color;
    if (name == "asphalt") return { 0.17f, 0.17f, 0.18f };
    if (name == "gravel") return { 0.5f, 0.47f, 0.42f };
    if (name == "soil") return { 0.38f, 0.28f, 0.19f };
    return { 0.55f, 0.53f, 0.5f };
}

} // namespace

DestructionDemoModule::DestructionDemoModule() = default;
DestructionDemoModule::~DestructionDemoModule() = default;

std::vector<khy::ModuleDependency> DestructionDemoModule::dependencies() const {
    return { { std::type_index(typeid(khy::RigidBodyModule)), true, "walls, balls, chips and bullets live in its world" },
             { std::type_index(typeid(khy::InputModule)), true, "fire and tool actions" },
             { std::type_index(typeid(khy::DemoPanelModule)), false, "the scene and settings panel" },
             { std::type_index(typeid(khy::UiModule)), false, "the material range's signs" } };
}

const DestructionDemoModule::Stuff& DestructionDemoModule::stuff(const std::string& name) {
    using P = khy::Projectiles;
    using A = khy::AudioMaterialTable;
    static const Stuff table[] = {
        { "brick", P::brick(), { 0.62f, 0.32f, 0.24f }, 0.05f, false, true, A::Stone },
        { "concrete", P::concrete(), { 0.66f, 0.65f, 0.62f }, 0.045f, false, true, A::Stone },
        { "stone", P::concrete(), { 0.58f, 0.56f, 0.52f }, 0.045f, false, true, A::Stone },
        { "wood", P::wood(), { 0.62f, 0.45f, 0.28f }, 0.025f, false, false, A::Wood },
        { "glass", P::glass(), { 0.85f, 0.93f, 0.97f }, 0.06f, false, true, A::Glass },
        { "steel", P::steel(), { 0.4f, 0.4f, 0.42f }, 0.02f, true, false, A::Metal },
        { "ground", P::concrete(), { 0.45f, 0.42f, 0.38f }, 0.03f, false, true, A::Dirt },
        { "asphalt", P::concrete(), { 0.22f, 0.22f, 0.23f }, 0.04f, false, true, A::Stone },
        { "gravel", P::brick(), { 0.52f, 0.49f, 0.44f }, 0.04f, false, true, A::Stone },
        { "soil", P::wood(), { 0.4f, 0.3f, 0.2f }, 0.04f, false, true, A::Dirt },
        // The rest of the material range (task 220, khy/MaterialLibrary.h).
        { "aluminium", { 40000.0f, 20.0f, 0.4f, 0.1f }, { 0.75f, 0.77f, 0.8f }, 0.02f, true, false, A::Metal },
        { "car_glass", P::glass(), { 0.8f, 0.9f, 0.93f }, 0.05f, false, true, A::Glass },
        { "tempered_glass", P::glass(), { 0.82f, 0.92f, 0.95f }, 0.05f, false, true, A::Glass },
        { "ice", P::glass(), { 0.88f, 0.95f, 1.0f }, 0.05f, false, true, A::Glass },
        { "kevlar", { 200000.0f, 0.0f, 0.2f, 0.3f }, { 0.78f, 0.66f, 0.3f }, 0.015f, false, false, A::Plastic }, // soaks bullets up
        { "adamantium", { 1.0e9f, 10.0f, 0.6f, 0.05f }, { 0.45f, 0.48f, 0.52f }, 0.0f, true, false, A::Metal },
        // G780: cardboard had no row, so a hit on it took brick's (grit and grey dust); it is soft board, no sparks.
        { "cardboard", P::wood(), { 0.62f, 0.47f, 0.3f }, 0.012f, false, false, A::Wood },
    };
    for (const Stuff& s : table)
        if (name == s.name) return s;
    return table[0];
}

const DestructionDemoModule::Stuff& DestructionDemoModule::stuffAt(khy::RigidWorld::BodyId body, const glm::vec3& point, uint32_t* object, uint32_t* chunk) const {
    return stuff(materialAt(body, point, object, chunk));
}

std::string DestructionDemoModule::materialAt(khy::RigidWorld::BodyId body, const glm::vec3& point, uint32_t* object, uint32_t* chunk) const {
    if (object) *object = 0;
    if (chunk) *chunk = 0;
    for (const Plate& p : m_plates)
        if (p.body == body) return p.material;
    for (const Post& p : m_statics)
        if (p.body == body) return "steel";
    for (khy::RigidWorld::BodyId b : m_crates)
        if (b == body) return "wood";
    if (!m_breakables) return "ground";
    uint32_t id = 0, best = 0;
    if (!khy_destruct::pieceAt(m_breakables->rigid(), body, point, id, best)) return "ground";
    if (object) *object = id;
    if (chunk) *chunk = best;
    return m_wear->materialOf(id, best);
}

void DestructionDemoModule::init(khy::Application& app) {
    m_app = &app;
    m_rigid = app.getModule<khy::RigidBodyModule>();
    m_input = app.getModule<khy::InputModule>();
    m_player = app.getModule<starter::PlayerModule>();
    // The starter player, set up for tools: third person over the shoulder, aiming narrows the view, and in
    // first person the demo draws the tools itself.
    if (m_player) {
        m_player->aimZoom = true;
        m_player->hideBodyInFirstPerson = true;
        m_player->cameraRig().pitch = -8.0f;
    }
    for (khy::Magazine& mag : m_mags) mag.fill(mag.capacity); // the guns start loaded
    khy::RigidWorld& world = m_rigid->world();
    m_breakables = std::make_unique<khy::ScriptBreakables>(world);
    m_wear = std::make_unique<Wear>(*m_breakables);
    m_shots = std::make_unique<khy::Projectiles>(world);
    m_shots->hitsDebris = true; // loose bricks and lumps take bullets too
    m_shots->passes = [this](khy::RigidWorld::BodyId b) { return cosmetic(b); };
    // The editor's Inspector shows what a picked body is made of (task 220, "Made of"); a wall's pieces each have
    // their own, so it asks here.
    khy::MaterialLibrary::shared().setBodyLookup([this](uint32_t body) {
        const std::string m = materialAt(body, m_rigid->world().position(body), nullptr, nullptr);
        return m == "ground" ? std::string() : m;
    });
    m_shots->materialAt = [this](const khy::RigidWorld::RayHit& h) { return stuffAt(h.body, h.point, nullptr, nullptr).shot; };
    m_shots->onHit = [this](const khy::Projectiles::Hit& h) { onHit(h); };
#if KHY_ENABLE_FEMFX
    // G257: the material site's walls are FEMFX bodies, which this module's Jolt world never sees: a bullet that reaches one
    // stops in it (Projectiles::otherCast) and wears it away where it hit (onHit).
    m_shots->otherCast = [this](const glm::vec3& from, const glm::vec3& dir, float reach) {
        const auto* femfx = m_app->getModule<khy::PhysicsModule>();
        return femfx ? femfx->physicsRaycast(from, dir, reach) : khy::IPhysicsWorld::Hit{};
    };
#endif
    app.prepareDecals(); // now, not on the first bullet hole
    m_fx = std::make_unique<khy::ParticleEffects>(app);
    for (auto* m : { &m_solid, &m_loose, &m_rest, &m_glass, &m_chipMesh, &m_ballMesh, &m_crateMesh, &m_tracerMesh, &m_crosshair, &m_caseMesh, &m_roundMesh })
        *m = std::make_unique<khy::DynamicMeshRenderer>(app);
    {
        std::vector<khy::Vertex> v;
        std::vector<uint32_t> idx;
        appendSphere(v, idx, 1.0f, glm::vec3(0.3f, 0.3f, 0.33f));
        m_ballMesh->upload(v, idx);
    }
    defineInput();
    loadTools();
    if (const char* e = std::getenv("KHY_DESTRUCT_SCENE")) m_scene = std::clamp(khy::toInt(e), 0, int(kSceneCount) - 1);
    if (const char* e = std::getenv("KHY_DESTRUCT_TOOL")) m_tool = std::clamp(khy::toInt(e), 0, int(kToolCount) - 1);
    if (std::getenv("KHY_DESTRUCT_HITSCAN")) m_hitscan = khy::toInt(std::getenv("KHY_DESTRUCT_HITSCAN")) != 0;
    if (const char* e = std::getenv("KHY_DESTRUCT_FRACTURE")) {
        m_fractureOn = khy::toInt(e) != 0;
        m_exactCut = m_fractureOn; // "before": the old voxel cut too, unless KHY_DESTRUCT_EXACT says
    }
    if (const char* e = std::getenv("KHY_DESTRUCT_EXACT")) m_exactCut = khy::toInt(e) != 0;
    if (const char* e = std::getenv("KHY_DESTRUCT_CHAIN")) m_craneChainOn = khy::toInt(e) != 0; // 0: the old wire (144d before)
    if (const char* e = std::getenv("KHY_DESTRUCT_CRANE_BALL")) m_craneBallModel = khy::toInt(e) == 2 ? 1 : 0; // 2: the heavy ball (row 23)
    if (const char* e = std::getenv("KHY_DESTRUCT_DIGGER")) m_diggerOn = std::string(e) != "0"; // 0: no excavator on the street (row 24)
    if (const char* e = std::getenv("KHY_OPTION_DESTRUCT_WAKE_ZONES")) m_wakeOn = std::string(e) != "off"; // off: placed beam, door and wall don't bend (row 29c)
    if (const char* e = std::getenv("KHY_DESTRUCT_CRUSH")) m_landingCrush = std::clamp(static_cast<float>(khy::toDouble(e)), 0.0f, 0.05f); // 0: the old landing, whole
    loadScene(m_scene);
    buildPanel();
}

void DestructionDemoModule::shutdown() {
    khy::MaterialLibrary::shared().setBodyLookup({});
    m_signs.closePage(); // while the UI still runs
    clearScene();
    m_breakables.reset(); // before the physics world goes
}

void DestructionDemoModule::defineInput() {
    if (!m_input) return;
    // The controls every demo shares (khy/DemoControls.h): R2 / left click
    // uses the tool, X / F sets charges off, the d-pad or 1-8 picks a tool,
    // LB/RB or Tab the scene, R or a held Y rebuilds. Nothing here picks a
    // key of its own; the bar at the bottom says what each button does now.
    khy::InputMap& m = m_input->map(0);
    khy::demo_controls::define(m);
    m_controls = m_app->getModule<khy::DemoControlsModule>();
    if (!m_controls) return;
    khy::DemoControlsModule& c = *m_controls;
    c.relabel("fire", "Use the tool (throw, shoot, hammer, place)");
    c.relabel(khy::demo_controls::kUse, "Set the charges off / reload");
    c.relabel("interact", "Get in / out of the crane");
    c.items("Tool", { "Steel ball", "Pistol", "Rifle", "Jackhammer", ".50 rifle", "Grenade", "C4", "Impact grenade", "Sledgehammer" }, [this] { return m_tool; },
            [this](int t) { m_tool = t; });
    // One name for every scene, in the enum's order: a scene without a name showed the last one's ("Breach a house" on the slab).
    const char* const sceneNames[] = { "Field: ball walls", "Field: shooting range", "Wrecking ball crane", "Implosion", "Jackhammer street", "Stunt car", "Field: breach a house", "Concrete slab", "Field: materials", "Field: fracture modes" };
    static_assert(std::size(sceneNames) == kSceneCount, "every scene needs a name in the bottom bar");
    c.scenes(std::vector<std::string>(std::begin(sceneNames), std::end(sceneNames)), [this] { return m_scene; }, [this](int s) { loadScene(s); });
    auto tool = [this](int t) { return [this, t] { return m_tool == t && m_scene != kCar && !m_inCrane; }; };
    c.prompt("fire", "throw the ball", tool(kBall));
    c.prompt("fire", "shoot (one shot a press)", [this] { return gunTool() && m_scene != kCar && !m_inCrane; });
    c.prompt("fire", "hold: hammer the ground in front of you", [this] { return m_tool == kJackhammer && !m_digger.in; });
    c.prompt("aim", "swing it overhead (onto the ground or a slab)", tool(kSledge));
    c.prompt("fire", "throw the grenade", tool(kGrenade));
    c.prompt("fire", "swing the sledgehammer: the same spot cracks deeper each hit, then breaks out", tool(kSledge));
    c.prompt("fire", "throw the impact grenade (it goes off where it hits)", tool(kImpact));
    c.prompt("fire", "stick a charge on (close) or throw it: it sticks where it lands", [this] { return m_tool == kC4 && m_c4.size() + m_flyingC4.size() < 4 && m_scene != kCar && !m_inCrane; });
    c.prompt(khy::demo_controls::kUse, "set the charges off (detonator)", [this] { return !m_c4.empty() || (m_scene == kImplode && !m_inCrane); });
    c.prompt(khy::demo_controls::kUse, "reload", [this] { return gunTool() && m_c4.empty() && m_scene != kImplode && m_scene != kCar && !m_inCrane; });
    c.prompt("aim", "aim", [this] { return (gunTool() || m_tool == kBall) && m_scene != kCar && !m_inCrane; });
    c.prompt("aim", "aim: see where it lands", [this] { return (grenadeTool() || m_tool == kC4) && m_scene != kCar && !m_inCrane; });
    c.prompt("fire", "launch the car", [this] { return m_scene == kCar; });
    c.prompt("interact", "get in the crane", [this] { return m_scene == kCrane && !m_inCrane; });
    c.prompt("interact", "get in the excavator", [this] { return m_scene == kStreet && m_digger.bodyInst && !m_digger.in && m_player && glm::length(m_player->feet() - m_digger.pos) < 4.0f; });
    c.prompt("move", "drive (up/down), turn on the spot (left/right)", [this] { return m_digger.in; });
    c.prompt("fire", "hold: the breaker hammers what is under it", [this] { return m_digger.in; });
    c.prompt("aim", "hold: lift the arm", [this] { return m_digger.in; });
    c.prompt("interact", "get out of the excavator", [this] { return m_digger.in; });
    c.prompt("move", "move the ball (away from the camera, left, right)", [this] { return m_inCrane; });
    c.prompt("fire", "lower the ball", [this] { return m_inCrane; });
    c.prompt("aim", "raise the ball", [this] { return m_inCrane; });
    c.prompt("interact", "get out", [this] { return m_inCrane; });
    c.prompt(khy::demo_controls::kReset, "rebuild");
    c.note("The grenade beeps faster and faster, then goes off (fuse in the settings panel).", tool(kGrenade));
    c.note([this] {
        if (m_c4.empty()) return std::string("Close to a wall a green charge shows where it goes; further away you throw it and it sticks where it lands. Up to 4.");
        return std::to_string(m_c4.size()) + " of 4 charges on. Press the detonator button to set them all off.";
    }, tool(kC4));
    c.note("The breaker stands in front of you: walk onto what you want to break.", tool(kJackhammer));
    // The rounds in the gun, and when it's reloading (Kees 2026-11-15: "I don't know how to reload or shoot").
    c.note([this] {
        const khy::Magazine* mag = gunMag();
        if (!mag) return std::string();
        if (mag->reloading()) return std::string("Reloading...");
        return "Rounds " + std::to_string(mag->loaded) + " / " + std::to_string(mag->capacity) + (mag->empty() ? "  (empty: reloading)" : "");
    }, [this] { return gunTool() && m_scene != kCar && !m_inCrane; });
    c.note("Slow motion (settings panel) shows the bullets themselves.", [this] { return gunTool() && m_scene == kRange; });
}

// Whether `action` is on the left mouse button while the click that
// grabbed the mouse is still down (PlayerModule::grabClickHeld).
bool DestructionDemoModule::grabClick(const char* action) const {
    if (!m_player || !m_player->grabClickHeld() || !m_input) return false;
    const khy::InputMap& m = m_input->map(0);
    for (size_t i : m.bindingsFor(action)) {
        const khy::InputSource& src = m.bindings()[i].source;
        if (src.kind == khy::SourceKind::MouseButton && src.code == int(khy::MouseButton::Left)) return true;
    }
    return false;
}

bool DestructionDemoModule::pressed(const char* action) const {
    if (m_controls) {
        // The click that grabs the mouse is not a shot.
        if (grabClick(action)) return false;
        return m_controls->pressed(action);
    }
    return m_input && m_input->map(0).pressed(action);
}

bool DestructionDemoModule::held(const char* action) const {
    if (m_controls) {
        if (grabClick(action)) return false;
        return m_controls->held(action);
    }
    return m_input && m_input->map(0).held(action);
}

void DestructionDemoModule::clearScene() {
    m_signs.clear();
    if (!m_rigid) return;
    khy::RigidWorld& w = m_rigid->world();
    if (m_breakables) m_breakables->clear();
    if (m_wear) {
        m_wear->objectStuff.clear();
        m_wear->clear();
    }
    m_objects.clear();
    for (Chip& c : m_chips) w.remove(c.body);
    m_chips.clear();
    for (Ball& b : m_balls) w.remove(b.body);
    m_balls.clear();
    for (auto b : m_crates) w.remove(b);
    m_crates.clear();
    for (const Post& p : m_statics) w.remove(p.body);
    m_statics.clear();
    for (Plate& p : m_plates)
        if (p.body != khy::RigidWorld::kNoBody) w.remove(p.body);
    m_plates.clear();
    for (Mark& k : m_marks) m_app->removeDecal(k.decal);
    m_marks.clear();
    if (m_shots) m_shots->clear();
    m_hits = 0;
    clearCraneChain();
    if (m_crane.rope) w.removeJoint(m_crane.rope);
    if (m_crane.ball != khy::RigidWorld::kNoBody) w.remove(m_crane.ball);
    if (m_crane.trolley != khy::RigidWorld::kNoBody) w.remove(m_crane.trolley);
    m_crane.rope = 0;
    m_crane.ball = m_crane.trolley = khy::RigidWorld::kNoBody;
    hideCraneModels();
    removeDigger();
    removeWakeThings();
    m_charges.clear();
    m_frame = {};
    m_sinceDetonate = -1.0f;
    m_sceneTime = 0.0f;
    if (m_car.body != khy::RigidWorld::kNoBody) w.remove(m_car.body);
    m_car.body = khy::RigidWorld::kNoBody;
    m_car.launched = false;
    m_shattered.clear();
    for (const Grenade& g : m_grenades) w.remove(g.body);
    m_grenades.clear();
    m_c4.clear();
    for (const FlyingC4& f : m_flyingC4) w.remove(f.body);
    m_flyingC4.clear();
    m_detonateIn = -1.0f;
    m_throwIn = -1.0f;
    m_sledgeIn = -1.0f;
    m_wears.clear();
    for (const Case& c : m_cases) w.remove(c.body);
    m_cases.clear();
    m_trails.clear();
    m_rounds.clear();
    m_shotGate.cancel();
    if (m_fx) m_fx->clear();
}

void DestructionDemoModule::fractureOptions(khy::RigidBreakables::Options& o, khy::StructureOptions& so, bool blasts) const {
    o.fracture.enabled = m_fractureOn;
    o.fracture.blasts = blasts;
    o.fracture.reachScale = m_craterScale;
    o.fracture.smallest = m_smallestPiece;
    o.fracture.dust = std::min(0.018f, m_smallestPiece * 0.45f);
    so.exact = m_exactCut;
}

void DestructionDemoModule::addBuilding(const glm::vec3& origin, int floors, int bays, float span, int wallsFrom, float wallChunk, bool steel) {
    // The frame (Demolition.cpp, shared with tests/test_demolition.cpp): concrete
    // columns and slabs, brick between the outside columns; steel: the columns
    // are steel (they never break) with girders under each slab, so hit it and
    // the brick and the concrete crumble off the frame, which stands.
    m_frame = khy_destruct::frameBuilding(floors, bays, span, wallsFrom, wallChunk, steel);
    m_frame.options.landingCrush = m_landingCrush;
    // The implosion's charges cut their own way (sever, pulverize): blasts don't cut it.
    fractureOptions(m_frame.options, m_frame.structureOptions, m_scene != kImplode);
    // Frame buildings keep voxel pieces: once hit, exact Voronoi pieces kept
    // the weight solver from settling (192 iterations a step for seconds in
    // the crane scene, cloud). Hits still cut them where they land.
    m_frame.structureOptions.exact = false;
    m_frameOrigin = origin;
    khy::RigidFracture fr = khy::makeStructure(m_frame.parts, m_frame.materials, m_frame.structureOptions);
    std::vector<glm::vec3> colors;
    colors.reserve(fr.chunks.size());
    for (const auto& c : fr.chunks) colors.push_back(colorOf(fr.materials[c.material].name));
    const size_t chunks = fr.chunks.size(), bonds = fr.bonds.size();
    const uint32_t id = m_breakables->makeStructure(std::move(fr), origin, m_frame.options, std::move(colors), "demo");
    std::printf("[destruct] building: %zu parts, %zu pieces, %zu bonds%s\n", m_frame.parts.size(), chunks, bonds, id ? "" : " (refused)");
    if (id) m_objects.push_back(id);
}

// The material range (task 220): a sample of every material in the engine's shared library, side by side in front of
// the player, each with a sign saying what it is, what it weighs and how it breaks, and broken into pieces of its own
// size. Steel bends rather than breaks and adamantium never breaks: they stand as the hard references.
void DestructionDemoModule::buildMaterialRange(const glm::vec3& origin) {
    const std::vector<std::string> names = khy::MaterialLibrary::shared().names();
    const float gap = 2.6f;
    const float x0 = -0.5f * gap * float(names.size() - 1);
    for (size_t i = 0; i < names.size(); ++i) {
        const khy::MaterialInfo& m = *khy::MaterialLibrary::shared().find(names[i]);
        const bool sheet = m.id.find("glass") != std::string::npos || m.id == "kevlar" || m.id == "aluminium";
        const glm::vec3 at = origin + glm::vec3(x0 + gap * float(i), 0.0f, 0.0f);
        glm::vec3 size(1.6f, 2.0f, sheet ? 0.06f : 0.2f);
        float signAt = size.y + 0.35f;
        if (m.dent > 0.0f) {
            // What bends (steel, aluminium, Kevlar) is a plate just off the ground that dents where it is hit and stays dented.
            size.z = m.id == "steel" ? 0.03f : 0.02f;
            addPlate(at + glm::vec3(0.0f, size.y * 0.5f + 0.05f, 0.0f), size, m.id.c_str(), /*backing=*/0.4f);
            signAt += 0.05f;
        } else if (m.breaks == khy::BreakStyle::Crack) {
            // Laminated glass hangs in a steel frame: its pieces hang on the film where they broke, in the frame.
            addWall(at, size, m.id.c_str(), m.piece, /*framed=*/true);
            signAt += 0.16f;
        } else {
            addWall(at, size, m.id.c_str(), m.piece);
        }
        char weight[48];
        std::snprintf(weight, sizeof(weight), "%.0f kg/m3. ", double(m.density));
        std::string about = m.about;
        if (!about.empty()) about[0] = char(std::toupper(static_cast<unsigned char>(about[0])));
        m_signs.add({ at + glm::vec3(0.0f, signAt, 0.0f), m.label, weight + about + ".", 16.0f });
    }
}

void DestructionDemoModule::addPillar(const glm::vec3& centre, bool modes) {
    std::vector<khy::RigidFracture::Material> mats(1);
    khy::structureMaterial("stone", mats[0]);
    // A hard stone (twenty times stone's hit strength): the ball only chips a block, so what gives is where the
    // object as a whole is weak, if it knows (modes), and nothing much if it doesn't.
    mats[0].strength *= 20.0f;
    std::vector<khy::StructurePart> parts(3);
    parts[0].centre = glm::vec3(0.0f, 0.2f, 0.0f); // the foot
    parts[0].size = glm::vec3(1.0f, 0.4f, 1.0f);
    parts[1].centre = glm::vec3(0.0f, 0.65f, 0.0f); // the waist, low down
    parts[1].size = glm::vec3(0.3f, 0.5f, 0.3f);
    parts[2].centre = glm::vec3(0.0f, 1.6f, 0.0f); // the column on it
    parts[2].size = glm::vec3(0.8f, 1.4f, 0.8f);
    for (size_t i = 0; i < parts.size(); ++i) {
        parts[i].chunk = 0.16f;
        parts[i].seed = uint32_t(7 + i); // both pillars cut the same
    }
    khy::RigidBreakables::Options o;
    o.structural = true;
    o.breakThrough = 0.5f;
    o.armAfterSeconds = 0.5f;
    o.anchorBottom = 0.05f;
    khy::StructureOptions so;
    so.maxPiecesPerPart = 160;
    fractureOptions(o, so);
    so.exact = true;
    o.fracture.enabled = false; // both break along the pieces they have: the difference is only which bonds a hit wears
    khy::RigidFracture f = khy::makeStructure(parts, mats, so);
    if (modes) {
        khy::Stopwatch sw;
        khy::computeFractureModes(f);
        std::printf("[destruct] fracture modes: %zu for %zu pieces in %.0f ms\n", f.modes.size(), f.chunks.size(), sw.ms());
    }
    std::vector<glm::vec3> colors;
    colors.reserve(f.chunks.size());
    for (const auto& c : f.chunks) colors.push_back(colorOf(f.materials[c.material].name));
    if (const uint32_t id = m_breakables->makeStructure(std::move(f), centre, o, std::move(colors), "demo")) m_objects.push_back(id);
    m_signs.add({ centre + glm::vec3(0.0f, 2.75f, 0.0f), modes ? "Fracture modes" : "Breaks where hit",
                  modes ? "Knows how it breaks (Sellan et al. 2023): gives at its waist." : "Breaks where the ball lands.", 16.0f });
}

void DestructionDemoModule::frameEnd() {
    if (auto* ui = m_app ? m_app->getModule<khy::UiModule>() : nullptr) m_signs.show(*ui, m_app->camera());
}

void DestructionDemoModule::addWall(const glm::vec3& centre, const glm::vec3& size, const char* material, float chunk, bool framed) {
    std::vector<khy::StructurePart> parts;
    std::vector<khy::RigidFracture::Material> mats(1);
    khy::structureMaterial(material, mats[0]);
    khy::StructurePart wall;
    wall.centre = glm::vec3(0.0f, size.y * 0.5f, 0.0f);
    wall.size = size;
    wall.chunk = chunk;
    wall.seed = uint32_t(std::abs(centre.x * 7.0f + centre.z * 13.0f)) + 1u;
    parts.push_back(wall);
    khy::RigidBreakables::Options o;
    o.structural = true;
    o.breakThrough = 0.5f; // a ball, a car or a wrecking ball that breaks it goes on through
    o.armAfterSeconds = 0.5f;
    o.anchorBottom = 0.05f; // it stands on the ground
    if (framed) {
        // A steel frame round it, built into the ground; the wall hangs in it.
        mats.emplace_back();
        khy::structureMaterial("steel", mats[1]);
        const float t = 0.16f;
        for (float sx : { -1.0f, 1.0f }) {
            khy::StructurePart post;
            post.centre = glm::vec3(sx * (size.x + t) * 0.5f, size.y * 0.5f, 0.0f);
            post.size = glm::vec3(t, size.y, std::max(size.z, t));
            post.material = 1;
            post.anchor = true;
            parts.push_back(post);
        }
        khy::StructurePart beam;
        beam.centre = glm::vec3(0.0f, size.y + t * 0.5f, 0.0f);
        beam.size = glm::vec3(size.x + 2.0f * t, t, std::max(size.z, t));
        beam.material = 1;
        parts.push_back(beam);
        o.anchorBottom = -1.0f;
    }
    khy::StructureOptions so;
    so.maxPiecesPerPart = 160;
    fractureOptions(o, so);
    khy::RigidFracture f = khy::makeStructure(parts, mats, so);
    std::vector<glm::vec3> colors;
    colors.reserve(f.chunks.size());
    for (const auto& c : f.chunks) colors.push_back(colorOf(f.materials[c.material].name));
    if (const uint32_t id = m_breakables->makeStructure(std::move(f), centre, o, std::move(colors), "demo")) m_objects.push_back(id);
}

void DestructionDemoModule::addPane(const glm::vec3& centre, const glm::vec3& size, uint8_t look, float chunk) {
    khy::script_net::RigidBoxSpawn d;
    d.size = size;
    d.position = centre;
    d.look = look; // 1 glass, 2 wood (ScriptBreakables' looks)
    d.pattern = look == 1 ? 2 : look == 2 ? 3 : 0;
    d.chunk = chunk;
    d.armSeconds = 0.5f;
    d.strength = look == 1 ? 120.0f : 400.0f;
    d.seed = uint32_t(std::abs(centre.x * 5.0f)) + 3u;
    const uint32_t id = m_breakables->make(d, "demo", /*standing=*/true);
    if (!id) return;
    m_wear->objectStuff[id] = look == 1 ? "glass" : look == 2 ? "wood" : "stone";
    m_objects.push_back(id);
}

void DestructionDemoModule::addPlate(const glm::vec3& centre, const glm::vec3& size, const char* material, float backing) {
    Plate p;
    p.material = material;
    // Squares about 2.5 cm wide: a bullet's dent (3 to 5 cm across) bends several of them, and a tear is that ragged.
    p.dents = khy::Dents::box(size, std::clamp(int(std::max({ size.x, size.y, size.z }) / 0.025f), 40, 96));
    const khy::MaterialInfo* m = khy::MaterialLibrary::shared().find(p.material);
    p.dents.maxDepth = m && m->dent > 0.0f ? m->dent : 0.06f; // how deep it bends in at most (steel 6 cm)
    p.dents.tearStretch = m ? m->stretch : 0.0f;                // tears once stretched this far (steel 1.0, aluminium 0.7)
    // A fold bends the plate, it doesn't tear its whole lower half off (row 220 cardboard). KHY_FOLD_CAP=0: before.
    static const bool foldCap = [] {
        const char* v = std::getenv("KHY_FOLD_CAP");
        return !(v && v[0] == '0');
    }();
    p.dents.foldStretchShare = foldCap ? 0.9f : 0.0f;
    p.transform = glm::translate(glm::mat4(1.0f), centre);
    p.halfSize = size * 0.5f;
    // A thrown ball (22 m/s: 37 cm a step) would pass through a 3 cm plate between two steps; its body is `backing`
    // deep, all of it behind the plate, so the front where the ball hits is where the plate shows.
    p.behind = std::max(0.0f, backing - size.z);
    p.body = plateBody(p, centre);
    p.mesh = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
    // Its stand: a post under it.
    khy::RigidWorld::BodyDesc s;
    s.shape = khy::RigidWorld::Shape::Box;
    s.motion = khy::RigidWorld::Motion::Static;
    s.halfExtents = glm::vec3(0.04f, (centre.y - size.y * 0.5f) * 0.5f, 0.04f);
    s.position = glm::vec3(centre.x, s.halfExtents.y, centre.z);
    m_statics.push_back({ m_rigid->world().add(s), s.halfExtents });
    m_plates.push_back(std::move(p));
}

khy::RigidWorld::BodyId DestructionDemoModule::plateBody(const Plate& p, const glm::vec3& centre) {
    khy::RigidWorld::BodyDesc d;
    d.motion = khy::RigidWorld::Motion::Static;
    d.position = centre;
    if (p.dents.tears().empty() && !p.bent) {
        d.shape = khy::RigidWorld::Shape::Box;
        d.halfExtents = glm::vec3(p.halfSize.x, p.halfSize.y, p.halfSize.z + 0.5f * p.behind);
        d.position.z -= 0.5f * p.behind;
        return m_rigid->world().add(d);
    }
    // Torn: the plate without its holes (khy::Dents::solidParts), so a ball or a bullet goes through where it tore. Folded
    // (G780): each row of it where the fold took it, so the next ball meets the board where it is drawn.
    d.shape = khy::RigidWorld::Shape::Compound;
    d.parts = p.dents.solidParts(0.1f, p.behind, p.bent);
    d.hullRadius = 0.002f;
    if (d.parts.empty()) return khy::RigidWorld::kNoBody; // torn all over: nothing left to hit
    return m_rigid->world().add(d);
}

void DestructionDemoModule::reshapeTornPlates() {
    for (Plate& p : m_plates) {
        if (p.bodyTears == p.dents.tears().size() && p.bodyBend == p.bendVersion) continue;
        p.bodyTears = p.dents.tears().size();
        p.bodyBend = p.bendVersion;
        if (p.body != khy::RigidWorld::kNoBody) m_rigid->world().remove(p.body);
        p.body = plateBody(p, glm::vec3(p.transform[3]));
        std::printf("[destruct] the %s plate's collision now follows its holes and folds (%zu parts)\n", p.material.c_str(),
                    p.dents.solidParts(0.1f, p.behind, p.bent).size());
    }
}

void DestructionDemoModule::tornBy(Plate& p, size_t before, const char* by) {
    if (p.dents.tornTriangles() <= before) return;
    khy::ParticleLibrary::Spot spot;
    spot.position = glm::vec3(p.transform * glm::vec4(p.dents.lastTear(), 1.0f));
    spot.normal = glm::vec3(0.0f, 0.0f, 1.0f); // the plates face the range
    spot.scale = 1.2f;
    // What tears throws its own (MaterialInfo::particles: sparks off steel and aluminium); a material without one, as
    // cardboard, a dull puff (G780: every cardboard hit threw orange sparks).
    const khy::MaterialInfo* m = khy::MaterialLibrary::shared().find(p.material);
    m_fxLib->play(m && !m->particles.empty() ? m->particles.c_str() : "dust", spot);
    std::printf("[destruct] %s tears the %s plate open at %.2f %.2f %.2f (%zu triangles torn so far)\n", by, p.material.c_str(),
                double(spot.position.x), double(spot.position.y), double(spot.position.z), p.dents.tornTriangles());
}

void DestructionDemoModule::addCrates(const glm::vec3& at, int count) {
    for (int i = 0; i < count; ++i) {
        khy::RigidWorld::BodyDesc d;
        d.shape = khy::RigidWorld::Shape::Box;
        d.halfExtents = glm::vec3(0.25f);
        d.density = 300.0f;
        d.position = at + glm::vec3(float(i % 3) * 0.55f, 0.25f + float(i / 3) * 0.52f, 0.0f);
        m_crates.push_back(m_rigid->world().add(d));
    }
}

void DestructionDemoModule::loadScene(int scene) {
    clearScene();
    // A rebuild (or another scene) starts on foot, out of the crane's cab.
    if (m_inCrane) {
        m_inCrane = false;
        if (m_player) m_player->setControlsTaken(false);
    }
    m_scene = std::clamp(scene, 0, int(kSceneCount) - 1);
    // Everything stands in front of where the player starts (0, 0, 6), looking down -z.
    if (fieldScene(m_scene)) {
        // One open field (Kees 2026-11-26 21:00: "one giant field where people can just run around instead of
        // switching scenes"): the ball walls, the shooting range, every material, the fracture-mode pillars and the
        // house to breach all stand on the yard at once. The scene picked only says where you start.
        // The shooting range where it always was, in front of the start (KHY_DESTRUCT_AUTOFIRE aims at it):
        // brick, concrete, planks, glass and a steel plate 7 m ahead, a thin plate and crates behind them.
        addWall(glm::vec3(-5.0f, 0.0f, -1.0f), glm::vec3(2.0f, 2.0f, 0.24f), "brick", 0.14f);
        addWall(glm::vec3(-2.5f, 0.0f, -1.0f), glm::vec3(1.6f, 1.6f, 0.3f), "concrete", 0.18f);
        addPane(glm::vec3(0.0f, 1.0f, -1.0f), glm::vec3(1.6f, 2.0f, 0.05f), 2, 0.25f);
        addPane(glm::vec3(2.2f, 1.2f, -1.0f), glm::vec3(1.4f, 1.4f, 0.01f), 1, 0.35f);
        addPlate(glm::vec3(4.2f, 1.3f, -1.0f), glm::vec3(0.8f, 0.8f, 0.012f));
        addPlate(glm::vec3(5.6f, 1.0f, -4.0f), glm::vec3(0.5f, 0.5f, 0.006f));
        addCrates(glm::vec3(-1.5f, 0.0f, -4.5f), 6);
        // The ball walls 26 m to the left: brick, concrete, brick in a steel frame, planks and glass.
        const glm::vec3 walls(-26.0f, 0.0f, -6.0f);
        addWall(walls + glm::vec3(-7.5f, 0.0f, 0.0f), glm::vec3(2.4f, 2.4f, 0.24f), "brick", 0.22f);
        addWall(walls + glm::vec3(-3.8f, 0.0f, 0.0f), glm::vec3(2.4f, 2.4f, 0.2f), "concrete", 0.3f);
        addWall(walls, glm::vec3(2.4f, 2.4f, 0.24f), "brick", 0.22f, true);
        addPane(walls + glm::vec3(3.8f, 1.2f, 0.0f), glm::vec3(2.4f, 2.4f, 0.08f), 2, 0.3f);
        addPane(walls + glm::vec3(7.5f, 1.2f, 0.0f), glm::vec3(2.0f, 2.0f, 0.02f), 1, 0.4f);
        // Every material, a row with signs 22 m ahead.
        buildMaterialRange(glm::vec3(0.0f, 0.0f, -22.0f));
        // The two fracture-mode pillars 24 m to the right.
        addPillar(glm::vec3(22.4f, 0.0f, -5.0f), false);
        addPillar(glm::vec3(25.6f, 0.0f, -5.0f), true);
        // The brick house to breach with C4, ahead and to the right.
        addHouse(glm::vec3(26.0f, 0.0f, -22.0f));
        addCrates(glm::vec3(25.5f, 0.0f, -22.5f), 3);
        // Where you start: in front of the part the scene names, looking down -z.
        const glm::vec3 start = m_scene == kWalls ? glm::vec3(-26.0f, 0.0f, 0.0f) : m_scene == kMaterials ? glm::vec3(0.0f, 0.0f, -16.0f)
                              : m_scene == kModes ? glm::vec3(24.0f, 0.0f, 1.0f) : m_scene == kBreach ? glm::vec3(26.0f, 0.0f, -16.0f)
                                                                                 : glm::vec3(0.0f, 0.0f, 6.0f);
        // Only when you pick a part: a rebuild (R, regenerate) leaves you where you are on the field.
        if (m_player && m_placedFor != m_scene) m_player->teleport(start);
        m_placedFor = m_scene;
        if (m_scene == kWalls) m_tool = kBall;
        else if (m_scene == kBreach) m_tool = kC4;
        else if (m_scene == kRange && m_tool == kBall) m_tool = kPistol;
    } else if (m_scene == kCrane) {
        // A three-floor frame building 20 m ahead, a tower crane beside it
        // with a wrecking ball on its rope.
        addBuilding(glm::vec3(0.0f, 0.0f, -16.0f), 3, 2, 3.5f, 0, 0.9f, m_steelFrame);
        khy::RigidWorld& w = m_rigid->world();
        // Half a bay (1.75 m) toward the front: the ball hangs before the
        // middle of a brick panel, not before the steel column between two
        // (it hit the column, which only bends, and only chipped the
        // brick beside it; task 144c).
        // KHY_DESTRUCT_CRANE_SHIFT=m moves it along the wall for headless clips (0: square on the middle steel
        // column, to film it bend, task 27).
        const float shift = std::getenv("KHY_DESTRUCT_CRANE_SHIFT") ? float(khy::toDouble(std::getenv("KHY_DESTRUCT_CRANE_SHIFT"))) : 1.75f;
        m_crane.mast = glm::vec3(10.0f, 0.0f, -16.0f + shift);
        m_crane.yaw = 180.0f;
        m_crane.reach = 5.0f; // the ball hangs beside the building: run the trolley out to swing it in
        m_crane.ropeLength = 11.0f;
        m_crane.ropeJib = 0.0f; // let out again for Synty's jib in updateCrane (144d r3)
        const glm::vec3 tip = m_crane.mast + glm::vec3(-m_crane.reach, m_crane.height, 0.0f);
        khy::RigidWorld::BodyDesc t;
        t.shape = khy::RigidWorld::Shape::Sphere;
        t.radius = 0.15f;
        t.motion = khy::RigidWorld::Motion::Kinematic;
        t.position = tip;
        m_crane.trolley = w.add(t);
        khy::RigidWorld::BodyDesc b;
        b.shape = khy::RigidWorld::Shape::Sphere;
        b.radius = m_craneBallRadius;
        b.mass = m_craneBallMass;
        b.position = tip - glm::vec3(0.0f, m_crane.ropeLength, 0.0f);
        b.friction = 0.4f;
        b.restitution = 0.05f;
        m_crane.ball = w.add(b);
        khy::RigidWorld::JointDesc j;
        j.type = khy::RigidWorld::JointType::Spring; // a rope: slack up to its length
        j.a = m_crane.trolley;
        j.b = m_crane.ball;
        j.anchor = tip;
        j.anchorB = b.position + glm::vec3(0.0f, m_craneBallRadius, 0.0f);
        j.limited = true;
        j.min = 0.0f;
        j.max = m_crane.ropeLength - m_craneBallRadius;
        m_crane.rope = w.addJoint(j);
        // The chain is laid by updateCrane once the trolley has settled under Synty's jib (buildCraneChain).
    } else if (m_scene == kStreet) {
        // A stretch of street right in front of you: asphalt on gravel on packed soil.
        addStreet(glm::vec3(0.0f, 0.0f, 4.2f)); // you start at its edge, the breaker on it
        m_tool = kJackhammer;
        placeDigger(); // row 24: the excavator with its breaker, parked 4 m to the street's left
        placeWakeThings(); // row 29c: the placed beam, car door and brick wall that bend when hit
    } else if (m_scene == kCar) {
        // A shop with a glass front 20 m ahead and 4 m to the left, and a
        // car 10 m behind you on that line, aimed straight at its window.
        addShop(glm::vec3(-4.0f, 0.0f, -14.0f));
        khy::RigidWorld& w = m_rigid->world();
        m_car.start = glm::vec3(-4.0f, m_car.size.y * 0.5f + 0.25f, 16.0f);
        // Its shell, a bit finer than a plate (a car door is ~1 mm steel).
        m_car.shell = khy::Dents::box(m_car.size, 28);
        m_car.shell.maxDepth = 0.45f;
        m_car.uploaded = 0;
        if (!m_car.mesh) m_car.mesh = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
        khy::RigidWorld::BodyDesc d;
        d.shape = khy::RigidWorld::Shape::Box;
        d.halfExtents = m_car.size * 0.5f;
        d.mass = m_carMass;
        d.position = m_car.start;
        d.rotation = glm::angleAxis(glm::radians(90.0f), glm::vec3(0, 1, 0)); // its length (x) along -z, towards the shop
        d.friction = 0.05f; // it rolls
        d.restitution = 0.05f;
        m_car.body = w.add(d);
        m_car.lastDent = -1.0f;
    } else if (m_scene == kImplode) {
        // A four-floor frame building 24 m ahead, charges on the columns
        // of its bottom floors: the core goes first, then the outside, so
        // it falls in on itself.
        addBuilding(glm::vec3(0.0f, 0.0f, -18.0f), 4, 3, 3.0f, 1, 1.0f);
        m_charges = khy_destruct::implosionCharges(m_frame, m_frameOrigin, m_chargedFloors, m_outerDelay);
    } else if (m_scene == kSlab) {
        // The ground you stand on is one big concrete block over packed soil: break all of it (task 218-14).
        // You stand in the middle of it, grenades and C4 in hand, and chain explosions rain on it.
        addSlab(glm::vec3(0.0f, 0.0f, 6.0f), 20.0f, 1.2f);
        if (m_player) m_player->teleport(glm::vec3(0.0f, m_slabTop + 0.1f, 6.0f));
        m_tool = kGrenade;
        m_chainLeft = 0.0f;
        // KHY_DESTRUCT_CHAIN=rate: the chain explosions on from the start (crash hunts without the panel).
        if (const char* e = std::getenv("KHY_DESTRUCT_CHAIN")) {
            m_chainOn = khy::toDouble(e) > 0.0;
            if (m_chainOn) m_chainRate = std::clamp(float(khy::toDouble(e)), 0.5f, 30.0f);
        }
    }
}

// A square slab of concrete, `thick` m deep, on a thin anchored layer of soil: every piece of it comes loose.
void DestructionDemoModule::addSlab(const glm::vec3& centre, float side, float thick) {
    std::vector<khy::StructurePart> parts;
    std::vector<khy::RigidFracture::Material> mats(2);
    khy::structureMaterial("concrete", mats[0]);
    khy::structureMaterial("stone", mats[1]);
    mats[1].name = "soil";
    mats[1].density = 1600.0f;
    const float soil = 0.1f;
    khy::StructurePart slab;
    slab.centre = glm::vec3(0.0f, soil + thick * 0.5f, 0.0f);
    slab.size = glm::vec3(side, thick, side);
    slab.chunk = 0.6f;
    slab.seed = 71;
    parts.push_back(slab);
    khy::StructurePart base;
    base.centre = glm::vec3(0.0f, soil * 0.5f, 0.0f);
    base.size = glm::vec3(side, soil, side);
    base.material = 1;
    base.anchor = true;
    parts.push_back(base);
    khy::StructureOptions so;
    so.maxPiecesPerPart = 2600;
    khy::RigidBreakables::Options o;
    fractureOptions(o, so);
    khy::RigidFracture f = khy::makeStructure(parts, mats, so);
    m_slabPieces = f.chunks.size();
    std::vector<glm::vec3> colors;
    colors.reserve(f.chunks.size());
    for (const auto& c : f.chunks) colors.push_back(colorOf(f.materials[c.material].name) * (0.92f + 0.16f * m_rng.unit()));
    o.structural = true;
    o.breakThrough = 0.5f;
    o.armAfterSeconds = 0.5f;
    o.anchorBottom = -1.0f; // the soil part is anchored
    o.mixedGrip = 1.0f;
    m_slabTop = soil + thick;
    const uint32_t id = m_breakables->makeStructure(std::move(f), centre, o, std::move(colors), "demo");
    std::printf("[destruct] slab: %zu pieces%s\n", m_slabPieces, id ? "" : " (refused)");
    if (id) m_objects.push_back(id);
}

void DestructionDemoModule::addHouse(const glm::vec3& centre) {
    // Brick walls 0.3 m thick between steel corner posts, a steel ring beam
    // on top and a concrete roof. The walls stand on the ground.
    const float w = 6.0f, d = 4.5f, h = 2.8f, t = 0.3f, post = t, beam = 0.2f, roof = 0.2f;
    std::vector<khy::RigidFracture::Material> mats(3);
    khy::structureMaterial("brick", mats[0]);
    khy::structureMaterial("steel", mats[1]);
    khy::structureMaterial("concrete", mats[2]);
    std::vector<khy::StructurePart> parts;
    uint32_t seed = 31;
    auto part = [&](glm::vec3 c, glm::vec3 size, uint8_t mat, float chunk) {
        khy::StructurePart p;
        p.centre = c;
        p.size = size;
        p.material = mat;
        p.chunk = chunk;
        p.seed = seed++;
        parts.push_back(p);
    };
    const float wx = w * 0.5f, dz = d * 0.5f;
    // Corner posts (steel), then walls between them.
    for (float sx : { -1.0f, 1.0f })
        for (float sz : { -1.0f, 1.0f }) part(glm::vec3(sx * (wx - post * 0.5f), h * 0.5f, sz * (dz - post * 0.5f)), glm::vec3(post, h, post), 1, 0.0f);
    for (float sz : { -1.0f, 1.0f }) part(glm::vec3(0.0f, h * 0.5f, sz * (dz - t * 0.5f)), glm::vec3(w - 2.0f * post, h, t), 0, 0.22f);
    for (float sx : { -1.0f, 1.0f }) part(glm::vec3(sx * (wx - t * 0.5f), h * 0.5f, 0.0f), glm::vec3(t, h, d - 2.0f * post), 0, 0.22f);
    // The ring beam on the walls and posts, the roof on it.
    for (float sz : { -1.0f, 1.0f }) part(glm::vec3(0.0f, h + beam * 0.5f, sz * (dz - t * 0.5f)), glm::vec3(w, beam, t), 1, 0.0f);
    for (float sx : { -1.0f, 1.0f }) part(glm::vec3(sx * (wx - t * 0.5f), h + beam * 0.5f, 0.0f), glm::vec3(t, beam, d - 2.0f * t), 1, 0.0f);
    part(glm::vec3(0.0f, h + beam + roof * 0.5f, 0.0f), glm::vec3(w, roof, d), 2, 1.2f);
    khy::StructureOptions so;
    so.cell = 0.06f;
    so.maxPiecesPerPart = 400;
    khy::RigidBreakables::Options o;
    fractureOptions(o, so);
    khy::RigidFracture fr = khy::makeStructure(parts, mats, so);
    std::vector<glm::vec3> colors;
    colors.reserve(fr.chunks.size());
    for (const auto& c : fr.chunks) colors.push_back(colorOf(fr.materials[c.material].name));
    o.structural = true;
    o.breakThrough = 0.5f;
    o.armAfterSeconds = 1.0f;
    o.anchorBottom = 0.05f;
    o.maxStressBreaks = 12;
    o.stressIterations = 48; // an unfinished solve carries on next frame: spread out, no hitch
    const size_t chunks = fr.chunks.size();
    const uint32_t id = m_breakables->makeStructure(std::move(fr), centre, o, std::move(colors), "demo");
    std::printf("[destruct] house: %zu parts, %zu pieces%s\n", parts.size(), chunks, id ? "" : " (refused)");
    if (id) m_objects.push_back(id);
}

void DestructionDemoModule::addStreet(const glm::vec3& centre) {
    // Asphalt on gravel on packed soil (Demolition.cpp, the same street the
    // test hammers).
    m_streetCentre = centre;
    m_walkSpot = 0;
    m_walkHold = 0.0f;
    khy_destruct::Street st = khy_destruct::street();
    std::vector<glm::vec3> colors;
    colors.reserve(st.fracture.chunks.size());
    for (const auto& c : st.fracture.chunks) colors.push_back(colorOf(st.fracture.materials[c.material].name) * (0.92f + 0.16f * m_rng.unit()));
    const size_t chunks = st.fracture.chunks.size();
    const uint32_t id = m_breakables->makeStructure(std::move(st.fracture), centre, st.options, std::move(colors), "demo");
    std::printf("[destruct] street: %zu pieces%s\n", chunks, id ? "" : " (refused)");
    if (id) m_objects.push_back(id);
}

void DestructionDemoModule::addShop(const glm::vec3& centre) {
    // A one-room shop, brick under a concrete roof slab, its front a glass
    // window from the pavement to the lintel. Crates inside.
    std::vector<khy::StructurePart> parts;
    std::vector<khy::RigidFracture::Material> mats(2);
    khy::structureMaterial("brick", mats[0]);
    khy::structureMaterial("concrete", mats[1]);
    const float W = 8.0f, D = 5.0f, H = 3.2f, t = 0.24f, sill = 0.0f, lintel = 0.6f, pier = 1.6f;
    auto part = [&](glm::vec3 c, glm::vec3 size, uint8_t mat, float chunk) {
        khy::StructurePart p;
        p.centre = c;
        p.size = size;
        p.material = mat;
        p.chunk = chunk;
        p.seed = uint32_t(parts.size() + 41);
        parts.push_back(p);
    };
    const float zf = D * 0.5f; // the front, facing the yard (+z)
    part({ -W * 0.5f + pier * 0.5f, H * 0.5f, zf }, { pier, H, t }, 0, 0.45f);
    part({ W * 0.5f - pier * 0.5f, H * 0.5f, zf }, { pier, H, t }, 0, 0.45f);
    part({ 0.0f, H - lintel * 0.5f, zf }, { W - 2.0f * pier, lintel, t }, 1, 0.8f);
    part({ 0.0f, H * 0.5f, -zf }, { W, H, t }, 0, 0.5f);
    part({ -W * 0.5f + t * 0.5f, H * 0.5f, 0.0f }, { t, H, D - t }, 0, 0.6f);
    part({ W * 0.5f - t * 0.5f, H * 0.5f, 0.0f }, { t, H, D - t }, 0, 0.6f);
    part({ 0.0f, H + 0.1f, 0.0f }, { W, 0.2f, D + t }, 1, 1.2f);
    khy::StructureOptions so;
    so.maxPiecesPerPart = 64;
    khy::RigidBreakables::Options o;
    fractureOptions(o, so);
    khy::RigidFracture fr = khy::makeStructure(parts, mats, so);
    std::vector<glm::vec3> colors;
    colors.reserve(fr.chunks.size());
    for (const auto& c : fr.chunks) colors.push_back(colorOf(fr.materials[c.material].name));
    o.structural = true;
    o.breakThrough = 0.5f; // a ball, a car or a wrecking ball that breaks it goes on through
    o.armAfterSeconds = 0.5f;
    o.anchorBottom = 0.05f;
    if (const uint32_t id = m_breakables->makeStructure(std::move(fr), centre, o, std::move(colors), "demo")) m_objects.push_back(id);
    // The window: two panes side by side between the piers, standing on the ground.
    const float glassW = (W - 2.0f * pier) * 0.5f, glassH = H - lintel - sill;
    for (const float side : { -0.5f, 0.5f })
        addPane(centre + glm::vec3(side * glassW, sill + glassH * 0.5f, zf), glm::vec3(glassW - 0.02f, glassH - 0.02f, 0.02f), 1, 0.35f);
    addCrates(centre + glm::vec3(1.2f, 0.0f, -1.6f), 6); // off to the side: the car meets the back wall
}

void DestructionDemoModule::launchCar() {
    if (m_car.body == khy::RigidWorld::kNoBody || m_car.launched) return;
    khy::RigidWorld& w = m_rigid->world();
    m_car.launched = true;
    w.setVelocity(m_car.body, glm::vec3(0.0f, 0.0f, -m_carSpeed));
}

void DestructionDemoModule::updateCar() {
    if (m_car.body == khy::RigidWorld::kNoBody) return;
    khy::RigidWorld& w = m_rigid->world();
    // Where it hits something hard, its shell dents in along the blow, as
    // deep as the energy it lost there allows (a car's crumple zone takes
    // ~30 cm at 50 km/h), never past maxDepth.
    const glm::mat4 m = w.transform(m_car.body);
    const glm::mat4 inv = glm::inverse(m);
    if (std::getenv("KHY_DESTRUCT_DEBUG") && m_car.launched) {
        std::printf("[destruct] car at %.2f %.2f %.2f v %.1f\n", double(m[3].x), double(m[3].y), double(m[3].z), double(glm::length(w.velocity(m_car.body))));
        for (const khy::RigidWorld::Contact& c : m_rigid->frameContacts())
            if (c.a == m_car.body || c.b == m_car.body) {
                uint32_t obj = 0;
                const Stuff& st = stuffAt(c.a == m_car.body ? c.b : c.a, c.point, &obj, nullptr);
                std::printf("   contact %s obj %u speed %.1f at %.2f %.2f %.2f\n", st.name, obj, double(c.speed), double(c.point.x), double(c.point.y), double(c.point.z));
            }
    }
    for (const khy::RigidWorld::Contact& c : m_rigid->frameContacts()) {
        if (c.a != m_car.body && c.b != m_car.body) continue;
        if (c.speed < 2.0f) continue;
        const glm::vec3 into = glm::normalize(glm::mat3(inv) * (c.a == m_car.body ? c.normal : -c.normal)); // from the car out to what it hit... pushed back in
        const glm::vec3 lp = glm::vec3(inv * glm::vec4(c.point, 1.0f));
        // A shop window is tempered glass: hit that hard, all of it dices
        // at once and drops out of its frame.
        {
            uint32_t obj = 0;
            const Stuff& st = stuffAt(c.a == m_car.body ? c.b : c.a, c.point, &obj, nullptr);
            if (obj && std::string(st.name) == "glass") {
                const bool already = std::find(m_shattered.begin(), m_shattered.end(), obj) != m_shattered.end();
                if (already || c.speed < 4.0f) continue; // its pieces: no dent, no push
                m_shattered.push_back(obj);
                const glm::vec3 dir = c.a == m_car.body ? c.normal : -c.normal; // the way the car pushed it
                m_breakables->rigid().shatter(obj, dir, 0.5f * c.speed);
                // The step already bounced the car off the unbroken pane: it
                // goes on through, having lost a little (Options::breakThrough).
                const glm::vec3 v = w.velocity(m_car.body);
                const float along = glm::dot(v, dir), keep = 0.85f * c.speed;
                if (along < keep) w.setVelocity(m_car.body, v + dir * (keep - along));
                continue; // no dent from glass
            }
        }
        const float e = 0.5f * m_carMass * c.speed * c.speed;
        const float depth = std::min(0.3f, e / 1.2e6f) * m_carSoftness;
        m_car.shell.dent(lp, -into, 0.35f + depth, depth);
        if (m_time - m_car.lastDent > 0.1f) {
            m_fx->sparks(c.point, c.a == m_car.body ? -c.normal : c.normal, 10, 5.0f);
            m_car.lastDent = m_time;
        }
    }
}

void DestructionDemoModule::updateCrane(float dt) {
    if (m_crane.trolley == khy::RigidWorld::kNoBody) return;
    khy::RigidWorld& w = m_rigid->world();
    if (m_input) {
        // In the cab (interact): the walking stick drives the crane, R2 / L2
        // (left / right mouse) let the ball down and pull it up.
        // Like a third-person controller (Kees 2026-11-26): the stick moves the ball the way the camera looks
        // (forward = away from the camera); the boom slews there at m_craneTurn and the trolley runs out or in.
        const glm::vec2 stick = m_inCrane ? m_input->map(0).axis2("move") : glm::vec2(0.0f);
        if (glm::length(stick) > 0.05f) {
            const float cy = glm::radians(m_craneCamYaw);
            const glm::vec3 fwd(-std::sin(cy), 0.0f, -std::cos(cy)); // from the camera towards the crane
            const glm::vec3 right(-fwd.z, 0.0f, fwd.x);
            const float yawR = glm::radians(m_crane.yaw);
            const glm::vec3 tipFlat(std::cos(yawR) * m_crane.reach, 0.0f, std::sin(yawR) * m_crane.reach);
            const glm::vec3 want = tipFlat + (fwd * stick.y + right * stick.x) * (m_craneBallSpeed * dt);
            float wantYaw = glm::degrees(std::atan2(want.z, want.x));
            float delta = std::remainder(wantYaw - m_crane.yaw, 360.0f);
            const float most = m_craneTurn * dt;
            m_crane.yaw += std::clamp(delta, -most, most);
            m_crane.reach = std::clamp(glm::length(glm::vec2(want.x, want.z)), 4.0f, 18.0f);
        }
        const float down = m_inCrane ? (held("fire") ? 1.0f : 0.0f) - (held("aim") ? 1.0f : 0.0f) : 0.0f;
        // 144d r3 (BUILD 18d740028: the swing passed over the building): Synty's jib lifts the trolley m_craneJibDrop
        // (5.8 m) above the boxes' boom, and the 11 m rope then held the ball 13.8 m up, over the 9.75 m roof. The rope
        // is let out by the same, so the ball hangs where it hung under the boxes' crane (8 m up, before the 3rd floor).
        const float jib = m_craneLook.have ? m_craneJibDrop : 0.0f;
        const float jibDown = jib - m_crane.ropeJib;
        if (down != 0.0f || std::fabs(jibDown) > 1e-4f) {
            // A new rope length: the joint again, longer or shorter.
            m_crane.ropeJib = jib;
            const float len = std::clamp(m_crane.ropeLength + jibDown + down * 2.0f * dt, 3.0f, m_crane.height + jib - 1.0f);
            if (std::fabs(len - m_crane.ropeLength) > 1e-4f) {
                m_crane.ropeLength = len;
                w.removeJoint(m_crane.rope);
                khy::RigidWorld::JointDesc j;
                j.type = khy::RigidWorld::JointType::Spring;
                j.a = m_crane.trolley;
                j.b = m_crane.ball;
                j.anchor = glm::vec3(w.transform(m_crane.trolley)[3]);
                j.anchorB = glm::vec3(w.transform(m_crane.ball)[3]);
                j.limited = true;
                j.min = 0.0f;
                j.max = len - m_craneBallRadius;
                m_crane.rope = w.addJoint(j);
            }
        }
        // The chain follows the rope: laid again every 0.25 m let down or pulled up, and once more when the reel stops.
        if (!m_crane.links.empty() && std::fabs(m_crane.ropeLength - m_crane.chainLength) > (down != 0.0f ? 0.25f : 1e-3f))
            buildCraneChain();
    }
    // 144d, BUILD 1bad4bd02 (no chain under the trolley, the swing missed): laid in the scene's first frame, the chain
    // hung from where the trolley started; the first frame then moved the trolley up under Synty's jib
    // (m_craneJibDrop) in one fixed step, and the light links were flung off. So the chain is laid only once the
    // crane has stood 0.3 s, and again if the trolley ends up more than 0.3 m further from the ball than it was laid for.
    if (m_craneChainOn && m_crane.ball != khy::RigidWorld::kNoBody) {
        const glm::vec3 top = glm::vec3(w.transform(m_crane.trolley)[3]);
        // (r5, BUILD 5d4b9a34d: a short rod beside the chain above the ball, ending in the air.) The chain ended at the
        // physics ball's own top, which turns with the ball, while Synty's ball is drawn hanging toward the trolley with
        // its shank (that rod) on top: the two parted. The chain now hooks onto the shank's top; with the boxes' ball,
        // onto the ball's top toward the trolley.
        const glm::vec3 centre = glm::vec3(w.transform(m_crane.ball)[3]);
        const glm::vec3 toTop = glm::length(top - centre) > 1e-3f ? glm::normalize(top - centre) : glm::vec3(0.0f, 1.0f, 0.0f);
        const glm::vec3 bottom = m_craneLook.have ? m_craneLook.chainTop : centre + toTop * m_craneBallRadius;
        const float span = glm::length(bottom - top);
        // (r3: and only once the ball hangs still, not while it drops the rope let out for the jib: BUILD 18d740028
        // laid it 7 times in 0.12 s as the ball fell.)
        const bool still = glm::length(w.velocity(m_crane.ball)) < 0.5f;
        if (still && (m_crane.links.empty() ? m_sceneTime > 0.3f : span - m_crane.chainSpan > 0.3f)) buildCraneChain();
    }
    // The trolley itself moves in fixedUpdate (moveTrolley), not here.
}

void DestructionDemoModule::clearCraneChain() {
    if (!m_rigid) return;
    khy::RigidWorld& w = m_rigid->world();
    for (khy::RigidWorld::JointId j : m_crane.linkJoints) w.removeJoint(j);
    m_crane.linkJoints.clear();
    for (khy::RigidWorld::BodyId b : m_crane.links) w.remove(b);
    m_crane.links.clear();
}

// 144d (Kees 2026-11-14: "it's probably a ball on a chain"): steel links, each a capsule, tied end to end by ball joints
// from the trolley down to the top of the ball, laid along the line between them as it is now. Neighbours don't
// collide (they overlap at the joint); the links do hit the building and the rubble.
void DestructionDemoModule::buildCraneChain() {
    clearCraneChain();
    if (!m_craneChainOn || !m_rigid || m_crane.trolley == khy::RigidWorld::kNoBody || m_crane.ball == khy::RigidWorld::kNoBody) return;
    khy::RigidWorld& w = m_rigid->world();
    const glm::vec3 top = glm::vec3(w.transform(m_crane.trolley)[3]);
    const glm::vec3 bottom = glm::vec3(w.transform(m_crane.ball) * glm::vec4(0.0f, m_craneBallRadius, 0.0f, 1.0f));
    const float len = glm::length(bottom - top);
    m_crane.chainLength = m_crane.ropeLength;
    m_crane.chainSpan = len;
    if (len < 0.5f) return;
    // 12 kg a link (a wrecking-ball chain is heavy): the ball is ~200 times a link, not ~600, so the joints hold.
    constexpr float kLinkRadius = 0.05f, kLinkMass = 12.0f, kLinkLength = 0.32f;
    const glm::vec3 dir = (bottom - top) / len;
    const int n = std::clamp(int(std::lround(len / kLinkLength)), 4, 64);
    const float step = len / float(n);
    m_crane.linkHalf = step * 0.5f;
    // The turn from straight down to dir (a capsule lies along its y).
    const glm::vec3 axis = glm::cross(glm::vec3(0.0f, -1.0f, 0.0f), dir);
    const float cosA = std::clamp(-dir.y, -1.0f, 1.0f);
    const glm::quat turn = glm::length(axis) < 1e-5f ? (cosA > 0.0f ? glm::quat(1.0f, 0.0f, 0.0f, 0.0f) : glm::angleAxis(glm::pi<float>(), glm::vec3(1.0f, 0.0f, 0.0f)))
                                                     : glm::angleAxis(std::acos(cosA), glm::normalize(axis));
    khy::RigidWorld::BodyId prev = m_crane.trolley;
    for (int i = 0; i < n; ++i) {
        const glm::vec3 at = top + dir * (step * float(i));
        khy::RigidWorld::BodyDesc d;
        d.shape = khy::RigidWorld::Shape::Capsule;
        d.radius = kLinkRadius;
        d.halfHeight = std::max(0.01f, step * 0.5f - kLinkRadius);
        d.mass = kLinkMass;
        d.position = at + dir * (step * 0.5f);
        d.rotation = turn;
        d.friction = 0.4f;
        d.restitution = 0.05f;
        const khy::RigidWorld::BodyId link = w.add(d);
        if (link == khy::RigidWorld::kNoBody) break;
        khy::RigidWorld::JointDesc j;
        j.type = khy::RigidWorld::JointType::Ball;
        j.a = prev;
        j.b = link;
        j.anchor = at;
        j.collide = false;
        if (const khy::RigidWorld::JointId id = w.addJoint(j)) m_crane.linkJoints.push_back(id);
        m_crane.links.push_back(link);
        prev = link;
    }
    if (m_crane.links.empty()) return;
    khy::RigidWorld::JointDesc j;
    j.type = khy::RigidWorld::JointType::Ball;
    j.a = m_crane.links.back();
    j.b = m_crane.ball;
    j.anchor = top + dir * (step * float(m_crane.links.size()));
    j.collide = false;
    if (const khy::RigidWorld::JointId id = w.addJoint(j)) m_crane.linkJoints.push_back(id);
    khy::log::get(name())->info("crane: chain of {} links, {:.2f} m, {} joints", m_crane.links.size(), double(len), m_crane.linkJoints.size());
}

namespace {
// 144d r7 (BUILD c9a3839a9: "tower gaps 0.0 mm PASS" over a picture with a clear gap at every joint and under the top):
// a piece's whole bounds include thin parts (the section's ladder, a bolt) that reach past its body, so stacking by the
// bounds left the lattice of one section short of the next. The body is what is seen as the joint: the lowest and the
// highest 5 cm slice of the mesh whose vertices, within `half` sideways of `middle`, reach across at least `share` of
// the piece's usual width both ways (the median slice: the lattice's four corner posts; a platform or the slewing ring
// reach further), never a ladder or a bolt on its own.
struct WideBody {
    float lo = 1e9f, hi = -1e9f;
    bool ok() const { return hi > lo; }
};
WideBody wideBody(const khy::ModelData& m, glm::vec2 middle, glm::vec2 half, float share) {
    constexpr float kSlice = 0.05f;
    float yLo = 1e9f, yHi = -1e9f;
    auto inside = [&](const glm::vec3& p) { return std::fabs(p.x - middle.x) <= half.x + 0.05f && std::fabs(p.z - middle.y) <= half.y + 0.05f; };
    for (const khy::ModelMesh& mesh : m.meshes)
        for (const khy::ModelVertex& v : mesh.vertices)
            if (inside(v.position)) { yLo = std::min(yLo, v.position.y); yHi = std::max(yHi, v.position.y); }
    WideBody b;
    if (!(yHi > yLo)) return b;
    const int n = std::min(20000, int(std::ceil((yHi - yLo) / kSlice)) + 1);
    std::vector<glm::vec4> span(size_t(n), glm::vec4(1e9f, -1e9f, 1e9f, -1e9f)); // x min, x max, z min, z max
    for (const khy::ModelMesh& mesh : m.meshes)
        for (const khy::ModelVertex& v : mesh.vertices) {
            if (!inside(v.position)) continue;
            glm::vec4& sp = span[size_t(std::clamp(int((v.position.y - yLo) / kSlice), 0, n - 1))];
            sp = glm::vec4(std::min(sp.x, v.position.x), std::max(sp.y, v.position.x), std::min(sp.z, v.position.z), std::max(sp.w, v.position.z));
        }
    // How wide the piece usually is: the median of its slices' narrower spans (a section: its lattice, which is narrower
    // than its platform; the platform alone would make the lattice look thin).
    std::vector<float> widths;
    for (const glm::vec4& sp : span)
        if (sp.y >= sp.x) widths.push_back(std::min(sp.y - sp.x, sp.w - sp.z));
    if (widths.empty()) return b;
    std::nth_element(widths.begin(), widths.begin() + std::ptrdiff_t(widths.size() / 2), widths.end());
    const float usual = widths[widths.size() / 2];
    for (int i = 0; i < n; ++i) {
        const glm::vec4& sp = span[size_t(i)];
        if (!(sp.y >= sp.x) || std::min(sp.y - sp.x, sp.w - sp.z) < share * usual) continue;
        // The slice's own extreme vertex heights are the body's ends (a slice is 5 cm; its first or last vertex decides).
        float sliceLo = 1e9f, sliceHi = -1e9f;
        for (const khy::ModelMesh& mesh : m.meshes)
            for (const khy::ModelVertex& v : mesh.vertices)
                if (inside(v.position) && std::clamp(int((v.position.y - yLo) / kSlice), 0, n - 1) == i) {
                    sliceLo = std::min(sliceLo, v.position.y);
                    sliceHi = std::max(sliceHi, v.position.y);
                }
        if (b.lo > 1e8f) b.lo = sliceLo;
        b.hi = sliceHi;
    }
    return b;
}

// 144d r8 (BUILD a06b61f67: sky between the sections from the front and the sides, ladder only, and r7's log said
// 0.0 mm): a section is a lattice of four corner posts with a wide platform (and its railings) at a joint and a ladder
// that runs past the lattice. r7's "full-width body" kept every slice at least as wide as the lattice, so the platform
// railings counted as body: the stack stood each section on the railing tops of the one below, a railing's height off
// the floor, and its check used the same wideBody, so it agreed with itself. r8 stacks by the corner posts alone and
// checks the drawn triangles at those corners for open sky, which shares no number with the stacking.
struct Lattice {
    glm::vec2 lo{ 1e9f }, hi{ -1e9f }; // x, z: the four posts' outer box
    float post = 0.0f;                 // how far in from each corner a post is looked for
    bool ok() const { return hi.x > lo.x + 0.2f && hi.y > lo.y + 0.2f; }
    glm::vec2 corner(int k) const { return glm::vec2((k & 1) ? hi.x : lo.x, (k & 2) ? hi.y : lo.y); }
    int cornerOf(glm::vec2 p) const {
        for (int k = 0; k < 4; ++k) {
            const glm::vec2 c = corner(k);
            if (std::fabs(p.x - c.x) <= post && std::fabs(p.y - c.y) <= post) return k;
        }
        return -1;
    }
};
// The lattice: the box of the slices whose narrower span is the piece's usual one (the median: most of a section's
// height is lattice), give or take a fifth; a platform reaches much wider, a ladder alone much narrower.
Lattice latticeOf(const khy::ModelData& m) {
    constexpr float kSlice = 0.05f;
    Lattice L;
    float yLo = 1e9f, yHi = -1e9f;
    for (const khy::ModelMesh& mesh : m.meshes)
        for (const khy::ModelVertex& v : mesh.vertices) { yLo = std::min(yLo, v.position.y); yHi = std::max(yHi, v.position.y); }
    if (!(yHi > yLo)) return L;
    const int n = std::min(20000, int(std::ceil((yHi - yLo) / kSlice)) + 1);
    std::vector<glm::vec4> span(size_t(n), glm::vec4(1e9f, -1e9f, 1e9f, -1e9f));
    for (const khy::ModelMesh& mesh : m.meshes)
        for (const khy::ModelVertex& v : mesh.vertices) {
            glm::vec4& sp = span[size_t(std::clamp(int((v.position.y - yLo) / kSlice), 0, n - 1))];
            sp = glm::vec4(std::min(sp.x, v.position.x), std::max(sp.y, v.position.x), std::min(sp.z, v.position.z), std::max(sp.w, v.position.z));
        }
    std::vector<float> widths;
    for (const glm::vec4& sp : span)
        if (sp.y >= sp.x) widths.push_back(std::min(sp.y - sp.x, sp.w - sp.z));
    if (widths.empty()) return L;
    std::nth_element(widths.begin(), widths.begin() + std::ptrdiff_t(widths.size() / 2), widths.end());
    const float usual = widths[widths.size() / 2];
    for (const glm::vec4& sp : span) {
        if (!(sp.y >= sp.x)) continue;
        const float w = std::min(sp.y - sp.x, sp.w - sp.z);
        if (w < 0.8f * usual || w > 1.25f * usual) continue;
        L.lo = glm::min(L.lo, glm::vec2(sp.x, sp.z));
        L.hi = glm::max(L.hi, glm::vec2(sp.y, sp.w));
    }
    if (L.ok()) L.post = std::max(0.08f, 0.15f * std::min(L.hi.x - L.lo.x, L.hi.y - L.lo.y));
    return L;
}
// How high the posts run (r9). r8 took the lowest and highest vertex at the lattice's corners, and the platform's floor
// (cut round the lattice, so it has vertices right at the corners) 1.7 m past the posts' end counted: on dfa439c21 every
// section stood 1.7 m up, and r8's own corner check said so (1726.9 mm of sky). Now: at each corner, the heights the
// mesh's triangles there cover, joined where they touch; the longest unbroken run is that corner's post (a thin floor
// or a bolt is a run of its own, centimetres long). The lattice's ends are where all four posts are: the highest of
// their bottoms, the lowest of their tops. `runs` (for the log) gets each corner's post.
WideBody postsOf(const khy::ModelData& m, const Lattice& L, std::string* runs = nullptr) {
    std::array<std::vector<glm::vec2>, 4> cover;
    for (const khy::ModelMesh& mesh : m.meshes)
        for (size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
            glm::vec3 p[3];
            int corner = -1;
            bool bad = false;
            for (int c = 0; c < 3; ++c) {
                const uint32_t idx = mesh.indices[t + size_t(c)];
                if (idx >= mesh.vertices.size()) { bad = true; break; }
                p[c] = mesh.vertices[idx].position;
                if (corner < 0) corner = L.cornerOf(glm::vec2(p[c].x, p[c].z));
            }
            if (bad || corner < 0) continue;
            cover[size_t(corner)].push_back(glm::vec2(std::min({ p[0].y, p[1].y, p[2].y }), std::max({ p[0].y, p[1].y, p[2].y })));
        }
    WideBody b;
    float lo = -1e9f, hi = 1e9f;
    for (int k = 0; k < 4; ++k) {
        std::vector<glm::vec2>& c = cover[size_t(k)];
        if (c.empty()) return b; // a corner with no post: not a lattice
        std::sort(c.begin(), c.end(), [](const glm::vec2& a, const glm::vec2& z) { return a.x < z.x; });
        glm::vec2 best(0.0f, -1.0f), run = c.front();
        for (const glm::vec2& iv : c) {
            if (iv.x <= run.y + 0.002f) run.y = std::max(run.y, iv.y);
            else {
                if (run.y - run.x > best.y - best.x) best = run;
                run = iv;
            }
        }
        if (run.y - run.x > best.y - best.x) best = run;
        lo = std::max(lo, best.x);
        hi = std::min(hi, best.y);
        if (runs) *runs += fmt::format("{}corner {} post y {:.3f}..{:.3f}", runs->empty() ? "" : ", ", k, double(best.x), double(best.y));
    }
    if (hi > lo) { b.lo = lo; b.hi = hi; }
    return b;
}
// For the log, so a picture can be read against the mesh: the section's height in runs of alike slices, each "y0-y1:
// width class" (L lattice, W wider = platform or railings, n narrower = ladder or bolts only).
std::string sliceProfile(const khy::ModelData& m, const Lattice& L) {
    constexpr float kSlice = 0.05f;
    float yLo = 1e9f, yHi = -1e9f;
    for (const khy::ModelMesh& mesh : m.meshes)
        for (const khy::ModelVertex& v : mesh.vertices) { yLo = std::min(yLo, v.position.y); yHi = std::max(yHi, v.position.y); }
    if (!(yHi > yLo) || !L.ok()) return "none";
    const int n = std::min(20000, int(std::ceil((yHi - yLo) / kSlice)) + 1);
    std::vector<glm::vec4> span(size_t(n), glm::vec4(1e9f, -1e9f, 1e9f, -1e9f));
    for (const khy::ModelMesh& mesh : m.meshes)
        for (const khy::ModelVertex& v : mesh.vertices) {
            glm::vec4& sp = span[size_t(std::clamp(int((v.position.y - yLo) / kSlice), 0, n - 1))];
            sp = glm::vec4(std::min(sp.x, v.position.x), std::max(sp.y, v.position.x), std::min(sp.z, v.position.z), std::max(sp.w, v.position.z));
        }
    const float lattice = std::min(L.hi.x - L.lo.x, L.hi.y - L.lo.y);
    std::string out;
    char last = 0;
    float from = yLo;
    for (int i = 0; i <= n; ++i) {
        char c = 0;
        if (i < n) {
            const glm::vec4& sp = span[size_t(i)];
            const float w = sp.y >= sp.x ? std::min(sp.y - sp.x, sp.w - sp.z) : 0.0f;
            c = sp.y < sp.x ? '-' : w > 1.25f * lattice ? 'W' : w >= 0.8f * lattice ? 'L' : 'n';
        }
        if (c != last) {
            if (last) out += fmt::format("{}{:.2f}-{:.2f}:{}", out.empty() ? "" : " ", double(from), double(yLo + float(i) * kSlice), last);
            from = yLo + float(i) * kSlice;
            last = c;
        }
    }
    return out;
}
} // namespace

// Synty's tower crane on the crane's bodies (POLYGON_Construction, Kees 2026-11-26: "use the crane of the construction
// Synty assets"): tower sections up to the boom's height, the turning top (jib and counter-jib) at the boom's yaw, the
// trolley, the wire and the wrecking ball hanging along the rope. The pack's pieces are placed by their bounds
// (assets/kits/POLYGON_Construction.kit.json): a section is 6.89 m from its foot, the top's jib runs along its +z.
void DestructionDemoModule::showCraneModels() {
    auto* models = m_app->getModule<khy::ModelModule>();
    if (!models) return;
    if (!m_craneLook.tried) {
        m_craneLook.tried = true;
        auto* scripts = m_app->getModule<khy::ScriptModule>();
        // 144d (BUILD e9955afe5 showed the boxes): each piece that does not load says which and why.
        auto load = [this, scripts](const char* name) {
            std::string why;
            const khy::ModelModule::ModelId id = scripts ? scripts->loadAsset(std::string("POLYGON_Construction/") + name, &why) : khy::ModelModule::ModelId(0);
            if (!id) khy::log::get(this->name())->info("crane: POLYGON_Construction/{} not loaded: {}", name, why.empty() ? std::string("no script module") : why);
            return id;
        };
        m_craneLook.section = load("SM_Bld_Crane_Section_01");
        m_craneLook.top = load("SM_Bld_Crane_Top_01");
        m_craneLook.slide = load("SM_Bld_Crane_Slide_01");
        m_craneLook.wire = load("SM_Bld_Crane_Hook_Wire_01");
        m_craneLook.ball = m_craneLook.roundBall = load("SK_Veh_Crane_01_WreckingBall_01");
        if (!m_craneLook.section || !m_craneLook.top || !m_craneLook.ball)
            khy::log::get(name())->info("crane: POLYGON_Construction's tower crane isn't installed here; the crane is drawn as boxes");
        // The trolley runs under the jib, which sits high in the top piece (the soucouyant picture 2026-11-28: the trolley
        // hung metres under it). Measured from the mesh, not guessed: the lowest point of the jib out past 8 m along +z
        // (clear of the tower head); the trolley's top (0.61 m above its middle) goes there.
        if (const khy::ModelData* top = m_craneLook.top ? models->model(m_craneLook.top) : nullptr) {
            float lowest = 1e9f;
            for (const khy::ModelMesh& mesh : top->meshes)
                for (const khy::ModelVertex& v : mesh.vertices)
                    if (v.position.z > 8.0f && v.position.z < 26.0f) lowest = std::min(lowest, v.position.y);
            if (lowest < 1e8f) {
                m_craneJibDrop = lowest - 0.608f;
                khy::log::get(name())->info("crane: the Synty jib's underside is {:.2f} m above the mast's top: the trolley runs there", lowest);
            }
        }
    }
    // Row 23: the ball chosen in the panel (again whenever it changes). The heavy ball's shape is measured from its mesh;
    // when it isn't installed or can't be measured, the round one hangs (and without either, the boxes' ball).
    if (m_craneLook.ballModel != m_craneBallModel) {
        m_craneLook.ballModel = m_craneBallModel;
        if (m_craneLook.ballInst) {
            models->remove(m_craneLook.ballInst);
            m_craneLook.ballInst = 0;
        }
        if (m_craneBallModel == 1 && !m_craneLook.heavyTried) {
            m_craneLook.heavyTried = true;
            auto* scripts = m_app->getModule<khy::ScriptModule>();
            std::string why;
            const khy::ModelModule::ModelId heavy = scripts ? scripts->loadAsset("POLYGON_Construction/SK_Veh_Crane_01_WreckingBall_02", &why) : khy::ModelModule::ModelId(0);
            const khy::ModelData* data = heavy ? models->model(heavy) : nullptr;
            glm::vec3 lo(1e9f), hi(-1e9f);
            if (data)
                for (const khy::ModelMesh& mesh : data->meshes)
                    for (const khy::ModelVertex& v : mesh.vertices) { lo = glm::min(lo, v.position); hi = glm::max(hi, v.position); }
            const float r = data ? 0.5f * std::max(hi.x - lo.x, hi.z - lo.z) : 0.0f;
            if (!heavy) {
                khy::log::get(name())->info("crane: POLYGON_Construction/SK_Veh_Crane_01_WreckingBall_02 not loaded: {}; the round ball hangs", why.empty() ? std::string("no script module") : why);
            } else if (r < 0.05f || hi.y - lo.y < 2.0f * r) {
                khy::log::get(name())->info("crane: the heavy ball's mesh couldn't be measured ({:.3f} x {:.3f} m); the round ball hangs", double(2.0f * r), double(data ? hi.y - lo.y : 0.0f));
            } else {
                m_craneLook.heavyBall = heavy;
                m_craneLook.heavyMiddle = glm::vec3(0.5f * (lo.x + hi.x), lo.y + r, 0.5f * (lo.z + hi.z)); // the sphere that fits its bottom
                khy::log::get(name())->info("crane: the heavy ball is {:.3f} m wide, {:.3f} m high; its sphere's middle at ({:.3f}, {:.3f}, {:.3f}), its shank's top {:.3f} m above it",
                                            double(2.0f * r), double(hi.y - lo.y), double(m_craneLook.heavyMiddle.x), double(m_craneLook.heavyMiddle.y), double(m_craneLook.heavyMiddle.z), double(hi.y - m_craneLook.heavyMiddle.y));
                m_craneLook.heavyRadius = r;
                m_craneLook.heavyChainTop = hi.y - m_craneLook.heavyMiddle.y;
            }
        }
        const bool heavy = m_craneBallModel == 1 && m_craneLook.heavyBall;
        m_craneLook.ball = heavy ? m_craneLook.heavyBall : m_craneLook.roundBall;
        m_craneLook.ballRadius = heavy ? m_craneLook.heavyRadius : 0.751f; // the round ball's 144d numbers
        m_craneLook.ballChainTop = heavy ? m_craneLook.heavyChainTop : 1.953f;
        m_craneLook.ballMiddle = heavy ? m_craneLook.heavyMiddle : glm::vec3(0.0f);
    }
    // 144d r6 (Kees 14 Dec: "the tower itself looks like loose pieces together ... gaps between the building blocks"):
    // the sections were stacked 6.891 m apart and the top set at the boom's height, both typed by hand, with the
    // section's own middle wherever its origin put it. The pieces' real shape decides now: r7 stacks the sections' full-
    // width bodies (wideBody), not their whole bounds, and seats the top on its slewing ring's body.
    if (!m_craneLook.measured && m_craneLook.section && m_craneLook.top) {
        const khy::ModelData* sec = models->model(m_craneLook.section);
        const khy::ModelData* top = models->model(m_craneLook.top);
        if (sec && top) {
            glm::vec3 lo(1e9f), hi(-1e9f);
            for (const khy::ModelMesh& mesh : sec->meshes)
                for (const khy::ModelVertex& v : mesh.vertices) { lo = glm::min(lo, v.position); hi = glm::max(hi, v.position); }
            const glm::vec2 half = 0.5f * glm::vec2(hi.x - lo.x, hi.z - lo.z);
            const glm::vec2 secMiddle = 0.5f * glm::vec2(lo.x + hi.x, lo.z + hi.z);
            // The section's body (r8): how high its four corner posts run; a platform, its railings, a ladder or a bolt
            // aren't the posts.
            const Lattice lattice = latticeOf(*sec);
            std::string postRuns;
            const WideBody body = lattice.ok() ? postsOf(*sec, lattice, &postRuns) : WideBody{};
            // The top's foot: the lowest slice over the mast (within a section's width of the slewing axis) that reaches
            // across as much as the piece usually does there (the slewing ring), not a cab or platform that hangs lower
            // beside it, nor a thin rod.
            const WideBody foot = wideBody(*top, glm::vec2(0.0f), half, 0.8f);
            glm::vec2 fLo(1e9f), fHi(-1e9f);
            if (foot.ok())
                for (const khy::ModelMesh& mesh : top->meshes)
                    for (const khy::ModelVertex& v : mesh.vertices)
                        if (std::fabs(v.position.x) <= half.x + 0.05f && std::fabs(v.position.z) <= half.y + 0.05f && v.position.y < foot.lo + 0.3f) {
                            fLo = glm::min(fLo, glm::vec2(v.position.x, v.position.z));
                            fHi = glm::max(fHi, glm::vec2(v.position.x, v.position.z));
                        }
            if (hi.y - lo.y > 0.5f && body.ok() && body.hi - body.lo > 0.5f && foot.ok() && fLo.x < 1e8f) {
                m_craneLook.sectionMin = lo;
                m_craneLook.sectionMax = hi;
                m_craneLook.bodyLo = body.lo;
                m_craneLook.bodyHi = body.hi;
                m_craneLook.latticeLo = lattice.lo;
                m_craneLook.latticeHi = lattice.hi;
                m_craneLook.latticePost = lattice.post;
                khy::log::get(name())->info("crane: section lattice x {:.3f}..{:.3f} z {:.3f}..{:.3f} m (posts looked for {:.2f} m in from each corner), posts y {:.3f}..{:.3f} ({}); slices (L lattice, W platform/railings, n ladder/bolts only, - empty): {}",
                                            double(lattice.lo.x), double(lattice.hi.x), double(lattice.lo.y), double(lattice.hi.y), double(lattice.post),
                                            double(body.lo), double(body.hi), postRuns, sliceProfile(*sec, lattice));
                m_craneLook.topFootY = foot.lo;
                m_craneLook.topFootMiddle = 0.5f * (fLo + fHi);
                m_craneLook.measured = true;
                khy::log::get(name())->info("crane: section bounds y {:.3f}..{:.3f} m, its corner posts y {:.3f}..{:.3f} m (stacked {:.3f} m apart; thin parts past it: {:.3f} m below, {:.3f} m above), {:.2f} x {:.2f} m, middle ({:.3f}, {:.3f}); top's foot (its slewing ring's body) at y {:.3f}, middle ({:.3f}, {:.3f}), {:.2f} x {:.2f} m",
                                            double(lo.y), double(hi.y), double(body.lo), double(body.hi), double(body.hi - body.lo), double(body.lo - lo.y), double(hi.y - body.hi),
                                            double(hi.x - lo.x), double(hi.z - lo.z), double(secMiddle.x), double(secMiddle.y),
                                            double(foot.lo), double(m_craneLook.topFootMiddle.x), double(m_craneLook.topFootMiddle.y), double(fHi.x - fLo.x), double(fHi.y - fLo.y));
            } else {
                khy::log::get(name())->info("crane: could not measure the pieces' bodies (section {:.2f} m, body {}, foot {}): stacked by the typed 6.891 m",
                                            double(hi.y - lo.y), body.ok() ? "found" : "none", foot.ok() ? "found" : "none");
            }
        }
    }
    const bool can = m_craneLook.section && m_craneLook.top && m_craneLook.ball;
    if (!can || m_crane.trolley == khy::RigidWorld::kNoBody || m_crane.ball == khy::RigidWorld::kNoBody) {
        hideCraneModels();
        return;
    }
    m_craneLook.have = true;
    khy::RigidWorld& w = m_rigid->world();
    constexpr float kSection = 6.891f, kWire = 6.853f;
    // model +z along the boom: (cos yaw, 0, sin yaw) is the rotation by 90 - yaw degrees about y
    const glm::mat4 turn = glm::rotate(glm::mat4(1.0f), glm::radians(90.0f - m_crane.yaw), glm::vec3(0.0f, 1.0f, 0.0f));
    // The sections: each one's bottom on the one below's top (its measured height apart), the highest one's top at the
    // top piece's foot, and each one's middle under the foot's middle (turned with the top, which slews round it: the
    // foot's middle is on the slewing axis only if Synty made it so, so it is turned the same way here).
    const bool fit = m_craneLook.measured;
    const float pitch = fit ? m_craneLook.bodyHi - m_craneLook.bodyLo : kSection;
    const float stackTop = m_crane.height + (fit ? m_craneLook.topFootY : 0.0f); // world y of the top's foot, over the mast
    const int n = std::max(1, int(std::ceil(stackTop / pitch)));
    const glm::vec3 footMiddle = fit ? glm::vec3(turn * glm::vec4(m_craneLook.topFootMiddle.x, 0.0f, m_craneLook.topFootMiddle.y, 0.0f)) : glm::vec3(0.0f);
    const glm::vec3 sectionMiddle = fit ? 0.5f * glm::vec3(m_craneLook.sectionMin.x + m_craneLook.sectionMax.x, 0.0f, m_craneLook.sectionMin.z + m_craneLook.sectionMax.z) : glm::vec3(0.0f);
    while (int(m_craneLook.sections.size()) < n) m_craneLook.sections.push_back(models->spawn(m_craneLook.section));
    for (int i = 0; i < n; ++i) {
        const float bottom = stackTop - float(n - i) * pitch; // the lowest one a little into the ground
        const glm::vec3 origin = m_crane.mast + footMiddle - sectionMiddle + glm::vec3(0.0f, bottom - (fit ? m_craneLook.bodyLo : 0.0f), 0.0f);
        models->setTransform(m_craneLook.sections[size_t(i)], glm::translate(glm::mat4(1.0f), origin));
    }
    // The gap check (the proof), r8: open sky at the lattice's four corners, from the drawn triangles. Every triangle of
    // every placed section and of the top, put through its instance's own transform, that has a corner at a post covers
    // its own height there; a height between the lowest post above the ground and the top's foot that nothing covers at
    // a corner is a gap you can see through. It shares no number with the stacking (r7 re-ran the stacking's wideBody
    // on the drawn vertices and said 0.0 mm over a picture with a railing's height of sky at every joint).
    if (fit && !m_craneLook.gapLogged) {
        m_craneLook.gapLogged = true;
        if (!m_craneLook.topInst) m_craneLook.topInst = models->spawn(m_craneLook.top);
        models->setTransform(m_craneLook.topInst, glm::translate(glm::mat4(1.0f), m_crane.mast + glm::vec3(0.0f, m_crane.height, 0.0f)) * turn);
        // The lattice where it is drawn: the sections are only moved, never turned.
        const glm::vec3 at0 = glm::vec3(models->transform(m_craneLook.sections[0])[3]);
        Lattice L;
        L.lo = m_craneLook.latticeLo + glm::vec2(at0.x, at0.z);
        L.hi = m_craneLook.latticeHi + glm::vec2(at0.x, at0.z);
        L.post = m_craneLook.latticePost;
        std::array<std::vector<glm::vec2>, 4> cover; // per corner: the heights the drawn triangles cover
        float topLowest = 1e9f;
        auto addDrawn = [&](khy::ModelModule::ModelId model, khy::ModelModule::InstanceId inst, bool isTop) {
            const khy::ModelData* data = models->model(model);
            if (!data) return;
            const glm::mat4 m = models->transform(inst);
            for (const khy::ModelMesh& mesh : data->meshes) {
                for (size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
                    glm::vec3 p[3];
                    int corner = -1;
                    for (int c = 0; c < 3; ++c) {
                        const uint32_t idx = mesh.indices[t + size_t(c)];
                        if (idx >= mesh.vertices.size()) { corner = -2; break; }
                        p[c] = glm::vec3(m * glm::vec4(mesh.vertices[idx].position, 1.0f));
                        if (corner == -1) corner = L.cornerOf(glm::vec2(p[c].x, p[c].z));
                    }
                    if (corner < 0) continue;
                    const float lo = std::min({ p[0].y, p[1].y, p[2].y }), hi = std::max({ p[0].y, p[1].y, p[2].y });
                    cover[size_t(corner)].push_back(glm::vec2(lo, hi));
                    if (isTop) topLowest = std::min(topLowest, lo);
                }
                // The top's foot may not sit on the corners (a round slewing ring): its lowest point over the lattice.
                if (isTop)
                    for (const khy::ModelVertex& v : mesh.vertices) {
                        const glm::vec3 q = glm::vec3(m * glm::vec4(v.position, 1.0f));
                        if (q.x >= L.lo.x - L.post && q.x <= L.hi.x + L.post && q.z >= L.lo.y - L.post && q.z <= L.hi.y + L.post) topLowest = std::min(topLowest, q.y);
                    }
            }
        };
        for (int i = 0; i < n; ++i) addDrawn(m_craneLook.section, m_craneLook.sections[size_t(i)], false);
        addDrawn(m_craneLook.top, m_craneLook.topInst, true);
        // From the ground (or the lowest post, if the stack starts above it) to the top's foot.
        float worst = 0.0f, worstAt = 0.0f;
        int worstCorner = -1, covered = 0;
        std::string holes;
        for (int k = 0; k < 4; ++k) {
            std::vector<glm::vec2>& c = cover[size_t(k)];
            if (c.empty()) continue;
            ++covered;
            std::sort(c.begin(), c.end(), [](const glm::vec2& a, const glm::vec2& b) { return a.x < b.x; });
            const float from = std::max(m_crane.mast.y, c.front().x);
            float reach = from;
            auto hole = [&](float a, float b) {
                if (b - a <= 0.002f) return;
                if (holes.size() < 400) holes += fmt::format("{}corner {} y {:.2f}..{:.2f} ({:.0f} mm)", holes.empty() ? "" : "; ", k, double(a - m_crane.mast.y), double(b - m_crane.mast.y), double((b - a) * 1000.0f));
                if (b - a > worst) { worst = b - a; worstAt = a - m_crane.mast.y; worstCorner = k; }
            };
            for (const glm::vec2& iv : c) {
                if (iv.y <= reach) continue;
                if (iv.x > topLowest) break;
                hole(reach, iv.x);
                reach = std::max(reach, iv.y);
            }
            if (topLowest < 1e8f) hole(reach, topLowest);
        }
        const glm::vec3 lastMiddle = glm::vec3(models->transform(m_craneLook.sections[size_t(n - 1)])[3]) + sectionMiddle;
        const float offAxis = glm::length(glm::vec2(lastMiddle.x - (m_crane.mast.x + footMiddle.x), lastMiddle.z - (m_crane.mast.z + footMiddle.z)));
        const bool ok = covered == 4 && topLowest < 1e8f && worst <= 0.002f && offAxis <= 0.002f;
        khy::log::get(name())->info("crane: tower gaps (drawn triangles at the 4 lattice corners, ground to the top's foot at {:.2f} m): {} sections, {} corners with posts, widest open sky {:.1f} mm (corner {}, from {:.2f} m up){}{}; middle off the top's foot {:.1f} mm: {}",
                                    double(topLowest - m_crane.mast.y), n, covered, double(worst * 1000.0f), worstCorner, double(worstAt),
                                    holes.empty() ? "" : ": ", holes, double(offAxis * 1000.0f), ok ? "PASS" : "FAIL");
    }
    if (!m_craneLook.topInst) m_craneLook.topInst = models->spawn(m_craneLook.top);
    models->setTransform(m_craneLook.topInst, glm::translate(glm::mat4(1.0f), m_crane.mast + glm::vec3(0.0f, m_crane.height, 0.0f)) * turn);
    const glm::vec3 tip = glm::vec3(w.transform(m_crane.trolley)[3]);
    if (m_craneLook.slide) {
        if (!m_craneLook.slideInst) m_craneLook.slideInst = models->spawn(m_craneLook.slide);
        models->setTransform(m_craneLook.slideInst, glm::translate(glm::mat4(1.0f), tip) * turn);
    }
    // The ball hangs along its rope, chain up (it doesn't spin with the physics body's turns), at the body's size.
    const glm::vec3 at = glm::vec3(w.transform(m_crane.ball)[3]);
    glm::vec3 up = tip - at;
    up = glm::length(up) > 1e-3f ? glm::normalize(up) : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 x = glm::normalize(glm::cross(up, std::fabs(up.z) < 0.9f ? glm::vec3(0, 0, 1) : glm::vec3(1, 0, 0)));
    const glm::mat4 hang(glm::vec4(x, 0.0f), glm::vec4(up, 0.0f), glm::vec4(glm::cross(x, up), 0.0f), glm::vec4(at, 1.0f));
    const float s = m_craneBallRadius / m_craneLook.ballRadius;
    m_craneLook.chainTop = at + up * (m_craneLook.ballChainTop * s); // the chain hooks on here (rebuildMeshes)
    if (!m_craneLook.ballInst) m_craneLook.ballInst = models->spawn(m_craneLook.ball);
    models->setTransform(m_craneLook.ballInst, hang * glm::scale(glm::mat4(1.0f), glm::vec3(s)) * glm::translate(glm::mat4(1.0f), -m_craneLook.ballMiddle));
    if (m_craneLook.wire && !m_crane.links.empty() && m_craneLook.wireInst) {
        models->remove(m_craneLook.wireInst); // the links are the chain now (144d)
        m_craneLook.wireInst = 0;
    }
    if (m_craneLook.wire && m_crane.links.empty()) {
        const glm::vec3 chain = at + up * (m_craneLook.ballChainTop * s);
        const float len = glm::length(tip - chain);
        if (!m_craneLook.wireInst) m_craneLook.wireInst = models->spawn(m_craneLook.wire);
        glm::mat4 m = hang;
        m[3] = glm::vec4(chain, 1.0f);
        models->setTransform(m_craneLook.wireInst, m * glm::scale(glm::mat4(1.0f), glm::vec3(1.0f, std::max(len, 0.01f) / kWire, 1.0f)));
    }
}

void DestructionDemoModule::hideCraneModels() {
    auto* models = m_app ? m_app->getModule<khy::ModelModule>() : nullptr;
    if (models) {
        for (auto id : m_craneLook.sections) models->remove(id);
        for (auto id : { m_craneLook.topInst, m_craneLook.slideInst, m_craneLook.wireInst, m_craneLook.ballInst })
            if (id) models->remove(id);
    }
    m_craneLook.sections.clear();
    m_craneLook.topInst = m_craneLook.slideInst = m_craneLook.wireInst = m_craneLook.ballInst = 0;
    m_craneLook.have = false;
}

// The cab's camera: round the crane like a third-person camera round a player, looking at the middle between the
// boom's tip and the ball, so both the ball and what it is about to hit are in view. Never under the ground.
void DestructionDemoModule::craneCamera(float /*dt*/) {
    if (m_crane.trolley == khy::RigidWorld::kNoBody || !m_input) return;
    khy::InputMap& in = m_input->map(0);
    const glm::vec2 look = in.axis2("look");
    m_craneCamYaw -= look.x * 0.15f;
    m_craneCamPitch = std::clamp(m_craneCamPitch + look.y * 0.12f, 3.0f, 75.0f);
    m_craneCamDist = std::clamp(m_craneCamDist - m_app->window().mouseState().scrollDelta * 2.5f, 10.0f, 80.0f); // the wheel brings it in
    khy::RigidWorld& w = m_rigid->world();
    const glm::vec3 tip = glm::vec3(w.transform(m_crane.trolley)[3]);
    const glm::vec3 ball = m_crane.ball != khy::RigidWorld::kNoBody ? glm::vec3(w.transform(m_crane.ball)[3]) : tip;
    const glm::vec3 target = (tip + ball) * 0.5f;
    const float yaw = glm::radians(m_craneCamYaw), pitch = glm::radians(m_craneCamPitch);
    glm::vec3 eye = target + glm::vec3(std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch)) * m_craneCamDist;
    eye.y = std::max(eye.y, 1.5f);
    m_app->camera().position = eye;
    m_app->camera().target = target;
}

// The trolley goes where the stick put it, once a physics tick, over exactly that tick. It used to be moved here every FRAME
// with the frame's time: above 60 fps several frames pass between two physics steps, the kinematic body had not moved yet, and
// each call asked it to cover all that distance in one short frame (Jolt's velocity = distance / dt): 2 to 5 times too fast,
// then back: the crane shook, and at a few hundred fps the ball was thrown out of the world (task 218-15).
void DestructionDemoModule::moveTrolley(float dt) {
    if (m_crane.trolley == khy::RigidWorld::kNoBody) return;
    const float yaw = glm::radians(m_crane.yaw);
    const glm::vec3 tip = m_crane.mast + glm::vec3(std::cos(yaw) * m_crane.reach, m_crane.height + (m_craneLook.have ? m_craneJibDrop : 0.0f), std::sin(yaw) * m_crane.reach);
    m_rigid->world().moveKinematic(m_crane.trolley, tip, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), std::max(dt, 1e-3f));
}

void DestructionDemoModule::fixedUpdate(const khy::FixedUpdateContext& ctx) { moveTrolley(ctx.fixedDt); }

void DestructionDemoModule::detonate() {
    if (m_charges.empty() || m_sinceDetonate >= 0.0f) return;
    m_sinceDetonate = 0.0f;
}

void DestructionDemoModule::updateCharges(float dt) {
    m_sceneTime += dt;
    if (m_sinceDetonate < 0.0f) return;
    // A building only carries its weight once it has settled (armAfterSeconds
    // 1 s): set off sooner, the charges wait for it, or what they cut loose
    // would leave the rest standing on nothing.
    if (m_sceneTime < 1.2f) return;
    m_sinceDetonate += dt;
    // The charges due this step go off together (Demolition.cpp): one blast,
    // so the building (one body of hundreds of pieces) is rebuilt once.
    std::vector<glm::vec3> dust, at;
    if (khy_destruct::fireDue(m_charges, m_sinceDetonate, *m_breakables, m_objects, m_chargePower, &dust, &at) == 0) return;
    if (std::getenv("KHY_DESTRUCT_DEBUG")) std::printf("[destruct] %zu charges at %.2f s: %zu pieces to dust\n", at.size(), double(m_sinceDetonate), dust.size());
    for (const glm::vec3& d : dust)
        m_fx->smoke(d, glm::vec3(m_rng.range(-1.5f, 1.5f), m_rng.range(0.2f, 1.5f), m_rng.range(-1.5f, 1.5f)), glm::vec3(0.6f, 0.59f, 0.56f), 0.9f, 4.0f, 0.65f);
    for (const glm::vec3& c : at) {
        m_fx->sparks(c, glm::vec3(0.0f, 1.0f, 0.0f), 30, 12.0f);
        for (int k = 0; k < 4; ++k)
            m_fx->smoke(c + glm::vec3(m_rng.range(-0.3f, 0.3f), m_rng.range(0.0f, 0.4f), m_rng.range(-0.3f, 0.3f)),
                        glm::vec3(m_rng.range(-2.0f, 2.0f), m_rng.range(0.5f, 2.5f), m_rng.range(-2.0f, 2.0f)), glm::vec3(0.35f), 0.8f, 3.0f, 0.7f);
    }
}

void DestructionDemoModule::dustAt(khy::RigidWorld::BodyId hitter, float& lastDust, float now, float size) {
    for (const khy::RigidWorld::Contact& c : m_rigid->frameContacts()) {
        if (c.speed < 3.0f || (c.a != hitter && c.b != hitter)) continue;
        if (now - lastDust < 0.15f) return;
        const khy::RigidWorld::BodyId other = c.a == hitter ? c.b : c.a;
        uint32_t object = 0;
        const Stuff& st = stuffAt(other, c.point, &object, nullptr);
        if (!object) continue;
        lastDust = now;
        const glm::vec3 out = c.a == hitter ? -c.normal : c.normal; // off the wall, towards the hitter
        m_fx->smoke(c.point, out * 1.5f, st.chip, size * (0.25f + 0.02f * c.speed), 2.0f, 0.55f);
        if (m_chipsOn && st.brittle) spawnChips(c.point, out, glm::vec3(0.0f), st.chip, std::clamp(int(c.speed * 0.6f * size), 2, 16), 0.04f * std::sqrt(size));
        return;
    }
}

void DestructionDemoModule::buildPanel() {
    auto* panel = m_app->getModule<khy::DemoPanelModule>();
    if (!panel) return;
    auto& s = panel->section("Destruction");
    s.note("The bar at the bottom says what every button does with the tool in your hands.");
    // Task 220: what the thing in the middle of the screen is made of, from the engine's shared materials.
    s.text([this] { return lookingAt(); });
    s.text("Material range: a sample of every material the engine knows, each with its sign. Throw the ball, shoot or blow them up: each breaks its own way.").showIf([this] { return m_scene == kMaterials; });
    s.text("Fracture modes: two stone pillars with a thin waist low down. Hit the column of each high up: the left one breaks where it is hit, the right one knows its natural ways of breaking (Sellan et al. 2023) and gives at its waist.").showIf([this] { return m_scene == kModes; });
    if (std::getenv("KHY_DESTRUCT_PANEL")) panel->setState(khy::DemoPanelModule::State::Open); // pictures with the panel open
    s.choice("Scene", &m_scene, { "Field: the ball walls", "Field: the shooting range", "Wrecking ball crane", "Implosion", "Jackhammer: street", "Stunt car: shopfront", "Field: C4 the house", "Slab: the whole ground breaks", "Field: every material", "Field: fracture modes" }, [this] { loadScene(m_scene); });
    s.toggle("Steel frame building", &m_steelFrame, [this] { loadScene(m_scene); }).showIf([this] { return m_scene == kCrane; });
    s.text("C4: walk up to a wall; {fire} sticks a charge where the green one shows (up to 4), {use} sets them off.").showIf([this] { return m_tool == kC4; });
    s.text("Crane: {interact} gets in; then {move} moves the ball the way the camera looks, the mouse turns the camera round the crane (the wheel brings it in), {fire} lowers the ball, {aim} raises it.").showIf([this] { return m_scene == kCrane; });
    s.slider("Wrecking ball", &m_craneBallMass, 500.0f, 6000.0f, "%.0f kg", [this] { loadScene(m_scene); }, 100.0f).showIf([this] { return m_scene == kCrane; });
    s.choice("Ball look", &m_craneBallModel, { "Round wrecking ball", "Heavy ball (Synty WreckingBall_02)" }).showIf([this] { return m_scene == kCrane; });
    s.slider("Crane turn speed", &m_craneTurn, 5.0f, 60.0f, "%.0f deg/s", {}, 1.0f).showIf([this] { return m_scene == kCrane; });
    s.text("Jackhammer: it stands in front of you; hold {fire} and walk it over the street.").showIf([this] { return m_scene == kStreet; });
    s.text("Excavator (to the street's left): {interact} gets in; {move} drives it, {fire} hammers with its breaker, {aim} lifts the arm, the mouse turns the camera round it.").showIf([this] { return m_scene == kStreet && m_diggerOn; });
    s.toggle("Excavator with a breaker", &m_diggerOn, [this] { loadScene(m_scene); }).showIf([this] { return m_scene == kStreet; });
    s.slider("Excavator blows per second", &m_diggerRate, 2.0f, 15.0f, "%.0f", {}, 1.0f).showIf([this] { return m_scene == kStreet && m_diggerOn; });
    s.slider("Excavator breaker power", &m_diggerPower, 1.0f, 10.0f, "%.1f x", {}, 0.5f).showIf([this] { return m_scene == kStreet && m_diggerOn; });
    // Row 29c: the placed things that bend when hit (WakeThings.cpp). Any change places them again, whole.
    s.toggle("Things bend when hit (FEM wake zones)", &m_wakeOn, [this] { placeWakeThings(); })
        .showIf([this] { return m_scene == kStreet; })
        .tip("The steel beam, car door and brick wall by the street stand still until hit; a hit wakes the one it struck as a soft body: it dents, settles and sleeps again. KHY_OPTION_DESTRUCT_WAKE_ZONES=off");
    s.slider("Wake zone margin", &m_wakeMargin, 0.0f, 0.5f, "%.2f m", [this] { placeWakeThings(); }, 0.01f)
        .showIf([this] { return m_scene == kStreet && m_wakeOn; })
        .tip("How far round a thing's box a hit still counts as hitting it.");
    s.slider("Cage size", &m_wakeCell, 0.1f, 0.8f, "%.2f m", [this] { placeWakeThings(); }, 0.05f)
        .showIf([this] { return m_scene == kStreet && m_wakeOn; })
        .tip("The cells of the cage of tetrahedra a woken thing bends on: smaller is finer and costs more.");
    s.slider("Awake tetrahedra budget", &m_wakeBudget, 1000.0f, 80000.0f, "%.0f", [this] { placeWakeThings(); }, 1000.0f)
        .showIf([this] { return m_scene == kStreet && m_wakeOn; })
        .tip("Most tetrahedra awake at once: past it a hit wakes the thing on a coarser cage, bakes another early, or bends nothing.");
    s.toggle("Bake dents back in when settled", &m_wakeBake, [this] { placeWakeThings(); })
        .showIf([this] { return m_scene == kStreet && m_wakeOn; })
        .tip("On: a settled thing sleeps with its dent in its still mesh and its tetrahedra freed. Off: it only rests, keeping them.");
    s.slider("Brick wall breaks at a dent of", &m_wakeBreakDepth, 0.01f, 0.3f, "%.2f m", [this] { placeWakeThings(); }, 0.01f)
        .showIf([this] { return m_scene == kStreet && m_wakeOn; });
    s.slider("Blows per second", &m_hammerRate, 4.0f, 30.0f, "%.0f", {}, 1.0f).showIf([this] { return m_tool == kJackhammer; });
    s.slider("Hammer power", &m_hammerPower, 0.2f, 4.0f, "x%.1f", {}, 0.1f).showIf([this] { return m_tool == kJackhammer; });
    s.toggle("Side view while hammering", &m_breakerSideView).showIf([this] { return m_tool == kJackhammer; });
    // Task 132e: how the hands hold it (the palms on the grips, the lean over it).
    s.toggle("Close view of the hands", &m_breakerHandView).showIf([this] { return m_tool == kJackhammer; });
    s.slider("Breaker distance", &m_breakerAhead, 0.35f, 0.7f, "%.2f m", {}, 0.01f).showIf([this] { return m_tool == kJackhammer; });
    s.slider("Hand squeeze", &m_gripSqueezeMm, 0.0f, 6.0f, "%.1f mm", [this] { m_breakerGrip = khy::Equippable{}; }, 0.5f).showIf([this] { return m_tool == kJackhammer; });
    s.slider("Lean limit", &m_maxLean, 0.0f, 45.0f, "%.0f deg", {}, 1.0f).showIf([this] { return m_tool == kJackhammer; });
    s.button("Launch the car", [this] { launchCar(); }).showIf([this] { return m_scene == kCar; });
    s.slider("Car speed", &m_carSpeed, 5.0f, 40.0f, "%.0f m/s", {}, 1.0f).showIf([this] { return m_scene == kCar; });
    s.slider("Car mass", &m_carMass, 600.0f, 3000.0f, "%.0f kg", [this] { loadScene(m_scene); }, 50.0f).showIf([this] { return m_scene == kCar; });
    s.slider("How much it crumples", &m_carSoftness, 0.0f, 3.0f, "x%.1f", {}, 0.1f).showIf([this] { return m_scene == kCar; });
    s.button("Set the charges off", [this] { detonate(); }).showIf([this] { return m_scene == kImplode; });
    s.slider("Charge power", &m_chargePower, 0.2f, 3.0f, "x%.1f", {}, 0.1f).showIf([this] { return m_scene == kImplode; });
    s.slider("Outside columns after the core", &m_outerDelay, 0.0f, 1.5f, "%.2f s", [this] { loadScene(m_scene); }, 0.05f).showIf([this] { return m_scene == kImplode; });
    s.slider("Floors with charges", &m_chargedFloors, 1, 3, [this] { loadScene(m_scene); }).showIf([this] { return m_scene == kImplode; });
    // How hard what comes down breaks up where it lands: 0 lands whole (a block a storey lower), more pancakes it.
    s.slider("Crush on landing", &m_landingCrush, 0.0f, 0.02f, "%.3f", [this] { loadScene(m_scene); }, 0.001f).showIf([this] { return m_scene == kImplode || m_scene == kCrane; });
    s.choice("Tool", &m_tool, { "Steel ball", "Pistol (9 mm)", "Rifle (7.62 mm)", "Jackhammer / breaker", ".50 rifle", "Grenade", "C4 breaching charge", "Impact grenade", "Sledgehammer" });
    // The sledgehammer's real cracks (khy::RigidBreakables::crackHit): the engine's own settings, each with what it does.
    s.text("Sledgehammer: walk up to a wall and {fire}. Each hit cuts the stone where it lands and opens the crack; hit the same spot again and it goes deeper and wider; once it is through, the next hit breaks the pieces out.").showIf([this] { return m_tool == kSledge; });
    s.slider("Sledgehammer power", &m_sledgePower, 0.2f, 4.0f, "x%.1f", {}, 0.1f).showIf([this] { return m_tool == kSledge; })
        .tip("How hard each blow is: harder blows cut more of the material round the hit.");
    if (m_breakables)
        for (const khy::RigidBreakables::CrackField& f : khy::RigidBreakables::crackFields())
            s.slider(f.label, &(m_breakables->rigid().crack.*f.value), f.min, f.max, f.max <= 0.1f ? "%.3f" : "%.2f", {}, (f.max - f.min) / 100.0f)
                .showIf([this] { return m_tool == kSledge; })
                .tip(f.hint);
    s.toggle("Hitscan (bullets hit at once, no flight)", &m_hitscan).showIf([this] { return gunTool(); });
    s.slider("Grenade fuse", &m_fuse, 0.5f, 5.0f, "%.1f s", {}, 0.1f).showIf([this] { return m_tool == kGrenade; });
    s.slider("Grenade power", &m_grenadePower, 0.3f, 3.0f, "x%.1f", {}, 0.1f).showIf([this] { return grenadeTool(); });
    s.slider("Breach hole width", &m_breachSize, 0.6f, 2.5f, "%.1f m", {}, 0.1f).showIf([this] { return m_tool == kC4; });
    s.text("Slab: you stand in the middle of one concrete block; grenades and C4 break it, or let explosions rain on it.").showIf([this] { return m_scene == kSlab; });
    s.toggle("Chain explosions all round you", &m_chainOn).showIf([this] { return m_scene == kSlab; });
    s.slider("Explosions a second", &m_chainRate, 0.5f, 30.0f, "%.1f", {}, 0.5f).showIf([this] { return m_scene == kSlab; });
    s.slider("Chain reach", &m_chainReach, 2.0f, 9.5f, "%.1f m", {}, 0.5f).showIf([this] { return m_scene == kSlab; });
    s.slider("Blast radius (C4)", &m_breachBlast, 0.0f, 6.0f, "%.1f m", {}, 0.1f).showIf([this] { return m_tool == kC4; });
    s.toggle("Real fracture: cut where it is hit", &m_fractureOn, [this] { loadScene(m_scene); });
    s.toggle("Exact pieces (flat cracks)", &m_exactCut, [this] { loadScene(m_scene); });
    s.slider("Crater size", &m_craterScale, 0.3f, 3.0f, "x%.1f", [this] { loadScene(m_scene); }, 0.1f).showIf([this] { return m_fractureOn; });
    s.slider("Smallest piece", &m_smallestPiece, 0.02f, 0.12f, "%.2f m", [this] { loadScene(m_scene); }, 0.01f).showIf([this] { return m_fractureOn; });
    s.slider("Pieces break up when they hit at", &m_crumbleSpeed, 0.0f, 20.0f, "%.0f m/s", {}, 0.5f);
    s.slider("How much a piece takes", &m_toughness, 0.2f, 5.0f, "x%.1f", {}, 0.1f);
    s.slider("Loose bits kept", &m_debrisKept, 50.0f, 1200.0f, "%.0f", {}, 10.0f).showIf([this] { return m_scene != kStreet; });
    s.slider("Loose bits kept on the street", &m_streetDebrisKept, 50.0f, 1200.0f, "%.0f", {}, 10.0f).showIf([this] { return m_scene == kStreet; });
    s.slider("Ball speed", &m_ballSpeed, 5.0f, 40.0f, "%.0f m/s", {}, 1.0f).showIf([this] { return m_tool == kBall; });
    s.slider("Ball mass", &m_ballMass, 2.0f, 120.0f, "%.0f kg", {}, 1.0f).showIf([this] { return m_tool == kBall; });
    s.slider("Bullet damage", &m_damage, 0.1f, 5.0f, "x%.1f", {}, 0.1f).showIf([this] { return gunTool() || grenadeTool(); });
    s.slider("Bullet push", &m_push, 0.0f, 10.0f, "x%.1f", [this] { m_shots->pushScale = m_push; }, 0.5f).showIf([this] { return gunTool() || grenadeTool(); });
    s.slider("Game speed (slow motion)", &m_gameSpeed, 0.02f, 1.0f, "x%.2f", {}, 0.01f);
    s.toggle("Chips fly off", &m_chipsOn);
    s.toggle("Bullet holes", &m_marksOn);
    s.slider("Hole size", &m_holeScale, 0.5f, 3.0f, "x%.1f", {}, 0.1f).showIf([this] { return m_marksOn && (gunTool() || grenadeTool()); });
    s.button("Rebuild the scene", [this] { loadScene(m_scene); });
    s.text([this] { return m_arsenal.status(); });
    s.text([this] {
        char buf[260];
        std::snprintf(buf, sizeof(buf),
                      "%zu pieces broken off, %zu cut where hit, %zu chips, %zu holes, %zu hits, %zu bullets flying (their flight %.3f ms). %.2f ms (of 16.7 ms a frame at 60 fps)",
                      piecesApart(), m_breakables ? m_breakables->rigid().fracturePieces() : size_t(0), m_chips.size(), m_marks.size(), m_hits,
                      m_shots ? m_shots->shots().size() : size_t(0), m_shotMs, m_ms);
        return std::string(buf);
    });
}

void DestructionDemoModule::spawnChips(const glm::vec3& at, const glm::vec3& normal, const glm::vec3& incoming, const glm::vec3& color, int count, float size) {
    khy::RigidWorld& w = m_rigid->world();
    auto u = [this](khy::Rng&) { return m_rng.range(-1.0f, 1.0f); };
    auto s01 = [this](khy::Rng&) { return m_rng.unit(); };
    const glm::vec3 bounce = glm::length(incoming) > 1e-3f ? glm::reflect(glm::normalize(incoming), normal) : normal;
    for (int i = 0; i < count; ++i) {
        if (m_chips.size() >= kMaxChips) {
            w.remove(m_chips.front().body);
            m_chips.erase(m_chips.begin());
        }
        Chip c;
        c.size = glm::vec3(size * (0.5f + s01(m_rng)), size * (0.4f + s01(m_rng) * 0.6f), size * (0.3f + s01(m_rng) * 0.5f));
        c.color = color * (0.85f + 0.3f * s01(m_rng));
        khy::RigidWorld::BodyDesc d;
        d.shape = khy::RigidWorld::Shape::Box;
        d.halfExtents = c.size * 0.5f;
        d.density = 2000.0f;
        d.position = at + normal * (size * 0.8f);
        d.rotation = glm::normalize(glm::quat(1.0f, u(m_rng), u(m_rng), u(m_rng)));
        const glm::vec3 dir = glm::normalize(normal * 1.2f + bounce * 0.6f + glm::vec3(u(m_rng), u(m_rng), u(m_rng)) * 0.6f);
        d.velocity = dir * (2.0f + 4.0f * s01(m_rng));
        d.angularVelocity = glm::vec3(u(m_rng), u(m_rng), u(m_rng)) * 20.0f;
        d.debris = true;
        d.restitution = 0.2f;
        c.body = w.add(d);
        if (c.body != khy::RigidWorld::kNoBody) m_chips.push_back(c);
    }
}

void DestructionDemoModule::onHit(const khy::Projectiles::Hit& h) {
    ++m_hits;
#if KHY_ENABLE_FEMFX
    if (h.other) {
        // A hit in a FEMFX wall: the wall wears where the bullet struck, more for more energy (KHY_DESTRUCT_FEMFX_WEAR scales it).
        static const float scale = std::getenv("KHY_DESTRUCT_FEMFX_WEAR") ? khy::toFloat(std::getenv("KHY_DESTRUCT_FEMFX_WEAR"), 1.0f) : 1.0f;
        if (auto* femfx = m_app->getModule<khy::PhysicsModule>()) {
            const float radius = 0.6f + 0.1f * std::sqrt(std::clamp(h.energy / 1000.0f, 0.0f, 25.0f));
            const float strength = std::clamp(h.energy / 2500.0f, 1.0f, 4.0f) * scale;
            const size_t broke = femfx->wearWithin(h.point, radius, strength);
            // The plank it struck is worn through as a whole, by its energy (a .50 at 16 kJ loosens it, a rifle round a third, a
            // pistol a twentieth: rounds add up): a hole wears only the bonds round it, and the long splinters of a wood wall
            // stay held by the rest of their length (G257 r4, BUILD r3: 38 bonds broken, no piece off).
            static const float pieceJ = std::getenv("KHY_DESTRUCT_FEMFX_PIECE_J") ? khy::toFloat(std::getenv("KHY_DESTRUCT_FEMFX_PIECE_J"), 10000.0f) : 10000.0f;
            const bool loosened = pieceJ > 0.0f && femfx->wearPiece(khy::PhysicsModule::ObjectHandle(h.otherBody), h.point, std::clamp(h.energy / pieceJ, 0.0f, 1.0f));
            // A plank worn loose only stays where it is (resting between its neighbours) unless something moves it: the grenade's
            // blast pushes what comes loose (physicsBlast sees a part about to split and pushes its pieces again then); a bullet
            // does the same, by its energy (KHY_DESTRUCT_FEMFX_PUSH m/s scales it).
            static const float pushScale = std::getenv("KHY_DESTRUCT_FEMFX_PUSH") ? khy::toFloat(std::getenv("KHY_DESTRUCT_FEMFX_PUSH"), 1.0f) : 1.0f;
            if (pushScale > 0.0f) femfx->physicsBlast(h.point, 0.6f, pushScale * std::clamp(1.0f + h.energy / 4000.0f, 1.0f, 5.0f));
            std::printf("[destruct] bullet in a FEMFX wall at %.2f %.2f %.2f: %.0f J, wear radius %.2f m strength %.2f: %zu bonds broken, plank worn %s\n", double(h.point.x),
                        double(h.point.y), double(h.point.z), double(h.energy), double(radius), double(strength), broke, loosened ? "yes" : "no");
        }
    }
#endif
    m_trails.hit(h); // the last stretch of its streak, up to where it struck
    // Row 29c: a placed thing that bends dents where it was struck, deeper for more energy (a pistol ~0.8 cm, a rifle
    // ~5 cm, a .50 10 cm); no hole mark then (it would float off the dent).
    const bool bent = m_wakeOn && !h.ricochet && !h.exit && wakeHit(h.point, h.velocity, std::clamp(h.energy / 60000.0f, 0.004f, 0.1f), h.body);
    uint32_t object = 0, chunk = 0;
    const Stuff& st = stuffAt(h.body, h.point, &object, &chunk);
    // Stopped in it: the round stays there (not a shrapnel bit; not in steel, where it flattens and drops).
    if (h.stopped && h.mass > 0.005f && !st.sparks && h.body != khy::RigidWorld::kNoBody)
        m_rounds.add(m_rigid->world(), h.body, h.point, h.velocity, h.mass > 0.02f ? 1.8f : h.mass > 0.009f ? 1.1f : 0.75f);
    // What it sounds like: the stuff it hit, louder for more energy (not for
    // every shrapnel bit: the blast covers those).
    if (m_audio && h.mass > 0.005f)
        m_audio->playImpact(h.point, st.sound, std::clamp(h.energy / 3000.0f, 0.25f, 1.0f), uint32_t(m_hits), h.exit ? 0.6f : 1.0f);
    if (std::getenv("KHY_DESTRUCT_DEBUG"))
        std::printf("[destruct] hit %s obj %u at %.2f %.2f %.2f n %.2f %.2f %.2f e %.0f J%s%s%s%s\n", st.name, object, double(h.point.x), double(h.point.y), double(h.point.z),
                    double(h.normal.x), double(h.normal.y), double(h.normal.z), double(h.energy), h.exit ? " exit" : "", h.through ? " through" : "",
                    h.ricochet ? " ricochet" : "", h.stopped ? " stopped" : "");
    const float e = h.energy;
    // A hole (entry) or a torn exit, a bigger one for a rifle.
    // A ricochet leaves a smaller scuff where it glanced off.
    if (m_marksOn && !bent) {
        Mark k;
        k.look.texture = st.name == std::string("glass") ? "crack" : "hole";
        k.look.position = h.point;
        // Struck right on an edge between two pieces the surface normal
        // can point anywhere: lean it towards where the bullet came from.
        const glm::vec3 back = glm::length(h.velocity) > 1e-3f ? -glm::normalize(h.velocity) * (h.exit ? -1.0f : 1.0f) : h.normal;
        k.look.normal = glm::dot(h.normal, back) > 0.7f ? h.normal : glm::normalize(h.normal + back * 2.0f);
        k.look.size = st.holeSize * std::clamp(std::sqrt(e / 500.0f), 0.7f, 3.0f) * (h.exit ? 1.6f : 1.0f) * (st.name == std::string("glass") ? 4.0f : 1.0f) *
                      (h.ricochet ? 0.6f : 1.0f) * m_holeScale;
        k.look.depth = 0.04f;
        k.look.angle = float(m_hits) * 2.399f;
        k.look.color = st.sparks ? glm::vec3(0.75f) : glm::vec3(1.0f);
        if (m_marks.size() >= kMaxMarks) {
            m_app->removeDecal(m_marks.front().decal);
            m_marks.erase(m_marks.begin());
        }
        k.decal = m_app->placeDecal(k.look);
        if (k.decal) {
            k.object = object;
            k.chunk = chunk;
            if (object) {
                const glm::mat4 t = m_breakables->rigid().chunkTransform(object, chunk);
                const glm::mat4 inv = glm::inverse(t);
                k.local = glm::vec3(inv * glm::vec4(h.point, 1.0f));
                k.localNormal = glm::mat3(inv) * k.look.normal;
                k.placedAt = t;
            }
            m_marks.push_back(k);
        }
    }
    // Dust and chips, or sparks off metal.
    khy::ParticleLibrary::Spot spot;
    spot.position = h.point;
    spot.normal = h.normal;
    spot.scale = std::clamp(std::sqrt(e / 1500.0f), 0.35f, 1.6f);
    if (st.sparks) {
        m_fx->sparks(h.point, h.normal, h.ricochet ? 14 : 8, h.ricochet ? 9.0f : 5.0f);
        m_fxLib->play("sparks", spot);
    } else {
        const std::string name = st.name;
        m_fxLib->play(name == "glass" ? "glass_shatter" : name == "wood" ? "wood_chips" : name == "soil" || name == "gravel" ? "impact_dirt" : name == "cardboard" ? "dust" : "stone_chips", spot);
        m_fx->smoke(h.point + h.normal * 0.03f, h.normal * 0.8f, st.chip, 0.12f + std::min(e, 4000.0f) * 0.00004f, 1.2f, 0.5f);
        if (m_chipsOn) {
            const int n = st.brittle ? std::clamp(int(e / 180.0f), 1, 7) : std::clamp(int(e / 600.0f), 1, 3);
            spawnChips(h.point, h.normal, h.velocity, st.chip, n, st.brittle ? 0.022f : 0.03f);
        }
    }
    // A steel plate dents where it's hit (on the side it's hit from).
    for (Plate& p : m_plates)
        if (p.body == h.body && !h.ricochet) {
            const glm::mat4 inv = glm::inverse(p.transform);
            const glm::vec3 lp = glm::vec3(inv * glm::vec4(h.point, 1.0f));
            const glm::vec3 ld = glm::normalize(glm::mat3(inv) * h.velocity);
            // What the round does to this plate (MaterialInfo::impact, physics research 8.2): the dent's depth from its
            // energy against the metal's yield and the plate's thickness, as wide as the round plus that depth.
            const khy::MaterialInfo* m = khy::MaterialLibrary::shared().find(p.material);
            khy::MaterialInfo::Impact blow;
            blow.mass = h.mass;
            blow.radius = 0.0045f;
            blow.speed = glm::length(h.velocity);
            blow.thickness = 2.0f * std::min({ p.halfSize.x, p.halfSize.y, p.halfSize.z });
            blow.size = 2.0f * std::max({ p.halfSize.x, p.halfSize.y, p.halfSize.z });
            const khy::MaterialInfo::Response r = m ? m->impact(blow) : khy::MaterialInfo::Response{};
            const float depth = std::min(0.5f * p.dents.maxDepth, r.depth);
            const size_t torn = p.dents.tornTriangles();
            if (depth > 0.0f) p.dents.dent(lp, ld, std::max(r.radius, 0.02f), depth);
            tornBy(p, torn, "a bullet");
        }
    // A breakable's joints near the hit take the blow: its momentum (a
    // 9 mm ~3 N s, a 7.62 ~8 N s) wears the bonds there down, so a few
    // shots chip a brick loose, a burst cuts through planks. After the
    // bullets have flown this step: the exit hit still names this body.
    if (object && !h.exit && !h.ricochet) {
        const float speed = glm::length(h.velocity);
        const glm::vec3 dir = speed > 1e-3f ? h.velocity / speed : -h.normal;
        const float momentum = h.mass * speed;
        m_strikes.push_back({ object, h.point, dir * (momentum * 0.35f * m_damage), speed });
        // And the piece it hit wears: enough of it and the piece crumbles
        // (a few pistol shots, one rifle shot for a brick; a .50 takes the
        // pieces round it too).
        m_wears.push_back({ object, chunk, e * m_damage, h.point, dir, h.normal });
    }
}

uint32_t DestructionDemoModule::crumbleChunk(uint32_t object, uint32_t chunk, float spread, const glm::vec3& push) {
    return m_wear->crumble(object, chunk, spread, push);
}

void DestructionDemoModule::wear(uint32_t object, uint32_t chunk, float energy, const glm::vec3& point, const glm::vec3& dir, const glm::vec3& normal) {
    std::vector<Wear::Broke> broke;
    m_wear->scale = m_toughness;
    m_wear->add(object, chunk, energy, point, dir, normal, &broke);
    dustFrom(broke, normal);
}

// Each piece that crumbled puffs dust of its colour off the face it was hit on.
void DestructionDemoModule::dustFrom(const std::vector<Wear::Broke>& broke, const glm::vec3& normal) {
    for (const Wear::Broke& b : broke)
        m_fx->smoke(b.centre + normal * 0.05f, normal * 1.0f, stuff(b.material).chip, 0.25f + std::min(b.left, 20000.0f) * 0.00002f, 1.6f, 0.55f);
}

// What a blast looks and sounds like: fireball, flash, boom, the camera
// shaken (more when close), scorch marks round it.
void DestructionDemoModule::boomAt(const glm::vec3& at, const glm::vec3& normal, float power) {
    khy::ParticleLibrary::Spot spot;
    spot.position = at;
    spot.normal = normal;
    spot.scale = std::clamp(power, 0.5f, 2.5f);
    m_fxLib->play("explosion", spot);
    flash(at + normal * 0.3f, glm::vec3(1.0f, 0.62f, 0.3f), 400.0f * power, 14.0f * std::sqrt(power), 0.25f);
    playEvent("explosion", m_sndBoom, at, 1.0f, 250.0f, m_rng.range(0.92f, 1.05f), 1.0f);
    if (m_player) {
        const float d = glm::length(m_player->feet() + glm::vec3(0.0f, 1.2f, 0.0f) - at);
        m_player->shake(std::clamp(0.12f * power / std::max(d * 0.25f, 1.0f), 0.0f, 0.12f));
    }
    scorch(at, 1.4f * std::sqrt(power));
}

void DestructionDemoModule::explode(const glm::vec3& at) {
    khy::RigidWorld& w = m_rigid->world();
    khy::RigidBreakables& rb = m_breakables->rigid();
    const float p = m_grenadePower;
    std::printf("[destruct] grenade burst at %.2f %.2f %.2f (radius %.2f m, DemoBlast sent to the scripts)\n", double(at.x), double(at.y), double(at.z),
                double(1.8f * std::sqrt(p))); // G257: where it went off, to compare with the site's walls (x -4, z -48)
    // The blast breaks joints round it and throws what came loose.
    rb.blast(at, 700.0f * p, 1.8f * std::sqrt(p), 5.0f * p);
    if (m_wakeOn) wakeBlast(at, 1.8f * std::sqrt(p) + 1.0f, 0.15f * p); // row 29c: the placed things near it dent
    // G257 r7 (BUILD be78b53e6: the grenade left the material site's wood wall whole): the site's walls are the scripts'
    // breakables (material_site.lua, breakable.box), not this module's, so this blast never reached them. The scripts
    // get it as the "DemoBlast" hook (x, y, z, radius, impulse, push); material_site.lua passes it to breakable.blast,
    // which breaks Jolt and FEMFX walls alike.
    if (auto* scripts = m_app->getModule<khy::ScriptModule>(); scripts && scripts->hasVm())
        scripts->vm().callHook("DemoBlast", at.x, at.y, at.z, 1.8f * std::sqrt(p), 700.0f * p, 5.0f * p);
    // Pieces close to it are shattered outright.
    std::vector<std::pair<uint32_t, uint32_t>> close;
    for (uint32_t id : std::vector<uint32_t>(m_objects)) {
        const khy::RigidFracture* f = rb.fracture(id);
        for (uint32_t c = 0; f && c < f->chunks.size(); ++c) {
            if (!rb.chunkPresent(id, c)) continue;
            const glm::vec3 centre = glm::vec3(rb.chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f));
            if (glm::length(centre - at) < 0.7f * std::sqrt(p)) close.emplace_back(id, c);
        }
    }
    if (close.size() > 10) close.resize(10);
    for (const auto& [id, c] : close) {
        const khy::RigidFracture* f = rb.fracture(id);
        if (!f || !rb.chunkPresent(id, c)) continue;
        const glm::vec3 centre = glm::vec3(rb.chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f));
        const glm::vec3 out = glm::length(centre - at) > 1e-3f ? glm::normalize(centre - at) : glm::vec3(0.0f, 1.0f, 0.0f);
        crumbleChunk(id, c, 3.0f * p, out * 6.0f * p);
    }
    // Shrapnel: real fragments, flown like bullets (holes, chips, dents).
    for (int i = 0; i < 48; ++i) {
        glm::vec3 dir;
        do {
            dir = glm::vec3(m_rng.range(-1.0f, 1.0f), m_rng.range(-0.6f, 1.0f), m_rng.range(-1.0f, 1.0f));
        } while (glm::dot(dir, dir) < 0.05f || glm::dot(dir, dir) > 1.0f);
        dir = glm::normalize(dir);
        m_shots->fire(at + dir * 0.06f, dir * 650.0f, khy::Projectiles::Type{ 0.003f, 0.004f, 40.0f, 1.0f, 2 });
    }
    // Loose things round it are thrown.
    auto shove = [&](khy::RigidWorld::BodyId b) {
        const glm::vec3 d = glm::vec3(w.transform(b)[3]) - at;
        const float dist = glm::length(d);
        if (dist > 5.0f || dist < 1e-3f) return;
        w.addImpulse(b, d / dist * (w.mass(b) * 8.0f * p * (1.0f - dist / 5.0f)), glm::vec3(w.transform(b)[3]));
    };
    for (auto b : m_crates) shove(b);
    for (const Ball& b : m_balls) shove(b.body);
    for (const Chip& c : m_chips) shove(c.body);
    if (m_car.body != khy::RigidWorld::kNoBody) shove(m_car.body);
    m_fx->sparks(at, glm::vec3(0.0f, 1.0f, 0.0f), 60, 14.0f);
    boomAt(at, glm::vec3(0.0f, 1.0f, 0.0f), p);
    for (int k = 0; k < 6; ++k)
        m_fx->smoke(at + glm::vec3(m_rng.range(-0.3f, 0.3f), m_rng.range(0.0f, 0.3f), m_rng.range(-0.3f, 0.3f)),
                    glm::vec3(m_rng.range(-2.5f, 2.5f), m_rng.range(0.5f, 3.0f), m_rng.range(-2.5f, 2.5f)), glm::vec3(0.3f, 0.29f, 0.27f), 1.0f * p, 3.0f, 0.7f);
}

void DestructionDemoModule::breach() {
    m_detonateIn = -1.0f;
    if (m_c4.empty()) return;
    khy::RigidBreakables& rb = m_breakables->rigid();
    const std::vector<C4> charges = m_c4;
    m_c4.clear();
    for (const C4& c : charges) {
        glm::vec3 at = c.at, n = c.normal;
        if (c.object) {
            if (!rb.chunkPresent(c.object, c.chunk)) continue; // what it was on has gone
            const glm::mat4 t = rb.chunkTransform(c.object, c.chunk);
            at = glm::vec3(t * glm::vec4(c.local, 1.0f));
            n = glm::normalize(glm::mat3(t) * c.localNormal);
        }
        // The hole: an upright oval on the wall, m_breachSize wide and 1.35x
        // as tall, through the wall (up to 0.7 m deep).
        const glm::vec3 side = std::fabs(n.y) < 0.9f ? glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), n)) : glm::vec3(1.0f, 0.0f, 0.0f);
        const glm::vec3 up = glm::cross(n, side);
        const float a = m_breachSize * 0.5f, b = a * (std::fabs(n.y) < 0.9f ? 1.35f : 1.0f);
        if (std::getenv("KHY_DESTRUCT_DEBUG"))
            std::printf("[destruct] C4 at %.2f %.2f %.2f facing %.2f %.2f %.2f\n", double(at.x), double(at.y), double(at.z), double(n.x), double(n.y), double(n.z));
        for (uint32_t id : std::vector<uint32_t>(m_objects)) {
            const khy::RigidFracture* f = rb.fracture(id);
            if (!f) continue;
            std::vector<uint32_t> inHole;
            std::vector<float> howFar;
            for (uint32_t k = 0; k < f->chunks.size(); ++k) {
                if (!rb.chunkPresent(id, k)) continue;
                const std::string mat = f->materials.empty() ? "stone" : f->materials[std::min<size_t>(f->chunks[k].material, f->materials.size() - 1)].name;
                if (mat == "steel") continue; // a breaching charge doesn't cut the frame
                const glm::vec3 d = glm::vec3(rb.chunkTransform(id, k) * glm::vec4(f->chunks[k].centre, 1.0f)) - at;
                const float depth = -glm::dot(d, n);
                if (depth < -0.15f || depth > 0.7f) continue;
                const float u = glm::dot(d, side) / a, v = glm::dot(d, up) / b;
                const float r = u * u + v * v;
                if (r > 1.0f) continue;
                inHole.push_back(k);
                howFar.push_back(r);
            }
            if (inHole.empty()) continue;
            // Every joint of those pieces goes at once (one rebuild) ...
            std::vector<std::pair<uint32_t, uint32_t>> cut;
            for (uint32_t k : inHole)
                for (uint32_t bnd : f->bondsOfChunk[k])
                    if (!f->bonds[bnd].broken()) cut.emplace_back(f->bonds[bnd].a, f->bonds[bnd].b);
            if (!cut.empty()) rb.applyBrokenBorders(id, cut);
            // ... the middle goes to dust, the rest is blown through, the
            // outer ring in smaller bits.
            size_t crumbled = 0;
            for (size_t i = 0; i < inHole.size(); ++i) {
                const uint32_t k = inHole[i];
                if (!rb.chunkPresent(id, k)) continue;
                const glm::vec3 centre = glm::vec3(rb.chunkTransform(id, k) * glm::vec4(f->chunks[k].centre, 1.0f));
                if (howFar[i] < 0.2f) {
                    m_fx->smoke(centre, -n * 3.0f, glm::vec3(0.6f, 0.58f, 0.55f), 0.6f, 3.0f, 0.65f);
                    rb.takeChunk(id, k);
                    continue;
                }
                const glm::vec3 throwIt = -n * (9.0f - 5.0f * howFar[i]) + (centre - at) * 2.0f;
                if (crumbled < 24 && crumbleChunk(id, k, 2.0f, throwIt)) {
                    ++crumbled;
                    continue;
                }
                const khy::RigidWorld::BodyId body = rb.bodyOf(id, k);
                if (body != khy::RigidWorld::kNoBody && !rb.anchored(id, k)) m_rigid->world().setVelocity(body, throwIt);
            }
            if (std::getenv("KHY_DESTRUCT_DEBUG")) std::printf("[destruct] breach: %zu pieces in the hole, %zu crumbled\n", inHole.size(), crumbled);
        }
        // The blast round the hole (task 218-3): the charge hurt only what it touched. Joints within
        // m_breachBlast m weaken (less the further off), what came loose is thrown, and loose things
        // (crates, balls, chips, the car) in reach are shoved, all falling off with the distance.
        if (m_breachBlast > 0.0f) {
            const float power = std::max(0.7f, m_breachSize / 1.2f);
            rb.blast(at + n * 0.2f, 450.0f * power, m_breachBlast, 4.0f * power);
            khy::RigidWorld& w = m_rigid->world();
            auto shove = [&](khy::RigidWorld::BodyId bd) {
                const glm::vec3 d = glm::vec3(w.transform(bd)[3]) - at;
                const float dist = glm::length(d);
                if (dist > m_breachBlast || dist < 1e-3f) return;
                w.addImpulse(bd, d / dist * (w.mass(bd) * 8.0f * power * (1.0f - dist / m_breachBlast)), glm::vec3(w.transform(bd)[3]));
            };
            for (auto bd : m_crates) shove(bd);
            for (const Ball& bl : m_balls) shove(bl.body);
            for (const Chip& ch : m_chips) shove(ch.body);
            if (m_car.body != khy::RigidWorld::kNoBody) shove(m_car.body);
        }
        m_fx->sparks(at, n, 50, 12.0f);
        boomAt(at, n, std::max(0.7f, m_breachSize / 1.2f));
        for (int k = 0; k < 8; ++k)
            m_fx->smoke(at + side * m_rng.range(-a, a) + up * m_rng.range(-b, b), n * m_rng.range(0.5f, 2.5f) + glm::vec3(0.0f, 0.5f, 0.0f),
                        glm::vec3(0.55f, 0.53f, 0.5f), 0.9f, 3.5f, 0.65f);
    }
}

size_t DestructionDemoModule::piecesApart() const {
    size_t n = 0;
    for (uint32_t id : m_objects) {
        const size_t b = m_breakables->rigid().bodyCount(id);
        if (b > 1) n += b - 1;
    }
#if KHY_ENABLE_FEMFX
    // The material site's walls are FEMFX breakables (G257): their splits count too.
    if (const auto* femfx = m_app->getModule<khy::PhysicsModule>()) n += femfx->piecesApart();
#endif
    return n;
}

void DestructionDemoModule::updateMarks() {
    if (!m_breakables) return;
    khy::RigidBreakables& rb = m_breakables->rigid();
    for (size_t i = 0; i < m_marks.size();) {
        Mark& k = m_marks[i];
        if (!k.object) {
            ++i;
            continue;
        }
        if (!rb.has(k.object) || !rb.chunkPresent(k.object, k.chunk)) {
            // The piece it was on crumbled: the hole goes onto what is behind
            // it now (the bits, the piece under), if anything is close.
            m_app->removeDecal(k.decal);
            k.decal = 0;
            const glm::vec3 n = k.look.normal;
            const khy::RigidWorld::RayHit h = m_rigid->world().raycastWithDebris(k.look.position + n * 0.05f, -n, 0.2f);
            uint32_t object = 0, chunk = 0;
            if (h.hit && khy_destruct::pieceAt(rb, h.body, h.point, object, chunk)) {
                const glm::mat4 t = rb.chunkTransform(object, chunk);
                const glm::mat4 inv = glm::inverse(t);
                k.look.position = h.point;
                k.look.normal = h.normal;
                k.object = object;
                k.chunk = chunk;
                k.local = glm::vec3(inv * glm::vec4(h.point, 1.0f));
                k.localNormal = glm::mat3(inv) * h.normal;
                k.placedAt = t;
                k.decal = m_app->placeDecal(k.look);
            }
            if (!k.decal) {
                m_marks.erase(m_marks.begin() + std::ptrdiff_t(i));
                continue;
            }
            ++i;
            continue;
        }
        const glm::mat4 t = rb.chunkTransform(k.object, k.chunk);
        if (glm::length(glm::vec3(t[3] - k.placedAt[3])) > 0.002f || glm::length(glm::vec3(t[0] - k.placedAt[0])) > 0.002f) {
            // The piece moved: the hole goes with it.
            m_app->removeDecal(k.decal);
            k.look.position = glm::vec3(t * glm::vec4(k.local, 1.0f));
            k.look.normal = glm::normalize(glm::mat3(t) * k.localNormal);
            k.decal = m_app->placeDecal(k.look);
            k.placedAt = t;
        }
        ++i;
    }
}

void DestructionDemoModule::rebuildMeshes() {
    khy::RigidWorld& w = m_rigid->world();
    std::vector<khy::Vertex> v;
    std::vector<uint32_t> idx;
    // Only the lists that changed (else the GPU has them already): the
    // street still held only when something broke off it, the loose pieces
    // when they moved.
    khy::Stopwatch piecesSw;
    const std::vector<khy::Vertex> *held = nullptr, *loose = nullptr, *resting = nullptr, *glass = nullptr;
    const unsigned changed = m_breakables->meshLists(held, loose, resting, glass);
    m_piecesMs = piecesSw.ms();
    m_pieceVertices = held->size() + loose->size() + resting->size() + glass->size();
    khy::Stopwatch uploadSw;
    const size_t most = std::max({ held->size(), loose->size(), resting->size(), glass->size() });
    if (m_soupIndices.size() < most) {
        const size_t had = m_soupIndices.size();
        m_soupIndices.resize(most);
        std::iota(m_soupIndices.begin() + std::ptrdiff_t(had), m_soupIndices.end(), uint32_t(had));
    }
    auto send = [&](khy::DynamicMeshRenderer& to, const std::vector<khy::Vertex>& from) {
        idx.assign(m_soupIndices.begin(), m_soupIndices.begin() + std::ptrdiff_t(from.size()));
        to.upload(from, idx);
    };
    m_listsSent = changed;
    if (changed & khy::ScriptBreakables::kHeldBit) send(*m_solid, *held);
    if (changed & khy::ScriptBreakables::kLooseBit) send(*m_loose, *loose);
    if (changed & khy::ScriptBreakables::kRestBit) send(*m_rest, *resting);
    if (changed & khy::ScriptBreakables::kGlassBit) send(*m_glass, *glass);
    idx.clear();
    m_uploadMs = uploadSw.ms();
    v.clear();
    idx.clear();
    for (const Chip& c : m_chips) khy::appendBox(v, idx, w.transform(c.body), c.size * 0.5f, c.color);
    m_chipMesh->upload(v, idx);
    v.clear();
    idx.clear();
    for (auto b : m_crates) khy::appendBox(v, idx, w.transform(b), glm::vec3(0.25f), glm::vec3(0.62f, 0.45f, 0.28f));
    for (const Post& p : m_statics) khy::appendBox(v, idx, w.transform(p.body), p.half, glm::vec3(0.3f, 0.3f, 0.32f));
    // The crane's chain (144d), with the boxes and with Synty's crane alike: dark steel links.
    // (r3, BUILD 18d740028: drawn as solid 0.1 m bars end to end they read as one smooth cable.) Each link is an open
    // ring: two side bars and two end bars round a hole, every other one turned a quarter round the chain.
    // (r4, BUILD b302d76a4, "the crane looks disjointed, the pieces floating": drawn where the link bodies were, the
    // links came apart under the 2.5 t ball's swing (12 kg links on ball joints stretch), and the chain's foot hung
    // off the ball. The links are drawn along the rope itself now, from the trolley to the ball's top, each reaching
    // into the next one's hole, so chain, trolley and ball always meet; when the rope is slack the chain sags
    // (a parabola as long as the rope). The link bodies stay for what they hit.)
    if (m_craneChainOn && m_crane.trolley != khy::RigidWorld::kNoBody && m_crane.ball != khy::RigidWorld::kNoBody &&
        !m_crane.links.empty()) {
        const glm::vec3 top = glm::vec3(w.transform(m_crane.trolley)[3]);
        // (r5, BUILD 5d4b9a34d: a short rod beside the chain above the ball, ending in the air.) The chain ended at the
        // physics ball's own top, which turns with the ball, while Synty's ball is drawn hanging toward the trolley with
        // its shank (that rod) on top: the two parted. The chain now hooks onto the shank's top; with the boxes' ball,
        // onto the ball's top toward the trolley.
        const glm::vec3 centre = glm::vec3(w.transform(m_crane.ball)[3]);
        const glm::vec3 toTop = glm::length(top - centre) > 1e-3f ? glm::normalize(top - centre) : glm::vec3(0.0f, 1.0f, 0.0f);
        const glm::vec3 bottom = m_craneLook.have ? m_craneLook.chainTop : centre + toTop * m_craneBallRadius;
        const float span = glm::length(bottom - top);
        // as long as the rope from the trolley to the ball's centre, less what the shank (or the ball) takes of it
        const float below = m_craneLook.have ? glm::length(m_craneLook.chainTop - centre) : m_craneBallRadius;
        const float rope = std::max(span, m_crane.ropeLength - below);
        const float sag = span > 0.1f ? std::min(rope * 0.5f, std::sqrt(std::max(0.0f, 3.0f * span * (rope - span) / 8.0f))) : 0.0f;
        const auto along = [&](float t) { return glm::mix(top, bottom, t) - glm::vec3(0.0f, sag * 4.0f * t * (1.0f - t), 0.0f); };
        constexpr float kPitch = 0.22f;                  // m from one link's middle to the next's
        constexpr float kBar = 0.018f, kWide = 0.065f;   // half the bar's thickness, half the ring's width (m)
        const float half = kPitch * 0.5f / 0.72f;        // a link 1.4 pitches long: its ends sit in its neighbours' holes
        const glm::vec3 steel(0.18f, 0.18f, 0.2f);
        const int n = std::clamp(int(std::lround(rope / kPitch)), 4, 400);
        for (int k = 0; k < n; ++k) {
            const glm::vec3 a = along(float(k) / float(n)), b = along(float(k + 1) / float(n));
            const glm::vec3 y = glm::length(b - a) > 1e-4f ? glm::normalize(b - a) : glm::vec3(0.0f, -1.0f, 0.0f);
            const glm::vec3 ref = std::fabs(y.y) < 0.9f ? glm::vec3(0.0f, 1.0f, 0.0f) : glm::vec3(1.0f, 0.0f, 0.0f);
            glm::vec3 x = glm::normalize(glm::cross(y, ref));
            glm::vec3 z = glm::cross(x, y);
            if (k % 2 == 1) std::swap(x, z);
            const glm::mat4 linkAt(glm::vec4(x, 0.0f), glm::vec4(y, 0.0f), glm::vec4(z, 0.0f), glm::vec4(0.5f * (a + b), 1.0f));
            for (const float sign : { -1.0f, 1.0f }) {
                khy::appendBox(v, idx, linkAt * glm::translate(glm::mat4(1.0f), glm::vec3((kWide - kBar) * sign, 0.0f, 0.0f)),
                               glm::vec3(kBar, half, kBar), steel);
                khy::appendBox(v, idx, linkAt * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, (half - kBar) * sign, 0.0f)),
                               glm::vec3(kWide, kBar, kBar), steel);
            }
        }
    }
    if (m_crane.trolley != khy::RigidWorld::kNoBody && !m_craneLook.have) {
        // Mast, boom (and its counter-jib), trolley and rope, in crane yellow (Synty's crane when the pack is in).
        const glm::vec3 yellow(0.85f, 0.65f, 0.1f);
        const float yaw = glm::radians(m_crane.yaw);
        const glm::vec3 along(std::cos(yaw), 0.0f, std::sin(yaw));
        const glm::mat4 turn = glm::rotate(glm::mat4(1.0f), -yaw, glm::vec3(0, 1, 0));
        khy::appendBox(v, idx, glm::translate(glm::mat4(1.0f), m_crane.mast + glm::vec3(0.0f, m_crane.height * 0.5f, 0.0f)), glm::vec3(0.6f, m_crane.height * 0.5f, 0.6f), yellow);
        const float jib = 20.0f, counter = 6.0f;
        khy::appendBox(v, idx, glm::translate(glm::mat4(1.0f), m_crane.mast + glm::vec3(0.0f, m_crane.height + 0.5f, 0.0f) + along * ((jib - counter) * 0.5f)) * turn, glm::vec3((jib + counter) * 0.5f, 0.4f, 0.4f), yellow);
        khy::appendBox(v, idx, glm::translate(glm::mat4(1.0f), m_crane.mast + glm::vec3(0.0f, m_crane.height + 0.2f, 0.0f) - along * (counter - 1.0f)) * turn, glm::vec3(1.0f, 0.8f, 0.8f), glm::vec3(0.4f)); // the counterweight
        const glm::vec3 tip = glm::vec3(w.transform(m_crane.trolley)[3]);
        khy::appendBox(v, idx, glm::translate(glm::mat4(1.0f), tip + glm::vec3(0.0f, 0.1f, 0.0f)) * turn, glm::vec3(0.5f, 0.2f, 0.5f), glm::vec3(0.3f));
        const glm::vec3 top = glm::vec3(w.transform(m_crane.ball) * glm::vec4(0.0f, m_craneBallRadius, 0.0f, 1.0f));
        const glm::vec3 d = tip - top;
        const float len = glm::length(d);
        if (len > 1e-3f && m_crane.links.empty()) {
            const glm::vec3 y = d / len;
            const glm::vec3 x = glm::normalize(glm::cross(y, std::fabs(y.z) < 0.9f ? glm::vec3(0, 0, 1) : glm::vec3(1, 0, 0)));
            glm::mat4 m(glm::vec4(x, 0.0f), glm::vec4(y, 0.0f), glm::vec4(glm::cross(x, y), 0.0f), glm::vec4((tip + top) * 0.5f, 1.0f));
            khy::appendBox(v, idx, m, glm::vec3(0.025f, len * 0.5f, 0.025f), glm::vec3(0.15f));
        }
    }
    if (m_car.body != khy::RigidWorld::kNoBody) {
        // Its wheels (not dented: they're hidden under it anyway).
        const glm::mat4 cm = w.transform(m_car.body);
        for (int k = 0; k < 4; ++k) {
            const glm::vec3 at((k & 1) ? 1.35f : -1.35f, -m_car.size.y * 0.5f + 0.05f, (k & 2) ? 0.8f : -0.8f);
            khy::appendBox(v, idx, cm * glm::translate(glm::mat4(1.0f), at), glm::vec3(0.33f, 0.33f, 0.12f), glm::vec3(0.08f));
        }
    }
    m_crateMesh->upload(v, idx);
    // Spent cases, in brass.
    v.clear();
    idx.clear();
    for (const Case& c : m_cases) khy::appendBox(v, idx, w.transform(c.body), c.half, glm::vec3(0.78f, 0.58f, 0.25f));
    m_caseMesh->upload(v, idx);
    if (m_car.body != khy::RigidWorld::kNoBody && m_car.uploaded != m_car.shell.version() + 1) {
        std::vector<khy::Vertex> cv(m_car.shell.positions().size());
        for (size_t i = 0; i < cv.size(); ++i) cv[i] = khy::Vertex{ m_car.shell.positions()[i], glm::vec3(0.75f, 0.12f, 0.1f), m_car.shell.normals()[i], glm::vec2(0.0f) };
        m_car.mesh->upload(cv, m_car.shell.indices());
        m_car.uploaded = m_car.shell.version() + 1;
    }
    for (Plate& p : m_plates)
        if (p.uploaded != p.dents.version()) {
            std::vector<khy::Vertex> pv(p.dents.positions().size());
            const glm::vec3 col = p.material == "steel" ? glm::vec3(0.36f, 0.37f, 0.4f) : colorOf(p.material);
            for (size_t i = 0; i < pv.size(); ++i) pv[i] = khy::Vertex{ p.dents.positions()[i], col, p.dents.normals()[i], glm::vec2(0.0f) };
            p.mesh->upload(pv, p.dents.indices());
            p.uploaded = p.dents.version();
        }
    // Tracers: each bullet's whole path this frame, fading (khy::ShotTrails).
    v.clear();
    idx.clear();
    m_trails.build(m_app->camera().position, v, idx);
    m_tracerMesh->upload(v, idx);
    // Bullets stuck where they stopped (khy::StuckRounds), following what they are in.
    m_rounds.update(m_rigid->world());
    v.clear();
    idx.clear();
    m_rounds.build(m_rigid->world(), v, idx);
    m_roundMesh->upload(v, idx);
    // Crosshair: a small cross half a metre ahead of the eye.
    const khy::Camera& cam = m_app->camera();
    const glm::vec3 f = glm::normalize(cam.target - cam.position);
    const glm::vec3 r = glm::normalize(glm::cross(f, glm::vec3(0, 1, 0))), up = glm::cross(r, f);
    const glm::vec3 c = cam.position + f * 0.5f;
    v.clear();
    idx.clear();
    auto bar = [&](const glm::vec3& along, const glm::vec3& across) {
        const uint32_t base = uint32_t(v.size());
        for (const glm::vec3& p : { c - along - across, c + along - across, c + along + across, c - along + across })
            v.push_back(khy::Vertex{ p, glm::vec3(1.0f), -f, glm::vec2(1.0f, 0.0f) });
        idx.insert(idx.end(), { base, base + 1, base + 2, base, base + 2, base + 3, base, base + 2, base + 1, base, base + 3, base + 2 });
    };
    bar(r * 0.006f, up * 0.0008f);
    bar(up * 0.006f, r * 0.0008f);
    m_crosshair->upload(v, idx);
}

void DestructionDemoModule::update(const khy::UpdateContext& ctx) {
    m_app->camera().farPlane = std::max(m_app->camera().farPlane, 1200.0f); // the mountains round the yard (scripts/game.lua) are 150-450 m off
    khy::Stopwatch sw;
    const float dt = std::min(ctx.dt, 0.05f);
    m_hammering = false;
    reshapeTornPlates();
    if (m_input) {
        // Tools and scenes follow the d-pad, the number keys, LB/RB and Tab
        // through khy::DemoControlsModule (defineInput).
        // KHY_DESTRUCT_CAB=1: in the cab from the start, the camera turning round the crane (pictures of the orbit camera)
        static const bool cabEnv = std::getenv("KHY_DESTRUCT_CAB") != nullptr;
        const bool cabNow = cabEnv && m_scene == kCrane && !m_inCrane && m_crane.trolley != khy::RigidWorld::kNoBody;
        if (cabEnv && m_inCrane) m_craneCamYaw += 12.0f * dt;
        if (m_scene == kCrane && (pressed("interact") || cabNow)) {
            m_inCrane = !m_inCrane;
            if (m_player) m_player->setControlsTaken(m_inCrane);
            if (m_inCrane) {
                // the orbit starts where the walking camera looked from
                const glm::vec3 off = m_app->camera().position - m_crane.mast;
                m_craneCamYaw = glm::degrees(std::atan2(off.x, off.z));
            }
        }
        if (m_scene != kCrane && m_inCrane) {
            m_inCrane = false;
            if (m_player) m_player->setControlsTaken(false);
        }
        if (m_scene == kImplode && pressed(khy::demo_controls::kUse)) detonate();
        // The slab's rain of explosions, at random spots round the player on the block.
        if (m_scene == kSlab && m_chainOn && m_player) {
            m_chainLeft -= dt;
            int fired = 0;
            while (m_chainLeft <= 0.0f && fired++ < 6) {
                m_chainLeft += 1.0f / std::max(m_chainRate, 0.1f);
                const glm::vec3 me = m_player->feet();
                const float a = m_rng.range(0.0f, 6.2831853f), r = m_chainReach * std::sqrt(m_rng.unit());
                explode(glm::vec3(me.x + std::cos(a) * r, m_slabTop + 0.05f, me.z + std::sin(a) * r));
            }
        }
        // The second action: the detonator when charges are on (or the
        // implosion), else, with a gun in hand, a reload.
        if (pressed(khy::demo_controls::kUse)) {
            if (gunTool() && m_c4.empty() && m_scene != kImplode) reloadGun();
            else armCharges(); // a beep from the detonator, then they go
        }
        if (pressed(khy::demo_controls::kReset)) loadScene(m_scene);
        m_cooldown -= dt;
        if (m_inCrane) {
            // the crane has the triggers (updateCrane)
        } else if (m_digger.in) {
            // the excavator has the triggers (updateDigger)
        } else if (m_scene == kCar) {
            if (pressed("fire")) launchCar();
        } else if (m_tool == kJackhammer) {
            if (held("fire")) jackhammer(dt);
        } else if (m_tool == kSledge && sledgeOut()) { // KD's two-handed swing (first person: fire() below)
            if (pressed("fire")) sledgeSwing(false);
            else if (pressed("aim")) sledgeSwing(true);
        } else if (pressed("fire") && m_cooldown <= 0.0f) {
            // One press, one shot, for every tool (Kees 2026-11-13: "click to
            // shoot, not let it shoot automatically").
            fire();
        }
    }
    // KHY_DESTRUCT_VIEW="x,y,z,tx,ty,tz": the camera fixed there, looking
    // at the target (headless checks and videos from a chosen side).
    if (const char* e = std::getenv("KHY_DESTRUCT_VIEW")) {
        float c[6] = {};
        if (khy::parseFloats(e, c, 6) == 6) {
            m_app->camera().position = glm::vec3(c[0], c[1], c[2]);
            m_app->camera().target = glm::vec3(c[3], c[4], c[5]);
        }
    } else {
        aimAtWakeThing(); // KHY_DESTRUCT_WAKE_VIEW=<name part>: the camera on that wake thing (WakeThings.cpp)
    }
    // KHY_DESTRUCT_AUTOFIRE=N: fire every N frames at the view's centre (headless runs).
    static const int autofire = std::getenv("KHY_DESTRUCT_AUTOFIRE") ? khy::toInt(std::getenv("KHY_DESTRUCT_AUTOFIRE")) : 0;
    // The env switches below count 60ths of a simulated second, not drawn frames (task 13, SimFrames.h).
    static khy_destruct::SimFrames simFrames;
    simFrames.advance(double(dt));
    const int frame = simFrames.frame();
    const auto every = [&](int n) { return simFrames.every(n); };
    const auto reached = [&](int n) { return simFrames.reached(n); };
    // KHY_DESTRUCT_TOOL wins over the tool a scene picks, for headless runs.
    static const int envTool = std::getenv("KHY_DESTRUCT_TOOL") ? std::clamp(khy::toInt(std::getenv("KHY_DESTRUCT_TOOL")), 0, int(kToolCount) - 1) : -1;
    if (autofire > 0 && envTool >= 0) m_tool = envTool;
    if (autofire > 0 && every(autofire)) {
        if (m_scene == kCar) launchCar();
        else if (m_tool != kJackhammer) fire();
    }
    if (autofire > 0 && m_tool == kJackhammer && m_scene != kCar) jackhammer(dt); // held the whole run
    if (autofire > 0 && m_tool == kJackhammer && m_scene == kStreet) streetWalk(dt);
    // KHY_DESTRUCT_DETONATE=N: set the charges off at frame N; KHY_DESTRUCT_CRANE=m/s: run the trolley out by itself.
    static const int detonateAt = std::getenv("KHY_DESTRUCT_DETONATE") ? khy::toInt(std::getenv("KHY_DESTRUCT_DETONATE")) : 0;
    if (detonateAt > 0 && reached(detonateAt)) {
        detonate();
        breach();
    }
    // KHY_DESTRUCT_HUNT=N (crash hunts, 218-1): every N frames six blasts on
    // random pieces still standing plus one beside the player, while the
    // player walks about; the scene is rebuilt every 15 rounds.
    static const int hunt = std::getenv("KHY_DESTRUCT_HUNT") ? khy::toInt(std::getenv("KHY_DESTRUCT_HUNT")) : 0;
    if (hunt > 0 && m_player) {
        static glm::vec3 walk(1.0f, 0.0f, 0.0f);
        if (every(120)) {
            const float a = m_rng.range(0.0f, 6.2831853f);
            walk = glm::vec3(std::cos(a), 0.0f, std::sin(a));
        }
        m_player->autoWalk(walk, walk);
        if (every(hunt)) {
            static int round = 0;
            if (++round % 15 == 0) loadScene(m_scene);
            khy::RigidBreakables& rb = m_breakables->rigid();
            std::vector<glm::vec3> spots;
            for (uint32_t id : m_objects) {
                const khy::RigidFracture* f = rb.fracture(id);
                for (uint32_t c = 0; f && c < f->chunks.size(); ++c)
                    if (rb.chunkPresent(id, c)) spots.push_back(glm::vec3(rb.chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f)));
            }
            for (int k = 0; k < 6 && !spots.empty(); ++k)
                explode(spots[size_t(m_rng.range(0.0f, float(spots.size()) - 0.01f))]);
            explode(m_player->feet() + walk * 2.5f + glm::vec3(0.0f, 0.5f, 0.0f));
            std::printf("[destruct] hunt round %d: %zu pieces standing\n", round, spots.size());
            std::fflush(stdout);
        }
    }
    static const float craneSpin = std::getenv("KHY_DESTRUCT_CRANE") ? float(khy::toDouble(std::getenv("KHY_DESTRUCT_CRANE"))) : 0.0f;
    m_crane.reach = std::clamp(m_crane.reach + craneSpin * dt, 4.0f, 18.0f);
    // KHY_DESTRUCT_SWING=m/s[@frame]: at that frame (90 if not given) the
    // wrecking ball is pushed away from the building at that speed; it
    // swings out on its rope and back into the building at about that speed
    // (11 m rope: about 3.3 s later), for recordings of a crane hit.
    static const char* swingEnv = std::getenv("KHY_DESTRUCT_SWING");
    static const float swingSpeed = swingEnv ? float(khy::toDouble(swingEnv)) : 0.0f;
    static const int swingAt = swingEnv && std::strchr(swingEnv, '@') ? khy::toInt(std::strchr(swingEnv, '@') + 1) : 90;
    if (swingSpeed > 0.0f && reached(swingAt) && m_scene == kCrane && m_crane.ball != khy::RigidWorld::kNoBody) {
        khy::RigidWorld& w = m_rigid->world();
        // Straight out from the wall it hangs by (the building's side
        // nearest the ball), so it comes back square on.
        const glm::vec3 off = glm::vec3(w.transform(m_crane.ball)[3]) - m_frameOrigin;
        const glm::vec3 away = std::fabs(off.x) >= std::fabs(off.z) ? glm::vec3(off.x < 0.0f ? -1.0f : 1.0f, 0.0f, 0.0f)
                                                                     : glm::vec3(0.0f, 0.0f, off.z < 0.0f ? -1.0f : 1.0f);
        w.setVelocity(m_crane.ball, away * swingSpeed);
        std::printf("[destruct] wrecking ball swung out at %.1f m/s at frame %d\n", double(swingSpeed), frame);
    }
    // Task 144c: a crane clip (KHY_DESTRUCT_SWING) films the side the ball
    // hits, close in, instead of the front from where you start (the hit
    // was edge-on there and the building small). From the first frame, so
    // the clip never cuts: out past the wall the ball hangs by, a little
    // toward the front, at the hit's height, looking at the spot it hits.
    // KHY_DESTRUCT_VIEW still wins; KHY_DESTRUCT_HITCAM=0 turns it off.
    static const bool hitCam = swingSpeed > 0.0f && !std::getenv("KHY_DESTRUCT_VIEW") &&
                               !(std::getenv("KHY_DESTRUCT_HITCAM") && khy::toInt(std::getenv("KHY_DESTRUCT_HITCAM")) == 0);
    if (hitCam && m_scene == kCrane && m_crane.trolley != khy::RigidWorld::kNoBody) {
        float half = 0.0f; // out to the building's outer columns
        for (const auto& c : m_frame.columns) half = std::max({ half, std::fabs(c.foot.x), std::fabs(c.foot.z) });
        const glm::vec3 rest = glm::vec3(m_rigid->world().transform(m_crane.trolley)[3]) - glm::vec3(0.0f, m_crane.ropeLength, 0.0f);
        const glm::vec3 off = rest - m_frameOrigin;
        // The wall it hangs by (as the swing above), the spot on it facing the ball.
        const glm::vec3 side = std::fabs(off.x) >= std::fabs(off.z) ? glm::vec3(off.x < 0.0f ? -1.0f : 1.0f, 0.0f, 0.0f)
                                                                    : glm::vec3(0.0f, 0.0f, off.z < 0.0f ? -1.0f : 1.0f);
        glm::vec3 front(-side.z, 0.0f, side.x); // along the wall, toward where you start (+z)
        if (front.z < -0.5f || (std::fabs(front.z) < 0.5f && front.x < 0.0f)) front = -front;
        glm::vec3 hit = rest - side * glm::dot(off, side) + side * half;
        hit.y = rest.y - 0.5f;
        m_app->camera().position = hit + side * 6.0f + front * 7.0f + glm::vec3(0.0f, 3.5f, 0.0f);
        m_app->camera().target = hit;
    }
    m_time += dt;
    updateCrane(dt);
    showCraneModels();
    if (m_inCrane) craneCamera(dt);
    updateDigger(dt);
    if (m_digger.in) diggerCamera();
    updateWakeThings(dt);
    updateCharges(dt);
    updateCar();
    if (std::getenv("KHY_DESTRUCT_DEBUG") && every(60))
        for (uint32_t id : m_objects) {
            const khy::RigidFracture* f = m_breakables->rigid().fracture(id);
            size_t anchored = 0;
            float high = 0.0f;
            for (uint32_t c = 0; f && c < f->chunks.size(); ++c)
                if (m_breakables->rigid().anchored(id, c)) {
                    ++anchored;
                    high = std::max(high, glm::vec3(m_breakables->rigid().chunkTransform(id, c) * glm::vec4(f->chunks[c].centre, 1.0f)).y);
                }
            const std::vector<float> st = m_breakables->rigid().chunkStress(id);
            const float worst = st.empty() ? 0.0f : *std::max_element(st.begin(), st.end());
            std::printf("[destruct] object %u: %zu bodies, %zu pieces held, highest held at %.1f m, worst joint %.0f%%, %zu gave under weight\n", id,
                        m_breakables->rigid().bodyCount(id), anchored, double(high), double(worst) * 100.0, m_breakables->rigid().stressBreaksLastStep());
        }
    if ((autofire > 0 || detonateAt > 0 || craneSpin != 0.0f) && every(120))
        std::printf("[destruct] frame %d: %zu pieces apart, %zu hits, %zu holes, %zu chips, %zu thrown balls, %zu bullets flying\n", frame, piecesApart(), m_hits, m_marks.size(),
                    m_chips.size(), m_balls.size(), m_shots->shots().size());
    if ((autofire > 0 || detonateAt > 0 || craneSpin != 0.0f || swingSpeed > 0.0f) && every(swingSpeed > 0.0f ? 15 : 120) && m_scene == kCrane && m_crane.ball != khy::RigidWorld::kNoBody) {
        const glm::vec3 at = glm::vec3(m_rigid->world().transform(m_crane.ball)[3]);
        std::printf("[destruct] wrecking ball at %.1f %.1f %.1f, %.1f m/s, trolley %.1f m out\n", double(at.x), double(at.y), double(at.z),
                    double(glm::length(m_rigid->world().velocity(m_crane.ball))), double(m_crane.reach));
    }
    // The world has stepped (RigidBodyModule runs first): breakables
    // take this frame's hits, bullets fly.
    khy::Stopwatch breakSw;
    m_breakables->update(dt, m_rigid->frameContacts());
    const double breakMs = breakSw.ms();
    khy::Stopwatch shotSw;
    m_shots->step(dt);
    m_shotMs = std::max(shotSw.ms(), m_shotMs * 0.97);
    m_trails.flown(*m_shots);
    updateFlyingC4(dt);
    for (const Strike& k : m_strikes) m_breakables->rigid().strike(k.object, k.point, k.push, 0.2f, k.speed);
    m_strikes.clear();
    // What real fracture blew off as dust, puffed where it was.
    {
        const std::vector<glm::vec3> dust = m_breakables->rigid().takeDust();
        for (size_t i = 0; i < dust.size() && i < 24; i += std::max<size_t>(1, dust.size() / 12))
            m_fx->smoke(dust[i], glm::vec3(0.0f, 0.4f, 0.0f), glm::vec3(0.55f, 0.52f, 0.48f), 0.12f, 1.0f, 0.45f);
    }
    if (const size_t cuts = m_breakables->rigid().fracturesLastStep(); cuts && (std::getenv("KHY_DESTRUCT_DEBUG") || std::getenv("KHY_DESTRUCT_FRACTURE_LOG")))
        std::printf("[destruct] fracture: %zu hits cut this frame, %zu pieces cut in all, %.2f ms\n", cuts, m_breakables->rigid().fracturePieces(),
                    m_breakables->rigid().fractureMsLastStep());
    {
        std::vector<PendingWear> wears;
        wears.swap(m_wears);
        for (const PendingWear& k : wears) wear(k.object, k.chunk, k.energy, k.point, k.dir, k.normal);
    }
    // Grenades: their fuses burn, then they go off; an impact grenade goes
    // off as it hits something (armed after 0.15 s in the air: not the hand).
    for (size_t i = 0; i < m_grenades.size();) {
        Grenade& g = m_grenades[i];
        g.fuse -= dt;
        g.age += dt;
#if KHY_ENABLE_FEMFX
        // An impact grenade also goes off against a FEMFX wall (the material site's, G257): this Jolt world never touches it.
        if (g.impact) {
            const glm::vec3 now = glm::vec3(m_rigid->world().transform(g.body)[3]);
            const auto* femfx = m_app->getModule<khy::PhysicsModule>();
            const glm::vec3 d = now - g.last;
            const float len = glm::length(d);
            if (femfx && g.seen && len > 1e-4f) {
                const khy::IPhysicsWorld::Hit ray = femfx->physicsRaycast(g.last, d / len, len);
                if (ray.hit) {
                    g.wall = true;
                    g.wallAt = ray.point - d / len * 0.05f; // on the near side of the face
                    g.fuse = 0.0f;
                }
            }
            g.last = now;
            g.seen = true;
        }
#endif
        if (g.impact && g.age > 0.15f) {
            for (const khy::RigidWorld::Contact& c : m_rigid->frameContacts())
                if ((c.a == g.body || c.b == g.body) && !cosmetic(c.a == g.body ? c.b : c.a)) g.fuse = 0.0f;
            // A touch that started early (or wasn't reported) never shows up
            // again: one that has stopped in the air's place has landed.
            if (glm::length(m_rigid->world().velocity(g.body)) < 1.0f) g.fuse = 0.0f;
        }
        if (m_grenades[i].fuse > 0.0f) {
            ++i;
            continue;
        }
        const glm::vec3 at = m_grenades[i].wall ? m_grenades[i].wallAt : glm::vec3(m_rigid->world().transform(m_grenades[i].body)[3]);
        m_rigid->world().remove(m_grenades[i].body);
        m_grenades.erase(m_grenades.begin() + std::ptrdiff_t(i));
        explode(at);
    }
    m_breakables->crumbleSpeed = m_crumbleSpeed;
    m_breakables->rigid().maxDebris = size_t(m_scene == kStreet ? m_streetDebrisKept : m_debrisKept);
    // Under the breaker the heap is never still: each loose bit sleeps on its own once it is (task 132c).
    m_breakables->rigid().restAfter = m_scene == kStreet ? khy_destruct::kStreetRestAfter : 0.0f;
    m_breakables->rigid().removeBelow = -10.0f; // fell through the yard: gone, not falling for ever
    // KHY_DESTRUCT_DEBUG in the breach scene: what is in the hole's way and what landed outside.
    // Once a simulated second, not once 60 frames: a benchmark run draws 190 frames a second and a video run 60, so "frame 120" was
    // 0.6 s after the blast in one and 2 s in the other, with the pieces still in the hole in the first (A.13: 0 of 9 rays against 9 of 9).
    static double breachClock = 0.0, breachLogged = 0.0;
    breachClock += double(dt);
    static const bool breachDebug = std::getenv("KHY_DESTRUCT_DEBUG") != nullptr;
    const bool breachLog = breachDebug && m_scene == kBreach && breachClock - breachLogged >= 1.0;
    if (breachLog) breachLogged = breachClock;
    if (breachLog) {
        size_t blocking = 0, outside = 0, inside = 0;
        khy::RigidBreakables& rb = m_breakables->rigid();
        for (uint32_t id : m_breakables->ids()) {
            const khy::RigidFracture* f = rb.fracture(id);
            for (uint32_t k = 0; f && k < f->chunks.size(); ++k) {
                if (!rb.chunkPresent(id, k)) continue;
                const glm::vec3 c = glm::vec3(rb.chunkTransform(id, k) * glm::vec4(f->chunks[k].centre, 1.0f));
                // The wall is z -0.25..-0.55; the hole is 1.2 m wide round x = 0, from 0.4 to 2 m up.
                if (std::fabs(c.x) < 0.45f && c.y > 0.55f && c.y < 1.9f && c.z < -0.1f && c.z > -0.7f) ++blocking;
                else if (c.z > -0.15f) ++outside;
                else if (c.z < -0.6f && c.z > -4.6f && std::fabs(c.x) < 2.6f) ++inside;
            }
        }
        // A way through: rays from outside at chest and head height, 0.5 m apart, reach the room.
        int through = 0, rays = 0;
        for (float y : { 1.0f, 1.3f, 1.6f })
            for (float x : { -0.25f, 0.0f, 0.25f }) {
                ++rays;
                const khy::RigidWorld::RayHit h = m_rigid->world().raycast(glm::vec3(x, y, 1.0f), glm::vec3(0.0f, 0.0f, -1.0f), 3.0f);
                if (!h.hit || h.distance > 1.75f) ++through;
            }
        std::printf("[destruct] t=%.1f s (frame %d) breach: %zu pieces in the hole's way, %zu landed outside, %zu inside, %d of %d rays through the hole\n",
                    breachClock, frame, blocking, outside, inside, through, rays);
    }
    khy::RigidWorld& w = m_rigid->world();
    // KHY_DESTRUCT_CONTACTS=1: every second, the contacts loud enough to be
    // heard (over 0.8 m/s) and the fastest of them (what keeps ringing).
    static const bool contactLog = std::getenv("KHY_DESTRUCT_CONTACTS") != nullptr;
    if (contactLog) {
        static size_t loud = 0;
        static khy::RigidWorld::Contact top;
        for (const khy::RigidWorld::Contact& c : m_rigid->frameContacts())
            if (c.speed > 0.8f) {
                ++loud;
                if (c.speed > top.speed) top = c;
            }
        if (every(60)) {
            const uint32_t oa = m_breakables->rigid().ownerOf(top.a), ob = m_breakables->rigid().ownerOf(top.b);
            std::printf("[destruct] frame %d: %zu bodies awake; ", frame, w.lastStepParts().awakeBodies);
            std::printf("%zu loud contacts this second; fastest %.2f m/s at %.2f %.2f %.2f bodies %u (object %u, %s) and %u (object %u, %s)\n", loud,
                        double(top.speed), double(top.point.x), double(top.point.y), double(top.point.z), unsigned(top.a), oa,
                        top.a == khy::RigidWorld::kNoBody ? "-" : (w.mass(top.a) > 0.0f ? "dynamic" : "static/kinematic"), unsigned(top.b), ob,
                        top.b == khy::RigidWorld::kNoBody ? "-" : (w.mass(top.b) > 0.0f ? "dynamic" : "static/kinematic"));
            if (top.a != khy::RigidWorld::kNoBody && top.b != khy::RigidWorld::kNoBody)
                std::printf("[destruct]   their speeds now %.2f and %.2f m/s, spin %.1f and %.1f rad/s, masses %.1f and %.1f kg\n", double(glm::length(w.velocity(top.a))),
                            double(glm::length(w.velocity(top.b))), double(glm::length(w.angularVelocity(top.a))), double(glm::length(w.angularVelocity(top.b))),
                            double(w.mass(top.a)), double(w.mass(top.b)));
            loud = 0;
            top = {};
        }
    }
    // A ball slamming into a wall throws dust and chips off it.
    for (Ball& b : m_balls) dustAt(b.body, b.lastDust, b.age, 1.0f);
    if (m_crane.ball != khy::RigidWorld::kNoBody) dustAt(m_crane.ball, m_crane.lastDust, m_time, 3.0f);
    // A ball landing on a plate dents it too.
    for (const khy::RigidWorld::Contact& c : m_rigid->frameContacts())
        for (Plate& p : m_plates) {
            if (c.a != p.body && c.b != p.body) continue;
            for (const Ball& b : m_balls)
                if (b.body == c.a || b.body == c.b) {
                    const glm::mat4 inv = glm::inverse(p.transform);
                    // The contact's speed is what is left after the hit; the blow is the speed it came in with.
                    const float in = std::max(c.speed, std::fabs(glm::dot(b.velocity, c.normal)));
                    const float e = 0.5f * m_ballMass * in * in;
                    const glm::vec3 ld = glm::normalize(glm::mat3(inv) * (p.body == c.a ? c.normal : -c.normal));
                    // What the ball does to this plate (MaterialInfo::impact): depth and width from the blow and the metal.
                    const khy::MaterialInfo* m = khy::MaterialLibrary::shared().find(p.material);
                    khy::MaterialInfo::Impact blow;
                    blow.mass = m_ballMass;
                    blow.radius = 0.15f;
                    blow.speed = in;
                    blow.thickness = 2.0f * std::min({ p.halfSize.x, p.halfSize.y, p.halfSize.z });
                    blow.size = 2.0f * std::max({ p.halfSize.x, p.halfSize.y, p.halfSize.z });
                    const khy::MaterialInfo::Response r = m ? m->impact(blow) : khy::MaterialInfo::Response{};
                    const float depth = r.depth;
                    const glm::vec3 local = glm::vec3(inv * glm::vec4(c.point, 1.0f));
                    const size_t torn = p.dents.tornTriangles();
                    // A blow past the material's crease (MaterialInfo::crease) folds the plate along a level line through the
                    // hit, over its whole width (220c-C): a sharp crease, not just a dimple.
                    const float fold = m ? m->foldDepth(0.3f * e) : 0.0f;
                    // G780: board (a hollow material that creases and tears: cardboard) folds first and the fold is all the blow does; a
                    // dent before it stretched the board round the hit to its limit (a round hole tore), and the fold, which
                    // may not stretch a side past it (foldStretchShare), then went nowhere: a hole, never a bend.
                    // KHY_BOARD_FOLDS=0: as before (dent, then fold).
                    static const bool boardFolds = [] {
                        const char* v = std::getenv("KHY_BOARD_FOLDS");
                        return !(v && v[0] == '0');
                    }();
                    const bool board = boardFolds && m && m->shell > 0.0f && m->crease > 0.0f && m->breaks == khy::BreakStyle::Tear;
                    float folded = 0.0f;
                    if (board && fold > 0.0f) {
                        folded = p.dents.fold(local, ld, glm::vec3(1.0f, 0.0f, 0.0f), std::max(p.halfSize.y, 0.1f), fold);
                        std::printf("[destruct] the ball folds the %s plate %.1f cm at a crease (%.0f J, asked %.1f cm)\n", p.material.c_str(),
                                    double(folded * 100.0f), double(e), double(fold * 100.0f));
                        if (folded > 0.0f) {
                            p.bent = true;
                            ++p.bendVersion; // its collision follows (reshapeTornPlates, next update)
                        }
                    }
                    const float moved = depth > 0.0f && !(board && fold > 0.0f) ? p.dents.dent(local, ld, std::max(r.radius, 0.05f), depth) : 0.0f;
                    if (moved > 0.002f)
                        std::printf("[destruct] the ball dents the %s plate %.1f cm (%.0f J, deepest now %.1f cm)\n", p.material.c_str(),
                                    double(moved * 100.0f), double(e), double(p.dents.deepest() * 100.0f));
                    if (!board && fold > 0.0f) {
                        p.dents.fold(local, ld, glm::vec3(1.0f, 0.0f, 0.0f), std::max(p.halfSize.y, 0.1f), fold);
                        std::printf("[destruct] the ball folds the %s plate %.1f cm at a crease (%.0f J)\n", p.material.c_str(), double(fold * 100.0f), double(e));
                    }
                    tornBy(p, torn, "the ball");
                }
        }
    for (size_t i = 0; i < m_chips.size();) {
        m_chips[i].age += dt;
        if (m_chips[i].age > kChipLife) {
            w.remove(m_chips[i].body);
            m_chips.erase(m_chips.begin() + std::ptrdiff_t(i));
        } else {
            ++i;
        }
    }
    for (Ball& b : m_balls) {
        b.age += dt;
        b.velocity = w.velocity(b.body);
    }
    updateMarks();
    updateTools(dt);
    placeHeld();
    m_fx->update(dt);
    khy::Stopwatch meshSw;
    rebuildMeshes();
    const double meshMs = meshSw.ms();
    m_ms = std::max(sw.ms(), m_ms * 0.97);
    // KHY_DESTRUCT_PROFILE: where a frame's CPU time goes: averages over
    // every 30 frames (and the worst of them), and any frame over 8 ms.
    static const bool profile = std::getenv("KHY_DESTRUCT_PROFILE") != nullptr;
    if (profile) {
        const double demoMs = sw.ms();
        m_prof.physics += w.lastStepMs();
        m_prof.breakables += breakMs;
        m_prof.meshes += meshMs;
        m_prof.pieces += m_piecesMs;
        m_prof.upload += m_uploadMs;
        m_prof.demo += demoMs;
        m_prof.worst = std::max(m_prof.worst, w.lastStepMs() + demoMs);
        m_prof.heldSent += (m_listsSent & khy::ScriptBreakables::kHeldBit) ? 1 : 0;
        m_prof.looseSent += (m_listsSent & khy::ScriptBreakables::kLooseBit) ? 1 : 0;
        m_prof.restSent += (m_listsSent & khy::ScriptBreakables::kRestBit) ? 1 : 0;
        ++m_prof.frames;
        size_t bodies = 0;
        if (frame % 30 == 0 || demoMs > 8.0)
            for (uint32_t id : m_objects) bodies += m_breakables->rigid().bodyCount(id);
        if (demoMs > 8.0)
            std::printf("[destruct] slow frame %d: physics step %.2f ms, breakables %.2f ms (stress %.2f ms), meshes %.2f ms (pieces %.2f, upload %.2f), demo %.2f ms; %zu bodies\n", frame,
                        w.lastStepMs(), breakMs, m_breakables->rigid().stressMsLastStep(), meshMs, m_piecesMs, m_uploadMs, demoMs, bodies);
        if (frame % 30 == 0) {
            const double n = double(m_prof.frames);
            std::printf("[destruct] profile frames to %d (average of %d): physics step %.2f ms, breakables %.2f ms, meshes %.2f ms (pieces %.2f, upload %.2f; street sent %d, moving sent %d, resting sent %d), demo %.2f ms, worst physics+demo %.2f ms; %zu vertices, %zu bodies (%zu awake, %zu lying still), %zu chips, %zu smoke, %zu holes\n",
                        frame, m_prof.frames, m_prof.physics / n, m_prof.breakables / n, m_prof.meshes / n, m_prof.pieces / n, m_prof.upload / n, m_prof.heldSent,
                        m_prof.looseSent, m_prof.restSent, m_prof.demo / n, m_prof.worst, m_pieceVertices, bodies, w.lastStepParts().awakeBodies,
                        m_breakables->rigid().stillPieces(), m_chips.size(), m_fx->count(), m_marks.size());
            m_prof = {};
        }
    }
}

void DestructionDemoModule::render(const khy::RenderContext& ctx) {
    m_solid->draw(ctx, glm::mat4(1.0f), 0.0f, 0.8f);
    m_loose->draw(ctx, glm::mat4(1.0f), 0.0f, 0.8f);
    m_rest->draw(ctx, glm::mat4(1.0f), 0.0f, 0.8f);
    m_chipMesh->draw(ctx, glm::mat4(1.0f), 0.0f, 0.9f);
    m_crateMesh->draw(ctx, glm::mat4(1.0f), 0.0f, 0.7f);
    m_caseMesh->draw(ctx, glm::mat4(1.0f), 0.9f, 0.35f);
    khy::RigidWorld& w = m_rigid->world();
    for (const Ball& b : m_balls) m_ballMesh->draw(ctx, w.transform(b.body) * glm::scale(glm::mat4(1.0f), glm::vec3(0.15f)), 0.9f, 0.3f);
    if (m_crane.ball != khy::RigidWorld::kNoBody && !m_craneLook.have)
        m_ballMesh->draw(ctx, w.transform(m_crane.ball) * glm::scale(glm::mat4(1.0f), glm::vec3(m_craneBallRadius)), 0.8f, 0.45f);
    for (const Plate& p : m_plates) p.mesh->draw(ctx, p.transform, 0.6f, 0.4f);
    if (m_car.body != khy::RigidWorld::kNoBody) m_car.mesh->draw(ctx, w.transform(m_car.body), 0.5f, 0.3f); // car paint
    m_roundMesh->draw(ctx, glm::mat4(1.0f), 0.85f, 0.35f);
    m_tracerMesh->draw(ctx, glm::mat4(1.0f), 0.0f, 1.0f);
    drawGlows(ctx);
    // The crosshair only with a gun or a throw in hand, or in first person.
    // Not while the tool wheel covers the middle of the screen (UiModule::crosshairCovered).
    const auto* ui = m_app->getModule<khy::UiModule>();
    const bool covered = ui && ui->crosshairCovered();
    if (!covered && (gunTool() || thrownTool() || (m_player && m_player->firstPerson()))) m_crosshair->draw(ctx, glm::mat4(1.0f), 0.0f, 1.0f);
}

void DestructionDemoModule::renderTranslucent(const khy::RenderContext& ctx) {
    m_glass->drawTranslucent(ctx);
    m_fx->draw(ctx);
}

void DestructionDemoModule::renderShadow(const khy::ShadowRenderContext& ctx) {
    m_solid->drawShadow(ctx);
    m_loose->drawShadow(ctx);
    m_rest->drawShadow(ctx);
    m_chipMesh->drawShadow(ctx);
    m_crateMesh->drawShadow(ctx);
    m_caseMesh->drawShadow(ctx);
    khy::RigidWorld& w = m_rigid->world();
    for (const Ball& b : m_balls) m_ballMesh->drawShadow(ctx, w.transform(b.body) * glm::scale(glm::mat4(1.0f), glm::vec3(0.15f)));
    if (m_crane.ball != khy::RigidWorld::kNoBody && !m_craneLook.have) m_ballMesh->drawShadow(ctx, w.transform(m_crane.ball) * glm::scale(glm::mat4(1.0f), glm::vec3(m_craneBallRadius)));
    for (const Plate& p : m_plates) p.mesh->drawShadow(ctx, p.transform);
    if (m_car.body != khy::RigidWorld::kNoBody) m_car.mesh->drawShadow(ctx, w.transform(m_car.body));
}

} // namespace khy_destruct
