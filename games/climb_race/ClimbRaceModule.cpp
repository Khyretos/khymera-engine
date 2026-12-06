#include "ClimbRaceModule.h"
#include "khy/Parse.h"
#include "khy/RuntimeFolder.h"

#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/GrassField.h"
#include "khy/Level.h"
#include "khy/ImpactSynth.h"
#include "khy/Log.h"
#include "khy/SphereImpostors.h"
#include "khy/Viewports.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/NetModule.h"
#include "khy/modules/LobbyModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/UiModule.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <typeindex>

namespace climb_race {

namespace {

constexpr float kLaneX = 10.0f;     // each face's centre, left and right of x = 0
constexpr float kStartOut = 3.5f;   // m in front of the rock at the start line
constexpr float kFallRegrab = 0.35f;
constexpr float kRestRate = 30.0f;  // stamina per second standing on a ledge or the ground

float envFloat(const char* name, float fallback) {
    const char* v = khy::dev::env(name);
    return v && *v ? static_cast<float>(khy::toDouble(v)) : fallback;
}
bool envOn(const char* name) {
    const char* v = khy::dev::env(name);
    return v && *v == '1';
}

void appendMesh(const khy::ClimbMesh& m, std::vector<khy::Vertex>& v, std::vector<uint32_t>& idx) {
    const uint32_t base = static_cast<uint32_t>(v.size());
    for (size_t i = 0; i < m.positions.size(); ++i) v.push_back({ m.positions[i], m.colors[i], m.normals[i], glm::vec2(0.0f) });
    for (uint32_t i : m.indices) idx.push_back(base + i);
}

// One box as 24 vertices (flat-shaded faces).
void appendBox(const glm::vec3& center, const glm::vec3& half, const glm::vec3& color, std::vector<khy::Vertex>& v, std::vector<uint32_t>& idx) {
    const glm::vec3 normals[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    for (const glm::vec3& n : normals) {
        const glm::vec3 u = std::abs(n.y) > 0.5f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
        const glm::vec3 w = glm::cross(n, u);
        const uint32_t base = static_cast<uint32_t>(v.size());
        for (glm::vec2 k : { glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(1, 1), glm::vec2(-1, 1) })
            v.push_back({ center + (n + u * k.x + w * k.y) * half, color, n, glm::vec2(0.0f) });
        if (glm::dot(glm::cross(u, w), n) >= 0.0f) idx.insert(idx.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
        else idx.insert(idx.end(), { base, base + 2, base + 1, base, base + 3, base + 2 });
    }
}

// A deterministic 0..1 from two integers, so the scenery is the same every run (and on every machine).
float hash01(int a, int b) {
    uint32_t h = static_cast<uint32_t>(a) * 374761393u + static_cast<uint32_t>(b) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xFFFFu) / 65535.0f;
}

// A pine: a trunk and four boxes that narrow toward the top (G249: the meadow had nothing on it).
void appendPine(const glm::vec3& base, float height, float tone, std::vector<khy::Vertex>& v, std::vector<uint32_t>& idx) {
    appendBox(base + glm::vec3(0.0f, height * 0.12f, 0.0f), { height * 0.035f, height * 0.12f, height * 0.035f }, { 0.32f, 0.22f, 0.14f }, v, idx);
    for (int i = 0; i < 4; ++i) {
        const float t = static_cast<float>(i) / 3.0f;
        const float half = height * (0.24f - 0.17f * t);
        const glm::vec3 green(0.10f + 0.05f * tone, 0.30f + 0.12f * tone - 0.04f * t, 0.12f);
        appendBox(base + glm::vec3(0.0f, height * (0.27f + 0.19f * static_cast<float>(i)), 0.0f), { half, height * 0.1f, half }, green, v, idx);
    }
}

// A string of pennants between two poles, sagging in the middle.
void appendBunting(const glm::vec3& a, const glm::vec3& b, float sag, std::vector<khy::Vertex>& v, std::vector<uint32_t>& idx) {
    static const glm::vec3 colors[5] = { { 0.95f, 0.25f, 0.2f }, { 1.0f, 0.8f, 0.2f }, { 0.25f, 0.6f, 0.95f }, { 0.35f, 0.8f, 0.35f }, { 0.95f, 0.95f, 0.9f } };
    for (const glm::vec3& pole : { a, b }) appendBox({ pole.x, pole.y * 0.5f, pole.z }, { 0.07f, pole.y * 0.5f, 0.07f }, { 0.75f, 0.72f, 0.65f }, v, idx);
    const int n = 30;
    glm::vec3 prev = a;
    for (int i = 1; i <= n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(n);
        glm::vec3 p = glm::mix(a, b, t);
        p.y -= sag * 4.0f * t * (1.0f - t);
        appendBox((prev + p) * 0.5f, glm::max(glm::abs(p - prev) * 0.5f, glm::vec3(0.012f)), { 0.2f, 0.2f, 0.2f }, v, idx); // the rope
        if (i < n && i % 2 == 0) appendBox(p + glm::vec3(0.0f, -0.17f, 0.0f), { 0.13f, 0.17f, 0.012f }, colors[(i / 2) % 5], v, idx);
        prev = p;
    }
}

float yawOf(const glm::vec3& d) { return glm::degrees(std::atan2(d.x, -d.z)); }

} // namespace

ClimbRaceModule::ClimbRaceModule() = default;
ClimbRaceModule::~ClimbRaceModule() = default;

std::vector<khy::ModuleDependency> ClimbRaceModule::dependencies() const {
    return { { std::type_index(typeid(khy::RigidBodyModule)), true, "the rock, the ledges and the climbers' bodies (Jolt)" },
             { std::type_index(typeid(khy::InputModule)), true, "the grab controls, rebindable" },
             { std::type_index(typeid(khy::ModelModule)), false, "the climbers' animated bodies" },
             { std::type_index(typeid(khy::UiModule)), false, "the HUD: stamina, clock, hands" },
             { std::type_index(typeid(khy::LobbyModule)), false, "the start menu: players join, pick a look, set the CPU climbers" },
             { std::type_index(typeid(khy::NetModule)), false, "online races: Host / Join in the start menu" },
             { std::type_index(typeid(khy::AudioModule)), false, "grabs, falls, rocks and the finish, synthesised" } };
}

void ClimbRaceModule::init(khy::Application& app) {
    m_app = &app;
    m_rigid = app.getModule<khy::RigidBodyModule>();
    m_input = app.getModule<khy::InputModule>();
    m_models = app.getModule<khy::ModelModule>();
    m_net = app.getModule<khy::NetModule>();
    m_lobby = app.getModule<khy::LobbyModule>();
    m_audio = app.getModule<khy::AudioModule>();

    m_randomSeed = static_cast<uint32_t>(envFloat("KHY_CLIMB_SEED", 7.0f));
    m_autopilot = envOn("KHY_CLIMB_AUTOPILOT");
    m_botPause = envFloat("KHY_CLIMB_BOT_PAUSE", -1.0f);
    m_defaultCpus = std::clamp(static_cast<int>(envFloat("KHY_CLIMB_CPUS", 1.0f)), 0, khy::Lobby::kMaxCpus);
    m_quitAfter = envFloat("KHY_CLIMB_QUIT", -1.0f);
    if (envOn("KHY_CLIMB_ROCKFALL")) m_rockfall = 1.0f;
    m_climbCamera = envFloat("KHY_CLIMB_CLOSEUP", m_climbCamera);
    // How to play before the first race, unless nobody's there to read it.
    const char* lobbyOff = khy::dev::env("KHY_CLIMB_LOBBY");
    const bool noLobby = lobbyOff && *lobbyOff == '0'; // straight into a race: no how-to card either
    const char* intro = khy::dev::env("KHY_CLIMB_INTRO");
    m_howtoFirst = intro && *intro ? *intro == '1' : !(m_autopilot || m_quitAfter > 0.0f || m_rockfall >= 0.0f || noLobby);

    // Controls: the usual character actions (move, look, jump, sprint),
    // the hands on the triggers (mouse buttons, Q/E) and the feet on the
    // bumpers (Z/X). Left side is the left hand or foot. Held jump is a
    // lunge (a tap does nothing on the rock).
    for (int p = 0; p < khy::Lobby::kMaxSeats; ++p) {
        m_input->setPlayers(p + 1);
        khy::InputMap& in = m_input->map(p);
        khy::InputModule::defineCharacterActions(in);
        // Those buttons are the hands here.
        for (const char* a : { "fire", "aim", "interact", "crouch", "camera.toggle", "audio.ping" }) in.clearBindings(a);
        using IM = khy::InputModule;
        // Q is the left hand and the D-pad moves through the start menu, so
        // the navigation ping is G only; the pad's right stick click (no
        // camera modes here) toggles walking.
        in.addBinding(IM::bind("audio.ping", IM::key(khy::Key::G)));
        in.addBinding(IM::bind("walk", IM::pad(khy::PadButton::RightStick), khy::Trigger::Toggle));
        in.defineAction({ "grab.left", "Left hand: reach for the lit hold (and catch a lunge)", "Climbing", "game", khy::ActionType::Axis1D });
        in.defineAction({ "grab.right", "Right hand: reach for the lit hold (and catch a lunge)", "Climbing", "game", khy::ActionType::Axis1D });
        in.defineAction({ "foot.left", "Left foot: step onto the lit foothold", "Climbing", "game" });
        in.defineAction({ "foot.right", "Right foot: step onto the lit foothold", "Climbing", "game" });
        in.defineAction({ "letgo", "Let go of the rock", "Climbing", "game" });
        in.defineAction({ "race.again", "Race again", "Race", "game" });
        in.defineAction({ "race.new", "Next mountain", "Race", "game" });
        in.defineAction({ "menu", "Back to the menu (players, CPU climbers)", "Race", "game" });
        in.defineAction({ "panels", "Developer panels", "Game", "game" });
        in.defineAction({ "help", "How to play", "Race", "game" });
        auto trigger = [&](const char* action, khy::PadAxis axis) {
            khy::Binding b = IM::bind(action, IM::padAxis(axis, 1), khy::Trigger::Continuous);
            b.deadzone = 0.05f;
            in.addBinding(b);
        };
        trigger("grab.left", khy::PadAxis::LeftTrigger);
        trigger("grab.right", khy::PadAxis::RightTrigger);
        in.addBinding(IM::bind("grab.left", IM::mouse(khy::MouseButton::Left), khy::Trigger::Continuous));
        in.addBinding(IM::bind("grab.right", IM::mouse(khy::MouseButton::Right), khy::Trigger::Continuous));
        in.addBinding(IM::bind("grab.left", IM::key(khy::Key::Q), khy::Trigger::Continuous));
        in.addBinding(IM::bind("grab.right", IM::key(khy::Key::E), khy::Trigger::Continuous));
        in.addBinding(IM::bind("foot.left", IM::pad(khy::PadButton::LeftShoulder)));
        in.addBinding(IM::bind("foot.right", IM::pad(khy::PadButton::RightShoulder)));
        in.addBinding(IM::bind("foot.left", IM::key(khy::Key::Z)));
        in.addBinding(IM::bind("foot.right", IM::key(khy::Key::X)));
        in.addBinding(IM::bind("letgo", IM::pad(khy::PadButton::East)));
        in.addBinding(IM::bind("letgo", IM::key(khy::Key::C)));
        in.addBinding(IM::bind("race.again", IM::pad(khy::PadButton::Start)));
        in.addBinding(IM::bind("race.again", IM::key(khy::Key::R)));
        in.addBinding(IM::bind("race.new", IM::pad(khy::PadButton::North)));
        in.addBinding(IM::bind("race.new", IM::key(khy::Key::N)));
        // Select (and Esc) is the pause menu (khy::GameShellModule), whose
        // Main menu comes back here; M stays a keyboard shortcut.
        in.addBinding(IM::bind("menu", IM::key(khy::Key::M)));
        in.addBinding(IM::bind("panels", IM::key(khy::Key::F1)));
        in.addBinding(IM::bind("help", IM::key(khy::Key::H)));
        in.addBinding(IM::bind("help", IM::pad(khy::PadButton::West)));
    }
    m_input->setPlayers(1);
    // Touch: jump (hold to lunge), both hands, both feet, let go.
    khy::TouchLayoutOptions touch;
    touch.buttons = { "jump", "grab.right", "grab.left", "foot.right", "foot.left", "letgo" };
    m_input->setTouchLayout(touch);
    m_input->addTouchHider([this] { return m_howto; }); // How to play has the screen (its Start is a button)
    m_input->commitDefaults();

    // The unit cube markers: left hand, right hand, out of reach, charging.
    const glm::vec3 colors[4] = { { 0.2f, 0.95f, 1.0f }, { 1.0f, 0.3f, 0.85f }, { 1.0f, 0.2f, 0.15f }, { 1.0f, 0.85f, 0.2f } };
    for (int i = 0; i < 4; ++i) {
        std::vector<khy::Vertex> v;
        std::vector<uint32_t> idx;
        appendBox(glm::vec3(0.0f), glm::vec3(0.5f), colors[i], v, idx);
        m_markers[i] = std::make_unique<khy::DynamicMeshRenderer>(app);
        m_markers[i]->upload(v, idx);
    }
    {
        std::vector<khy::Vertex> v;
        std::vector<uint32_t> idx;
        appendBox({ 0.0f, 0.9f, 0.0f }, { 0.28f, 0.9f, 0.2f }, { 0.85f, 0.85f, 0.9f }, v, idx);
        appendBox({ 0.0f, 1.55f, -0.2f }, { 0.2f, 0.08f, 0.03f }, { 0.1f, 0.1f, 0.15f }, v, idx);
        m_capsule = std::make_unique<khy::DynamicMeshRenderer>(app);
        m_capsule->upload(v, idx);
    }

    app.camera().farPlane = 250.0f;
    app.window().setQuitOnEscape(false); // Esc frees the mouse
    if (auto* shell = app.getModule<khy::GameShellModule>()) {
        // The pause menu's Main menu goes back to the start menu (the lobby);
        // Start is "race again" once a local climber is done.
        shell->onMainMenu = [this] {
            if (m_phase != Phase::Lobby) backToLobby();
        };
        shell->startIsTheGames = [this] {
            if (m_phase == Phase::Finished) return true;
            if (m_phase != Phase::Racing) return false;
            for (const Racer& r : m_racers)
                if (r.seat >= 0 && isDone(r)) return true;
            return false;
        };
    }
    loadCharacter();
    buildScenery();
    loadMountainList();
    loadProgress();
    setupLobby(); // the Mountain row, and KHY_CLIMB_MOUNTAIN / KHY_CLIMB_SEED
    setupNet();
    const std::vector<Entry> roster = wantedRoster();
    useMountain(chosenMountain());
    buildMountain(static_cast<int>(roster.size()));
    buildRacers(roster);
    buildHud();
    // Without the menu (or asked to skip it): straight into a race.
    if (!m_lobby || !m_lobby->isOpen()) startFromLobby();
}

void ClimbRaceModule::loadMeadow() {
    const char* base = khy::runtimeBasePath();
    const std::filesystem::path file = std::filesystem::path(base ? base : "") / "levels" / "meadow.level.json";
    std::string error;
    m_meadow = khy::Level{};
    std::error_code ec;
    if (std::filesystem::exists(file, ec) && !m_meadow.load(file.string(), &error))
        khy::log::get(name())->warn("meadow level {}: {}", file.generic_string(), error);
}

void ClimbRaceModule::buildScenery() {
    khy::RigidWorld& w = m_rigid->world();
    std::vector<khy::Vertex> v;
    std::vector<uint32_t> idx;
    // The meadow in front of the mountain.
    const glm::vec3 groundHalf(130.0f, 0.5f, 60.0f), groundCenter(0.0f, -0.5f, 20.0f);
    appendBox(groundCenter, groundHalf, { 0.3f, 0.42f, 0.24f }, v, idx);
    khy::RigidWorld::BodyDesc d;
    d.motion = khy::RigidWorld::Motion::Static;
    d.halfExtents = groundHalf;
    d.position = groundCenter;
    m_scenery.push_back(w.add(d));
    // The meadow's scenery comes from levels/meadow.level.json (the editor's Level panel: move a pine, change its
    // height, add flowers, set the grass; G249). Classes: pine, flowers, bunting (see buildMountain), grass.
    loadMeadow();
    auto prop = [](const khy::LevelEntity& e, const char* key, float fallback) {
        const auto it = e.props.find(key);
        return it == e.props.end() || it->second.empty() ? fallback : std::strtof(it->second.c_str(), nullptr);
    };
    static const glm::vec3 petals[5] = { { 1.0f, 0.9f, 0.2f }, { 0.95f, 0.95f, 0.95f }, { 0.9f, 0.35f, 0.55f }, { 0.55f, 0.5f, 0.95f }, { 1.0f, 0.55f, 0.15f } };
    for (const khy::LevelEntity& e : m_meadow.entities) {
        if (e.classname == "pine") {
            appendPine(e.position, prop(e, "height", 9.0f), prop(e, "tone", 0.5f), v, idx);
        } else if (e.classname == "flowers") {
            const int count = static_cast<int>(prop(e, "count", 20.0f)), seed = static_cast<int>(prop(e, "seed", 0.0f));
            const float radius = prop(e, "radius", 10.0f);
            for (int i = 0; i < count; ++i) {
                const float a = 6.2831853f * hash01(i + 1000 * seed, 11), r = radius * std::sqrt(hash01(i + 1000 * seed, 12));
                const glm::vec3 at = e.position + glm::vec3(std::cos(a) * r, 0.0f, std::sin(a) * r);
                appendBox(at + glm::vec3(0.0f, 0.25f, 0.0f), { 0.03f, 0.25f, 0.03f }, { 0.2f, 0.45f, 0.15f }, v, idx);
                appendBox(at + glm::vec3(0.0f, 0.52f, 0.0f), { 0.13f, 0.05f, 0.13f }, petals[(i + seed) % 5], v, idx);
            }
        } else if (e.classname == "grass" && !m_grass) {
            // The blades: where they grow is the entity's box (size "x z" metres round it); the start strips stay bare.
            khy::GrassSettings gs;
            gs.density = prop(e, "density", 22.0f);
            gs.height = prop(e, "height", 0.38f);
            gs.radius = prop(e, "radius", 55.0f);
            gs.seed = 249;
            float sx = 260.0f, sz = 120.0f;
            if (const auto it = e.props.find("size"); it != e.props.end()) std::sscanf(it->second.c_str(), "%f %f", &sx, &sz);
            const glm::vec3 centre = e.position;
            const float clear = prop(e, "strip_clear", 7.5f);
            m_grass = std::make_unique<khy::GrassField>(*m_app, gs, [centre, sx, sz, clear](float x, float z) {
                khy::GrassGround g;
                const bool inside = std::abs(x - centre.x) < sx * 0.5f && std::abs(z - centre.z) < sz * 0.5f;
                const bool strip = std::abs(std::fmod(std::abs(x) + 10.0f, 20.0f) - 10.0f) < clear && z < 9.0f;
                g.cover = inside && !strip ? 1.0f : 0.0f;
                return g;
            });
        }
    }
    m_ground = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
    m_ground->upload(v, idx);
}

void ClimbRaceModule::clearMountain() {
    khy::RigidWorld& w = m_rigid->world();
    for (auto& lane : m_lanes) {
        for (khy::RigidWorld::BodyId b : lane->bodies) w.remove(b);
        for (Loose& l : lane->loose) w.remove(l.body);
        // Frames still in flight draw its meshes: they go once those are done.
        m_app->retire(std::move(lane));
    }
    m_lanes.clear();
}

void ClimbRaceModule::loadMountainList() {
    const char* base = khy::runtimeBasePath();
    const std::filesystem::path folder = std::filesystem::path(base ? base : "") / "mountains";
    std::vector<std::string> problems;
    m_mountains = loadMountains(folder, problems);
    // A mountain file with a mistake in it still loads; say what's wrong.
    for (const std::string& p : problems) khy::log::get(name())->warn("mountains: {}", p);
    khy::log::get(name())->info("{} mountains in {}", m_mountains.size(), folder.generic_string());
}

void ClimbRaceModule::useMountain(const Mountain& m) {
    m_mountain = m;
    if (!m.mood.empty() && m.mood != m_builtMood) {
        m_builtMood = m.mood;
        m_app->setMood(m.mood);
    }
}

void ClimbRaceModule::buildMountain(int lanes) {
    clearMountain();
    const khy::ClimbWallDesc& desc = m_mountain.desc;
    const uint32_t seed = desc.seed;
    khy::RigidWorld& w = m_rigid->world();
    const khy::ClimbWall generated = khy::ClimbWall::generate(desc);
    m_builtKey = keyOf(m_mountain);
    khy::log::get(name())->info("mountain {} (seed {}): {} m, {} holds per face, {} ledges, {} faces", m_mountain.name, seed,
                                generated.summitY(), generated.holds().size(), generated.ledges().size(), std::max(lanes, 1));
    lanes = std::max(lanes, 1);
    const glm::vec3 flags[6] = { { 0.2f, 0.6f, 1.0f }, { 1.0f, 0.5f, 0.1f }, { 0.4f, 0.85f, 0.3f }, { 0.8f, 0.4f, 1.0f }, { 1.0f, 0.85f, 0.2f }, { 1.0f, 0.4f, 0.55f } };
    for (int li = 0; li < lanes; ++li) {
        auto lane = std::make_unique<Lane>();
        lane->wall = std::make_unique<khy::ClimbWall>(generated);
        // Side by side, 20 m apart, centred on x = 0 (two faces: -10 and 10).
        lane->offset = glm::vec3((static_cast<float>(li) - static_cast<float>(lanes - 1) * 0.5f) * 2.0f * kLaneX, 0.0f, 0.0f);
        const khy::ClimbWall& wall = *lane->wall;
        khy::ClimbMesh rock = wall.buildMesh();

        // The rock (with every fixed hold on it) as one static mesh.
        khy::RigidWorld::BodyDesc body;
        body.shape = khy::RigidWorld::Shape::Mesh;
        body.motion = khy::RigidWorld::Motion::Static;
        body.points = rock.positions;
        body.indices = rock.indices;
        body.position = lane->offset;
        body.friction = 0.9f;
        lane->bodies.push_back(w.add(body));

        std::vector<khy::Vertex> v;
        std::vector<uint32_t> idx;
        appendMesh(rock, v, idx);
        // Ledges: boxes in the rock, to stand and rest on.
        for (const khy::ClimbLedge& l : wall.ledges()) {
            appendBox(l.center, l.halfExtents, { 0.5f, 0.46f, 0.4f }, v, idx);
            khy::RigidWorld::BodyDesc b;
            b.motion = khy::RigidWorld::Motion::Static;
            b.halfExtents = l.halfExtents;
            b.position = l.center + lane->offset;
            lane->bodies.push_back(w.add(b));
        }
        // The start line and the summit flag.
        const float x0 = wall.holds()[static_cast<size_t>(wall.line().front())].position.x;
        appendBox({ 0.0f, 0.01f, wall.surfaceZ(0.0f, 0.5f) + kStartOut }, { 6.0f, 0.02f, 0.08f }, { 0.95f, 0.95f, 0.9f }, v, idx);
        const glm::vec3 top(x0 * 0.3f, wall.summitY(), wall.summitZ() - 2.0f);
        appendBox(top + glm::vec3(0.0f, 1.5f, 0.0f), { 0.05f, 1.5f, 0.05f }, { 0.8f, 0.8f, 0.8f }, v, idx);
        appendBox(top + glm::vec3(0.45f, 2.7f, 0.0f), { 0.45f, 0.28f, 0.02f }, flags[li % 6], v, idx);
        // Bunting across the start, between two poles: each "bunting" entity of the meadow level (G249).
        for (const khy::LevelEntity& e : m_meadow.entities) {
            if (e.classname != "bunting") continue;
            auto num = [&e](const char* key, float fallback) {
                const auto it = e.props.find(key);
                return it == e.props.end() || it->second.empty() ? fallback : std::strtof(it->second.c_str(), nullptr);
            };
            const float sz = wall.surfaceZ(0.0f, 0.5f) + kStartOut + num("ahead", 1.2f), hw = num("half_width", 7.0f);
            appendBunting({ e.position.x - hw, num("height", 4.2f), sz }, { e.position.x + hw, num("height", 4.2f), sz }, num("sag", 0.9f), v, idx);
        }
        // To the next face: a dark gully at the back, so there's no sky
        // between them (the faces' own sides are rock).
        const float gully = (wall.summitY() + 1.0f) * 0.5f; // up to just over the summit
        if (li + 1 < lanes) appendBox({ kLaneX, gully, -15.0f }, { kLaneX - 7.4f, gully, 3.5f }, { 0.22f, 0.2f, 0.19f }, v, idx);
        lane->mesh = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
        lane->mesh->upload(v, idx);

        // Loose holds: their own bodies, kinematic until they break.
        for (size_t h = 0; h < wall.holds().size(); ++h) {
            const khy::ClimbHold& hold = wall.holds()[h];
            if (!hold.loose) continue;
            khy::ClimbMesh m;
            khy::ClimbWall::appendHold(hold, seed, hold.position, m);
            if (m.positions.size() < 4) continue;
            Loose l;
            l.hold = static_cast<int>(h);
            khy::RigidWorld::BodyDesc b;
            b.shape = khy::RigidWorld::Shape::ConvexHull;
            b.motion = khy::RigidWorld::Motion::Kinematic;
            b.points = m.positions;
            b.position = hold.position + lane->offset;
            b.density = 2600.0f;
            b.restitution = 0.25f;
            l.body = w.add(b);
            std::vector<khy::Vertex> hv;
            std::vector<uint32_t> hi;
            appendMesh(m, hv, hi);
            l.mesh = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
            l.mesh->upload(hv, hi);
            lane->loose.push_back(std::move(l));
        }
        m_lanes.push_back(std::move(lane));
    }
    // New walls: every climber holds on to the old one, so they start again.
    for (size_t i = 0; i < m_racers.size(); ++i) {
        Racer& r = m_racers[i];
        r.lane = r.ghost ? 0 : std::min(static_cast<int>(i), lanes - 1); // the ghost climbs through player 1
        r.climber = makeClimber(r.lane);
        makeBrain(r);
    }
}

void ClimbRaceModule::resetRace() {
    ++m_round;
    if (!netClient()) m_mode = chosenMode(); // online, the host's (applySetup)
    m_phase = Phase::Countdown;
    m_countdown = 3.0f;
    m_winner.clear();
    m_opened.clear();
    // Loose holds back on the rock.
    khy::RigidWorld& w = m_rigid->world();
    for (auto& lane : m_lanes)
        for (Loose& l : lane->loose) {
            if (!l.fallen) continue;
            w.setMotion(l.body, khy::RigidWorld::Motion::Kinematic);
            w.setTransform(l.body, lane->wall->holds()[static_cast<size_t>(l.hold)].position + lane->offset, glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
            w.setVelocity(l.body, glm::vec3(0.0f));
            w.setAngularVelocity(l.body, glm::vec3(0.0f));
            l.fallen = false;
        }
    for (Racer& r : m_racers) {
        const khy::ClimbWall& wall = *m_lanes[static_cast<size_t>(r.lane)]->wall;
        // At the start line, in front of the first hold of the line.
        const float x = wall.holds()[static_cast<size_t>(wall.line().front())].position.x;
        const glm::vec3 feet(x, 0.05f, wall.surfaceZ(x, 0.5f) + kStartOut);
        r.climber = makeClimber(r.lane);
        makeBrain(r);
        r.loco->teleport(toWorld(r, feet));
        r.loco->setFacing(glm::vec3(0, 0, -1));
        r.rig.yaw = 0.0f;
        r.rig.pitch = 8.0f;
        r.time = 0.0f;
        r.finished = false;
        r.regrab = 0.0f;
        r.falls = 0;
        r.medal = -1;
        r.newBest = false;
        r.wasClimbing = false;
    }
    startMode();
}

// The CPU climbers' brain, from their difficulty: how long they breathe
// between moves, whether they lunge, and how tired they let themselves get.
void ClimbRaceModule::makeBrain(Racer& r) {
    if (!r.bot) {
        r.brain.reset();
        return;
    }
    r.brain = std::make_unique<khy::ClimbBot>(m_lanes[static_cast<size_t>(r.lane)]->wall->line());
    khy::ClimbBot& b = *r.brain;
    switch (std::clamp(r.difficulty, 0, 3)) {
    case 0: // Easy: slow, never lunges, rests early and long
        b.pause = 1.0f;
        b.lunges = false;
        b.restBelow = 0.55f;
        b.restUntil = 0.97f;
        break;
    case 1: // Normal
        b.pause = 0.6f;
        break;
    case 2: // Hard
        b.pause = 0.42f;
        break;
    default: // Expert: quick, and pushes on tired
        b.pause = 0.26f;
        b.restBelow = 0.35f;
        b.restUntil = 0.8f;
        break;
    }
    if (m_botPause >= 0.0f) b.pause = m_botPause;
    r.pause = b.pause;
}

void ClimbRaceModule::showHowTo(bool on) {
    m_howto = on;
    m_howtoAge = 0.0f;
    // Closing it doesn't also jump: the press that closed it is used up.
    for (Racer& r : m_racers) r.jumpQueued = false;
    if (on && m_captured) {
        m_captured = false;
        m_app->window().setMouseCaptured(false);
    }
    m_hud.howto = on;
    if (m_hudPage && m_hudPage->loaded()) m_hudPage->set("howto", on);
}

void ClimbRaceModule::onInput(const khy::InputEvent& e) {
    if (e.type == khy::EventType::MouseDown && !m_captured && m_phase != Phase::Lobby && !m_app->uiCapturesMouse() &&
        e.button == khy::MouseButton::Left) {
        m_captured = true;
        m_app->window().setMouseCaptured(true);
    }
    if (e.type == khy::EventType::KeyDown && !e.repeat && e.key == khy::Key::Escape) {
        m_captured = false;
        m_app->window().setMouseCaptured(false);
    }
}

ClimbRaceModule::RacerInput ClimbRaceModule::readPlayer(Racer& r, float dt) {
    RacerInput ri;
    khy::InputMap& in = m_input->map(r.player);
    const glm::vec2 move = in.axis2("move");
    // Look: the mouse while it's captured (the keyboard player), a stick any time.
    if (r.mouse && m_captured) ri.look += in.axis2("look") * m_mouseSensitivity;
    const glm::vec2 rate = in.axis2("look.rate");
    ri.look += glm::vec2(rate.x * m_stickSpeed * dt, rate.y * m_stickSpeed * 0.7f * dt);

    ri.loco.move = r.rig.forward() * move.y + r.rig.right() * move.x;
    ri.loco.move.y = 0.0f;
    if (glm::length(ri.loco.move) > 1e-3f) ri.loco.move = glm::normalize(ri.loco.move) * std::min(1.0f, glm::length(move));
    ri.loco.fast = in.held("sprint");
    ri.loco.slow = in.held("walk");
    if (in.pressed("jump")) r.jumpQueued = true;
    ri.loco.goUp = r.jumpQueued;
    r.jumpQueued = false;

    // On the rock the stick aims (x right, y up). A trigger pulled past
    // half way is a hand reaching (once per pull); the bumpers step the
    // feet; jump held charges a lunge.
    ri.climb.aim = move;
    for (int h = 0; h < 2; ++h) {
        const bool down = in.axis(h == 0 ? "grab.left" : "grab.right") > (r.gripDown[h] ? 0.35f : 0.5f);
        ri.climb.reach[h] = down && !r.gripDown[h];
        r.gripDown[h] = down;
        ri.grab = ri.grab || down;
    }
    ri.climb.step[0] = in.pressed("foot.left");
    ri.climb.step[1] = in.pressed("foot.right");
    ri.climb.jump = in.held("jump");
    ri.climb.letGo = in.pressed("letgo");
    // Mouse players aim with the crosshair when WASD is let go.
    if (r.mouse && m_captured && glm::length(move) < 0.1f && r.crosshair >= 0) ri.climb.pick[0] = ri.climb.pick[1] = r.crosshair;
    return ri;
}

// The bot: khy::ClimbBot on the rock; on the ground it walks to the foot
// of its line and grabs; on a ledge it rests, then goes on.
ClimbRaceModule::RacerInput ClimbRaceModule::readBot(Racer& r, float dt) {
    RacerInput ri;
    khy::Climber& c = *r.climber;
    if (c.climbing()) {
        ri.climb = r.brain->think(c, dt); // feet, lunges and mantles by itself
        return ri;
    }
    const khy::RigidWorld& w = m_rigid->world();
    const glm::vec3 feet = toWall(r, w.characterPosition(r.id));
    const khy::ClimbWall& wall = c.wall();
    const bool onLedge = feet.y > 1.0f;
    if (onLedge) {
        // Rest until fresh, then grab what's above.
        r.restTimer += dt;
        if (c.staminaFraction() >= r.brain->restUntil && r.restTimer > 0.6f) ri.grab = true;
        return ri;
    }
    r.restTimer = 0.0f;
    // Walk to the foot of the line, face the rock, grab.
    const glm::vec3 first = wall.holds()[static_cast<size_t>(r.brain->route().front())].position;
    const glm::vec3 spot(first.x, 0.0f, wall.surfaceZ(first.x, 0.5f) + 0.45f);
    glm::vec3 to = spot - feet;
    to.y = 0.0f;
    if (glm::length(to) > 0.25f) {
        ri.loco.move = glm::normalize(to) * std::min(1.0f, glm::length(to));
        ri.loco.fast = glm::length(to) > 3.0f;
    } else {
        r.loco->setFacing(glm::vec3(0, 0, -1));
        ri.grab = true;
    }
    return ri;
}

int ClimbRaceModule::crosshairHold(const Racer& r, const khy::Camera& cam, bool& outOfReach) const {
    outOfReach = false;
    const khy::ClimbWall& wall = *m_lanes[static_cast<size_t>(r.lane)]->wall;
    const glm::vec3 origin = toWall(r, cam.position);
    const glm::vec3 dir = glm::normalize(cam.target - cam.position);
    int best = -1;
    float bestD = 0.3f;
    for (size_t i = 0; i < wall.holds().size(); ++i) {
        if (r.climber->holdGone(static_cast<int>(i))) continue;
        const glm::vec3 p = wall.holds()[i].position - origin;
        const float along = glm::dot(p, dir);
        if (along < 0.5f || along > 14.0f) continue;
        const float off = glm::length(p - dir * along) / (1.0f + along * 0.04f);
        if (off < bestD) {
            bestD = off;
            best = static_cast<int>(i);
        }
    }
    if (best >= 0 && r.climber->climbing()) {
        const khy::Climber& c = *r.climber;
        outOfReach = true;
        for (int h = 0; h < 2; ++h) {
            const int other = c.handHold(1 - h);
            if (other >= 0 && best != other &&
                khy::ClimbWall::reachDistance(wall.holds()[static_cast<size_t>(best)].position, wall.holds()[static_cast<size_t>(other)].position) <=
                    c.reachNow(h))
                outOfReach = false;
        }
    }
    return best;
}

void ClimbRaceModule::dropLoose(Lane& lane, int hold, const glm::vec3& push) {
    for (Loose& l : lane.loose) {
        if (l.hold != hold || l.fallen) continue;
        khy::RigidWorld& w = m_rigid->world();
        w.setMotion(l.body, khy::RigidWorld::Motion::Dynamic);
        w.setVelocity(l.body, push + glm::vec3(0.0f, 0.5f, 0.0f));
        w.setAngularVelocity(l.body, glm::vec3(4.0f, 1.5f, -2.5f));
        l.fallen = true;
        khy::log::get(name())->info("a loose hold came off at {:.1f} m", lane.wall->holds()[static_cast<size_t>(hold)].position.y);
    }
}

void ClimbRaceModule::updateRacer(Racer& r, float dt) {
    khy::RigidWorld& w = m_rigid->world();
    khy::Climber& c = *r.climber;
    RacerInput ri = r.bot ? readBot(r, dt) : readPlayer(r, dt);
    if (!r.bot) r.rig.addLook(ri.look.x, ri.look.y);
    r.idleLook = glm::length(ri.look) > 0.05f ? 0.0f : r.idleLook + dt;
    const bool racing = m_phase == Phase::Racing && !isDone(r);
    if (!racing) {
        ri = RacerInput{};
        ri.look = glm::vec2(0.0f);
    }
    if (r.out) ri.climb.letGo = true; // Elimination: off the rock, and watch
    r.regrab = std::max(0.0f, r.regrab - dt);

    if (c.climbing()) {
        // (Jump with both hands on one edge is over it: khy::Climber.)
        c.update(ri.climb, dt);
        if (c.grabbed()) sound(toWorld(r, c.hips() + glm::vec3(0.0f, 0.9f, 0.0f)), khy::AudioMaterialTable::Stone, 0.18f);
        if (c.brokeHold() >= 0) {
            sound(toWorld(r, c.wall().holds()[static_cast<size_t>(c.brokeHold())].position), khy::AudioMaterialTable::Stone, 0.8f);
            dropLoose(*m_lanes[static_cast<size_t>(r.lane)], c.brokeHold(), c.facing() * -1.5f);
            netLoose(r.lane, c.brokeHold(), c.facing() * -1.5f);
        }
        switch (c.state()) {
        case khy::Climber::State::Climbing:
        case khy::Climber::State::Mantle:
            w.moveCharacter(r.id, toWorld(r, c.feet()));
            break;
        case khy::Climber::State::Fell: {
            // Off the rock: Locomotion has the body again, falling.
            const glm::vec3 feet = toWorld(r, c.feet());
            r.loco->teleport(feet);
            r.loco->setFacing(c.facing());
            w.setCharacterVelocity(r.id, -c.facing() * 1.2f + glm::vec3(0.0f, -0.5f, 0.0f));
            r.regrab = kFallRegrab;
            r.fallStartY = feet.y;
            ++r.falls;
            sound(feet + glm::vec3(0.0f, 1.0f, 0.0f), khy::AudioMaterialTable::Dirt, 0.5f);
            khy::log::get(name())->info("{} fell from {:.1f} m", r.name, feet.y);
            break;
        }
        case khy::Climber::State::Topped:
            r.loco->teleport(toWorld(r, c.mantleFeet()));
            r.loco->setFacing(c.facing());
            if (c.mantleLedge() < 0 && !r.finished) {
                r.finished = true;
                if (m_winner.empty()) m_winner = r.name;
                khy::log::get(name())->info("{} topped out in {:.2f} s", r.name, r.time);
                if (r.seat >= 0) tone(static_cast<int>(khy::Earcon::ToggleOn), 0.8f);
                netFinished(r);
                recordFinish(r);
            }
            break;
        case khy::Climber::State::Off: break;
        }
    } else {
        r.loco->update(ri.loco, dt);
        const glm::vec3 feet = w.characterPosition(r.id);
        // Standing (ground or a ledge): the arms come back.
        if (r.loco->state() == khy::Locomotion::State::Ground) c.recover(kRestRate, dt);
        if (racing && ri.grab && r.regrab <= 0.0f) {
            const khy::Locomotion::State ls = r.loco->state();
            if (ls == khy::Locomotion::State::Ground || ls == khy::Locomotion::State::Air || ls == khy::Locomotion::State::Hang) {
                if (c.start(toWall(r, feet))) {
                    w.setCharacterKinematic(r.id, true);
                    r.restTimer = 0.0f;
                }
            }
        }
        if (feet.y < -10.0f) resetRace(); // off the world: shouldn't happen
    }
    if (racing) r.time += dt;
}

void ClimbRaceModule::updateCamera(Racer& r, float dt, khy::Camera& out) {
    khy::RigidWorld& w = m_rigid->world();
    const bool climbing = r.climber->climbing();
    // On the rock the camera settles behind you, looking a little up the
    // face (where the next holds are), unless you're looking around.
    if (climbing && r.idleLook > 0.8f) {
        const float target = yawOf(r.climber->facing());
        const float diff = khy::Locomotion::angleBetween(r.rig.yaw, target);
        r.rig.yaw += diff * (1.0f - std::exp(-2.0f * dt));
        r.rig.pitch += (12.0f - r.rig.pitch) * (1.0f - std::exp(-2.0f * dt));
    }
    r.rig.settings.armLength += ((climbing ? m_climbCamera : 4.0f) - r.rig.settings.armLength) * (1.0f - std::exp(-3.0f * dt));
    r.rig.settings.shoulderOffset = climbing ? 0.0f : 0.45f;
    const glm::vec3 feet = w.characterDrawPosition(r.id, m_app->fixedAlpha()); // with the body, not a step behind or ahead of it
    r.rig.update(dt, feet, [&w](const glm::vec3& from, const glm::vec3& dir, float maxDist) {
        const auto hit = w.raycast(from, dir, maxDist);
        return hit.hit ? hit.distance : maxDist;
    }, out);
    // The camera never moves on its own (Kees 2026-11-25): what is between it and you is cut away round you.
    m_app->lighting().cutouts[static_cast<size_t>(std::clamp(r.player, 0, static_cast<int>(m_app->lighting().cutouts.size()) - 1))] = r.rig.cutout();
}

void ClimbRaceModule::update(const khy::UpdateContext& ctx) {
    const float dt = ctx.dt;
    khy::InputMap& p1 = m_input->map(0);
    if (p1.pressed("panels")) m_app->setPanelsVisible(!m_app->panelsVisible());
    updateNet(dt);
    if (m_grass) m_grass->update(m_app->camera().position, dt);
    if (m_phase == Phase::Lobby) {
        updateLobby(dt);
        updateHud(dt);
        return;
    }
    // Any player: race again, the next mountain, the menu, or how to play.
    bool again = false, fresh = false, menu = false, help = false, start = false;
    for (int p = 0; p < m_input->players(); ++p) {
        khy::InputMap& in = m_input->map(p);
        again = again || in.pressed("race.again");
        fresh = fresh || in.pressed("race.new");
        menu = menu || in.pressed("menu");
        help = help || in.pressed("help");
        start = start || in.pressed("jump");
    }
    // How to play: help opens it; jump (or help again) closes it. The race
    // stands still meanwhile, and the climbers breathe.
    if (m_howto) {
        m_howtoAge += dt;
        if (m_howtoAge > 0.3f && (help || start)) showHowTo(false);
        again = fresh = menu = false;
    } else if (help) {
        showHowTo(true);
    }
    if (menu && m_lobby) {
        backToLobby();
        updateHud(dt);
        return;
    }
    if (netClient()) fresh = again = false; // online, the host starts each race
    if (fresh || again) {
        // Someone joined during the race: they're in this one.
        if (m_rosterChanged) {
            m_rosterChanged = false;
            startFromLobby();
            if (fresh) {
                nextMountain();
                buildMountain(faces());
                resetRace();
            }
        } else {
            if (fresh) {
                nextMountain();
                buildMountain(faces());
            }
            resetRace();
        }
    }

    // Online the race can't wait for one screen's how-to page: only the
    // other machines' "ready" holds it (m_netHold).
    const bool stopped = m_howto && !(m_net && m_net->connected());
    if (m_phase == Phase::Countdown && !stopped) {
        const int before = static_cast<int>(std::ceil(m_countdown));
        if (!m_netHold) m_countdown -= dt; // online: until every machine is at the line
        if (static_cast<int>(std::ceil(m_countdown)) != before && m_countdown > 0.0f) tone(static_cast<int>(khy::Earcon::Tick));
        if (m_countdown <= 0.0f) {
            m_phase = Phase::Racing;
            tone(static_cast<int>(khy::Earcon::Activate), 0.8f);
        }
    }
    // The crosshair's hold for mouse aiming (last frame's camera).
    for (Racer& r : m_racers) r.crosshair = r.mouse && m_captured ? crosshairHold(r, cameraOf(r), r.crosshairOut) : -1;
    if (!stopped) {
        for (Racer& r : m_racers)
            if (!r.remote) updateRacer(r, dt);
        recordRuns();
        updateGhosts(dt);
        updateMode(dt);
    }
    if (m_phase == Phase::Racing && !stopped) {
        // Every player at the top (or everyone, in a race of bots): results.
        bool playersDone = true, allDone = true, anyPlayer = false;
        for (const Racer& r : m_racers) {
            allDone = allDone && isDone(r);
            if (r.seat >= 0 && !r.bot) {
                anyPlayer = true;
                playersDone = playersDone && isDone(r);
            }
        }
        // Elimination goes on until one is left (updateMode), players out or not.
        if (allDone || (anyPlayer && playersDone && m_mode != Mode::Elimination)) m_phase = Phase::Finished;
    }

    for (Racer& r : m_racers) animateBody(r, dt);
    sendNet();
    // Cameras: player 1 is the engine's camera; split screen adds the others'.
    std::vector<Racer*> views;
    for (Racer& r : m_racers)
        if (r.seat >= 0) views.push_back(&r);
    std::sort(views.begin(), views.end(), [](const Racer* a, const Racer* b) { return a->player < b->player; });
    std::vector<khy::Application::View>& appViews = m_app->views();
    appViews.clear();
    if (views.empty()) {
        updateCamera(m_racers[0], dt, m_app->camera());
    } else {
        const std::vector<khy::ViewRect> rects = khy::splitScreen(static_cast<int>(views.size()), true);
        for (size_t i = 0; i < views.size(); ++i) {
            khy::Camera& cam = cameraOf(*views[i]);
            if (&cam != &m_app->camera()) {
                cam.fovDegrees = m_app->camera().fovDegrees;
                cam.nearPlane = m_app->camera().nearPlane;
                cam.farPlane = m_app->camera().farPlane;
            }
            updateCamera(*views[i], dt, cam);
            if (views.size() > 1) appViews.push_back({ cam, rects[i] });
        }
        // Three players: the empty quarter watches the whole mountain,
        // rising with the leader.
        if (views.size() == 3) {
            float leader = 0.0f;
            for (const Racer& r : m_racers) leader = std::max(leader, m_rigid->world().characterPosition(r.id).y);
            const float span = 2.0f * kLaneX * static_cast<float>(m_lanes.size());
            khy::Camera& wide = m_overview;
            wide.fovDegrees = m_app->camera().fovDegrees;
            wide.nearPlane = 0.5f;
            wide.farPlane = m_app->camera().farPlane;
            const float lift = std::max(8.0f, leader * 0.8f + 6.0f);
            wide.position = glm::vec3(0.0f, lift + 4.0f, std::max(32.0f, span * 0.4f + 8.0f));
            wide.target = glm::vec3(0.0f, lift, 0.0f);
            appViews.push_back({ wide, khy::splitScreen(4, true)[3] });
        }
    }
    updateHud(dt);
    updateRockfall(dt);

    m_clock += dt;
    if (m_quitAfter > 0.0f) {
        if (m_clock >= m_reportAt) {
            m_reportAt += 5.0f;
            for (const Racer& r : m_racers)
                khy::log::get(name())->info("t {:.0f} s: {} at {:.1f} m, stamina {:.0f}%, {}", m_clock, r.name,
                                            m_rigid->world().characterPosition(r.id).y, r.climber->staminaFraction() * 100.0f,
                                            r.finished ? "finished" : bodyInput(r).climbing ? "climbing" : "on foot");
        }
        if (m_clock >= m_quitAfter) {
            for (const Racer& r : m_racers)
                if (r.gripError.samples > 0)
                    khy::log::get(name())->info("{}: hands on their holds within {:.1f} cm on average, {:.1f} cm at worst ({} samples)", r.name,
                                                r.gripError.sum / static_cast<float>(r.gripError.samples) * 100.0f, r.gripError.worst * 100.0f,
                                                r.gripError.samples);
            m_app->window().requestClose();
            m_quitAfter = -1.0f;
        }
    }
}

void ClimbRaceModule::sound(const glm::vec3& at, uint32_t material, float intensity) {
    if (m_audio) m_audio->playImpact(at, material, std::clamp(intensity, 0.0f, 1.0f));
}

void ClimbRaceModule::tone(int earcon, float gain) {
    if (m_audio) m_audio->playEarcon(static_cast<khy::Earcon>(earcon), gain);
}

void ClimbRaceModule::updateRockfall(float dt) {
    if (m_rockfall < 0.0f) return;
    const float before = m_rockfall;
    m_rockfall += dt;
    Lane& lane = *m_lanes[0];
    if (before < 2.0f && m_rockfall >= 2.0f)
        for (const Loose& l : lane.loose) dropLoose(lane, l.hold, glm::vec3(0.0f, 0.0f, 1.2f));
    if (before < 14.0f && m_rockfall >= 14.0f) {
        // Where they ended up: on the ground, on a ledge, or (a bug) under the world.
        const khy::RigidWorld& w = m_rigid->world();
        int ground = 0, ledge = 0, lost = 0, moving = 0;
        for (const Loose& l : lane.loose) {
            const glm::vec3 p = w.position(l.body);
            if (glm::length(w.velocity(l.body)) > 0.2f) ++moving;
            if (p.y < -0.5f) ++lost;
            else if (p.y < 0.6f) ++ground;
            else ++ledge;
        }
        khy::log::get(name())->info("rockfall: {} loose holds came down: {} on the ground, {} on ledges or the rock, {} still moving, {} under the world",
                                    lane.loose.size(), ground, ledge, moving, lost);
    }
}

void ClimbRaceModule::render(const khy::RenderContext& ctx) {
    m_ground->draw(ctx, glm::mat4(1.0f), 0.0f, 0.9f);
    if (m_grass) m_grass->render(ctx);
    khy::RigidWorld& w = m_rigid->world();
    for (const auto& lane : m_lanes) {
        lane->mesh->draw(ctx, glm::translate(glm::mat4(1.0f), lane->offset), 0.0f, 0.85f);
        for (const Loose& l : lane->loose) l.mesh->draw(ctx, w.transform(l.body), 0.0f, 0.8f);
    }
    for (const Rock& rock : m_rocks) m_rockMesh->draw(ctx, w.transform(rock.body), 0.0f, 0.85f);
    // Where each hand would go: cyan left, magenta right; gold where a
    // lunge would be caught (while it charges, bigger with the charge, and
    // in the air); red = the crosshair's hold is out of reach. The feet's
    // footholds: small flat marks in the same colours.
    for (const Racer& r : m_racers) {
        if (r.seat < 0) continue; // players' markers only
        const khy::Climber& c = *r.climber;
        if (!c.climbing()) continue;
        const khy::ClimbWall& wall = c.wall();
        const bool lunge = c.charging() || c.flying();
        for (int h = 0; h < 2; ++h) {
            const int t = c.aimTarget(h);
            if (t < 0) continue;
            const glm::vec3 p = toWorld(r, wall.holds()[static_cast<size_t>(t)].position + wall.holds()[static_cast<size_t>(t)].normal * 0.06f);
            const float s = lunge ? 0.07f + 0.08f * (c.flying() ? 1.0f : c.charge()) : 0.07f;
            const glm::vec3 side(h == 0 ? -0.05f : 0.05f, 0.0f, 0.0f);
            m_markers[lunge ? 3 : h]->draw(ctx, glm::scale(glm::translate(glm::mat4(1.0f), p + side), glm::vec3(s)), 0.0f, 0.3f);
        }
        for (int f = 0; f < 2; ++f) {
            const int t = c.footTarget(f);
            if (t < 0 || t == c.footHold(f)) continue;
            const khy::ClimbHold& hold = wall.holds()[static_cast<size_t>(t)];
            const glm::vec3 p = toWorld(r, hold.position + hold.normal * 0.04f);
            m_markers[f]->draw(ctx, glm::scale(glm::translate(glm::mat4(1.0f), p), glm::vec3(0.05f, 0.02f, 0.05f)), 0.0f, 0.3f);
        }
        if (r.crosshair >= 0 && r.crosshairOut) {
            const khy::ClimbHold& hold = wall.holds()[static_cast<size_t>(r.crosshair)];
            m_markers[2]->draw(ctx, glm::scale(glm::translate(glm::mat4(1.0f), toWorld(r, hold.position + hold.normal * 0.06f)), glm::vec3(0.06f)), 0.0f,
                               0.3f);
        }
    }
    if (!m_charModel)
        for (const Racer& r : m_racers) {
            const glm::vec3 feet = w.characterDrawPosition(r.id, m_app->fixedAlpha());
            const float yaw = bodyInput(r).yaw;
            m_capsule->draw(ctx, glm::rotate(glm::translate(glm::mat4(1.0f), feet), glm::radians(-yaw), glm::vec3(0, 1, 0)), 0.0f, 0.6f);
        }
}

void ClimbRaceModule::renderShadow(const khy::ShadowRenderContext& ctx) {
    khy::RigidWorld& w = m_rigid->world();
    for (const auto& lane : m_lanes) {
        lane->mesh->drawShadow(ctx, glm::translate(glm::mat4(1.0f), lane->offset));
        for (const Loose& l : lane->loose) l.mesh->drawShadow(ctx, w.transform(l.body));
    }
    for (const Rock& rock : m_rocks) m_rockMesh->drawShadow(ctx, w.transform(rock.body));
    if (!m_charModel)
        for (const Racer& r : m_racers) {
            const float yaw = bodyInput(r).yaw;
            m_capsule->drawShadow(ctx, glm::rotate(glm::translate(glm::mat4(1.0f), w.characterDrawPosition(r.id, m_app->fixedAlpha())), glm::radians(-yaw),
                                                   glm::vec3(0, 1, 0)));
        }
}

} // namespace climb_race
