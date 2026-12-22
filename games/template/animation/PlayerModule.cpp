#include "PlayerModule.h"

#include "khy/Parse.h"
#include "khy/SpawnGuard.h"
#include "khy/Mesh.h"
#include "khy/CameraCutout.h"
#include "khy/Equipment.h"
#include "khy/ScriptBodySpawn.h"

#include "PlayerBody.h"
#include "khy/modules/DebugDrawModule.h"

#include "khy/LowGap.h"
#include "khy/LiveWatch.h"
#include "khy/AnimRig.h"
#include "khy/Application.h"
#include "khy/CameraCutout.h"
#include "khy/Footsteps.h"
#include "khy/GameManifest.h"
#include "khy/Isolation.h"
#include "khy/modules/AudioModule.h"
#include "khy/Log.h"
#include "khy/ModelShape.h"
#include "khy/ScriptBreakables.h"
#include "khy/SphereImpostors.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/InteractionModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"
#include "khy/modules/UiModule.h"
#include "khy/Interactions.h"
#include "khy/UiPages.h"
#include "khy/ui/Element.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include "khy/LuaAux.h"
#include "khy/LuaCharge.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <functional>
#include <cstdlib>
#include <cmath>
#include <optional>
#include <string>
#include <typeindex>
#include <variant>

namespace starter {

namespace {
// Task 122i: speeds on stairs (m/s): a walk takes one 0.4 m tread a step at about two steps a
// second, a run two treads (StairGait::Settings::cadence), a sprint a little faster still.
// Down, slower: one tread a step at every pace (a person running down stairs does not skip treads).
constexpr float kStairWalk = 1.2f, kStairRun = 1.9f, kStairSprint = 2.4f;
constexpr float kStairWalkDown = 1.1f, kStairRunDown = 1.3f, kStairSprintDown = 1.8f;
// Task 158-6: the first grab point the editor gave this model (interactions.json) sets where the
// hand holds it and how thick the handle is, when the script did not say (player.hold without grip).
// Task 202b: `frame` gets the grab point itself (model space, +Y toward the working end), so a
// sword lying or standing on its point in its file is held where the editor put the hand.
bool gripFromInteractions(khy::Application* app, khy::ModelModule::ModelId model, float& grip, float& radius,
                          std::optional<glm::mat4>* frame = nullptr) {
    auto* scripts = app ? app->getModule<khy::ScriptModule>() : nullptr;
    auto* models = app ? app->getModule<khy::ModelModule>() : nullptr;
    const khy::ModelData* d = models ? models->model(model) : nullptr;
    const khy::interact::Entry* e = scripts && d ? scripts->interactionsOfModel(model) : nullptr;
    const khy::interact::Shape* g = e ? e->firstOf(khy::interact::ShapeKind::Grab) : nullptr;
    const float height = d ? d->boundsMax.y - d->boundsMin.y : 0.0f;
    if (!g || height <= 1e-4f) return false;
    grip = std::clamp((g->position.y - d->boundsMin.y) / height, 0.0f, 1.0f);
    if (g->halfSize.x > 0.0f) radius = g->halfSize.x + g->fingerRoom; // Finger room: a looser hand (the editor's grab point)
    if (frame) *frame = g->local();
    return true;
}

// D-51: a two-handed tool's grips in the game's interactions.json, by name (each may be missing).
struct ToolGrips {
    const khy::interact::Shape* top = nullptr;
    const khy::interact::Shape* bottom = nullptr;
    const khy::interact::Shape* face = nullptr;
};
ToolGrips toolGrips(khy::Application* app, khy::ModelModule::ModelId model) {
    auto* scripts = app ? app->getModule<khy::ScriptModule>() : nullptr;
    const khy::interact::Entry* e = scripts ? scripts->interactionsOfModel(model) : nullptr;
    ToolGrips out;
    if (!e) return out;
    auto named = [&](const char* n, khy::interact::ShapeKind kind) -> const khy::interact::Shape* {
        const int i = e->find(n);
        return i >= 0 && e->shapes[static_cast<size_t>(i)].kind == kind ? &e->shapes[static_cast<size_t>(i)] : nullptr;
    };
    out.top = named("top", khy::interact::ShapeKind::Grab);
    out.bottom = named("bottom", khy::interact::ShapeKind::Grab);
    out.face = named("face", khy::interact::ShapeKind::Use);
    if (!out.top || !out.bottom) { // not named: the first two grips the editor gave it (Add grip), the top hand first
        const khy::interact::Shape* grabs[2] = { nullptr, nullptr };
        int n = 0;
        for (const khy::interact::Shape& sh : e->shapes)
            if (sh.kind == khy::interact::ShapeKind::Grab && n < 2) grabs[n++] = &sh;
        if (n == 2) {
            out.top = grabs[0];
            out.bottom = grabs[1];
        }
    }
    return out;
}

// One box as 24 vertices (flat-shaded faces), for the player's body.
void appendBox(const glm::vec3& center, const glm::vec3& half, const glm::vec3& color, std::vector<khy::Vertex>& v, std::vector<uint32_t>& idx) {
    const glm::vec3 normals[6] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    for (const glm::vec3& n : normals) {
        const glm::vec3 u = std::abs(n.y) > 0.5f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
        const glm::vec3 w = glm::cross(n, u);
        const uint32_t base = static_cast<uint32_t>(v.size());
        for (glm::vec2 k : { glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(1, 1), glm::vec2(-1, 1) })
            v.push_back({ center + (n + u * k.x + w * k.y) * half, color, n, glm::vec2(0.0f) });
        // Counter-clockwise seen from outside.
        if (glm::dot(glm::cross(u, w), n) >= 0.0f) idx.insert(idx.end(), { base, base + 1, base + 2, base, base + 2, base + 3 });
        else idx.insert(idx.end(), { base, base + 2, base + 1, base, base + 3, base + 2 });
    }
}

// The grip hold() gives a model: at `grip` of its length (0 bottom .. 1 top), where the handle is at
// that height, from the model's own vertices (khy/ModelShape.h): a torch's box middle can be off its
// stick (task 133h, a flame beside the torch), and a piece lying on its side in its file is held by
// its long side, head up (task 133j: TorchStick_01 showed nothing in the hand).
glm::mat4 gripOf(const khy::ModelData& d, float grip) { return khy::modelHeldShape(d, grip).grip; }

// Kreative Destruction D-43: the way a hammer head's striking face looks (model space, across
// the handle): the head is longest that way. The vertices of the top sixth along the handle,
// spread along the grip frame's x and z: the longer spread is the head's axis.
// D-43/D-46: a two-handed tool's head: the way its striking face looks and how far its middle is from
// the grip along the handle. The head is the wider end (a sledgehammer's block, not the handle's knob);
// across the handle its longer side runs face to face.
struct HeadInfo {
    glm::vec3 face;
    float length;
};
HeadInfo headOf(const khy::ModelData& d, const glm::mat4& grip) {
    const glm::vec3 o(grip[3]);
    const glm::vec3 y = glm::normalize(glm::vec3(grip[1])), x = glm::normalize(glm::vec3(grip[0])), z = glm::normalize(glm::vec3(grip[2]));
    float lo = 1e9f, hi = -1e9f;
    for (const khy::ModelMesh& m : d.meshes)
        for (const khy::ModelVertex& v : m.vertices) {
            const float h = glm::dot(v.position - o, y);
            lo = std::min(lo, h);
            hi = std::max(hi, h);
        }
    if (hi <= lo) return { z, 0.7f };
    const float slice = (hi - lo) / 6.0f;
    struct Spread { float xl = 1e9f, xh = -1e9f, zl = 1e9f, zh = -1e9f, hl = 1e9f, hh = -1e9f; };
    auto spreadAt = [&](bool top) {
        Spread s;
        for (const khy::ModelMesh& m : d.meshes)
            for (const khy::ModelVertex& v : m.vertices) {
                const glm::vec3 p = v.position - o;
                const float h = glm::dot(p, y);
                if (top ? h < hi - slice : h > lo + slice) continue;
                s.xl = std::min(s.xl, glm::dot(p, x));
                s.xh = std::max(s.xh, glm::dot(p, x));
                s.zl = std::min(s.zl, glm::dot(p, z));
                s.zh = std::max(s.zh, glm::dot(p, z));
                s.hl = std::min(s.hl, h);
                s.hh = std::max(s.hh, h);
            }
        return s;
    };
    const Spread top = spreadAt(true), bottom = spreadAt(false);
    auto area = [](const Spread& s) { return s.xh < s.xl ? 0.0f : (s.xh - s.xl) * (s.zh - s.zl); };
    // The grip frame's y runs grip -> head when the head is at the top; it is the bigger end.
    const Spread& head = area(top) >= area(bottom) ? top : bottom;
    if (head.xh < head.xl) return { z, std::max(0.2f, hi) };
    // The middle of the head: its widest band (the block), not the whole slice down the handle.
    float bandLo = 1e9f, bandHi = -1e9f;
    const bool alongX = (head.xh - head.xl) > (head.zh - head.zl);
    const float wide = alongX ? (head.xh - head.xl) : (head.zh - head.zl);
    for (const khy::ModelMesh& m : d.meshes)
        for (const khy::ModelVertex& v : m.vertices) {
            const glm::vec3 p = v.position - o;
            const float h = glm::dot(p, y);
            if (h < head.hl || h > head.hh) continue;
            const float across = std::fabs(glm::dot(p, alongX ? x : z) - (alongX ? (head.xh + head.xl) : (head.zh + head.zl)) * 0.5f);
            if (across < wide * 0.35f) continue; // only the block's ends, past the handle
            bandLo = std::min(bandLo, h);
            bandHi = std::max(bandHi, h);
        }
    const float mid = bandHi >= bandLo ? (bandLo + bandHi) * 0.5f : (head.hl + head.hh) * 0.5f;
    return { alongX ? x : z, std::max(0.2f, std::fabs(mid)) };
}
} // namespace

// A character drawn instead of the mannequin, copying its pose (skin()).
struct PlayerModule::Steps {
    khy::CharacterFootsteps feet; // a step of the ground's own sound each time a foot comes down (task 122)
    bool bound = false;
};

struct PlayerModule::Skin {
    khy::ModelModule::ModelId model = 0;
    khy::ModelModule::InstanceId instance = 0;
    khy::PoseRetarget retarget;
    khy::RetargetPins pins; // task 122b: its hands and feet where the mannequin's are
    const khy::ModelData* rig = nullptr;
};

PlayerModule::PlayerModule() = default;
// The vehicle HUD's page (engine/ui/vehicle_hud.rml) and what it last showed.
struct PlayerModule::RideHud {
    khy::ui::Document doc = nullptr;
    std::string shown; // the rows' markup now (rebuilt only when it changes)
    bool tried = false;
};

PlayerModule::~PlayerModule() = default;

std::vector<khy::ModuleDependency> PlayerModule::dependencies() const {
    return { { std::type_index(typeid(khy::RigidBodyModule)), true, "the character controller and collision" },
             { std::type_index(typeid(khy::InputModule)), true, "move, look and jump actions" },
             { std::type_index(typeid(khy::ModelModule)), false, "the animated mannequin (else a block)" },
             // Optional: when scripts exist, they get the `player` table.
             { std::type_index(typeid(khy::ScriptModule)), false, "the player.* Lua bindings" } };
}

void PlayerModule::init(khy::Application& app) {
    m_app = &app;
    m_rigid = app.getModule<khy::RigidBodyModule>();
    m_input = app.getModule<khy::InputModule>();

    // The standard character controls: WASD, mouse, Space, Shift, C, V
    // and the same on a controller. Players can rebind them.
    // A game that already set them up (a demo with the shared demo
    // controls, khy/DemoControls.h) keeps its own: defining them twice
    // would bind every key twice.
    // Task 179: a second player copies player 1's actions when the InputModule player is made
    // (InputModule::setPlayers); only player 1 sets them up.
    if (inputPlayer == 0) {
        khy::InputMap& in = m_input->map(0);
        if (in.bindingsFor("move").empty()) khy::InputModule::defineCharacterActions(in);
        if (!in.action("panels")) {
            in.defineAction({ "panels", "Developer panels", "Game", "game" });
            in.addBinding(khy::InputModule::bind("panels", khy::InputModule::key(khy::Key::F1)));
        }
        m_input->commitDefaults();
    }
    if (deferStart) return; // start() later: a player who joins during the game
    // A project run by this program that has no player (Kees 2026-11-24: a Blank or 2D starter kit starts empty; its
    // game.json "modules" leaves "Player" out): no character, no camera rig, nothing 3D of ours running.
    if (!khy::currentProjectManifest({}).wants("Player")) {
        khy::log::get("Player")->info("the project's game.json lists no Player module: no character");
        return;
    }
    start(spawn);
    if (inputPlayer == 0) {
        app.window().setQuitOnEscape(false); // Esc releases the mouse instead
        registerLua();
    }
}

std::vector<khy::SettingRef> PlayerModule::tuningRefs() {
    std::vector<khy::SettingRef> refs;
    const auto flag = [&](const char* key, bool* v) {
        khy::SettingRef r;
        r.key = key;
        r.flag = v;
        refs.push_back(std::move(r));
    };
    const auto number = [&](const char* key, float* v) {
        khy::SettingRef r;
        r.key = key;
        r.number = v;
        refs.push_back(std::move(r));
    };
    // (the capsule's: smoothEdges, solidToCharacters and the rubble pass, and rubbleGlide, count from the next start())
    flag("smoothEdges", &smoothEdges);
    flag("rubbleGlide", &rubbleGlide);
    flag("solidToCharacters", &solidToCharacters);
    number("rubblePassMass", &rubblePassMass);
    number("rubblePassHeight", &rubblePassHeight);
    number("rubblePassKick", &rubblePassKick);
    flag("autoPosture", &autoPosture);
    number("lieHoldS", &lieHoldS);
    number("lieDoubleTapS", &lieDoubleTapS);
    flag("aimZoom", &aimZoom);
    flag("hideBodyInFirstPerson", &hideBodyInFirstPerson);
    flag("fullShadowInFirstPerson", &fullShadowInFirstPerson);
    flag("autoDuck", &autoDuck);
    number("roofMinMass", &roofMinMass);
    number("crawlSpeed", &crawlSpeed);
    number("proneSpeed", &proneSpeed);
    number("pronePivot", &pronePivot);
    number("proneCameraEase", &proneCameraEase);
    number("postureEase", &postureEase);
    number("headTop", &headTop);
    for (khy::SettingRef& r : khy::lowGapSettingRefs(lowGap, "lowGap.")) refs.push_back(std::move(r));
    for (khy::SettingRef& r : khy::FirstPersonBody::settingRefs(m_fp.settings, "firstPerson.")) refs.push_back(std::move(r));
    if (m_loco)
        for (khy::SettingRef& r : khy::Locomotion::settingRefs(m_loco->settings(), "locomotion.")) refs.push_back(std::move(r));
    return refs;
}

std::filesystem::path PlayerModule::tuningFile() const {
    auto* scripts = m_app ? m_app->getModule<khy::ScriptModule>() : nullptr;
    if (!scripts) return {};
    // the folder the game's data/ files are read from (data.load): the open project's, else the game's
    std::filesystem::path folder = scripts->gameFolder();
    if (const char* project = std::getenv("KHY_PROJECT_DIR"); project && *project) folder = project;
    return folder / "data" / "player_tuning.json";
}

bool PlayerModule::loadTuningFile() {
    const std::filesystem::path file = tuningFile();
    std::error_code ec;
    if (file.empty() || !std::filesystem::exists(file, ec)) {
        const bool had = !m_fileTuning.empty();
        m_fileTuning.clear();
        m_tuningFileTime = {};
        return had;
    }
    const std::filesystem::file_time_type when = std::filesystem::last_write_time(file, ec);
    if (ec || when == m_tuningFileTime) return false;
    m_tuningFileTime = when;
    khy::isolation::ifstream in(file, std::ios::binary); // a game's own data file: through the isolation guard
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    const std::string read = khy::mergeJsonObjects("", text);
    if (read.empty()) {
        khy::log::get("Player")->warn("{}: not a JSON object of tunables; left out", file.generic_string());
        return false;
    }
    m_fileTuning = read;
    khy::log::get("Player")->info("player tuning from {}", file.generic_string());
    return true;
}

bool PlayerModule::tune(const std::string& json, std::string* skipped) {
    std::string why;
    if (!khy::settingRefsFromJson(json, tuningRefs(), &why)) return false;
    m_liveTuning = khy::mergeJsonObjects(m_liveTuning, json);
    m_tuning = khy::mergeJsonObjects(m_fileTuning, m_liveTuning);
    if (m_mannequin && json.find("\"rubbleGlide\"") != std::string::npos) m_mannequin->setRubbleGlide(rubbleGlide);
    if (skipped) *skipped = why;
    return true;
}

void PlayerModule::editorProps(std::vector<khy::editor::Prop>& out) {
    std::vector<khy::editor::Prop> rows = tuningProps();
    out.insert(out.end(), std::make_move_iterator(rows.begin()), std::make_move_iterator(rows.end()));
}

std::vector<khy::editor::Prop> PlayerModule::tuningProps() {
    std::vector<khy::editor::Prop> props;
    for (const khy::SettingRef& r : tuningRefs()) {
        khy::editor::Prop p;
        const size_t dot = r.key.find('.');
        const std::string group = dot == std::string::npos ? std::string() : r.key.substr(0, dot);
        p.section = group == "locomotion" ? "Walk" : group == "firstPerson" ? "First person" : group == "lowGap" ? "Low spaces" : "Player";
        p.name = dot == std::string::npos ? r.key : r.key.substr(dot + 1);
        p.tip = "player_tuning.json / player.tune key \"" + r.key + "\" (G876).";
        p.kind = r.flag ? khy::editor::PropKind::Bool : r.whole ? khy::editor::PropKind::Int : khy::editor::PropKind::Float;
        p.kept = "Live: kept until the game ends; put it in data/player_tuning.json to keep it (player.tuning() lists every value)";
        const std::string key = r.key;
        float* number = r.number;
        bool* flag = r.flag;
        int* whole = r.whole;
        p.get = [number, flag, whole]() -> khy::editor::PropValue {
            if (flag) return *flag;
            if (whole) return *whole;
            return *number;
        };
        // (the refs point at this module's own values, which live as long as it does; a change goes through tune()
        // so it is kept and the walk's copy for the body is the same)
        p.set = [this, key](const khy::editor::PropValue& v) {
            std::string json = "{\"" + key + "\": ";
            if (const bool* b = std::get_if<bool>(&v)) json += *b ? "true" : "false";
            else if (const int* i = std::get_if<int>(&v)) json += std::to_string(*i);
            else if (const float* f = std::get_if<float>(&v)) {
                char num[32];
                std::snprintf(num, sizeof num, "%.9g", static_cast<double>(*f));
                json += std::isfinite(*f) ? std::string(num) : std::string("null");
            } else return;
            tune(json + "}");
        };
        props.push_back(std::move(p));
    }
    return props;
}

void PlayerModule::start(const glm::vec3& at, float yaw) {
    if (m_loco && m_parked) { // back in (task 181: a friend who left joins again)
        m_parked = false;
        khy::spawnguard::allowFall(m_fallWatch, m_scriptMayFall); // watched again, unless the script allowed a fall
        m_loco->teleport(at);
        m_rig.yaw = yaw;
        return;
    }
    if (m_loco || !m_app) return;
    khy::Application& app = *m_app;
    m_ownCamera = app.camera();
    // G876: the game's player_tuning.json over its C++ defaults; the walk's keys once the walk is made (below)
    loadTuningFile();
    m_tuning = khy::mergeJsonObjects(m_fileTuning, m_liveTuning);
    if (!m_tuning.empty()) khy::settingRefsFromJson(m_tuning, tuningRefs());
    khy::RigidWorld::CharacterDesc cd;
    cd.position = at;
    cd.solidToCharacters = solidToCharacters;
    cd.smoothEdges = smoothEdges;
    if (const char* e = std::getenv("KHY_SMOOTH_EDGES"); e && *e) cd.smoothEdges = *e != '0';
    cd.passMass = rubblePassMass;
    cd.passHeight = rubblePassHeight;
    cd.passKick = rubblePassKick;
    if (const char* e = std::getenv("KHY_RUBBLE_KICK"); e && *e) cd.passKick = std::max(0.0f, khy::toFloat(e));
    if (const char* e = std::getenv("KHY_RUBBLE_PASS"); e && *e) cd.passMass = std::max(0.0f, khy::toFloat(e));
    m_player = m_rigid->world().addCharacter(cd);
    // Fall guard (khy/SpawnGuard.h, test runs): the player is watched for falling out of the level; player.mayFall(true)
    // for a scripted fall.
    {
        const khy::RigidWorld::CharacterId who = m_player;
        m_fallWatch = khy::spawnguard::watchFall("player", name(), [who](const khy::RigidWorld& w) -> std::optional<glm::vec3> {
            return w.characterPosition(who) + glm::vec3(0.0f, 0.5f, 0.0f); // the ray starts in the body, over the feet
        });
    }
    m_loco = std::make_unique<khy::Locomotion>(m_rigid->world(), m_player);
    // The shared interaction system (task 208): what is in reach is measured
    // from these feet, and what you face counts. Player 1's only: a second player or a
    // friend's body drawn here (task 181b) would take the reach over from you.
    if (auto* inter = inputPlayer == 0 ? app.getModule<khy::InteractionModule>() : nullptr)
        inter->setPlayerSource([this](khy::Interactables::Player& p) {
            p.feet = m_rigid->world().characterPosition(m_player);
            p.facing = m_loco->facing();
            p.look = m_rig.forward(); // (counts only with the tuning's lookWeight: player.interactLook)
            return true;
        });
    m_rig.mode = khy::CameraRig::Mode::ThirdPerson;
    m_rig.pitch = -12.0f;
    m_rig.yaw = yaw;
    // the start spot, facing the way the camera looks (yaw = atan2(x, -z), as face() sets it): checked 3 updates in
    m_startFeet = at;
    m_startFacing = glm::vec3(std::sin(glm::radians(yaw)), 0.0f, -std::cos(glm::radians(yaw)));
    m_startCheckIn = 3;

    // The body: the animated mannequin. Without it, a torso and a darker
    // "visor" on the front, so you can see which way the character faces.
    // The game's own clips first (Kreative Destruction: assets/animations in its folder, kept outside git): the shared body
    // looks there for UAL2.fbx.
    if (!ownAnimations.empty()) PlayerBody::setOwnAnimations(std::filesystem::path(ownAnimations));
    m_mannequin = std::make_unique<PlayerBody>();
    auto* models = app.getModule<khy::ModelModule>();
    // the body's mixer puts its clips at the game's own walk, run and sprint (tuneLocomotion, as the walk gets below)
    khy::Locomotion::Settings walkSpeeds = m_loco->settings();
    if (tuneLocomotion) tuneLocomotion(walkSpeeds);
    if (!m_tuning.empty()) khy::settingRefsFromJson(m_tuning, khy::Locomotion::settingRefs(walkSpeeds, "locomotion."));
    if (!models || !m_mannequin->load(*models, walkSpeeds)) {
        m_mannequin.reset();
        std::vector<khy::Vertex> v;
        std::vector<uint32_t> idx;
        khy::appendBox(v, idx, { 0.0f, 0.9f, 0.0f }, { 0.28f, 0.9f, 0.2f }, { 0.2f, 0.45f, 0.9f });
        khy::appendBox(v, idx, { 0.0f, 1.55f, -0.2f }, { 0.2f, 0.08f, 0.03f }, { 0.1f, 0.1f, 0.15f });
        m_body = std::make_unique<khy::DynamicMeshRenderer>(app);
        m_body->upload(v, idx);
    }
    // Climbs onto ledges ALS-style (khy/Mantle.h): the body follows the
    // mantle clip it plays. The mannequin baked its clips' curves; without
    // it the hand-made ones are used.
    khy::Locomotion::Settings& ls = m_loco->settings();
    ls.traversal = khy::Locomotion::TraversalStyle::Als;
    ls.windup = true; // task 241: a tap skips, a hold squats (standing) or braces (running) before the jump
    // Kees 2026-11-29 (web demo: "goes down a little bit and up as if it's floating, and it's not very responsive"):
    // on the move a jump leaves the ground the frame it is pressed (at a sprint as the long jump), and it falls
    // faster than it rises. Standing still, a jump still squats first.
    ls.quickJumpSpeed = 0.5f;
    ls.fallGravity = 1.7f;
    ls.jumpSpeed = 4.6f; // the top 1.08 m over the ground (was 1.38 at 5.2): still up to the hang walls' edges (0.95 m)
    if (tuneLocomotion) tuneLocomotion(ls); // a game's own walk (Chaos Buddies: no wall runs, knee-high vaults)
    if (!m_tuning.empty()) {
        std::string skipped;
        khy::settingRefsFromJson(m_tuning, tuningRefs(), &skipped);
        if (!skipped.empty()) khy::log::get("Player")->warn("player tuning: no such tunable (or the wrong kind of value): {}", skipped);
    }
    if (m_mannequin) {
        if (const char* e = std::getenv("KHY_RUBBLE_GLIDE"); rubbleGlide && !(e && *e)) m_mannequin->setRubbleGlide(true);
        ls.mantles = m_mannequin->mantles();
        ls.vaultWarp = m_mannequin->vaultWarp(); // the vault follows SafetyVault, warped onto each fence
        m_warpEditsSeen = khy::watch::animEditsGeneration();
    }
}

void PlayerModule::park() {
    if (!m_loco || m_parked) return;
    m_parked = true;
    hold(0);
    endStrike();
    // Far under the level, where nothing meets it; update() leaves it there. Not a fall: the test-run fall guard leaves a
    // parked player alone (the physics bench's bodies lab exited 3 on it, 13 Dec).
    khy::spawnguard::allowFall(m_fallWatch, true);
    m_loco->teleport(glm::vec3(0.0f, -500.0f, 0.0f));
    if (auto* models = m_app->getModule<khy::ModelModule>(); models && m_mannequin && m_mannequin->instance())
        models->setVisible(m_mannequin->instance(), false);
}

// D-46/D-51: a two-handed swing whose face meets `target` (world) looking `face`. The stance is square to the
// way the face looks, the hands (the contact pose's grip) stanceReach in front of the feet at the hit. A short
// step (0.2 to 0.5 m) is taken in the wind-up; further (`walk`, up to 3 m) the body walks there first and swings
// on arriving (the motion verifier: a 1.3 m step in the wind-up was clamped to 1 m, the head fell short and the
// body was still moving, off balance, at the hit). Under 0.2 m the arms take it up (aim() fits the reach).
bool PlayerModule::aimedSwing(float seconds, float hitAt, const glm::vec3& target, glm::vec3 face, bool walk) {
    if (!m_mannequin || !m_loco || !m_rigid) return false;
    const glm::vec3 feet = m_rigid->world().characterPosition(m_player);
    // The stance and the body-space target are the engine's (khy/TwoHandBody.h twoHandStance), shared with
    // every game. Square to the way the face looks (D-51). Tried (2026-11-24): turning up to 40 degrees to
    // walk less put the wind-up's head through the swinger's own head (the swing plane tilts with the turn).
    const khy::TwoHandStance st = khy::twoHandStance(m_mannequin->twoHandSwing(), feet, m_loco->facing(), target, face,
                                                     m_mannequin->twoHandLength(), m_mannequin->twoHandFaceOffset());
    const float d = st.distance;
    khy::log::get("Player")->info("aimed swing: the stance {:.2f} m from the feet ({})", d,
                                  walk && d > 0.5f && d < 3.0f ? "walks there first" : d > 0.2f ? "steps in the wind-up" : "stays");
    glm::vec3 faceUse = face;
    if (!(std::isfinite(faceUse.x) && glm::dot(faceUse, faceUse) > 1e-6f)) faceUse = target - (feet + glm::vec3(0.0f, 1.3f, 0.0f));
    faceUse = glm::normalize(faceUse);
    // Close and square enough to how you stand: swung from here, the arms taking up the difference (no step, no turn).
    if (m_swingStay > 0.0f && d < m_swingStay) {
        glm::vec3 now = m_loco->facing();
        now.y = 0.0f;
        if (glm::dot(now, now) > 1e-6f && glm::dot(glm::normalize(now), st.facing) >= std::cos(glm::radians(m_swingStayTurn))) {
            now = glm::normalize(now);
            const khy::TwoHandStance here = khy::twoHandStanceHere(feet, now, target, faceUse);
            const bool ok = m_mannequin->swingTwoHands(seconds, hitAt, here.targetBody, here.faceBody);
            if (ok) m_stance = SwingStance{ now, feet, 0.0f, std::nullopt, target };
            return ok;
        }
    }
    if (walk && d > 0.5f && d < 3.0f) {
        if (!m_mannequin->twoHands()) return false;
        m_stance = SwingStance{ st.facing, st.stand, 0.0f, PendingSwing{ seconds, hitAt, target, faceUse, d / (m_loco->settings().walkSpeed * 0.7f) + 1.0f }, target };
        return true;
    }
    const bool ok = m_mannequin->swingTwoHands(seconds, hitAt, st.targetBody, st.faceBody);
    if (ok) m_stance = SwingStance{ st.facing, st.stepTo, std::max(0.1f, hitAt * 0.6f), std::nullopt, target };
    return ok;
}

bool PlayerModule::strike(const std::vector<std::string>& clips, float rate, bool mirror, float hitAt, const std::vector<std::string>& mask) {
    if (!m_mannequin || !m_mannequin->loaded()) return false;
    for (const std::string& n : clips)
        if (m_mannequin->strike(n, rate, mirror, 0.06f, hitAt, mask)) return true;
    return false;
}

bool PlayerModule::windup(const std::vector<std::string>& clips, float windBack, float twistDeg, bool mirror,
                          const std::vector<std::string>& mask) {
    if (!m_mannequin || !m_mannequin->loaded()) return false;
    for (const std::string& n : clips)
        if (m_mannequin->windup(n, windBack, twistDeg, mirror, mask)) return true;
    return false;
}

bool PlayerModule::reach(const glm::vec3& at, int hand, float holdSeconds, float weight, const std::optional<glm::vec3>& palm,
                         const std::optional<glm::vec3>& fingers) {
    return m_mannequin && m_mannequin->loaded() && m_mannequin->gestures().reach(at, hand, holdSeconds, weight, palm, fingers);
}

void PlayerModule::endStrike() {
    if (m_mannequin) m_mannequin->endStrike(0.1f);
}

khy::ModelModule::InstanceId PlayerModule::bodyInstance() const { return m_mannequin ? m_mannequin->instance() : 0; }

khy::ModelModule::InstanceId PlayerModule::heldInstance() const { return m_mannequin ? m_mannequin->heldInstance() : 0; }

const khy::Camera& PlayerModule::camera() const { return inputPlayer == 0 ? m_app->camera() : m_ownCamera; }

void PlayerModule::carry(float size, const glm::vec3& color, bool draw) {
    m_carrySize = std::clamp(size, 0.0f, 2.0f);
    m_carryDraw = draw;
    if (m_carrySize > 0.0f) {
        std::vector<khy::Vertex> v;
        std::vector<uint32_t> idx;
        const float h = m_carrySize * 0.5f;
        appendBox(glm::vec3(0.0f), glm::vec3(h), color, v, idx);
        // planks: darker bands round the middle and the edges
        appendBox(glm::vec3(0.0f), glm::vec3(h + 0.004f, h * 0.12f, h + 0.004f), color * 0.6f, v, idx);
        if (!m_crate) m_crate = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
        m_crate->upload(v, idx);
    }
    if (m_mannequin) m_mannequin->carryBox(m_carrySize > 0.0f ? std::optional<glm::vec3>(carryCentre()) : std::nullopt,
                                           m_carrySize * 0.5f, facing());
}

// Where a carried crate sits: in front of the belly and chest, its back face
// close to the body, so both hands reach its sides without the body leaning
// or the hips dropping (PC match 2026-11-23: at 1.0 m high and 0.22 m out
// the hands could not reach and the crate hung between the knees).
namespace {
// (1.15 until 2026-12-05; Kees, voice note 3 Dec: "carry the box lower", it showed in front of the face running)
// (defaults of player.carryHold: the crate's middle above the feet, and from the body to the crate's back face)
constexpr float kCarryLeanMax = 0.35f; // m the crate may go forward with the leaning chest
}

namespace {
constexpr float kCarrySwayMax = 0.12f; // m the crate may follow the chest sideways and up or down (a step's sway and bob)
}

// The drawn chest's place against the feet, as the crate takes it: forward (the lean: running leans the chest, and a crate kept where a standing chest is went into the
// body, Kees voice note 3 Dec 12:33), sideways and up or down
// (against its eased height, m_carryChestRest), so the crate moves with the upper body and the hands on its sides stay
// where they are on the body: the arms hold still while the legs walk (Kees 2026-12-09, like the sledgehammer).
glm::vec3 PlayerModule::carryBodyOffset(const glm::vec3& feet) const {
    glm::vec3 f = facing();
    f.y = 0.0f;
    if (glm::dot(f, f) < 1e-6f) return glm::vec3(0.0f);
    f = glm::normalize(f);
    const std::optional<glm::vec3> chest = bonePosition("spine_03");
    if (!chest) return glm::vec3(0.0f);
    const glm::vec3 d = *chest - feet;
    const glm::vec3 side = glm::normalize(glm::cross(f, glm::vec3(0.0f, 1.0f, 0.0f)));
    const float lean = std::clamp(glm::dot(d, f), 0.0f, kCarryLeanMax);
    const float sway = std::clamp(glm::dot(d, side), -kCarrySwayMax, kCarrySwayMax);
    const float bob = m_carryChestRest < 0.0f ? 0.0f : std::clamp(d.y - m_carryChestRest, -kCarrySwayMax, kCarrySwayMax);
    return f * lean + side * sway + glm::vec3(0.0f, bob, 0.0f);
}

glm::vec3 PlayerModule::carryCentre() const {
    const glm::vec3 feet = position();
    return feet + facing() * (m_carrySize * 0.5f + m_carryGap) + glm::vec3(0.0f, m_carryHeight, 0.0f) + carryBodyOffset(feet);
}

glm::mat4 PlayerModule::carryFrame() const {
    const glm::vec3 feet = m_rigid->world().characterDrawPosition(m_player, m_app->fixedAlpha());
    const glm::vec3 body = carryBodyOffset(feet);
    const glm::mat4 t = glm::rotate(glm::translate(glm::mat4(1.0f), feet + body), glm::radians(-m_loco->facingYaw()), glm::vec3(0, 1, 0));
    // the body's front is -Z in its own frame
    return glm::translate(t, glm::vec3(0.0f, m_carryHeight, -(m_carrySize * 0.5f + m_carryGap)));
}

namespace {
// The camera's see-through, one for the game (player.seeThrough; every PlayerModule, player 2 too): on, the share of the
// screen, and which collision layers it may hide (none until arena.lua names its walls' layer).
struct SeeThroughSetting {
    bool set = false; // player.seeThrough was called: it overrides each player's own rig settings
    bool on = false;
    float share = 0.8f;
    uint32_t layers = 0;
    float outside = 0.5f; // the rest of the wall in the way: half see-through (Kees 2026-11-26 12:24)
    bool blend = false;   // the camera fade (player.cameraFade): blended whole, never a pattern
    float inner = 1.0f;   // inside the circle: 1 gone .. 0 solid
    float edge = -1.0f;   // at the circle's rim (player.cameraFade's 4th): below 0, inner all across
    float radius = 0.9f;  // m round your middle
    bool fadeLayersGiven = false; // player.cameraFade's 5th was given once: its layers stay (else every layer)
    float ease = 0.0f;    // s a script body takes to fade in or out (player.cameraFade's 7th; Lighting::seeThroughEase)
    bool shadows = true;  // faded script bodies still cast (player.cameraFadeShadows; Lighting::seeThroughShadows)
    std::vector<uint32_t> groups; // fade groups faded met or not (player.cameraFadeGroups; Lighting::seeThroughGroups)
    float items = 0.0f;   // items in the way fade whole to this (player.cameraFadeItems; Lighting::seeThroughItemAmount)
} g_seeThrough;
// The jump's feel, one for the game (player.jumpFeel; every PlayerModule, player 2 and friends online too). gen counts the
// calls, so each player applies a change once and the walk's own settings stay as they are until then.
struct JumpFeelSetting {
    uint32_t gen = 0;
    float height = 0.0f;  // m, the held jump's top over the ground (0: as the game's walk made it)
    float rise = 1.0f;    // gravity times this going up with the button held
    float fall = 1.7f;    // gravity times this past the top
    float shortHop = 1.0f; // gravity times this going up with the button let go
    // The charged jump (Kees 2026-12-09, CB: "when you hold A, he goes down more and more, just like a charging one"); below 0:
    // as the game's walk made it. Locomotion::Settings squatTime, squatBoost, holdAfter, longJumpMinSpeed, longJumpUp/Forward.
    float chargeS = -1.0f;     // s held standing to the deepest crouch (the full charge)
    float chargeBoost = -1.0f; // share of the take-off speed a full charge adds (0.3: about 1.7x as high)
    float tapS = -1.0f;        // s: let go sooner it is a tap (a small hop); held longer it charges
    float leapSpeed = -1.0f;   // m/s: moving this fast, jump is the forward leap
    float squatSpeed = -1.0f;  // m/s: a hold at least this fast (under leapSpeed) is the moving jump, not the squat; 0 off
    float leapUp = -1.0f;      // the leap's take-off up, share of the jump's
    float leapForward = -1.0f; // the leap's speed on, times the run's
    float leapChargeS = -1.0f;   // s held running to the full leap (Locomotion longCharge on); below 0: the brace step
    float leapChargeFwd = -1.0f; // share more forward speed at the full leap charge
    float leapChargeUp = -1.0f;  // share more take-off speed up at the full leap charge
    float skipS = -1.0f;         // s: a tap's wind-up before it hops (Locomotion skipWindup)
    int chargeMoving = -1;       // 1: a jump on the move winds up too (a hold charges); 0: it takes off at once
    int tapOnRelease = -1;       // 1: a tap takes off the moment it is let go (Locomotion tapOnRelease)
} g_jumpFeel;
// player.strideFeel{runRateMin}: the run's least play rate for every player's body (PlayerBody::Weight::runRateMin); below
// 0: the body's own (0.8, or KHY_RUN_RATE_MIN).
float g_runRateMin = -1.0f;
int g_naturalPace = -1; // player.strideFeel{natural}: -1 not said (the body's own), 0 off, 1 on (every player)
// player.strideFeel{stairGait, stairPace} (CB, Kees 2026-12-15 20:36: "use just the regular slope one ... you should be able
// to run up the stairs"): -1 not said; stairGait 0: no stair gait (the clip walks the flight as a slope, feet on the treads by
// the foot IK); stairPace 0: no slower on stairs (the run and sprint keep their speed). Every player.
int g_stairGait = -1;
int g_stairPace = -1;
} // namespace

void PlayerModule::applyJumpFeel() {
    m_jumpFeelGen = g_jumpFeel.gen;
    if (!m_loco || g_jumpFeel.height <= 0.0f) return;
    khy::Locomotion::Settings& ls = m_loco->settings();
    const float g = m_rigid ? std::abs(m_rigid->world().gravity().y) : 9.81f;
    ls.riseGravity = g_jumpFeel.rise;
    ls.fallGravity = g_jumpFeel.fall;
    ls.shortHopGravity = g_jumpFeel.shortHop;
    ls.jumpSpeed = std::sqrt(2.0f * g * g_jumpFeel.rise * g_jumpFeel.height); // v^2 = 2 g h: the same top at any rise
    if (g_jumpFeel.chargeS > 0.0f) {
        ls.squatTime = g_jumpFeel.chargeS;
        // A full charge waits for the let-go (Kees 9 Dec 19:34: the jump goes on release, never by itself after a hold).
        ls.squatHold = std::max(ls.squatHold, 30.0f);
    }
    if (g_jumpFeel.chargeBoost >= 0.0f) ls.squatBoost = g_jumpFeel.chargeBoost;
    if (g_jumpFeel.tapS > 0.0f) ls.holdAfter = g_jumpFeel.tapS;
    if (g_jumpFeel.leapSpeed > 0.0f) ls.longJumpMinSpeed = g_jumpFeel.leapSpeed;
    if (g_jumpFeel.squatSpeed >= 0.0f) ls.squatMaxSpeed = g_jumpFeel.squatSpeed;
    if (g_jumpFeel.leapUp > 0.0f) ls.longJumpUp = g_jumpFeel.leapUp;
    if (g_jumpFeel.leapForward > 0.0f) ls.longJumpForward = g_jumpFeel.leapForward;
    if (g_jumpFeel.leapChargeS > 0.0f) {
        ls.longCharge = true;
        ls.longChargeTime = g_jumpFeel.leapChargeS;
        ls.squatHold = std::max(ls.squatHold, 30.0f);
    }
    if (g_jumpFeel.leapChargeFwd >= 0.0f) ls.longChargeForward = g_jumpFeel.leapChargeFwd;
    if (g_jumpFeel.leapChargeUp >= 0.0f) ls.longChargeUp = g_jumpFeel.leapChargeUp;
    if (g_jumpFeel.skipS > 0.0f) ls.skipWindup = g_jumpFeel.skipS;
    if (g_jumpFeel.tapOnRelease >= 0) ls.tapOnRelease = g_jumpFeel.tapOnRelease == 1;
    if (g_jumpFeel.chargeMoving == 1) ls.quickJumpSpeed = 0.0f; // every jump winds up: a tap skips, a hold charges
    else if (g_jumpFeel.chargeMoving == 0 && ls.quickJumpSpeed <= 0.0f) ls.quickJumpSpeed = 0.5f;
}

// Spawn guard (khy/SpawnGuard.h): in a test run, ground under the feet, the body in no wall, on the map, and no wall
// right in front of the way it faces. Not when the script said it may fall (player.mayFall), as with vehicle.spawn's mayFall.
void PlayerModule::guardSpawn(const glm::vec3& feet, const glm::vec3& facing) {
    if (!khy::spawnguard::enabled() || !m_rigid || m_scriptMayFall) return;
    const khy::RigidWorld::CharacterDesc body; // the capsule addCharacter made (its size: the desc's defaults)
    khy::SpawnShape shape;
    shape.what = "player";
    shape.name = name();
    shape.half = glm::vec3(body.radius, 0.5f * body.height, body.radius);
    shape.round = true; // its capsule: no square corners
    shape.centre = feet + glm::vec3(0.0f, shape.half.y, 0.0f);
    shape.facing = facing;
    khy::spawnguard::guard(m_rigid->world(), shape);
}

void PlayerModule::face(const glm::vec3& dir) {
    if (!m_loco || !std::isfinite(dir.x) || !std::isfinite(dir.z) || dir.x * dir.x + dir.z * dir.z <= 1e-6f) return;
    m_loco->setFacing(dir);
    m_rig.yaw = glm::degrees(std::atan2(dir.x, -dir.z));
    m_rig.pitch = -12.0f;
}

void PlayerModule::limitTurn(float degreesPerSecond) {
    if (!m_loco) return;
    khy::Locomotion::Settings& st = m_loco->settings();
    if (!m_baseTurns) m_baseTurns = glm::vec2(st.turnRate, st.sprintTurnRate);
    const bool on = degreesPerSecond > 0.0f;
    m_turnLimit = on ? degreesPerSecond : 0.0f;
    st.turnRate = on ? std::min(m_baseTurns->x, degreesPerSecond) : m_baseTurns->x;
    st.sprintTurnRate = on ? std::min(m_baseTurns->y, degreesPerSecond) : m_baseTurns->y;
}

void PlayerModule::teleport(const glm::vec3& at) {
    if (m_loco) m_loco->teleport(at);
    if (m_mannequin) m_mannequin->noteTeleport(); // a respawn: the body starts afresh
}

// Your own Lua bindings: a table name, a function name and a C++ lambda.
// Arguments come off the Lua stack; push the results and return how many.
void PlayerModule::bindLua(const std::string& table) {
    if (m_luaBound || !m_app) return;
    m_luaTable = table;
    registerLua();
}

void PlayerModule::registerLua() {
    m_luaBound = true;
    auto* scripts = m_app->getModule<khy::ScriptModule>();
    if (!scripts) return;
    khy::ScriptVM& vm = scripts->vm();
    // The table: `player` for player 1; for the others on this screen (G517, LocalPlayersModule) the same functions go
    // to their own table (players[i]): ScriptVM::TableRedirect while they are registered.
    const khy::ScriptVM::TableRedirect into(vm, "player", m_luaTable);
    // player.joined() -> true while this player is in (player 1: always once started; the others after joining).
    vm.registerFunction("player", "joined", [this](lua_State* L) {
        lua_pushboolean(L, started() && !parked());
        return 1;
    });
    // player.actionPressed(action) / player.actionHeld(action) -> this player's own devices only (InputModule player
    // inputPlayer): pressed this frame, held down now. input.pressed/held read player 1's.
    vm.registerFunction("player", "actionPressed", [this](lua_State* L) {
        const char* action = luaL_checkstring(L, 1);
        lua_pushboolean(L, started() && inputPlayer >= 0 && inputPlayer < m_input->players() && m_input->map(inputPlayer).pressed(action));
        return 1;
    });
    vm.registerFunction("player", "actionHeld", [this](lua_State* L) {
        const char* action = luaL_checkstring(L, 1);
        lua_pushboolean(L, started() && inputPlayer >= 0 && inputPlayer < m_input->players() && m_input->map(inputPlayer).held(action));
        return 1;
    });
    vm.registerFunction("player", "position", [this](lua_State* L) {
        khy::ScriptVM::pushVec3(L, m_rigid->world().characterPosition(m_player));
        return 1;
    });
    // player.teleport(pos [, facing]): `facing` (a Vec, flat) also turns the body that way and puts
    // the camera behind it, level (task 122h: after the walk demo's Reset the camera stayed where it
    // looked from at the vases, 47 m away, and swung back to the camp through a dune).
    // player.motionResets() -> n: how many times the body forgot its motion state (every teleport counts, however short).
    vm.registerFunction("player", "motionResets", [this](lua_State* L) {
        lua_pushinteger(L, m_mannequin ? m_mannequin->motionResets() : 0);
        return 1;
    });
    // player.ride(vehicle [, {drive = true}]) -> true, or false + why: sits on a vehicle.spawn vehicle; player.ride() gets
    // off beside it. While driving, the move keys throttle, reverse and steer it and jump is the handbrake.
    // player.riding() -> the vehicle sat on, or nil
    vm.registerFunction("player", "riding", [this](lua_State* L) {
        if (m_ride.rigThing()) lua_pushinteger(L, lua_Integer(m_ride.rigThing()));
        else if (m_ride.riding()) lua_pushinteger(L, m_ride.vehicle());
        else lua_pushnil(L);
        return 1;
    });
    // player.rideBody() -> the seated copy of the body (a model copy, for vehicle.riderFit, models.*), or nil
    vm.registerFunction("player", "rideBody", [this](lua_State* L) {
        if (m_ride.body()) lua_pushinteger(L, lua_Integer(m_ride.body()));
        else lua_pushnil(L);
        return 1;
    });
    // player.rideInputs{boom = 1, left_y = 0.5} (KD gap 3): the axes a ridden rig reads, over the player's own controls
    // (a script driving, a test, a tutorial); player.rideInputs() gives the controls back.
    vm.registerFunction("player", "rideInputs", [this](lua_State* L) {
        m_ride.given.clear();
        if (lua_istable(L, 1)) {
            lua_pushnil(L);
            while (lua_next(L, 1) != 0) {
                if (lua_type(L, -2) == LUA_TSTRING && lua_isnumber(L, -1))
                    m_ride.given[lua_tostring(L, -2)] = std::clamp(float(lua_tonumber(L, -1)), -1.0f, 1.0f);
                lua_pop(L, 1);
            }
        }
        return 0;
    });
    vm.registerFunction("player", "ride", [this](lua_State* L) {
        if (lua_isnoneornil(L, 1)) {
            stopRiding();
            lua_pushboolean(L, 1);
            return 1;
        }
        const int vehicle = static_cast<int>(luaL_checkinteger(L, 1));
        auto* scriptsHere = m_app->getModule<khy::ScriptModule>();
        auto* models = m_app->getModule<khy::ModelModule>();
        std::string why = "this game can't seat the player";
        // A vehicle.spawn vehicle, else a placed model with a vehicle rig (KD gap 3: Animation Studio > Object > Vehicle).
        const auto seat = [&] {
            if (m_ride.start(*scriptsHere, *models, vehicle, bodyInstance(), &why)) return true;
            const auto thing = khy::ModelModule::InstanceId(vehicle);
            const khy::interact::Entry* e = models->instanceModel(thing) ? scriptsHere->interactionsOf(thing) : nullptr;
            if (!e || e->vehicle.empty()) return false;
            if (!m_ride.startRig(*scriptsHere, *models, thing, bodyInstance(), &why)) return false;
            // Looking the way the cockpit looks.
            glm::vec3 eye, look, chase;
            if (m_ride.rigCameras(*scriptsHere, *models, eye, look, chase)) {
                m_rig.yaw = glm::degrees(std::atan2(look.x, -look.z));
                m_rig.pitch = glm::degrees(std::asin(std::clamp(look.y, -1.0f, 1.0f)));
            }
            return true;
        };
        if (!scriptsHere || !models || !m_rigid || !m_player || !seat()) {
            lua_pushboolean(L, 0);
            lua_pushstring(L, why.c_str());
            return 2;
        }
        m_ride.drives = true;
        m_rideArm = 0.0f;
        m_ridePivot = 0.0f;
        if (lua_istable(L, 2)) {
            lua_getfield(L, 2, "drive");
            if (!lua_isnil(L, -1)) m_ride.drives = lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);
            // camera = {distance = m behind, height = m over the feet (the seat)}: a chase camera far enough back that
            // the vehicle takes a small share of the view, as driving games do (KD pickup: the cab took a third)
            lua_getfield(L, 2, "camera");
            if (lua_istable(L, -1)) {
                lua_getfield(L, -1, "distance");
                if (lua_isnumber(L, -1)) m_rideArm = std::clamp(float(lua_tonumber(L, -1)), 1.5f, 30.0f);
                lua_pop(L, 1);
                lua_getfield(L, -1, "height");
                if (lua_isnumber(L, -1)) m_ridePivot = std::clamp(float(lua_tonumber(L, -1)), 0.5f, 10.0f);
                lua_pop(L, 1);
            }
            lua_pop(L, 1);
        }
        m_rigid->world().setCharacterKinematic(m_player, true); // carried by the seat
        lua_pushboolean(L, 1);
        return 1;
    });
    // player.mayFall(true): a scripted fall (off a roof into nothing, a test of the respawn): the test-run fall guard,
    // and the check of where a teleport puts it, leave the player alone until player.mayFall(false) (khy/SpawnGuard.h).
    vm.registerFunction("player", "mayFall", [this](lua_State* L) {
        m_scriptMayFall = lua_isnoneornil(L, 1) || lua_toboolean(L, 1);
        khy::spawnguard::allowFall(m_fallWatch, m_scriptMayFall || m_parked); // parked: stays allowed until it comes back
        return 0;
    });
    vm.registerFunction("player", "teleport", [this](lua_State* L) {
        const glm::vec3 feet = khy::ScriptVM::toVec3(L, 1, spawn);
        m_startCheckIn = -1; // placed by the script: this spot is the one to check
        // No look ahead here: a test often puts you facing a wall on purpose (KD sledge_wreck swings at it). A scripted run
        // from here is checked by player.steer (8 m free). A body that is down (setDown) is carried by the script, not
        // spawned: a knocked-out player riding the parachute back in is moved every frame high over the ground, and was
        // a "bad spawn, no ground" each frame (BUILD 92cc6a0dd vnitems: 167 of them, exit 3). Its landing is checked:
        // the script stands it up (down false) before the last teleport (CB health.lua).
        // player.teleport(at, face, {seated = true}): put in a seat each frame (a passenger in a vehicle): not a spawn,
        // so not checked; the seat is inside the vehicle's body (BUILD 1bad4bd02 CB ride4: 110 "inside another body").
        bool seated = false;
        if (lua_istable(L, 3)) {
            lua_getfield(L, 3, "seated");
            seated = lua_toboolean(L, -1);
            lua_pop(L, 1);
        }
        if (!m_down && !seated) guardSpawn(feet, glm::vec3(0.0f));
        m_loco->teleport(feet);
        if (m_down && m_rigid) m_rigid->world().setCharacterKinematic(m_player, true); // still placed by the script (setDown)
        if (m_mannequin) m_mannequin->noteTeleport(); // the body starts afresh, even at the same spot
        this->face(khy::ScriptVM::toVec3(L, 2, glm::vec3(NAN)));
        return 0;
    });
    // player.hold(model [, {grip = 0.25, radius = 0.02, low = false, hand = "right", grab = false}]) -> true, or false + reason;
    // player.hold(nil) puts it away. hand = "left" (task 175b): carried in the left hand (a left-handed fighter's sword).
    // Without grip, the model's first grab point in interactions.json (task 158-6) is where the hand holds it (its
    // place and turn, task 202b) and its radius; grab = true prefers that grab point to a given grip.
    vm.registerFunction("player", "hold", [this](lua_State* L) {
        if (lua_isnoneornil(L, 1)) {
            m_holdOpts.reset();
            lua_pushboolean(L, hold(0));
            return 1;
        }
        HoldOpts o;
        o.model = static_cast<khy::ModelModule::ModelId>(luaL_checkinteger(L, 1));
        if (lua_istable(L, 2)) {
            lua_getfield(L, 2, "grip");
            o.gripGiven = !lua_isnil(L, -1);
            lua_pop(L, 1);
            o.grabFirst = khy::ScriptVM::fieldBool(L, 2, "grab", false);
            o.grip = khy::ScriptVM::fieldNumber(L, 2, "grip", o.grip);
            o.radius = khy::ScriptVM::fieldNumber(L, 2, "radius", o.radius);
            o.low = khy::ScriptVM::fieldBool(L, 2, "low", false);
            o.restTilt = khy::ScriptVM::fieldNumber(L, 2, "restTilt", 0.0f);
            if (!std::isfinite(o.restTilt)) return luaL_error(L, "player.hold: restTilt must be a number");
            o.kg = khy::ScriptVM::fieldNumber(L, 2, "kg", 1.5f); // TASKS 1.30
            o.scale = khy::ScriptVM::fieldNumber(L, 2, "scale", 1.0f); // drawn this much bigger, about the grip
            if (!std::isfinite(o.scale) || o.scale <= 0.0f) return luaL_error(L, "player.hold: scale must be a number above 0");
            const std::string hand = khy::ScriptVM::fieldString(L, 2, "hand", "right");
            if (hand != "left" && hand != "right") return luaL_error(L, "player.hold: hand must be \"left\" or \"right\"");
            o.left = hand == "left";
            o.twoHands = khy::ScriptVM::fieldBool(L, 2, "twoHands", false);
            o.support = khy::ScriptVM::fieldNumber(L, 2, "support", 0.06f);
            if (!std::isfinite(o.support)) return luaL_error(L, "player.hold: support must be a number");
            o.armSwing = khy::ScriptVM::fieldBool(L, 2, "armSwing", false);
        }
        if (!std::isfinite(o.grip) || !std::isfinite(o.radius)) return luaL_error(L, "player.hold: grip and radius must be numbers");
        const bool ok = holdWith(o);
        lua_pushboolean(L, ok);
        if (ok) return 1;
        lua_pushstring(L, m_mannequin ? "not a loaded model (use models.load)" : "the player has no animated body (assets/animations missing)");
        return 2;
    });
    // player.swing{seconds = 1.2, hitAt = 0.6, target = Vec, face = Vec, style = "side"} -> true: a swing of what both
    // hands hold (Kreative Destruction D-43, D-46); false when nothing is held in two hands. With
    // `target` (world, the crosshair's hit) the striking face meets that point looking `face` (into
    // the surface; default: from the player to the target): the body turns to its stance and, in the
    // wind-up, steps there (up to 1 m) so the head reaches. `style`: "side" (the level swing, fire) or
    // "overhead" (up over the head and down, the back bowing at the hit: alt fire; Kees 2026-11-25).
    vm.registerFunction("player", "swing", [this](lua_State* L) {
        float seconds = 1.2f, hitAt = 0.6f;
        std::string style = "side";
        glm::vec3 target(NAN), face(NAN);
        if (lua_istable(L, 1)) {
            seconds = khy::ScriptVM::fieldNumber(L, 1, "seconds", seconds);
            hitAt = khy::ScriptVM::fieldNumber(L, 1, "hitAt", hitAt);
            target = khy::ScriptVM::fieldVec3(L, 1, "target", target);
            face = khy::ScriptVM::fieldVec3(L, 1, "face", face);
            style = khy::ScriptVM::fieldString(L, 1, "style", style);
            m_swingStay = std::max(0.0f, khy::ScriptVM::fieldNumber(L, 1, "stay", 0.0f));
            m_swingStayTurn = std::clamp(khy::ScriptVM::fieldNumber(L, 1, "stayTurn", 20.0f), 0.0f, 90.0f);
        }
        if (!std::isfinite(seconds) || !std::isfinite(hitAt) || seconds <= 0.0f || hitAt <= 0.0f)
            return luaL_error(L, "player.swing: seconds and hitAt must be above 0");
        if (style != "side" && style != "overhead") return luaL_error(L, "player.swing: style is \"side\" or \"overhead\", not '%s'", style.c_str());
        if (m_mannequin) m_mannequin->setSwingStyle(style == "overhead" ? TwoHandSwing::Style::Overhead : TwoHandSwing::Style::Side);
        if (!m_mannequin || !m_loco) {
            lua_pushboolean(L, 0);
            return 1;
        }
        bool ok = false;
        if (std::isfinite(target.x) && std::isfinite(target.y) && std::isfinite(target.z)) ok = aimedSwing(seconds, hitAt, target, face, true);
        else ok = m_mannequin->swingTwoHands(seconds, hitAt);
        lua_pushboolean(L, ok ? 1 : 0);
        return 1;
    });
    // player.swinging() -> nil (no two-handed swing), "walking" (an aimed swing walks to its stance
    // first) or the seconds into the swing. Lets a script land the hit when the head really gets
    // there, also after a walk-up (D-51 (i)).
    vm.registerFunction("player", "swinging", [this](lua_State* L) {
        if (m_stance && m_stance->pending) {
            lua_pushstring(L, "walking");
            return 1;
        }
        if (!m_mannequin || !m_mannequin->swinging()) {
            lua_pushnil(L);
            return 1;
        }
        lua_pushnumber(L, static_cast<lua_Number>(m_mannequin->swingTime()));
        return 1;
    });
    // player.poseCheck(true) starts the pose check on the two-handed hold and swing (D-51,
    // khy/PoseCheck.h); player.poseCheck() -> { frames = n, bad = frames with a fault, report =
    // "rule part amount at t s" lines, worst first }. A test fails the swing when bad > 0.
    vm.registerFunction("player", "poseCheck", [this](lua_State* L) {
        if (!m_mannequin) return 0;
        PoseCheck& pc = m_mannequin->poseCheck();
        if (lua_isboolean(L, 1)) {
            if (lua_toboolean(L, 1)) pc.start();
            else pc.on = false;
            return 0;
        }
        lua_createtable(L, 0, 3);
        lua_pushinteger(L, pc.frames);
        lua_setfield(L, -2, "frames");
        lua_pushinteger(L, pc.badFrames);
        lua_setfield(L, -2, "bad");
        const std::string r = pc.report();
        lua_pushlstring(L, r.data(), r.size());
        lua_setfield(L, -2, "report");
        const std::string now = pc.report(true);
        lua_pushlstring(L, now.data(), now.size());
        lua_setfield(L, -2, "now");
        return 1;
    });
    // player.verifyMotion(on): the engine's motion verifier on or off (khy/MotionVerifier.h; KHY_VERIFY_MOTION=1
    // turns it on at the start). player.motionReport([json]) -> what it found so far ("PASS: ..." / "FAIL: ..."
    // and a line a problem with the setting to tune). Bug 218-34; D-51 adds the sledgehammer's grips and the tool.
    vm.registerFunction("player", "verifyMotion", [this](lua_State* L) {
        if (m_mannequin) m_mannequin->verifyMotion(lua_toboolean(L, 1) != 0);
        return 0;
    });
    vm.registerFunction("player", "motionReport", [this](lua_State* L) {
        const std::string r = m_mannequin ? m_mannequin->motionReport(lua_toboolean(L, 1) != 0) : std::string("no animated body");
        lua_pushlstring(L, r.data(), r.size());
        return 1;
    });
    // player.grips() -> where the two-handed tool's grips came from: "interactions.json" (the editor's grips,
    // D-51) or "the model's shape" (the old shares of its length). For tests.
    vm.registerFunction("player", "grips", [this](lua_State* L) {
        lua_pushstring(L, m_gripSource.c_str());
        return 1;
    });
    // Kees 2026-11-28, the charged swing (khy/ChargedStrike.h, shared with Chaos Buddies' slap): player.charge(block) sets the
    // held tool's "charge" block (max_s, wind_back, sweet {from, to}, sweet_over_s, sweet_bonus, force {min, max},
    // force_curve, radius {min, max}, tap_s; and for a two-handed swing wind_extra = 0.3, twist_extra = 0.25: how much
    // further back and round the wind-up goes at a full charge); player.charge(nil) turns it off. -> true
    vm.registerFunction("player", "charge", [this](lua_State* L) {
        if (lua_isnoneornil(L, 1)) {
            m_charge.reset();
            if (m_mannequin) m_mannequin->holdWindUp(false, 0.0f);
            lua_pushboolean(L, 1);
            return 1;
        }
        khy::ChargeSettings cs;
        const char* why = nullptr;
        if (!khy::readChargeSettings(L, 1, cs, &why)) return luaL_error(L, "player.charge: %s", why ? why : "a bad charge block");
        m_chargeWind = std::max(0.0f, static_cast<float>(khy::ScriptVM::fieldNumber(L, 1, "wind_extra", 0.0f)));
        m_chargeTwist = std::max(0.0f, static_cast<float>(khy::ScriptVM::fieldNumber(L, 1, "twist_extra", 0.0f)));
        m_charge.emplace(cs);
        lua_pushboolean(L, 1);
        return 1;
    });
    // player.chargeTick(dt, held) -> {charging, held, charge, sweet, windBack, released, tap, force, radius, damage}, or
    // nil without a charge block: one frame of the charge (the button held or not). While charging, the swing or the
    // strike waits in its wind-up, as far back as the charge; on the frame it is let go, released is true with the
    // hit's force, radius and damage shares (times the tool's own numbers).
    vm.registerFunction("player", "chargeTick", [this](lua_State* L) {
        if (!m_charge) return 0;
        const float dt = static_cast<float>(luaL_checknumber(L, 1));
        m_charge->update(dt, lua_toboolean(L, 2) != 0);
        const khy::ChargeState& st = m_charge->state();
        if (m_mannequin) m_mannequin->holdWindUp(st.charging, st.windBack, m_chargeWind, m_chargeTwist);
        khy::pushChargeState(L, st);
        return 1;
    });
    // player.swingClearance(reset) -> {worst = mm, at = s into the swing, frames, inFrames, gripOff = mm the palms were off their grips at worst}: how deep the two-handed tool
    // went into the body (head, neck, trunk, legs) while swinging, since the last reset (true resets after reading).
    // player.gripRolls([n]) -> n: how many rolls round a two-handed tool's handle each palm tries for its best fit within
    // the wrist's range (default 24, one every 15 degrees; the wrist range is the pose check's ArmLimits). Sets it with a number.
    vm.registerFunction("player", "gripRolls", [this](lua_State* L) {
        if (!m_mannequin) return 0;
        if (lua_isnumber(L, 1)) m_mannequin->setGripRolls(static_cast<int>(lua_tointeger(L, 1)));
        lua_pushinteger(L, m_mannequin->gripRolls());
        return 1;
    });
    // player.handsInPiece(reset) -> {worst = mm, part = "right index segment 2", frames, inFrames (over 0.5 mm), fingerUs (mean),
    // fingerUsMax, arm = mm (the deepest an upper arm or forearm went in)}: how deep the hands went into the carried piece as drawn, and the finger wrap's cost, since the last reset.
    vm.registerFunction("player", "handsInPiece", [this](lua_State* L) {
        if (!m_mannequin) return 0;
        const PlayerBody::CarryClearance c = m_mannequin->handsInPiece();
        if (lua_toboolean(L, 1)) m_mannequin->resetHandsInPiece();
        lua_createtable(L, 0, 6);
        lua_pushnumber(L, double(c.worstMm));
        lua_setfield(L, -2, "worst");
        lua_pushlstring(L, c.worstPart.data(), c.worstPart.size());
        lua_setfield(L, -2, "part");
        lua_pushinteger(L, c.frames);
        lua_setfield(L, -2, "frames");
        lua_pushinteger(L, c.inFrames);
        lua_setfield(L, -2, "inFrames");
        lua_pushnumber(L, c.fingerCalls > 0 ? double(c.fingerUs / static_cast<float>(c.fingerCalls)) : double(0.0f));
        lua_setfield(L, -2, "fingerUs");
        lua_pushnumber(L, double(c.fingerUsMax));
        lua_setfield(L, -2, "fingerUsMax");
        lua_pushnumber(L, double(c.armMm));
        lua_setfield(L, -2, "arm");
        return 1;
    });
    vm.registerFunction("player", "swingClearance", [this](lua_State* L) {
        if (!m_mannequin) return 0;
        const PlayerBody::SwingClearance c = m_mannequin->swingClearance();
        if (lua_toboolean(L, 1)) m_mannequin->resetSwingClearance();
        lua_createtable(L, 0, 4);
        lua_pushnumber(L, double(c.worstMm));
        lua_setfield(L, -2, "worst");
        lua_pushnumber(L, double(c.worstAt));
        lua_setfield(L, -2, "at");
        lua_pushinteger(L, c.frames);
        lua_setfield(L, -2, "frames");
        lua_pushinteger(L, c.inFrames);
        lua_setfield(L, -2, "inFrames");
        lua_pushnumber(L, double(c.gripWorstMm));
        lua_setfield(L, -2, "gripOff");
        lua_pushnumber(L, double(c.topOffMm));
        lua_setfield(L, -2, "topOff");
        lua_pushnumber(L, double(c.lowOffMm));
        lua_setfield(L, -2, "lowOff");
        return 1;
    });
    // player.stow(true): the held tool goes on the back, the hands free (to carry); player.stow(false)
    // takes it back into the hands. player.stowed() -> true while it is on the back. D-44.
    // player.holster{slot = "hip" | "hip_left" | "back", swing = true, spring = 22, damping = 2.5, maxAngle = 40,
    // loopBelowTop = 0.06, out = 0.09, tiltOut = 10}: where player.stow(true) puts the tool and, on a hip, how it swings there
    // like keys on a ring (Kees 2026-11-28). Missing fields keep what they were. -> true
    vm.registerFunction("player", "holster", [this](lua_State* L) {
        if (!m_mannequin) return 0;
        luaL_checktype(L, 1, LUA_TTABLE);
        PlayerBody::Holster h = m_mannequin->holster();
        lua_getfield(L, 1, "slot");
        if (lua_isstring(L, -1)) {
            const std::string slot = lua_tostring(L, -1);
            h.slot = slot == "hip" || slot == "hip_right" ? khy::EquipSlot::HipRight : slot == "hip_left" ? khy::EquipSlot::HipLeft : khy::EquipSlot::Back;
        }
        lua_pop(L, 1);
        lua_getfield(L, 1, "swing");
        if (!lua_isnil(L, -1)) h.swing = lua_toboolean(L, -1) != 0;
        lua_pop(L, 1);
        h.spring = static_cast<float>(khy::ScriptVM::fieldNumber(L, 1, "spring", h.spring));
        h.damping = static_cast<float>(khy::ScriptVM::fieldNumber(L, 1, "damping", h.damping));
        h.maxDegrees = static_cast<float>(khy::ScriptVM::fieldNumber(L, 1, "maxAngle", h.maxDegrees));
        h.loopBelowTop = static_cast<float>(khy::ScriptVM::fieldNumber(L, 1, "loopBelowTop", h.loopBelowTop));
        h.out = static_cast<float>(khy::ScriptVM::fieldNumber(L, 1, "out", h.out));
        h.tiltOut = static_cast<float>(khy::ScriptVM::fieldNumber(L, 1, "tiltOut", h.tiltOut));
        m_scriptWorn = khy::interact::Worn{ h.slot == khy::EquipSlot::HipRight ? "hip_right" : h.slot == khy::EquipSlot::HipLeft ? "hip_left" : "back",
                                            h.swing, h.spring, h.damping, h.maxDegrees, h.tiltOut, h.loopBelowTop, h.out };
        m_mannequin->setHolster(h);
        // The editor's "worn" for the held thing wins over the script's (Animation Studio > Holding).
        if (auto* scriptsHere = m_app->getModule<khy::ScriptModule>(); scriptsHere && m_heldModel) applyWorn(scriptsHere->interactionsOfModel(m_heldModel));
        lua_pushboolean(L, 1);
        return 1;
    });
    vm.registerFunction("player", "stow", [this](lua_State* L) {
        if (m_mannequin) m_mannequin->stow(lua_toboolean(L, 1) != 0);
        return 0;
    });
    vm.registerFunction("player", "stowed", [this](lua_State* L) {
        lua_pushboolean(L, m_mannequin && m_mannequin->stowed() ? 1 : 0);
        return 1;
    });
    // player.body() -> the mannequin's model instance (models.*, combat.body: its hurt boxes), or nil.
    // player.heldItem() -> the held item's model instance (combat.wield {placed = true}: its blade), or nil. Task 175b.
    // player.bone(name) -> pos | nil: where a bone of the player's body is drawn (world), e.g. "hand_r", "lowerarm_l",
    // "middle_01_r": tests measure the arms and fingers against the body (Kees 2026-11-30, the carry's flailing arms).
    vm.registerFunction("player", "bone", [this](lua_State* L) {
        const std::optional<glm::vec3> at = bonePosition(luaL_checkstring(L, 1));
        if (at) khy::ScriptVM::pushVec3(L, *at);
        else lua_pushnil(L);
        return 1;
    });
    vm.registerFunction("player", "body", [this](lua_State* L) {
        if (m_mannequin && m_mannequin->instance()) lua_pushinteger(L, static_cast<lua_Integer>(m_mannequin->instance()));
        else lua_pushnil(L);
        return 1;
    });
    // player.holdAdjust(m | nil): a turn of the held item about its handle, in its own space, as 16 numbers
    // (column major; combat.heldAdjust gives it): the weapon's striking side leads the swing (task 196).
    vm.registerFunction("player", "holdAdjust", [this](lua_State* L) {
        glm::mat4 m(1.0f);
        if (lua_istable(L, 1)) {
            for (int i = 0; i < 16; ++i) {
                lua_rawgeti(L, 1, i + 1);
                const lua_Number v = lua_tonumber(L, -1);
                lua_pop(L, 1);
                if (!std::isfinite(v)) return luaL_error(L, "player.holdAdjust: 16 numbers");
                m[i / 4][i % 4] = static_cast<float>(v);
            }
        }
        holdAdjust(m);
        return 0;
    });
    // player.pin({pos, point, forward, up, seconds}) | player.pin(nil [, seconds]): Kees 2026-11-29 (the crowbar wedged
    // in a joint, "socketed grips so the hands stay stuck to it"): the two-handed tool held still with its own point
    // `point` (item space, m) at `pos`, its +Z along `forward` and its +Y toward `up` (as models.aim), eased in over
    // `seconds` (0.25); both hands stay on its grips. nil lets it go back to the hold. player.pinned() -> true once in.
    // One-handed: the hand on its grip; past `reach` m (0.5) from the shoulder the body bows in, at most `bow` degrees (40);
    // `reverse` = true turns the hand 180 degrees round the handle (the back of a hammer: the claw on a nail).
    vm.registerFunction("player", "pin", [this](lua_State* L) {
        if (!m_mannequin) return 0;
        if (!lua_istable(L, 1)) {
            m_mannequin->pinItem(std::nullopt, static_cast<float>(luaL_optnumber(L, 2, 0.25)));
            return 0;
        }
        const glm::vec3 pos = khy::ScriptVM::fieldVec3(L, 1, "pos", glm::vec3(NAN));
        const glm::vec3 point = khy::ScriptVM::fieldVec3(L, 1, "point", glm::vec3(0.0f));
        glm::vec3 fwd = khy::ScriptVM::fieldVec3(L, 1, "forward", glm::vec3(0.0f, 0.0f, 1.0f));
        const glm::vec3 up = khy::ScriptVM::fieldVec3(L, 1, "up", glm::vec3(0.0f, 1.0f, 0.0f));
        const float seconds = static_cast<float>(khy::ScriptVM::fieldNumber(L, 1, "seconds", 0.25));
        if (!std::isfinite(pos.x + pos.y + pos.z) || !std::isfinite(point.x + point.y + point.z) || glm::length(fwd) < 1e-5f || !std::isfinite(seconds))
            return luaL_error(L, "player.pin: pos (Vec), forward (not zero), point and seconds must be numbers");
        fwd = glm::normalize(fwd);
        glm::vec3 x = glm::cross(up, fwd);
        if (glm::length(x) < 1e-5f) x = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), fwd);
        if (glm::length(x) < 1e-5f) x = glm::vec3(1.0f, 0.0f, 0.0f);
        x = glm::normalize(x);
        const glm::vec3 y = glm::cross(fwd, x);
        glm::mat4 m(1.0f);
        m[0] = glm::vec4(x, 0.0f);
        m[1] = glm::vec4(y, 0.0f);
        m[2] = glm::vec4(fwd, 0.0f);
        m[3] = glm::vec4(pos - glm::mat3(m) * point, 1.0f);
        const float reach = static_cast<float>(khy::ScriptVM::fieldNumber(L, 1, "reach", 0.5));
        const float bow = static_cast<float>(khy::ScriptVM::fieldNumber(L, 1, "bow", 40.0));
        m_mannequin->pinItem(m, seconds, std::isfinite(reach) ? reach : 0.5f, std::isfinite(bow) ? bow : 40.0f, pos,
                               khy::ScriptVM::fieldBool(L, 1, "reverse", false));
        return 0;
    });
    vm.registerFunction("player", "pinned", [this](lua_State* L) {
        lua_pushboolean(L, m_mannequin && m_mannequin->itemPinned());
        return 1;
    });
    vm.registerFunction("player", "heldItem", [this](lua_State* L) {
        if (m_mannequin && m_mannequin->heldInstance()) lua_pushinteger(L, static_cast<lua_Integer>(m_mannequin->heldInstance()));
        else lua_pushnil(L);
        return 1;
    });
    // player.held() -> the held item's top and the middle of its head (where a torch's fire
    // burns) as Vecs, and how far it is raised (0 at the side .. 1 carried up); nil when nothing is
    // held. Read in a script's update it is where the body put it LAST frame: use player.onHeld to
    // move things with it.
    vm.registerFunction("player", "held", [this](lua_State* L) {
        const std::optional<glm::vec3> top = heldTop(), head = heldHead();
        if (!top || !head) {
            lua_pushnil(L);
            return 1;
        }
        khy::ScriptVM::pushVec3(L, *top);
        khy::ScriptVM::pushVec3(L, *head);
        lua_pushnumber(L, static_cast<lua_Number>(m_mannequin ? m_mannequin->heldRaise() : 0.0f));
        return 3;
    });
    // player.onHeld(fn): fn(top, head, raise) every frame something is held, right after the body
    // has put it in the hand (task 133k: a flame moved from the script's update lagged a frame
    // behind the torch). player.onHeld(nil) stops it.
    vm.registerFunction("player", "onHeld", [this](lua_State* L) {
        auto* scriptsHere = m_app->getModule<khy::ScriptModule>();
        if (!scriptsHere) return 0;
        if (m_onHeldRef) scriptsHere->vm().unref(m_onHeldRef);
        m_onHeldRef = 0;
        if (lua_isnoneornil(L, 1)) return 0;
        luaL_checktype(L, 1, LUA_TFUNCTION);
        m_onHeldRef = scriptsHere->vm().ref(L, 1);
        m_onHeldSource = scriptsHere->vm().currentSource();
        return 0;
    });
    // player.steer(dir [, {slow = true} or {fast = true}, toWall = true, upTo = m]): walks (or sprints, fast) him that way while the stick is idle;
    // player.steer(nil) stops.
    vm.registerFunction("player", "steer", [this](lua_State* L) {
        if (lua_isnoneornil(L, 1)) {
            steer(std::nullopt);
            return 0;
        }
        const glm::vec3 dir = khy::ScriptVM::toVec3(L, 1, glm::vec3(0.0f));
        if (!std::isfinite(dir.x) || !std::isfinite(dir.y) || !std::isfinite(dir.z)) return luaL_error(L, "player.steer: dir must be a Vec");
        bool slow = false, fast = false, toWall = false;
        float upTo = -1.0f;
        if (lua_istable(L, 2)) {
            lua_getfield(L, 2, "slow");
            slow = lua_toboolean(L, -1);
            lua_pop(L, 1);
            lua_getfield(L, 2, "fast");
            fast = lua_toboolean(L, -1);
            lua_pop(L, 1);
            lua_getfield(L, 2, "toWall"); // a run meant to meet a wall (a wall slap test): no spawn-guard look ahead
            toWall = lua_toboolean(L, -1);
            lua_pop(L, 1);
            lua_getfield(L, 2, "upTo"); // the run ends this far ahead (m, a route's next point): only that much must be free
            if (lua_isnumber(L, -1)) upTo = std::max(0.0f, static_cast<float>(lua_tonumber(L, -1)));
            lua_pop(L, 1);
        }
        // Spawn guard (test runs): a scripted run must have room, runClear (8 m) free ahead (CB jumpfollow ran into a wall).
        if (!toWall && m_loco && m_rigid && khy::spawnguard::enabled()) {
            const khy::RigidWorld::CharacterDesc body;
            khy::SpawnShape shape;
            shape.what = "scripted run";
            shape.name = name();
            shape.half = glm::vec3(body.radius, 0.5f * body.height, body.radius);
            // G120 part 2 (BUILD 20392d736, walk_demo's 0.6 m crawl: "faces a wall 0.5 m ahead" on every step in, exit 3):
            // the look ahead goes at the height of the capsule the body has now, or of the one it takes for the low gap it
            // is walking into. The rock over a crawl's mouth is no wall to a body that goes under it.
            // KHY_OPTION_GUARD_POSTURE=off: the standing capsule always (before).
            static const bool byPosture = [] {
                const char* v = std::getenv("KHY_OPTION_GUARD_POSTURE");
                return !(v && std::string(v) == "off");
            }();
            if (byPosture) {
                const khy::RigidWorld& world = m_rigid->world();
                float height = std::min(body.height, world.characterHeight(m_player));
                if (m_ceiling < height) height = std::min(height, khy::postureCapsule(khy::choosePosture(m_ceiling, lowGap), m_ceiling, lowGap));
                // Round 3 (BUILD 149e44c85: still 2 bad steps at z -74.60 and -74.71, standing, before the body's own rays
                // reach the crawl's mouth 0.9 m ahead; the guard looks 8 m ahead): a body that takes its posture by itself
                // goes under anything its lowest posture fits under, so the guard looks at that capsule's height.
                static const bool proneOn = [] {
                    const char* v = std::getenv("KHY_OPTION_PRONE");
                    return !(v && std::string(v) == "off");
                }();
                if (autoPostureNow()) {
                    const khy::LowGapPosture lowest = lowGap.prone && proneOn ? khy::LowGapPosture::Prone : khy::LowGapPosture::Crawl;
                    height = std::min(height, khy::postureCapsule(lowest, m_ceiling, lowGap));
                }
                const float radius = std::min(body.radius, world.characterRadius(m_player));
                shape.half = glm::vec3(radius, 0.5f * height, radius);
            }
            shape.round = true; // its capsule: no square corners
            shape.centre = m_rigid->world().characterPosition(m_player) + glm::vec3(0.0f, shape.half.y, 0.0f);
            shape.facing = dir;
            // Not the cart being pushed and what rides in it (roomIgnore): kinematic, right ahead of him, it was 'a wall
            // 0.0 m ahead' on every barrow walk (BUILD 322e12fe7: 1366 'faces a wall' in the barrow scenario, G334/G336).
            khy::spawnguard::guardRun(m_rigid->world(), shape, m_roomIgnore, upTo);
        }
        steer(dir, slow, fast);
        return 0;
    });
    // player.push(velocity): a shove on top of the walk (m/s, horizontal; fades in about a quarter second), facing
    // kept: a bounce back off a wall (Chaos Buddies' wall slap), a knock.
    vm.registerFunction("player", "push", [this](lua_State* L) {
        const glm::vec3 v = khy::ScriptVM::toVec3(L, 1, glm::vec3(0.0f));
        if (!std::isfinite(v.x) || !std::isfinite(v.z)) return luaL_error(L, "player.push: velocity must be a Vec");
        if (m_loco) m_loco->push(v);
        return 0;
    });
    // player.stopRise(): takes the upward speed away and keeps the walk's speed (G540: Chaos Buddies' rubble guard stops a
    // throw off loose pieces with it; player.teleport to the same spot did that too, but stopped the run dead).
    vm.registerFunction("player", "stopRise", [this](lua_State*) {
        if (m_loco) m_loco->stopRise();
        return 0;
    });
    // player.stand(feet, facing [, {seconds = 1.5}]): walks him to `feet` (a few slow steps) and turns him on the spot
    // to face `facing`; player.stand(nil) lets go. player.standing() -> nil | "walking" | "turning" | "there".
    vm.registerFunction("player", "stand", [this](lua_State* L) {
        if (lua_isnoneornil(L, 1)) {
            m_walkUp.reset();
            return 0;
        }
        WalkUp w;
        w.feet = khy::ScriptVM::toVec3(L, 1, glm::vec3(0.0f));
        glm::vec3 f = khy::ScriptVM::toVec3(L, 2, glm::vec3(0.0f, 0.0f, -1.0f));
        f.y = 0.0f;
        if (!std::isfinite(w.feet.x) || !std::isfinite(w.feet.z) || glm::dot(f, f) < 1e-6f || !std::isfinite(f.x) || !std::isfinite(f.z))
            return luaL_error(L, "player.stand: feet and a flat facing Vec");
        w.facing = glm::normalize(f);
        w.walkLeft = lua_istable(L, 3) ? std::max(0.1f, khy::ScriptVM::fieldNumber(L, 3, "seconds", 1.5f)) : 1.5f;
        m_walkUp = w;
        return 0;
    });
    vm.registerFunction("player", "standing", [this](lua_State* L) {
        if (!m_walkUp) return 0;
        lua_pushstring(L, m_walkUp->there ? "there" : (m_walkUp->arrived ? "turning" : "walking"));
        return 1;
    });
    // player.jump(): jumps (or vaults or climbs, whatever the way ahead offers) as the jump button does (task 122d's tour).
    vm.registerFunction("player", "jump", [this](lua_State* L) {
        // player.jump{hold = seconds} (task 241): the button held that long, for a standing squat jump or a running
        // long jump (the films; a tap otherwise).
        m_jumpQueued = true;
        m_jumpHoldLeft = lua_istable(L, 1) ? std::max(0.0f, khy::ScriptVM::fieldNumber(L, 1, "hold", 0.0f)) : 0.0f;
        return 0;
    });
    // player.jumpCharge() -> load 0..1, kind ("tap", "squat" or "leap"), or nil when no jump is winding up: the hold of the
    // jump button as it charges, for a game's charge bar (Kees 10 Dec, CB: "add a charge bar").
    vm.registerFunction("player", "jumpCharge", [this](lua_State* L) {
        float load = 0.0f;
        const char* kind = nullptr;
        if (!jumpCharge(load, kind)) return 0;
        lua_pushnumber(L, double(load));
        lua_pushstring(L, kind);
        return 2;
    });
    // player.captureMouse([on]) -> was it captured: on = the mouse turns the camera (the cursor hidden),
    // off = a free cursor for clicking a panel (the shop, M7). A click in the view takes it back as usual.
    vm.registerFunction("player", "captureMouse", [this](lua_State* L) {
        const bool was = m_captured;
        if (!lua_isnone(L, 1)) setCaptured(lua_toboolean(L, 1) != 0);
        lua_pushboolean(L, was);
        return 1;
    });
    // player.crouch(on): crouch (true) or stand where there is room (false), as the crouch button toggles it.
    // player.crouch() alone -> whether the crouch is on (what one press of the button switches).
    vm.registerFunction("player", "crouch", [this](lua_State* L) {
        if (lua_isnone(L, 1)) {
            lua_pushboolean(L, m_crouchToggle);
            return 1;
        }
        m_crouchToggle = lua_toboolean(L, 1);
        return 0;
    });
    // player.speedScale([x]) -> x: how fast the player moves, 0.1 .. 1 of normal (Chaos Buddies: a
    // carried crate makes you slower). No argument: just returns it.
    // player.carry(size [, color [, draw = true]]): a crate (a `size` m cube) carried in both arms in front of the
    // chest, drawn by the player and locked to the body, hands on its sides (Chaos Buddies: a physics
    // crate spun in the hands). player.carry(nil) lets go; player.carry() -> its centre (world) or nil.
    vm.registerFunction("player", "carry", [this](lua_State* L) {
        if (lua_gettop(L) == 0) {
            if (m_carrySize <= 0.0f) return 0;
            khy::ScriptVM::pushVec3(L, carryCentre());
            return 1;
        }
        if (lua_isnil(L, 1)) carry(0.0f);
        else carry(float(luaL_checknumber(L, 1)), khy::ScriptVM::toVec3(L, 2, glm::vec3(0.78f, 0.3f, 0.22f)), lua_isnoneornil(L, 3) || lua_toboolean(L, 3));
        return 0;
    });
    // player.carryHold([height [, gap]]) -> height, gap: where player.carry holds its crate: its middle `height` m above the
    // feet, its back face `gap` m in front of the body (G325, Kees: carried lower, as a person holds a box with the arms
    // hanging). Left out, the setting now. The arms reach for the crate wherever it is.
    vm.registerFunction("player", "carryHold", [this](lua_State* L) {
        if (lua_isnumber(L, 1)) m_carryHeight = std::clamp(float(lua_tonumber(L, 1)), 0.3f, 2.0f);
        if (lua_isnumber(L, 2)) m_carryGap = std::clamp(float(lua_tonumber(L, 2)), 0.0f, 0.6f);
        lua_pushnumber(L, double(m_carryHeight));
        lua_pushnumber(L, double(m_carryGap));
        return 2;
    });
    // player.freeMouse(on): true shows the mouse pointer for a menu (the computer's cards take
    // clicks) and stops mouse look; false gives the mouse back to the camera if it had it before.
    vm.registerFunction("player", "freeMouse", [this](lua_State* L) {
        const bool on = lua_toboolean(L, 1) != 0;
        if (on && !m_mouseFreed) {
            m_mouseFreed = true;
            m_recaptureAfterMenu = m_captured;
            if (m_captured) setCaptured(false);
        } else if (!on && m_mouseFreed) {
            m_mouseFreed = false;
            if (m_recaptureAfterMenu) setCaptured(true);
            m_recaptureAfterMenu = false;
        }
        return 0;
    });
    // player.faceWay(dir): this frame the body keeps facing `dir` (a Vec, flat) while it walks any way: backward and
    // sideways steps instead of turning round (Kees 2026-12-03, KD: pulling the wheelbarrow back). Call it every frame.
    // player.faceWay(dir, true): only while the stick points back from `dir`, within 45 degrees (otherwise it turns as ever).
    vm.registerFunction("player", "faceWay", [this](lua_State* L) {
        faceWay(lua_isnoneornil(L, 1) ? glm::vec3(0.0f) : khy::ScriptVM::toVec3(L, 1), lua_toboolean(L, 2) != 0);
        return 0;
    });
    // player.noJump([on]) -> on: the jump button (and player.jump) does nothing while on, for a game that gives Jump another
    // job for a while: Kreative Destruction's wheelbarrow, where Jump lets go of the handles (BUILD Round 7b, 2026-12-02: the
    // jump on the same press carried the pusher over the handles onto the barrow's back). Without on, the setting now.
    vm.registerFunction("player", "noJump", [this](lua_State* L) {
        if (lua_gettop(L) >= 1) m_noJump = lua_toboolean(L, 1) != 0;
        lua_pushboolean(L, m_noJump);
        return 1;
    });
    // player.traversal([on]) -> on: vaults, climbs onto tops and ledge grabs (Locomotion's sensors) on or off; jumps stay.
    // Off while carrying (Kreative Destruction, Kees 2026-12-15: "if you're holding something, you should not be able to
    // vault"). Without on, the setting now.
    vm.registerFunction("player", "traversal", [this](lua_State* L) {
        if (lua_gettop(L) >= 1 && m_loco) {
            const bool on = lua_toboolean(L, 1) != 0;
            khy::Locomotion::Settings& ls = m_loco->settings();
            if (!on && !m_traversalOff) {
                m_traversalSaved = { ls.walkSensor.maxHeight, ls.sprintSensor.maxHeight, ls.airSensor.maxHeight };
                ls.walkSensor.maxHeight = ls.sprintSensor.maxHeight = ls.airSensor.maxHeight = 0.0f;
                m_traversalOff = true;
            } else if (on && m_traversalOff) {
                ls.walkSensor.maxHeight = m_traversalSaved[0];
                ls.sprintSensor.maxHeight = m_traversalSaved[1];
                ls.airSensor.maxHeight = m_traversalSaved[2];
                m_traversalOff = false;
            }
        }
        lua_pushboolean(L, !m_traversalOff);
        return 1;
    });
    // player.noVault([on]) -> on: no vault, climb or hang while on (Jump still jumps): Chaos Buddies' crate in both hands
    // (Kees 15 Dec 23:36: "you need to release that to vault"). Without on, the setting now.
    vm.registerFunction("player", "noVault", [this](lua_State* L) {
        if (lua_gettop(L) >= 1) {
            m_noVault = lua_toboolean(L, 1) != 0;
            if (m_loco) m_loco->settings().traverse = !m_noVault;
        }
        lua_pushboolean(L, m_noVault);
        return 1;
    });
    // player.still([on]) -> on: the sticks and jump drive something else (Chaos Buddies' shop menu, Kees 2026-12-08: the
    // stick picking cards walked him and A vaulted him over the computer): he stands still and does not jump, vault or crouch;
    // the camera still turns. Without on, the setting now.
    vm.registerFunction("player", "still", [this](lua_State* L) {
        if (lua_gettop(L) >= 1) m_controlsTaken = lua_toboolean(L, 1) != 0;
        lua_pushboolean(L, m_controlsTaken);
        return 1;
    });
    // player.jumpFeel([{height, rise, fall, shortHop, chargeS, chargeBoost, tapS, leapSpeed, squatSpeed, leapUp, leapForward, leapChargeS,
    // leapChargeForward, leapChargeUp, skipS, chargeMoving, tapOnRelease}]) -> that
    // table now: the jump's height (m, held) and the gravity going up (button held), past the top, and going up with the
    // button let go; the charged jump (standing hold), the tap and the running leap. The height stays whatever rise is: a
    // heavier rise only takes off faster, so the jump spends less time in the air (CB game feel 2026-12-06). Every player.
    vm.registerFunction("player", "jumpFeel", [this](lua_State* L) {
        if (lua_istable(L, 1)) {
            auto num = [&](const char* k, float& v, float lo, float hi) {
                lua_getfield(L, 1, k);
                if (lua_isnumber(L, -1)) {
                    const float x = static_cast<float>(lua_tonumber(L, -1));
                    if (std::isfinite(x)) v = std::clamp(x, lo, hi);
                }
                lua_pop(L, 1);
            };
            JumpFeelSetting j = g_jumpFeel;
            if (j.height <= 0.0f && m_loco) { // first call: start from this player's walk
                const auto& ls = m_loco->settings();
                const float g = m_rigid ? std::abs(m_rigid->world().gravity().y) : 9.81f;
                j.rise = ls.riseGravity; j.fall = ls.fallGravity; j.shortHop = ls.shortHopGravity;
                j.height = ls.jumpSpeed * ls.jumpSpeed / (2.0f * g * std::max(j.rise, 0.1f));
            }
            num("height", j.height, 0.1f, 5.0f);
            num("rise", j.rise, 0.2f, 5.0f);
            num("fall", j.fall, 0.2f, 6.0f);
            num("shortHop", j.shortHop, 0.2f, 6.0f);
            num("chargeS", j.chargeS, 0.1f, 3.0f);
            num("chargeBoost", j.chargeBoost, 0.0f, 1.5f);
            num("tapS", j.tapS, 0.03f, 0.5f);
            num("leapSpeed", j.leapSpeed, 0.5f, 10.0f);
            num("squatSpeed", j.squatSpeed, 0.0f, 10.0f);
            num("leapUp", j.leapUp, 0.2f, 2.0f);
            num("leapForward", j.leapForward, 0.5f, 3.0f);
            num("leapChargeS", j.leapChargeS, 0.1f, 3.0f);
            num("leapChargeForward", j.leapChargeFwd, 0.0f, 2.0f);
            num("leapChargeUp", j.leapChargeUp, 0.0f, 1.5f);
            num("skipS", j.skipS, 0.02f, 0.5f);
            lua_getfield(L, 1, "chargeMoving");
            if (lua_isboolean(L, -1)) j.chargeMoving = lua_toboolean(L, -1) ? 1 : 0;
            lua_pop(L, 1);
            lua_getfield(L, 1, "tapOnRelease");
            if (lua_isboolean(L, -1)) j.tapOnRelease = lua_toboolean(L, -1) ? 1 : 0;
            lua_pop(L, 1);
            j.gen = g_jumpFeel.gen + 1;
            g_jumpFeel = j;
            applyJumpFeel();
        }
        lua_createtable(L, 0, 17);
        const auto& ls = m_loco ? m_loco->settings() : khy::Locomotion::Settings{};
        const float g = m_rigid ? std::abs(m_rigid->world().gravity().y) : 9.81f;
        lua_pushnumber(L, double(ls.jumpSpeed * ls.jumpSpeed / (2.0f * g * std::max(ls.riseGravity, 0.1f))));
        lua_setfield(L, -2, "height");
        lua_pushnumber(L, double(ls.riseGravity));
        lua_setfield(L, -2, "rise");
        lua_pushnumber(L, double(ls.fallGravity));
        lua_setfield(L, -2, "fall");
        lua_pushnumber(L, double(ls.shortHopGravity));
        lua_setfield(L, -2, "shortHop");
        lua_pushnumber(L, double(ls.squatTime));
        lua_setfield(L, -2, "chargeS");
        lua_pushnumber(L, double(ls.squatBoost));
        lua_setfield(L, -2, "chargeBoost");
        lua_pushnumber(L, double(ls.holdAfter));
        lua_setfield(L, -2, "tapS");
        lua_pushnumber(L, double(ls.longJumpMinSpeed));
        lua_setfield(L, -2, "leapSpeed");
        lua_pushnumber(L, double(ls.squatMaxSpeed));
        lua_setfield(L, -2, "squatSpeed");
        lua_pushnumber(L, double(ls.longJumpUp));
        lua_setfield(L, -2, "leapUp");
        lua_pushnumber(L, double(ls.longJumpForward));
        lua_setfield(L, -2, "leapForward");
        lua_pushnumber(L, ls.longCharge ? double(ls.longChargeTime) : 0.0);
        lua_setfield(L, -2, "leapChargeS");
        lua_pushnumber(L, double(ls.longChargeForward));
        lua_setfield(L, -2, "leapChargeForward");
        lua_pushnumber(L, double(ls.longChargeUp));
        lua_setfield(L, -2, "leapChargeUp");
        lua_pushnumber(L, double(ls.skipWindup));
        lua_setfield(L, -2, "skipS");
        lua_pushboolean(L, ls.quickJumpSpeed <= 0.0f);
        lua_setfield(L, -2, "chargeMoving");
        lua_pushboolean(L, ls.tapOnRelease);
        lua_setfield(L, -2, "tapOnRelease");
        return 1;
    });
    // player.strideFeel([{runRateMin}]) -> {runRateMin, walk, jog, sprint, walkAt, jogAt, sprintAt}: the run's least play
    // rate (PlayerBody::Weight::runRateMin: running, the jog and sprint clips play no slower than this share of their own
    // pace; what is still too long comes out of the steps), and what the body measured: m/s each clip's own stride covers
    // (walk, jog, sprint; 0 before the body loads) and the controller speed each is blended in at. Every player.
    vm.registerFunction("player", "strideFeel", [this](lua_State* L) {
        if (lua_istable(L, 1)) {
            lua_getfield(L, 1, "runRateMin");
            if (lua_isnumber(L, -1)) {
                const float x = static_cast<float>(lua_tonumber(L, -1));
                if (std::isfinite(x)) g_runRateMin = std::clamp(x, 0.5f, 1.5f);
            }
            lua_pop(L, 1);
            lua_getfield(L, 1, "natural");
            if (!lua_isnil(L, -1)) g_naturalPace = lua_toboolean(L, -1) ? 1 : 0;
            lua_pop(L, 1);
            lua_getfield(L, 1, "stairGait");
            if (!lua_isnil(L, -1)) g_stairGait = lua_toboolean(L, -1) ? 1 : 0;
            lua_pop(L, 1);
            lua_getfield(L, 1, "stairPace");
            if (!lua_isnil(L, -1)) g_stairPace = lua_toboolean(L, -1) ? 1 : 0;
            lua_pop(L, 1);
        }
        lua_createtable(L, 0, 8);
        lua_pushboolean(L, g_naturalPace >= 0 ? g_naturalPace == 1 : (m_mannequin && m_mannequin->weight().naturalPace));
        lua_setfield(L, -2, "natural");
        lua_pushboolean(L, g_stairGait >= 0 ? g_stairGait == 1 : (!m_mannequin || m_mannequin->weight().stairGait));
        lua_setfield(L, -2, "stairGait");
        lua_pushboolean(L, g_stairPace != 0);
        lua_setfield(L, -2, "stairPace");
        const PlayerBody* b = m_mannequin.get();
        lua_pushnumber(L, g_runRateMin > 0.0f ? double(g_runRateMin) : (b ? double(b->weight().runRateMin) : double(PlayerBody::Weight{}.runRateMin)));
        lua_setfield(L, -2, "runRateMin");
        const char* names[] = { "walk", "jog", "sprint" };
        const char* ats[] = { "walkAt", "jogAt", "sprintAt" };
        for (int k = 1; k <= 3; ++k) {
            lua_pushnumber(L, b ? double(b->strideSpeed(k)) : double(0.0f));
            lua_setfield(L, -2, names[k - 1]);
            lua_pushnumber(L, b ? double(b->strideBlendAt(k)) : double(0.0f));
            lua_setfield(L, -2, ats[k - 1]);
        }
        return 1;
    });
    // player.handsReach([{bow, lean, speed, slack}]) -> {bow, lean, speed, slack, short, leaned, bowed}: how the body reaches a cart's
    // grips (handsOn) the arms are short of (PlayerModule::HandsReach, G335): below the shoulders it bows from the waist up
    // to `bow` degrees (35), above them (a barrow tipped over a skip's rim) the whole body leans from the ankles up to
    // `lean` degrees (35; 0 = bow only, as before), both eased at `speed` degrees a second (90), `slack` m (0.02) short
    // of a straight arm. Fields left out stay; this player. `short`: m the grips stood past reach last frame after that
    // (PlayerModule::handsShort; 0 = in reach): step closer while it is over a few cm.
    // `leaned`/`bowed`: degrees drawn last frame (proof logs).
    vm.registerFunction("player", "handsReach", [this](lua_State* L) {
        HandsReach& hr = m_handsReach;
        if (lua_istable(L, 1)) {
            const auto field = [L](const char* name, float& out, float lo, float hi) {
                lua_getfield(L, 1, name);
                if (lua_isnumber(L, -1)) {
                    const float x = static_cast<float>(lua_tonumber(L, -1));
                    if (std::isfinite(x)) out = std::clamp(x, lo, hi);
                }
                lua_pop(L, 1);
            };
            field("bow", hr.bow, 0.0f, 80.0f);
            field("lean", hr.lean, 0.0f, 50.0f);
            field("speed", hr.speed, 1.0f, 720.0f);
            field("slack", hr.slack, 0.0f, 0.3f);
        }
        lua_createtable(L, 0, 4);
        lua_pushnumber(L, double(hr.bow));
        lua_setfield(L, -2, "bow");
        lua_pushnumber(L, double(hr.lean));
        lua_setfield(L, -2, "lean");
        lua_pushnumber(L, double(hr.speed));
        lua_setfield(L, -2, "speed");
        lua_pushnumber(L, double(hr.slack));
        lua_setfield(L, -2, "slack");
        lua_pushnumber(L, double(m_handsShort));
        lua_setfield(L, -2, "short");
        lua_pushnumber(L, m_mannequin ? double(m_mannequin->leanNow()) : double(0.0f));
        lua_setfield(L, -2, "leaned");
        lua_pushnumber(L, m_mannequin ? double(m_mannequin->bendNow()) : double(0.0f));
        lua_setfield(L, -2, "bowed");
        return 1;
    });
    // player.footSlide() -> steps, meanCm, worstCm, totalCm: how far a planted foot travelled over the ground per plant, since
    // the start (the body measures it only with KHY_ANIM_STATS=1: 0 steps otherwise; nil without the body). For proofs: the
    // difference of two readings is one stretch's slide (totalCm / steps).
    vm.registerFunction("player", "footSlide", [this](lua_State* L) {
        if (!m_mannequin) return 0; // (measured only with KHY_ANIM_STATS=1: 0 steps otherwise)
        const khy::CharacterIk::SlideStats& st = m_mannequin->ik().footSlide();
        lua_pushinteger(L, st.steps);
        lua_pushnumber(L, st.meanCm);
        lua_pushnumber(L, st.worstCm);
        lua_pushnumber(L, st.totalCm);
        return 4;
    });
    // player.interactLook([metres]) -> metres: how much the camera looking at a thing counts when choosing what you would use
    // (the shared interaction system's Tuning::lookWeight; 0, the default, only the distance and the body's facing). Chaos
    // Buddies: the item you look at wins over the nearest one (G582).
    vm.registerFunction("player", "interactLook", [this](lua_State* L) {
        auto* inter = m_app ? m_app->getModule<khy::InteractionModule>() : nullptr;
        if (!inter) return 0;
        khy::Interactables::Tuning t = inter->things().tuning();
        if (lua_gettop(L) >= 1) {
            t.lookWeight = std::max(0.0f, static_cast<float>(luaL_checknumber(L, 1)));
            inter->things().setTuning(t);
        }
        lua_pushnumber(L, lua_Number(t.lookWeight));
        return 1;
    });
    // player.speedScale([x]) -> x: walking, running, sprinting and crouching x times their usual speed (Kreative Destruction's
    // speed stat, D-50; Chaos Buddies' crates slow you); 1 = as made. Without x, the scale now. {sprint = false} as well: the
    // sprint button runs at the run's pace (CB G564: no running with a crate in your arms); {sprint = true} gives it back.
    vm.registerFunction("player", "speedScale", [this](lua_State* L) {
        if (lua_gettop(L) >= 1) {
            const float k = static_cast<float>(luaL_checknumber(L, 1));
            if (!std::isfinite(k) || k <= 0.0f) return luaL_error(L, "player.speedScale: needs a number above 0");
            setSpeedScale(k);
        }
        if (lua_istable(L, 2)) {
            lua_getfield(L, 2, "sprint");
            if (lua_isboolean(L, -1)) setSprintAllowed(lua_toboolean(L, -1) != 0);
            lua_pop(L, 1);
        }
        lua_pushnumber(L, lua_Number(m_speedScale));
        return 1;
    });
    // player.grip() -> "hang" | "climb" | "vault" | "leap" | "wallrun", edge height | nil: what the hands hold, and how high.
    vm.registerFunction("player", "grip", [this](lua_State* L) {
        const char* g = gripState();
        if (!g) {
            lua_pushnil(L);
            return 1;
        }
        lua_pushstring(L, g);
        lua_pushnumber(L, lua_Number(gripEdge()));
        return 2;
    });
    // player.slide() -> "slide" | "slidejump" | nil: sliding (crouch while sprinting), or in the air
    // after jumping out of a slide (CB 1.33, slide slaps).
    vm.registerFunction("player", "slide", [this](lua_State* L) {
        const char* s = slideState();
        if (s) lua_pushstring(L, s);
        else lua_pushnil(L);
        return 1;
    });
    // player.down([on]) -> on: knocked out (no move, jump or climb input) while true.
    vm.registerFunction("player", "down", [this](lua_State* L) {
        if (lua_gettop(L) >= 1) setDown(lua_toboolean(L, 1));
        lua_pushboolean(L, down());
        return 1;
    });
    // player.loseGrip() -> true when the hands let go (and the body falls).
    vm.registerFunction("player", "loseGrip", [this](lua_State* L) {
        lua_pushboolean(L, loseGrip());
        return 1;
    });
    // player.balance() -> {sep, off, bad, crossed} | nil (no mannequin): the body as drawn (PlayerBody::Balance). sep m between the
    // feet across the body (below 0: crossed), off m the centre of mass outside the feet standing still, bad s either has lasted.
    vm.registerFunction("player", "balance", [this](lua_State* L) {
        if (!m_mannequin) return 0;
        const PlayerBody::Balance& b = m_mannequin->balance();
        lua_createtable(L, 0, 4);
        lua_pushnumber(L, static_cast<lua_Number>(b.sep));
        lua_setfield(L, -2, "sep");
        lua_pushnumber(L, static_cast<lua_Number>(b.off));
        lua_setfield(L, -2, "off");
        lua_pushnumber(L, static_cast<lua_Number>(b.badFor));
        lua_setfield(L, -2, "bad");
        lua_pushboolean(L, b.crossed);
        lua_setfield(L, -2, "crossed");
        return 1;
    });
    vm.registerFunction("player", "facing", [this](lua_State* L) {
        khy::ScriptVM::pushVec3(L, m_loco->facing());
        return 1;
    });
    registerGesturesLua();
}

void PlayerModule::steer(std::optional<glm::vec3> dir, bool slow, bool fast) {
    if (dir) {
        dir->y = 0.0f;
        const float len = glm::length(*dir);
        if (len > 1.0f) *dir /= len;
    }
    m_steer = dir;
    m_steerSlow = slow;
    m_steerFast = fast && !slow;
}

glm::vec3 PlayerModule::position() const { return m_loco ? m_rigid->world().characterPosition(m_player) : spawn; }

void PlayerModule::holdAdjust(const glm::mat4& itemSpace) {
    if (m_mannequin) m_mannequin->setHeldAdjust(itemSpace);
}

const char* PlayerModule::gripState() const {
    if (!m_loco) return nullptr;
    switch (m_loco->state()) {
    case khy::Locomotion::State::Hang: return "hang";
    case khy::Locomotion::State::Climb: return "climb";
    case khy::Locomotion::State::Vault: return "vault";
    case khy::Locomotion::State::Leap: return "leap";
    case khy::Locomotion::State::WallRun: return "wallrun";
    default: return nullptr;
    }
}

float PlayerModule::gripEdge() const {
    if (!m_loco) return 0.0f;
    switch (m_loco->state()) {
    case khy::Locomotion::State::Hang: return m_loco->hangEdge().y;
    case khy::Locomotion::State::Climb:
    case khy::Locomotion::State::Vault: return m_loco->lastObstacle().target.y; // the top it goes onto or over
    case khy::Locomotion::State::Leap: return m_loco->leapTo().y + m_loco->settings().hangReach;
    case khy::Locomotion::State::WallRun: return position().y + m_loco->settings().hangReach;
    default: return 0.0f;
    }
}

bool PlayerModule::jumpCharge(float& load, const char*& kind) const {
    if (!m_loco || !m_loco->windup().active()) return false;
    const auto& w = m_loco->windup();
    using JK = khy::Locomotion::JumpKind;
    load = std::clamp(w.load, 0.0f, 1.0f);
    kind = w.kind == JK::Standing ? "squat" : w.kind == JK::Long ? "leap" : "tap";
    return true;
}

const char* PlayerModule::slideState() const {
    if (!m_loco) return nullptr;
    if (m_loco->sliding()) return "slide";
    return m_slideJumpAir ? "slidejump" : nullptr;
}

std::optional<glm::vec3> PlayerModule::bonePosition(const std::string& want) const {
    auto* models = m_app ? m_app->getModule<khy::ModelModule>() : nullptr;
    const auto inst = m_mannequin ? m_mannequin->instance() : 0;
    const khy::ModelData* d = models && inst ? models->model(models->instanceModel(inst)) : nullptr;
    int bone = d ? d->findBone(want) : -1;
    if (d && bone < 0) { // the rig's own names (mixamorig:RightHand...) by their canonical name (hand_r)
        const std::string canonical = khy::canonicalBoneName(want);
        for (size_t b = 0; b < d->bones.size() && bone < 0; ++b)
            if (khy::canonicalBoneName(d->bones[b].name) == canonical) bone = int(b);
    }
    if (bone < 0) return std::nullopt;
    const std::vector<glm::mat4> world = models->boneWorld(inst);
    if (size_t(bone) >= world.size()) return std::nullopt;
    return glm::vec3(models->transform(inst) * world[size_t(bone)][3]); // boneWorld is in the model's space
}

glm::vec3 PlayerModule::carryFace(int side) const {
    return m_mannequin ? m_mannequin->carryFace(side) : glm::vec3(0.0f);
}

void PlayerModule::carryHands(int n) {
    if (m_mannequin) m_mannequin->carryHands(n);
}

void PlayerModule::carryRegrip() {
    if (m_mannequin) m_mannequin->carryRegrip();
}

void PlayerModule::carryHoldTurn(const std::optional<glm::quat>& turn) {
    if (m_mannequin) m_mannequin->carryHoldTurn(turn);
}

void PlayerModule::carryBox(const std::optional<glm::mat4>& box, const glm::vec3& half, float kg) {
    if (m_mannequin) m_mannequin->carryBox(box, half, kg);
}

bool PlayerModule::carryContact(glm::mat4& box, glm::vec3 slotInBox[2], glm::vec3 palm[2], bool* slides, glm::vec3* palmOut) const {
    return m_mannequin && m_mannequin->carryContact(box, slotInBox, palm, slides, palmOut);
}

void PlayerModule::carrySurfaceMiss(int side, const glm::vec3& miss, const glm::vec3& faceOutInBox) {
    if (m_mannequin) m_mannequin->carrySurfaceMiss(side, miss, faceOutInBox);
}

void PlayerModule::carryHulls(std::vector<khy::GripSurface::Hull> boxLocal) {
    if (m_mannequin) m_mannequin->carryHulls(std::move(boxLocal));
}

void PlayerModule::carryDrawnBox(const glm::mat4& box) {
    if (m_mannequin) m_mannequin->carryDrawnBox(box);
}

glm::vec3 PlayerModule::facing() const { return m_loco ? m_loco->facing() : glm::vec3(0.0f, 0.0f, -1.0f); }


khy::ModelModule::ModelId PlayerModule::carriedModel(khy::ModelModule::ModelId model) {
    // Task 133k: a wall piece is carried without its wall plate and bracket (khy::modelHeldTrim):
    // held whole, the bracket stuck out of the fist as a block in the hand camera's face, and its
    // vertices pulled the grip off the stick.
    auto* models = m_app->getModule<khy::ModelModule>();
    const khy::ModelData* d = models && model ? models->model(model) : nullptr;
    if (!d) return model;
    if (const auto it = m_carried.find(model); it != m_carried.end()) return it->second;
    khy::HeldTrim trim = khy::modelHeldTrim(*d);
    khy::ModelModule::ModelId use = model;
    if (trim.trimmed) {
        const glm::vec3 c = trim.droppedCentre;
        khy::log::get("Player")->info("player.hold: model {} is carried without {} of its {} pieces ({} triangles, around {:.2f}, {:.2f}, "
                                      "{:.2f}): a wall plate or bracket, not the thing held",
                                      model, trim.islandsDropped, trim.islands, trim.trianglesDropped, c.x, c.y, c.z);
        const std::string key = d->sourcePath + "#held";
        if (const khy::ModelModule::ModelId part = models->add(std::move(trim.model), key)) use = part;
    }
    m_carried.emplace(model, use);
    return use;
}

bool PlayerModule::hold(khy::ModelModule::ModelId model, float grip, float radius, const std::optional<glm::vec3>& from, bool low,
                        const std::optional<glm::mat4>& fromFrame) {
    if (!m_mannequin) return false;
    if (!model) {
        m_grabFrame.reset();
        m_heldModel = 0;
        m_mannequin->hold(0, glm::mat4(1.0f), radius);
        return true;
    }
    auto* models = m_app->getModule<khy::ModelModule>();
    const khy::ModelData* d = models ? models->model(model) : nullptr;
    if (!d) return false;
    m_heldModel = model;
    if (const khy::ModelModule::ModelId part = carriedModel(model); part != model) {
        if (const khy::ModelData* pd = models->model(part)) {
            model = part;
            d = pd;
        }
    }
    // The hand closes round the handle, and the head (a torch's fire) is the middle of its top
    // tenth, both from the model's own vertices (task 133h, khy/ModelShape.h).
    const khy::HeldShape shape = khy::modelHeldShape(*d, grip);
    m_heldTop = shape.top;
    m_heldHead = shape.head;
    if (shape.turned && model != m_loggedTurn) {
        m_loggedTurn = model;
        khy::log::get("Player")->info("player.hold: model {} lies on its side in its file (long side {:.2f} m along {:.0f}, {:.0f}, {:.0f}); "
                                      "held by its long side, the wide end up",
                                      model, shape.length, shape.up.x, shape.up.y, shape.up.z);
    }
    // The editor's grab point when the script gave no grip (task 202b), else the handle found from the
    // shape, the palm on a blade's flat side so the edge leads.
    const glm::mat4 gripFrame = m_grabFrame ? *m_grabFrame : khy::bladeFacedGrip(*d, shape.grip);
    m_grabFrame.reset();
    auto* scripts = m_app->getModule<khy::ScriptModule>();
    m_mannequin->hold(model, gripFrame, radius, 0.45f, from, low, fromFrame, scripts ? scripts->interactionsOfModel(model) : nullptr);
    if (scripts) m_mannequin->followInteraction([scripts, model] { return scripts->interactionsOfModel(model); });
    return true;
}

std::optional<glm::vec3> PlayerModule::heldTop() const {
    if (!m_mannequin) return std::nullopt;
    const std::optional<glm::mat4> t = m_mannequin->heldTransform();
    if (!t) return std::nullopt;
    return glm::vec3(*t * glm::vec4(m_heldTop, 1.0f));
}

std::optional<glm::vec3> PlayerModule::heldHead() const {
    if (!m_mannequin) return std::nullopt;
    const std::optional<glm::mat4> t = m_mannequin->heldTransform();
    if (!t) return std::nullopt;
    return glm::vec3(*t * glm::vec4(m_heldHead, 1.0f));
}

void PlayerModule::setCaptured(bool on) {
    m_captured = on;
    m_app->window().setMouseCaptured(on);
}

// The editor's Play: player 1's mouse turns the camera at once (Esc lets it go).
void PlayerModule::playStarted() {
    if (inputPlayer == 0 && m_loco && !m_mouseFreed) setCaptured(true);
}

// Clicking the view grabs the mouse (so it can turn the camera); Esc lets
// it go.
void PlayerModule::onInput(const khy::InputEvent& e) {
    if (inputPlayer != 0) return; // the mouse is player 1's to grab and let go
    if (e.window != 0) return;     // in another player's own window (G640): a click there only brings it to the front
    if (e.type == khy::EventType::MouseDown && !m_app->window().mouseCaptured() && !m_mouseFreed && !m_app->toolsCaptureMouse() && !m_app->uiCapturesMouse() && e.button == khy::MouseButton::Left) {
        setCaptured(true);
        m_grabClick = true;
    }
    if (e.type == khy::EventType::MouseUp && e.button == khy::MouseButton::Left) m_grabClick = false;
    if (e.type == khy::EventType::KeyDown && !e.repeat && e.key == khy::Key::Escape) setCaptured(false);
}

namespace {
// KHY_PLAYER_MS=1: where Player.update's time goes (input, Locomotion, camera, body, the rest),
// averaged over 600 frames and logged; for cutting its cost (2026-11-26). Off: one getenv at start.
struct UpdateTiming {
    bool on = [] { const char* e = std::getenv("KHY_PLAYER_MS"); return e && e[0] == '1'; }();
    std::chrono::steady_clock::time_point last;
    double sum[6] = {};
    int frames = 0;
    void start() { if (on) last = std::chrono::steady_clock::now(); } // determinism: ok (KHY_PLAYER_MS timing log only)
    void mark(int i) {
        if (!on) return;
        const auto now = std::chrono::steady_clock::now();
        sum[i] += std::chrono::duration<double, std::milli>(now - last).count();
        last = now;
    }
    void end() {
        if (!on || ++frames < 600) return;
        khy::log::get("Player")->info("Player.update ms per frame: input {:.3f}, locomotion {:.3f}, camera {:.3f}, body {:.3f}, rest {:.3f}",
                                      sum[0] / frames, sum[1] / frames, sum[2] / frames, sum[3] / frames, sum[4] / frames);
        frames = 0;
        std::fill(std::begin(sum), std::end(sum), 0.0);
    }
};
UpdateTiming g_updateTiming;
} // namespace

// What the see-through hides: only what is really between the camera and your head (Kees 2026-11-26 18:57: "do a
// raycast to the character ... anything that is in between that and is in the layer that you can hide, you hide, and
// that's it"). Rays from the camera to the whole body, not only the head (Kees 2026-12-09, phone film: a low wall in
// front hid the legs and stayed solid, since the head's rays went over it; the rule: the character always visible):
// to the head and 0.3 m over it, and to the chest, hips, knees and feet, the head, chest, hips and knees also 0.3 m to
// each side (a thin sweep, so a pillar beside the line counts too), each going on through up to 6 walls. What they
// meet on a see-through layer goes in Lighting::seeThroughBodies / seeThroughObjects; a wall off to the side, nearer
// the camera than you but not in the way, still stays solid. Player 1 starts the lists each frame, the others add
// theirs (split screen).
void PlayerModule::metInTheWay(const glm::vec3& eye, const glm::vec3& feet) {
    khy::Lighting& lit = m_app->lighting();
    if (inputPlayer == 0) {
        lit.seeThroughBodies.clear();
        lit.seeThroughObjects.clear();
    }
    lit.seeThroughMetOnly = g_seeThrough.on;
    lit.seeThroughEase = g_seeThrough.ease;
    lit.seeThroughShadows = g_seeThrough.shadows;
    if (inputPlayer == 0) lit.seeThroughGroups = g_seeThrough.groups;
    lit.seeThroughItemAmount = g_seeThrough.items;
    const uint32_t layers = lit.seeThroughLayers;
    if (!g_seeThrough.on || layers == 0u || !m_rigid) return;
    const glm::vec3 head = feet + glm::vec3(0.0f, 1.6f, 0.0f);
    const glm::vec3 toHead = head - eye;
    if (glm::length(toHead) < 0.05f) return;
    const glm::vec3 look = glm::normalize(toHead);
    auto* scripts = m_app->getModule<khy::ScriptModule>();
    khy::ScriptBreakables* breaks = scripts ? scripts->rigidBreakables() : nullptr;
    khy::RigidWorld& world = m_rigid->world();
    const auto listed = [](const std::vector<uint32_t>& v, uint32_t id) { return std::find(v.begin(), v.end(), id) != v.end(); };
    const glm::vec3 side = glm::length(glm::cross(look, glm::vec3(0, 1, 0))) > 1e-3f ? glm::normalize(glm::cross(look, glm::vec3(0, 1, 0))) : glm::vec3(1, 0, 0);
    const glm::vec3 up = glm::cross(side, look);
    // 1.6 head, 1.1 chest, 0.75 hips, 0.4 knees (with a ray 0.3 m to each side), 1.9 over the head, 0.1 the feet
    const float heights[] = { 1.6f, 1.1f, 0.75f, 0.4f };
    glm::vec3 targets[3 * 4 + 2];
    int count = 0;
    for (float h : heights) {
        const glm::vec3 at = feet + glm::vec3(0.0f, h, 0.0f);
        targets[count++] = at;
        targets[count++] = at + side * 0.3f;
        targets[count++] = at - side * 0.3f;
    }
    targets[count++] = head + up * 0.3f;
    targets[count++] = feet + glm::vec3(0.0f, 0.1f, 0.0f);
    for (int t = 0; t < count; ++t) {
        const glm::vec3 to = targets[t] - eye;
        const float dist = glm::length(to);
        if (dist < 0.2f) continue;
        const glm::vec3 dir = to / dist;
        for (int n = 0; n < 6; ++n) {
            const khy::RigidWorld::RayHit hit = world.raycast(eye, dir, dist - 0.1f, [&](khy::RigidWorld::BodyId b, khy::RigidWorld::Motion) {
                if (listed(lit.seeThroughBodies, uint32_t(b))) return false;
                const uint32_t owner = breaks ? uint32_t(breaks->rigid().ownerOf(b)) : 0u;
                return !(owner && listed(lit.seeThroughObjects, owner));
            });
            if (!hit.hit) break;
            const uint32_t owner = breaks ? uint32_t(breaks->rigid().ownerOf(hit.body)) : 0u;
            if (owner && (breaks->layersOf(owner) & layers) != 0u) lit.seeThroughObjects.push_back(owner);
            lit.seeThroughBodies.push_back(uint32_t(hit.body)); // also when not hideable: the next ray looks past it
        }
    }
}

void PlayerModule::setDown(bool down) {
    if (down == m_down) return;
    m_down = down;
    if (!m_rigid || !m_player) return;
    // CB 2026-11-26 (the slap's stagger, PROOF=slapfeel): teleported onto the ragdoll's feet every frame, the
    // simulated capsule pushed the body's own shins and thighs, so its root jumped back and forth 0.6 m.
    m_rigid->world().setCharacterKinematic(m_player, down);
    if (!down) m_rigid->world().setCharacterVelocity(m_player, glm::vec3(0.0f));
}

// player.hold's work (the script's options with the editor's "carry" of the thing laid over them: Kees 2026-12-06, every
// tool's carry editable in the editor, Animation Studio > Holding). Kept, so an edit there shows on the player at once.
bool PlayerModule::holdWith(const HoldOpts& given) {
    HoldOpts o = given;
    auto* scripts = m_app ? m_app->getModule<khy::ScriptModule>() : nullptr;
    const khy::interact::Entry* entry = scripts ? scripts->interactionsOfModel(o.model) : nullptr;
    const khy::interact::Carry carry = entry ? entry->carry : khy::interact::Carry{};
    o.low = carry.low.value_or(o.low);
    o.restTilt = carry.restTilt.value_or(o.restTilt);
    o.kg = carry.kg.value_or(o.kg);
    o.left = carry.leftHand.value_or(o.left);
    o.twoHands = carry.twoHands.value_or(o.twoHands);
    o.support = carry.support.value_or(o.support);
    m_holdOpts = given;
    m_holdCarry = carry;
    m_holdRecheck = 0.25f;
    const khy::ModelModule::ModelId model = o.model;
    float grip = o.grip, radius = o.radius;
    // Without grip, the model's first grab point in interactions.json (task 158-6) is where the hand holds it (its
    // place and turn, task 202b) and its radius; grab = true prefers that grab point to a given grip.
    std::optional<glm::mat4> grabFrame;
    const bool fromGrab = (!o.gripGiven || o.grabFirst) && gripFromInteractions(m_app, model, grip, radius, &grabFrame);
    m_holdGrab = fromGrab ? grabFrame : std::nullopt;
    m_holdGrabGrip = fromGrab ? grip : 0.0f;
    m_holdGrabRadius = fromGrab ? radius : 0.0f;
    if (!fromGrab) {
        grip = o.grip;
        radius = o.radius;
    }
    if (m_mannequin) {
        m_mannequin->setRestTilt(o.restTilt);
        m_mannequin->setHeldArmSwing(o.armSwing && !o.twoHands);
        m_mannequin->setHeldWeight(o.kg);
        m_mannequin->setHeldScale(o.scale);
        m_mannequin->holdHand(o.left ? 0 : 1);
    }
    // D-51 (Kees 18:46: "I would like to know if I can manually adjust that"): a two-handed tool's
    // grips come from the game's interactions.json when its entry has them: grab shapes "top" (the
    // upper hand, its `hands` says which: right or left) and "bottom", and a use shape "face" (the
    // striking face, looking along the shape's +z). Moved in the editor's Assets view, or by hand.
    const ToolGrips tg = o.twoHands ? toolGrips(m_app, model) : ToolGrips{};
    if (tg.top) {
        grabFrame = tg.top->local();
        if (tg.top->halfSize.x > 0.0f) radius = tg.top->halfSize.x + tg.top->fingerRoom; // Finger room: a looser hand
        if (m_mannequin) m_mannequin->holdHand(tg.top->hands == khy::interact::Hands::Left ? 0 : 1);
    }
    m_grabFrame = grabFrame;
    const bool ok = hold(model, grip, radius, std::nullopt, o.low);
    // twoHands = true (Kreative Destruction D-43): both hands on the handle, the held hand at
    // grip (the upper one), the other at `support` of the length (the end of the handle).
    if (ok && o.twoHands && m_mannequin) {
        auto* mm = m_app->getModule<khy::ModelModule>();
        const khy::ModelData* dm = mm ? mm->model(carriedModel(model)) : nullptr;
        m_gripSource = tg.top && tg.bottom ? (tg.face ? "interactions.json" : "interactions.json (head from the model)") : "the model's shape";
        if (tg.top && tg.bottom && (tg.face || dm)) {
            const glm::mat4 top = tg.top->local();
            const glm::vec3 along = glm::normalize(glm::vec3(top[1])); // the handle, toward the head
            if (tg.face) {
                const glm::mat4 face = tg.face->local();
                const glm::vec3 looks = glm::normalize(glm::vec3(face[2])); // the face looks this way
                const glm::vec3 off = glm::vec3(face[3]) - glm::vec3(top[3]);
                m_mannequin->holdTwoHands(tg.bottom->local(), radius, looks, glm::dot(off, along), glm::dot(off, looks));
            } else { // no face shape: the head found from the model's shape (D-43)
                const HeadInfo head = headOf(*dm, top);
                m_mannequin->holdTwoHands(tg.bottom->local(), radius, head.face, head.length);
            }
        } else if (dm) {
            const glm::mat4 sg = khy::bladeFacedGrip(*dm, gripOf(*dm, std::clamp(o.support, 0.0f, 1.0f)));
            // The length is measured from the upper grip (the held hand's), where the swing turns the tool.
            const HeadInfo head = headOf(*dm, gripOf(*dm, grip));
            m_mannequin->holdTwoHands(sg, radius, headOf(*dm, sg).face, head.length);
        }
    }
    applyWorn(entry);
    return ok;
}

// The editor's "worn" of the held thing over the script's player.holster (Animation Studio > Holding).
void PlayerModule::applyWorn(const khy::interact::Entry* entry) {
    if (!m_mannequin) return;
    const khy::interact::Worn w = entry ? entry->worn : khy::interact::Worn{};
    m_holdWorn = w;
    if (w.empty() && m_scriptWorn.empty()) return;
    PlayerBody::Holster h; // the body's own defaults, then the script's player.holster, then the editor's
    const khy::interact::Worn* layers[] = { &m_scriptWorn, &w };
    for (const khy::interact::Worn* layer : layers) {
        if (layer->slot)
            h.slot = *layer->slot == "hip_right" ? khy::EquipSlot::HipRight : *layer->slot == "hip_left" ? khy::EquipSlot::HipLeft : khy::EquipSlot::Back;
        h.swing = layer->swing.value_or(h.swing);
        h.spring = layer->spring.value_or(h.spring);
        h.damping = layer->damping.value_or(h.damping);
        h.maxDegrees = layer->maxAngle.value_or(h.maxDegrees);
        h.tiltOut = layer->tiltOut.value_or(h.tiltOut);
        h.loopBelowTop = layer->loopBelowTop.value_or(h.loopBelowTop);
        h.out = layer->out.value_or(h.out);
    }
    m_mannequin->setHolster(h);
}

void PlayerModule::update(const khy::UpdateContext& ctx) {
    if (!m_loco || m_parked) return; // not started yet (deferStart), or parked (task 181)
    // G876: data/player_tuning.json saved while the game runs (by hand or the editor): its keys again, player.tune's over them
    if ((m_tuningCheck -= ctx.dt) <= 0.0f) {
        m_tuningCheck = 0.5f;
        if (loadTuningFile()) {
            m_tuning = khy::mergeJsonObjects(m_fileTuning, m_liveTuning);
            std::string skipped;
            if (!m_tuning.empty()) khy::settingRefsFromJson(m_tuning, tuningRefs(), &skipped);
            if (m_mannequin && m_tuning.find("\"rubbleGlide\"") != std::string::npos) m_mannequin->setRubbleGlide(rubbleGlide);
            khy::log::get("Player")->info("player tuning reloaded{}{}", skipped.empty() ? "" : "; no such tunable: ", skipped);
        }
    }
    if (m_startCheckIn > 0 && --m_startCheckIn == 0) {
        m_startCheckIn = -1;
        guardSpawn(m_startFeet, m_startFacing);
    }
    if (m_mannequin) {
        static const bool soleViewEnv = std::getenv("KHY_SOLE_VIEW") != nullptr;
        m_mannequin->keepSoleView = showSoles || soleViewEnv;
        if (m_mannequin->keepSoleView) drawSoles();
    }
    // impact.hit in split screen (docs/IMPACT.md): a hit-stop freezes only the players it names, so this player's
    // movement and animation run at its own impact speed (1, or the stop's 0.05 for a moment)
    float impactSpeed = 1.0f;
    if (auto* scripts = m_app->getModule<khy::ScriptModule>()) impactSpeed = scripts->impactSpeed(static_cast<int>(inputPlayer) + 1);
    const float dt = ctx.dt * impactSpeed;
    // The editor changed how the held thing is carried or worn (Animation Studio > Holding): take it again with the new
    // values, so the edit shows on the player while the game runs.
    if (m_holdOpts && m_heldModel == m_holdOpts->model && (m_holdRecheck -= ctx.dt) <= 0.0f) {
        m_holdRecheck = 0.1f;
        auto* scripts = m_app->getModule<khy::ScriptModule>();
        const khy::interact::Entry* e = scripts ? scripts->interactionsOfModel(m_heldModel) : nullptr;
        const khy::interact::Carry c = e ? e->carry : khy::interact::Carry{};
        const khy::interact::Worn w = e ? e->worn : khy::interact::Worn{};
        // its grab point moved (Inspector > Interactions > Shapes, the Grab row, with the gizmo): the hand takes it there now
        bool grabMoved = false;
        if (m_holdGrab) {
            float g = 0.0f, r = 0.0f;
            std::optional<glm::mat4> now;
            if (gripFromInteractions(m_app, m_heldModel, g, r, &now)) {
                const glm::mat4 a = now.value_or(glm::mat4(1.0f)), b = *m_holdGrab;
                for (int col = 0; col < 4 && !grabMoved; ++col) grabMoved = glm::length(a[col] - b[col]) > 1e-5f;
                grabMoved = grabMoved || std::abs(g - m_holdGrabGrip) > 1e-5f || std::abs(r - m_holdGrabRadius) > 1e-5f;
            }
        }
        if (!(c == m_holdCarry) || grabMoved) {
            const HoldOpts again = *m_holdOpts;
            holdWith(again);
        } else if (!(w == m_holdWorn)) {
            applyWorn(e);
        }
    }
    // Where the held tool hangs on a hip, for the editor's gizmo on the worn spot (Animation Studio > Holding): the hip's
    // socket, and the tool's top in it (up by loopBelowTop, out by out). Dragging that point sets both.
    if (m_mannequin && m_heldModel && m_mannequin->stowed() && m_mannequin->holsterHip())
        if (auto* scripts = m_app->getModule<khy::ScriptModule>()) {
            const PlayerBody::Holster& h = m_mannequin->holster();
            khy::ShownEquip shown;
            shown.item = scripts->assetOfModel(m_heldModel);
            shown.slot = h.slot;
            shown.parent = m_mannequin->holsterHip().value_or(glm::mat4(1.0f));
            shown.own = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, h.loopBelowTop, h.out));
            if (!shown.item.empty()) khy::reportShownEquip(shown);
        }
    g_updateTiming.start();
    // The editor moved a warp window or contact (task 46b): the next vault and mantle play it.
    if (m_mannequin && khy::watch::animEditsGeneration() != m_warpEditsSeen) {
        m_warpEditsSeen = khy::watch::animEditsGeneration();
        m_loco->settings().mantles = m_mannequin->mantles();
        m_loco->settings().vaultWarp = m_mannequin->vaultWarp();
    }
    // Task 179: a second player reads its own InputModule player; none yet (the map comes with
    // LobbyModule::applyInput): it stands still.
    static khy::InputMap idle;
    khy::InputMap& in = inputPlayer < m_input->players() ? m_input->map(inputPlayer) : idle;
    khy::RigidWorld& world = m_rigid->world();

    // Look: the mouse while it's captured, a stick or gyro any time. The
    // same camera as the khy_demo showcase (ShowcaseModule::readActions):
    // sensitivity, stick speed, and the wheel or pad zooming the arm.
    // Task 179: player 2 (co-op) holds the mouse only when the window has it captured.
    m_sinceLook += dt;
    const bool mouseHeld = inputPlayer == 0 ? m_captured : m_app->window().mouseCaptured();
    if (mouseHeld) {
        const glm::vec2 look = in.axis2("look");
        m_rig.addLook(look.x * m_mouseSensitivity, look.y * m_mouseSensitivity);
        if (glm::length(look) > 0.5f) m_sinceLook = 0.0f;
    }
    const glm::vec2 rate = in.axis2("look.rate");
    m_rig.addLook(rate.x * m_stickSpeed * dt, rate.y * m_stickSpeed * 0.7f * dt);
    if (glm::length(rate) > 0.15f) m_sinceLook = 0.0f;
    if (in.axis("camera.zoom") != 0.0f && m_captured)
        m_rig.settings.armLength = std::clamp(m_rig.settings.armLength - in.axis("camera.zoom") * 0.4f, 1.5f, 10.0f);
    // The d-pad's "camera.closer" (khy/DemoControls.h; the showcase names its own "zoom.pad").
    if (const float z = in.action("camera.closer") ? in.axis("camera.closer") : 0.0f; z != 0.0f) m_rig.settings.armLength = std::clamp(m_rig.settings.armLength - z * 4.0f * dt, 1.5f, 10.0f);
    if (in.pressed("camera.toggle")) {
        if (!m_viewCycle.empty()) {
            m_viewAt = (m_viewAt + 1) % int(m_viewCycle.size());
            const ViewStop& v = m_viewCycle[size_t(m_viewAt)];
            m_rig.mode = v.first ? khy::CameraRig::Mode::FirstPerson : khy::CameraRig::Mode::ThirdPerson;
            if (v.distance > 0.0f) m_rig.settings.armLength = v.distance;
        } else {
            m_rig.mode = m_rig.mode == khy::CameraRig::Mode::ThirdPerson ? khy::CameraRig::Mode::FirstPerson : khy::CameraRig::Mode::ThirdPerson;
        }
    }
    if (in.pressed("jump")) m_jumpQueued = true;
    // F1: the engine's developer panels (scripts and their console, stats).
    if (inputPlayer == 0 && in.pressed("panels")) m_app->setPanelsVisible(!m_app->panelsVisible());

    // Move relative to where the camera looks. What "jump" turns into
    // (a jump, a vault over a fence, a climb onto a ledge) is Locomotion's
    // call, from what it sees in front of the character.
    const glm::vec2 move = m_controlsTaken ? glm::vec2(0.0f) : in.axis2("move");
    if (m_controlsTaken || m_noJump) m_jumpQueued = false;
    m_loco->settings().traverse = !m_noVault; // (every frame: a settings copy put back elsewhere keeps it)
    khy::Locomotion::Input li;
    li.move = m_rig.forward() * move.y + m_rig.right() * move.x;
    li.move.y = 0.0f;
    if (glm::length(li.move) > 1e-3f) li.move = glm::normalize(li.move) * std::min(1.0f, glm::length(move));
    li.fast = in.held("sprint") && m_sprintAllowed;
    li.slow = in.held("walk");
    // A script's walk (steer()) while the stick is idle; the camera eases round behind him,
    // unless the player is turning it (task 122g: the autoplay's camera stays the player's).
    if (m_steer && glm::length(move) < 0.1f && glm::length(*m_steer) > 1e-3f) {
        li.move = *m_steer;
        li.slow = li.slow || m_steerSlow;
        li.fast = li.fast || (m_steerFast && m_sprintAllowed); // (BUILD 12 Dec: steer{fast} never sprinted: the stride proof ran at 3.6)
        if (m_sinceLook > m_steerCameraWait) {
            const float want = glm::degrees(std::atan2(m_steer->x, -m_steer->z));
            const float diff = std::remainder(want - m_rig.yaw, 360.0f);
            m_rig.addLook(diff * std::min(1.0f, dt * 2.0f), 0.0f);
        }
    }
    // Task 181: a friend's player on another PC goes where the network says, not where a stick points.
    if (drive) {
        li = khy::Locomotion::Input{};
        drive(li, dt);
    }
    // Task 122: still while picking something up, careful steps on a wall top and between close walls.
    if (m_mannequin) {
        const Gestures::State& g = m_mannequin->gestures().state();
        if (g.locked) li.move = glm::vec3(0.0f);
        if (g.balance > 0.5f || g.squeeze > 0.5f) {
            li.slow = true;
            li.fast = false;
        }
    }
    // Task 122i: up and down stairs at a stair's pace (a person slows down on them: one tread a
    // step at a walk, two at a run), so the stair gait's steps keep a person's cadence. The stick
    // still sets how much of it.
    if (g_stairPace != 0 && m_mannequin && m_mannequin->onStairs() && m_loco->state() == khy::Locomotion::State::Ground) {
        const khy::Locomotion::Settings& ls = m_loco->settings();
        const float base = li.fast ? ls.sprintSpeed : li.slow ? ls.walkSpeed : ls.runSpeed;
        const bool down = m_mannequin->stairsDown();
        const float pace = li.fast ? (down ? kStairSprintDown : kStairSprint) : li.slow ? (down ? kStairWalkDown : kStairWalk) : (down ? kStairRunDown : kStairRun);
        // Fluidity (Kees 2026-11-24): no speed lost on stairs. The gait skips treads at speed, so the pace is the legs' limit
        // (StairGait::speedLimit: two treads a step up, a tread a step down at a person's quickest cadence), not a fixed slow pace;
        // the fixed paces stay as the fallback when the gait has not said yet.
        const float legs = m_mannequin->stairSpeedLimit();
        const float cap = legs > 0.0f ? legs : pace;
        if (base > cap) li.move *= cap / base;
    }
    // player.speedScale (Chaos Buddies' crates, Kreative Destruction's speed stat): every gait a share slower or faster, applied
    // when the scale changes, so the walk's own settings changed meanwhile are not undone. (Scaling the stick instead read
    // as a slow walk: 1 m/s on the PC, CB batch 25.)
    if (m_jumpFeelGen != g_jumpFeel.gen) applyJumpFeel();
    if (m_mannequin && g_runRateMin > 0.0f && m_mannequin->weight().runRateMin != g_runRateMin) {
        PlayerBody::Weight w = m_mannequin->weight();
        w.runRateMin = g_runRateMin;
        m_mannequin->setWeight(w);
    }
    if (m_mannequin && g_stairGait >= 0 && m_mannequin->weight().stairGait != (g_stairGait == 1))
        m_mannequin->setStairGait(g_stairGait == 1); // (not setWeight: that puts the IK settings the game loaded back)
    if (m_mannequin && g_naturalPace >= 0 && m_mannequin->weight().naturalPace != (g_naturalPace == 1)) {
        PlayerBody::Weight w = m_mannequin->weight();
        w.naturalPace = g_naturalPace == 1;
        m_mannequin->setWeight(w);
    }
    if (m_speedScale != m_appliedScale) {
        khy::Locomotion::Settings& ls = m_loco->settings();
        // (G876: the crouch walk's own speed, not the crawl's blend updatePosture may have left in the field)
        const float crouchNow = m_crouchWalk >= 0.0f && ls.crouchSpeed == m_crouchWrote ? m_crouchWalk : ls.crouchSpeed;
        if (!m_baseSpeeds) m_baseSpeeds = glm::vec4(ls.walkSpeed, ls.runSpeed, ls.sprintSpeed, crouchNow);
        ls.walkSpeed = m_baseSpeeds->x * m_speedScale;
        ls.runSpeed = m_baseSpeeds->y * m_speedScale;
        ls.sprintSpeed = m_baseSpeeds->z * m_speedScale;
        ls.crouchSpeed = m_baseSpeeds->w * m_speedScale;
        m_appliedScale = m_speedScale;
        if (m_speedScale == 1.0f) m_baseSpeeds.reset(); // as made again: later changes are the new base
    }
    // Knocked out (Chaos Buddies, setDown): no walking, jumping or climbing until the script lets go.
    if (m_down) {
        li.move = glm::vec3(0.0f);
        li.fast = li.slow = false;
        m_jumpQueued = false;
    }
    li.goUp = m_jumpQueued;
    li.upHeld = !m_down && (in.held("jump") || m_jumpHoldLeft > 0.0f);
    m_jumpHoldLeft = std::max(0.0f, m_jumpHoldLeft - dt); // task 241: a hold winds up a higher or a longer jump
    m_jumpQueued = false;
    // Crouch (C, pad B) lets go of a ledge; on the ground it crouches (a toggle). Task 122d: under
    // something low the body crouches or crawls by itself (updatePosture).
    if (m_loco->state() == khy::Locomotion::State::Hang) li.crouch = in.pressed("crouch");
    else {
        // One press crouches, the next stands (Kees 2026-11-24). The engine's crouch binding is a
        // Toggle trigger, whose "pressed" fires only on every other press (when it turns on), so
        // each change of its held state counts as one press.
        if (const bool c = in.held("crouch"); c != m_crouchHeld) {
            m_crouchHeld = c;
            // carrying on a pad, B is a grip (crouchKeyBlocked); the keyboard's C still crouches
            const bool padBlocked = m_crouchKeyBlocked && m_input->promptStyle(inputPlayer) != khy::PromptStyle::Keyboard;
            // player.still (a menu has the pad): the press that closes it (CB's shop: pad B) is not also a crouch
            // 229a: Settings > Controls "Crouch" Hold: crouched while held (InputMap::holdsToggle).
            const bool hold = in.holdsToggle("crouch");
            const bool press = !hold || c; // (a hold binding's release is not a press)
            if (!padBlocked && !m_controlsTaken) {
                if (autoPostureNow()) m_crouchToggle = hold ? c : !m_crouchToggle;
                else if (press) {
                    // no posture by itself (CB): a press crouches or stands; a second press soon after lies down
                    if (!m_lie && m_postureClock - m_lastCrouchPress < static_cast<double>(lieDoubleTapS)) { m_lie = true; m_crouchToggle = true; }
                    else if (m_lie) { m_lie = false; m_crouchToggle = false; }
                    else m_crouchToggle = !m_crouchToggle;
                    m_lastCrouchPress = m_postureClock;
                }
            }
        }
        if (!autoPostureNow()) {
            m_postureClock += double(dt);
            // held lieHoldS: lie down (the button itself, whatever the binding's toggle does with the press)
            if (!m_lie && !m_controlsTaken && in.physicalHeldFor("crouch") >= static_cast<double>(lieHoldS)) {
                m_lie = true;
                m_crouchToggle = true;
                m_lastCrouchPress = -10.0;
            }
            if (m_loco->jumped()) m_lie = false;
        }
        updatePosture(li, dt);
    }
    // In first person the body faces the view, except during an aimed swing (its stance faces the wall);
    // after one it turns back to the view at most 240 degrees a second, not in one frame (D-51 (i)).
    if (m_stance) m_fpTurnBack = 0.6f;
    else if (m_rig.mode == khy::CameraRig::Mode::FirstPerson) {
        glm::vec3 want = m_rig.forward();
        want.y = 0.0f;
        glm::vec3 now = m_loco->facing();
        now.y = 0.0f;
        if (m_fpTurnBack > 0.0f && glm::dot(want, want) > 1e-6f && glm::dot(now, now) > 1e-6f) {
            m_fpTurnBack -= dt;
            want = glm::normalize(want);
            now = glm::normalize(now);
            const float angle = std::atan2(glm::dot(glm::cross(now, want), glm::vec3(0, 1, 0)), glm::dot(now, want));
            const float stepMax = glm::radians(240.0f) * dt;
            m_loco->setFacing(glm::angleAxis(std::clamp(angle, -stepMax, stepMax), glm::vec3(0, 1, 0)) * now);
        } else {
            m_loco->setFacing(m_rig.forward());
        }
    } else if (m_faceCamera && !m_stance) {
        const glm::vec3 f(m_rig.forward().x, 0.0f, m_rig.forward().z);
        if (glm::length(f) > 1e-3f) m_loco->setFacing(glm::normalize(f));
    }
    m_faceCamera = false; // the game says so again next frame while it should
    if (m_autoWalk) {
        li.move = glm::vec3(m_autoMove.x, 0.0f, m_autoMove.z);
        li.fast = false;
        li.slow = true;
        li.goUp = false;
    }
    // D-46: an aimed swing: the feet step to the stance in the wind-up, the body faces its way until the swing ends.
    if (m_stance && m_stance->pending) { // D-51: walking up to the stance; the swing starts on arriving
        glm::vec3 to = m_stance->feet - world.characterPosition(m_player);
        to.y = 0.0f;
        const float d = glm::length(to);
        m_stance->pending->walkLeft -= dt;
        // Arrived and stopped (the verifier: starting the wind-up while still slowing put the centre of mass 12 cm off the feet).
        // Then, both feet down, the body turns to the stance on the spot (its feet stepping round as a standing turn does), and
        // the swing starts once it faces the stance with both feet down again. b59 film: the walk-up went diagonally and the
        // body turned 45 degrees to the wall in the last frames of the walk, a foot still in the air; it came down half a metre
        // out and forward, up on the hut's slab lip, and the hips sank 14 cm into a squat for the whole swing.
        const bool settled = !m_mannequin || m_mannequin->feetSettled();
        if (d < 0.08f && m_loco->groundSpeed() < 0.25f && settled) m_stance->pending->arrived = true;
        glm::vec3 faceNow = m_loco->facing();
        faceNow.y = 0.0f;
        const bool square = glm::dot(faceNow, faceNow) < 1e-6f || glm::dot(glm::normalize(faceNow), m_stance->facing) > std::cos(glm::radians(8.0f));
        if ((m_stance->pending->arrived && square && settled) || m_stance->pending->walkLeft <= 0.0f || !(m_mannequin && m_mannequin->twoHands())) {
            const PendingSwing p = *m_stance->pending;
            m_stance.reset();
            li.move = glm::vec3(0.0f);
            aimedSwing(p.seconds, p.hitAt, p.target, p.face, false);
        } else if (m_stance->pending->arrived) {
            li.move = glm::vec3(0.0f); // turning on the spot
        } else {
            li.move = to / d * std::min(1.0f, d / 0.35f); // a walk, easing to a stop on the spot
            li.slow = true;
            li.fast = false;
            li.goUp = li.upHeld = false;
        }
    } else if (m_stance && !(m_mannequin && m_mannequin->swinging())) m_stance.reset();
    if (m_stance && !m_stance->pending) {
        glm::vec3 to = m_stance->feet - world.characterPosition(m_player);
        to.y = 0.0f;
        const float d = glm::length(to);
        li.move = glm::vec3(0.0f);
        if (m_stance->stepLeft > 0.0f && d > 0.03f) {
            // D-51 (the motion verifier: both feet up for 13 frames as the stance stepped in at a run's
            // pace): a walking step, the feet down in turn.
            const float speed = d / m_stance->stepLeft; // m/s to get there in time
            li.move = to / d * std::min(1.0f, speed / m_loco->settings().walkSpeed);
        }
        m_stance->stepLeft -= dt;
        li.fast = false;
        li.slow = true;
        li.goUp = li.upHeld = false;
    }
    if (m_walkUp && !m_stance) { // player.stand: walk up, then turn on the spot (eased: at most 240 deg/s)
        glm::vec3 to = m_walkUp->feet - world.characterPosition(m_player);
        to.y = 0.0f;
        const float d = glm::length(to);
        m_walkUp->walkLeft -= dt;
        const bool settled = !m_mannequin || m_mannequin->feetSettled();
        if (!m_walkUp->arrived && ((d < 0.08f && m_loco->groundSpeed() < 0.25f && settled) || m_walkUp->walkLeft <= 0.0f))
            m_walkUp->arrived = true;
        if (!m_walkUp->arrived) {
            li.move = to / std::max(d, 1e-3f) * std::min(1.0f, d / 0.35f);
            li.slow = true;
            li.fast = false;
            li.goUp = li.upHeld = false;
        } else {
            li.move = glm::vec3(0.0f);
            glm::vec3 now = m_loco->facing();
            now.y = 0.0f;
            if (glm::dot(now, now) > 1e-6f) {
                now = glm::normalize(now);
                const float angle = std::atan2(glm::dot(glm::cross(now, m_walkUp->facing), glm::vec3(0, 1, 0)), glm::dot(now, m_walkUp->facing));
                const float stepMax = glm::radians(240.0f) * dt;
                if (std::abs(angle) > glm::radians(3.0f)) m_loco->setFacing(glm::angleAxis(std::clamp(angle, -stepMax, stepMax), glm::vec3(0, 1, 0)) * now);
                else m_walkUp->there = settled;
            } else m_walkUp->there = true;
        }
    }
    // KD pushing a cart (limitTurn, blockAhead): the way he walks turns from the way he faces at most the limit a second,
    // from standing too (Locomotion faces a new way at once from standing: BUILD Round 7 saw a 108 degree snap), and
    // he walks no further ahead than the cart can go (its wheel stopped at an edge: he walked into its handles).
    // faceWay (before the cart's turn limit, which would bend a step back into a turn): facing held while walking any
    // way; the mannequin's footwork mixer steps backward and sideways.
    li.face = m_faceWay;
    if (m_faceBackOnly && glm::length(li.face) > 1e-4f) {
        const glm::vec3 f = glm::normalize(glm::vec3(li.face.x, 0.0f, li.face.z));
        const float l = glm::length(li.move);
        // Walking forward or aside (not within 45 degrees of straight back): it turns as ever. Stick let go: the facing
        // stays (a step back that slows down would otherwise turn the body round to the way it was still going).
        if (l >= 0.1f && glm::dot(li.move / l, f) > -0.7f) li.face = glm::vec3(0.0f);
    }
    if (m_mannequin) m_mannequin->setStrafe(glm::length(li.face) > 1e-4f);
    m_faceWay = glm::vec3(0.0f); // the game says so again next frame while it should
    glm::quat turnStep(1.0f, 0.0f, 0.0f, 0.0f); // the turn the limit allowed this frame (blocked, he turns on the spot)
    if (m_turnLimit > 0.0f && glm::length(li.move) > 0.05f && glm::length(li.face) < 1e-4f) {
        const glm::vec3 now = m_loco->facing();
        const float k = glm::length(li.move);
        const glm::vec3 wish = li.move / k;
        const float angle = std::atan2(glm::dot(glm::cross(now, wish), glm::vec3(0, 1, 0)), glm::dot(now, wish));
        const float stepMax = glm::radians(m_turnLimit) * dt;
        turnStep = glm::angleAxis(std::clamp(angle, -stepMax, stepMax), glm::vec3(0, 1, 0));
        li.move = turnStep * now * k;
    }
    if (m_blockAhead) {
        const float was = glm::length(li.move);
        const float ahead = glm::dot(li.move, *m_blockAhead);
        if (ahead > 0.0f) li.move -= *m_blockAhead * ahead;
        // Mostly ahead: he stands (what is left is a sliver sideways, and walking it turned him, and the cart, round and
        // round at the skip's rim: he went back down the ramp). He still turns on the spot toward the stick, at the
        // limit: without it a cart stopped at an edge held him for good (KD walkway landing, 7 Dec: the stick turned
        // the walk, the walk was blocked, so the body never turned and the cart never came round).
        if (ahead > 0.0f && glm::length(li.move) < 0.5f * was) {
            li.move = glm::vec3(0.0f);
            if (m_turnLimit > 0.0f) m_loco->setFacing(turnStep * m_loco->facing());
        }
    }
    const glm::vec3 faceBefore = m_loco->facing(); // B23: the stance turn eases from where the body faced
    // On a vehicle (player.ride) the walk rests and the capsule goes with the seat.
    if (m_ride.riding()) {
        auto* scripts = m_app->getModule<khy::ScriptModule>();
        auto* models = m_app->getModule<khy::ModelModule>();
        glm::vec3 seatFeet{0.0f};
        if (m_ride.rigThing()) m_ride.driveRig(*scripts, *models, in, dt); // a rigged model: its sticks, arm and drive
        else m_ride.drive(*scripts, in);
        if (!m_ride.update(*scripts, *models, seatFeet)) stopRiding(); // the vehicle is gone
        else {
            world.teleportCharacter(m_player, seatFeet);
            // G493: a vehicle.spawn vehicle's chase camera eases round behind it while it moves and the player leaves
            // the camera alone (as steer() does for a walk); it stayed where it was, so a turn left it looking back.
            // A rigged model has its own cameras (rideCamera).
            const glm::vec3 seat = m_ride.seatPosition();
            const glm::vec3 went(seat.x - m_rideLastSeat.x, 0.0f, seat.z - m_rideLastSeat.z);
            const bool moving = m_rideSeatSeen && dt > 1e-5f && glm::length(went) / dt > m_rideCameraSpeed;
            m_rideLastSeat = seat;
            m_rideSeatSeen = true;
            if (!m_ride.rigThing() && moving && m_sinceLook > m_steerCameraWait) {
                const glm::vec3 ahead = m_ride.seatAhead();
                const float want = glm::degrees(std::atan2(ahead.x, -ahead.z));
                const float diff = std::remainder(want - m_rig.yaw, 360.0f);
                m_rig.addLook(diff * std::min(1.0f, dt * m_rideCameraEase), 0.0f);
            }
        }
    } else {
        m_rideSeatSeen = false;
    }
    if (!m_ride.riding()) m_loco->update(li, dt);
    if (m_autoWalk) { // after the update: it would turn to where it walks
        if (glm::length(glm::vec2(m_autoFace.x, m_autoFace.z)) > 1e-3f) m_loco->setFacing(m_autoFace);
        m_autoWalk = false;
    }
    g_updateTiming.mark(1);
    // A jump stands you up (Kees 10 Dec: "whenever you jump, you're immediately standing ... not duck again"): the crouch
    // toggle the slide's press turned on goes off, so landing is standing and the next slide is a new press.
    if (m_loco->jumped() || m_loco->slideJumped()) m_crouchToggle = false;
    if (m_loco->slideJumped()) m_slideJumpAir = true;
    else if (m_loco->state() != khy::Locomotion::State::Air) m_slideJumpAir = false;
    if (m_strikeFaceLeft > 0.0f && !m_stance) {
        // A strike at the crosshair: the body turns to it at 720 degrees a second from where this turn had got
        // to (the walk turns the body to where it moves at 900 a second: kept from undoing it while it lasts).
        m_strikeFaceLeft -= dt;
        glm::vec3 now = m_strikeFaceNow;
        if (glm::dot(now, now) < 1e-6f) now = m_loco->facing();
        now.y = 0.0f;
        if (glm::dot(now, now) > 1e-6f) {
            now = glm::normalize(now);
            const float angle = std::atan2(glm::dot(glm::cross(now, m_strikeFace), glm::vec3(0, 1, 0)), glm::dot(now, m_strikeFace));
            const float stepMax = glm::radians(720.0f) * dt;
            m_strikeFaceNow = glm::angleAxis(std::clamp(angle, -stepMax, stepMax), glm::vec3(0, 1, 0)) * now;
            m_loco->setFacing(m_strikeFaceNow);
        }
    }
    if (m_mannequin) m_mannequin->setCarryGuard(!m_stance); // B9: no lift while walking up to swing
    if (m_mannequin) m_mannequin->setSwingStance(m_stance.has_value());
    if (m_mannequin) m_mannequin->setHoldView(m_rig.mode == khy::CameraRig::Mode::FirstPerson, m_loco->settings().walkSpeed, m_loco->settings().runSpeed);
    if (!m_stance) m_stanceTurn = 0.0f;
    if (m_stance) {
        // D-51 (the motion verifier: hands 10 cm off the handle on the first frame of a swing at a wall 35
        // degrees off): the body turns to the stance, not in one frame.
        // B23 (the motion verifier: hands at 320 m/s^2 in the first frames of every swing): the walk up to the stance
        // turned the body 48 degrees in 4 frames, and a turn at a constant 240 degrees a second starts and stops in
        // one frame; the hands, held still in front of the chest, were flung round with it. So the turn, walking up
        // and on the spot, speeds up and slows down: at most 240 degrees a second, and 2400 degrees a second
        // squared (the hands, 0.35 m out, then accelerate at about 15 m/s^2).
        glm::vec3 now = faceBefore;
        now.y = 0.0f;
        glm::vec3 want = m_stance->facing;
        if (m_stance->pending && !m_stance->pending->arrived) { // walking up: the walk's own way
            want = m_loco->facing();
            want.y = 0.0f;
        }
        if (glm::dot(now, now) > 1e-6f && glm::dot(want, want) > 1e-6f) {
            now = glm::normalize(now);
            want = glm::normalize(want);
            const float angle = std::atan2(glm::dot(glm::cross(now, want), glm::vec3(0, 1, 0)), glm::dot(now, want));
            const float maxRate = glm::radians(240.0f), maxAccel = glm::radians(2400.0f);
            const float stopRate = std::copysign(std::sqrt(2.0f * maxAccel * std::abs(angle)), angle); // still able to stop on it
            const float aim = std::clamp(stopRate, -maxRate, maxRate);
            m_stanceTurn += std::clamp(aim - m_stanceTurn, -maxAccel * dt, maxAccel * dt);
            float turn = m_stanceTurn * dt;
            if (std::abs(turn) >= std::abs(angle) && turn * angle >= 0.0f) { // there this frame
                turn = angle;
                m_stanceTurn = 0.0f;
            }
            m_loco->setFacing(glm::angleAxis(turn, glm::vec3(0, 1, 0)) * now);
        } else if (glm::dot(want, want) > 1e-6f) {
            m_loco->setFacing(glm::normalize(want));
        }
        // D-51 (i): the swing comes from the top hand's side, so the stance stands beside the aimed point
        // (0.5 m to its left at a wall): in first person the view would turn with the body and the hit land
        // far right of the crosshair, out of sight. The eyes stay on the aimed point instead, turning at
        // most 240 degrees a second.
        if (m_rig.mode == khy::CameraRig::Mode::FirstPerson && m_rig.eyePoint) {
            const glm::vec3 look = m_stance->target - *m_rig.eyePoint;
            if (glm::dot(look, look) > 0.01f) {
                const glm::vec3 dir = glm::normalize(look);
                const float wantYaw = glm::degrees(std::atan2(dir.x, -dir.z));
                const float wantPitch = glm::degrees(std::asin(std::clamp(dir.y, -1.0f, 1.0f)));
                const float stepMax = 240.0f * dt;
                m_rig.yaw += std::clamp(std::remainder(wantYaw - m_rig.yaw, 360.0f), -stepMax, stepMax);
                m_rig.pitch = std::clamp(m_rig.pitch + std::clamp(wantPitch - m_rig.pitch, -stepMax, stepMax), m_rig.settings.pitchMin, m_rig.settings.pitchMax);
            }
        }
    }

    const glm::vec3 feet = world.characterPosition(m_player);
    if (feet.y < -20.0f) m_loco->teleport(spawn); // fell off the world

    // Aiming over the shoulder (player.aim): the engine rig eases it (CameraRig::aiming, Settings::aimArmLength).
    // The camera follows the feet where they're drawn (between the last two physics steps): the raw position
    // moves in 60 Hz jumps, which shakes the view on a faster screen, most of all while it turns. It never moves
    // on its own (Kees 2026-11-25 23:21; CameraRig::Settings::avoidWalls is off): what is in the way is cut away
    // round you (cutout below). The ray is only used if a game turns avoidWalls on.
    const glm::vec3 drawFeet = world.characterDrawPosition(m_player, m_app->fixedAlpha());
    firstPersonEyes(drawFeet, dt);
    if (g_seeThrough.set) { // the game's see-through, the same for every player (player.seeThrough); else the rig's own settings
        m_rig.settings.seeThrough = g_seeThrough.on;
        m_rig.settings.cutoutScreenShare = g_seeThrough.share;
        m_rig.settings.seeThroughLayers = g_seeThrough.layers;
        m_rig.settings.cutoutOutside = g_seeThrough.outside;
        m_rig.settings.seeThroughBlend = g_seeThrough.blend;
        m_rig.settings.cutoutInner = g_seeThrough.inner;
        m_rig.settings.cutoutEdge = g_seeThrough.edge;
        m_rig.settings.cutoutRadius = g_seeThrough.radius;
    }
    // Recoil (kick()): most of it comes back over about 0.2 s, so fast shots climb a little.
    if (std::fabs(m_kickBack) > 1e-4f) {
        const float back = m_kickBack * std::min(1.0f, dt * 9.0f);
        m_rig.addLook(0.0f, -back);
        m_kickBack -= back;
    }
    // Aiming (aimZoom): the view narrows and the camera comes closer, for this frame's camera only.
    if (aimZoom) m_aimBlend = std::clamp(m_aimBlend + (in.held("aim") && !m_controlsTaken ? 1.0f : -1.0f) * dt * 8.0f, 0.0f, 1.0f);
    const float fov = m_rig.settings.fovDegrees, arm = m_rig.settings.armLength, pivot = m_rig.settings.pivotHeight;
    m_rig.settings.fovDegrees = fov - 22.0f * m_aimBlend;
    m_rig.settings.armLength = arm - std::min(1.6f, arm * 0.45f) * m_aimBlend; // a close camera comes in less, never into you
    // Riding with player.ride{camera = ...}: its chase distance and height, eased in and out (m_rideCam 0..1); the
    // player's zoom still adds to it.
    m_rideCam = std::clamp(m_rideCam + ((m_ride.riding() && !m_ride.rigThing() && (m_rideArm > 0.0f || m_ridePivot > 0.0f)) ? 1.0f : -1.0f) * dt * 2.0f, 0.0f, 1.0f);
    if (m_rideCam > 0.0f) {
        const float e = m_rideCam * m_rideCam * (3.0f - 2.0f * m_rideCam);
        if (m_rideArm > 0.0f) m_rideArmUsed = m_rideArm;
        if (m_ridePivot > 0.0f) m_ridePivotUsed = m_ridePivot;
        if (m_rideArmUsed > 0.0f) m_rig.settings.armLength += e * (m_rideArmUsed - khy::CameraRig::Settings{}.armLength);
        if (m_ridePivotUsed > 0.0f) m_rig.settings.pivotHeight = pivot + e * (m_ridePivotUsed - pivot);
    }
    // G120 part 2: flat on the belly the camera comes down with the body (to pronePivot, 0.4 m over the feet, under the
    // lowest gap it lies under, 0.5 m), so it looks along the way in instead of from inside the slab over it.
    // KHY_OPTION_PRONE=off never lies flat.
    if (m_proneW > 0.001f) {
        const float now = m_rig.settings.pivotHeight;
        m_rig.settings.pivotHeight = now + (std::min(now, std::max(0.1f, pronePivot)) - now) * std::clamp(m_proneW, 0.0f, 1.0f);
    }
    m_rig.update(dt, drawFeet, [&world](const glm::vec3& from, const glm::vec3& dir, float maxDist) {
        const auto hit = world.raycast(from, dir, maxDist, [](khy::RigidWorld::BodyId, khy::RigidWorld::Motion m) { return m == khy::RigidWorld::Motion::Static; });
        return hit.hit ? hit.distance : maxDist;
    }, inputPlayer == 0 ? m_app->camera() : m_ownCamera);
    m_rig.settings.fovDegrees = fov;
    m_rig.settings.armLength = arm;
    m_rig.settings.pivotHeight = pivot;
    sideAndShake(drawFeet, dt);
    if (m_ride.rigThing()) rideCamera(inputPlayer == 0 ? m_app->camera() : m_ownCamera);
    updateRideHud();
    // The camera never moves on its own (Kees 2026-11-25 23:21): what is between it and you is cut away round you.
    // A friend's body online (Online.cpp: inputPlayer 99, no screen of its own) cuts nothing away.
    if (inputPlayer < int(m_app->lighting().cutouts.size())) {
        khy::showThroughWalls(m_app->lighting(), inputPlayer, m_rig);
        // From the camera the player sees: a script's held shot (camera.hold) is not the rig's, and rays from the rig's
        // own spot met other walls than the ones in the way (G433 PC n125: a house tour's held camera, nothing faded).
        metInTheWay(inputPlayer == 0 ? m_app->lastShownCamera().position : m_ownCamera.position, drawFeet);
    }
    g_updateTiming.mark(2);
    // The chest's height above the feet, eased (about a second): a step's bob rides on it, a crouch settles into it.
    if (m_carrySize > 0.0f) {
        if (const std::optional<glm::vec3> chest = bonePosition("spine_03")) {
            const float h = chest->y - drawFeet.y;
            m_carryChestRest = m_carryChestRest < 0.0f ? h : m_carryChestRest + (h - m_carryChestRest) * std::min(1.0f, dt * 1.2f);
        }
    } else {
        m_carryChestRest = -1.0f;
    }
    // The carried crate's sides for the hands, where it is drawn this frame.
    if (m_mannequin && m_carrySize > 0.0f) m_mannequin->carryBox(glm::vec3(carryFrame()[3]), m_carrySize * 0.5f, facing());
    // Drawn in first person too: you see your own body when you look down (the head folds away, firstPersonEyes).
    // Hands on a cart's grips (handsOn): the arms near straight, the elbows back and a little out and down, as a
    // barrow's pusher holds them (not winged out).
    if (glm::vec3 l, r; m_mannequin && !m_down && m_handsOn && m_handsOn(l, r)) {
        const glm::vec3 fwd = m_loco->facing();
        const glm::vec3 up(0.0f, 1.0f, 0.0f);
        const glm::vec3 right = glm::normalize(glm::cross(fwd, up));
        m_mannequin->hand(0, l, l - fwd * 0.4f - up * 0.05f - right * 0.08f);
        m_mannequin->hand(1, r, r - fwd * 0.4f - up * 0.05f + right * 0.08f);
        // Grips further than the arms reach (a walk carries the shoulders up and back): the body bows from the waist
        // just enough, as a barrow's pusher leans into it, when they are below the shoulders; above them (G335: a barrow
        // tipped over a skip's rim, grips 1.75 m up) a bow only lowers the shoulders, so the whole body leans from the
        // ankles instead. Eased at handsReach().speed degrees a second, at most handsReach().bow / .lean.
        const HandsReach& hr = m_handsReach;
        const glm::vec3 grip[2] = { l, r };
        float past = -1.0f;
        float above = -1.0f;
        for (int i = 0; i < 2; ++i) {
            past = std::max(past, glm::length(grip[i] - m_mannequin->shoulder(i)) - (m_mannequin->armLength(i) - hr.slack));
            above = std::max(above, grip[i].y - m_mannequin->shoulder(i).y);
        }
        const float stepMax = std::max(0.0f, hr.speed) * dt;
        float wantBow = 0.0f, wantLean = 0.0f;
        if (above > 0.0f && hr.lean > 0.0f) {
            // The shoulders as they would stand upright (last frame's lean taken back), then the least lean that reaches.
            const glm::vec3 ankles = m_mannequin->ankles();
            const glm::quat back = glm::angleAxis(-glm::radians(m_mannequin->leanNow()), -right);
            glm::vec3 upright[2];
            for (int i = 0; i < 2; ++i) {
                upright[i] = ankles + back * (m_mannequin->shoulder(i) - ankles);
                wantLean = std::max(wantLean, khy::leanToReach(ankles, upright[i], grip[i], m_mannequin->armLength(i) - hr.slack, right, hr.lean));
            }
            // What is still out of reach at that lean (the grips past any lean from where the feet stand): the game steps
            // him closer while this is over a few cm (handsShort).
            const glm::quat to = glm::angleAxis(glm::radians(wantLean), -right);
            m_handsShort = 0.0f;
            for (int i = 0; i < 2; ++i)
                m_handsShort = std::max(m_handsShort, glm::length(grip[i] - (ankles + to * (upright[i] - ankles))) - (m_mannequin->armLength(i) - hr.slack));
        } else {
            const float lever = std::max(0.2f, glm::length(m_mannequin->shoulder(0) - m_mannequin->bendPivot()));
            const float need = m_mannequin->bendNow() + glm::degrees(past / lever);
            wantBow = std::clamp(need, 0.0f, std::max(0.0f, hr.bow));
            m_handsShort = std::max(0.0f, glm::radians(need - wantBow) * lever); // what the bow's cap leaves short
        }
        m_handsBow += std::clamp(wantBow - m_handsBow, -stepMax, stepMax);
        m_handsLean += std::clamp(wantLean - m_handsLean, -stepMax, stepMax);
        m_mannequin->bend(m_handsBow, right);
        m_mannequin->lean(m_handsLean, right);
        m_handsBowing = true;
    } else if (m_handsBowing && m_mannequin) {
        const float stepMax = std::max(0.0f, m_handsReach.speed) * dt;
        const glm::vec3 right = glm::normalize(glm::cross(m_loco->facing(), glm::vec3(0.0f, 1.0f, 0.0f)));
        m_handsBow = std::max(0.0f, m_handsBow - stepMax);
        m_handsLean = std::max(0.0f, m_handsLean - stepMax);
        m_mannequin->bend(m_handsBow, right);
        m_mannequin->lean(m_handsLean, right);
        m_handsBowing = m_handsBow > 0.0f || m_handsLean > 0.0f;
        m_handsShort = 0.0f;
    }
    // Knocked out (setDown): the script's ragdoll draws and places the body, so the walk doesn't.
    const bool shown = !m_bodyHidden && !m_ride.riding() && !(hideBodyInFirstPerson && firstPerson()); // seated: the copy shows
    if (m_mannequin && !m_down) {
        // Where the player means to go (the stick times the pace asked for): the stair gait's steps lead with it.
        const khy::Locomotion::Settings& ls = m_loco->settings();
        m_mannequin->setIntent(li.move * (li.fast ? ls.sprintSpeed : li.slow ? ls.walkSpeed : ls.runSpeed));
        m_mannequin->update(*m_loco, world, m_player, drawFeet, shown, dt);
    }
    g_updateTiming.mark(3);
    updateSkin();
    playSteps(dt);
    if (onHeldCpp && m_heldModel && m_mannequin) {
        const std::optional<glm::vec3> top = heldTop(), head = heldHead();
        if (top && head) onHeldCpp(*top, *head, m_mannequin->heldRaise());
    }
    // Task 133k: what the script carries with the held item goes where the body put it this frame.
    if (m_onHeldRef && m_heldModel) {
        const std::optional<glm::vec3> top = heldTop(), head = heldHead();
        auto* scripts = m_app->getModule<khy::ScriptModule>();
        if (top && head && scripts) {
            const float raise = m_mannequin->heldRaise();
            scripts->vm().callRef(m_onHeldRef, m_onHeldSource, [&](lua_State* L) {
                khy::ScriptVM::pushVec3(L, *top);
                khy::ScriptVM::pushVec3(L, *head);
                lua_pushnumber(L, static_cast<lua_Number>(raise));
                return 3;
            });
        }
    }
    g_updateTiming.mark(4);
    g_updateTiming.end();
}

// sideView() and shake(), over the rig's camera.
void PlayerModule::sideAndShake(const glm::vec3& drawFeet, float dt) {
    khy::Camera& cam = inputPlayer == 0 ? m_app->camera() : m_ownCamera;
    const bool want = m_sideWanted && !firstPerson();
    m_sideWanted = false;
    const float before = m_side;
    m_side = std::clamp(m_side + (want ? dt : -dt) * 3.5f, 0.0f, 1.0f);
    if (m_side > 0.0f) {
        const glm::vec3 f = m_loco->facing();
        glm::vec3 face(f.x, 0.0f, f.z);
        face = glm::length(face) > 1e-4f ? glm::normalize(face) : glm::vec3(0.0f, 0.0f, -1.0f);
        const glm::vec3 right = glm::normalize(glm::cross(face, glm::vec3(0.0f, 1.0f, 0.0f)));
        if (before <= 0.0f) m_sideSign = glm::dot(cam.position - drawFeet, right) < 0.0f ? -1.0f : 1.0f;
        const float s = m_side * m_side * (3.0f - 2.0f * m_side); // smoothstep
        const glm::vec3 eye = m_sideFocus + glm::vec3(0.0f, m_sideLift, 0.0f);
        glm::vec3 out = (right * (m_sideSign * 2.4f) + face * 1.0f + glm::vec3(0.0f, 1.2f, 0.0f)) * m_sideDistance;
        const float len = glm::length(out);
        const auto hit = m_rigid->world().raycast(eye, out / len, len);
        if (hit.hit) out *= std::max(0.25f, (hit.distance - 0.2f) / len);
        cam.position = glm::mix(cam.position, eye + out, s);
        cam.target = glm::mix(cam.target, eye, s);
    }
    if (m_shake > 1e-4f) { // a random nudge each frame, dying away in about 0.5 s
        auto r = [this] {
            m_shakeSeed ^= m_shakeSeed << 13;
            m_shakeSeed ^= m_shakeSeed >> 17;
            m_shakeSeed ^= m_shakeSeed << 5;
            return float(m_shakeSeed >> 8) / 16777216.0f * 2.0f - 1.0f;
        };
        const glm::vec3 nudge(r() * m_shake, r() * m_shake, r() * m_shake);
        cam.position += nudge;
        cam.target += nudge * 0.5f;
        m_shake *= std::exp(-dt * 6.0f);
    }
}

glm::vec3 PlayerModule::feet() const { return m_loco ? m_rigid->world().characterDrawPosition(m_player, m_app->fixedAlpha()) : spawn; }
bool PlayerModule::moving() const { return groundSpeed() > 0.4f; }
float PlayerModule::groundSpeed() const { return m_loco ? m_loco->groundSpeed() : 0.0f; }

void PlayerModule::rideCamera(khy::Camera& cam) {
    auto* scripts = m_app->getModule<khy::ScriptModule>();
    auto* models = m_app->getModule<khy::ModelModule>();
    glm::vec3 eye, look, chase;
    if (!scripts || !models || !m_ride.rigCameras(*scripts, *models, eye, look, chase)) return;
    m_ride.setCockpit(firstPerson());
    if (firstPerson()) { // the cockpit: at its eye, looking where the mouse turns (starting the way the cockpit looks)
        const float yaw = glm::radians(m_rig.yaw), pitch = glm::radians(m_rig.pitch); // yaw 0 looks along -z, pitch up +
        cam.position = eye;
        cam.target = eye + glm::vec3(std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch));
    } else { // the chase camera: at its place, looking at the seat
        const glm::vec3 seat = glm::vec3(models->transform(m_ride.body())[3]) + glm::vec3(0.0f, 1.0f, 0.0f);
        cam.position = chase;
        cam.target = seat;
    }
    cam.up = glm::vec3(0.0f, 1.0f, 0.0f);
}

void PlayerModule::updateRideHud() {
    auto* scripts = m_app ? m_app->getModule<khy::ScriptModule>() : nullptr;
    const khy::interact::Entry* e = m_ride.rigThing() && scripts ? scripts->interactionsOf(m_ride.rigThing()) : nullptr;
    const bool want = e && !e->vehicle.empty() && e->vehicle.hud && inputPlayer == 0;
    if (!want) {
        if (m_rideHud && m_rideHud->doc) m_rideHud->doc.hide();
        return;
    }
    if (!m_rideHud) m_rideHud = std::make_unique<RideHud>();
    if (!m_rideHud->doc) {
        if (m_rideHud->tried) return;
        m_rideHud->tried = true;
        auto* ui = m_app->getModule<khy::UiModule>();
        if (!ui || !ui->running()) return;
        m_rideHud->doc = ui->loadText(khy::uipages::text("vehicle_hud"), khy::uipages::url("vehicle_hud"));
        if (!m_rideHud->doc) return;
    }
    // One row a stick (its knob along the track, -1..1) and one an arm joint (its angle).
    const auto& now = m_ride.rigControls();
    std::string rows;
    char line[256];
    for (const khy::interact::VehicleControl& c : e->vehicle.controls) {
        const auto it = now.find(c.name);
        const float d = it == now.end() ? 0.0f : std::clamp(it->second, -1.0f, 1.0f);
        std::snprintf(line, sizeof line, "<div class=\"row\"><span class=\"label\">%s</span><span class=\"track\"><span class=\"mid\"></span>"
                      "<span class=\"knob\" style=\"left: %.0f%%;\"></span></span></div>", c.name.c_str(), double((d + 1.0f) * 50.0f));
        rows += line;
    }
    for (const khy::interact::VehicleJoint& j : e->vehicle.joints) {
        const auto it = now.find(j.name);
        std::snprintf(line, sizeof line, "<div class=\"row\"><span class=\"label\">%s</span><span class=\"value\">%.0f&#176;</span></div>",
                      j.name.c_str(), double(it == now.end() ? 0.0f : it->second));
        rows += line;
    }
    if (rows != m_rideHud->shown) {
        m_rideHud->shown = rows;
        if (khy::ui::Element el = m_rideHud->doc.find("rows")) el.setMarkup(rows);
    }
    m_rideHud->doc.show();
}

bool PlayerModule::sitIn(int vehicle, std::string* why) {
    auto* scripts = m_app ? m_app->getModule<khy::ScriptModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<khy::ModelModule>() : nullptr;
    if (!scripts || !models || !m_rigid || !m_player) {
        if (why) *why = "this game can't seat the player";
        return false;
    }
    if (m_ride.riding()) stopRiding();
    if (!m_ride.start(*scripts, *models, vehicle, bodyInstance(), why)) return false;
    m_ride.drives = false;
    m_rideArm = 0.0f;
    m_ridePivot = 0.0f;
    m_rigid->world().setCharacterKinematic(m_player, true); // carried by the seat
    return true;
}

bool PlayerModule::driveRig(khy::ModelModule::InstanceId thing, std::string* why) {
    auto* scripts = m_app ? m_app->getModule<khy::ScriptModule>() : nullptr;
    auto* models = m_app ? m_app->getModule<khy::ModelModule>() : nullptr;
    if (!scripts || !models || !m_rigid || !m_player) {
        if (why) *why = "this game can't seat the player";
        return false;
    }
    const khy::interact::Entry* e = models->instanceModel(thing) ? scripts->interactionsOf(thing) : nullptr;
    if (!e || e->vehicle.empty()) {
        if (why) *why = "this thing has no vehicle rig (Animation Studio, Object tab, Vehicle)";
        return false;
    }
    if (m_ride.riding()) stopRiding();
    if (!m_ride.startRig(*scripts, *models, thing, bodyInstance(), why)) return false;
    // Looking the way the cockpit looks (as player.ride).
    glm::vec3 eye, look, chase;
    if (m_ride.rigCameras(*scripts, *models, eye, look, chase)) {
        m_rig.yaw = glm::degrees(std::atan2(look.x, -look.z));
        m_rig.pitch = glm::degrees(std::asin(std::clamp(look.y, -1.0f, 1.0f)));
    }
    m_ride.drives = true;
    m_rideArm = 0.0f;
    m_ridePivot = 0.0f;
    m_rigid->world().setCharacterKinematic(m_player, true); // carried by the seat
    return true;
}

void PlayerModule::stopRiding() {
    if (!m_ride.riding()) return;
    auto* scripts = m_app->getModule<khy::ScriptModule>();
    auto* models = m_app->getModule<khy::ModelModule>();
    const glm::vec3 beside = m_ride.stop(*scripts, *models);
    m_rigid->world().setCharacterKinematic(m_player, false);
    m_loco->teleport(beside);
    m_rigid->world().setCharacterVelocity(m_player, glm::vec3(0.0f));
    if (m_mannequin) m_mannequin->noteTeleport();
}

// Task 122d: low spaces. The ceiling over the feet and a little ahead (where it is going, so it
// ducks before its head gets there) picks standing, a crouch (the crouch walk, a shorter capsule)
// or a crawl on hands and knees (PlayerCrawl.h, a capsule about as tall as the crawling body). It
// stands up again only where the taller capsule fits (RigidWorld::setCharacterHeight says).
// PlayerModule::showSoles: last frame's sole casts (PlayerBody::soleView), drawn over everything (RIL demo 25).
void PlayerModule::drawSoles() {
    auto* lines = m_app ? m_app->getModule<khy::DebugDrawModule>() : nullptr;
    if (!lines) return;
    const glm::vec3 orange(1.0f, 0.45f, 0.05f), white(0.9f);
    for (const PlayerBody::SoleView& s : m_mannequin->soleView()) {
        const bool stands = s.found && s.lift > 0.0f;
        for (const glm::vec3& p : s.points) lines->cross(p, 0.008f, stands ? orange : white, true);
        if (!s.found) continue;
        // The face that stopped this half: a square of 8 cm in its plane, and the way it points.
        const glm::vec3 n = glm::normalize(s.normal);
        const glm::vec3 side = glm::normalize(glm::cross(n, std::abs(n.x) < 0.9f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 0.0f, 1.0f)));
        const glm::vec3 along = glm::cross(n, side);
        const glm::vec3 corner[4] = {s.hit + (side + along) * 0.04f, s.hit + (side - along) * 0.04f, s.hit - (side + along) * 0.04f, s.hit - (side - along) * 0.04f};
        for (int i = 0; i < 4; ++i) lines->line(corner[i], corner[(i + 1) % 4], orange, 0.004f, true);
        lines->line(s.hit, s.hit + n * 0.06f, orange, 0.004f, true);
    }
}

void PlayerModule::updatePosture(khy::Locomotion::Input& li, float dt) {
    khy::RigidWorld& world = m_rigid->world();
    // Task G120 (Kees 2026-11-26): the room over the way in, from his four forward rays (head, torso,
    // hips, knees) and up rays (khy/LowGap.h), picks standing, a duck (back and neck bent, the capsule
    // cut to the room), a crouch (ducking further for a lower roof) or a crawl on hands and knees.
    // G876: tunable (was a fresh default each frame). G120 part 2: under a gap too low for hands and knees
    // (lowGap.proneRoom) it lies flat, the army crawl, in a lowGap.proneCapsule capsule. KHY_OPTION_PRONE=off: the crawl
    // is the lowest (before).
    static const bool proneOn = [] {
        const char* v = std::getenv("KHY_OPTION_PRONE");
        return !(v && std::string(v) == "off");
    }();
    khy::LowGapSettings gap = lowGap;
    gap.prone = gap.prone && proneOn;
    const glm::vec3 feet = world.characterPosition(m_player);
    glm::vec3 ahead = glm::length(li.move) > 0.1f ? glm::normalize(glm::vec3(li.move.x, 0.0f, li.move.z)) : m_loco->facing();
    ahead.y = 0.0f;
    // Task 196b (the 196 PC run: the player ended on hands and knees in the spar): a ceiling is the
    // level's (static or kinematic), never a moving body over you, such as a sparring partner's
    // ragdoll leaning in, a thrown crate or a swinging lamp.
    // CB 2026-11-26 (PC film b67, PROOF=c4throw WALK=1: stuck for good in a C4 hole): a breakable wall's pieces are
    // dynamic bodies held by their bonds, so the wall over the hole was no ceiling and the body never ducked under it.
    // A heavy body (a wall piece, roofMinMass and up) counts as the level here; a ragdoll's limbs and loose stones never
    // weigh that much.
    // Nor the cart he pushes and what rides in it (kinematic, ahead of his knees: he crawled up the ramp behind it).
    // G876: roofMinMass (was kHeavy 80 kg).
    const float heavy = roofMinMass;
    const auto level = [this, &world, heavy](khy::RigidWorld::BodyId b, khy::RigidWorld::Motion m) {
        return (m != khy::RigidWorld::Motion::Dynamic || world.mass(b) >= heavy) &&
               std::find(m_roomIgnore.begin(), m_roomIgnore.end(), b) == m_roomIgnore.end();
    };
    const khy::LowGapProbe probe = khy::probeLowGap(world, feet, ahead, gap, level);
    const float ceiling = probe.room;
    m_ceiling = ceiling;
    const bool onGround = m_loco->state() == khy::Locomotion::State::Ground;
    khy::LowGapPosture p = onGround ? khy::choosePosture(ceiling, gap, m_crouchToggle) : khy::LowGapPosture::Stand;
    if (onGround && !autoPostureNow()) {
        // (CB) only what the player asked for: lying, a crouch or standing. Up where there is no room fails below
        // (setCharacterHeight: the taller capsule doesn't fit), so the body stays low there until it does.
        // Lying down (m_lie) under a gap too low for hands and knees: flat on the belly.
        const bool flat = khy::choosePosture(ceiling, gap) == khy::LowGapPosture::Prone;
        p = m_lie ? (flat ? khy::LowGapPosture::Prone : khy::LowGapPosture::Crawl) : m_crouchToggle ? khy::LowGapPosture::Crouch : khy::LowGapPosture::Stand;
    }
    const int want = p == khy::LowGapPosture::Prone ? 3 : p == khy::LowGapPosture::Crawl ? 2 : p == khy::LowGapPosture::Crouch ? 1 : 0;
    // Lower at once; up only where the taller capsule fits. Flat, the capsule is narrower too (khy::postureRadius).
    const float height = khy::postureCapsule(p, ceiling, gap);
    const float standRadius = khy::RigidWorld::CharacterDesc{}.radius; // the capsule addCharacter made
    const float radius = khy::postureRadius(p, standRadius, gap);
    const bool reshape = std::abs(radius - world.characterRadius(m_player)) > 1e-3f;
    if (want != m_posture || reshape || std::abs(height - world.characterHeight(m_player)) > 0.01f) {
        const bool fits = reshape ? world.setCharacterShape(m_player, height, radius) : world.setCharacterHeight(m_player, height);
        // KHY_POSTURE_LOG: a change refused for want of room is logged once, then once more when it is done, with the frames it
        // waited (G120 part 2: 62 lines while the crawl roof's end was still over the back). KHY_POSTURE_LOG=every: each refused
        // frame, as before.
        static const char* const postureLogEnv = std::getenv("KHY_POSTURE_LOG");
        static const bool postureLog = postureLogEnv != nullptr;
        static const bool everyFrame = postureLog && std::string(postureLogEnv) == "every";
        if (want != m_posture) {
            const bool waited = m_refusedWant == want;
            if (!fits) {
                if (!waited) m_refusedFrames = 0;
                m_refusedWant = want;
                ++m_refusedFrames;
            }
            if (postureLog && (fits || !waited || everyFrame)) {
                const std::string how = !fits ? std::string(everyFrame ? "no room" : "no room (waits; logged again when done)")
                                        : waited ? "done, after " + std::to_string(m_refusedFrames) + " frames with no room"
                                                 : std::string("done");
                khy::log::get("Player")->info("posture {} -> {} (ceiling {:.2f} m, capsule {:.2f} m, rays head {} torso {} hips {} knees {}, crouch toggle {}): {}", m_posture,
                                              want, ceiling, height, probe.hit[0], probe.hit[1], probe.hit[2], probe.hit[3], m_crouchToggle, how);
            }
            if (fits) m_refusedWant = -1;
        }
        if (fits) m_posture = want;
    }
    if (want == m_posture) m_refusedWant = -1; // it no longer wants the refused one
    // Task 122e: crawling at 0.42 m/s (was 0.6). With three limbs down at a time a swinging hand
    // covers its step in a quarter of the time the body does: at 0.6 m/s it swung at 3.4 m/s,
    // past a person's limits (2.5); at 0.42 it peaks near 2.3. Adults crawl at about 0.4-0.7 m/s.
    // And no faster while still getting up off the hands and knees (the body walked off at
    // 1.4 m/s at once and the crawling knee swung at 6.7 m/s to keep up).
    const float crawlDrawn = m_mannequin ? m_mannequin->crawl().state().weight : 0.0f;
    li.crouch = li.crouch || m_posture > 0 || crawlDrawn > 0.05f;
    // G876: the crouch walk's speed is locomotion.crouchSpeed as tuned (player_tuning.json, player.tune, player.speedScale);
    // it was 1.4 written over that field every frame, so those never reached the crouch walk. The field carries the crawl's
    // blend, so a value there that is not the one written last frame is a new tuning.
    float& crouchField = m_loco->settings().crouchSpeed;
    if (m_crouchWalk < 0.0f || crouchField != m_crouchWrote) m_crouchWalk = crouchField;
    // G120 part 2: flat on the belly at proneSpeed; on hands and knees the crawl's speed eases to it going down or up.
    const float proneDrawn = m_mannequin ? m_mannequin->crawl().state().flat : 0.0f;
    crouchField = khy::postureWalkSpeed(m_posture, m_crouchWalk, crawlSpeed, crawlDrawn, proneSpeed, proneDrawn);
    m_crouchWrote = crouchField;
    if (m_posture > 0 || crawlDrawn > 0.05f) li.fast = false;
    const float k = 1.0f - std::exp(-std::max(0.0f, postureEase) * std::max(0.0f, dt));
    m_crouchW += ((m_posture == 1 ? 1.0f : 0.0f) - m_crouchW) * k;
    m_crawlW += ((m_posture >= 2 ? 1.0f : 0.0f) - m_crawlW) * k;
    m_proneW += ((m_posture == 3 ? 1.0f : 0.0f) - m_proneW) * (1.0f - std::exp(-std::max(0.0f, proneCameraEase) * std::max(0.0f, dt)));
    // The duck: how high over the floor the head bone may be, metres (the head's top is about 0.2 m over
    // the bone). Down at once with the room, back up eased.
    constexpr float kOpen = 3.0f; // (headTop: G876, tunable; was a constant 0.2)
    // (CB, Kees 16 Dec 00:33: "being close to the vehicle makes him do some weird animation where he bends down"): with
    // the automatic posture off nothing ducks by itself either. A parked 1800 kg truck weighs over roofMinMass, so its body
    // edge counted as a low roof and bent the back and neck [theory from code; KHY_POSTURE_LOG shows the ceiling].
    static const bool envDuck = std::getenv("KHY_AUTO_DUCK") != nullptr;
    const bool ducks = autoPostureNow() || autoDuck || envDuck;
    const float headRoom = (m_posture >= 2 || !ducks) ? kOpen : std::min(kOpen, ceiling - gap.margin - headTop);
    m_headShare = headRoom < m_headShare ? headRoom : m_headShare + (headRoom - m_headShare) * k;
    if (m_mannequin) {
        m_mannequin->setPosture(m_posture == 1 ? 1.0f : m_crouchW, m_posture >= 2 ? 1.0f : 0.0f);
        m_mannequin->crawl().setFlat(m_posture == 3 ? 1.0f : 0.0f); // G120 part 2: down onto the belly, eased there
        m_mannequin->setHeadRoom(m_headShare);
    }
}

void PlayerModule::render(const khy::RenderContext& ctx) {
    if (m_loco && !m_parked && m_crate && m_carrySize > 0.0f && m_carryDraw) m_crate->draw(ctx, carryFrame(), 0.0f, 0.8f);
    if (!m_loco || !m_body || m_parked || m_rig.mode == khy::CameraRig::Mode::FirstPerson) return;
    const glm::vec3 feet = m_rigid->world().characterDrawPosition(m_player, m_app->fixedAlpha());
    const glm::mat4 t = glm::rotate(glm::translate(glm::mat4(1.0f), feet), glm::radians(-m_loco->facingYaw()), glm::vec3(0, 1, 0));
    m_body->draw(ctx, t, 0.0f, 0.6f);
}

void PlayerModule::renderShadow(const khy::ShadowRenderContext& ctx) {
    if (m_loco && !m_parked && m_crate && m_carrySize > 0.0f && m_carryDraw) m_crate->drawShadow(ctx, carryFrame());
    if (!m_loco || !m_body || m_parked) return;
    const glm::vec3 feet = m_rigid->world().characterDrawPosition(m_player, m_app->fixedAlpha());
    m_body->drawShadow(ctx, glm::rotate(glm::translate(glm::mat4(1.0f), feet), glm::radians(-m_loco->facingYaw()), glm::vec3(0, 1, 0)));
}

// Full-body first person (Kees 2026-11-24): the camera at the eyes of the body you see, the
// head folded into the neck so it doesn't fill the view, the eye height steadied against the
// step bob (khy/FirstPersonBody.h). The drawn copy is the skin when there is one, else the mannequin.
void PlayerModule::firstPersonEyes(const glm::vec3& drawFeet, float dt) {
    m_rig.eyePoint.reset();
    auto* models = m_app ? m_app->getModule<khy::ModelModule>() : nullptr;
    if (!models || !m_mannequin || !m_mannequin->loaded()) return;
    const bool skinned = m_skin && m_skin->instance && m_skin->rig;
    const khy::ModelModule::InstanceId drawn = skinned ? m_skin->instance : m_mannequin->instance();
    if (!drawn) return;
    if (drawn != m_fpOn) {
        if (m_fpOn) models->setShadowFromUnmodified(m_fpOn, false);
        if (m_fpOn) models->setPoseModifier(m_fpOn, nullptr);
        m_fpOn = drawn;
        const khy::ModelData& drawnRig = skinned ? *m_skin->rig : m_mannequin->rig();
        // The neck and collar fold away with the head, so the eyes sit nearer the head joint and a steep
        // look down sees past the chest to the legs and feet (FirstPersonBody::Settings::foldNeck; Kees B3).
        m_fp.settings.foldNeck = true;
        if (tuneFirstPerson) tuneFirstPerson(m_fp.settings); // a game's own eyes (Kreative Destruction: further forward)
        if (!m_tuning.empty()) khy::settingRefsFromJson(m_tuning, khy::FirstPersonBody::settingRefs(m_fp.settings, "firstPerson.")); // G876
        const bool found = m_fp.attach(drawnRig);
        khy::log::get("Player")->info("first person: eyes at bone '{}' of the {}", found ? drawnRig.bones[size_t(m_fp.headBone())].name : std::string("(no head bone)"),
                                      skinned ? "skin" : "mannequin");
        if (found)
            models->setPoseModifier(drawn, [this](std::vector<glm::mat4>& bones, float) {
                m_fp.modify(bones, m_rig.mode == khy::CameraRig::Mode::FirstPerson);
            });
        // Split screen (Kees 2026-11-25 19:31, "why is the head missing"): the folded head only in
        // this player's own view; the other views draw an unfolded twin (engine, CB 1.29).
        if (found && inputPlayer >= 0 && inputPlayer < 32) models->setModifierViews(drawn, 1u << uint32_t(inputPlayer));
    }
    // the shadow with the head (the drawn copy's head is folded away in first person only)
    models->setShadowFromUnmodified(drawn, fullShadowInFirstPerson && m_rig.mode == khy::CameraRig::Mode::FirstPerson && m_fp.attached());
    if (m_rig.mode != khy::CameraRig::Mode::FirstPerson || !m_fp.attached()) {
        m_fp.reset();
        return;
    }
    m_rig.eyePoint = m_fp.eye(models->transform(drawn), drawFeet, m_rig.yaw, m_rig.pitch, dt);
}

// ---------------------------------------------------------------- task 122: skin and gestures

bool PlayerModule::skin(khy::ModelModule::ModelId model) {
    auto* models = m_app ? m_app->getModule<khy::ModelModule>() : nullptr;
    if (!models || !m_mannequin || !m_mannequin->loaded()) return false;
    if (m_skin && m_skin->instance) {
        if (m_fpOn == m_skin->instance) m_fpOn = 0; // firstPersonEyes moves to the new drawn copy
        models->remove(m_skin->instance);
    }
    m_skin.reset();
    if (!model) return true;
    const khy::ModelData* d = models->model(model);
    if (!d || d->bones.empty()) return false;
    auto s = std::make_unique<Skin>();
    s->model = model;
    s->retarget = khy::PoseRetarget(m_mannequin->rig(), *d, khy::matchBones(m_mannequin->rig(), *d), true);
    // A person needs at least the hips, the spine, the arms and the legs to follow.
    if (!s->retarget.valid() || s->retarget.match().matched < 15) {
        khy::log::get("Player")->warn("player.skin: only {} bones match the mannequin's; keeping the mannequin",
                                      s->retarget.valid() ? s->retarget.match().matched : 0);
        return false;
    }
    s->rig = d;
    s->pins = khy::RetargetPins(m_mannequin->rig(), *d, s->retarget.placement());
    // KHY_SKIN_PINS=0: the plain retarget (to compare).
    if (const char* e = std::getenv("KHY_SKIN_PINS"); e && e[0] == '0') s->pins = khy::RetargetPins{};
    s->instance = models->spawn(model, models->transform(m_mannequin->instance()));
    khy::log::get("Player")->info("player.skin: {} of the mannequin's bones drive the character", s->retarget.match().matched);
    m_skin = std::move(s);
    updateSkin();
    return true;
}

// Footsteps from the mannequin's feet: the ground's material picks the sound (footstep.dirt on sand).
void PlayerModule::playSteps(float dt) {
    if (!m_mannequin || !m_mannequin->loaded()) return;
    auto* audio = m_app->getModule<khy::AudioModule>();
    auto* models = m_app->getModule<khy::ModelModule>();
    if (!audio || !models) return;
    if (!m_steps) {
        m_steps = std::make_unique<Steps>();
        m_steps->bound = m_steps->feet.bind(m_mannequin->rig());
    }
    if (!m_steps->bound) return;
    const std::vector<glm::mat4>* locals = models->boneLocals(m_mannequin->instance());
    const khy::ModelData& rig = m_mannequin->rig();
    if (!locals || locals->size() != rig.bones.size()) return;
    m_stepBones.resize(locals->size());
    for (size_t b = 0; b < locals->size(); ++b) { // parents come first in the bone list
        const int parent = rig.bones[b].parent;
        m_stepBones[b] = parent >= 0 ? m_stepBones[static_cast<size_t>(parent)] * (*locals)[b] : (*locals)[b];
    }
    const bool grounded = m_loco->state() == khy::Locomotion::State::Ground;
    m_steps->feet.update(m_stepBones, models->transform(m_mannequin->instance()), m_rigid->world(), audio, m_loco->groundSpeed(), grounded, dt);
}

// After the mannequin is posed: the skin takes its pose and its place, the mannequin hides.
void PlayerModule::updateSkin() {
    if (!m_skin || !m_skin->instance || !m_mannequin) return;
    auto* models = m_app->getModule<khy::ModelModule>();
    const khy::ModelModule::InstanceId body = m_mannequin->instance();
    std::vector<glm::mat4>* from = models->boneLocals(body);
    std::vector<glm::mat4>* to = models->boneLocals(m_skin->instance);
    if (!from || !to) return;
    m_skin->retarget.apply(*from, *to);
    // Other proportions put the same turns' hands and feet elsewhere: a foot
    // the mannequin holds still slid on the character, a hand on a handle
    // went into the lantern (task 122b). The ends go where the mannequin's are.
    if (m_skin->pins.valid() && m_skin->rig) m_skin->pins.apply(m_mannequin->rig(), *from, *m_skin->rig, *to);
    const bool shown = true; // first person too (firstPersonEyes folds the head away)
    models->setTransform(m_skin->instance, models->transform(body) * m_skin->retarget.placement());
    models->setVisible(m_skin->instance, shown);
    models->setVisible(body, false);
}

// player.reach, player.pickUp, player.look, player.gestures, player.gesture, player.skin.
void PlayerModule::registerGesturesLua() {
    auto* scripts = m_app->getModule<khy::ScriptModule>();
    if (!scripts) return;
    khy::ScriptVM& vm = scripts->vm();
    auto noBody = [](lua_State* L) {
        lua_pushboolean(L, 0);
        lua_pushstring(L, "the player has no animated body (assets/animations missing)");
        return 2;
    };
    // player.hand("left"|"right") -> Vec: where that hand was drawn last frame (world), or nil (task 122g:
    // a thrown stone sits in the hand and leaves from it).
    vm.registerFunction("player", "hand", [this](lua_State* L) {
        const char* side = luaL_optstring(L, 1, "right");
        const std::optional<glm::vec3> at = m_mannequin ? m_mannequin->gestures().drawnHand(std::string(side) == "left" ? 0 : 1) : std::nullopt;
        if (!at) {
            lua_pushnil(L);
            return 1;
        }
        khy::ScriptVM::pushVec3(L, *at);
        return 1;
    });
    // player.seeThrough([on [, share [, layers [, outside]]]]) -> on, share, layers, outside: the camera's see-through for every player
    // (khy::CameraRig::Settings::seeThrough; Kees 2026-11-26): what is on `layers` (physics.layer("Walls"), a mask)
    // between the camera and you is hidden in a circle round you, `share` of the screen (0..1, 0.8 to start with).
    // Nothing else is, and characters and what they hold never are. Chaos Buddies: arena.lua turns it on for its walls.
    // `outside` (0..1, 0.5 to start with): how see-through the rest of the wall in the way is, outside the circle.
    // `ease` (7th, s, 0 to start with): how long a script body takes to fade in once met and back out after (G433c, Kees
    // 2026-12-08: walk through a house "at a normal pace ... without seeing things just randomly disappear"); left out,
    // what an earlier call gave. A body spawned with a fadeGroup fades with its whole group (physics.box fadeGroup).
    // player.cameraFade([on [, amount [, width [, edge [, layers [, outside [, ease]]]]]]]) -> on, amount, width, edge, layers, outside, ease: the camera fade for every player (Kees 2026-12-06,
    // G117: "everything that is in the ray area that is not the player or an opponent gets semi-transparent ... where you
    // can see the character and the object still a little bit, and no ... little square thingy"). What is between the
    // camera and you, in a cone `width` m wide round your middle (2.4 to start with: your whole body) and a circle a third of the screen wide, on any layer, turns `amount`
    // see-through (0..1, 0.75 to start with: a quarter of it still shows), eased in and out; walls fade in a soft circle,
    // other objects whole. Characters and what they hold never fade. The camera only stops at the ground, never at a wall.
    // It replaces player.seeThrough's cut while on. `edge` (0..1): how see-through at the circle's rim, `amount` at its
    // middle, eased between (Kees 2026-12-06 n89, G339: 0.95 round the character, 0.8 for the rest); left out, `amount`
    // all across.
    // player.cameraFadeShadows([on]) -> on: whether a script body the camera fade has faded more than half way still
    // casts its shadow (true to start with). Coordinator 2026-12-09 for the houses: faded storeys stop casting, so the
    // rooms under a faded roof are lit, not dim.
    vm.registerFunction("player", "cameraFadeShadows", [](lua_State* L) {
        if (lua_isboolean(L, 1)) g_seeThrough.shadows = lua_toboolean(L, 1) != 0;
        lua_pushboolean(L, g_seeThrough.shadows ? 1 : 0);
        return 1;
    });
    // player.cameraFadeGroups([groups]) -> count: the fade groups (physics.box fadeGroup) the camera fade fades whether
    // its rays meet them or not, eased the same way; a table of numbers, nil or {} for none. Each call replaces the
    // last. For what fills the view from close by without being between the camera and you, such as the storeys above
    // you and the roof of the house you are in (PC n134: a dark slab over the top half of the view at the front door).
    // player.cameraFadeItems([amount]) -> amount: items between the camera and you (any model copy that is not a
    // character, not held and not on the fade's wall layers) fade whole to amount, 0 solid .. 1 gone (Kees 2026-12-09:
    // 0.75, "you can almost see through them, but you can still see their outlines"). 0 to start with: they stay solid.
    vm.registerFunction("player", "cameraFadeItems", [](lua_State* L) {
        if (lua_isnumber(L, 1)) g_seeThrough.items = std::clamp(float(lua_tonumber(L, 1)), 0.0f, 1.0f);
        lua_pushnumber(L, static_cast<lua_Number>(g_seeThrough.items));
        return 1;
    });
    vm.registerFunction("player", "cameraFadeGroups", [](lua_State* L) {
        if (lua_gettop(L) >= 1) khy::script_body::readFadeGroups(L, 1, g_seeThrough.groups);
        lua_pushinteger(L, lua_Integer(g_seeThrough.groups.size()));
        return 1;
    });
    vm.registerFunction("player", "cameraFade", [](lua_State* L) {
        g_seeThrough.set = true;
        if (lua_isboolean(L, 1)) g_seeThrough.on = lua_toboolean(L, 1) != 0;
        g_seeThrough.blend = true;
        // A circle round you of a third of the screen too, so the camera inside a wall still sees you (G117 film 1:
        // with only the 1.2 m cone the wall filled the screen round a small window).
        g_seeThrough.share = 0.35f;
        // `outside` (6th, 0..1): how see-through the rest of the wall in the way is, outside the circle (Kees 2026-12-07 on
        // the phone: "the center is completely blank ... the remaining area should be the semi-transparent wall with like
        // 50% transparency"); left out, solid (0) as before.
        // A query (no arguments, as pickup.lua's save before it turns the fade off) keeps it: it set 0 and the rest of
        // the wall went solid after every pickup, and a test's query hid that the 6th did anything (KD G388 2026-12-08).
        if (lua_isnumber(L, 6)) g_seeThrough.outside = std::clamp(float(lua_tonumber(L, 6)), 0.0f, 1.0f);
        else if (lua_gettop(L) >= 2) g_seeThrough.outside = 0.0f;
        // `layers` (5th, a mask: physics.layer("Walls")): only what is on them fades (Kees 2026-12-07: "items ... should
        // remain completely opaque", walls fade). Left out: what an earlier call gave, else every layer (as before).
        if (lua_isnumber(L, 5)) {
            g_seeThrough.layers = uint32_t(std::clamp(lua_tonumber(L, 5), 0.0, 4294967295.0));
            g_seeThrough.fadeLayersGiven = true;
        } else if (!g_seeThrough.fadeLayersGiven) {
            g_seeThrough.layers = ~0u;
        }
        if (lua_isnumber(L, 2)) g_seeThrough.inner = std::clamp(float(lua_tonumber(L, 2)), 0.0f, 1.0f);
        else if (g_seeThrough.inner >= 1.0f) g_seeThrough.inner = 0.75f;
        if (lua_isnumber(L, 3)) g_seeThrough.radius = std::clamp(float(lua_tonumber(L, 3)) * 0.5f, 0.1f, 5.0f);
        else g_seeThrough.radius = std::max(g_seeThrough.radius, 1.2f);
        if (lua_isnumber(L, 4)) g_seeThrough.edge = std::clamp(float(lua_tonumber(L, 4)), 0.0f, 1.0f);
        else if (lua_gettop(L) >= 2) g_seeThrough.edge = -1.0f; // a call without it: amount all across, as before
        if (lua_isnumber(L, 7)) g_seeThrough.ease = std::clamp(float(lua_tonumber(L, 7)), 0.0f, 10.0f);
        lua_pushboolean(L, g_seeThrough.on ? 1 : 0);
        lua_pushnumber(L, static_cast<lua_Number>(g_seeThrough.inner));
        lua_pushnumber(L, static_cast<lua_Number>(g_seeThrough.radius * 2.0f));
        lua_pushnumber(L, static_cast<lua_Number>(g_seeThrough.edge < 0.0f ? g_seeThrough.inner : g_seeThrough.edge));
        lua_pushinteger(L, lua_Integer(g_seeThrough.layers));
        lua_pushnumber(L, static_cast<lua_Number>(g_seeThrough.outside)); // 6th: so { player.cameraFade() } restores it all
        lua_pushnumber(L, static_cast<lua_Number>(g_seeThrough.ease));
        return 7;
    });
    vm.registerFunction("player", "seeThrough", [](lua_State* L) {
        g_seeThrough.set = true;
        if (lua_isboolean(L, 1)) g_seeThrough.on = lua_toboolean(L, 1) != 0;
        if (lua_isnumber(L, 2)) g_seeThrough.share = std::clamp(float(lua_tonumber(L, 2)), 0.0f, 1.0f);
        if (lua_isnumber(L, 3)) g_seeThrough.layers = uint32_t(std::clamp(lua_tonumber(L, 3), 0.0, 4294967295.0));
        if (lua_isnumber(L, 4)) g_seeThrough.outside = std::clamp(float(lua_tonumber(L, 4)), 0.0f, 1.0f);
        g_seeThrough.blend = false; // the old cut (a clear circle); player.cameraFade blends instead
        g_seeThrough.inner = 1.0f;
        g_seeThrough.edge = -1.0f;
        g_seeThrough.radius = 0.9f;
        lua_pushboolean(L, g_seeThrough.on ? 1 : 0);
        lua_pushnumber(L, static_cast<lua_Number>(g_seeThrough.share));
        lua_pushinteger(L, lua_Integer(g_seeThrough.layers));
        lua_pushnumber(L, static_cast<lua_Number>(g_seeThrough.outside));
        return 4;
    });
    // player.view([name [, pitch [, yaw]]]) -> "first" | "third": the camera as the V key leaves it.
    // "first" is the full-body first person (khy/FirstPersonBody.h): look down and you see
    // your body. `pitch` (degrees, minus = down) turns the view up or down too; `yaw` (degrees, 0 = looking along -z,
    // 90 = along +x) turns it round you, as the mouse does.
    vm.registerFunction("player", "view", [this](lua_State* L) {
        if (lua_isstring(L, 1)) {
            const std::string v = lua_tostring(L, 1);
            if (v != "first" && v != "third") return luaL_error(L, "player.view: \"first\" or \"third\", not '%s'", v.c_str());
            m_rig.mode = v == "first" ? khy::CameraRig::Mode::FirstPerson : khy::CameraRig::Mode::ThirdPerson;
        }
        if (lua_isnumber(L, 2)) m_rig.pitch = std::clamp(float(lua_tonumber(L, 2)), m_rig.settings.pitchMin, m_rig.settings.pitchMax);
        if (lua_isnumber(L, 3)) m_rig.yaw = float(lua_tonumber(L, 3));
        lua_pushstring(L, m_rig.mode == khy::CameraRig::Mode::FirstPerson ? "first" : "third");
        return 1;
    });
    // player.viewCycle({ {view = "first"}, {view = "third", distance = 2.2}, ... } [, start]) -> index: the stops the
    // view button (V, right stick click) steps through, in order (a game's camera modes); distance (m) sets the third
    // person arm at that stop (the mouse wheel still zooms from there). Called with no list: the stop now (1-based).
    // An empty list puts back the plain first/third toggle.
    vm.registerFunction("player", "viewCycle", [this](lua_State* L) {
        if (lua_istable(L, 1)) {
            std::vector<ViewStop> stops;
            const int n = int(lua_rawlen(L, 1));
            for (int i = 1; i <= n; ++i) {
                lua_rawgeti(L, 1, i);
                if (!lua_istable(L, -1)) return luaL_error(L, "player.viewCycle: stop %d must be a table", i);
                ViewStop v;
                lua_getfield(L, -1, "view");
                const std::string name = lua_isstring(L, -1) ? lua_tostring(L, -1) : "third";
                lua_pop(L, 1);
                if (name != "first" && name != "third") return luaL_error(L, "player.viewCycle: view \"first\" or \"third\", not '%s'", name.c_str());
                v.first = name == "first";
                v.distance = std::clamp(float(khy::ScriptVM::fieldNumber(L, lua_gettop(L), "distance", 0.0f)), 0.0f, 20.0f);
                lua_pop(L, 1);
                stops.push_back(v);
            }
            m_viewCycle = std::move(stops);
            m_viewAt = 0;
            if (lua_isnumber(L, 2) && !m_viewCycle.empty())
                m_viewAt = std::clamp(int(lua_tointeger(L, 2)) - 1, 0, int(m_viewCycle.size()) - 1);
            if (!m_viewCycle.empty()) {
                const ViewStop& v = m_viewCycle[size_t(m_viewAt)];
                m_rig.mode = v.first ? khy::CameraRig::Mode::FirstPerson : khy::CameraRig::Mode::ThirdPerson;
                if (v.distance > 0.0f) m_rig.settings.armLength = v.distance;
            }
        }
        lua_pushinteger(L, m_viewCycle.empty() ? 0 : m_viewAt + 1);
        return 1;
    });
    // player.aim(on): aiming over the shoulder (SPEC 3 #12): the camera comes in to 2 m and the view narrows while on.
    vm.registerFunction("player", "aim", [this](lua_State* L) {
        setAim(lua_toboolean(L, 1) != 0);
        return 0;
    });
    // player.looking() -> seconds since the player last turned the camera (mouse or stick; huge before the first turn).
    vm.registerFunction("player", "looking", [this](lua_State* L) {
        lua_pushnumber(L, static_cast<lua_Number>(std::min(m_sinceLook, 1e6f)));
        return 1;
    });
    // player.reach(pos [, {hand = "left"|"right", hold = 0.6, weight, palm = Vec, fingers = Vec}]) -> true: a hand goes out to
    // pos and back. weight 0..1 (an IK weight): how much of it shows over the clip; left out, a swing clip playing
    // (player.strike) mostly wins (player.gestures reachOverStrike), so the clip's editor fixes show. palm (world): the way
    // the palm faces there, the hand turned flat to it (a slap on a wall: minus the wall's normal; pos then a palm's
    // thickness, about 3 cm, out from the wall); fingers: the way the fingers point along it (default: on along the arm).
    vm.registerFunction("player", "reach", [this, noBody](lua_State* L) {
        if (!m_mannequin || !m_mannequin->loaded()) return noBody(L);
        const glm::vec3 at = khy::ScriptVM::toVec3(L, 1, glm::vec3(NAN));
        if (!std::isfinite(at.x) || !std::isfinite(at.y) || !std::isfinite(at.z)) return luaL_error(L, "player.reach: pos must be a Vec");
        int hand = -1;
        float holdFor = 0.6f, weight = -1.0f;
        std::optional<glm::vec3> palm, fingers;
        if (lua_istable(L, 2)) {
            lua_getfield(L, 2, "hand");
            if (const char* h = lua_tostring(L, -1)) hand = std::string(h) == "left" ? 0 : (std::string(h) == "right" ? 1 : -1);
            lua_pop(L, 1);
            holdFor = khy::ScriptVM::fieldNumber(L, 2, "hold", holdFor);
            weight = khy::ScriptVM::fieldNumber(L, 2, "weight", weight);
            auto vecField = [&](const char* name) -> std::optional<glm::vec3> {
                lua_getfield(L, 2, name);
                const bool has = !lua_isnil(L, -1);
                lua_pop(L, 1);
                if (!has) return std::nullopt;
                return khy::ScriptVM::fieldVec3(L, 2, name, glm::vec3(NAN));
            };
            palm = vecField("palm");
            fingers = vecField("fingers");
            for (const auto* v : { &palm, &fingers })
                if (*v && (!std::isfinite((**v).x + (**v).y + (**v).z) || glm::length(**v) < 1e-4f))
                    return luaL_error(L, "player.reach: palm and fingers must be Vecs, not zero");
        }
        if (!std::isfinite(weight)) return luaL_error(L, "player.reach: weight must be 0..1");
        const bool ok = m_mannequin->gestures().reach(at, hand, std::isfinite(holdFor) ? holdFor : 0.6f, weight, palm, fingers);
        // twist / lean / ease (Gestures::shapeReach): the chest's turn and lean with this reach, s to get there
        if (ok && lua_istable(L, 2)) {
            lua_getfield(L, 2, "twist");
            const bool hasTwist = !lua_isnil(L, -1);
            lua_pop(L, 1);
            const float twist = hasTwist ? static_cast<float>(khy::ScriptVM::fieldNumber(L, 2, "twist", 0.0)) : NAN;
            const float lean = static_cast<float>(khy::ScriptVM::fieldNumber(L, 2, "lean", 0.0));
            const float ease = static_cast<float>(khy::ScriptVM::fieldNumber(L, 2, "ease", -1.0));
            if (hasTwist || lean != 0.0f || ease >= 0.0f) m_mannequin->gestures().shapeReach(hand == 0 ? 0 : 1, twist, lean, ease);
        }
        lua_pushboolean(L, ok);
        return 1;
    });
    // player.pickUp(pos, {instance = id, model = id, grip = 0.25, radius = 0.02, low = false}) -> true: bends down, the
    // hand takes it (the instance goes from the world; with model he carries it, player.hold), stands up.
    vm.registerFunction("player", "pickUp", [this, noBody](lua_State* L) {
        if (!m_mannequin || !m_mannequin->loaded()) return noBody(L);
        const glm::vec3 at = khy::ScriptVM::toVec3(L, 1, glm::vec3(NAN));
        if (!std::isfinite(at.x) || !std::isfinite(at.y) || !std::isfinite(at.z)) return luaL_error(L, "player.pickUp: pos must be a Vec");
        khy::ModelModule::InstanceId instance = 0;
        khy::ModelModule::ModelId model = 0;
        float grip = 0.25f, radius = 0.02f;
        bool low = false;
        std::optional<glm::mat4> grabFrame;
        if (lua_istable(L, 2)) {
            low = khy::ScriptVM::fieldBool(L, 2, "low", false);
            m_mannequin->setHeldWeight(khy::ScriptVM::fieldNumber(L, 2, "kg", 1.5f)); // bug 218-34
            instance = static_cast<khy::ModelModule::InstanceId>(khy::ScriptVM::fieldNumber(L, 2, "instance", 0.0f));
            model = static_cast<khy::ModelModule::ModelId>(khy::ScriptVM::fieldNumber(L, 2, "model", 0.0f));
            lua_getfield(L, 2, "grip");
            const bool gripGiven = !lua_isnil(L, -1);
            lua_pop(L, 1);
            if (!gripGiven && model) gripFromInteractions(m_app, model, grip, radius, &grabFrame); // the editor's grab point (task 158-6)
            grip = khy::ScriptVM::fieldNumber(L, 2, "grip", grip);
            radius = khy::ScriptVM::fieldNumber(L, 2, "radius", radius);
        }
        // Task 122b: with the instance and its model known, the hand goes to
        // the grip (the handle: `grip` of its height), turned to hold it, and
        // stays out of the rest of it (its bounds below the handle).
        auto* models = m_app->getModule<khy::ModelModule>();
        // The grip on the carried part (a wall torch without its bracket, task 133k): the same
        // handle the hand holds once it has it.
        const khy::ModelData* d = models && model ? models->model(carriedModel(model)) : nullptr;
        std::optional<Gestures::Grab> grab;
        if (d && instance) {
            const glm::mat4 itemWorld = models->transform(instance);
            const glm::mat4 g = grabFrame ? *grabFrame : gripOf(*d, grip);
            if (const std::optional<glm::mat4> hand = m_mannequin->handToTake(g, radius, itemWorld)) {
                Gestures::Grab take;
                take.hand = glm::vec3((*hand)[3]);
                glm::mat3 r(*hand);
                for (int k = 0; k < 3; ++k) r[k] = glm::normalize(r[k]);
                take.rotation = glm::normalize(glm::quat_cast(r));
                // The body: the bounds up to a hand's width under the grip.
                const glm::vec3 lo = d->boundsMin, hi = d->boundsMax;
                const float top = std::max(lo.y + 0.02f, std::min(hi.y, g[3].y - std::max(0.05f, radius * 3.0f)));
                const glm::vec3 centre((lo.x + hi.x) * 0.5f, (lo.y + top) * 0.5f, (lo.z + hi.z) * 0.5f);
                const glm::vec3 half((hi.x - lo.x) * 0.5f, (top - lo.y) * 0.5f, (hi.z - lo.z) * 0.5f);
                glm::mat4 box = itemWorld * glm::translate(glm::mat4(1.0f), centre);
                glm::vec3 scale(glm::length(glm::vec3(box[0])), glm::length(glm::vec3(box[1])), glm::length(glm::vec3(box[2])));
                for (int k = 0; k < 3; ++k)
                    if (scale[k] > 1e-6f) box[k] /= scale[k];
                take.box = box;
                take.boxHalf = half * scale;
                grab = take;
                m_mannequin->watchPick(box, take.boxHalf);
            }
        }
        auto onGrab = [this, instance, model, grip, radius, low, grabFrame](const glm::vec3& hand) {
            auto* mm = m_app->getModule<khy::ModelModule>();
            std::optional<glm::mat4> frame;
            if (mm && instance) {
                frame = mm->transform(instance); // where it stood: it turns from there in the hand
                mm->remove(instance);
            }
            m_mannequin->watchPick(std::nullopt, glm::vec3(0.0f));
            m_grabFrame = grabFrame;
            if (model) hold(model, grip, radius, hand, low, frame);
        };
        const bool ok = grab ? m_mannequin->gestures().pickUp(at, *grab, onGrab) : m_mannequin->gestures().pickUp(at, onGrab);
        lua_pushboolean(L, ok);
        return 1;
    });
    // player.strike(clip or {clips...}, {rate = 1, mirror = false, hitAt, face}) -> true: a swing on the arms (task 175,
    // combat.started gives the clip, rate and mirror). The first name that is a clip plays; false if none is.
    // hitAt (seconds, task 175b): the clip's rate is set so the weapon hand is fastest then (pass combat's
    // windup + active / 2 and the blade is in the target while combat tests the hit); rate is the fallback.
    // player.gun(mode [, pitchDegrees]): the arms' gun layer (PlayerBody::setUpper): "none", "low" (Pistol_Idle_Loop) or
    // "aim" (Pistol_Aim_Down/Neutral/Up blended by pitch, -45..45, up positive). Call it each frame while held.
    vm.registerFunction("player", "gun", [this, noBody](lua_State* L) {
        if (!m_mannequin || !m_mannequin->loaded()) return noBody(L);
        const std::string mode = luaL_checkstring(L, 1);
        const float pitch = static_cast<float>(luaL_optnumber(L, 2, 0.0));
        if (!std::isfinite(pitch)) return luaL_error(L, "player.gun: pitch must be a number");
        const PlayerBody::Upper u = mode == "aim" ? PlayerBody::Upper::GunAim : mode == "low" ? PlayerBody::Upper::GunLow : PlayerBody::Upper::None;
        if (u == PlayerBody::Upper::None && mode != "none") return luaL_error(L, "player.gun: mode is none, low or aim");
        m_mannequin->setUpper(u, pitch);
        lua_pushboolean(L, 1);
        return 1;
    });
    // player.setBodyVisible(on): draws the player's own body (or not), shadow and all; the physics, the camera and the
    // animation go on. Kreative Destruction hides it until the wardrobe (Kees 15 Dec: "render the character invisible
    // until you choose your colours"). models.visible can't: player.body() is not a model a script spawned.
    vm.registerFunction("player", "setBodyVisible", [this](lua_State* L) {
        m_bodyHidden = lua_toboolean(L, 1) == 0;
        lua_pushboolean(L, 1);
        return 1;
    });
    // player.setBody("male"|"female") -> true, or false and why: the body drawn (PlayerBody::setBody; Kees 9 Dec).
    // player.setBody(model): a model from models.load with the mannequin's bones (PlayerBody::setBodyModel; Kees 13 Dec).
    vm.registerFunction("player", "setBody", [this, noBody](lua_State* L) {
        if (!m_mannequin || !m_mannequin->loaded()) return noBody(L);
        std::string why;
        const bool ok = lua_type(L, 1) == LUA_TNUMBER
                            ? m_mannequin->setBodyModel(static_cast<khy::ModelModule::ModelId>(luaL_checkinteger(L, 1)), &why)
                            : m_mannequin->setBody(luaL_checkstring(L, 1), &why);
        if (ok) {
            lua_pushboolean(L, 1);
            return 1;
        }
        lua_pushboolean(L, 0);
        lua_pushstring(L, why.c_str());
        return 2;
    });
    // player.gunOnce(what): plays once on the arms, then back to player.gun's: "shoot" (Pistol_Shoot), "reload"
    // (Pistol_Reload), "throw", "place".
    vm.registerFunction("player", "gunOnce", [this, noBody](lua_State* L) {
        if (!m_mannequin || !m_mannequin->loaded()) return noBody(L);
        const std::string what = luaL_checkstring(L, 1);
        const PlayerBody::Once o = what == "reload" ? PlayerBody::Once::Reload
                                   : what == "throw" ? PlayerBody::Once::Throw
                                   : what == "place" ? PlayerBody::Once::Place
                                                     : PlayerBody::Once::Shoot;
        if (o == PlayerBody::Once::Shoot && what != "shoot") return luaL_error(L, "player.gunOnce: shoot, reload, throw or place");
        m_mannequin->playOnce(o);
        lua_pushboolean(L, 1);
        return 1;
    });
    vm.registerFunction("player", "strike", [this, noBody](lua_State* L) {
        if (!m_mannequin || !m_mannequin->loaded()) return noBody(L);
        std::vector<std::string> names;
        if (lua_istable(L, 1)) {
            const lua_Integer n = luaL_len(L, 1);
            for (lua_Integer i = 1; i <= n; ++i) {
                lua_rawgeti(L, 1, i);
                if (const char* c = lua_tostring(L, -1)) names.emplace_back(c);
                lua_pop(L, 1);
            }
        } else {
            names.emplace_back(luaL_checkstring(L, 1));
        }
        float rate = 1.0f;
        bool mirror = false;
        float hitAt = 0.0f;
        std::vector<std::string> mask; // mask = {"clavicle_r"}: only those bones (and under them) take the clip
        if (lua_istable(L, 2)) {
            lua_getfield(L, 2, "mask");
            if (lua_istable(L, -1))
                for (lua_Integer i = 1; i <= luaL_len(L, -1); ++i) {
                    lua_rawgeti(L, -1, i);
                    if (const char* b = lua_tostring(L, -1)) mask.emplace_back(b);
                    lua_pop(L, 1);
                }
            lua_pop(L, 1);
            rate = khy::ScriptVM::fieldNumber(L, 2, "rate", rate);
            mirror = khy::ScriptVM::fieldBool(L, 2, "mirror", false);
            hitAt = khy::ScriptVM::fieldNumber(L, 2, "hitAt", 0.0f);
            // face = a direction: the body turns to it for the swing (a strike at the crosshair, TASKS 1.39)
            lua_getfield(L, 2, "face");
            const bool hasFace = !lua_isnil(L, -1);
            lua_pop(L, 1);
            if (hasFace) faceFor(khy::ScriptVM::fieldVec3(L, 2, "face", glm::vec3(0.0f)), 0.35f);
        }
        if (!std::isfinite(rate) || rate <= 0.0f) return luaL_error(L, "player.strike: rate must be above 0");
        if (!std::isfinite(hitAt) || hitAt < 0.0f) return luaL_error(L, "player.strike: hitAt must be 0 or more seconds");
        lua_pushboolean(L, strike(names, rate, mirror, hitAt, mask) ? 1 : 0);
        return 1;
    });
    // player.windup(clip or {clips...}, windBack [, {twist = degrees, mirror, mask, face}]) -> true: a charged strike's
    // wind-up (khy/ChargedStrike.h, charge.update's windBack): the clip held windBack (0..1) of the way back (khy::boneWindUpAt),
    // the chest turned twist x windBack with the hand going back. Call it every frame the button is held; then
    // player.strike with the same clip is the release, playing on from there.
    vm.registerFunction("player", "windup", [this, noBody](lua_State* L) {
        if (!m_mannequin || !m_mannequin->loaded()) return noBody(L);
        std::vector<std::string> names;
        if (lua_istable(L, 1)) {
            const lua_Integer n = luaL_len(L, 1);
            for (lua_Integer i = 1; i <= n; ++i) {
                lua_rawgeti(L, 1, i);
                if (const char* c = lua_tostring(L, -1)) names.emplace_back(c);
                lua_pop(L, 1);
            }
        } else {
            names.emplace_back(luaL_checkstring(L, 1));
        }
        const float w = static_cast<float>(luaL_checknumber(L, 2));
        if (!std::isfinite(w)) return luaL_error(L, "player.windup: windBack must be a number 0..1");
        float twist = 0.0f;
        bool mirror = false;
        std::vector<std::string> mask;
        if (lua_istable(L, 3)) {
            lua_getfield(L, 3, "mask");
            if (lua_istable(L, -1))
                for (lua_Integer i = 1; i <= luaL_len(L, -1); ++i) {
                    lua_rawgeti(L, -1, i);
                    if (const char* b = lua_tostring(L, -1)) mask.emplace_back(b);
                    lua_pop(L, 1);
                }
            lua_pop(L, 1);
            twist = khy::ScriptVM::fieldNumber(L, 3, "twist", 0.0f);
            mirror = khy::ScriptVM::fieldBool(L, 3, "mirror", false);
            lua_getfield(L, 3, "face");
            const bool hasFace = !lua_isnil(L, -1);
            lua_pop(L, 1);
            if (hasFace) faceFor(khy::ScriptVM::fieldVec3(L, 3, "face", glm::vec3(0.0f)), 0.35f);
        }
        if (!std::isfinite(twist)) return luaL_error(L, "player.windup: twist must be degrees");
        lua_pushboolean(L, windup(names, w, twist, mirror, mask) ? 1 : 0);
        return 1;
    });
    // player.endStrike(): the swing stops and the arms go back to the walk (a feint, a hit taken).
    vm.registerFunction("player", "endStrike", [this](lua_State*) {
        if (m_mannequin) m_mannequin->endStrike(0.1f);
        return 0;
    });
    // player.rebound(amount 0..1, seconds ~0.12): a hard hit bounces the swing or strike back that share of its wind-up,
    // easing out, then to rest (PlayerBody::rebound). Call it at the hit, per material (concrete 0.35, steel 0.45).
    vm.registerFunction("player", "rebound", [this](lua_State* L) {
        if (m_mannequin) m_mannequin->rebound(static_cast<float>(luaL_checknumber(L, 1)), static_cast<float>(luaL_optnumber(L, 2, 0.12)));
        return 0;
    });
    // player.superpower(seconds): no human speed limits on the body for that long (a dash, a blink; task 122b).
    vm.registerFunction("player", "superpower", [this](lua_State* L) {
        if (!m_mannequin) return 0;
        const float s = static_cast<float>(luaL_optnumber(L, 1, 0.5));
        if (std::isfinite(s) && s > 0.0f) m_mannequin->limits().unlimited(std::min(s, 60.0f));
        return 0;
    });
    // player.look(pos): the head turns to it; player.look(nil) stops.
    vm.registerFunction("player", "look", [this](lua_State* L) {
        if (!m_mannequin) return 0;
        if (lua_isnoneornil(L, 1)) m_mannequin->gestures().look(std::nullopt);
        else m_mannequin->gestures().look(khy::ScriptVM::toVec3(L, 1, glm::vec3(0.0f)));
        return 0;
    });
    // player.gestures{reach = true, squeeze = true, balance = true, slope = true, wallTouch = true, look = true,
    //                 pickUp = true, squeezeTurn = 62, slopeLean = 0.5, slopeMaxLean = 12, slopeDownShare = 0.5,
    //                 balanceArms = 1, balanceSway = 1, wallTouchReach = 0.62,
    //                 wallPush = false, wallPushReach = 0.7} (task 207: the free hands flat on a wall right ahead)
    // G879: written into the body's IK settings (CharacterIk::Settings::gestures), the same numbers the editor's
    // Procedural animation page shows.
    vm.registerFunction("player", "gestures", [this](lua_State* L) {
        if (!m_mannequin || !lua_istable(L, 1)) return 0;
        Gestures::Settings& g = m_mannequin->ikSettings().gestures;
        auto flag = [L](const char* name, bool& v) {
            lua_getfield(L, 1, name);
            if (!lua_isnil(L, -1)) v = lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);
        };
        auto number = [L](const char* name, float& v, float lo, float hi) {
            const float n = khy::ScriptVM::fieldNumber(L, 1, name, v);
            if (std::isfinite(n)) v = std::clamp(n, lo, hi);
        };
        flag("reach", g.reach);
        flag("pickUp", g.pickUp);
        flag("squeeze", g.squeeze);
        flag("balance", g.balance);
        flag("slope", g.slope);
        flag("wallTouch", g.wallTouch);
        flag("wallPush", g.wallPush);
        flag("look", g.look);
        number("squeezeTurn", g.squeezeTurn, 0.0f, 90.0f);
        number("slopeLean", g.slopeLean, 0.0f, 2.0f);
        number("slopeMaxLean", g.slopeMaxLean, 0.0f, 30.0f);
        number("slopeDownShare", g.slopeDownShare, 0.0f, 1.0f);
        number("balanceArms", g.balanceArms, 0.0f, 1.0f);
        number("balanceSway", g.balanceSway, 0.0f, 3.0f);
        number("wallTouchReach", g.wallTouchReach, 0.3f, 1.2f);
        number("wallPushReach", g.wallPushReach, 0.3f, 1.2f);
        number("lookWeight", g.lookWeight, 0.0f, 1.0f);
        number("reachOverStrike", g.reachOverStrike, 0.0f, 1.0f);
        number("reachBend", g.reachBend, 0.0f, 60.0f);
        return 0;
    });
    // G876: player.tune{autoPosture = false, locomotion = {runSpeed = 5}, ["firstPerson.forward"] = 0.1} -> set, skipped:
    // sets the player's tunables now (PlayerModule::tuningRefs; a table inside names a group, as a dotted key does) and
    // keeps them; `skipped` lists keys with no tunable or a value of the wrong kind ("" when none).
    vm.registerFunction("player", "tune", [this](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        std::string json = "{";
        int n = 0;
        std::string bad;
        // (a Lua table to one flat JSON object: numbers and booleans; nested tables put their key in front)
        std::function<void(int, const std::string&)> walk = [&](int index, const std::string& prefix) {
            lua_pushnil(L);
            while (lua_next(L, index) != 0) {
                if (lua_type(L, -2) == LUA_TSTRING) {
                    const std::string key = prefix + lua_tostring(L, -2);
                    if (lua_istable(L, -1) && prefix.empty()) walk(lua_gettop(L), key + ".");
                    else if (lua_isboolean(L, -1) || lua_type(L, -1) == LUA_TNUMBER) {
                        bool simpleKey = !key.empty();
                        for (char c : key) simpleKey = simpleKey && (std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.');
                        if (!simpleKey) bad += (bad.empty() ? "" : ", ") + key;
                        else {
                            json += (n++ ? ", \"" : "\"") + key + "\": ";
                            if (lua_isboolean(L, -1)) json += lua_toboolean(L, -1) ? "true" : "false";
                            else if (lua_isinteger(L, -1)) json += std::to_string(lua_tointeger(L, -1));
                            else {
                                const double v = lua_tonumber(L, -1);
                                char num[32];
                                std::snprintf(num, sizeof num, "%.9g", v);
                                json += std::isfinite(v) ? std::string(num) : std::string("null");
                            }
                        }
                    } else bad += (bad.empty() ? "" : ", ") + key;
                }
                lua_pop(L, 1);
            }
        };
        walk(1, "");
        json += '}';
        std::string skipped;
        const bool ok = tune(json, &skipped);
        const int missed = skipped.empty() ? 0 : static_cast<int>(std::count(skipped.begin(), skipped.end(), ',')) + 1; // (keys have no commas)
        if (!bad.empty()) skipped += (skipped.empty() ? "" : ", ") + bad;
        if (!skipped.empty()) khy::log::get("Player")->warn("player.tune: no such tunable (or the wrong kind of value): {}", skipped);
        lua_pushinteger(L, ok ? std::max(0, n - missed) : 0);
        lua_pushstring(L, skipped.c_str());
        return 2;
    });
    // G876: player.tuning() -> text: every tunable of the player now, as the JSON object player_tuning.json takes.
    vm.registerFunction("player", "tuning", [this](lua_State* L) {
        lua_pushstring(L, khy::settingRefsToJson(tuningRefs()).c_str());
        return 1;
    });
    // player.clipsOnly([on]) -> on: every body in the game takes its jump, fall and slide from authored clips only
    // (PlayerBody::setClipsOnly; Chaos Buddies, Kees 2026-12-09). No argument: the setting now.
    vm.registerFunction("player", "clipsOnly", [](lua_State* L) {
        if (!lua_isnoneornil(L, 1)) PlayerBody::setClipsOnly(lua_toboolean(L, 1) != 0);
        lua_pushboolean(L, PlayerBody::clipsOnly() ? 1 : 0);
        return 1;
    });
    // player.gesture() -> {squeeze, balance, slope, lean, reach, crouch, picking, touchLeft, touchRight, pushLeft,
    // pushRight} (0..1, degrees).
    vm.registerFunction("player", "gesture", [this](lua_State* L) {
        if (!m_mannequin) {
            lua_pushnil(L);
            return 1;
        }
        const Gestures::State& g = m_mannequin->gestures().state();
        lua_createtable(L, 0, 9);
        auto set = [L](const char* k, double v) {
            lua_pushnumber(L, v);
            lua_setfield(L, -2, k);
        };
        set("squeeze", double(g.squeeze));
        set("balance", double(g.balance));
        set("slope", double(g.slope));
        set("lean", double(g.lean));
        set("reach", double(g.reach));
        set("crouch", double(g.crouch));
        set("touchLeft", double(g.wallTouch[0]));
        set("touchRight", double(g.wallTouch[1]));
        set("pushLeft", double(g.wallPush[0])); // task 207: hands flat on a wall ahead
        set("pushRight", double(g.wallPush[1]));
        // Task 122d: 0 standing, 1 crouching, 2 crawling; how much the crawl owns the body; the ceiling over the feet.
        set("posture", m_posture);
        set("crawl", double(m_mannequin->crawl().state().weight));
        set("ceiling", double(m_ceiling));
        set("clearance", double(m_mannequin->crawl().state().clearance));
        // ... and the gaze: how much it owns the head, how far (degrees) the view is off what the action is for.
        set("gaze", double(m_mannequin->gaze().weight()));
        set("gazeOff", double(m_mannequin->gaze().error()));
        lua_pushboolean(L, g.picking);
        lua_setfield(L, -2, "picking");
        return 1;
    });
    // player.skin(model): that character (models.load("SK_Character_...")) instead of the mannequin; nil goes back.
    vm.registerFunction("player", "skin", [this](lua_State* L) {
        const auto model = lua_isnoneornil(L, 1) ? khy::ModelModule::ModelId(0) : static_cast<khy::ModelModule::ModelId>(luaL_checkinteger(L, 1));
        lua_pushboolean(L, skin(model));
        return 1;
    });
}

} // namespace starter
