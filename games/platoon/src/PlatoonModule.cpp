#include "PlatoonModule.h"
#include "khy/Text.h"
#include "khy/Steps.h"
#include "khy/Parse.h"

#include "khy/Application.h"
#include "khy/DevTools.h"
#include "khy/Log.h"
#include "khy/Level.h"
#include "khy/RuntimeFolder.h"
#include <filesystem>
#include <cstdio>
#include "khy/Picking.h"
#include "khy/SphereImpostors.h"
#include "khy/modules/DemoPanelModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/ModelModule.h"
#include "khy/modules/RigidBodyModule.h"
#include "khy/modules/ScriptModule.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <typeindex>

namespace platoon {

namespace {

constexpr float kEye = 1.45f; // chest / eye height for shots and sight

glm::vec3 flat(const glm::vec3& v) { return glm::vec3(v.x, 0.0f, v.z); }
float angleDelta(float from, float to) { return std::fmod(to - from + 540.0f, 360.0f) - 180.0f; }
float aiYaw(const glm::vec3& d) { return glm::degrees(std::atan2(d.x, d.z)); }

bool envOn(const char* name) {
    const char* v = std::getenv(name);
    return v && *v && std::string(v) != "0";
}

// The wheel, clockwise from the top.
enum Wheel : uint8_t { WMove, WAttack, WFocus, WHold, WCover, WRegroup, WFollow, WFormation };
const char* kWheelIcons[] = { "📍", "🎯", "💥", "✋", "🛡", "🔄", "👣", "🔷" };
const char* kWheelLabels[] = { "Go there", "Attack", "Focus fire", "Hold", "Take cover", "Regroup", "Follow", "Formation" };

// Buttons along the bottom (touch: one tap, one order; mouse and keys too).
enum Button : uint8_t { BAll, BHold, BCover, BAttack, BFocus, BRegroup, BFormation };

std::unique_ptr<khy::DynamicMeshRenderer> boxMesh(khy::Application& app, const glm::vec3& color) {
    std::vector<khy::Vertex> v;
    std::vector<uint32_t> idx;
    command_kit::appendBox(glm::vec3(0.0f), glm::vec3(0.5f), color, v, idx);
    auto m = std::make_unique<khy::DynamicMeshRenderer>(app);
    m->upload(v, idx);
    return m;
}

// A unit box stretched from `a` to `b`, `thick` across.
glm::mat4 beam(const glm::vec3& a, const glm::vec3& b, float thick) {
    const glm::vec3 d = b - a;
    const float len = glm::length(d);
    if (len < 1e-4f) return glm::scale(glm::translate(glm::mat4(1.0f), a), glm::vec3(thick));
    const glm::vec3 z = d / len;
    const glm::vec3 up = std::abs(z.y) > 0.95f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
    const glm::vec3 x = glm::normalize(glm::cross(up, z));
    const glm::vec3 y = glm::cross(z, x);
    glm::mat4 m(1.0f);
    m[0] = glm::vec4(x * thick, 0.0f);
    m[1] = glm::vec4(y * thick, 0.0f);
    m[2] = glm::vec4(z * len, 0.0f);
    m[3] = glm::vec4((a + b) * 0.5f, 1.0f);
    return m;
}

} // namespace

PlatoonModule::PlatoonModule() = default;
PlatoonModule::~PlatoonModule() = default;

std::vector<khy::ModuleDependency> PlatoonModule::dependencies() const {
    return { { std::type_index(typeid(khy::RigidBodyModule)), true, "the field's cover and line of sight" },
             { std::type_index(typeid(khy::InputModule)), true, "selecting and ordering" },
             { std::type_index(typeid(khy::ModelModule)), true, "the soldiers and the field" },
             { std::type_index(typeid(khy::ScriptModule)), false, "order.* in Lua (scripts/platoon.lua)" } };
}

void PlatoonModule::init(khy::Application& app) {
    m_app = &app;
    m_rigid = app.getModule<khy::RigidBodyModule>();
    m_input = app.getModule<khy::InputModule>();
    m_models = app.getModule<khy::ModelModule>();

    khy::InputMap& in = m_input->map(0);
    khy::InputModule::defineCharacterActions(in); // "move" pans, "look.rate" turns
    command_kit::CommandInput::defineActions(in);
    // The mouse like the procedural demo's camera: the right button turns
    // the view when dragged (a click is still the order, held still it is
    // the order wheel), the middle button drags the view along.
    m_cmd.rightButtonGestures = true;
    m_cmd.longPressSeconds = 0.4f;
    const std::vector<size_t> wheelBindings = in.bindingsFor("cmd.wheel");
    for (auto it = wheelBindings.rbegin(); it != wheelBindings.rend(); ++it)
        if (in.bindings()[*it].source == khy::InputModule::mouse(khy::MouseButton::Middle)) in.removeBinding(*it);
    // The character defaults the platoon doesn't use would fire on keys it
    // does (Space jump vs rts.all, E interact vs rts.right, Q and the d-pad
    // down audio.ping vs rts.left and rts.regroup, RT fire vs rts.groups:
    // BUG-065). A top-down squad has nobody to walk or ping for.
    for (const char* unused : { "jump", "sprint", "walk", "crouch", "fire", "aim", "interact", "camera.toggle", "audio.ping", "voice.talk" })
        in.clearBindings(unused);
    using IM = khy::InputModule;
    auto quick = [&](const char* id, const char* label, khy::Key key, khy::PadButton pad) {
        in.defineAction({ id, label, "Orders", "game" });
        if (key != khy::Key::Unknown) in.addBinding(IM::bind(id, IM::key(key)));
        if (pad != khy::PadButton::Invalid) in.addBinding(IM::bind(id, IM::pad(pad)));
    };
    quick("rts.select", "Select what's under the pointer", khy::Key::Unknown, khy::PadButton::South);
    quick("rts.all", "Select everyone", khy::Key::Space, khy::PadButton::DpadUp);
    quick("rts.next", "Next soldier", khy::Key::Period, khy::PadButton::DpadRight);
    quick("rts.prev", "Previous soldier", khy::Key::Comma, khy::PadButton::DpadLeft);
    quick("rts.hold", "Hold position", khy::Key::H, khy::PadButton::West);
    quick("rts.cover", "Take cover", khy::Key::C, khy::PadButton::North);
    quick("rts.regroup", "Regroup", khy::Key::R, khy::PadButton::DpadDown);
    quick("rts.formation", "Next formation", khy::Key::G, khy::PadButton::RightStick);
    quick("rts.left", "Turn the view left", khy::Key::Q, khy::PadButton::Invalid);
    quick("rts.right", "Turn the view right", khy::Key::E, khy::PadButton::Invalid);
    quick("rts.center", "Centre the view on the selected", khy::Key::F, khy::PadButton::LeftStick);
    quick("panels", "Developer panels", khy::Key::F1, khy::PadButton::Invalid);
    // Groups: 1-9 recall, with cmd.force held (Ctrl / LT) they store. On a
    // controller hold RT (rts.groups) and the d-pad is groups 1-4 (up,
    // right, down, left) instead of its usual orders.
    for (int g = 1; g <= 9; ++g) {
        const std::string id = "rts.group" + std::to_string(g);
        in.defineAction({ id, "Group " + std::to_string(g) + " (Ctrl: store)", "Orders", "game" });
        in.addBinding(IM::bind(id, IM::key(static_cast<khy::Key>(static_cast<int>(khy::Key::Num1) + g - 1))));
    }
    in.defineAction({ "rts.groups", "Hold: the d-pad picks groups 1-4", "Orders", "game" });
    khy::Binding rt = IM::bind("rts.groups", IM::padAxis(khy::PadAxis::RightTrigger, 1), khy::Trigger::Continuous);
    rt.threshold = 0.4f;
    in.addBinding(rt);
    const khy::PadButton groupPad[] = { khy::PadButton::DpadUp, khy::PadButton::DpadRight, khy::PadButton::DpadDown,
                                           khy::PadButton::DpadLeft };
    for (int g = 1; g <= 4; ++g) in.addBinding(IM::bind("rts.group" + std::to_string(g), IM::pad(groupPad[g - 1])));
    // Start, Select and Esc are the pause menu (khy::GameShellModule); the
    // settings panel is a row there, or F3.
    // Touch: taps on the world select and order, so the view turns with a right stick, not a drag.
    khy::TouchLayoutOptions touch;
    touch.look = khy::TouchLayoutOptions::Look::Stick;
    // G267: the command bar takes the bottom (two rows on a portrait phone); the sticks and buttons stand above its real top edge
    // with touch.keepClearMarginDp to spare, whatever the screen.
    m_input->setTouchLayout(touch);
    m_input->setTouchKeepClear([this] { return m_hud ? m_hud->barTopPixels() : 0.0f; });
    m_input->commitDefaults();
    buildPanel();
    if (auto* shell = app.getModule<khy::GameShellModule>())
        shell->settings("Camera").toggle("Move the view at the window's edge", &m_edgePan);

    // Only the pack this game uses: a big library isn't read folder by folder at start.
    m_scenery = std::make_unique<command_kit::Scenery>(app, *m_models, *m_rigid, std::vector<std::string>{ "POLYGON_Prototype", "POLYGON_BattleRoyale" }); // BattleRoyale: levels/battle.level.json (G267)
    buildField();
    m_kit = std::make_unique<command_kit::HumanoidKit>(app);
    m_kit->load(*m_models);

    // Soldiers: one species for both sides; the team makes them enemies.
    khy::ai::Species s;
    s.id = "soldier";
    s.label = "Soldier";
    // Soldiers hurry: a squad that strolls to its orders feels slow to command.
    s.walkSpeed = 2.0f;
    s.runSpeed = 5.0f;
    s.acceleration = 14.0f;
    s.turnRate = 540.0f;
    s.radius = 0.35f;
    s.senses.sightRange = 30.0f;
    s.senses.fovDegrees = 200.0f;
    s.senses.smell = 0.0f;
    s.senses.eyeHeight = kEye;
    s.temperament = { 0.95f, 0.1f, 0.9f, 0.3f };
    s.eats.clear();
    s.drinks.clear();
    s.needs.clear();
    s.attackRange = 11.0f;
    s.attackCooldown = 1.6f;
    s.homeRadius = 40.0f;
    s.scent = 0.0f;
    m_ai.defineSpecies(s);
    m_ai.lineOfSight = [this](const glm::vec3& from, const glm::vec3& to) { return clearShot(from, to); };

    // Alpha squad (1-3) and Bravo (4-6), and five enemies behind the barriers.
    const char* names[] = { "Alpha 1", "Alpha 2", "Alpha 3", "Bravo 1", "Bravo 2", "Bravo 3" };
    for (uint32_t i = 0; i < 6; ++i) addSoldier(kFirstSoldier + i, names[i], { -5.0f + float(i) * 2.0f, 0.0f, 22.0f + float(i % 2) }, false);
    // The enemy's posts are the "enemy" entities of levels/range.level.json; these five are the fallback.
    loadObjective();
    if (m_pending.empty()) m_pending = { { 1, { -8.0f, 0, -13.5f } }, { 1, { -2.5f, 0, -15.5f } }, { 1, { 3.0f, 0, -13.5f } }, { 1, { 8.5f, 0, -15.0f } }, { 1, { 0.5f, 0, -20.0f } } };
    for (const PendingEnemy& p : m_pending)
        if (p.wave == 1) {
            const uint32_t id = m_nextEnemy++;
            addSoldier(id, "Enemy " + std::to_string(id - kFirstEnemy + 1), p.pos, true);
        }
    for (const Soldier& e : m_soldiers)
        if (e.enemy) {
            khy::ai::Order hold;
            hold.kind = khy::ai::Order::Kind::Hold; // their own orders: hold the line
            hold.position = e.pos;
            m_ai.order(e.id, hold);
        }
    m_selection.set(living(false));
    m_selection.storeGroup(1);
    m_selection.set({ 1, 2, 3 });
    m_selection.storeGroup(2);
    m_selection.set({ 4, 5, 6 });
    m_selection.storeGroup(3);
    m_selection.set(living(false));

    m_board.setPositionFn([this](uint32_t id) {
        const khy::ai::Agent* a = m_ai.agent(id);
        return a ? a->position : glm::vec3(NAN);
    });
    m_board.listen({ [this](uint32_t unit, const khy::UnitOrder& o) {
                        khy::log::get("Platoon")->info("{}: {}", soldier(unit) ? soldier(unit)->name : "?", khy::orderName(o.kind));
                        // A new order leaves cover unless it is the order to hold it.
                        if (Soldier* ordered = soldier(unit);
                            ordered && ordered->covering && !(o.kind == khy::OrderKind::Stay && o.hasPoint && glm::length(o.point - ordered->coverPos) < 0.1f))
                            ordered->covering = false;
                    },
                     {} });
    m_bridge = std::make_unique<khy::AiOrderBridge>(m_board, m_ai);
    m_bridge->runBeyond = 4.0f;
    m_bridge->stayRunBeyond = 1.5f; // to cover: always at a run
    if (auto* scripts = app.getModule<khy::ScriptModule>()) m_script = std::make_unique<khy::OrderScript>(scripts->vm(), m_board, *this);

    m_ring = boxMesh(app, { 1.0f, 0.85f, 0.25f });
    m_enemyRing = boxMesh(app, { 1.0f, 0.2f, 0.15f });
    m_hpBack = boxMesh(app, { 0.25f, 0.05f, 0.05f });
    m_hpFront = boxMesh(app, { 0.3f, 0.95f, 0.4f });
    m_tracer = boxMesh(app, { 3.0f, 2.6f, 1.2f });
    m_marker = boxMesh(app, { 0.35f, 0.7f, 1.0f });

    m_hud = std::make_unique<command_kit::CommandHud>(app);
    m_hud->build("PLATOON");
    m_hud->onButton = [this](int b) { pressButton(b); };
    std::vector<command_kit::CommandHud::WheelItem> wheel;
    wheel.reserve(static_cast<size_t>(std::size(kWheelLabels)));
    for (size_t i = 0; i < std::size(kWheelLabels); ++i) wheel.push_back({ kWheelIcons[i], kWheelLabels[i] });
    m_hud->setWheel(std::move(wheel));
    m_cmd.wheel().setItems(static_cast<int>(std::size(kWheelLabels)));
    m_cmd.overUi = [this](const glm::vec2& p) { return m_hud->overButtons(p); };

    m_demo = envOn("KHY_PLATOON_DEMO");
    m_demoLoop = m_demo && envOn("KHY_PLATOON_DEMO_LOOP"); // plays the assault again and again (the profiling window outlasts one)
    if (const char* q = std::getenv("KHY_PLATOON_QUIT")) m_quitAfter = float(khy::toDouble(q));
    if (m_demo && !m_demoLoop && m_quitAfter < 0.0f) m_quitAfter = 150.0f;
    if (const char* shot = khy::dev::env("KHY_PLATOON_SHOT"); shot && *shot) m_shot = shot;
    m_scenery->logUsed(name());
    khy::log::get(name())->info("the field is ready: {} soldiers, {} enemies, {} things to take cover behind{}", living(false).size(),
                                living(true).size(), m_coverObjects.size(), m_kit->loaded() ? "" : " (no mannequin: soldiers are blocks)");
}

void PlatoonModule::shutdown() {
    m_script.reset();
    m_bridge.reset();
    m_hud.reset();
    m_soldiers.clear();
    m_ring.reset();
    m_enemyRing.reset();
    m_hpBack.reset();
    m_hpFront.reset();
    m_tracer.reset();
    m_marker.reset();
    m_kit.reset();
    m_scenery.reset();
}

// ---------------------------------------------------------------- the field

void PlatoonModule::buildField() {
    command_kit::Scenery& s = *m_scenery;
    s.ground(45.0f, { 0.36f, 0.42f, 0.3f });
    // No-man's-land: crates and barriers to hide behind on the way over,
    // the enemy's walls at the far end.
    // The cover is levels/range.level.json, or KHY_PLATOON_LEVEL's (the editor's Level panel: class "cover", props model and half "x y z",
    // pos, yaw). The list below is the fallback when the file is missing.
    if (!loadCoverLevel()) {
        addCover("SM_Prop_Crate_01", { -7.0f, 0, 9.0f }, 10.0f, { 0.75f, 0.75f, 0.75f });
        addCover("SM_Prop_Crate_02", { -1.5f, 0, 8.0f }, -15.0f, { 0.75f, 0.75f, 0.75f });
        addCover("SM_Prop_Barrier_01", { 4.0f, 0, 9.5f }, 0.0f, { 1.6f, 0.6f, 0.35f });
        addCover("SM_Prop_Crate_01", { 9.5f, 0, 7.5f }, 30.0f, { 0.75f, 0.75f, 0.75f });
        addCover("SM_Prop_Barrier_01", { -4.0f, 0, 1.0f }, 0.0f, { 1.6f, 0.6f, 0.35f });
        addCover("SM_Prop_Crate_03", { 2.0f, 0, 0.0f }, 45.0f, { 0.75f, 0.75f, 0.75f });
        addCover("SM_Prop_Barrier_01", { 7.5f, 0, 1.5f }, 0.0f, { 1.6f, 0.6f, 0.35f });
        addCover("SM_Prop_Barrier_01", { -8.0f, 0, -12.0f }, 0.0f, { 1.6f, 0.6f, 0.35f });
        addCover("SM_Prop_Barrier_01", { -2.5f, 0, -14.0f }, 0.0f, { 1.6f, 0.6f, 0.35f });
        addCover("SM_Prop_Barrier_01", { 3.0f, 0, -12.0f }, 0.0f, { 1.6f, 0.6f, 0.35f });
        addCover("SM_Prop_Barrier_01", { 8.5f, 0, -13.5f }, 0.0f, { 1.6f, 0.6f, 0.35f });
    }
    // The enemy's back wall and the range's side walls (no cover spots).
    const glm::vec3 concrete(0.55f, 0.56f, 0.6f);
    s.block({ 0, 1.5f, -24 }, { 10, 1.5f, 0.25f }, concrete);
    for (float x : { -16.0f, 16.0f }) {
        s.block({ x, 1.5f, 2.5f }, { 0.25f, 1.5f, 27.5f }, concrete);
        for (const float z : khy::steps<float>(-24.0f, 30.0f, 1.5f)) m_ai.addObstacle({ { x, 0, z }, 0.8f });
    }
}

std::filesystem::path PlatoonModule::levelFile() const {
    const char* base = khy::runtimeBasePath();
    const std::filesystem::path levels = std::filesystem::path(base ? base : "") / "levels";
    std::string level = "range";
    if (const char* env = std::getenv("KHY_PLATOON_LEVEL"); env && *env) {
        const std::string want = env;
        // A plain name only (no folders): levels/<name>.level.json.
        if (want.find_first_of("/\\.") == std::string::npos) level = want;
        else khy::log::get(name())->warn("KHY_PLATOON_LEVEL='{}' is not a plain level name; using range", want);
    }
    std::filesystem::path file = levels / (level + ".level.json");
    std::error_code ec;
    if (level != "range" && !std::filesystem::exists(file, ec)) {
        khy::log::get(name())->warn("{} not found; using range", file.string());
        file = levels / "range.level.json";
    }
    return file;
}

std::vector<glm::vec3> PlatoonModule::levelPosts(const char* classname) const {
    std::vector<glm::vec3> out;
    const std::filesystem::path file = levelFile();
    khy::Level level;
    std::error_code ec;
    if (!std::filesystem::exists(file, ec) || !level.load(file.string(), nullptr)) return out;
    for (const khy::LevelEntity& e : level.entities)
        if (e.classname == classname) out.push_back(e.position);
    return out;
}

bool PlatoonModule::loadCoverLevel() {
    const std::filesystem::path file = levelFile();
    khy::Level level;
    std::error_code ec;
    if (!std::filesystem::exists(file, ec) || !level.load(file.string(), nullptr)) return false;
    int n = 0;
    int props = 0;
    for (const khy::LevelEntity& e : level.entities) {
        // "cover": soldiers take cover behind it; "prop" (G267): set dressing that blocks and is walked around.
        const bool cover = e.classname == "cover";
        if (!cover && e.classname != "prop") continue;
        const auto m = e.props.find("model");
        const auto pk = e.props.find("pack");
        glm::vec3 half(0.75f);
        if (const auto h = e.props.find("half"); h != e.props.end()) std::sscanf(h->second.c_str(), "%f %f %f", &half.x, &half.y, &half.z);
        addCover(m != e.props.end() ? m->second.c_str() : "SM_Prop_Crate_01", e.position, e.yaw, half, pk != e.props.end() ? pk->second : std::string(),
                 cover);
        if (cover) ++n;
        else ++props;
    }
    khy::log::get(name())->info("level {}: {} cover, {} props", file.filename().string(), n, props);
    return n > 0;
}

void PlatoonModule::addCover(const char* model, const glm::vec3& pos, float yaw, const glm::vec3& levelHalf, const std::string& pack, bool spots) {
    glm::vec3 half = levelHalf;
    std::vector<std::string> packs;
    if (!pack.empty()) packs.push_back(pack);
    packs.push_back("POLYGON_Prototype");
    const size_t before = m_scenery->colliders().size();
    if (!m_scenery->place(model, pos, yaw, 1.0f, true, packs))
        m_scenery->block(pos + glm::vec3(0.0f, half.y, 0.0f), half, { 0.5f, 0.42f, 0.3f });
    else if (m_scenery->colliders().size() > before)
        half = m_scenery->colliders().back().half; // the model's own size: a level's guess never leaves a gap or a wall of air
    if (spots) m_coverObjects.push_back({ pos, half, yaw });
    // Walked around: circles along its length, as wide as it is deep (one
    // big circle round a long barrier would cover the spots behind it).
    const glm::vec3 along = glm::vec3(glm::rotate(glm::mat4(1.0f), glm::radians(yaw), glm::vec3(0, 1, 0)) * glm::vec4(1, 0, 0, 0));
    const float r = std::min(half.x, half.z) + 0.05f;
    const float reach = std::max(0.0f, half.x - r);
    const int n = std::max(1, int(std::ceil(reach * 2.0f / r)) + 1);
    for (int i = 0; i < n; ++i) {
        const float t = n == 1 ? 0.0f : -reach + 2.0f * reach * float(i) / float(n - 1);
        m_ai.addObstacle({ pos + along * t, r });
    }
}

glm::vec3 PlatoonModule::threatFor(bool enemy) const {
    glm::vec3 sum(0.0f);
    int n = 0;
    for (const Soldier& o : m_soldiers)
        if (o.enemy != enemy && !o.dead) {
            sum += o.pos;
            ++n;
        }
    return n ? sum / float(n) : glm::vec3(0.0f, 0.0f, enemy ? 30.0f : -24.0f);
}

std::vector<PlatoonModule::CoverSpot> PlatoonModule::coverSpots(const glm::vec3& threat) const {
    // Behind each obstacle, on its face turned away from the danger: one
    // spot for a crate, one per 1.4 m along a barrier.
    std::vector<CoverSpot> out;
    for (size_t i = 0; i < m_coverObjects.size(); ++i) {
        const CoverObject& o = m_coverObjects[i];
        const glm::mat4 rot = glm::rotate(glm::mat4(1.0f), glm::radians(o.yaw), glm::vec3(0, 1, 0));
        const glm::vec3 ax = glm::vec3(rot * glm::vec4(1, 0, 0, 0)), az = glm::vec3(rot * glm::vec4(0, 0, 1, 0));
        const glm::vec3 toThreat = flat(threat - o.pos);
        if (glm::length(toThreat) < 1e-3f) continue;
        // The four faces: the one whose outside looks most away from the threat.
        const glm::vec3 normals[4] = { az, -az, ax, -ax };
        const float depth[4] = { o.half.z, o.half.z, o.half.x, o.half.x };
        const float width[4] = { o.half.x, o.half.x, o.half.z, o.half.z };
        int best = 0;
        for (int f = 1; f < 4; ++f)
            if (glm::dot(normals[f], toThreat) < glm::dot(normals[best], toThreat)) best = f;
        const glm::vec3 n = normals[best];
        const glm::vec3 across(-n.z, 0.0f, n.x);
        const int count = std::max(1, int(width[best] * 2.0f / 1.4f));
        for (int k = 0; k < count; ++k) {
            const float t = count == 1 ? 0.0f : (float(k) / float(count - 1) - 0.5f) * (width[best] * 2.0f - 1.0f);
            CoverSpot c;
            c.pos = o.pos + n * (depth[best] + 0.75f) + across * t;
            c.facing = -n;
            c.object = int(i);
            out.push_back(c);
        }
    }
    return out;
}

int PlatoonModule::coverObjectNear(const glm::vec3& p, float within) const {
    int best = -1;
    float bestD = within;
    for (size_t i = 0; i < m_coverObjects.size(); ++i) {
        const CoverObject& o = m_coverObjects[i];
        // Distance from the obstacle's footprint (a box turned by its yaw).
        const glm::mat4 toLocal = glm::rotate(glm::mat4(1.0f), glm::radians(-o.yaw), glm::vec3(0, 1, 0));
        const glm::vec3 l = glm::vec3(toLocal * glm::vec4(flat(p - o.pos), 0.0f));
        const float dx = std::max(0.0f, std::abs(l.x) - o.half.x), dz = std::max(0.0f, std::abs(l.z) - o.half.z);
        const float d = std::sqrt(dx * dx + dz * dz);
        if (d < bestD) {
            bestD = d;
            best = int(i);
        }
    }
    return best;
}

bool PlatoonModule::inCover(const Soldier& s) const {
    const khy::ai::Agent* a = m_ai.agent(s.id);
    const float speed = a ? glm::length(flat(a->velocity)) : 0.0f;
    return s.covering && speed < 0.6f && glm::length(flat(s.pos - s.coverPos)) < 0.8f; // settling in counts
}

void PlatoonModule::addSoldier(uint32_t id, const std::string& name, const glm::vec3& pos, bool enemy) {
    Soldier s;
    s.id = id;
    s.name = name;
    s.enemy = enemy;
    s.maxHp = s.hp = enemy ? 100.0f : 120.0f;
    s.pos = s.spawn = pos;
    s.yaw = s.spawnYaw = enemy ? 0.0f : 180.0f;
    s.body = std::make_unique<command_kit::Humanoid>(*m_kit, *m_models, enemy ? glm::vec3(1.0f, 0.45f, 0.4f) : glm::vec3(0.35f, 0.6f, 1.7f));
    m_ai.addAgent(id, "soldier", pos, s.yaw);
    m_ai.setTeam(id, enemy ? 2 : 1);
    m_soldiers.push_back(std::move(s));
}

void PlatoonModule::loadObjective() {
    const std::filesystem::path file = levelFile();
    khy::Level level;
    std::error_code ec;
    if (!std::filesystem::exists(file, ec) || !level.load(file.string(), nullptr)) return;
    for (const khy::LevelEntity& e : level.entities) {
        auto prop = [&](const char* k) { auto it = e.props.find(k); return it != e.props.end() ? it->second : std::string(); };
        if (e.classname == "objective") {
            if (!prop("title").empty()) m_objTitle = prop("title");
            if (!prop("done").empty()) m_objDone = prop("done");
            if (!prop("wave_delay").empty()) m_waveDelay = float(khy::toDouble(prop("wave_delay").c_str()));
        } else if (e.classname == "enemy") {
            PendingEnemy p;
            p.pos = e.position;
            if (!prop("wave").empty()) p.wave = std::max(1, int(khy::toDouble(prop("wave").c_str())));
            m_waveCount = std::max(m_waveCount, p.wave);
            m_pending.push_back(p);
        }
    }
}

void PlatoonModule::updateWaves(float dt) {
    if (m_wave >= m_waveCount || !living(true).empty()) { m_waveWait = 0.0f; return; }
    m_waveWait += dt;
    if (m_waveWait < m_waveDelay) return;
    m_waveWait = 0.0f;
    ++m_wave;
    for (const PendingEnemy& p : m_pending)
        if (p.wave == m_wave) {
            const uint32_t id = m_nextEnemy++;
            addSoldier(id, "Enemy " + std::to_string(id - kFirstEnemy + 1), p.pos, true);
            khy::ai::Order hold;
            hold.kind = khy::ai::Order::Kind::Hold;
            hold.position = p.pos;
            m_ai.order(id, hold);
        }
    khy::log::get(name())->info("wave {} of {} is on the field: {} enemies", m_wave, m_waveCount, living(true).size());
}

void PlatoonModule::reviveAll() {
    for (Soldier& s : m_soldiers) {
        const bool wasDead = s.dead;
        s.dead = false;
        s.hp = s.maxHp;
        s.deadFor = 0.0f;
        s.sinceShot = 1e9f;
        s.covering = false;
        s.pos = s.spawn;
        s.yaw = s.spawnYaw;
        s.aimAt = 0;
        s.body->setVisible(true);
        s.body->act(""); // out of the death pose
        if (wasDead) {
            m_ai.addAgent(s.id, "soldier", s.spawn, s.spawnYaw);
            m_ai.setTeam(s.id, s.enemy ? 2 : 1);
        } else if (khy::ai::Agent* a = m_ai.agent(s.id)) {
            a->position = s.spawn;
            a->velocity = glm::vec3(0.0f);
            a->yaw = s.spawnYaw;
        }
        if (s.enemy) {
            khy::ai::Order hold;
            hold.kind = khy::ai::Order::Kind::Hold;
            hold.position = s.spawn;
            m_ai.order(s.id, hold);
        }
    }
    m_selection.set(living(false));
    m_announcedClear = false;
}

PlatoonModule::Soldier* PlatoonModule::soldier(uint32_t id) {
    for (Soldier& s : m_soldiers)
        if (s.id == id) return &s;
    return nullptr;
}

const PlatoonModule::Soldier* PlatoonModule::soldier(uint32_t id) const {
    for (const Soldier& s : m_soldiers)
        if (s.id == id) return &s;
    return nullptr;
}

std::vector<uint32_t> PlatoonModule::living(bool enemy) const {
    std::vector<uint32_t> out;
    for (const Soldier& s : m_soldiers)
        if (s.enemy == enemy && !s.dead) out.push_back(s.id);
    return out;
}

// ---------------------------------------------------------------- orders

void PlatoonModule::give(khy::OrderKind kind, uint32_t target, const glm::vec3* point, bool queue) {
    if (m_selection.empty()) {
        m_hud->toast("Select soldiers first");
        return;
    }
    khy::Order o;
    o.kind = kind;
    o.units = m_selection.ids();
    o.target = target;
    o.formation = m_formation;
    o.spacing = 2.2f;
    o.queue = queue;
    if (point) {
        o.point = *point;
        o.hasPoint = true;
        // Face the way they're going (formation slots turn with it).
        glm::vec3 centre(0.0f);
        for (uint32_t u : o.units) centre += m_ai.agent(u) ? m_ai.agent(u)->position : glm::vec3(0.0f);
        centre /= float(o.units.size());
        if (glm::length(flat(*point - centre)) > 1.0f) {
            o.yawDegrees = khy::yawOf(flat(*point - centre));
            o.hasYaw = true;
        }
    }
    if (kind == khy::OrderKind::Regroup && !point) {
        // Around the first selected.
        o.point = m_ai.agent(o.units.front())->position;
        o.hasPoint = true;
        o.formation = khy::Formation::Circle;
    }
    std::string why;
    if (!m_board.issue(o, &why)) {
        m_hud->toast(why.empty() ? "Can't do that" : why);
        return;
    }
    if (o.hasPoint) {
        m_marker3 = o.point;
        m_markerLeft = 1.2f;
    }
    std::string who = m_selection.size() == 1 ? soldier(o.units.front())->name : std::to_string(m_selection.size()) + " soldiers";
    std::string what = khy::orderLabel(kind);
    if (target)
        if (const Soldier* t = soldier(target)) what += ": " + t->name;
    m_hud->toast(who + ", " + what, 1.4f);
}

void PlatoonModule::takeCover(const glm::vec3* near) {
    // Spots behind the obstacles, on the side away from the enemy; near
    // the pointer when given (the obstacle clicked first). Then everyone
    // at once, shortest run first: the closest soldier-and-spot pair is
    // settled, then the next, so nobody crosses the squad to a far spot
    // while a nearer one is left for someone else to run past.
    std::vector<uint32_t> units = m_selection.ids();
    if (units.empty()) {
        m_hud->toast("Select soldiers first");
        return;
    }
    for (uint32_t u : units)
        if (Soldier* s = soldier(u)) s->covering = false;
    std::vector<CoverSpot> spots = coverSpots(threatFor(false));
    const int clicked = near ? coverObjectNear(*near, 2.0f) : -1;
    // Spots someone else already holds are taken.
    std::erase_if(spots, [&](const CoverSpot& c) {
        for (const Soldier& o : m_soldiers)
            if (!o.dead && !o.enemy && o.covering && glm::length(flat(o.coverPos - c.pos)) < 0.9f) return true;
        return false;
    });
    auto cost = [&](const Soldier& s, const CoverSpot& c) {
        float d = glm::length(flat(c.pos - s.pos));
        if (near) d = d * 0.35f + glm::length(flat(c.pos - *near)) + (c.object == clicked ? 0.0f : 6.0f);
        return d;
    };
    std::vector<uint32_t> left;
    for (uint32_t u : units)
        if (soldier(u) && !soldier(u)->dead) left.push_back(u);
    int placed = 0;
    while (!left.empty() && !spots.empty()) {
        size_t bu = 0, bs = 0;
        float best = 1e9f;
        for (size_t i = 0; i < left.size(); ++i)
            for (size_t j = 0; j < spots.size(); ++j)
                if (const float c = cost(*soldier(left[i]), spots[j]); c < best) {
                    best = c;
                    bu = i;
                    bs = j;
                }
        Soldier& s = *soldier(left[bu]);
        const CoverSpot spot = spots[bs];
        left.erase(left.begin() + long(bu));
        spots.erase(spots.begin() + long(bs));
        khy::Order o;
        o.kind = khy::OrderKind::Stay;
        o.units = { s.id };
        o.point = spot.pos;
        o.hasPoint = true;
        if (m_board.issue(o)) {
            s.covering = true;
            s.coverPos = spot.pos;
            s.coverFacing = spot.facing;
            ++placed;
        }
    }
    m_hud->toast(placed == 0 ? "No cover left" : left.empty() ? "Take cover!" : "Take cover! (not enough for everyone)", 1.4f);
    if (placed && near) {
        m_marker3 = *near;
        m_markerLeft = 1.2f;
    }
}

// The controller's select: a tap selects what's under the ring (a click);
// held, a box grows around the ring and selects everyone in it when let
// go (the mouse's drag-box). With cmd.queue held it adds, as a drag does.
void PlatoonModule::padSelect(khy::InputMap& in, command_kit::CommandInput::Frame& f, float dt) {
    if (f.wheelOpen) {
        m_padSelectHeld = -1.0f;
        return;
    }
    if (in.pressed("rts.select")) m_padSelectHeld = 0.0f;
    if (m_padSelectHeld < 0.0f) return;
    const glm::vec2 c = f.pointer;
    const float grow = std::max(0.0f, m_padSelectHeld - 0.3f);
    const glm::vec2 half(std::min(40.0f + 420.0f * grow, 600.0f), std::min(30.0f + 300.0f * grow, 420.0f));
    if (in.held("rts.select")) {
        m_padSelectHeld += dt;
        if (grow > 0.0f) {
            f.dragging = true;
            f.boxA = c - half;
            f.boxB = c + half;
        }
        return;
    }
    // Let go.
    if (grow > 0.0f) {
        f.boxDone = true;
        f.boxA = c - half;
        f.boxB = c + half;
    } else {
        f.click = true;
        f.touch = false;
    }
    m_padSelectHeld = -1.0f;
}

// The settings panel (RmlUi, khy::DemoPanelModule, right side, folded):
// Start or F3 opens it, Esc too (with Quit). The same things the HUD bar
// does, reachable by controller row by row.
void PlatoonModule::buildPanel() {
    auto* panel = m_app->getModule<khy::DemoPanelModule>();
    if (!panel) return;
    auto& s = panel->section("Platoon");
    m_formationIndex = int(m_formation);
    s.choice("Formation", khy::DemoPanelModule::Ref<int>([this] {
                 m_formationIndex = int(m_formation);
                 return &m_formationIndex;
             }),
             std::vector<std::string>{ khy::formationName(khy::Formation::Line), khy::formationName(khy::Formation::Wedge),
                                       khy::formationName(khy::Formation::Column), khy::formationName(khy::Formation::Circle) },
             [this] { m_formation = khy::Formation(m_formationIndex); });
    s.button("Select everyone", [this] { selectAll(); });
    s.button("Hold position", [this] { give(khy::OrderKind::Stay); });
    s.button("Take cover", [this] { takeCover(); });
    s.button("Regroup", [this] { give(khy::OrderKind::Regroup); });
    s.hint("Groups: Ctrl+1-9 stores the selection, 1-9 brings it back.",
           "Groups: hold {rts.groups} and press the d-pad (up, right, down, left) for groups 1-4; hold {cmd.force} too to store.");
    s.note("Attack and Focus fire are orders at the ring: {cmd.context} (with {cmd.force} for focus fire) or the order wheel ({cmd.wheel}).");
    panel->setState(khy::DemoPanelModule::State::Collapsed);
}

void PlatoonModule::cycleFormation() {
    m_formation = khy::Formation((int(m_formation) + 1) % 4);
    m_hud->toast(std::string("Formation: ") + khy::formationName(m_formation), 1.2f);
}

void PlatoonModule::selectAll() {
    m_selection.set(living(false));
    m_hud->toast("Everyone", 0.8f);
}

void PlatoonModule::cycleSelection(int step) {
    const std::vector<uint32_t> mine = living(false);
    if (mine.empty()) return;
    size_t at = 0;
    if (m_selection.size() == 1) {
        auto it = std::find(mine.begin(), mine.end(), m_selection.ids().front());
        if (it != mine.end()) at = size_t((int(it - mine.begin()) + step + int(mine.size())) % int(mine.size()));
    }
    m_selection.select(mine[at]);
    m_focusGoal = soldier(mine[at])->pos;
}

std::vector<khy::ScreenUnit> PlatoonModule::screenUnits() const {
    const khy::Camera& cam = m_app->camera();
    int w = 1, h = 1;
    m_app->window().size(w, h);
    const glm::mat4 vp = khy::engineProjection(cam.fovDegrees, float(w) / float(std::max(h, 1)), cam.nearPlane, cam.farPlane) *
                         glm::lookAt(cam.position, cam.target, cam.up);
    std::vector<khy::ScreenUnit> out;
    for (const Soldier& s : m_soldiers) {
        if (s.dead) continue;
        const glm::vec4 c = vp * glm::vec4(s.pos + glm::vec3(0.0f, 0.9f, 0.0f), 1.0f);
        khy::ScreenUnit u;
        u.id = s.id;
        u.onScreen = c.w > 0.0f;
        if (u.onScreen) u.screen = { (c.x / c.w * 0.5f + 0.5f) * float(w), (c.y / c.w * 0.5f + 0.5f) * float(h) };
        out.push_back(u);
    }
    return out;
}

khy::PointerTarget PlatoonModule::pick(const glm::vec2& pointer) const {
    khy::PointerTarget t;
    // A soldier within a finger's width of the pointer.
    if (const uint32_t id = khy::unitNear(screenUnits(), pointer, 34.0f)) {
        const Soldier* s = soldier(id);
        t.thing = id;
        t.relation = s->enemy ? khy::Relation::Hostile : khy::Relation::Own;
        t.point = s->pos;
        return t;
    }
    const khy::Camera& cam = m_app->camera();
    int w = 1, h = 1;
    m_app->window().size(w, h);
    const khy::Ray ray = khy::screenToRay(pointer, { float(w), float(h) }, glm::lookAt(cam.position, cam.target, cam.up),
                                          khy::engineProjection(cam.fovDegrees, float(w) / float(std::max(h, 1)), cam.nearPlane, cam.farPlane));
    if (float d = khy::rayPlaneY(ray, 0.0f); d > 0.0f) t.point = ray.at(d);
    else t.point = m_focus;
    return t;
}

void PlatoonModule::click(const command_kit::CommandInput::Frame& f) {
    const khy::PointerTarget t = pick(f.pointer);
    // A button armed a targeted order: this click is its target.
    if (m_armed != khy::OrderKind::None) {
        if (t.relation == khy::Relation::Hostile) give(m_armed, t.thing);
        else m_hud->toast("That's not an enemy", 1.0f);
        m_armed = khy::OrderKind::None;
        return;
    }
    if (t.relation == khy::Relation::Own) {
        if (f.queue || f.touch) m_selection.toggle(t.thing); // Shift+click, or tapping soldiers one by one
        else m_selection.select(t.thing);
        // Twice on the same soldier: the view goes to them.
        if (m_lastClicked == t.thing && m_clock - m_lastClick < 0.4f) m_focusGoal = soldier(t.thing)->pos;
        m_lastClicked = t.thing;
        m_lastClick = m_clock;
        return;
    }
    // A finger has no right button: tapping elsewhere with soldiers selected orders them.
    if (f.touch && !m_selection.empty()) {
        giveContext(f.pointer, f.force, false);
        return;
    }
    if (!f.queue) m_selection.clear();
}

void PlatoonModule::giveContext(const glm::vec2& pointer, bool force, bool queue) {
    const khy::PointerTarget t = pick(pointer);
    khy::UnitAbilities can;
    can.attack = true;
    can.fetch = false;
    khy::PointerModifiers mods;
    mods.force = force;
    mods.queue = queue;
    // On the ground next to a crate or a barrier: take cover behind it.
    if (t.relation == khy::Relation::Ground && !force && !m_selection.empty() && coverObjectNear(t.point, 1.6f) >= 0) {
        takeCover(&t.point);
        return;
    }
    const khy::Order o = khy::contextOrder(m_selection.ids(), t, can, mods);
    if (o.kind == khy::OrderKind::None) return;
    give(o.kind, o.target, o.hasPoint ? &o.point : nullptr, queue);
}

void PlatoonModule::giveWheel(int item, const glm::vec2& pointer) {
    const khy::PointerTarget t = pick(pointer);
    switch (item) {
    case WMove: give(khy::OrderKind::Move, 0, &t.point); break;
    case WAttack:
    case WFocus:
        if (t.relation == khy::Relation::Hostile) give(item == WAttack ? khy::OrderKind::Attack : khy::OrderKind::FocusFire, t.thing);
        else m_hud->toast("Point at an enemy", 1.0f);
        break;
    case WHold: give(khy::OrderKind::Stay, 0, &t.point); break;
    case WCover: takeCover(&t.point); break;
    case WRegroup: give(khy::OrderKind::Regroup, 0, &t.point); break;
    case WFollow:
        if (t.relation == khy::Relation::Own) {
            // Everyone else selected follows that soldier.
            m_selection.remove(t.thing);
            give(khy::OrderKind::Follow, t.thing);
            m_selection.add(t.thing);
        } else {
            m_hud->toast("Point at one of yours", 1.0f);
        }
        break;
    case WFormation: cycleFormation(); break;
    default: break;
    }
}

void PlatoonModule::pressButton(int button) {
    switch (button) {
    case BAll: selectAll(); break;
    case BHold: give(khy::OrderKind::Stay); break;
    case BCover: takeCover(); break;
    case BAttack:
    case BFocus:
        m_armed = button == BAttack ? khy::OrderKind::Attack : khy::OrderKind::FocusFire;
        m_hud->toast("Now tap an enemy", 1.5f);
        break;
    case BRegroup: give(khy::OrderKind::Regroup); break;
    case BFormation: cycleFormation(); break;
    default: break;
    }
}

// ---------------------------------------------------------------- the fight

bool PlatoonModule::clearShot(const glm::vec3& from, const glm::vec3& to) const {
    const glm::vec3 d = to - from;
    const float len = glm::length(d);
    if (len < 0.1f) return true;
    const khy::RigidWorld::RayHit hit = m_rigid->world().raycast(from, d / len, len - 0.3f);
    return !hit.hit || hit.point.y < 0.02f; // the ground under a low ray doesn't count
}

void PlatoonModule::handleEvents(const std::vector<khy::ai::AiEvent>& events) {
    for (const khy::ai::AiEvent& e : events) {
        if (e.kind != khy::ai::AiEvent::Kind::Attack) continue;
        Soldier* from = soldier(e.who);
        Soldier* at = soldier(e.other);
        if (from && at && !from->dead && !at->dead) shoot(*from, *at);
    }
}

void PlatoonModule::shoot(Soldier& from, Soldier& at) {
    from.aimAt = at.id;
    from.sinceShot = 0.0f;
    from.body->act("Pistol_Shoot", false, 1.3f, 0.05f, true);
    const glm::vec3 muzzle = from.pos + glm::vec3(0.0f, kEye, 0.0f) + glm::normalize(flat(at.pos - from.pos) + glm::vec3(0.001f, 0, 0)) * 0.5f;
    glm::vec3 aim = at.pos + glm::vec3(0.0f, kEye - 0.2f, 0.0f);
    // Crouched behind cover, only the head shows over it.
    const bool covered = inCover(at) && glm::dot(flat(from.pos - at.pos), at.coverFacing) > 0.0f;
    if (covered) aim.y = 1.05f;
    float chance = from.enemy ? 0.38f : 0.45f;
    if (covered) chance *= 0.35f;
    if (!clearShot(muzzle, aim)) chance = 0.0f; // it hits the cover
    // Deterministic rolls: the same fight every run (replays, the self-play).
    m_nextRoll = m_nextRoll * 1664525u + 1013904223u;
    const float roll = float(m_nextRoll >> 8) / float(1u << 24);
    const bool hit = roll < chance;
    Tracer t;
    t.from = muzzle;
    t.to = hit ? aim : aim + glm::vec3(std::sin(roll * 40.0f), std::cos(roll * 31.0f) * 0.4f, 0.0f) * 0.8f;
    t.left = 0.09f;
    t.hit = hit;
    m_tracers.push_back(t);
    if (!hit) return;
    at.hp -= 20.0f;
    at.body->act("Hit_Chest", false, 1.4f, 0.05f, true);
    if (at.hp <= 0.0f) kill(at);
}

void PlatoonModule::kill(Soldier& s) {
    s.dead = true;
    s.hp = 0.0f;
    s.body->act("Death01", false, 1.0f, 0.1f, true);
    s.covering = false;
    m_ai.remove(s.id);
    m_selection.remove(s.id);
    m_board.forget(s.id);
    m_board.targetGone(s.id); // attack / focus fire on it: done
    khy::log::get(name())->info("{} is down", s.name);
    m_hud->toast(s.name + " is down", 1.5f);
}

// ---------------------------------------------------------------- the frame

void PlatoonModule::onInput(const khy::InputEvent& e) {
    m_cmd.onInput(e);
    if (e.type == khy::EventType::WindowFocusGained) m_windowFocused = true;
    if (e.type == khy::EventType::WindowFocusLost) m_windowFocused = false;
    if (e.type == khy::EventType::MouseWheel && !m_app->uiCapturesMouse())
        m_distanceGoal = std::clamp(m_distanceGoal * std::pow(0.88f, e.dy), 8.0f, 50.0f);
}

void PlatoonModule::centerOnSelection() {
    glm::vec3 sum(0.0f);
    int n = 0;
    for (uint32_t u : m_selection.ids())
        if (const Soldier* s = soldier(u)) {
            sum += s->pos;
            ++n;
        }
    if (n) m_focusGoal = sum / float(n);
}

// An XCOM-style view over the field. Mouse: right-drag turns and tilts it
// (as in the procedural demo), middle-drag moves it, the wheel zooms, the
// window's edges move it (settings). Keys: WASD / arrows move, Q and E
// turn. Controller: the left stick moves, the right stick turns and
// zooms. Every control moves a goal and the view glides there.
void PlatoonModule::updateCamera(const command_kit::CommandInput::Frame& f, float dt) {
    khy::InputMap& in = m_input->map(0);
    float fwdPan = 0.0f, sidePan = 0.0f;
    const glm::vec2 pan = in.axis2("move");
    fwdPan += pan.y;
    sidePan += pan.x;
    if (!m_cmd.wheelOpen()) {
        const glm::vec2 turn = in.axis2("look.rate");
        m_yawGoal += turn.x * 110.0f * dt;
        m_distanceGoal = std::clamp(m_distanceGoal * (1.0f + turn.y * 1.4f * dt), 8.0f, 50.0f);
    }
    if (in.held("rts.left")) m_yawGoal -= 110.0f * dt;
    if (in.held("rts.right")) m_yawGoal += 110.0f * dt;
    // The mouse: right-drag turns and tilts, middle-drag moves the ground under it.
    m_yawGoal += f.orbit.x * 0.3f;
    m_pitchGoal = std::clamp(m_pitchGoal + f.orbit.y * 0.25f, 22.0f, 82.0f);
    if (m_edgePan && !m_app->uiCapturesMouse() && !m_cmd.padActive() && !f.dragging) {
        int w = 1, h = 1;
        m_app->window().size(w, h);
        const khy::Window::MouseState& mouse = m_app->window().mouseState();
        const float mx = mouse.x, my = mouse.y;
        const bool buttons = mouse.leftButtonDown || mouse.rightButtonDown || mouse.middleButtonDown;
        const float edge = 6.0f;
        if (!buttons && m_windowFocused && mx >= 0.0f && my >= 0.0f && mx <= float(w) && my <= float(h)) {
            if (mx <= edge) sidePan -= 1.0f;
            if (mx >= float(w) - edge) sidePan += 1.0f;
            if (my <= edge) fwdPan += 1.0f;
            if (my >= float(h) - edge) fwdPan -= 1.0f;
        }
    }
    const glm::vec3 fwd = khy::yawForward(m_camYaw);
    const glm::vec3 right(-fwd.z, 0.0f, fwd.x);
    m_focusGoal += (fwd * fwdPan + right * sidePan) * (m_camDistance * 0.9f * dt);
    // Dragging with the middle button: the ground follows the pointer.
    const float perPoint = m_camDistance * 0.0016f;
    m_focusGoal += (-right * f.pan.x + fwd * f.pan.y) * perPoint;
    if (in.pressed("rts.center")) centerOnSelection();
    m_focusGoal.x = std::clamp(m_focusGoal.x, -20.0f, 20.0f);
    m_focusGoal.z = std::clamp(m_focusGoal.z, -28.0f, 30.0f);

    // Glide: quick enough to feel direct, smooth enough never to jump.
    const float k = 1.0f - std::exp(-12.0f * dt);
    m_camYaw += (m_yawGoal - m_camYaw) * k;
    m_camPitch += (m_pitchGoal - m_camPitch) * k;
    m_camDistance += (m_distanceGoal - m_camDistance) * k;
    m_focus += (m_focusGoal - m_focus) * (1.0f - std::exp(-9.0f * dt));

    const glm::vec3 view = khy::yawForward(m_camYaw);
    const float p = glm::radians(m_camPitch);
    khy::Camera& cam = m_app->camera();
    cam.target = m_focus;
    cam.position = m_focus - view * (std::cos(p) * m_camDistance) + glm::vec3(0.0f, std::sin(p) * m_camDistance, 0.0f);
    cam.up = glm::vec3(0.0f, 1.0f, 0.0f);
}

void PlatoonModule::update(const khy::UpdateContext& ctx) {
    const float dt = std::min(ctx.dt, 0.05f);
    m_clock += dt;
    // KHY_PLATOON_KILL_AT=<seconds>: from then on every enemy on the field is put down (a check of the waves without playing the assault).
    static bool killed = false;
    if (const char* k = std::getenv("KHY_PLATOON_KILL_AT"); k && !killed && m_clock > float(khy::toDouble(k))) {
        killed = true; // once: the next wave then comes by itself
        for (Soldier& s : m_soldiers)
            if (s.enemy && !s.dead) kill(s);
    }
    updateWaves(dt);
    if (m_quitAfter > 0.0f && m_clock > m_quitAfter) {
        m_app->window().requestClose();
    }
    khy::InputMap& in = m_input->map(0);
    if (in.pressed("panels")) m_app->setPanelsVisible(!m_app->panelsVisible());

    command_kit::CommandInput::Frame f = m_cmd.update(in, *m_app, false, dt);
    padSelect(in, f, dt);
    if (f.click) click(f);
    if (f.boxDone) {
        std::vector<khy::ScreenUnit> mine;
        for (const khy::ScreenUnit& u : screenUnits())
            if (!soldier(u.id)->enemy) mine.push_back(u);
        const std::vector<uint32_t> inside = khy::unitsInRect(mine, f.boxA, f.boxB);
        if (f.queue)
            for (uint32_t id : inside) m_selection.add(id);
        else if (!inside.empty())
            m_selection.set(inside);
    }
    if (f.context) {
        m_armed = khy::OrderKind::None;
        giveContext(f.pointer, f.force, f.queue);
    }
    if (f.wheelGiven >= 0) giveWheel(f.wheelGiven, f.wheelTarget);
    if (!f.wheelOpen) {
        // With RT held the d-pad is groups (above), not these orders.
        const bool groups = in.held("rts.groups");
        if (in.pressed("rts.all") && !groups) selectAll();
        if (in.pressed("rts.next") && !groups) cycleSelection(1);
        if (in.pressed("rts.prev") && !groups) cycleSelection(-1);
        if (in.pressed("rts.hold")) give(khy::OrderKind::Stay);
        if (in.pressed("rts.cover")) takeCover();
        if (in.pressed("rts.regroup") && !groups) give(khy::OrderKind::Regroup);
        if (in.pressed("rts.formation")) cycleFormation();
        const bool store = in.held("cmd.force"); // Ctrl or LT
        for (int g = 1; g <= 9; ++g)
            // The d-pad is bound to groups 1-4 too: only with RT held.
            if (in.pressed("rts.group" + std::to_string(g)) && (g > 4 || groups || !m_cmd.padActive())) {
                if (store) {
                    m_selection.storeGroup(g);
                    m_hud->toast("Group " + std::to_string(g) + " stored", 1.0f);
                } else if (!m_selection.recallGroup(g)) {
                    m_hud->toast("Group " + std::to_string(g) + " is empty", 1.0f);
                }
            }
    }
    if (m_demo) runDemo(dt);
    if (!m_shot.empty()) updateShotHook();

    // The AI moves everyone (no bodies to push: the field is flat) and says who shoots.
    for (Soldier& s : m_soldiers) {
        if (s.dead) continue;
        const khy::UnitOrder* o = m_board.current(s.id);
        if (o && o->status == khy::UnitOrder::Status::Given) m_board.markRunning(s.id);
    }
    m_ai.update(dt);
    const std::vector<khy::ai::AiEvent> events = m_ai.takeEvents();
    m_bridge->handle(events);
    handleEvents(events);
    if (!m_announcedClear && living(true).empty()) {
        m_announcedClear = true;
        m_hud->toast("Area clear!", 3.0f);
        khy::log::get(name())->info("area clear: {} of 6 soldiers standing", living(false).size());
    }

    updateCamera(f, dt);
    updateBodies(dt);
    if (m_script) m_script->fireEvents();
    updateHud(dt);
}

void PlatoonModule::updateBodies(float dt) {
    for (Soldier& s : m_soldiers) {
        s.sinceShot += dt;
        if (s.dead) {
            s.deadFor += dt;
            s.body->update(s.pos, 180.0f - s.yaw, 0.0f, dt);
            if (s.deadFor > 6.0f) s.body->setVisible(false);
            continue;
        }
        const khy::ai::Agent* a = m_ai.agent(s.id);
        s.pos = a->position;
        const float speed = glm::length(flat(a->velocity));
        // Face the one it's shooting at; else where it goes, or what it watches.
        float face = a->yaw;
        const Soldier* target = s.sinceShot < 2.5f ? soldier(s.aimAt) : nullptr;
        if (target && !target->dead && speed < 0.5f) face = aiYaw(flat(target->pos - s.pos));
        else if (s.covering && speed < 0.3f) face = aiYaw(s.coverFacing);
        s.yaw += angleDelta(s.yaw, face) * (1.0f - std::exp(-10.0f * dt));
        // Stance: running, crouched in cover, gun up after a fight, at ease.
        const bool hidden = inCover(s);
        const std::string& now = s.body->acting();
        const bool oneShot = now == "Pistol_Shoot" || now == "Hit_Chest";
        if (!oneShot || s.body->actionFinished()) {
            const bool still = speed <= 0.3f;
            if (still && hidden && s.sinceShot > 0.6f) s.body->act("Crouch_Idle_Loop", true, 1.0f, 0.25f);
            else if (still && (s.sinceShot < 6.0f || a->focus)) s.body->act("Pistol_Idle_Loop", true, 1.0f, 0.2f);
            else s.body->act("");
        }
        s.body->update(s.pos, 180.0f - s.yaw, speed, dt);
    }
    for (Tracer& t : m_tracers) t.left -= dt;
    m_tracers.erase(std::remove_if(m_tracers.begin(), m_tracers.end(), [](const Tracer& t) { return t.left <= 0.0f; }), m_tracers.end());
    m_markerLeft -= dt;
}

void PlatoonModule::updateHud(float dt) {
    const command_kit::CommandInput::Frame& f = m_cmd.frame();
    std::string sel = "Selected: none (click, drag or tap your soldiers)";
    if (m_selection.size() == 1) sel = "Selected: " + soldier(m_selection.ids().front())->name;
    else if (!m_selection.empty()) sel = "Selected: " + std::to_string(m_selection.size()) + " soldiers";
    std::string orderLine = "Order: none";
    if (!m_selection.empty()) {
        const khy::UnitOrder* o = m_board.current(m_selection.ids().front());
        orderLine = std::string("Order: ") + (o ? khy::orderLabel(o->kind) : "free to fight");
        if (o && o->target)
            if (const Soldier* t = soldier(o->target)) orderLine += " (" + t->name + ")";
    }
    int hp = 0;
    for (const Soldier& s : m_soldiers)
        if (!s.enemy && !s.dead) hp += int(s.hp);
    m_hud->setLines({ { sel, "#ffcf5c" },
                      { orderLine },
                      { std::string("Formation: ") + khy::formationName(m_formation) },
                      { "Squad: " + std::to_string(living(false).size()) + " of 6 standing, " + std::to_string(hp) + " health",
                        living(false).size() >= 4 ? "#6fe39a" : "#ff8a7a" },
                      { living(true).empty() && m_wave >= m_waveCount ? m_objDone : m_objTitle + (m_waveCount > 1 ? " (wave " + std::to_string(m_wave) + " of " + std::to_string(m_waveCount) + ")" : std::string()) + ": enemies left " + std::to_string(living(true).size()),
                        living(true).empty() && m_wave >= m_waveCount ? "#6fe39a" : "#aab3cc" } });
    // Prompt text: {action} shows that button on the device in use.
    // Attack and Focus fire are armed by a tap or click, then given with
    // the next one; a controller gives them at the ring directly.
    const bool pad = m_cmd.padActive();
    m_hud->setButtons({ { "👥", "Everyone", "{rts.all}", false },
                        { "✋", "Hold", "{rts.hold}", false },
                        { "🛡", "Cover", "{rts.cover}", false },
                        { "🎯", "Attack", pad ? "{cmd.context}" : "{touch:tap}", m_armed == khy::OrderKind::Attack },
                        { "💥", "Focus fire", pad ? "{cmd.force}+{cmd.context}" : "{touch:tap}", m_armed == khy::OrderKind::FocusFire },
                        { "🔄", "Regroup", "{rts.regroup}", false },
                        { "🔷", khy::formationName(m_formation), "{rts.formation}", false } });
    // A touch screen gets its own line: taps and drags on the scene, and
    // the buttons above are tapped themselves.
    const bool fingers = m_input->promptStyle() == khy::PromptStyle::Touch;
    m_hud->setHint(fingers ? "{touch:tap} a soldier: select, drag: select an area · {touch:tap} the ground: order there · "
                             "{touch:hold} order wheel"
                   : m_cmd.padActive()
                       ? "{move} move the view · {look.rate} turn/zoom · {rts.center} centre · {rts.select} select, hold: select an area · "
                         "{cmd.context} order at the ring (by a crate: take cover; {cmd.force} focus fire) · hold {cmd.wheel} order wheel · "
                         "{rts.all}{rts.next}{rts.regroup} all, next, regroup · hold {rts.groups} + d-pad: groups 1-4 ({cmd.force} too: store)"
                       : "{mouse:left} click or drag: select · {mouse:right} order (by a crate: take cover; {cmd.force} focus fire, "
                         "{cmd.queue} queue), hold: order wheel, drag: turn the view · drag {mouse:middle}, {move}: move the view · "
                         "{rts.left}{rts.right} turn, wheel: zoom · {rts.center} centre · {rts.group1}{rts.group2}{rts.group3} groups (Ctrl+1-9 store)");
    m_hud->update(f, dt);
}

void PlatoonModule::render(const khy::RenderContext& ctx) {
    m_scenery->render(ctx);
    for (Soldier& s : m_soldiers) {
        s.body->render(ctx);
        if (s.dead) continue;
        const glm::mat4 at = glm::translate(glm::mat4(1.0f), s.pos);
        if (m_selection.contains(s.id)) m_ring->draw(ctx, glm::scale(at * glm::translate(glm::mat4(1.0f), { 0, 0.02f, 0 }), { 0.9f, 0.03f, 0.9f }));
        // The one your selection is told to shoot at.
        bool targeted = false;
        for (uint32_t u : m_selection.ids())
            if (const khy::UnitOrder* o = m_board.current(u); o && o->target == s.id) targeted = true;
        if (targeted) m_enemyRing->draw(ctx, glm::scale(at * glm::translate(glm::mat4(1.0f), { 0, 0.02f, 0 }), { 1.1f, 0.03f, 1.1f }));
        // Health: a bar over the head.
        const glm::mat4 bar = at * glm::translate(glm::mat4(1.0f), { 0, 2.15f, 0 });
        m_hpBack->draw(ctx, glm::scale(bar, { 0.8f, 0.07f, 0.07f }));
        const float frac = std::clamp(s.hp / s.maxHp, 0.0f, 1.0f);
        m_hpFront->draw(ctx, glm::scale(bar * glm::translate(glm::mat4(1.0f), { -0.4f * (1.0f - frac), 0.0f, 0.0f }), { 0.8f * frac + 0.01f, 0.09f, 0.09f }));
    }
    for (const Tracer& t : m_tracers) m_tracer->draw(ctx, beam(t.from, t.to, 0.035f));
    if (m_markerLeft > 0.0f)
        m_marker->draw(ctx, glm::scale(glm::translate(glm::mat4(1.0f), m_marker3 + glm::vec3(0, 0.03f, 0)), { 0.5f, 0.04f, 0.5f }));
}

void PlatoonModule::renderShadow(const khy::ShadowRenderContext& ctx) {
    m_scenery->renderShadow(ctx);
    for (Soldier& s : m_soldiers) s.body->renderShadow(ctx);
}

// ---------------------------------------------------------------- KHY_PLATOON_SHOT

// Picture hooks for the build thread: KHY_PLATOON_SHOT=<name> puts the game in a state to take a screenshot of, by making the engine hear
// the input a player would give (Window::inject*), so the real path runs. Names: field (nothing), wheel (the order wheel open in the
// middle), dragbox (a box being dragged over the field). Pair it with KHY_QUIT_AT_FRAME and KHY_SHOTS.
void PlatoonModule::updateShotHook() {
    khy::Window& win = m_app->window();
    int w = 1, h = 1;
    win.size(w, h);
    const float cx = float(w) * 0.5f, cy = float(h) * 0.5f;
    auto at = [&](float mark) { return m_shotClock < mark && m_clock >= mark; };
    if (m_shotClock < 0.0f) m_shotClock = 0.0f;
    if (at(0.5f)) {
        if (auto* shell = m_app->getModule<khy::GameShellModule>(); shell && shell->menuOpen()) shell->closeMenu(); // the title menu
    }
    // Straight into the command input (no window or OS in between: a real
    // desktop may not deliver warped or pushed events): the same events a
    // mouse makes. A left press held still opens the wheel (long press).
    auto mouse = [&](khy::EventType type, float x, float y) {
        khy::InputEvent e;
        e.type = type;
        e.button = khy::MouseButton::Left;
        e.x = x;
        e.y = y;
        m_cmd.onInput(e);
    };
    if (m_shot == "wheel") {
        if (at(1.5f)) mouse(khy::EventType::MouseMove, cx, cy);
        if (at(1.8f)) mouse(khy::EventType::MouseDown, cx, cy); // held: the wheel opens after the long press and stays
    } else if (m_shot == "dragbox") {
        const float x0 = cx - float(w) * 0.25f, y0 = cy + float(h) * 0.2f;
        if (at(1.5f)) mouse(khy::EventType::MouseMove, x0, y0);
        if (at(1.8f)) mouse(khy::EventType::MouseDown, x0, y0);
        if (at(2.1f)) mouse(khy::EventType::MouseMove, cx + float(w) * 0.1f, cy - float(h) * 0.15f); // dragged, button still held
    } else if (m_shot != "field") {
        khy::log::get(name())->warn("shot hook: unknown name '{}' (field, wheel, dragbox)", m_shot);
        m_shot.clear();
    }
    m_shotClock = m_clock;
}

// ---------------------------------------------------------------- KHY_PLATOON_DEMO

void PlatoonModule::runDemo(float dt) {
    m_demoTimer += dt;
    auto next = [&](const std::string& what) {
        khy::log::get(name())->info("demo: {} ({:.1f} s)", what, m_demoTimer);
        ++m_demoStep;
        m_demoTimer = 0.0f;
    };
    auto allDone = [&](khy::OrderKind k) {
        for (uint32_t u : living(false))
            if (m_board.currentKind(u) == k) return false;
        return true;
    };
    auto nearestEnemy = [&](const glm::vec3& from) {
        uint32_t best = 0;
        float d = 1e9f;
        for (uint32_t e : living(true))
            if (glm::length(soldier(e)->pos - from) < d) {
                d = glm::length(soldier(e)->pos - from);
                best = e;
            }
        return best;
    };
    // The camera follows the squad.
    glm::vec3 centre(0.0f);
    const std::vector<uint32_t> mine = living(false);
    for (uint32_t u : mine) centre += soldier(u)->pos;
    if (!mine.empty()) m_focusGoal += (centre / float(mine.size()) - m_focusGoal) * (1.0f - std::exp(-1.5f * dt));

    switch (m_demoStep) {
    case 0:
        if (m_demoTimer > 1.5f) {
            selectAll();
            const glm::vec3 there(0.0f, 0.0f, 13.0f);
            give(khy::OrderKind::Move, 0, &there);
            next("everyone: go there, in a wedge");
        }
        break;
    case 1:
        if (allDone(khy::OrderKind::Move) || m_demoTimer > 20.0f) {
            float spread = 1e9f;
            for (uint32_t a : mine)
                for (uint32_t b : mine)
                    if (a < b) spread = std::min(spread, glm::length(soldier(a)->pos - soldier(b)->pos));
            next("arrived in formation, closest two " + khy::floatText(double(spread)).substr(0, 4) + " m apart");
            selectAll();
            takeCover();
            next("everyone: take cover");
        }
        break;
    case 2: break;
    case 3: {
        int inCover = 0;
        for (uint32_t u : living(false))
            if (this->inCover(*soldier(u))) ++inCover;
        if (inCover == int(living(false).size()) || m_demoTimer > 9.0f) {
            next(std::to_string(inCover) + " of " + std::to_string(living(false).size()) + " behind cover");
            // Individual order: Alpha 1 alone attacks the nearest enemy.
            m_selection.select(1);
            if (const uint32_t e = nearestEnemy(soldier(1) ? soldier(1)->pos : glm::vec3(0.0f))) give(khy::OrderKind::Attack, e);
        }
        break;
    }
    case 4:
        if (m_demoTimer > 6.0f) {
            // Everyone: focus fire on one enemy.
            selectAll();
            const uint32_t e = nearestEnemy({ 0, 0, 5 });
            m_stepTarget = e;
            if (e) give(khy::OrderKind::FocusFire, e);
            next("Alpha 1 went alone; now everyone: focus fire on " + (e ? soldier(e)->name : std::string("nobody")));
        }
        break;
    case 5:
        if (!m_stepTarget || soldier(m_stepTarget)->dead || m_demoTimer > 40.0f) {
            next(m_stepTarget && soldier(m_stepTarget)->dead ? soldier(m_stepTarget)->name + " down under focus fire" : "FOCUS FIRE TIMED OUT");
        }
        break;
    case 6: {
        // Then one enemy at a time until the field is clear.
        if (living(true).empty() || living(false).empty() || m_demoTimer > 90.0f) {
            next(living(true).empty() ? "area clear" : living(false).empty() ? "the squad was lost" : "ASSAULT TIMED OUT");
            break;
        }
        bool busy = false;
        for (uint32_t u : living(false))
            if (m_board.currentKind(u) == khy::OrderKind::Attack || m_board.currentKind(u) == khy::OrderKind::FocusFire) busy = true;
        if (!busy) {
            selectAll();
            if (const uint32_t e = nearestEnemy(centre / float(std::max<size_t>(1, mine.size())))) give(khy::OrderKind::FocusFire, e);
        }
        break;
    }
    case 7:
        selectAll();
        give(khy::OrderKind::Regroup);
        next("regroup");
        break;
    case 8:
        if (allDone(khy::OrderKind::Regroup) || m_demoTimer > 15.0f) {
            khy::log::get(name())->info("demo: result: {} of 6 soldiers standing, {} of 5 enemies left", living(false).size(), living(true).size());
            next("done");
        }
        break;
    case 9:
        if (m_demoTimer > 2.0f) {
            if (m_demoLoop) {
                // KHY_PLATOON_DEMO_LOOP: everyone back at the start, and the assault again.
                reviveAll();
                khy::log::get(name())->info("demo: again");
                m_demoStep = 0;
                m_demoTimer = 0.0f;
            } else {
                m_app->window().requestClose();
                ++m_demoStep;
            }
        }
        break;
    default: break;
    }
}

} // namespace platoon
