#include "ShowcaseModule.h"
#include "khy/Parse.h"
#include "khy/RuntimeFolder.h"
#include "Geometry.h"
#include "NetEvents.h"
#include "Parts.h"

#include "khy/Application.h"
#include "khy/AssetCatalog.h"
#include "khy/KnownPacks.h"
#include "khy/DataFile.h"
#include "khy/FracturePattern.h"
#include "khy/Index.h"
#include "khy/DevTools.h"
#include "khy/Gui.h"
#include "khy/Log.h"
#include "khy/Timers.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/PhysicsBridgeModule.h"
#include "khy/modules/InputModule.h"
#include "khy/ui/Overlay.h"
#include "khy/ui/Panel.h"
#include "khy/modules/InteractionModule.h"
#include "khy/modules/SettingsModule.h"
#include "khy/modules/UiModule.h"
#if KHY_ENABLE_NET
#include "khy/modules/NetModule.h"
#include "khy/net/BitStream.h"
#endif
#if KHY_ENABLE_FEMFX
#include "khy/modules/PhysicsModule.h"
#endif

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <format>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iterator>
#include <typeindex>

namespace khy_showcase {

namespace {

// Blend-space points: the animations' own foot speeds, which are also
// khy::Locomotion's default walk/run/sprint/crouch speeds, so feet don't slide.
constexpr float kWalkSpeed = 1.6f, kJogSpeed = 3.6f, kSprintSpeed = 6.2f, kCrouchSpeed = 1.4f;
// UAL2 clips the demo plays: vault and climbs (in place, lift removed).
constexpr const char* kTraversalClips[] = { "SafetyVault", "ClimbUp_1m", "ClimbUp_2m" };
// Wall run loops (UAL2): played as they are, the capsule does the moving.
constexpr const char* kWallRunClips[] = { "WallRun_L_Loop", "WallRun_R_Loop" };
// The breaking yard (glass, plank, stone wall).
using layout::kYard;
using layout::kSupply;
using layout::kSupplyTableHalf;
// Climbs up walls this high (m) or more take the 2 m clip.
constexpr float kClimbHighFrom = 1.6f;

#if KHY_ENABLE_NET
using namespace netev;
#endif

// Showcase bits in NetPlayerState::flags (kPlayerTeleported is the engine's).
constexpr uint8_t kFlagCrouch = 0x01;

} // namespace

std::vector<khy::ModuleDependency> ShowcaseModule::dependencies() const {
    return { { std::type_index(typeid(khy::RigidBodyModule)), true, "collision, crates and the character controller" },
             { std::type_index(typeid(khy::InputModule)), true, "actions: keyboard/mouse, controllers, rebinding" },
             { std::type_index(typeid(khy::ModelModule)), true, "draws the animated character" },
             { std::type_index(typeid(khy::UiModule)), false, "the HUD and the pause menu (RmlUi)" },
#if KHY_ENABLE_NET
             { std::type_index(typeid(khy::NetModule)), false, "multiplayer: joins before the crates spawn, so they follow the host" },
#endif
    };
}

void ShowcaseModule::init(khy::Application& app) {
    m_app = &app;
    m_rigid = app.getModule<khy::RigidBodyModule>();
    m_models = app.getModule<khy::ModelModule>();
    m_input = app.getModule<khy::InputModule>();
    m_ui = app.getModule<khy::UiModule>();
    m_inter = app.getModule<khy::InteractionModule>();
    if (m_inter) {
        m_inter->setPlayerSource([this](khy::Interactables::Player& p) {
            if (!m_loco || !m_rigid) return false;
            p.feet = m_rigid->world().characterPosition(m_player);
            p.facing = m_loco->facing();
            return true;
        });
        // The bag, the spawn menu, the map or a car or the plane: nothing to use.
        m_inter->addBlocker([this] { return m_invOpen || m_spawnOpen || m_mapOpen || m_ride != Ride::None; });
    }
#if KHY_ENABLE_NET
    m_net = app.getModule<khy::NetModule>();
    if (m_net) {
        m_net->onEvent = [this](const khy::net::GameEventMsg& e) { onNetEvent(e.kind, e.fromPlayer, e.payload); };
        m_net->onCorrection = [this](const glm::vec3& p) { m_loco->teleport(p); };
        // Input replay: players who join start where ours does, side by side.
        setupOnline();
        m_net->replaySpawn = [this](uint8_t id) { return (m_autopilot ? m_autopilotStart : m_spawn) + glm::vec3(1.2f * static_cast<float>(id), 0.0f, 0.0f); };
    }
#endif
    // The showcase is a developer demo: its developer panel (khy::ui::Panel) is the UI, so the
    // "debug overlay" setting stays on here.
    if (khy::SettingsModule* sm = app.getModule<khy::SettingsModule>()) {
        sm->settings().graphics.showDebugOverlay = true;
        sm->apply();
    }
    {
        khy::InputMap& in = m_input->map(0);
        khy::InputModule::defineCharacterActions(in);
        in.defineAction({ "reset", "Reset crates + player", "Showcase", "game" });
        in.defineAction({ "pickup", "Pick up / put down", "Showcase", "game" });
        in.defineAction({ "panels", "Engine panels", "Showcase", "game" });
        using IM = khy::InputModule;
        // Resetting is also the spawn menu's last row (RB or G).
        in.addBinding(IM::bind("reset", IM::key(khy::Key::R)));
        in.addBinding(IM::bind("pickup", IM::key(khy::Key::F)));
        in.addBinding(IM::bind("pickup", IM::pad(khy::PadButton::West)));
        // The engine panels are developer tools: F1 only (View is a toy).
        in.addBinding(IM::bind("panels", IM::key(khy::Key::F1)));
        // A controller's zoom is the d-pad up / down, held; the wheel's
        // camera.zoom is one step per notch, so they are separate actions.
        in.defineAction({ "zoom.pad", "Camera distance (controller)", "Camera", "game", khy::ActionType::Axis1D });
        khy::Binding zoomIn = IM::bind("zoom.pad", IM::pad(khy::PadButton::DpadUp), khy::Trigger::Continuous);
        khy::Binding zoomOut = IM::bind("zoom.pad", IM::pad(khy::PadButton::DpadDown), khy::Trigger::Continuous);
        zoomOut.scale = -1.0f;
        in.addBinding(zoomIn);
        in.addBinding(zoomOut);
        // So the d-pad down moves the ping to the left, and push-to-talk
        // is P and LB (B is the Lua toys' ball, V the view, T the targets:
        // BUG-065).
        in.clearBindings("audio.ping");
        in.addBinding(IM::bind("audio.ping", IM::key(khy::Key::Q)));
        in.addBinding(IM::bind("audio.ping", IM::pad(khy::PadButton::DpadLeft)));
        in.clearBindings("voice.talk");
        in.addBinding(IM::bind("voice.talk", IM::key(khy::Key::P)));
        in.addBinding(IM::bind("voice.talk", IM::pad(khy::PadButton::LeftShoulder)));
        buildSpawnMenu(); // its actions: RB / G, and the list's own
        buildInventoryScreen(); // Tab, I, View; and the bag's own
        buildMapScreen();       // M; and the map's own
        defineRideActions();    // gas, brake (cars, the plane)
        // Left-click shoots, but not the click that grabs the mouse (see onEvent).
        m_input->commitDefaults();
        if (const char* lefty = std::getenv("KHY_LEFT_HANDED"); lefty && *lefty == '1') khy::InputModule::mirrorKeyboard(in);
    }
#if KHY_ENABLE_FEMFX
    m_femfx = app.getModule<khy::PhysicsModule>();
#endif
    m_level = std::make_unique<khy::DynamicMeshRenderer>(app);
    m_capsule = std::make_unique<khy::DynamicMeshRenderer>(app);
    m_crateBatch = std::make_unique<khy::DynamicMeshRenderer>(app);
    {
        std::vector<khy::Vertex> v;
        std::vector<uint32_t> i;
        for (glm::vec3 c : { glm::vec3(0.62f, 0.45f, 0.28f), glm::vec3(0.5f, 0.36f, 0.22f), glm::vec3(0.3f, 0.6f, 0.4f), glm::vec3(0.75f, 0.75f, 0.8f) }) {
            v.clear();
            i.clear();
            appendBox(glm::mat4(1.0f), glm::vec3(1.0f), c, v, i);
            m_cubeColors.push_back(c);
            m_cubes.push_back(std::make_unique<khy::DynamicMeshRenderer>(app));
            m_cubes.back()->upload(v, i);
        }
        v.clear();
        i.clear();
        // Fallback body when the animation library isn't installed.
        appendBox(glm::translate(glm::mat4(1.0f), glm::vec3(0, 0.9f, 0)), glm::vec3(0.28f, 0.9f, 0.2f), glm::vec3(0.2f, 0.45f, 0.9f), v, i);
        m_capsule->upload(v, i);
    }
    buildLevel();
    buildWorld();
    {
        std::vector<khy::Vertex> v;
        std::vector<uint32_t> i;
        buildRange(v, i);
        m_rangeStatic = std::make_unique<khy::DynamicMeshRenderer>(app);
        m_rangeStatic->upload(v, i);
        m_rangeBatch = std::make_unique<khy::DynamicMeshRenderer>(app);
        m_rangeMetal = std::make_unique<khy::DynamicMeshRenderer>(app);
        v.clear();
        i.clear();
        buildVehicles(v, i);
        m_vehStatic = std::make_unique<khy::DynamicMeshRenderer>(app);
        m_vehStatic->upload(v, i);
        m_vehBatch = std::make_unique<khy::DynamicMeshRenderer>(app);
        m_planeBatch = std::make_unique<khy::DynamicMeshRenderer>(app);
        v.clear();
        i.clear();
        buildNature(v, i);
        m_natureStatic = std::make_unique<khy::DynamicMeshRenderer>(app);
        m_natureStatic->upload(v, i);
        m_natureBatch = std::make_unique<khy::DynamicMeshRenderer>(app);
        m_grassBatch = std::make_unique<khy::DynamicMeshRenderer>(app);
    }
    buildGuns();
    dressCourse();
    spawnCrates();
    spawnBreakables();
    setupPlayer();
    loadItems();
    spawnRange();
    spawnVehicles();
    spawnNature();
    m_rig.mode = khy::CameraRig::Mode::ThirdPerson;
    m_rig.yaw = 0.0f;
    m_rig.pitch = -12.0f;
    app.window().setQuitOnEscape(false);
    m_status = "Click the view to control the character (Esc: menu)";
    buildHud();
    buildPauseRows();
    findScenes();
    // KHY_SCENE=town_block (or a path): start in that scene.
    if (const char* want = std::getenv("KHY_SCENE"); want && *want)
        for (size_t k = 0; k < m_scenes.size(); ++k)
            if (m_scenes[k].path.find(want) != std::string::npos) visitScene(k);
    if (const char* a = std::getenv("KHY_DEMO_AUTOPILOT"); a && *a && *a != '0') {
        // In a scene (KHY_SCENE): from its spawn toward -Z. Otherwise the
        // course's parkour lane.
        m_autopilot = true;
        if (m_autopilotStart == glm::vec3(0.0f)) {
            m_autopilotStart = glm::vec3(20.0f, 0.05f, 28.0f);
            m_loco->teleport(m_autopilotStart);
        }
        m_rig.yaw = 0.0f; // looking down the lane (-Z)
        m_status = "Autopilot";
    }
    // KHY_START_AT=x,y,z[,facing yaw in degrees]: start there (screenshots
    // of one spot, e.g. "-3.2,1.4,-7,90" stands on the ramp facing down it).
    if (const char* at = std::getenv("KHY_START_AT"); at && *at) {
        float x = 0, y = 0, z = 0, yaw = 0;
        float at4[4] = { 0, 0, 0, 0 };
        if (khy::parseFloats(at, at4, 4) >= 3) {
            x = at4[0];
            y = at4[1];
            z = at4[2];
            yaw = at4[3];
            m_loco->teleport(glm::vec3(x, y, z));
            m_loco->setFacing(glm::vec3(std::sin(glm::radians(yaw)), 0.0f, -std::cos(glm::radians(yaw))));
            m_rig.yaw = yaw; // the camera looks the same way
        }
    }
    if (const char* h = std::getenv("KHY_DEMO_HANG"); h && *h && *h != '0') {
        m_demoHang = 0.0f;
        m_loco->teleport(glm::vec3(17.2f, 0.05f, 12.0f));
        m_loco->setFacing(glm::vec3(-1, 0, 0));
        m_rig.yaw = -90.0f;
        m_rig.pitch = 8.0f;
    }
    if (const char* tr = std::getenv("KHY_DEMO_TRICKS"); tr && *tr && *tr != '0') {
        m_demoTricks = 0.0f;
        m_loco->teleport(glm::vec3(25.3f, 0.05f, 27.0f));
        m_loco->setFacing(glm::vec3(0, 0, -1));
        m_rig.yaw = 0.0f;
    }
    if (const char* c = std::getenv("KHY_DEMO_CARRY"); c && *c && *c != '0') {
        m_demoCarry = 0.0f;
        m_rig.yaw = 150.0f; // behind and beside you, looking the way you face (+Z)
    }
    readShotHook();
    if (const char* wd = std::getenv("KHY_DEMO_WORLD"); wd && *wd && *wd != '0') m_demoWorld = 0.0f;
    if (const char* g = std::getenv("KHY_DEMO_GUNS"); g && *g && *g != '0') m_demoGuns = 0.0f;
    if (const char* d = std::getenv("KHY_DEMO_DRIVE"); d && *d && *d != '0') {
        m_demoDrive = 0.0f;
        if (*d == '2') m_laps = 1; // =2: straight to the plane (as if the lap were driven)
    }
    if (const char* pk = std::getenv("KHY_DEMO_PARKOUR"); pk && *pk && *pk != '0') {
        // =1 all of it; =2 from the hang vault, =3 the shimmy, =4 the rooftops.
        static const int kFrom[] = { 0, 0, 3, 6, 10 };
        m_demoParkourStep = kFrom[std::clamp(*pk - '0', 0, 4)];
        if (const char* fz = std::getenv("KHY_DEMO_PARKOUR_FREEZE")) m_demoParkourFreeze = fz;
    }
    if (const char* on = std::getenv("KHY_DEMO_ONLINE"); on && *on && *on != '0') m_demoOnline = 0.0f;
    if (const char* n = std::getenv("KHY_DEMO_NATURE"); n && *n && *n != '0') m_demoNature = 0.0f;
    initWeather(); // KHY_DEMO_WEATHER, KHY_DEMO_MIST_AMOUNT, KHY_DEMO_MIST (Weather.cpp)
    if (const char* it = std::getenv("KHY_DEMO_ITEMS"); it && *it && *it != '0') {
        m_demoItems = 0.0f;
        m_demoItemsKeepOpen = *it == '2';
        m_demoHold = std::string_view(it) == "hold";
        if (const char* y = std::getenv("KHY_DEMO_HOLD_YAW"); y && *y) m_demoHoldYaw = std::strtof(y, nullptr);
    }
    if (const char* sp = std::getenv("KHY_SPLIT"); sp && *sp) setLocalPlayers(khy::toInt(sp));
    if (const char* pip = std::getenv("KHY_OVERHEAD"); pip && *pip && *pip != '0') m_overhead = true;
    if (const char* b = std::getenv("KHY_DEMO_BRIDGE"); b && *b && *b != '0') {
        m_demoBridge = 0.0f;
        m_loco->teleport(kYard + glm::vec3(0.0f, 0.05f, 3.2f));
        m_rig.yaw = 0.0f;
        m_rig.pitch = -20.0f;
    }
    if (const char* b = std::getenv("KHY_BRIDGE"); b && *b == '0')
        if (auto* bridge = m_app->getModule<khy::PhysicsBridgeModule>()) bridge->enabled = false;
    if (const char* st = std::getenv("KHY_STRESS_TEST"); st && *st && *st != '0') {
        m_stressQuitAtEnd = true;
        startStressTest();
    }
}

void ShowcaseModule::addStaticBox(const Box& b, std::vector<khy::Vertex>& v, std::vector<uint32_t>& i) {
    glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), b.center), glm::radians(b.yaw), glm::vec3(0, 1, 0));
    appendBox(m, b.half, b.color, v, i);
    khy::RigidWorld::BodyDesc d;
    d.shape = khy::RigidWorld::Shape::Box;
    d.motion = khy::RigidWorld::Motion::Static;
    d.halfExtents = b.half;
    d.position = b.center;
    d.rotation = glm::angleAxis(glm::radians(b.yaw), glm::vec3(0, 1, 0));
    d.material = 1; // "stone" for future impact sounds
    m_rigid->world().add(d);
}

// A small course: floor, walls, stairs, a ramp, a high ledge, a moving
// platform, the crate pile and a breaking yard.
void ShowcaseModule::buildLevel() {
    std::vector<khy::Vertex> v;
    std::vector<uint32_t> idx;
    const glm::vec3 floor(0.36f, 0.4f, 0.36f), wall(0.55f, 0.52f, 0.48f), accent(0.85f, 0.55f, 0.25f), ramp(0.45f, 0.55f, 0.7f);
    addStaticBox({ { 0, -0.25f, 0 }, { 30, 0.25f, 30 }, floor }, v, idx);
    // Perimeter walls.
    // Perimeter walls, with a gate in each (the roads out to the zones start there: World.cpp).
    auto wallWithGate = [&](float gateAt, bool alongX, float at) {
        for (int s = 0; s < 2; ++s) {
            const float from = s == 0 ? -30.0f : gateAt + layout::kGateHalf, to = s == 0 ? gateAt - layout::kGateHalf : 30.0f;
            const float mid = (from + to) * 0.5f, half = (to - from) * 0.5f;
            if (alongX) addStaticBox({ { mid, 1.5f, at }, { half, 1.5f, 0.3f }, wall }, v, idx);
            else addStaticBox({ { at, 1.5f, mid }, { 0.3f, 1.5f, half }, wall }, v, idx);
        }
    };
    wallWithGate(layout::kGateNorth.x, true, -30.0f);
    wallWithGate(layout::kGateSouth.x, true, 30.0f);
    wallWithGate(layout::kGateWest.y, false, -30.0f);
    wallWithGate(layout::kGateEast.y, false, 30.0f);
    // Stairs up to a 2 m platform (0.25 m steps: the controller climbs them).
    for (int s = 0; s < 8; ++s)
        addStaticBox({ { -8.0f, 0.125f + static_cast<float>(s) * 0.25f, -2.0f - static_cast<float>(s) * 0.4f }, { 1.5f, 0.125f + static_cast<float>(s) * 0.25f, 0.2f }, accent }, v, idx);
    addStaticBox({ { -8.0f, 1.0f, -7.0f }, { 3.0f, 1.0f, 2.0f }, wall }, v, idx);
    // A ramp (about 20 degrees) down the other side.
    {
        Box r{ { -3.2f, 0.95f, -7.0f }, { 2.2f, 0.12f, 1.8f }, ramp };
        glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), r.center), glm::radians(-24.0f), glm::vec3(0, 0, 1));
        appendBox(m, r.half, r.color, v, idx);
        khy::RigidWorld::BodyDesc d;
        d.motion = khy::RigidWorld::Motion::Static;
        d.halfExtents = r.half;
        d.position = r.center;
        d.rotation = glm::angleAxis(glm::radians(-24.0f), glm::vec3(0, 0, 1));
        m_rigid->world().add(d);
    }
    // A too-steep slope (50+ degrees): you slide off it.
    {
        glm::vec3 c(8.0f, 1.2f, -10.0f), h(2.0f, 0.12f, 2.0f);
        glm::mat4 m = glm::rotate(glm::translate(glm::mat4(1.0f), c), glm::radians(55.0f), glm::vec3(1, 0, 0));
        appendBox(m, h, glm::vec3(0.7f, 0.3f, 0.3f), v, idx);
        khy::RigidWorld::BodyDesc d;
        d.motion = khy::RigidWorld::Motion::Static;
        d.halfExtents = h;
        d.position = c;
        d.rotation = glm::angleAxis(glm::radians(55.0f), glm::vec3(1, 0, 0));
        m_rigid->world().add(d);
    }
    // Pillars to walk around and hide the camera behind (spring arm).
    for (int k = 0; k < 4; ++k) addStaticBox({ { -14.0f + static_cast<float>(k) * 2.5f, 1.5f, -14.0f }, { 0.4f, 1.5f, 0.4f }, wall }, v, idx);
    // A low roof (1.2 m clearance) on corner posts: crouch (C) to get under.
    addStaticBox({ { 10.0f, 1.35f, 6.0f }, { 1.5f, 0.15f, 1.5f }, accent }, v, idx);
    for (glm::vec2 c : { glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(1, 1), glm::vec2(-1, 1) })
        addStaticBox({ { 10.0f + c.x * 1.4f, 0.6f, 6.0f + c.y * 1.4f }, { 0.1f, 0.6f, 0.1f }, wall }, v, idx);
    buildParkourLane(v, idx);
    buildParkourPark(v, idx);
    buildTrickCourse(v, idx);
    buildPool(v, idx);
    buildLava(v, idx);
    // The supply table: things to pick up (Items.cpp), on a top 0.84 m up.
    {
        const glm::vec3 c = kSupply + glm::vec3(0.0f, kSupplyTableHalf.y, 0.0f), h = kSupplyTableHalf;
        const glm::vec3 wood(0.48f, 0.34f, 0.22f);
        appendBox(glm::translate(glm::mat4(1.0f), c + glm::vec3(0.0f, h.y - 0.03f, 0.0f)), glm::vec3(h.x, 0.03f, h.z), wood, v, idx);
        for (glm::vec2 k : { glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(1, 1), glm::vec2(-1, 1) })
            appendBox(glm::translate(glm::mat4(1.0f), kSupply + glm::vec3(k.x * (h.x - 0.06f), h.y - 0.03f, k.y * (h.z - 0.06f))), glm::vec3(0.04f, h.y - 0.03f, 0.04f),
                      wood * 0.8f, v, idx);
        khy::RigidWorld::BodyDesc d;
        d.motion = khy::RigidWorld::Motion::Static;
        d.halfExtents = h;
        d.position = c;
        m_rigid->world().add(d);
    }
    // Breaking yard floor marker.
    addStaticBox({ { 14.0f, 0.01f, -6.0f }, { 5.5f, 0.01f, 4.5f }, glm::vec3(0.3f, 0.3f, 0.25f) }, v, idx);
    m_level->upload(v, idx);

    // Moving platform (kinematic): stand on it, it carries you.
    khy::RigidWorld::BodyDesc p;
    p.motion = khy::RigidWorld::Motion::Kinematic;
    p.halfExtents = m_platformHalf;
    p.position = glm::vec3(-14.0f, 0.5f, 6.0f);
    m_platform = m_rigid->world().add(p);
}

// The parkour lane (x = 20, run toward -Z from z = 28): nothing here is
// marked up. khy::Locomotion's sensors decide what each piece is: a fence
// and a low wall to vault, a chest-high block to climb, a 2.1 m ledge only
// a sprint reaches, and a 3 m wall that is just a wall.
void ShowcaseModule::buildParkourLane(std::vector<khy::Vertex>& v, std::vector<uint32_t>& idx) {
    const glm::vec3 fence(0.75f, 0.62f, 0.35f), block(0.5f, 0.55f, 0.62f), tall(0.45f, 0.42f, 0.4f);
    const float x = 20.0f;
    addStaticBox({ { x, 0.005f, 17.0f }, { 2.6f, 0.005f, 11.5f }, glm::vec3(0.42f, 0.44f, 0.4f) }, v, idx); // lane marking
    addStaticBox({ { x, 0.5f, 24.0f }, { 2.5f, 0.5f, 0.15f }, fence }, v, idx);         // 1.0 m fence: vault
    addStaticBox({ { x, 0.3f, 20.5f }, { 2.5f, 0.3f, 0.25f }, fence }, v, idx);         // 0.6 m wall: vault
    addStaticBox({ { x, 0.75f, 16.0f }, { 2.5f, 0.75f, 1.2f }, block }, v, idx);        // 1.5 m block: climb
    addStaticBox({ { x, 1.05f, 9.5f }, { 2.5f, 1.05f, 1.5f }, block }, v, idx);         // 2.1 m ledge: sprint + climb
    addStaticBox({ { x - 4.0f, 1.5f, 12.0f }, { 0.3f, 1.5f, 4.0f }, tall }, v, idx);    // 3 m wall: no
}

// Next to the lane (x = 26): a 12 m wall to run along (sprint beside
// it, jump), and a row of thin pillars, too thin to stand on, with 1 m
// gaps between rising tops: hang from one and leap to the next. At the
// end a thin wall under a beam: from its top, leap up to the beam.
void ShowcaseModule::buildTrickCourse(std::vector<khy::Vertex>& v, std::vector<uint32_t>& idx) {
    const glm::vec3 wall(0.62f, 0.5f, 0.42f), pillar(0.52f, 0.47f, 0.55f), beam(0.4f, 0.36f, 0.32f);
    const float x = 26.2f, t = 0.2f; // face at x = 26
    addStaticBox({ { x, 1.75f, 17.0f }, { t, 1.75f, 6.0f }, wall }, v, idx);   // wall run, z 11..23
    addStaticBox({ { x, 1.45f, 7.2f }, { t, 1.45f, 0.8f }, pillar }, v, idx);  // top 2.9: too high to vault
    addStaticBox({ { x, 1.6f, 4.8f }, { t, 1.6f, 0.6f }, pillar }, v, idx);    // top 3.2
    addStaticBox({ { x, 1.75f, 2.5f }, { t, 1.75f, 0.7f }, pillar }, v, idx);  // top 3.5
    addStaticBox({ { x, 1.2f, -1.2f }, { t, 1.2f, 1.6f }, pillar }, v, idx);   // thin wall, top 2.4
    addStaticBox({ { x, 3.35f, -1.2f }, { t, 0.25f, 1.6f }, beam }, v, idx);   // beam 3.1..3.6 over it
    addStaticBox({ { x, 1.8f, -2.95f }, { t, 1.8f, 0.15f }, beam }, v, idx);   // its posts
    addStaticBox({ { x, 1.8f, 0.55f }, { t, 1.8f, 0.15f }, beam }, v, idx);
}

void ShowcaseModule::findScenes() {
    const char* base = khy::runtimeBasePath();
    std::string dir = khy::findAssetFolder("scenes", { "KHY_SCENES_DIR" }, base ? base : "");
    if (dir.empty()) return;
    std::vector<std::string> files;
    for (const auto& e : std::filesystem::directory_iterator(dir))
        if (std::string n = khy::datafile::nameOf(e.path(), ".scene"); !n.empty()) // .json, .yml or .yaml
            files.push_back((std::filesystem::path(dir) / (n + ".scene.json")).string()); // SceneFile::load picks the spelling
    std::sort(files.begin(), files.end());
    files.erase(std::unique(files.begin(), files.end()), files.end());
    for (const std::string& f : files) {
        try {
            SceneEntry e;
            e.path = f;
            e.file = khy::SceneFile::load(f);
            // Far outside the open world (World.cpp ends at 700 m).
            e.origin = glm::vec3(3000.0f + 400.0f * static_cast<float>(m_scenes.size()), 0.0f, 3000.0f);
            m_scenes.push_back(std::move(e));
        } catch (const std::exception& ex) {
            khy::log::get(name())->warn("{}", ex.what());
        }
    }
}

void ShowcaseModule::scanCatalog() {
    if (m_catalogScanned) return;
    const char* base = khy::runtimeBasePath();
    m_assetDir = khy::findAssetFolder("assets/synty", { "KHY_ASSETS_DIR", "KHY_SYNTY_DIR" }, base ? base : "");
    if (!m_assetDir.empty()) m_catalog = khy::AssetCatalog::scan(m_assetDir);
    m_catalogScanned = true;
    for (const khy::CatalogAsset& a : m_catalog.assets)
        if (a.skinned && a.name.rfind("SK_Character", 0) == 0) m_characters.push_back(a.name);
}

void ShowcaseModule::visitScene(size_t index) {
    SceneEntry& e = m_scenes[index];
    if (!e.isLoaded) {
        scanCatalog();
        e.loaded = khy::loadScene(e.file, m_catalog, *m_models, &m_rigid->world(), e.origin);
        if (e.file.groundSize.x > 0.0f) {
            std::vector<khy::Vertex> v;
            std::vector<uint32_t> i;
            appendBox(glm::translate(glm::mat4(1.0f), e.origin + glm::vec3(0, -0.25f, 0)),
                      glm::vec3(e.file.groundSize.x * 0.5f, 0.25f, e.file.groundSize.y * 0.5f), e.file.groundColor, v, i);
            e.ground = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
            e.ground->upload(v, i);
        }
        e.isLoaded = true;
    }
    m_autopilot = false;
    m_autopilotStart = e.origin + e.file.spawn;
    m_autopilotEndZ = e.origin.z + e.file.spawn.z - 45.0f;
    m_loco->teleport(e.origin + e.file.spawn);
    m_loco->setFacing(glm::vec3(std::sin(glm::radians(e.file.spawnYaw)), 0.0f, -std::cos(glm::radians(e.file.spawnYaw))));
    m_rig.yaw = e.file.spawnYaw;
    // The scene's lighting, as saved from the sandbox: the sun and ambient
    // go into the Lighting panel's values (it drives light 0 every frame),
    // point lights into slots 2-3 (0-1 are the sun and the sky fill).
    if (e.file.hasSun) {
        const glm::vec3 toSun = -e.file.sunDirection;
        m_sunElevation = glm::degrees(std::asin(std::clamp(toSun.y, -1.0f, 1.0f)));
        m_sunAzimuth = glm::degrees(std::atan2(toSun.x, toSun.z));
        m_sunColor = e.file.sunColor;
        m_sunIntensity = e.file.sunIntensity;
    }
    if (e.file.hasAmbient) m_ambient = std::max({ e.file.ambient.r, e.file.ambient.g, e.file.ambient.b });
    for (int i = 0; i < 2; ++i) {
        khy::Light& l = m_app->lighting().lights[khy::toIndex(2 + i)];
        l.enabled = i < static_cast<int>(e.file.lights.size());
        if (!l.enabled) continue;
        l.isDirectional = false;
        l.position = e.origin + e.file.lights[static_cast<size_t>(i)].position;
        l.color = e.file.lights[static_cast<size_t>(i)].color;
        l.intensity = e.file.lights[static_cast<size_t>(i)].intensity;
        l.castsShadows = true; // a scene's lamps cast shadows (ENG-G04)
    }
    m_status = e.file.name + (e.loaded.missing.empty() ? std::string() : " (" + std::to_string(e.loaded.missing.size()) + " assets missing: install its packs)");
}

void ShowcaseModule::spawnCrates() {
    dropHeld(); // it may be one of these
    for (const Crate& c : m_crates) m_rigid->world().remove(c.body);
    m_crates.clear();
    // A pyramid of crates, and a few big light boxes to push around.
    int n = 0;
    for (int row = 0; row < 5; ++row)
        for (int k = 0; k < 5 - row; ++k) {
            khy::RigidWorld::BodyDesc d;
            d.halfExtents = glm::vec3(0.3f);
            d.density = 250.0f; // wood
            d.position = glm::vec3(4.0f + (static_cast<float>(k) + static_cast<float>(row) * 0.5f) * 0.62f, 0.3f + static_cast<float>(row) * 0.6f, -3.0f);
            d.material = 2;
            m_crates.push_back({ m_rigid->world().add(d), d.halfExtents, n++ % 2 });
        }
    for (int k = 0; k < 3; ++k) {
        khy::RigidWorld::BodyDesc d;
        d.halfExtents = glm::vec3(0.6f);
        d.density = 60.0f;
        d.position = glm::vec3(-2.0f + static_cast<float>(k) * 1.6f, 0.6f, 10.0f);
        m_crates.push_back({ m_rigid->world().add(d), d.halfExtents, 2 });
    }
    spawnPoolFloaters(n);
    // Small crates under the breaking yard's glass: with FEMFX and the
    // bridge (PhysicsBridgeModule) the shards land on them and knock them
    // about.
    m_yardCratesFirst = m_crates.size();
    for (const glm::vec3 at : { glm::vec3(-0.3f, 0.15f, -0.2f), glm::vec3(0.3f, 0.15f, -0.2f), glm::vec3(0.0f, 0.15f, 0.3f) }) {
        khy::RigidWorld::BodyDesc d;
        d.halfExtents = glm::vec3(0.15f);
        d.density = 250.0f;
        d.position = kYard + at;
        d.material = 2;
        m_crates.push_back({ m_rigid->world().add(d), d.halfExtents, n++ % 2 });
    }
    replicateBodies();
}

// The same bodies in the same order on every machine: network id 0 is the
// platform, 1.. the crates.
void ShowcaseModule::replicateBodies() {
#if KHY_ENABLE_NET
    if (!m_net) return;
    m_net->clearBodies();
    m_net->replicateBody(m_platform);
    for (const Crate& c : m_crates) m_net->replicateBody(c.body);
#endif
}

void ShowcaseModule::resetCourse() {
#if KHY_ENABLE_NET
    if (m_net && !m_net->authority()) {
        m_net->sendEvent(kEventReset, {}); // the host's crates are the real ones
        return;
    }
#endif
    spawnCrates();
}

void ShowcaseModule::spawnBreakables() {
#if KHY_ENABLE_FEMFX
    if (!m_femfx) return;
    // The breaking yard: glass on two supports, a plank bridge, a stone
    // wall (FEMFX, Voronoi pieces; shoot them with F). Supports are Jolt
    // static boxes too, so the player collides with them.
    const glm::vec3 yard = kYard;
    khy::Material stone;
    stone.density = 2500.0f; stone.stiffness = 3.0e7f; stone.poissonsRatio = 0.25f;
    stone.fractureStressThreshold = 1.0e5f; stone.roughness = 0.9f; stone.textureId = 1;
    khy::Material glass;
    glass.density = 2500.0f; glass.stiffness = 7.0e7f; glass.poissonsRatio = 0.22f;
    glass.fractureStressThreshold = 1.0e5f; glass.roughness = 0.05f; glass.textureId = 4;
    khy::Material wood;
    wood.density = 600.0f; wood.stiffness = 1.0e7f; wood.poissonsRatio = 0.3f;
    wood.fractureStressThreshold = 1.5e5f; wood.roughness = 0.75f; wood.textureId = 0;
    khy::Material support = stone;
    support.fractureStressThreshold = 1.0e12f;
    auto block = [&](glm::vec3 size, glm::vec3 at) {
        m_femfx->spawnTetMesh(khy::PhysicsModule::buildGridBox(2, 2, 2, size.x, size.y, size.z), at, support);
        khy::RigidWorld::BodyDesc d;
        d.motion = khy::RigidWorld::Motion::Static;
        d.halfExtents = size * 0.5f;
        d.position = at;
        const khy::RigidWorld::BodyId id = m_rigid->world().add(d);
        // It's a FEMFX block too: FEMFX mustn't see a second one in the same place.
        if (auto* bridge = m_app->getModule<khy::PhysicsBridgeModule>()) bridge->ignore(id);
    };
    block({ 0.3f, 0.5f, 1.2f }, yard + glm::vec3(-0.9f, 0.25f, 0.0f));
    block({ 0.3f, 0.5f, 1.2f }, yard + glm::vec3(0.9f, 0.25f, 0.0f));
    const glm::vec3 hit(0.0f);
    std::vector<khy::PhysicsModule::ObjectHandle> breakables;
    breakables.push_back(m_femfx->spawnPatternedBox({ 12, 1, 8 }, { 2.1f, 0.05f, 1.2f }, yard + glm::vec3(0, 0.525f, 0), glass,
                                                    static_cast<int>(khy::FracturePattern::Radial), 0.45f, 0, glm::vec3(0.0f), 3.0f, &hit));
    block({ 0.3f, 0.5f, 0.6f }, yard + glm::vec3(-1.05f, 0.25f, 3.0f));
    block({ 0.3f, 0.5f, 0.6f }, yard + glm::vec3(1.05f, 0.25f, 3.0f));
    breakables.push_back(m_femfx->spawnPatternedBox({ 16, 1, 2 }, { 2.4f, 0.12f, 0.3f }, yard + glm::vec3(0, 0.561f, 3.0f), wood,
                                                    static_cast<int>(khy::FracturePattern::Splinters), 0.35f, 0, glm::vec3(0.0f), 3.0f));
    breakables.push_back(m_femfx->spawnPatternedBox({ 8, 6, 2 }, { 1.4f, 1.0f, 0.25f }, yard + glm::vec3(3.5f, 0.501f, -2.0f), stone,
                                                    static_cast<int>(khy::FracturePattern::Voronoi), 0.3f, 3, glm::vec3(0.0f), 3.0f));
#if KHY_ENABLE_NET
    // Same three, same order, on every machine: the host's break, the
    // others break along the same borders (docs/NETWORKING.md "Breakables").
    if (m_net)
        for (khy::PhysicsModule::ObjectHandle h : breakables)
            if (h != khy::PhysicsModule::kInvalidHandle) m_net->replicateBreakable(h);
#endif
#endif
}

void ShowcaseModule::setupPlayer() {
    khy::RigidWorld::CharacterDesc cd;
    cd.position = m_spawn;
    m_player = m_rigid->world().addCharacter(cd);
    m_loco = std::make_unique<khy::Locomotion>(m_rigid->world(), m_player);
#if KHY_ENABLE_NET
    if (m_net) m_net->setPlayer(m_loco.get(), m_player); // input replay moves it (docs/NETWORKING.md)
#endif
    m_loco->setFacing(glm::vec3(0, 0, 1));
    m_facing = 180.0f;

    // Quaternius' Universal Animation Library (CC0): a mannequin with 43
    // clips. Found in assets/animations/ (or KHY_ANIMATIONS_DIR); without
    // it the character is a box.
    const char* base = khy::runtimeBasePath();
    std::string dir = khy::findAssetFolder("assets/animations", { "KHY_ANIMATIONS_DIR" }, base ? base : "");
    std::string file = dir.empty() ? std::string() : (std::filesystem::path(dir) / "UAL1_Standard.fbx").string();
    if (file.empty() || !std::filesystem::exists(file)) {
        khy::log::get(name())->warn("animation library not found (assets/animations/UAL1_Standard.fbx): the character is a box");
        return;
    }
    m_ualModel = m_models->load(file);
    const khy::ModelData* d = m_ualModel ? m_models->model(m_ualModel) : nullptr;
    if (!d || d->animations.empty()) return;
    // Volume 2 next to it: real vault and climb clips. Only the clips the
    // demo plays are kept (the file has 134). Looked for on its own: `dir`
    // may be a runtime/ folder with UAL1 only (task 138).
    std::string file2 = khy::findAnimationFile("UAL2.fbx", base ? base : "");
    if (file2.empty()) file2 = khy::findPackFile("Universal Animation Library 2", "UAL2.fbx", base ? base : "");
    if (!file2.empty()) {
        auto ual2 = std::make_unique<khy::ModelData>(khy::loadModel(file2));
        std::erase_if(ual2->animations, [](const khy::ModelAnimation& a) {
            for (const char* keep : kTraversalClips)
                if (a.name.find(keep) != std::string::npos) return false;
            for (const char* keep : kWallRunClips)
                if (a.name.find(keep) != std::string::npos) return false;
            return true;
        });
        ual2->meshes.clear();
        if (!ual2->bones.empty() && !ual2->animations.empty()) m_ual2 = std::move(ual2);
    } else {
        khy::log::get(name())->info("UAL2.fbx not found (assets/animations, KHY_ANIMATIONS_DIR, or the 'Universal Animation Library 2' pack): vault and climb use stand-in poses");
    }
    const char* who = std::getenv("KHY_CHARACTER"); // e.g. SK_Character_Father_01
    useCharacter(who ? who : "");
}

void ShowcaseModule::useCharacter(const std::string& asset) {
    const khy::ModelData* ual = m_ualModel ? m_models->model(m_ualModel) : nullptr;
    if (!ual) return;
    khy::ModelModule::ModelId model = m_ualModel;
    if (!asset.empty()) {
        scanCatalog();
        const khy::CatalogAsset* a = m_catalog.find(asset);
        if (!a) {
            khy::log::get(name())->warn("character '{}' not in the asset catalog", asset);
            return;
        }
        model = m_models->load(a->path, khy::packLoadOptions(m_catalog, *a));
    }
    const khy::ModelData* d = model ? m_models->model(model) : nullptr;
    if (!d || d->bones.empty()) {
        khy::log::get(name())->warn("character '{}' has no skeleton", asset);
        return;
    }
    // The rig: this character's bones, and the UAL clips made for them.
    m_rigData = khy::ModelData{};
    m_rigData.bones = d->bones;
    if (model == m_ualModel) {
        m_rigData.animations = ual->animations;
    } else {
        khy::BoneMatch match = khy::matchBones(*ual, *d);
        m_rigData.animations = khy::retargetAnimations(*ual, *d, match);
        std::string missing;
        for (const std::string& n : match.unmatchedTarget) missing += (missing.empty() ? "" : ", ") + n;
        khy::log::get(name())->info("'{}': {} of {} bones take the UAL clips{}{}", asset, match.matched, d->bones.size(),
                                    missing.empty() ? "" : "; at rest: ", missing);
    }
    if (m_ual2) {
        std::vector<khy::ModelAnimation> more = khy::retargetAnimations(*m_ual2, *d, khy::matchBones(*m_ual2, *d));
        for (khy::ModelAnimation& a : more) m_rigData.animations.push_back(std::move(a));
    }
    if (m_charInstance) m_models->remove(m_charInstance);
    for (auto& [id, a] : m_avatars)
        if (a.instance) m_models->remove(a.instance);
    m_avatars.clear(); // respawned with the new model and rig next frame
    for (LocalPlayer& p : m_locals) {
        if (p.instance) m_models->remove(p.instance);
        p.instance = 0;
        p.anim.reset();
    }
    m_charModel = model;
    m_equipmentBuilt = false; // sockets from the new skeleton
    m_character = model == m_ualModel ? std::string() : asset;
    m_charInstance = m_models->spawn(m_charModel, glm::mat4(1.0f));
    m_models->setOverlayEnabled(m_charInstance, false);
    buildAnimator();
    m_steps = khy::CharacterFootsteps();
    m_steps.bind(m_rigData);
    m_ik = khy::CharacterIk(m_rigData, d); // the body's capsules fitted to this character's mesh
    m_footBone[0] = khy::findChain(m_rigData, "thigh_l", "calf_l", "foot_l").end;
    m_footBone[1] = khy::findChain(m_rigData, "thigh_r", "calf_r", "foot_r").end;
    const glm::vec3 fwd = khy::modelForward(m_rigData);
    m_modelYaw = 180.0f - glm::degrees(std::atan2(fwd.x, fwd.z));
}

void ShowcaseModule::buildAnimator() {
    m_animWatch.clear();
    m_anim.reset();
    m_animSet = std::make_unique<khy::AnimationSet>(m_rigData);
    // The traversal clips lift the body up and over, in place, then snap
    // back: Locomotion moves the capsule up, so the lift comes out.
    for (size_t b = 0; b < m_rigData.bones.size(); ++b)
        if (khy::canonicalBoneName(m_rigData.bones[b].name) == "pelvis")
            for (const char* clip : kTraversalClips) m_animSet->removeLift(m_rigData, static_cast<int>(b), clip);
    m_anim = std::make_unique<khy::Animator>(*m_animSet);
    addAnimatorStates(*m_anim);
    m_anim->play(m_stMove, 0.0f);
    m_animWatch.watch("Showcase character", *m_anim, m_charInstance);
    khy::log::get(name())->info("character: {} bones, {} clips", m_rigData.bones.size(), m_rigData.animations.size());
}

// The same states in the same order on every animator (ours and the other
// players'), so the m_st* indices mean the same on all of them.
void ShowcaseModule::addAnimatorStates(khy::Animator& a) {
    const khy::AnimationSet& s = *m_animSet;
    m_stMove = a.addBlendState("move", { { { s.find("|Idle_Loop"), 0.0f },
                                                 { s.find("|Walk_Loop"), kWalkSpeed },
                                                 { s.find("Jog_Fwd_Loop"), kJogSpeed },
                                                 { s.find("Sprint_Loop"), kSprintSpeed } } });
    m_stCrouch = a.addBlendState("crouch", { { { s.find("Crouch_Idle_Loop"), 0.0f }, { s.find("Crouch_Fwd_Loop"), kCrouchSpeed } } });
    m_stJump = a.addClipState("jump", s.find("Jump_Start"), false, 2.0f);
    m_stFall = a.addClipState("fall", s.find("Jump_Loop"), true);
    m_stLand = a.addClipState("land", s.find("Jump_Land"), false, 1.8f);
    // Vault and climb: the Universal Animation Library "Standard" set has
    // no vault or climb clips, so these use its closest poses as
    // stand-ins (tucked jump for the vault, the take-off reach and a
    // crouch step for the climb), and hand IK puts the hands on the edge.
    // A pack with real ones ("Vault", "Climb") is picked up by name;
    // Locomotion moves the capsule either way, the clips only provide
    // the pose.
    auto pick = [&](std::initializer_list<const char*> names) {
        for (const char* n : names)
            if (int c = s.find(n); c >= 0) return c;
        return -1;
    };
    m_stVault = a.addClipState("vault", pick({ "Vault", "Jump_Loop" }), true, 1.4f);
    m_stClimbUp = a.addClipState("climb_up", pick({ "Climb_Up", "Climb", "Jump_Start" }), false, 0.7f);
    m_stHang = a.addClipState("hang", pick({ "Hang_Idle", "Hang", "Jump_Loop" }), true, 0.35f);
    m_stClimbOver = a.addClipState("climb_over", pick({ "Climb_Over", "Crouch_Fwd_Loop" }), true, 1.3f);
    // UAL2's clips, when present: one clip for the whole move, posed by
    // Locomotion's progress (so hands meet the edge whatever the timing).
    auto real = [&](const char* clip, const char* state) { return s.find(clip) >= 0 ? a.addClipState(state, s.find(clip), false) : -1; };
    m_stVaultClip = real("SafetyVault", "vault_clip");
    m_stClimbLow = real("ClimbUp_1m", "climb_low");
    m_stClimbHigh = real("ClimbUp_2m", "climb_high");
    // Wall run: UAL2's loops (the wall on the left / right), else the sprint.
    auto loop = [&](const char* clip, const char* state) { return a.addClipState(state, pick({ clip, "Sprint_Loop" }), true); };
    m_stWallRunL = loop("WallRun_L_Loop", "wall_run_l");
    m_stWallRunR = loop("WallRun_R_Loop", "wall_run_r");
}

void ShowcaseModule::applyIk(float dt) {
    std::vector<glm::mat4>* locals = m_models->boneLocals(m_charInstance);
    if (!locals || !m_anim) return;
    // The clip is the base; khy::CharacterIk puts the hands and feet where
    // the world says they are and leans the body into its speed changes.
    khy::Pose pose = m_anim->pose();
    using State = khy::Locomotion::State;
    using Side = khy::CharacterIk::Side;
    const State st = m_loco->state();
    const float progress = m_loco->traversalProgress();
    const glm::mat4 toWorld = m_models->transform(m_charInstance);
    khy::RigidWorld& w = m_rigid->world();
    auto ground = [&](const glm::vec3& from, glm::vec3& hit, glm::vec3& normal) {
        khy::RigidWorld::RayHit h = w.raycast(from, glm::vec3(0, -1, 0), 1.2f);
        if (!h.hit || h.normal.y < 0.5f) return false;
        hit = h.point;
        normal = h.normal;
        return true;
    };
    // Feet on the ground walking, and at the end of a climb (stepping
    // onto the top); in the air they'd reach down for the floor.
    m_ik.feetOnGround(m_footIk && (st == State::Ground || (st == State::Climb && progress > 0.75f)));

    const khy::Locomotion::Obstacle& o = m_loco->lastObstacle();
    const glm::vec3 in = -o.normal;
    const glm::vec3 side(in.z, 0.0f, -in.x);
    const glm::vec3 feetAt = glm::vec3(toWorld[3]);
    // Hands: on the top edge during the first part of a vault or climb,
    // where the clips have no hand plant matched to this obstacle, on the
    // edge while hanging (and shimmying), and reaching for the next edge at
    // the end of a ledge leap.
    const bool hangVault = m_loco->hangVaulting();
    const bool reach = m_handIk && (st == State::Hang || (st == State::Leap && progress > 0.6f) || (st == State::Climb && progress < 0.7f) ||
                                    (st == State::Vault && progress < (hangVault ? khy::Locomotion::hangVaultSplit + 0.2f : 0.45f)));
    // Shimmying: hand over hand along the edge, the feet stepping along the
    // wall below, each planted while the body moves past it, then lifted
    // and moved on (a stride every shimmyStride metres).
    constexpr float shimmyStride = 0.36f;
    if (st == State::Hang && std::abs(m_loco->shimmySpeed()) > 0.01f) {
        m_shimmyDist += std::abs(m_loco->shimmySpeed()) * dt;
        m_shimmyDir = m_loco->shimmySpeed() > 0.0f ? 1.0f : -1.0f;
    }
    const glm::vec3 right(-in.z, 0.0f, in.x); // the character's right, facing the wall
    // A limb's step at cycle offset `phase`: along the travel (m) and how high it's lifted (0..1).
    auto shimmyStep = [&](float phase, float& along, float& lift) {
        const float u = std::fmod(m_shimmyDist / shimmyStride + phase, 1.0f);
        if (u < 0.6f) {
            along = shimmyStride * (0.3f - u);
            lift = 0.0f;
        } else {
            const float k = (u - 0.6f) / 0.4f;
            along = shimmyStride * (-0.3f + 0.6f * k);
            lift = std::sin(glm::pi<float>() * k);
        }
        along *= m_shimmyDir;
    };
    if (reach) {
        const glm::vec3 grip = st == State::Hang || st == State::Leap ? m_loco->hangEdge() : hangVault ? o.face : glm::vec3(o.face.x, o.target.y, o.face.z);
        const glm::vec3 edge(grip.x + in.x * 0.08f, grip.y + 0.02f, grip.z + in.z * 0.08f);
        const std::vector<glm::mat4> bones = khy::poseToModel(m_rigData, pose);
        for (int i = 0; i < 2; ++i) {
            const khy::HumanArm& arm = m_ik.arm(static_cast<Side>(i));
            if (!arm.valid()) continue;
            // Shoulder-width apart along the edge; which side is which
            // comes from where the shoulders are. The elbows hang out and
            // down, away from the wall.
            const glm::vec3 shoulder = glm::vec3(toWorld * bones[static_cast<size_t>(arm.chain.upper)][3]);
            const float s = glm::dot(shoulder - edge, side) > 0.0f ? 1.0f : -1.0f;
            glm::vec3 hand = edge + side * (0.22f * s);
            if (st == State::Hang) {
                // The hand on the side it's heading leads.
                float along = 0.0f, lift = 0.0f;
                const bool lead = glm::dot(side * s, right) * m_shimmyDir > 0.0f;
                shimmyStep(lead ? 0.0f : 0.5f, along, lift);
                hand += right * along + glm::vec3(0.0f, 0.07f * lift, 0.0f) - in * (0.05f * lift);
            }
            m_ik.hand(static_cast<Side>(i), hand, hand - in * 0.3f + side * (0.35f * s) - glm::vec3(0, 0.5f, 0));
        }
    }
    if (!reach && m_handIk) holdHands();
    if (!reach && m_held.body == khy::RigidWorld::kNoBody) aimHands(pose, toWorld); // a gun up to the eye
    if (!reach) chopHands(pose, toWorld);                                            // the axe swing, a hand down to a flower
    // Hanging: the balls of the feet against the wall below the hands
    // (braced, the way people hang on a ledge), where there is wall.
    if (m_footIk && st == State::Hang) {
        const std::vector<glm::mat4> bones = khy::poseToModel(m_rigData, pose);
        for (int i = 0; i < 2; ++i) {
            if (m_footBone[i] < 0) continue;
            // Level with the animated foot, a little higher, straight into the wall.
            const glm::vec3 foot = glm::vec3(toWorld * bones[static_cast<size_t>(m_footBone[i])][3]);
            glm::vec3 from(foot.x - in.x * 0.3f, std::max(foot.y, feetAt.y) + 0.25f, foot.z - in.z * 0.3f);
            float along = 0.0f, lift = 0.0f;
            shimmyStep(i == 0 ? 0.25f : 0.75f, along, lift);
            from += right * along + glm::vec3(0.0f, 0.1f * lift, 0.0f);
            const khy::RigidWorld::RayHit h = w.raycast(from, in, 1.0f);
            if (h.hit && std::abs(h.normal.y) < 0.6f) m_ik.foot(static_cast<Side>(i), h.point - in * (0.08f * lift), h.normal);
        }
    }
    // Running up a wall: two steps on it, left then right, each foot
    // planted where it first touched (the body rises past it).
    if (m_footIk && m_loco->wallClimbing()) {
        for (int i = 0; i < 2; ++i) {
            const float from = i == 0 ? 0.12f : 0.42f, to = from + 0.35f;
            if (progress < from || progress > to) {
                m_climbStepSet[i] = false;
                continue;
            }
            if (!m_climbStepSet[i]) {
                const glm::vec3 hip = feetAt + glm::vec3(0.0f, 0.45f, 0.0f) + right * (i == 0 ? -0.12f : 0.12f);
                const khy::RigidWorld::RayHit h = w.raycast(hip - in * 0.3f, in, 1.6f);
                if (!h.hit || std::abs(h.normal.y) > 0.6f) continue;
                m_climbStep[i] = h.point;
                m_climbStepSet[i] = true;
            }
            m_ik.foot(static_cast<Side>(i), m_climbStep[i], -in);
        }
    }
    // The lean comes from the body's own velocity on the ground; scripted
    // moves keep the last one (they place the capsule, its velocity says nothing).
    if (st == State::Ground || st == State::Air) m_leanVelocity = w.characterVelocity(m_player);
    m_ik.apply(m_rigData, pose, toWorld, ground, m_leanVelocity, dt);
    drawEquipped(pose, toWorld); // and the hands close round what they hold

    // Step sounds where the (placed) feet actually come down.
    if (m_steps.bound()) {
        const glm::vec3 v = w.characterVelocity(m_player);
        m_steps.update(khy::poseToModel(m_rigData, pose), toWorld, w, m_app->getModule<khy::AudioModule>(), glm::length(glm::vec2(v.x, v.z)),
                       st == State::Ground && w.characterOnGround(m_player), dt);
    }
    khy::poseToLocals(pose, *locals);
}

void ShowcaseModule::setCaptured(bool on) {
    m_captured = on;
    m_app->window().setMouseCaptured(on);
}

// Only what isn't an action: clicking the view grabs the mouse. Esc is
// the pause menu (khy::GameShellModule), which lets the mouse go.
void ShowcaseModule::onInput(const khy::InputEvent& e) {
    // Esc or Start with the bag or the spawn menu open close it (the
    // pause menu waits: GameShellModule::blockPause). View is the bag's
    // own close (inv.close).
    if ((m_invOpen || m_spawnOpen || m_mapOpen) && ((e.type == khy::EventType::KeyDown && !e.repeat && e.key == khy::Key::Escape) ||
                                                    (e.type == khy::EventType::PadButtonDown && e.padButton == khy::PadButton::Start))) {
        if (m_invOpen && m_invMoving) {
            m_invMoving = 0; // put back first
            m_invDirty = true;
        } else {
            openInventory(false);
            openSpawnMenu(false);
            openMap(false);
        }
        return;
    }
    if (e.type == khy::EventType::MouseDown && m_invOpen) {
        invMouseDown(e.button);
        return;
    }
    if (e.type == khy::EventType::MouseDown && !m_captured && !m_menuOpen && !m_spawnOpen && !m_invOpen && !m_mapOpen && !m_app->toolsCaptureMouse() &&
        !m_app->uiCapturesMouse() && e.button == khy::MouseButton::Left) {
        setCaptured(true);
        m_swallowFire = true; // this click grabbed the mouse; it isn't a shot
        return;
    }
}

// Everything else goes through the input map (rebindable, controllers,
// left-handed preset): see InputModule::defineCharacterActions.
void ShowcaseModule::readActions(float dt) {
    khy::InputMap& in = m_input->map(0);
    // Typing in a panel field: the game doesn't hear the keys.
    in.setContextEnabled("game", !khy::ui::overlay::toolWantsText() && !m_menuOpen && !m_spawnOpen && !m_invOpen && !m_mapOpen); // a menu has the controls
    const bool mouseLeft = m_input->devices().value(khy::InputModule::mouse(khy::MouseButton::Left), nullptr) > 0.5f;
    if (!mouseLeft) m_swallowFire = false;

    if (m_captured) {
        const glm::vec2 look = in.axis2("look");
        m_rig.addLook(look.x * m_mouseSensitivity, look.y * m_mouseSensitivity);
    }
    const glm::vec2 rate = in.axis2("look.rate"); // stick / gyro: 1 = full speed
    m_rig.addLook(rate.x * m_stickSpeed * dt, rate.y * m_stickSpeed * 0.7f * dt);
    if (in.axis("camera.zoom") != 0.0f && m_captured && !(m_inter && m_inter->listOpen())) // the wheel picks in a list
        m_rig.settings.armLength = std::clamp(m_rig.settings.armLength - in.axis("camera.zoom") * 0.4f, 1.5f, 10.0f);
    if (const float z = in.axis("zoom.pad"); z != 0.0f) m_rig.settings.armLength = std::clamp(m_rig.settings.armLength - z * 4.0f * dt, 1.5f, 10.0f);
    if (m_ride != Ride::None) {
        // In a car or the plane: Vehicles.cpp has the controls.
        m_moveInput = glm::vec2(0.0f);
        readRide(in, dt);
        if (in.pressed("panels")) {
            m_showPanels = !m_showPanels;
            for (khy::Module* p : m_panels) p->setUiVisible(m_showPanels);
        }
        return;
    }
    if (in.pressed("camera.toggle"))
        m_rig.mode = m_rig.mode == khy::CameraRig::Mode::ThirdPerson ? khy::CameraRig::Mode::FirstPerson : khy::CameraRig::Mode::ThirdPerson;
    if (m_demoDrive >= 0.0f) {
        glm::vec2 move(0.0f);
        float gas = 0.0f, brake = 0.0f;
        bool handBrake = false;
        updateDriveDemo(dt, move, gas, brake, handBrake); // on foot: the walk to the car, to the plane
    }

    m_moveInput = in.axis2("move");
    m_sprint = in.held("sprint");
    m_walk = in.held("walk");
    m_wantCrouch = in.held("crouch"); // a toggle by default; rebind as hold if you prefer
    if (in.pressed("jump")) m_jumpQueued = true;

    // Fire: once on press, then 4 shots/s while held.
    const bool fireOk = !(mouseLeft && (!m_captured || m_swallowFire));
    m_fireCooldown -= dt;
    // A gun or a grenade in the right hand: Guns.cpp has the trigger.
    {
        bool fire = fireOk && in.held("fire"), firePressed = fireOk && in.pressed("fire"), aim = in.held("aim");
        if (m_demoGuns >= 0.0f) {
            fire = false;
            updateGunsDemo(dt, fire, aim);
            firePressed = fire;
        }
        updateGuns(dt, fire, firePressed, aim);
    }
    // The axe in the right hand: the trigger swings it (Nature.cpp).
    bool chop = axeInHand() && fireOk && in.pressed("fire");
    if (m_demoNature >= 0.0f) updateNatureDemo(dt, chop);
    if (m_demoMist >= 0.0f) updateMistDemo(dt, chop);
    if (chop) startChop();
    if (m_held.body != khy::RigidWorld::kNoBody) {
        // Holding something: the trigger throws it.
        if (fireOk && in.pressed("fire")) {
            throwHeld(m_app->camera());
            m_fireCooldown = 0.4f;
        }
    } else if (!armed() && !axeInHand() && fireOk && in.held("fire") && (in.pressed("fire") || m_fireCooldown <= 0.0f)) {
        shoot(m_app->camera());
        m_fireCooldown = 0.25f;
    }
    // Interact pushes, unless a button in the world (a script's button.add:
    // break-the-targets' stand) is in reach: then the press is the button's.
    if (in.pressed("interact") && !buttonInReach()) forcePush(m_app->camera());
    // An item, a car, the plane or a flower in focus: the interaction
    // system's press (offerInteractions) picks it up or gets in.
    if (in.pressed("pickup") && !interactionFocused() && !useVehicle()) { // a car or the plane next to you: get in
        const bool handFree = m_held.body == khy::RigidWorld::kNoBody && itemInReach() < 0;
        if (const int flower = handFree ? flowerInReach() : -1; flower >= 0) pickFlower(flower);
        else if (handFree && gunInHand()) reloadGun(); // a gun in hand, nothing to pick up: reload
        else togglePickUp();
    }
    if (in.pressed("reset")) resetWorld();
    if (in.pressed("panels")) {
        m_showPanels = !m_showPanels;
        for (khy::Module* p : m_panels) p->setUiVisible(m_showPanels);
    }
}

// Shoots a heavy FEMFX ball from the camera (breaks the yard's glass,
// wood and stone) and knocks any Jolt body the view points at.
void ShowcaseModule::shoot(const khy::Camera& cam) {
    const glm::vec3 dir = glm::normalize(cam.target - cam.position);
    const glm::vec3 from = cam.position + dir * 1.0f;
    spawnBall(from, dir);
#if KHY_ENABLE_NET
    if (m_net) m_net->sendEvent(kEventShoot, pack(ShotEvent{ from, dir })); // everyone sees the ball
#endif
    forcePush(cam);
}

void ShowcaseModule::updateBridgeDemo(float dt) {
    const float before = m_demoBridge;
    m_demoBridge += dt;
    auto at = [&](float mark) { return before < mark && m_demoBridge >= mark; };
    khy::RigidWorld& w = m_rigid->world();
    if (at(3.0f)) { // once the glass has settled and is armed to break
        m_yardCratesStart.clear();
        for (size_t i = m_yardCratesFirst; i < m_yardCratesFirst + 3 && i < m_crates.size(); ++i) m_yardCratesStart.push_back(w.position(m_crates[i].body));
        spawnBall(kYard + glm::vec3(0.1f, 2.5f, 0.05f), glm::vec3(0, -1, 0));
    }
    if (at(7.0f)) {
        std::string moved;
        for (size_t k = 0; k < m_yardCratesStart.size(); ++k) {
            const glm::vec3 d = w.position(m_crates[m_yardCratesFirst + k].body) - m_yardCratesStart[k];
            moved += fmt::format("{}crate {}: {:.3f} m", k ? ", " : "", k + 1, glm::length(d));
        }
        khy::log::get(name())->info("bridge demo: after the glass broke, {}", moved);
        // Then an iron ball thrown along the ground into the pyramid's
        // bottom-left crate: FEMFX hitting Jolt sideways.
        m_yardCratesStart.assign(1, w.position(m_crates[0].body));
        spawnBall(w.position(m_crates[0].body) + glm::vec3(0.0f, 0.0f, 2.5f), glm::vec3(0, 0, -1));
    }
    if (at(10.0f) && !m_yardCratesStart.empty()) {
        const glm::vec3 d = w.position(m_crates[0].body) - m_yardCratesStart[0];
        khy::log::get(name())->info("bridge demo: the ball knocked the crate {:.2f} m ({:.2f} m back)", glm::length(d), -d.z);
    }
}

void ShowcaseModule::spawnBall(const glm::vec3& from, const glm::vec3& dir) {
#if KHY_ENABLE_FEMFX
    if (m_femfx) {
        khy::Material iron;
        iron.density = 7800.0f; iron.stiffness = 2.0e7f; iron.poissonsRatio = 0.3f;
        iron.fractureStressThreshold = 1.0e12f; iron.metallic = 0.9f; iron.roughness = 0.35f; iron.textureId = 2;
        m_femfx->spawnFracturableTetMesh(khy::PhysicsModule::buildSphere(3, 0.15f), from, iron, dir * 22.0f);
    }
#else
    (void)from;
    (void)dir;
#endif
}

// Along `cam`'s view: player 1's, or a split-screen player's own.
void ShowcaseModule::forcePush(const khy::Camera& cam) {
    glm::vec3 dir = glm::normalize(cam.target - cam.position);
    auto hit = m_rigid->world().raycast(cam.position, dir, 30.0f);
    if (!hit.hit) return;
    // Spawned props and dummies are this machine's own (offline).
    for (const Prop& p : m_props)
        if (p.body == hit.body) m_rigid->world().addImpulse(p.body, dir * 60.0f, hit.point);
    for (const SpawnDummy& dm : m_dummies)
        for (khy::RigidWorld::BodyId b : m_rigid->world().ragdollBodies(dm.ragdoll))
            if (b == hit.body) m_rigid->world().addVelocity(b, dir * 6.0f);
    for (size_t i = 0; i < m_crates.size(); ++i) {
        if (m_crates[i].body != hit.body) continue;
        // Here right away; on a client also on the host, whose crate ours follows.
        m_rigid->world().addImpulse(m_crates[i].body, dir * 60.0f, hit.point);
#if KHY_ENABLE_NET
        if (m_net && !m_net->authority()) m_net->sendEvent(kEventPush, pack(PushEvent{ static_cast<uint16_t>(i + 1), dir, hit.point }));
#endif
    }
}

// Host: a client's shot (show it, pass it on), push (apply it), reset.
// Client: another player's shot, relayed by the host.
void ShowcaseModule::onNetEvent(uint16_t kind, uint8_t from, const std::vector<uint8_t>& payload) {
#if KHY_ENABLE_NET
    if (onOnlineEvent(kind, from, payload)) return; // spawning and carrying (Online.cpp)
    const bool host = m_net && m_net->role() == khy::NetModule::Role::Host;
    switch (kind) {
    case kEventShoot: {
        ShotEvent e;
        if (!unpack(payload, e) || glm::length(e.dir) < 0.5f) return;
        spawnBall(e.from, glm::normalize(e.dir));
        if (host) m_net->relayEvent({ from, kind, payload });
        break;
    }
    case kEventPush: {
        PushEvent e;
        if (!host || !unpack(payload, e) || e.body == 0 || e.body > m_crates.size() || glm::length(e.dir) < 0.5f) return;
        // Only near where the crate is (a stale or made-up push does nothing).
        const khy::RigidWorld::BodyId b = m_crates[e.body - 1].body;
        if (glm::length(m_rigid->world().position(b) - e.point) > 2.0f) return;
        m_rigid->world().addImpulse(b, glm::normalize(e.dir) * 60.0f, e.point);
        break;
    }
    case kEventReset:
        if (host) spawnCrates();
        break;
    default:
        break;
    }
#else
    (void)kind;
    (void)from;
    (void)payload;
#endif
}

void ShowcaseModule::fixedUpdate(const khy::FixedUpdateContext& ctx) {
    // Local only: every machine runs its own lava (what it looks like
    // isn't gameplay state).
    if (m_lava) {
        KHY_SHOWCASE_PART(m_app, "lava step");
        m_lava->fixedUpdate(ctx.fixedDt, m_rigid->world(), lavaWatched());
    }
    {
        KHY_SHOWCASE_PART(m_app, "carry");
        carryStep(ctx.fixedDt);
        stepRemoteCarries(ctx.fixedDt); // hosting: what the other players carry
    }
    {
        KHY_SHOWCASE_PART(m_app, "vehicles step");
        stepVehicles(ctx.fixedDt);
    }
    {
        KHY_SHOWCASE_PART(m_app, "fuses");
        tickFuses(ctx.fixedDt); // grenades and barrels (each machine its own range for now)
        stepShots(ctx.fixedDt); // the rounds in flight
    }
    // Platform: back and forth, up and down.
    m_platformTime += ctx.fixedDt;
#if KHY_ENABLE_NET
    if (m_net && !m_net->authority()) return; // a client's platform follows the host's
#endif
    glm::vec3 p(-14.0f + 5.0f * std::sin(m_platformTime * 0.5f), 0.6f + 1.2f * (0.5f + 0.5f * std::sin(m_platformTime * 0.35f)), 6.0f);
    m_rigid->world().moveKinematic(m_platform, p, glm::quat(1, 0, 0, 0), ctx.fixedDt);
    KHY_SHOWCASE_PART(m_app, "floating bodies");
    floatBodies(ctx.fixedDt);
}

void ShowcaseModule::update(const khy::UpdateContext& ctx) {
    const float dt = ctx.dt;
    m_fps = m_fps * 0.95f + (dt > 0.0f ? 1.0f / dt : 0.0f) * 0.05f;
    reloadItemsIfChanged(dt);
    updateStressTest(dt);
    {
        // The loose things' meshes, rebuilt from where their bodies are.
        { KHY_SHOWCASE_PART(m_app, "batch crates"); batchCrates(); }
        { KHY_SHOWCASE_PART(m_app, "batch props"); batchProps(); }
        { KHY_SHOWCASE_PART(m_app, "batch items"); batchItems(); }
        { KHY_SHOWCASE_PART(m_app, "batch range"); batchRange(); }
        { KHY_SHOWCASE_PART(m_app, "batch vehicles"); batchVehicles(); batchPlane(); }
    }
    {
        KHY_SHOWCASE_PART(m_app, "nature");
        updateNature(dt);
        batchNature();
    }
    {
        KHY_SHOWCASE_PART(m_app, "dummies and effects");
        updateDummies();
    }
    {
        // The weather row, and whatever moves pushes the ground mist (Weather.cpp).
        KHY_SHOWCASE_PART(m_app, "weather and mist");
        updateMist(dt);
    }
    {
        KHY_SHOWCASE_PART(m_app, "dummies and effects");
        updateEffects(dt);
    }
    if (m_lava) {
        KHY_SHOWCASE_PART(m_app, "lava mesh");
        m_lava->update();
    }
    {
        KHY_SHOWCASE_PART(m_app, "hud");
        updateHud();
    }
    khy::RigidWorld& w = m_rigid->world();

    // Crouch: a 1.0 m capsule. Standing up waits until there's headroom.
    // Hanging, crouch means "let go" (below), not a smaller capsule.
    const bool hanging = m_loco->state() == khy::Locomotion::State::Hang;
    if (!hanging && m_wantCrouch != m_crouch && w.setCharacterHeight(m_player, m_wantCrouch ? 1.0f : 1.8f)) m_crouch = m_wantCrouch;
    float target = m_crouch ? 0.85f : 1.5f;
    if (m_demoHold) // KHY_DEMO_ITEMS=hold: KHY_DEMO_HOLD_PIVOT looks at the hands instead of the head
        if (const char* pv = std::getenv("KHY_DEMO_HOLD_PIVOT"); pv && *pv) target = std::strtof(pv, nullptr);
    m_rig.settings.pivotHeight += (target - m_rig.settings.pivotHeight) * std::min(1.0f, 10.0f * dt);
    m_rig.settings.eyeHeight = m_rig.settings.pivotHeight + 0.15f;

    {
        KHY_SHOWCASE_PART(m_app, "menus and actions");
        updateSpawnMenu(dt);
        updateInventory(dt);
        updateMap(dt);
        readActions(dt);
        if (m_toastTime > 0.0f && khy::tickDown(m_toastTime, dt)) toast("");
        updateEngineSound(dt);
    }
    if (m_ride != Ride::None) {
        // Riding: no walking; the camera chases the car or the plane.
        updateRide(dt);
        updateAvatars(dt);
        updateLocalPlayers(dt);
        applyLighting();
        return;
    }
    // Actions -> the movement layer, camera-relative. An analog stick gives
    // partial speeds (walk by tilting a little). What "go up" becomes
    // (vault, climb or jump) is Locomotion's call, from what its sensors
    // see in front of the character.
    khy::Locomotion::Input in;
    in.move = m_rig.forward() * m_moveInput.y + m_rig.right() * m_moveInput.x;
    in.move.y = 0.0f;
    if (glm::length(in.move) > 1e-3f) in.move = glm::normalize(in.move) * std::min(1.0f, glm::length(m_moveInput));
    // A heavy bag: slower, and no sprinting near the limit.
    const float load = loadFactor();
    in.move *= load;
    if (load < 0.7f) m_sprint = false;
    if (m_chop >= 0.0f) { // swinging the axe: feet planted
        in.move *= 0.3f;
        m_sprint = false;
    }
    if (m_autopilot) {
        // Down the lane (or a scene's trail) toward -Z at a run; "go up"
        // whenever the sensors see something (a player's timing). On the
        // course it sprints from the block to the 2.1 m ledge.
        m_autopilotTime += dt;
        in.move = glm::vec3(0, 0, -1);
        const glm::vec3 at = w.characterPosition(m_player);
        const bool onCourse = std::abs(at.x) < 100.0f;
        m_sprint = onCourse ? at.z < 14.8f : true;
        const auto& ls = m_loco->settings();
        if (m_loco->state() == khy::Locomotion::State::Ground &&
            m_loco->probe(in.move, m_sprint ? ls.sprintSensor : ls.walkSensor).kind != khy::Locomotion::Obstacle::Kind::None)
            m_jumpQueued = true;
        const float endZ = onCourse ? 7.0f : m_autopilotEndZ;
        // The end: again. (Joined with input replay the host has our player
        // and would put it back: run the course once.)
        const bool hostMovesUs = m_net && m_net->predicting();
        if (!hostMovesUs && (at.z < endZ || m_autopilotTime > 25.0f)) {
            m_loco->teleport(m_autopilotStart);
            m_autopilotTime = 0.0f;
        }
    }
    if (m_demoHang >= 0.0f) {
        // KHY_DEMO_HANG=1: jump at the 3 m wall, hang, shimmy along it and
        // around its end, jump back off (screenshots of the ledge moves).
        m_demoHang += dt;
        const float t = m_demoHang;
        in.move = t < 1.6f ? glm::vec3(-1, 0, 0) : t > 2.2f && t < 6.5f ? glm::vec3(0, 0, -1) : glm::vec3(0.0f);
        auto at = [&](float mark) { return t >= mark && t - dt < mark; };
        if (at(0.3f)) m_jumpQueued = true;
        if (at(6.9f)) m_demoAway = -m_loco->facing();         // away from the wall...
        if (t > 6.9f && t < 7.5f) in.move = m_demoAway;
        if (at(7.0f)) m_jumpQueued = true;                    // ...and jump: off the ledge
        if (t > 10.0f) {
            m_loco->teleport(glm::vec3(17.2f, 0.05f, 12.0f));
            m_demoHang = 0.0f;
        }
    }
    if (m_demoTricks >= 0.0f) {
        // KHY_DEMO_TRICKS=1: a wall run with a wall jump, then the pillar
        // row's ledge leaps and the leap up to the beam.
        m_demoTricks += dt;
        const float t = m_demoTricks;
        auto at = [&](float mark) { return t >= mark && t - dt < mark; };
        in.move = glm::vec3(0.0f);
        m_sprint = t < 3.0f;
        if (t < 2.4f) in.move = glm::vec3(0, 0, -1);                          // run along the wall
        if (at(1.0f) || at(1.7f)) m_jumpQueued = true;                        // onto it, then off it
        if (at(3.0f)) { m_loco->teleport(glm::vec3(25.3f, 0.05f, 7.4f)); m_loco->setFacing(glm::vec3(1, 0, 0)); m_rig.yaw = 60.0f; }
        if (t > 3.0f && t < 4.0f) in.move = glm::vec3(1, 0, 0);
        if (at(3.3f)) m_jumpQueued = true;                                    // hang on the first pillar
        if (t > 4.5f && t < 6.6f) in.move = glm::vec3(0, 0, -1);              // shimmy along, leap to the next
        if (at(5.2f) || at(6.1f)) m_jumpQueued = true;                        // pillar, and the next
        if (at(9.5f)) { m_loco->teleport(glm::vec3(25.3f, 0.05f, -1.2f)); m_loco->setFacing(glm::vec3(1, 0, 0)); m_rig.yaw = 60.0f; }
        if (t > 9.5f && t < 12.0f) in.move = glm::vec3(1, 0, 0);
        if (at(9.8f) || at(11.2f)) m_jumpQueued = true;                       // hang, then leap up
        if (t > 13.5f) {
            m_demoTricks = 0.0f;
            m_loco->teleport(glm::vec3(25.3f, 0.05f, 27.0f));
            m_loco->setFacing(glm::vec3(0, 0, -1));
            m_rig.yaw = 0.0f;
        }
    }
    if (m_demoCarry >= 0.0f) {
        // KHY_DEMO_CARRY=1: spawn a crate, walk up, lift it, carry it a
        // few steps, throw it; again every 7 s (screenshots, checks).
        m_demoCarry += dt;
        const float t = m_demoCarry;
        auto at = [&](float mark) { return t >= mark && t - dt < mark; };
        if (at(0.5f)) spawnRow(0);
        if (t > 1.0f && t < 2.0f && !m_props.empty()) { // up to it
            glm::vec3 to = w.position(m_props.back().body) - w.characterPosition(m_player);
            to.y = 0.0f;
            if (glm::length(to) > 1.0f) in.move = glm::normalize(to) * 0.5f;
        }
        if (at(2.0f)) togglePickUp();
        if (t > 2.3f && t < 4.0f) in.move = m_loco->facing() * 0.5f;
        if (at(4.4f)) throwHeld(m_app->camera());
        if (at(2.1f) || at(4.3f) || at(5.0f)) {
            const glm::vec3 c = m_props.empty() ? glm::vec3(0.0f) : w.position(m_props.back().body);
            const glm::vec3 me = w.characterPosition(m_player);
            khy::log::get(name())->info("carry demo: {} at {:.2f} {:.2f} {:.2f}, you at {:.2f} {:.2f} ({:.1f} s)",
                                        m_held.body != khy::RigidWorld::kNoBody ? "holding the crate" : "the crate is", c.x, c.y, c.z, me.x, me.z, t);
        }
        if (t > 7.0f) {
            clearSpawned();
            m_loco->teleport(m_spawn);
            m_demoCarry = 0.0f;
        }
    }
    if (m_demoItems >= 0.0f) updateItemsDemo(dt, in.move);
    if (m_demoWorld >= 0.0f) updateWorldDemo(dt);
    // Wading through the pool: no running.
    const bool wading = inPool(w.characterPosition(m_player));
    if (m_demoBridge >= 0.0f) updateBridgeDemo(dt);
    if (m_demoParkourStep >= 0) updateParkourDemo(dt, in);
    if (m_demoOnline >= 0.0f) updateOnlineDemo(dt, in);
    in.fast = m_sprint && !m_crouch && !wading;
    in.slow = m_walk || wading || m_aimBlend > 0.5f; // aiming: a steady walk
    in.crouch = hanging ? m_wantCrouch != m_crouch : m_crouch;
    in.goUp = m_jumpQueued;
    m_jumpQueued = false;
    // First person, or aiming: the body turns with the view.
    if (m_rig.mode == khy::CameraRig::Mode::FirstPerson || m_aimWanted) m_loco->setFacing(m_rig.forward());
    const khy::Locomotion::State before = m_loco->state();
    {
        KHY_SHOWCASE_PART(m_app, "locomotion");
        if (!stepNetPlayer(in, dt)) m_loco->update(in, m_demoParkourFrozen ? 0.0f : dt);
    }
    if (m_autopilot && m_loco->state() != before &&
        (m_loco->state() == khy::Locomotion::State::Vault || m_loco->state() == khy::Locomotion::State::Climb)) {
        const khy::Locomotion::Obstacle& o = m_loco->lastObstacle();
        khy::log::get(name())->info("autopilot: {} at z {:.1f} ({:.2f} m high, {:.2f} m deep)",
                                    m_loco->state() == khy::Locomotion::State::Vault ? "vault" : "climb", w.characterPosition(m_player).z, o.height,
                                    o.depth > 100.0f ? 0.0f : o.depth);
    }
    if ((m_demoHang >= 0.0f || m_demoTricks >= 0.0f) && m_loco->state() != before) {
        static const char* const names[] = { "ground", "air", "vault", "climb", "hang", "leap", "wall run" };
        const glm::vec3 f = w.characterPosition(m_player);
        khy::log::get(name())->info("{} demo: {} at {:.2f} {:.2f} {:.2f} ({:.1f} s)", m_demoHang >= 0.0f ? "hang" : "tricks",
                                    names[static_cast<int>(m_loco->state())], f.x, f.y, f.z, m_demoHang >= 0.0f ? m_demoHang : m_demoTricks);
    }
    if (m_loco->jumped() && m_anim) m_anim->play(m_stJump, 0.08f, true);

    const glm::vec3 feet = w.characterPosition(m_player);
    // Drawn (and followed by the camera) between the last two physics
    // steps: the raw feet move in 60 Hz jumps, which shakes the body
    // against the view on a faster screen, worst while the camera turns.
    const glm::vec3 drawFeet = w.characterDrawPosition(m_player, m_app->fixedAlpha());
    // Face where Locomotion says (it turns at a limited rate, squares up
    // to obstacles), or where we look in first person.
    m_facing = m_rig.mode == khy::CameraRig::Mode::FirstPerson || m_aimWanted ? m_rig.yaw : m_loco->facingYaw();
    if (feet.y < -20.0f) m_loco->teleport(ownSpawn()); // fell out of the world

    {
        KHY_SHOWCASE_PART(m_app, "animation");
        updateAnimation(dt);
    }
    sendNetState(feet);
    {
        KHY_SHOWCASE_PART(m_app, "avatars");
        updateAvatars(dt);
    }
    if (m_charInstance) {
        KHY_SHOWCASE_PART(m_app, "body IK");
        // Turn the model so it faces -Z (UAL's mannequin already does;
        // Synty characters face +Z), then like the rig at yaw 0.
        glm::mat4 t = glm::rotate(glm::translate(glm::mat4(1.0f), drawFeet), glm::radians(m_modelYaw - m_facing), glm::vec3(0, 1, 0));
        m_models->setTransform(m_charInstance, t);
        m_models->setVisible(m_charInstance, m_rig.mode != khy::CameraRig::Mode::FirstPerson);
        applyIk(dt);
    }

    // Camera (collides with the level through Jolt ray casts). Running
    // along a wall, the shoulder moves to the open side: over the wall
    // shoulder the spring arm would pull in to the back of the head.
    {
        float shoulder = m_shoulder * (1.0f + 0.5f * m_aimBlend); // aiming: further over the shoulder
        if (const float side = m_loco->wallRunSide(); side != 0.0f) {
            const glm::vec3 f = m_loco->facing();
            const glm::vec3 open = -glm::vec3(-f.z, 0.0f, f.x) * side; // away from the wall
            shoulder = std::abs(m_shoulder) * (glm::dot(m_rig.right(), open) >= 0.0f ? 1.0f : -1.0f);
        }
        float& cur = m_rig.settings.shoulderOffset;
        cur += (shoulder - cur) * (1.0f - std::exp(-8.0f * dt));
    }
    {
        KHY_SHOWCASE_PART(m_app, "camera");
        m_rig.update(dt, drawFeet, [&w](const glm::vec3& from, const glm::vec3& d, float maxD) {
            auto h = w.raycast(from, d, maxD);
            return h.hit ? h.distance : maxD;
        }, m_app->camera());
        // The camera never moves on its own (Kees 2026-11-25): what is between it and you is cut away round you.
        m_app->lighting().cutouts[0] = m_rig.cutout();
    }
    if (m_shake > 0.01f) {
        // A blast nearby shakes the view (a few cm, fast).
        khy::Camera& cam = m_app->camera();
        const float t = m_app->frameTime(); // a replay shakes the same way
        const glm::vec3 j = glm::vec3(std::sin(t * 61.0f), std::sin(t * 47.0f + 1.3f), std::sin(t * 53.0f + 2.1f)) * (0.12f * m_shake);
        cam.position += j;
        cam.target += j * 0.5f;
    }
    if (m_closeLook && m_closeCrate != khy::RigidWorld::kNoBody && w.exists(m_closeCrate)) {
        // KHY_DEMO_GUNS close look (Range.cpp): 0.8 m from the face the
        // rounds went into, a little above, following the crate.
        khy::Camera& cam = m_app->camera();
        const glm::vec3 c = w.position(m_closeCrate);
        const glm::vec3 feetHere = w.characterPosition(m_player);
        const glm::vec3 toShooter = glm::normalize(glm::vec3(feetHere.x - c.x, 0.0f, feetHere.z - c.z));
        cam.position = c + toShooter * 0.8f + glm::vec3(0.0f, 0.2f, 0.0f);
        cam.target = c;
    }
    KHY_SHOWCASE_PART(m_app, "local players");
    updateLocalPlayers(dt);
    applyLighting();
}

// Lighting from the panel.
void ShowcaseModule::applyLighting() {
    khy::Light& sun = m_app->lighting().lights[0];
    const float az = glm::radians(m_sunAzimuth), el = glm::radians(m_sunElevation);
    sun.enabled = true;
    sun.isDirectional = true;
    sun.direction = -glm::normalize(glm::vec3(std::cos(el) * std::sin(az), std::sin(el), std::cos(el) * std::cos(az)));
    sun.color = m_sunColor;
    sun.intensity = m_sunIntensity;
    m_app->lighting().ambientColor = glm::vec3(m_ambient);
}

void ShowcaseModule::updateAnimation(float dt) {
    if (!m_anim) return;
    MotionInfo m;
    m.state = m_loco->state();
    m.speed = m_loco->groundSpeed();
    m.progress = m_loco->traversalProgress();
    m.stateTime = m_loco->stateTime();
    m.fallHeight = m_loco->fallHeight();
    m.obstacleHeight = m_loco->lastObstacle().height;
    m.wallSide = m_loco->wallRunSide();
    m.wallClimb = m_loco->wallClimbing();
    m.hangVault = m_loco->hangVaulting();
    m.crouch = m_crouch;
    m.landed = m_loco->landed();
    animate(*m_anim, m, dt);
}

void ShowcaseModule::animate(khy::Animator& a, const MotionInfo& m, float dt) {
    using State = khy::Locomotion::State;
    if (m.jumped) a.play(m_stJump, 0.08f, true);
    const int cur = a.current();
    switch (m.state) {
    case State::Vault:
        if (m.hangVault && m_stClimbHigh >= 0 && m_stVaultClip >= 0) {
            // Over a thin wall from a hang: the 2 m climb's pull-up, then
            // the vault's second half (the body over, the legs swinging through).
            constexpr float split = khy::Locomotion::hangVaultSplit;
            const int clip = m.progress < split ? m_stClimbHigh : m_stVaultClip;
            if (cur != clip) a.play(clip, 0.12f);
            a.setProgress(m.progress < split ? 0.3f + 0.4f * m.progress / split : 0.4f + 0.6f * (m.progress - split) / (1.0f - split));
        } else if (m_stVaultClip >= 0) {
            if (cur != m_stVaultClip) a.play(m_stVaultClip, 0.08f);
            a.setProgress(m.progress);
        } else if (cur != m_stVault) a.play(m_stVault, 0.08f);
        break;
    case State::Leap: // between two edges: the tucked fall pose, then the hang
        if (m.wallClimb && m_stClimbHigh >= 0) {
            // Running up a wall: the 2 m climb's spring and reach (feet on
            // the wall by IK, see applyIk).
            if (cur != m_stClimbHigh) a.play(m_stClimbHigh, 0.08f);
            a.setProgress(0.3f * m.progress);
        } else if (cur != m_stFall) a.play(m_stFall, 0.1f);
        break;
    case State::WallRun: {
        const int run = m.wallSide < 0.0f ? m_stWallRunL : m_stWallRunR;
        if (cur != run) a.play(run, 0.1f);
        break;
    }
    case State::Ladder: // on a ladder: the hang's pose (no ladder clip yet)
    case State::Hang:
        // No hang clip in the UAL sets: the fall pose (legs down), slowed,
        // with hand IK on the edge. A pack with "Hang_Idle" is used by name.
        if (cur != m_stHang) a.play(m_stHang, 0.12f);
        break;
    case State::Climb:
        if (m_stClimbLow >= 0 && m_stClimbHigh >= 0) {
            // Low walls take the 1 m climb (a hop and push), high ones the 2 m.
            const int clip = m.obstacleHeight < kClimbHighFrom ? m_stClimbLow : m_stClimbHigh;
            if (cur != clip) a.play(clip, 0.1f);
            a.setProgress(m.progress);
            break;
        }
        // Stand-ins: hands up the wall first, then the step over the edge.
        if (m.progress < 0.6f) { if (cur != m_stClimbUp) a.play(m_stClimbUp, 0.1f); }
        else if (cur != m_stClimbOver) a.play(m_stClimbOver, 0.15f);
        break;
    case State::Air:
        if (cur == m_stJump && a.finished()) a.play(m_stFall, 0.15f);
        // Walked off an edge (not a jump): fall after a moment.
        else if (cur != m_stJump && cur != m_stFall && m.stateTime > 0.15f) a.play(m_stFall, 0.2f);
        break;
    case State::Ground: {
        if (m.landed && m.fallHeight > 0.6f) a.play(m_stLand, 0.06f);
        const int ground = m.crouch ? m_stCrouch : m_stMove;
        const bool landing = a.current() == m_stLand && !a.finished() && m.speed < 1.0f;
        const bool jumping = a.current() == m_stJump && a.stateTime() < 0.2f;
        if (!landing && !jumping && a.current() != ground) a.play(ground, m.landed ? 0.12f : 0.2f);
        break;
    }
    }
    a.setParameter(m.speed); // measured speed: legs match the ground, in turns too
    a.update(dt);
}

// Our player as the others should see it (NetModule sends it ~30x a second).
// Joined to a host with input replay: NetModule moves the player from our
// inputs (predicted, corrected by the host). False: move it here.
bool ShowcaseModule::stepNetPlayer(const khy::Locomotion::Input& in, float dt) {
#if KHY_ENABLE_NET
    if (!m_net) return false;
    khy::net::InputFrame f;
    f.move = glm::vec2(in.move.x, in.move.z);
    f.yaw = m_loco->facingYaw();
    f.buttons = static_cast<uint8_t>((in.fast ? khy::net::kButtonFast : 0) | (in.slow ? khy::net::kButtonSlow : 0) |
                                     (in.crouch ? khy::net::kButtonCrouch : 0) | (in.goUp ? khy::net::kButtonUp : 0));
    return m_net->stepPlayer(f, dt);
#else
    (void)in;
    (void)dt;
    return false;
#endif
}

void ShowcaseModule::sendNetState(const glm::vec3& feet) {
#if KHY_ENABLE_NET
    if (!m_net) return;
    khy::net::NetPlayerState st;
    st.position = feet;
    st.velocity = m_rigid->world().characterVelocity(m_player);
    st.yaw = m_facing;
    st.state = static_cast<uint8_t>(m_loco->state());
    st.speed = m_loco->groundSpeed();
    st.progress = m_loco->traversalProgress();
    // Vault / climb: the obstacle's height (which clip); else the fall.
    // Wall run: which side the wall is on.
    const bool traversing = m_loco->state() == khy::Locomotion::State::Vault || m_loco->state() == khy::Locomotion::State::Climb;
    st.aux = traversing ? m_loco->lastObstacle().height
           : m_loco->state() == khy::Locomotion::State::WallRun ? m_loco->wallRunSide() : m_loco->fallHeight();
    st.flags = m_crouch ? kFlagCrouch : 0;
    // Resets, scene visits and falling out of the world: a jump the
    // server's speed check should allow (and viewers shouldn't smooth).
    if (glm::length(feet - m_lastFeet) > 3.0f) st.flags |= khy::net::kPlayerTeleported;
    m_lastFeet = feet;
    m_net->setLocalPlayer(st);
#else
    (void)feet;
#endif
}

// Everyone else: our character model with its own animator, driven by the
// state they send (interpolated ~100 ms behind), or a box without a model.
void ShowcaseModule::updateAvatars(float dt) {
    m_avatarCapsules.clear();
#if KHY_ENABLE_NET
    const std::vector<khy::net::RemotePlayer> none;
    const auto& players = m_net ? m_net->remotePlayers() : none;
    for (auto it = m_avatars.begin(); it != m_avatars.end();) {
        const bool here = std::any_of(players.begin(), players.end(), [&](const khy::net::RemotePlayer& p) { return p.id == it->first && p.hasState; });
        if (here) { ++it; continue; }
        if (it->second.instance) m_models->remove(it->second.instance);
        it = m_avatars.erase(it);
    }
    using State = khy::Locomotion::State;
    for (const khy::net::RemotePlayer& p : players) {
        if (!p.hasState) continue;
        const khy::net::NetPlayerState& s = p.state;
        const glm::mat4 base = glm::rotate(glm::translate(glm::mat4(1.0f), s.position), glm::radians(-s.yaw), glm::vec3(0, 1, 0));
        if (!m_charModel || !m_animSet) {
            m_avatarCapsules.push_back(base);
            continue;
        }
        Avatar& a = m_avatars[p.id];
        if (!a.instance) {
            a.instance = m_models->spawn(m_charModel, base);
            m_models->setOverlayEnabled(a.instance, false);
            a.anim = std::make_unique<khy::Animator>(*m_animSet);
            addAnimatorStates(*a.anim);
        }
        const State now = static_cast<State>(std::min<int>(s.state, static_cast<int>(State::Ladder)));
        MotionInfo m;
        m.state = now;
        m.speed = s.speed;
        m.progress = s.progress;
        m.crouch = (s.flags & kFlagCrouch) != 0;
        if (static_cast<int>(now) != a.lastState) {
            // What a state change means: a take-off going up is a jump,
            // arriving on the ground is a landing from aux metres.
            m.jumped = now == State::Air && a.lastState == static_cast<int>(State::Ground) && s.velocity.y > 1.0f;
            m.landed = now == State::Ground && a.lastState == static_cast<int>(State::Air);
            a.stateTime = 0.0f;
            a.lastState = static_cast<int>(now);
        }
        a.stateTime += dt;
        m.stateTime = a.stateTime;
        m.fallHeight = s.aux;
        m.obstacleHeight = s.aux;
        m.wallSide = s.aux;
        animate(*a.anim, m, dt);
        a.at = s.position;
        m_models->setTransform(a.instance, glm::rotate(glm::translate(glm::mat4(1.0f), s.position), glm::radians(m_modelYaw - s.yaw), glm::vec3(0, 1, 0)));
        if (std::vector<glm::mat4>* locals = m_models->boneLocals(a.instance)) khy::poseToLocals(a.anim->pose(), *locals);
    }
#else
    (void)dt;
#endif
}

// ~0.1 ms for 300 crates on one core; far cheaper than 600 draws.
void ShowcaseModule::batchCrates() {
    static std::vector<khy::Vertex> v;
    static std::vector<uint32_t> i;
    v.clear();
    i.clear();
    const khy::RigidWorld& w = m_rigid->world();
    for (const Crate& c : m_crates) appendBox(w.transform(c.body), c.half, m_cubeColors[static_cast<size_t>(c.cube)], v, i);
    m_crateBatchIndices = i.size();
    if (!i.empty()) m_crateBatch->upload(v, i);
}

void ShowcaseModule::render(const khy::RenderContext& ctx) {
    m_level->draw(ctx, glm::mat4(1.0f), 0.0f, 0.85f);
    if (m_world) m_world->draw(ctx, glm::mat4(1.0f), 0.0f, 0.9f);
    drawPool(ctx);
    if (m_lava) m_lava->render(ctx);
    for (const SceneEntry& e : m_scenes)
        if (e.ground) e.ground->draw(ctx, glm::mat4(1.0f), 0.0f, 0.95f);
    khy::RigidWorld& w = m_rigid->world();
    if (m_crateBatchIndices) m_crateBatch->draw(ctx, glm::mat4(1.0f), 0.0f, 0.7f);
    if (m_propBatchIndices) m_propBatch->draw(ctx, glm::mat4(1.0f), 0.0f, 0.7f);
    if (m_propMetalIndices) m_propMetal->draw(ctx, glm::mat4(1.0f), 0.85f, 0.35f);
    if (m_rangeStatic) m_rangeStatic->draw(ctx, glm::mat4(1.0f), 0.0f, 0.85f);
    if (m_rangeBatchIndices) m_rangeBatch->draw(ctx, glm::mat4(1.0f), 0.0f, 0.7f);
    if (m_rangeMetalIndices) m_rangeMetal->draw(ctx, glm::mat4(1.0f), 0.8f, 0.4f);
    if (m_vehStatic) m_vehStatic->draw(ctx, glm::mat4(1.0f), 0.0f, 0.85f);
    if (m_vehBatchIndices) m_vehBatch->draw(ctx, glm::mat4(1.0f), 0.35f, 0.35f);
    if (m_planeBatchIndices) m_planeBatch->draw(ctx, glm::mat4(1.0f), 0.35f, 0.35f);
    if (m_natureStatic) m_natureStatic->draw(ctx, glm::mat4(1.0f), 0.0f, 0.85f);
    if (m_natureBatchIndices) m_natureBatch->draw(ctx, glm::mat4(1.0f), 0.0f, 0.8f);
    if (m_grassBatchIndices) m_grassBatch->draw(ctx, glm::mat4(1.0f), 0.0f, 0.9f);
    for (size_t k = 0; k < m_snowChunks.size(); ++k)
        if (m_snowIndices[k]) m_snowChunks[k]->draw(ctx, glm::mat4(1.0f), 0.0f, 0.6f);
    if (m_itemBatchIndices) m_itemBatch->draw(ctx, glm::mat4(1.0f), 0.15f, 0.55f);
    if (m_equipBatchIndices) m_equipBatch->draw(ctx, glm::mat4(1.0f), 0.15f, 0.55f);
    if (m_roundIndices) m_roundMesh->draw(ctx, glm::mat4(1.0f), 0.85f, 0.35f); // bullets stuck where they stopped
    if (m_trailIndices) m_trailMesh->draw(ctx, glm::mat4(1.0f), 0.0f, 1.0f);   // their streaks (they glow: uv.x)
    m_cubes[3]->draw(ctx, glm::scale(w.transform(m_platform), m_platformHalf), 0.3f, 0.4f);
    if (!m_charInstance && m_rig.mode != khy::CameraRig::Mode::FirstPerson && m_ride == Ride::None) {
        glm::mat4 t = glm::rotate(glm::translate(glm::mat4(1.0f), w.characterDrawPosition(m_player, m_app->fixedAlpha())), glm::radians(-m_facing), glm::vec3(0, 1, 0));
        m_capsule->draw(ctx, t, 0.0f, 0.6f);
    }
    for (const glm::mat4& t : m_avatarCapsules) m_capsule->draw(ctx, t, 0.0f, 0.6f);
}

void ShowcaseModule::prepass(const khy::PrepassContext& ctx) {
    if (m_lava && !ctx.sceneCovered) m_lava->prepass(ctx);
}

void ShowcaseModule::renderShadow(const khy::ShadowRenderContext& ctx) {
    m_level->drawShadow(ctx);
    if (m_world) m_world->drawShadow(ctx);
    if (m_lava) m_lava->renderShadow(ctx);
    for (const SceneEntry& e : m_scenes)
        if (e.ground) e.ground->drawShadow(ctx);
    khy::RigidWorld& w = m_rigid->world();
    if (m_crateBatchIndices) m_crateBatch->drawShadow(ctx);
    if (m_propBatchIndices) m_propBatch->drawShadow(ctx);
    if (m_propMetalIndices) m_propMetal->drawShadow(ctx);
    if (m_rangeStatic) m_rangeStatic->drawShadow(ctx);
    if (m_rangeBatchIndices) m_rangeBatch->drawShadow(ctx);
    if (m_rangeMetalIndices) m_rangeMetal->drawShadow(ctx);
    if (m_vehStatic) m_vehStatic->drawShadow(ctx);
    if (m_vehBatchIndices) m_vehBatch->drawShadow(ctx);
    if (m_planeBatchIndices) m_planeBatch->drawShadow(ctx);
    if (m_natureStatic) m_natureStatic->drawShadow(ctx);
    if (m_natureBatchIndices) m_natureBatch->drawShadow(ctx); // the grass casts none (too fine to show, too many)
    for (size_t k = 0; k < m_snowChunks.size(); ++k)
        if (m_snowIndices[k]) m_snowChunks[k]->drawShadow(ctx);
    if (m_itemBatchIndices) m_itemBatch->drawShadow(ctx);
    if (m_equipBatchIndices) m_equipBatch->drawShadow(ctx);
    m_cubes[3]->drawShadow(ctx, glm::scale(w.transform(m_platform), m_platformHalf));
    if (!m_charInstance && m_ride == Ride::None) m_capsule->drawShadow(ctx, glm::translate(glm::mat4(1.0f), w.characterDrawPosition(m_player, m_app->fixedAlpha())));
}

void ShowcaseModule::renderUi() {
    if (m_menuOpen || m_invOpen || m_mapOpen || m_demoHold) return; // (the hold demo: nothing over the pictures) the pause menu, the bag or the map has the screen
    using P = khy::ui::Panel;
    const float s = P::fontSize() / 13.0f;
    // On a narrow screen (a phone, a small window) the score bar reaches
    // the left edge: start under it, folded (a tap on the title opens it).
    // Upright, the score bar is taller, so lower still.
    // G833 r4 (phone 61bc88178: "developer panels HIDDEN", so ImGui drew nothing but the readout): init() turns the
    // "debug overlay" setting on, but a later settings apply (the phone's own profile, where it is off) hid the panels
    // again. This panel is the showcase's UI, so it keeps them shown; F1 / the pause row still show or hide the engine
    // panels one by one (setUiVisible), which this leaves alone.
    if (!m_app->panelsVisible()) {
        m_app->setPanelsVisible(true);
        // G833 r5 (phone 1b4d7f313): in a private app the runtime refuses them unless game.json opted in ("debugTools": true,
        // build_apk.py writes the marker): say which, so the log never claims "shown" while nothing is drawn.
        if (!m_panelsForced) {
            if (m_app->panelsVisible()) khy::log::get(name())->info("developer panels were hidden by the settings; shown again (the showcase panel is this demo's UI)");
            else khy::log::get(name())->warn("developer panels refused by this app (no debug-tools marker): the showcase panel cannot draw");
        }
        m_panelsForced = true;
    }
    const glm::vec2 origin = P::workArea(); // the safe area
    const glm::vec2 view = P::workSize();
    const bool narrow = view.x < 1100.0f * s;
    // Wide: under the corner the fps readout uses (KHY_FPS, F3), not over it.
    const float y = !narrow ? 70.0f * s : view.y > view.x ? view.y * 0.15f : 80.0f * s;
    // Task 166c: each run it starts in its own place (not where a saved layout left it): a column at the top left, at most a quarter
    // of the width, out of the middle where the game's prompts are. Moved or folded during a run, it stays where it was put.
    const float width = std::min(300.0f * s, std::max(220.0f * s, view.x * 0.25f));
    // KHY_SHOWCASE_PANEL_OPEN=1: open from the start on a phone too (G833 r3: a picture where the panel can't be missed).
    static const bool openAnyway = khy::dev::flag("KHY_SHOWCASE_PANEL_OPEN");
    if (narrow && !openAnyway) P::foldNext(); // open on a phone it covers the stick and half the view
    // Placed once a run, whatever a saved layout says (G833 r2, phone 64bfb2a0a: no panel at all; Panel::begin places only
    // on first use ever, so the phone kept where an earlier build had pushed it, off the screen). origin, y and width are
    // screen points already, so they go straight to the window, not through Panel::begin's own scaling.
    if (!m_panelPlaced) {
        khy::gui::setNextWindowPos(glm::vec2(origin.x + 10 * s, origin.y + y), khy::gui::Cond::Always);
        khy::gui::setNextWindowSize(glm::vec2(width, 0.0f), khy::gui::Cond::Always);
    }
    P::begin("Khymera Showcase", nullptr, glm::vec2(0.0f), glm::vec2(0.0f));
    if (!m_panelPlaced) {
        m_panelPlaced = true;
        const glm::vec2 at = khy::gui::windowPos();
        khy::log::get(name())->info("showcase panel at ({:.0f}, {:.0f}) of a {:.0f} x {:.0f} view, {:.0f} wide{}", at.x, at.y, view.x,
                                         view.y, width, narrow && !openAnyway ? ", folded (a tap on its title opens it)" : "");
    }
    // G833 r3 (phone a96545f02: placed at (82, 608) but nothing seen there): a second of frames later, what was really
    // drawn: the window's own rectangle as ImGui laid it out, against the screen ImGui draws on and the work area, and
    // whether the developer panels are shown at all (hidden, ImGui draws only the frame-rate readout).
    if (m_panelChecks >= 0 && ++m_panelChecks == 60) {
        m_panelChecks = -1;
        const glm::vec2 at = khy::gui::windowPos();
        const glm::vec2 screen = khy::gui::displaySize();
        const float w = khy::gui::windowWidth(), h = khy::gui::windowHeight();
        const bool inside = at.x >= 0.0f && at.y >= 0.0f && at.x + std::min(w, 40.0f) <= screen.x && at.y + std::min(h, 20.0f) <= screen.y;
        khy::log::get(name())->info("showcase panel drawn: ({:.0f}, {:.0f}) {:.0f} x {:.0f} on a {:.0f} x {:.0f} screen (work area ({:.0f}, {:.0f}) "
                                    "{:.0f} x {:.0f}); {}; developer panels {}",
                                    at.x, at.y, w, h, screen.x, screen.y, origin.x, origin.y, view.x, view.y,
                                    inside ? "on the screen" : "OFF the screen", m_app->panelsVisible() ? "shown" : "HIDDEN (nothing but the readout is drawn)");
    }
    P::wrapped(m_status);
    // R6(b): every number says what it is; the (i) after it says what it means and how to change it.
    const auto readout = [](const char* label, const std::string& value, const std::string& tip) {
        P::textDisabled(label);
        P::tooltip(tip);
        P::sameLine();
        P::text(value);
        P::tooltip(tip);
        P::sameLine();
        P::textDisabled("(i)");
        P::tooltip(tip);
    };
    readout("Frame rate", std::format("{:.0f} fps", static_cast<double>(m_fps)),
            "Frames drawn per second (fps), measured over the last second. 60 or more is smooth. Lower it with a bigger window or "
            "more rubble; F3 shows the engine's own frame timings.");
    khy::RigidWorld& w = m_rigid->world();
    const khy::Locomotion::State ls = m_loco->state();
    // Measured: scripted moves (wall run, vault) have no physics velocity.
    readout("Speed", std::format("{:.1f} m/s, {}", static_cast<double>(m_loco->groundSpeed()),
                                 ls == khy::Locomotion::State::Hang      ? "hanging"
                                 : ls == khy::Locomotion::State::Leap    ? "leaping"
                                 : ls == khy::Locomotion::State::WallRun ? "wall running"
                                 : w.characterOnGround(m_player)         ? "on ground"
                                                                         : "in the air"),
            "How fast your character moves over the ground, in metres per second (m/s), and what it is doing. Walking is about 1.6, "
            "running 3.6, sprinting (Shift) 6.2. A vault or a wall run moves you by script, so it reads 0 there.");
    const glm::vec3 feet = w.characterPosition(m_player);
    readout("Feet at", std::format("x {:.1f}  y {:.1f}  z {:.1f}", static_cast<double>(feet.x), static_cast<double>(feet.y), static_cast<double>(feet.z)),
            "Where your character's feet are in the world, in metres: x is east-west, y is height above the ground plane, z is "
            "north-south. Handy to tell someone where a bug happened.");
    readout("Stance", std::format("{}, {:.1f} m tall", m_crouch ? "crouched" : "standing", static_cast<double>(w.characterHeight(m_player))),
            "Standing or crouched (C, or B on a controller), and how tall your character's body is now in metres. Crouched you fit "
            "under low beams; you stand up again only where there is room.");
    if (m_wantCrouch != m_crouch) P::textColored(0xFF4DCCFFu /* rgba(255, 204, 77), as khy::ui::rgba packs it */, "No room to stand up");
    readout("Physics", std::format("{} bodies, {} awake, {:.2f} ms", w.bodyCount(), w.activeBodyCount(), w.lastStepMs()),
            "Rigid bodies are the things physics moves (crates, rubble, planks). Awake ones are moving and cost time; resting ones "
            "sleep and cost almost nothing. The milliseconds (ms) are how long the last physics step took: under 4 ms leaves room "
            "for drawing at 60 fps.");
    if (P::section("Controls", true)) {
        P::text("Keyboard: WASD move, Shift sprint, Alt walk, Space jump / vault / climb,\nC crouch / let go, mouse look, wheel zoom, V view, left click shoot or throw, E push,\nF pick up / put down, G spawn menu, R reset, Q ping, P talk, B/N toys, F1 engine panels,\nEsc menu (frees the mouse).\n"
                               "Controller: left stick move, right stick look, A jump / vault / climb, B crouch,\nL3 sprint, RT shoot or throw, Y push, X pick up / put down, RB spawn menu,\n"
                               "R3 view, d-pad up/down zoom, d-pad left ping, LB talk, Start or View menu.");
        P::slider("Mouse sensitivity", m_mouseSensitivity, 0.02f, 0.5f, "%.2f deg/px");
        P::slider("Stick / gyro speed", m_stickSpeed, 45.0f, 540.0f, "%.0f deg/s");
        if (P::button("Left-handed keys (mirror)")) khy::InputModule::mirrorKeyboard(m_input->map(0));
        P::sameLine();
        if (P::button("Save bindings")) m_status = m_input->save() ? "Bindings saved to " + m_input->path() : "Could not save bindings";
        P::sameLine();
        if (P::button("Defaults")) m_input->map(0).restoreDefaults();
        if (P::treeNode("Current bindings")) { // a section, not a tree list
            const khy::InputMap& in = m_input->map(0);
            for (const khy::ActionDef& a : in.actions()) {
                if (a.context != "game") continue;
                std::string text;
                for (size_t i : in.bindingsFor(a.id)) {
                    const khy::Binding& bnd = in.bindings()[i];
                    if (!text.empty()) text += ", ";
                    for (const khy::InputSource& mod : bnd.modifiers) text += m_input->devices().describe(mod) + "+";
                    text += m_input->devices().describe(bnd.source);
                }
                P::text(std::format("{}{}: {}", in.held(a.id) ? "> " : "  ", a.label, text));
            }
            P::textDisabled("Rebind everything in the RmlUi demo's Input screen (same input.json).");
            P::treePop();
        }
    }
    if (P::section("Scenes", true)) {
        if (m_scenes.empty()) P::wrapped("No scenes/*.scene.json found.");
        for (size_t k = 0; k < m_scenes.size(); ++k) {
            P::pushId(static_cast<int>(k));
            if (P::button("Go")) visitScene(k);
            P::sameLine();
            P::text(m_scenes[k].file.name.c_str());
            P::tooltip(m_scenes[k].file.description);
            P::popId();
        }
        if (P::button("Back to the course")) { m_loco->teleport(ownSpawn()); m_rig.yaw = 0.0f; }
    }
    if (P::section("Movement")) {
        // One name per khy::Locomotion::State, in order.
        static const char* kStates[] = { "ground", "air", "vault", "climb", "hang", "leap", "wall run", "ladder" };
        static_assert(std::size(kStates) == static_cast<size_t>(khy::Locomotion::State::Ladder) + 1);
        static const char* kKinds[] = { "nothing", "vault", "climb" };
        P::text(std::string("State: ") + kStates[static_cast<int>(m_loco->state())]);
        const khy::Locomotion::Sensor& sensor = m_sprint ? m_loco->settings().sprintSensor : m_loco->settings().walkSensor;
        khy::Locomotion::Obstacle ahead = m_loco->probe(m_loco->facing(), sensor);
        P::text(std::format("Ahead: {} ({:.2f} m high, {:.2f} m deep)", kKinds[static_cast<int>(ahead.kind)], static_cast<double>(ahead.height),
                            ahead.depth > 100.0f ? 0.0 : static_cast<double>(ahead.depth)));
        khy::Locomotion::Settings& ms = m_loco->settings();
        P::slider("Turn rate", ms.turnRate, 90.0f, 1440.0f, "%.0f deg/s");
        P::slider("Sprint turn rate", ms.sprintTurnRate, 90.0f, 1440.0f, "%.0f deg/s");
        P::slider("Speed in sharp turns", ms.turnSpeedFactor, 0.2f, 1.0f);
        P::slider("Air steering", ms.airAcceleration, 0.0f, 20.0f, "%.1f m/s2");
        P::slider("Vault clearance", ms.vaultClearance, 0.0f, 0.6f, "%.2f m");
        P::slider("Climb time", ms.climbTime, 0.3f, 2.0f, "%.2f s");
        P::wrapped("Parkour lane at x = 20: fence and low wall (vault), block (climb), 2.1 m ledge (sprint, then climb), 3 m wall (jump at it to hang: A/D shimmy, also round corners, Space climb, back + Space jump off, C let go).");
    }
    if (P::section("Performance")) {
        const khy::ResourceBudget& b = m_app->resourceBudget();
        P::text(std::format("{} worker thread(s) of {} cores, frame cap {}, now {:.0f}", b.workerThreads, khy::usableCpuCount(),
                            b.frameRateLimit > 0.0f ? std::to_string(static_cast<int>(b.frameRateLimit)) : std::string("vsync/none"),
                            static_cast<double>(m_app->effectiveFrameRateLimit())));
        if (khy::SettingsModule* sm = m_app->getModule<khy::SettingsModule>()) {
            khy::EngineSettings::Performance& p = sm->settings().performance;
            bool changed = P::checkbox("Use everything (all cores, no caps)", p.useEverything);
            changed |= P::slider("Background frame cap", p.backgroundFrameRate, 0.0f, 60.0f, "%.0f fps");
            changed |= P::slider("3D render scale", p.renderScale, 0.5f, 1.0f, "%.2f");
            changed |= P::slider("Worker threads (0 = auto, restart)", p.workerThreads, 0, static_cast<int>(khy::usableCpuCount()) * 2);
            if (changed) sm->apply();
            if (P::button("Save settings")) sm->save();
        }
        P::separator();
        if (m_stressActive) {
            P::text("Stress test running...");
        } else {
            if (P::button("Run stress test (36 s)")) startStressTest();
            P::sameLine();
            P::textDisabled("walk, 300 crates, impacts; writes one report");
        }
        if (!m_stressReport.empty()) {
            const khy::FrameStats::Summary all = m_stressStats.overall();
            P::text(std::format("Last: {}, {:.0f} fps avg, {:.0f} fps 1% low", khy::FrameStats::verdict(all), all.fpsAvg, all.low1Fps));
            P::wrapped(m_stressReport + ".txt");
        }
    }
    if (P::section("Guns")) {
        P::slider("Bullet push (x its momentum)", m_bulletPush, 0.0f, 10.0f, "%.1f");
        P::tooltip("What a bullet hands to what it hits: 1 is the round's own momentum (a rifle round ~8 N s), more feels bigger.");
        P::slider("Bullet wear (x its energy)", m_bulletWear, 0.0f, 5.0f, "%.1f");
        P::tooltip("Hits add up on FEMFX breakables: a piece of the plank comes loose on the 3rd rifle round into it, of a stone wall on the 5th. 0 = each round on its own.");
        P::checkbox("Bullet holes", m_bulletHoles);
        P::sameLine();
        P::checkbox("Bullets stay stuck", m_bulletsStick);
        P::slider("Wait for the barrel (s)", m_shotGate.settings.maxWait, 0.0f, 0.5f, "%.2f");
        P::tooltip("From the hip a shot waits until the arms have the gun on the crosshair, at most this long.");
        P::text(std::format("In flight {}, stuck {}, holes {}", m_shots ? m_shots->shots().size() : size_t(0), m_rounds.count(), m_holes.size()));
    }
    if (P::section("Character")) {
        P::checkbox("Feet on the ground (foot IK)", m_footIk);
        P::checkbox("Hands on edges (hand IK)", m_handIk);
        P::text(std::format("Lean {:.1f} degrees", static_cast<double>(glm::length(m_ik.leanDegrees()))));
        scanCatalog();
        std::vector<std::string> names{ "UAL mannequin" };
        names.insert(names.end(), m_characters.begin(), m_characters.end());
        int picked = 0;
        for (size_t c = 0; c < m_characters.size(); ++c)
            if (m_characters[c] == m_character) picked = static_cast<int>(c) + 1;
        if (P::combo("Character", picked, names)) useCharacter(picked == 0 ? std::string() : m_characters[static_cast<size_t>(picked) - 1]);
        P::wrapped("Synty characters wear the UAL clips, retargeted by bone name.");
    }
    if (P::section("Lighting")) {
        P::slider("Sun direction", m_sunAzimuth, -180.0f, 180.0f, "%.0f deg");
        P::slider("Sun height", m_sunElevation, 2.0f, 90.0f, "%.0f deg");
        P::slider("Sun strength", m_sunIntensity, 0.0f, 3.0f);
        P::colorEdit("Sun colour", m_sunColor);
        P::slider("Ambient", m_ambient, 0.0f, 1.0f);
    }
    if (m_lava && P::section("Lava")) {
        P::text(std::format("Block: {}, {:.0f} % left", m_lava->blockName(), static_cast<double>(m_lava->blockLeft() * 100.0f)));
        P::text(std::format("Liquid: {} / {} particles, {:.2f} ms a step ({})", m_lava->particles(), m_lava->budget(), m_lava->stepMs(),
                            m_lava->threaded() ? "on its own thread" : "inside the frame"));
        if (P::button("Next block")) m_lava->next();
        P::textDisabled("Runs only while a camera is within 18 m.");
    }
    if (P::section("Split screen")) {
        int players = static_cast<int>(m_locals.size()) + 1;
        if (P::slider("Players", players, 1, static_cast<int>(khy::kMaxViews))) setLocalPlayers(players);
        P::checkbox("Two players side by side (off: stacked)", m_splitSideBySide);
        P::checkbox("Overhead view (picture-in-picture)", m_overhead);
        P::text("Player 1: keyboard and mouse, and any controller nobody else has.");
        for (size_t i = 0; i < m_locals.size(); ++i) {
            const khy::InputDevices::Device* d = m_locals[i].pad ? m_input->devices().find(m_locals[i].pad) : nullptr;
            P::text(std::format("Player {}: {}", i + 2, d ? d->label() : std::string("no controller, runs the lane")));
        }
    }
    if (P::section("Camera")) {
        bool third = m_rig.mode == khy::CameraRig::Mode::ThirdPerson;
        if (P::checkbox("Third person (V)", third)) m_rig.mode = third ? khy::CameraRig::Mode::ThirdPerson : khy::CameraRig::Mode::FirstPerson;
        P::slider("Arm length", m_rig.settings.armLength, 1.5f, 10.0f);
        P::slider("Shoulder", m_shoulder, -1.0f, 1.0f);
        P::slider("Lag", m_rig.settings.positionLag, 0.0f, 30.0f);
        P::slider("Field of view", m_rig.settings.fovDegrees, 40.0f, 100.0f);
    }
    P::end();
}

} // namespace khy_showcase
