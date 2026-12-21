// The duel: a one-on-one fist fight, best of three rounds, on khy::Combatant's rules
#include "DuelModule.h"
#include "khy/Parse.h"
#include "khy/RuntimeFolder.h"

#include "SparringBot.h"

#include "khy/Application.h"
#include "khy/ui/Page.h"
#include "khy/Level.h"
#include "khy/LimbHits.h"
#include "khy/Log.h"
#include "khy/EditorProps.h"
#include "khy/SphereImpostors.h"
#include "khy/modules/DebugDrawModule.h"
#include "khy/modules/GameShellModule.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/RigidBodyModule.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <typeindex>

namespace duel {

namespace {

constexpr float kRing = 4.2f;        // half the ring's width inside the ropes (m)
constexpr float kStart = 1.7f;       // each corner starts this far from the middle
constexpr float kMinGap = 0.72f;     // fighters' centres never closer than this
constexpr float kWalk = 2.2f, kBlockWalk = 1.0f, kDodgeSpeed = 5.5f;
constexpr float kRagdollTime = 1.3f; // on the ground before the get-up starts
constexpr float kRoundTime = 90.0f;  // then the healthier fighter takes it

float envFloat(const char* name, float fallback) {
    const char* v = std::getenv(name);
    return v && *v ? static_cast<float>(khy::toDouble(v)) : fallback;
}
bool envOn(const char* name) {
    const char* v = std::getenv(name);
    return v && *v == '1';
}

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

// A deterministic 0..1 from two integers: the crowd looks the same every run.
float hash01(int a, int b) {
    uint32_t h = static_cast<uint32_t>(a) * 374761393u + static_cast<uint32_t>(b) * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return static_cast<float>((h ^ (h >> 16)) & 0xFFFFu) / 65535.0f;
}

glm::vec3 vec3Prop(const khy::LevelEntity& e, const char* key, const glm::vec3& fallback) {
    glm::vec3 c = fallback;
    if (const auto it = e.props.find(key); it != e.props.end()) std::sscanf(it->second.c_str(), "%f %f %f", &c.x, &c.y, &c.z);
    return c;
}

float numProp(const khy::LevelEntity& e, const char* key, float fallback) {
    const auto it = e.props.find(key);
    return it == e.props.end() || it->second.empty() ? fallback : std::strtof(it->second.c_str(), nullptr);
}

// A box turned about y round `origin` (local x right, z forward of the entity).
void appendBoxAt(const glm::vec3& origin, float yawDeg, const glm::vec3& local, const glm::vec3& half, const glm::vec3& color,
                 std::vector<khy::Vertex>& v, std::vector<uint32_t>& idx) {
    const float a = glm::radians(yawDeg);
    const glm::vec3 p = origin + glm::vec3(local.x * std::cos(a) + local.z * std::sin(a), local.y, -local.x * std::sin(a) + local.z * std::cos(a));
    const bool turned = std::abs(std::sin(a)) > 0.5f;
    appendBox(p, turned ? glm::vec3(half.z, half.y, half.x) : half, color, v, idx);
}

glm::vec3 flat(glm::vec3 v) {
    v.y = 0.0f;
    const float l = glm::length(v);
    return l > 1e-5f ? v / l : glm::vec3(0.0f, 0.0f, -1.0f);
}

} // namespace

DuelModule::DuelModule() = default;
DuelModule::~DuelModule() = default;

// Everything that lives in other modules goes while they are still there
// (ragdolls in the physics world, the HUD in RmlUi, the meshes on the GPU).
void DuelModule::shutdown() {
    if (m_app) clearWoundMarks();
    for (Fighter& f : m_fighters) {
        if (f.ragdoll && m_ragdolls) m_ragdolls->destroyRagdoll(f.ragdoll);
        f.ragdoll = 0;
        f.brain.reset();
        f.shared.reset();
        f.loco.reset();
    }
    m_hudPage.reset();
    m_arena.reset();
    for (auto& c : m_crowd) c.reset();
    m_block.reset();
    m_animSet.reset();
}

khy::AttackDesc DuelModule::attackNamed(const std::string& n) const {
    // The engine's three presets, and the punches in between (Combat.cpp
    // has the numbers they start from; README.md the table).
    khy::AttackDesc a = khy::AttackDesc::light();
    if (n == "cross") {
        // The rear hand: a little slower than the jab, a little more.
        a.windup = 0.3f;
        a.damage = 12.0f;
        a.poiseDamage = 21.0f;
        a.staminaCost = 13.0f;
        a.reach = 1.05f;
    } else if (n == "hook") {
        // Round the guard's side: slower, hurts, wears the guard down.
        a.windup = 0.34f;
        a.recovery = 0.38f;
        a.damage = 15.0f;
        a.poiseDamage = 26.0f;
        a.staminaCost = 15.0f;
        a.reach = 0.9f;
        a.guardDamage = 24.0f;
        a.knockback = 2.0f;
        a.hitStop = 0.08f;
        a.wallRecoil = true;
    } else if (n == "uppercut") {
        a = khy::AttackDesc::heavy();
        a.hitStop = 0.15f;
    } else if (n == "knee") {
        a = khy::AttackDesc::kick();
        a.hitStop = 0.1f;
    } else if (n == "kick") {
        // A front kick: the longest reach, pushes them back.
        a = khy::AttackDesc::kick();
        a.windup = 0.4f;
        a.recovery = 0.45f;
        a.damage = 9.0f;
        a.reach = 1.45f;
        a.height = 1.0f;
        a.knockback = 3.5f;
        a.staminaCost = 16.0f;
        a.wallRecoil = true;
        a.hitStop = 0.1f;
    }
    // Hit stop: both fighters hold still a moment on a hit (more for the
    // heavier blows), so it reads as landing.
    if (n == "jab") a.hitStop = 0.05f;
    else if (n == "cross") a.hitStop = 0.06f;
    a.name = n;
    // Timed to its clip: active where the limb is out (Body.cpp, khy::strikeTiming).
    // KHY_DUEL_FIXED_TIMING=1: the rules' own windows, to compare.
    static const bool fixedTiming = envOn("KHY_DUEL_FIXED_TIMING");
    if (auto t = m_strikeTiming.find(n); !fixedTiming && t != m_strikeTiming.end())
        a = khy::timeAttack(a, t->second.from, t->second.to, a.windup + a.active + a.recovery);
    // The jab and the cross flow into the next punch: the second half of
    // their recovery can be cut short by another strike.
    if (n == "jab" || n == "cross") {
        const float end = a.windup + a.active + a.recovery;
        a.windows.push_back({ khy::AttackWindowKind::Cancel, end - a.recovery * 0.5f, end });
    }
    return a;
}

void DuelModule::throwStrike(Fighter& f, khy::Combatant& c, float distance, float dt) {
    const Intent& in = f.intent;
    f.sinceLight += dt;
    if (in.light) f.buffered = "light";
    else if (in.heavy) f.buffered = "uppercut";
    else if (in.kick) f.buffered = distance < 1.05f || !m_hasKick ? "knee" : "kick"; // close: the knee; at range: the kick
    if (in.light || in.heavy || in.kick) f.bufferAge = 0.0f;
    if (f.buffered.empty()) return;
    f.bufferAge += dt;
    if (f.bufferAge > 0.35f) {
        f.buffered.clear(); // pressed too early: dropped, not thrown late
        return;
    }
    if (!c.canAttack()) return; // idle, or late in a jab or cross: the next punch of the chain
    std::string name = f.buffered;
    if (name == "light") {
        // Jab, cross, hook: a press soon after the last punch is done (or
        // during it, in its cancel window) is the next in the chain, a
        // pause of more than 0.65 s after it starts again. Counted from the
        // end of the punch, so it holds however long the clip times it.
        static const char* chain[] = { "jab", "cross", "hook" };
        f.combo = f.sinceLight < f.lightLength + 0.65f ? (f.combo + 1) % 3 : 0;
        name = chain[f.combo];
    }
    const khy::AttackDesc attack = attackNamed(name);
    if (c.attack(attack)) {
        ++m_tally[f.corner].thrown[name];
        if (f.buffered == "light") {
            f.sinceLight = 0.0f;
            f.lightLength = attack.windup + attack.active + attack.recovery;
        }
    }
    f.buffered.clear();
}

std::vector<khy::ModuleDependency> DuelModule::dependencies() const {
    return { { std::type_index(typeid(khy::RigidBodyModule)), true, "the ring, the fighters' bodies and knockdown ragdolls (Jolt)" },
             { std::type_index(typeid(khy::InputModule)), true, "the fight controls, rebindable" },
             { std::type_index(typeid(khy::ModelModule)), false, "the fighters' animated bodies" } };
}

void DuelModule::init(khy::Application& app) {
    m_app = &app;
    m_rigid = app.getModule<khy::RigidBodyModule>();
    m_input = app.getModule<khy::InputModule>();
    m_models = app.getModule<khy::ModelModule>();
    m_ragdolls = khy::bestRagdollPhysics(app.findCapability<khy::IRagdollPhysics>());
    m_debugDraw = app.getModule<khy::DebugDrawModule>();
    // Debug views start off: KHY_DUEL_HITBOXES=1 or F3 shows the hitbox capsules.
    m_hitboxView.setVisible(envOn("KHY_DUEL_HITBOXES"));

    m_allBots = envOn("KHY_DUEL_BOTS");
    m_quitAfter = envFloat("KHY_DUEL_QUIT", -1.0f);
    m_seed = static_cast<uint32_t>(envFloat("KHY_DUEL_SEED", 1.0f));
    if (const char* l = std::getenv("KHY_DUEL_LEVEL"); l && *l) m_level = l;
    m_maxMarks = std::max(0, static_cast<int>(envFloat("KHY_DUEL_MARKS", static_cast<float>(m_maxMarks))));

    // Controls. Player 1: WASD, J / K / L (or the mouse buttons) to strike,
    // Shift blocks, Space dodges. Player 2 on the same keyboard: the arrow
    // keys and the number pad. Controllers: X punch, Y uppercut, B knee/kick,
    // RB or LT block, A dodge.
    using IM = khy::InputModule;
    m_input->setPlayers(2);
    for (int p = 0; p < 2; ++p) {
        khy::InputMap& in = m_input->map(p);
        khy::InputModule::defineCharacterActions(in);
        // No voice chat here, so B (push-to-talk) stays free; Q is the ping.
        for (const char* a : { "jump", "sprint", "walk", "crouch", "fire", "aim", "interact", "camera.toggle", "camera.zoom", "look", "look.rate", "voice.talk" })
            in.clearBindings(a);
        in.defineAction({ "duel.light", "Punch: jab, cross, hook (press again for the next)", "Fight", "game" });
        in.defineAction({ "duel.heavy", "Uppercut (slow, knocks down)", "Fight", "game" });
        in.defineAction({ "duel.kick", "Knee up close, kick from further (breaks a guard)", "Fight", "game" });
        in.defineAction({ "duel.block", "Block (just in time: parry)", "Fight", "game" });
        in.defineAction({ "duel.dodge", "Dodge", "Fight", "game" });
        in.defineAction({ "duel.again", "Next round / rematch", "Match", "game" });
        in.defineAction({ "duel.two", "Second player takes the red corner", "Match", "game" });
        in.defineAction({ "panels", "Developer panels", "Game", "game" });
        in.defineAction({ "duel.hitboxes", "Show the hitboxes (F4 pauses, F5 steps a frame)", "Game", "game" });
        if (p == 1) {
            in.clearBindings("move");
            auto dirKey = [&](khy::Key sc, int component, float scale) {
                khy::Binding b = IM::bind("move", IM::key(sc), khy::Trigger::Continuous);
                b.component = component;
                b.scale = scale;
                in.addBinding(b);
            };
            dirKey(khy::Key::Up, 1, 1.0f);
            dirKey(khy::Key::Down, 1, -1.0f);
            dirKey(khy::Key::Right, 0, 1.0f);
            dirKey(khy::Key::Left, 0, -1.0f);
            khy::Binding stick = IM::bind("move", IM::padAxis(khy::PadAxis::LeftX), khy::Trigger::Continuous);
            stick.sourceY = IM::padAxis(khy::PadAxis::LeftY);
            stick.deadzone = 0.15f;
            stick.invert = true;
            in.addBinding(stick);
            in.addBinding(IM::bind("duel.light", IM::key(khy::Key::Keypad1)));
            in.addBinding(IM::bind("duel.heavy", IM::key(khy::Key::Keypad2)));
            in.addBinding(IM::bind("duel.kick", IM::key(khy::Key::Keypad3)));
            in.addBinding(IM::bind("duel.block", IM::key(khy::Key::Keypad0), khy::Trigger::Continuous));
            in.addBinding(IM::bind("duel.dodge", IM::key(khy::Key::KeypadEnter)));
        } else {
            in.addBinding(IM::bind("duel.light", IM::key(khy::Key::J)));
            in.addBinding(IM::bind("duel.light", IM::mouse(khy::MouseButton::Left)));
            in.addBinding(IM::bind("duel.heavy", IM::key(khy::Key::K)));
            in.addBinding(IM::bind("duel.heavy", IM::mouse(khy::MouseButton::Right)));
            in.addBinding(IM::bind("duel.kick", IM::key(khy::Key::L)));
            in.addBinding(IM::bind("duel.block", IM::key(khy::Key::LeftShift), khy::Trigger::Continuous));
            in.addBinding(IM::bind("duel.dodge", IM::key(khy::Key::Space)));
            in.addBinding(IM::bind("duel.again", IM::key(khy::Key::R)));
            in.addBinding(IM::bind("duel.two", IM::key(khy::Key::F2)));
            in.addBinding(IM::bind("panels", IM::key(khy::Key::F1)));
            in.addBinding(IM::bind("duel.hitboxes", IM::key(khy::Key::F3)));
        }
        in.addBinding(IM::bind("duel.light", IM::pad(khy::PadButton::West)));
        in.addBinding(IM::bind("duel.heavy", IM::pad(khy::PadButton::North)));
        in.addBinding(IM::bind("duel.kick", IM::pad(khy::PadButton::East)));
        in.addBinding(IM::bind("duel.block", IM::pad(khy::PadButton::RightShoulder), khy::Trigger::Continuous));
        khy::Binding lt = IM::bind("duel.block", IM::padAxis(khy::PadAxis::LeftTrigger, 1), khy::Trigger::Continuous);
        lt.threshold = 0.3f;
        in.addBinding(lt);
        in.addBinding(IM::bind("duel.dodge", IM::pad(khy::PadButton::South)));
        in.addBinding(IM::bind("duel.again", IM::pad(khy::PadButton::Start)));
    }
    m_input->commitDefaults();
    if (auto* shell = app.getModule<khy::GameShellModule>()) {
        // Start is the rematch between rounds; the second player joins from
        // the pause menu on a controller (Select pauses), or with F2.
        shell->startIsTheGames = [this] { return m_phase == Phase::RoundOver || m_phase == Phase::MatchOver; };
        shell->addPauseItem("Two players", [this] { setTwoPlayers(true); }, [this] { return !m_twoPlayers && !m_allBots; });
        shell->addPauseItem("Back to the bot", [this] { setTwoPlayers(false); }, [this] { return m_twoPlayers; });
    }

    app.camera().farPlane = 120.0f;
    app.camera().fovDegrees = 50.0f;
    loadCharacter();
    {
        // The bots' tactics are data (data/boxer.yml or .json).
        const char* base = khy::runtimeBasePath();
        std::string error;
        if (m_ai.loadSpecies(std::string(base ? base : "") + "data/boxer.yml", &error) == 0)
            khy::log::get(name())->error("data/boxer.yml: {} (the bot will stand still)", error);
    }
    buildArena();
    spawnFighters();
    buildHud();
    setTwoPlayers(false);
    startRound(true);
    khy::log::get(name())->info("{}: {} vs {} ({} bot){}", m_meleeClips ? "UAL 2 melee clips" : "UAL 1 punches only", m_fighters[0].name,
                                m_fighters[1].name, m_level, m_ragdolls ? ", Jolt knockdowns" : ", no ragdoll physics");
}

void DuelModule::buildAmbience(std::vector<khy::Vertex>& v, std::vector<uint32_t>& idx) {
    const char* base = khy::runtimeBasePath();
    const std::filesystem::path file = std::filesystem::path(base ? base : "") / "levels" / "gym.level.json";
    khy::Level gym;
    std::error_code ec;
    std::string error;
    if (std::filesystem::exists(file, ec) && !gym.load(file.string(), &error)) khy::log::get(name())->warn("gym level {}: {}", file.generic_string(), error);
    m_lamps.clear();
    std::vector<khy::Vertex> cv[4];
    std::vector<uint32_t> ci[4];
    for (const khy::LevelEntity& e : gym.entities) {
        if (e.classname == "spectators") {
            const int count = static_cast<int>(numProp(e, "count", 12.0f)), rows = static_cast<int>(numProp(e, "rows", 2.0f)), seed = static_cast<int>(numProp(e, "seed", 0.0f));
            const float spacing = numProp(e, "spacing", 1.3f), rise = numProp(e, "row_rise", 0.4f);
            for (int r = 0; r < rows; ++r) {
                // A bench for each row, and the people on it (they stand: it is a gym).
                const float top = -0.5f + rise * static_cast<float>(r + 1); // the riser's top: the gym floor is at -0.5
                appendBoxAt(e.position, e.yaw, { 0.0f, (top - 0.5f) * 0.5f, 0.9f * static_cast<float>(r) },
                            { spacing * static_cast<float>(count) * 0.5f, (top + 0.5f) * 0.5f, 0.45f }, { 0.3f, 0.22f, 0.15f }, v, idx);
                for (int i = 0; i < count; ++i) {
                    const int key = seed * 1000 + r * 100 + i;
                    if (hash01(key, 1) < 0.12f) continue; // an empty place
                    const float x = (static_cast<float>(i) - static_cast<float>(count - 1) * 0.5f) * spacing + (hash01(key, 2) - 0.5f) * 0.3f;
                    const float y = -0.5f + rise * static_cast<float>(r + 1);
                    const float z = 0.9f * static_cast<float>(r) + 0.05f;
                    const float tall = 0.9f + 0.2f * hash01(key, 3);
                    const glm::vec3 shirt = glm::vec3(0.25f + 0.65f * hash01(key, 4), 0.2f + 0.6f * hash01(key, 5), 0.2f + 0.6f * hash01(key, 6));
                    const glm::vec3 skin = glm::mix(glm::vec3(0.95f, 0.78f, 0.62f), glm::vec3(0.45f, 0.3f, 0.2f), hash01(key, 7));
                    auto& vv = cv[(i + r) % 4];
                    auto& ii = ci[(i + r) % 4];
                    appendBoxAt({ e.position.x, y + e.position.y, e.position.z }, e.yaw, { x, 0.45f * tall, z }, { 0.2f, 0.45f * tall, 0.13f }, { 0.12f, 0.13f, 0.2f }, vv, ii);
                    appendBoxAt({ e.position.x, y + e.position.y, e.position.z }, e.yaw, { x, 1.1f * tall, z }, { 0.24f, 0.3f * tall, 0.14f }, shirt, vv, ii);
                    appendBoxAt({ e.position.x, y + e.position.y, e.position.z }, e.yaw, { x, 1.55f * tall, z }, { 0.13f, 0.14f, 0.13f }, skin, vv, ii);
                    if (hash01(key, 8) < 0.5f) { // arms up, cheering
                        appendBoxAt({ e.position.x, y + e.position.y, e.position.z }, e.yaw, { x - 0.3f, 1.55f * tall, z }, { 0.06f, 0.3f, 0.06f }, skin, vv, ii);
                        appendBoxAt({ e.position.x, y + e.position.y, e.position.z }, e.yaw, { x + 0.3f, 1.5f * tall, z }, { 0.06f, 0.3f, 0.06f }, skin, vv, ii);
                    }
                }
            }
        } else if (e.classname == "ring_lamp") {
            // The fixture you can see; its light is set every frame (updateAmbience).
            appendBox(e.position + glm::vec3(0.0f, 0.5f, 0.0f), { 0.03f, 1.0f, 0.03f }, { 0.2f, 0.2f, 0.2f }, v, idx);
            appendBox(e.position, { 0.45f, 0.12f, 0.45f }, { 0.15f, 0.15f, 0.17f }, v, idx);
            appendBox(e.position - glm::vec3(0.0f, 0.13f, 0.0f), { 0.36f, 0.03f, 0.36f }, { 1.0f, 0.92f, 0.75f }, v, idx);
            khy::Light l;
            l.enabled = true;
            l.isDirectional = false;
            l.position = e.position - glm::vec3(0.0f, 0.5f, 0.0f);
            l.color = vec3Prop(e, "color", { 1.0f, 0.85f, 0.6f });
            l.intensity = numProp(e, "intensity", 6.0f);
            l.range = numProp(e, "range", 16.0f);
            m_lamps.push_back(l);
        } else if (e.classname == "banner") {
            glm::vec2 size(9.0f, 2.2f);
            if (const auto it = e.props.find("size"); it != e.props.end()) std::sscanf(it->second.c_str(), "%f %f", &size.x, &size.y);
            appendBoxAt(e.position, e.yaw, { 0.0f, 0.0f, 0.0f }, { size.x * 0.5f, size.y * 0.5f, 0.03f }, vec3Prop(e, "color", { 0.75f, 0.12f, 0.1f }), v, idx);
            appendBoxAt(e.position, e.yaw, { 0.0f, 0.0f, 0.04f }, { size.x * 0.4f, size.y * 0.12f, 0.01f }, vec3Prop(e, "text_bar", { 0.95f, 0.85f, 0.3f }), v, idx);
            appendBoxAt(e.position, e.yaw, { 0.0f, size.y * 0.25f, 0.04f }, { size.x * 0.4f, size.y * 0.04f, 0.01f }, vec3Prop(e, "text_bar", { 0.95f, 0.85f, 0.3f }), v, idx);
        } else if (e.classname == "stool") {
            const glm::vec3 c = vec3Prop(e, "color", { 0.9f, 0.9f, 0.9f });
            appendBox(e.position + glm::vec3(0.0f, -0.1f, 0.0f), { 0.25f, 0.35f, 0.25f }, { 0.25f, 0.2f, 0.18f }, v, idx);
            appendBox(e.position + glm::vec3(0.0f, 0.27f, 0.0f), { 0.3f, 0.04f, 0.3f }, c, v, idx);
        }
    }
    for (int g = 0; g < 4; ++g) {
        if (cv[g].empty()) continue;
        m_crowd[g] = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
        m_crowd[g]->upload(cv[g], ci[g]);
    }
}

void DuelModule::updateAmbience() {
    // The ring lamps are point lights (slots 4 and up; the mood owns the sun).
    for (size_t i = 0; i < m_lamps.size() && 4 + i < m_app->lighting().lights.size(); ++i) m_app->lighting().lights[4 + i] = m_lamps[i];
}

void DuelModule::buildArena() {
    khy::RigidWorld& w = m_rigid->world();
    std::vector<khy::Vertex> v;
    std::vector<uint32_t> idx;
    auto solid = [&](const glm::vec3& c, const glm::vec3& h) {
        khy::RigidWorld::BodyDesc d;
        d.motion = khy::RigidWorld::Motion::Static;
        d.position = c;
        d.halfExtents = h;
        return w.add(d);
    };
    // The gym floor, the raised ring (its canvas at y = 0) and its apron.
    appendBox({ 0.0f, -0.75f, 0.0f }, { 30.0f, 0.25f, 30.0f }, { 0.28f, 0.24f, 0.21f }, v, idx);
    solid({ 0.0f, -0.75f, 0.0f }, { 30.0f, 0.25f, 30.0f });
    // (Faces never share a plane: the apron's top sits under the canvas.)
    appendBox({ 0.0f, -0.29f, 0.0f }, { kRing + 0.6f, 0.23f, kRing + 0.6f }, { 0.12f, 0.16f, 0.3f }, v, idx);
    appendBox({ 0.0f, -0.03f, 0.0f }, { kRing + 0.5f, 0.03f, kRing + 0.5f }, { 0.78f, 0.78f, 0.74f }, v, idx);
    solid({ 0.0f, -0.25f, 0.0f }, { kRing + 0.6f, 0.25f, kRing + 0.6f });
    // The ring's centre logo: two squares.
    appendBox({ 0.0f, 0.003f, 0.0f }, { 0.9f, 0.003f, 0.9f }, { 0.2f, 0.35f, 0.75f }, v, idx);
    appendBox({ 0.0f, 0.009f, 0.0f }, { 0.6f, 0.003f, 0.6f }, { 0.75f, 0.25f, 0.2f }, v, idx);
    // Posts in the corners (blue, red, and two neutral white), three ropes.
    const glm::vec3 postColor[4] = { { 0.2f, 0.4f, 0.95f }, { 0.9f, 0.9f, 0.9f }, { 0.9f, 0.2f, 0.15f }, { 0.9f, 0.9f, 0.9f } };
    const glm::vec2 corners[4] = { { kRing, kRing }, { kRing, -kRing }, { -kRing, -kRing }, { -kRing, kRing } };
    for (int i = 0; i < 4; ++i) {
        const glm::vec3 p(corners[i].x + (corners[i].x > 0 ? 0.25f : -0.25f), 0.7f, corners[i].y + (corners[i].y > 0 ? 0.25f : -0.25f));
        appendBox(p, { 0.08f, 0.7f, 0.08f }, postColor[i], v, idx);
    }
    for (float y : { 0.45f, 0.8f, 1.15f }) {
        const float e = kRing + 0.25f;
        appendBox({ 0.0f, y, e }, { e, 0.02f, 0.02f }, { 0.85f, 0.15f, 0.15f }, v, idx);
        appendBox({ 0.0f, y, -e }, { e, 0.02f, 0.02f }, { 0.85f, 0.15f, 0.15f }, v, idx);
        appendBox({ e, y, 0.0f }, { 0.02f, 0.02f, e }, { 0.85f, 0.85f, 0.85f }, v, idx);
        appendBox({ -e, y, 0.0f }, { 0.02f, 0.02f, e }, { 0.85f, 0.85f, 0.85f }, v, idx);
    }
    // The ropes stop fighters and ragdolls alike.
    const float e = kRing + 0.3f;
    m_ropes = { solid({ 0.0f, 0.8f, e }, { e, 0.8f, 0.05f }), solid({ 0.0f, 0.8f, -e }, { e, 0.8f, 0.05f }),
                solid({ e, 0.8f, 0.0f }, { 0.05f, 0.8f, e }), solid({ -e, 0.8f, 0.0f }, { 0.05f, 0.8f, e }) };
    // A kick or a hook thrown into the ropes bounces off them (not off the
    // canvas: a foot starts on it).
    m_combat.setWorldCheck([this](const khy::Capsule& from, const khy::Capsule& to) {
        khy::CombatWorld::WallTouch t;
        const khy::RigidWorld::ShapeHit h = m_rigid->world().sweepCapsule(
            from.a, from.b, to.a, to.b, to.radius, khy::sweepSteps(from, to, 0.05f),
            [this](khy::RigidWorld::BodyId b, khy::RigidWorld::Motion) { return std::find(m_ropes.begin(), m_ropes.end(), b) != m_ropes.end(); });
        t.hit = h.hit;
        t.when = h.when;
        t.point = h.point;
        t.normal = h.normal;
        return t;
    });
    // Around the ring: the back wall; the crowd stands in the gym level (levels/gym.level.json).
    appendBox({ 0.0f, 3.0f, -12.0f }, { 14.0f, 3.5f, 0.2f }, { 0.36f, 0.33f, 0.3f }, v, idx);
    // The crowd, the lamps, the banners and the corner stools come from levels/gym.level.json (the editor's Level panel;
    // G250). Classes: spectators, ring_lamp, banner, stool.
    buildAmbience(v, idx);
    m_arena = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
    m_arena->upload(v, idx);

    // Without the mannequin: a block per fighter.
    std::vector<khy::Vertex> bv;
    std::vector<uint32_t> bi;
    appendBox({ 0.0f, 0.9f, 0.0f }, { 0.28f, 0.9f, 0.2f }, { 0.85f, 0.85f, 0.9f }, bv, bi);
    appendBox({ 0.0f, 1.55f, -0.2f }, { 0.2f, 0.08f, 0.03f }, { 0.1f, 0.1f, 0.15f }, bv, bi);
    m_block = std::make_unique<khy::DynamicMeshRenderer>(*m_app);
    m_block->upload(bv, bi);
}

void DuelModule::spawnFighters() {
    khy::RigidWorld& w = m_rigid->world();
    for (int i = 0; i < 2; ++i) {
        Fighter& f = m_fighters[i];
        f.corner = i;
        f.player = i;
        f.bot = i == 1 || m_allBots;
        f.tint = i == 0 ? glm::vec3(0.35f, 0.6f, 1.25f) : glm::vec3(1.25f, 0.4f, 0.32f);
        f.name = i == 0 ? (m_allBots ? "Blue (bot)" : "You") : "Red";
        f.id = m_combat.add(i, khy::CombatStats::fighter());
        khy::RigidWorld::CharacterDesc cd;
        cd.radius = 0.3f;
        cd.height = 1.8f;
        f.body = w.addCharacter(cd);
        if (f.bot) f.brain = std::make_unique<SparringBot>(m_seed * 7919u + static_cast<uint32_t>(i), SparringBot::skillFor(m_level));
        setupBody(f);
    }
}

void DuelModule::setTwoPlayers(bool on) {
    const bool changed = (on && !m_allBots) != m_twoPlayers;
    m_twoPlayers = on && !m_allBots;
    if (changed) {
        Fighter& red = m_fighters[1];
        red.bot = !m_twoPlayers;
        red.name = m_twoPlayers ? "Player 2" : "Red";
        if (red.bot && !red.brain) red.brain = std::make_unique<SparringBot>(m_seed * 7919u + 1u, SparringBot::skillFor(m_level));
        if (!red.bot) red.brain.reset();
        syncAi();
    }
    // Devices: the keyboard serves both (different keys); with two
    // controllers each player has one, with one it's player 2's.
    std::vector<uint32_t> pads, rest;
    for (const auto& d : m_input->devices().devices()) {
        if (!d.connected) continue;
        if (d.kind == khy::InputDevices::Kind::Gamepad) pads.push_back(d.ref);
        else rest.push_back(d.ref);
    }
    if (!m_twoPlayers) {
        m_input->assignDevices(0, {});
        m_input->assignDevices(1, {});
        return;
    }
    std::vector<uint32_t> one = rest, two = rest;
    if (pads.size() >= 2) {
        one.push_back(pads[0]);
        two.push_back(pads[1]);
    } else if (pads.size() == 1) {
        two.push_back(pads[0]);
    }
    m_input->assignDevices(0, one);
    m_input->assignDevices(1, two);
}

void DuelModule::syncAi() {
    // Agents for the bots, actors (seen, not steered) for players.
    // Re-added each round, so nothing is remembered across rounds.
    const SparringBot::Skill skill = SparringBot::skillFor(m_level);
    for (int i = 0; i < 2; ++i) {
        const Fighter& f = m_fighters[i];
        const khy::ai::AgentId id = khy::ai::AgentId(i + 1);
        m_ai.remove(id);
        const glm::vec3 at = m_rigid->world().characterPosition(f.body);
        const bool ok = f.bot ? m_ai.addAgent(id, "boxer", at, i == 0 ? 180.0f : 0.0f) : m_ai.addActor(id, "boxer", at);
        if (!ok) continue;
        m_ai.setTeam(id, uint32_t(i + 1));
        if (f.bot) m_ai.setMood(id, { 0.9f, 0.0f, skill.aggression, 0.0f });
    }
}

void DuelModule::thinkAi(float dt) {
    khy::RigidWorld& w = m_rigid->world();
    for (int i = 0; i < 2; ++i) {
        Fighter& f = m_fighters[i];
        const khy::ai::AgentId id = khy::ai::AgentId(i + 1);
        const float yaw = glm::degrees(std::atan2(f.facing.x, f.facing.z));
        m_ai.setTransform(id, w.characterPosition(f.body), w.characterVelocity(f.body), yaw);
        if (f.bot && f.brain) f.brain->sense(m_ai, id, m_combat.get(f.id), m_combat.get(m_fighters[1 - i].id), dt);
    }
    m_ai.update(dt);
    for (const khy::ai::AiEvent& e : m_ai.takeEvents()) {
        if (e.kind != khy::ai::AiEvent::Kind::Attack || e.who < 1 || e.who > 2) continue;
        Fighter& f = m_fighters[e.who - 1];
        if (f.bot && f.brain) f.brain->strike();
    }
}

void DuelModule::startRound(bool newMatch) {
    if (newMatch) {
        m_round = 1;
        for (Fighter& f : m_fighters) f.wins = 0;
        for (Tally& t : m_tally) t = Tally{};
        clearWoundMarks();
        m_skinLanded = m_skinMissed = 0;
    }
    khy::RigidWorld& w = m_rigid->world();
    for (int i = 0; i < 2; ++i) {
        Fighter& f = m_fighters[i];
        if (f.ragdoll && m_ragdolls) m_ragdolls->destroyRagdoll(f.ragdoll);
        f.ragdoll = 0;
        f.getUpAge = -1.0f;
        f.getUpFrom.clear();
        if (f.model) m_models->setBoneWorldOverride(f.model, {});
        m_combat.get(f.id).reset();
        m_combat.get(f.id).clearStrikeVolumes(); // moved back to the corners: no sweep across the ring
        const float z = i == 0 ? kStart : -kStart;
        w.teleportCharacter(f.body, glm::vec3(0.0f, 0.02f, z));
        w.setCharacterVelocity(f.body, glm::vec3(0.0f));
        f.facing = glm::vec3(0.0f, 0.0f, i == 0 ? -1.0f : 1.0f);
        f.push = glm::vec3(0.0f);
        f.lastState = -1;
        f.intent = Intent{};
        if (f.shared) f.shared->endStrike(0.0f);
        f.gotUp = f.won = false;
    }
    m_phase = Phase::Intro;
    m_phaseTime = 0.0f;
    m_roundWinner.clear();
    syncAi();
}

void DuelModule::onInput(const khy::InputEvent& event) {
    // With the hitbox view up: F4 pauses (updates stop, so this comes as an
    // event), F5 steps one frame while paused.
    if (!m_hitboxView.visible() || event.type != khy::EventType::KeyDown || event.repeat) return;
    if (event.key == khy::Key::F4) m_app->setPaused(!m_app->isPaused());
    else if (event.key == khy::Key::F5) m_app->stepOneFrame();
}

DuelModule::Intent DuelModule::readPlayer(Fighter& f) {
    khy::InputMap& in = m_input->map(f.player);
    Intent it;
    // The stick is in screen space: turn it into the fighter's own frame
    // (x = to its right, y = toward the opponent).
    const khy::Camera& cam = m_app->camera();
    const glm::vec3 camFwd = flat(cam.target - cam.position);
    const glm::vec3 camRight = glm::normalize(glm::cross(camFwd, glm::vec3(0, 1, 0)));
    const glm::vec2 m = in.axis2("move");
    const glm::vec3 world = camRight * m.x + camFwd * m.y;
    const glm::vec3 right = glm::normalize(glm::cross(f.facing, glm::vec3(0, 1, 0)));
    it.move = glm::vec2(glm::dot(world, right), glm::dot(world, f.facing));
    it.light = in.pressed("duel.light");
    it.heavy = in.pressed("duel.heavy");
    it.kick = in.pressed("duel.kick");
    it.dodge = in.pressed("duel.dodge");
    it.block = in.held("duel.block");
    return it;
}

void DuelModule::updateFighter(Fighter& f, Fighter& other, float dt) {
    khy::RigidWorld& w = m_rigid->world();
    khy::Combatant& c = m_combat.get(f.id);
    const khy::Combatant& oc = m_combat.get(other.id);
    const glm::vec3 feet = w.characterPosition(f.body);
    const glm::vec3 otherFeet = w.characterPosition(other.body);
    const float distance = glm::length(glm::vec2(otherFeet.x - feet.x, otherFeet.z - feet.z));

    Intent in;
    if (m_phase == Phase::Fight) in = f.bot ? f.brain->think(m_ai, khy::ai::AgentId(f.corner + 1), c, oc, f.facing, distance, dt) : readPlayer(f);
    f.intent = in;

    using S = khy::Combatant::State;
    // Always square up to the opponent (lock-on), but not mid-swing: a
    // committed punch goes where it was aimed.
    const bool committed = c.state() == S::Active || c.state() == S::Recovery;
    if (c.state() != S::Knockdown && c.state() != S::Dead && !committed) {
        const glm::vec3 want = flat(otherFeet - feet);
        const float k = 1.0f - std::exp(-(c.state() == S::Windup ? 6.0f : 14.0f) * dt);
        f.facing = flat(f.facing + (want - f.facing) * k);
    }
    c.place(feet, f.facing);

    throwStrike(f, c, distance, dt);
    if (in.dodge && c.dodge()) f.dodgeSide = std::abs(in.move.x) > 0.3f ? (in.move.x > 0.0f ? 1.0f : -1.0f) : 0.0f;
    c.setBlocking(in.block);

    // Footwork.
    const glm::vec3 right = glm::normalize(glm::cross(f.facing, glm::vec3(0, 1, 0)));
    glm::vec3 wish = right * in.move.x + f.facing * in.move.y;
    if (glm::length(wish) > 1.0f) wish = glm::normalize(wish);
    glm::vec3 vel(0.0f);
    if (c.held()) {
        // Hit stop: nobody moves until it's over.
        w.setCharacterInput(f.body, khy::RigidWorld::CharacterInput{});
        return;
    }
    switch (c.state()) {
    case S::Idle: vel = wish * (c.blocking() ? kBlockWalk : kWalk); break;
    case S::Windup: vel = f.facing * 0.5f + wish * 0.4f; break;  // stepping into it
    case S::Active: vel = f.facing * 1.2f; break;
    case S::Recovery: vel = wish * 0.4f; break;
    case S::Dodging: {
        // Away from the opponent, or to the side the stick says.
        glm::vec3 d = glm::length(wish) > 0.2f ? wish : -f.facing;
        if (glm::dot(d, f.facing) > 0.3f) d = right * (in.move.x >= 0.0f ? 1.0f : -1.0f); // no dodging forward
        vel = glm::normalize(d) * kDodgeSpeed * (1.0f - c.stateTime() / std::max(0.01f, c.stateLength()) * 0.6f);
        break;
    }
    default: break; // stunned, down: only the knockback moves them
    }
    vel += f.push;
    f.push *= std::exp(-7.0f * dt);
    // Never through each other: take out any closing speed at the minimum gap.
    const glm::vec3 toOther = flat(otherFeet - feet);
    const float closing = glm::dot(vel, toOther);
    if (distance < kMinGap && closing > 0.0f && oc.state() != S::Knockdown && oc.state() != S::Dead) vel -= toOther * closing;
    if (distance < kMinGap * 0.9f) vel -= toOther * (kMinGap - distance) * 6.0f;

    const bool down = f.ragdoll != 0;
    if (!down) {
        khy::RigidWorld::CharacterInput ci;
        ci.move = vel;
        w.setCharacterInput(f.body, ci);
    } else {
        w.setCharacterInput(f.body, khy::RigidWorld::CharacterInput{});
    }

    // On the ground: the ragdoll lies, then the fighter gets up (a knockout stays).
    if (down) {
        f.downTime += dt;
        if (c.alive() && f.downTime >= kRagdollTime) getUp(f);
    }
}

void DuelModule::onHit(const khy::HitEvent& e) {
    // A blow you feel: the camera jolts with the hit stop's length.
    m_shake = std::max(m_shake, e.hitStop * 0.6f);
    Fighter& target = fighter(e.target);
    Fighter& attacker = fighter(e.attacker);
    if (e.onSkin && e.piece >= 0 && static_cast<size_t>(e.piece) < m_skinPieces.size()) {
        const int bone = m_skinPieces[static_cast<size_t>(e.piece)].bone;
        const std::string boneName = bone >= 0 && static_cast<size_t>(bone) < m_rigData.bones.size() ? m_rigData.bones[static_cast<size_t>(bone)].name : "?";
        khy::log::get(name())->info("skin hit: {}'s {} on {}'s {} (piece {}, {}) at {:.3f} {:.3f} {:.3f}", attacker.name, e.attack, target.name, boneName,
                                    e.piece, khy::toString(e.zone), e.point.x, e.point.y, e.point.z);
        if (e.outcome != khy::HitOutcome::Parried) addWoundMark(e);
    }
    Tally& t = m_tally[attacker.corner];
    target.lastHit = e.attack;
    if (e.outcome == khy::HitOutcome::Hit || e.outcome == khy::HitOutcome::Knockdown || e.outcome == khy::HitOutcome::Killed) {
        ++t.zones[khy::toString(e.zone)];
        if (attacker.bot && attacker.brain) attacker.brain->landed(e.zone);
    }
    using O = khy::HitOutcome;
    switch (e.outcome) {
    case O::Hit: ++t.hits; target.push += e.push; break;
    case O::Blocked: ++m_tally[target.corner].blocks; target.push += e.push; break;
    case O::GuardBroke: ++t.guardBreaks; target.push += e.push; break;
    case O::Parried: ++m_tally[target.corner].parries; attacker.push -= attacker.facing * 1.5f; break;
    case O::Knockdown:
        ++t.hits;
        ++t.knockdowns;
        knockDown(target, e.push * 1.6f + glm::vec3(0.0f, 1.0f, 0.0f));
        break;
    case O::Killed:
        ++t.hits;
        knockDown(target, e.push * 2.0f + glm::vec3(0.0f, 1.5f, 0.0f));
        if (m_phase == Phase::Fight) {
            ++attacker.wins;
            m_roundWinner = attacker.name;
            m_roundOnTime = false;
            m_phase = attacker.wins >= 2 ? Phase::MatchOver : Phase::RoundOver;
            m_phaseTime = 0.0f;
            khy::log::get(name())->info("round {}: {} knocked out {} ({} - {})", m_round, attacker.name, target.name, m_fighters[0].wins,
                                        m_fighters[1].wins);
        }
        break;
    }
}

void DuelModule::knockDown(Fighter& f, const glm::vec3& push) {
    f.downTime = 0.0f;
    f.push = glm::vec3(0.0f);
    if (!m_ragdolls || !f.model || f.ragdoll) return;
    const khy::ModelData* d = m_models->model(m_charModel);
    const glm::mat4 instance = m_models->transform(f.model);
    std::vector<glm::mat4> world = m_models->boneWorld(f.model);
    for (glm::mat4& b : world) b = instance * b;
    std::string missing;
    f.ragdollDesc = khy::buildHumanoidRagdoll(m_rigData, world, 75.0f, &missing);
    if (f.ragdollDesc.bodies.empty() || !d) {
        khy::log::get(name())->warn("no knockdown ragdoll: the skeleton has no '{}' bone", missing);
        return;
    }
    f.binding = khy::bindSkeletonToRagdoll(m_rigData, world, f.ragdollDesc);
    f.ragdoll = m_ragdolls->createRagdoll(f.ragdollDesc, push * 0.3f);
    if (!f.ragdoll) return;
    // The head and chest take the blow; the legs go out from under.
    for (const char* b : { "torso", "head" }) m_ragdolls->pushRagdollBody(f.ragdoll, f.ragdollDesc.findBody(b), push);
    m_ragdolls->pushRagdollBody(f.ragdoll, f.ragdollDesc.findBody("pelvis"), push * 0.3f);
    f.getUpAge = -1.0f;
}

void DuelModule::getUp(Fighter& f) {
    if (!f.ragdoll) return;
    std::vector<glm::mat4> bodies;
    const int pelvis = f.ragdollDesc.findBody("pelvis");
    khy::RigidWorld& w = m_rigid->world();
    if (pelvis >= 0 && m_ragdolls->ragdollBodyTransforms(f.ragdoll, bodies)) {
        // Up where the body lies, inside the ropes.
        glm::vec3 p(bodies[static_cast<size_t>(pelvis)][3]);
        p.x = std::clamp(p.x, -kRing + 0.5f, kRing - 0.5f);
        p.z = std::clamp(p.z, -kRing + 0.5f, kRing - 0.5f);
        w.teleportCharacter(f.body, glm::vec3(p.x, 0.02f, p.z));
        m_combat.get(f.id).clearStrikeVolumes();
        const float yaw = m_modelYaw - glm::degrees(std::atan2(f.facing.x, -f.facing.z));
        const glm::mat4 xf = glm::rotate(glm::translate(glm::mat4(1.0f), glm::vec3(p.x, 0.0f, p.z)), glm::radians(yaw), glm::vec3(0, 1, 0));
        m_models->setTransform(f.model, xf);
        f.getUpFrom = khy::poseFromRagdoll(m_rigData, f.binding, bodies, glm::inverse(xf));
        f.getUpAge = 0.0f;
    }
    m_ragdolls->destroyRagdoll(f.ragdoll);
    f.ragdoll = 0;
    f.gotUp = play(f, { "LayToIdle", "KipUp", "Crouch_Idle_Loop" }, 0.9f, true, 0.0f);
}

void DuelModule::updateCamera(float dt) {
    // A fighting-game camera: side on to the line between the fighters,
    // far enough back to keep both in frame.
    khy::RigidWorld& w = m_rigid->world();
    const glm::vec3 a = w.characterPosition(m_fighters[0].body), b = w.characterPosition(m_fighters[1].body);
    const glm::vec3 mid = (a + b) * 0.5f + glm::vec3(0.0f, 1.05f, 0.0f);
    const glm::vec3 axis = flat(b - a);
    glm::vec3 side = glm::normalize(glm::cross(axis, glm::vec3(0, 1, 0))) * m_camSide;
    // Stay on whichever side the camera already is (no flip when they cross).
    if (m_camInit && glm::dot(side, flat(m_app->camera().position - m_camMid)) < 0.0f) {
        m_camSide = -m_camSide;
        side = -side;
    }
    const float sep = glm::length(glm::vec2(b.x - a.x, b.z - a.z));
    const float dist = std::max(4.2f, sep * 1.25f + 2.6f);
    const float k = m_camInit ? 1.0f - std::exp(-4.0f * dt) : 1.0f;
    m_camMid += (mid - m_camMid) * k;
    m_camDist += (dist - m_camDist) * k;
    khy::Camera& cam = m_app->camera();
    glm::vec3 wantPos = m_camMid + side * m_camDist + glm::vec3(0.0f, 0.75f, 0.0f);
    // Never outside the ropes (the fighters near them): kept inside the
    // ring, and what that takes off the distance goes into height, so the
    // camera looks down at both over less floor instead of through the ropes.
    const float inside = kRing - 0.15f;
    const glm::vec2 flatPos(wantPos.x, wantPos.z);
    const glm::vec2 clamped = glm::clamp(flatPos, glm::vec2(-inside), glm::vec2(inside));
    const float lost = glm::length(flatPos - clamped);
    if (lost > 0.0f) {
        wantPos.x = clamped.x;
        wantPos.z = clamped.y;
        wantPos.y += lost * 0.8f;
    }
    cam.position = m_camInit ? cam.position + (wantPos - cam.position) * k : wantPos;
    cam.target = m_camMid;
    if (m_shake > 0.0f) {
        // A short jolt that dies away: no randomness, so replays match.
        m_shakeTime += dt;
        const glm::vec3 jolt = glm::vec3(std::sin(m_shakeTime * 71.0f), std::sin(m_shakeTime * 53.0f + 1.3f), 0.0f) * m_shake;
        cam.position += jolt;
        cam.target += jolt * 0.5f;
        m_shake = std::max(0.0f, m_shake - dt * 0.4f);
    }
    m_camInit = true;
}

void DuelModule::update(const khy::UpdateContext& ctx) {
    const float dt = ctx.dt;
    khy::InputMap& p1 = m_input->map(0);
    if (p1.pressed("panels")) m_app->setPanelsVisible(!m_app->panelsVisible());
    if (p1.pressed("duel.hitboxes")) m_hitboxView.toggle();
    if (p1.pressed("duel.two") || m_input->map(1).pressed("duel.two")) setTwoPlayers(!m_twoPlayers);
    if (m_twoPlayers) setTwoPlayers(true); // controllers come and go

    m_phaseTime += dt;
    switch (m_phase) {
    case Phase::Intro:
        if (m_phaseTime > 2.0f) {
            m_phase = Phase::Fight;
            m_phaseTime = 0.0f;
        }
        break;
    case Phase::Fight:
        // KHY_DUEL_KO=1 (a proof run): the blue corner knocks the red one out a second into the round, for the K.O. banner.
        if (static const bool proofKo = envOn("KHY_DUEL_KO"); proofKo && m_phaseTime > 1.0f) {
            ++m_fighters[0].wins;
            m_roundWinner = m_fighters[0].name;
            m_roundOnTime = false;
            m_phase = Phase::RoundOver;
            m_phaseTime = 0.0f;
            break;
        }
        if (m_phaseTime > kRoundTime) {
            // Time: the healthier fighter takes the round.
            const float h0 = m_combat.get(m_fighters[0].id).health(), h1 = m_combat.get(m_fighters[1].id).health();
            Fighter& winner = h0 >= h1 ? m_fighters[0] : m_fighters[1];
            ++winner.wins;
            m_roundWinner = winner.name;
            m_roundOnTime = true;
            m_phase = winner.wins >= 2 ? Phase::MatchOver : Phase::RoundOver;
            m_phaseTime = 0.0f;
        }
        break;
    case Phase::RoundOver:
        if (m_phaseTime > 3.5f || (m_phaseTime > 1.0f && (p1.pressed("duel.again") || m_input->map(1).pressed("duel.again")))) {
            ++m_round;
            startRound(false);
        }
        break;
    case Phase::MatchOver:
        if (p1.pressed("duel.again") || m_input->map(1).pressed("duel.again") || (m_allBots && m_phaseTime > 4.0f)) startRound(true);
        break;
    }

    if (m_phase == Phase::Fight) thinkAi(dt);
    updateFighter(m_fighters[0], m_fighters[1], dt);
    updateFighter(m_fighters[1], m_fighters[0], dt);
    const std::vector<khy::HitEvent>& hits = m_combat.step(dt);
    m_skinLanded += m_combat.skinLandedLastStep();
    m_skinMissed += m_combat.skinMissedLastStep();
    for (const khy::HitEvent& e : hits) onHit(e);
    for (const khy::CombatWorld::Recoil& r : m_combat.recoilsLastStep()) {
        // Into the ropes: the swing bounces back, a small jolt.
        Fighter& f = fighter(r.attacker);
        ++m_tally[f.corner].recoils;
        m_shake = std::max(m_shake, 0.03f);
        khy::log::get(name())->info("{}'s {} bounced off the ropes", f.name, r.attack);
    }
    m_hitboxView.update(dt, hits);
    for (int i = 0; i < 2; ++i) {
        animateBody(m_fighters[i], m_fighters[1 - i], dt);
        updateHitboxes(m_fighters[i]); // used by the next step: swept from here to there
    }
    placeWoundMarks(); // on this frame's pose
    if (m_debugDraw && m_hitboxView.visible()) m_hitboxView.draw(*m_debugDraw, m_combat);
    updateCamera(dt);
    updateHud();
    updateAmbience();

    m_clock += dt;
    if (m_quitAfter > 0.0f) {
        if (m_clock >= m_reportAt) {
            m_reportAt += 10.0f;
            for (int i = 0; i < 2; ++i) {
                const khy::Combatant& c = m_combat.get(m_fighters[i].id);
                const Tally& t = m_tally[i];
                khy::log::get(name())->info("t {:.0f} s: {} health {:.0f} stamina {:.0f} wins {}; landed {}, blocked {}, parried {}, guard breaks {}, "
                                            "knockdowns {}, into the ropes {}{}{}",
                                            m_clock, m_fighters[i].name, c.health(), c.stamina(), m_fighters[i].wins, t.hits, t.blocks, t.parries,
                                            t.guardBreaks, t.knockdowns, t.recoils, m_fighters[i].brain ? "; tactic " : "",
                                            m_fighters[i].brain ? m_fighters[i].brain->tactic() : std::string());
                if (i == 0)
                    khy::log::get(name())->info("  skin hits: {} on the skin, {} hurt-box touches missed it (in the air beside the body), {} wound marks{}",
                                                m_skinLanded, m_skinMissed, m_marks.size(), m_combat.skinHits() ? "" : " (KHY_SKIN_HITS=0: capsules alone)");
                std::string thrown;
                for (const auto& [strike, n] : t.thrown) thrown += (thrown.empty() ? "" : ", ") + strike + " " + std::to_string(n);
                if (!thrown.empty()) khy::log::get(name())->info("  {} threw: {}", m_fighters[i].name, thrown);
                std::string zones;
                for (const auto& [zone, n] : t.zones) zones += (zones.empty() ? "" : ", ") + zone + " " + std::to_string(n);
                if (!zones.empty()) khy::log::get(name())->info("  {} landed on: {}", m_fighters[i].name, zones);
            }
        }
        if (m_clock >= m_quitAfter) {
            m_app->window().requestClose();
            m_quitAfter = -1.0f;
        }
    }
}

void DuelModule::render(const khy::RenderContext& ctx) {
    m_arena->draw(ctx, glm::mat4(1.0f), 0.0f, 0.85f);
    // The crowd bobs: four groups, each a little out of step with the others (louder while a fight is on).
    for (int g = 0; g < 4; ++g)
        if (m_crowd[g]) m_crowd[g]->draw(ctx, glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.06f * std::max(0.0f, std::sin(m_clock * 5.0f + static_cast<float>(g) * 1.7f)), 0.0f)), 0.0f, 0.85f);
    if (m_charModel) return;
    khy::RigidWorld& w = m_rigid->world();
    for (const Fighter& f : m_fighters) {
        const float yaw = glm::degrees(std::atan2(f.facing.x, -f.facing.z));
        m_block->draw(ctx, glm::rotate(glm::translate(glm::mat4(1.0f), w.characterPosition(f.body)), glm::radians(-yaw), glm::vec3(0, 1, 0)), 0.0f, 0.6f);
    }
}

void DuelModule::renderShadow(const khy::ShadowRenderContext& ctx) {
    m_arena->drawShadow(ctx, glm::mat4(1.0f));
    for (int g = 0; g < 4; ++g)
        if (m_crowd[g]) m_crowd[g]->drawShadow(ctx, glm::mat4(1.0f));
    if (m_charModel) return;
    khy::RigidWorld& w = m_rigid->world();
    for (const Fighter& f : m_fighters) {
        const float yaw = glm::degrees(std::atan2(f.facing.x, -f.facing.z));
        m_block->drawShadow(ctx, glm::rotate(glm::translate(glm::mat4(1.0f), w.characterPosition(f.body)), glm::radians(-yaw), glm::vec3(0, 1, 0)));
    }
}

void DuelModule::addWoundMark(const khy::HitEvent& e) {
    if (m_maxMarks <= 0) return;
    const Fighter& target = fighter(e.target);
    if (target.skin.empty() || !target.model) return;
    const khy::BonePiece& piece = m_skinPieces[static_cast<size_t>(e.piece)];
    // The skin's way out there: back toward the blow (the push goes into the body).
    const glm::mat4 m = m_models->transform(target.model) * target.skin[static_cast<size_t>(std::clamp(piece.bone, 0, static_cast<int>(target.skin.size()) - 1))];
    const glm::vec3 out = glm::length(e.push) > 1e-6f ? -glm::normalize(e.push) : -target.facing;
    WoundMark w;
    w.corner = target.corner;
    w.piece = e.piece;
    w.rest = e.rest;
    const glm::vec3 restOut = glm::vec3(glm::inverse(m) * glm::vec4(out, 0.0f));
    w.restNormal = glm::length(restOut) > 1e-9f ? glm::normalize(restOut) : glm::vec3(0.0f, 0.0f, 1.0f);
    // The oldest of this fighter's marks goes when it has its fill.
    size_t mine = 0;
    for (const WoundMark& k : m_marks) mine += k.corner == w.corner ? 1 : 0;
    if (mine >= static_cast<size_t>(m_maxMarks))
        for (size_t i = 0; i < m_marks.size(); ++i)
            if (m_marks[i].corner == w.corner) {
                if (m_marks[i].decal) m_app->removeDecal(m_marks[i].decal);
                m_marks.erase(m_marks.begin() + static_cast<std::ptrdiff_t>(i));
                break;
            }
    m_marks.push_back(w);
}

void DuelModule::placeWoundMarks() {
    for (WoundMark& w : m_marks) {
        const Fighter& f = m_fighters[w.corner];
        if (w.decal) m_app->removeDecal(w.decal);
        w.decal = 0;
        if (f.skin.empty() || !f.model || w.piece < 0 || static_cast<size_t>(w.piece) >= m_skinPieces.size()) continue;
        const khy::BonePiece& piece = m_skinPieces[static_cast<size_t>(w.piece)];
        const glm::mat4 model = m_models->transform(f.model);
        const glm::vec3 at = khy::limbPointInWorld(piece, w.rest, model, f.skin);
        const glm::mat4 m = model * f.skin[static_cast<size_t>(std::clamp(piece.bone, 0, static_cast<int>(f.skin.size()) - 1))];
        glm::vec3 out = glm::vec3(m * glm::vec4(w.restNormal, 0.0f));
        out = glm::length(out) > 1e-9f ? glm::normalize(out) : glm::vec3(0.0f, 1.0f, 0.0f);
        khy::Decal d;
        d.texture = "splat";
        d.position = at;
        d.normal = out;
        d.size = m_markSize;
        d.depth = m_markSize * 0.5f; // the skin under it, not the other fighter's glove a hand away
        d.color = glm::vec3(0.35f, 0.06f, 0.10f); // a bruise
        d.opacity = 0.85f;
        w.decal = m_app->placeDecal(d);
    }
}

void DuelModule::clearWoundMarks() {
    for (const WoundMark& w : m_marks)
        if (w.decal) m_app->removeDecal(w.decal);
    m_marks.clear();
}

void DuelModule::editorProps(std::vector<khy::editor::Prop>& out) {
    const std::string kept = "Live only: kept until the duel ends (KHY_SKIN_HITS, KHY_DUEL_MARKS start it another way)";
    khy::editor::Prop skin;
    skin.section = "Skin hits";
    skin.name = "Hits land on the skin";
    skin.tip = "On: a blow counts where it meets the fighter's own skin (bone pieces, G1013); a blow through the air beside an arm misses. "
               "Off: the hurt capsules alone, as before.";
    skin.kind = khy::editor::PropKind::Bool;
    skin.get = [this]() -> khy::editor::PropValue { return m_combat.skinHits(); };
    skin.set = [this](const khy::editor::PropValue& v) {
        if (const bool* b = std::get_if<bool>(&v)) m_combat.setSkinHits(*b);
    };
    skin.reset = khy::editor::PropValue(true);
    skin.kept = kept;
    out.push_back(std::move(skin));

    khy::editor::Prop marks;
    marks.section = "Skin hits";
    marks.name = "Wound marks";
    marks.tip = "Bruises kept on each fighter where blows met the skin; the oldest goes first. 0: none.";
    marks.kind = khy::editor::PropKind::Int;
    marks.min = 0.0f;
    marks.max = 64.0f;
    marks.speed = 0.2f;
    marks.get = [this]() -> khy::editor::PropValue { return m_maxMarks; };
    marks.set = [this](const khy::editor::PropValue& v) {
        if (const int* i = std::get_if<int>(&v)) m_maxMarks = std::max(0, *i);
        if (m_maxMarks == 0) clearWoundMarks();
    };
    marks.reset = khy::editor::PropValue(12);
    marks.kept = kept;
    out.push_back(std::move(marks));

    khy::editor::Prop size;
    size.section = "Skin hits";
    size.name = "Mark size";
    size.tip = "How wide a bruise is.";
    size.kind = khy::editor::PropKind::Float;
    size.unit = "m";
    size.min = 0.01f;
    size.max = 0.3f;
    size.speed = 0.002f;
    size.get = [this]() -> khy::editor::PropValue { return m_markSize; };
    size.set = [this](const khy::editor::PropValue& v) {
        if (const float* f = std::get_if<float>(&v)) m_markSize = std::clamp(*f, 0.01f, 0.3f);
    };
    size.reset = khy::editor::PropValue(0.06f);
    size.kept = kept;
    out.push_back(std::move(size));
}

} // namespace duel

