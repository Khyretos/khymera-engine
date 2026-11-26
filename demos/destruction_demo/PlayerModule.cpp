#include "PlayerModule.h"

#include "PlayerBody.h"

#include "kke/Application.h"
#include "kke/SphereImpostors.h"
#include "kke/DemoControls.h"
#include "kke/modules/InputModule.h"
#include "kke/modules/ModelModule.h"
#include "kke/modules/RigidBodyModule.h"
#include "kke/modules/ScriptModule.h"

#include <glm/gtc/matrix_transform.hpp>
#include <lua.h>

#include <algorithm>
#include <cmath>
#include <typeindex>

namespace starter {

namespace {

// One box as 24 vertices (flat-shaded faces), for the player's body.
void appendBox(const glm::vec3& center, const glm::vec3& half, const glm::vec3& color, std::vector<kke::Vertex>& v, std::vector<uint32_t>& idx) {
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

} // namespace

PlayerModule::PlayerModule() = default;
PlayerModule::~PlayerModule() = default;

std::vector<kke::ModuleDependency> PlayerModule::dependencies() const {
    return { { std::type_index(typeid(kke::RigidBodyModule)), true, "the character controller and collision" },
             { std::type_index(typeid(kke::InputModule)), true, "move, look and jump actions" },
             { std::type_index(typeid(kke::ModelModule)), false, "the animated mannequin (else a block)" },
             // Optional: when scripts exist, they get the `player` table.
             { std::type_index(typeid(kke::ScriptModule)), false, "the player.* Lua bindings" } };
}

void PlayerModule::init(kke::Application& app) {
    m_app = &app;
    m_rigid = app.getModule<kke::RigidBodyModule>();
    m_input = app.getModule<kke::InputModule>();

    // The controls every demo shares (kke/DemoControls.h): WASD and the
    // left stick walk, the mouse and the right stick look, Shift or a
    // left-stick click sprints, L2 / right mouse aims. Players can rebind them.
    kke::InputMap& in = m_input->map(0);
    kke::demo_controls::define(in);
    in.defineAction({ "panels", "Developer panels", "Game", "game" });
    in.addBinding(kke::InputModule::bind("panels", kke::InputModule::key(kke::Key::F1)));
    m_input->commitDefaults();

    kke::RigidWorld::CharacterDesc cd;
    cd.position = spawn;
    m_player = m_rigid->world().addCharacter(cd);
    m_loco = std::make_unique<kke::Locomotion>(m_rigid->world(), m_player);
    // Third person over the right shoulder, the way shooters are played
    // (Kees 2026-11-13): you see the tool in your hands; V goes first person.
    m_rig.mode = kke::CameraRig::Mode::ThirdPerson;
    m_rig.pitch = -8.0f;

    // The body: the animated mannequin. Without it, a torso and a darker
    // "visor" on the front, so you can see which way the character faces.
    m_mannequin = std::make_unique<PlayerBody>();
    auto* models = app.getModule<kke::ModelModule>();
    if (!models || !m_mannequin->load(*models)) {
        m_mannequin.reset();
        std::vector<kke::Vertex> v;
        std::vector<uint32_t> idx;
        appendBox({ 0.0f, 0.9f, 0.0f }, { 0.28f, 0.9f, 0.2f }, { 0.2f, 0.45f, 0.9f }, v, idx);
        appendBox({ 0.0f, 1.55f, -0.2f }, { 0.2f, 0.08f, 0.03f }, { 0.1f, 0.1f, 0.15f }, v, idx);
        m_body = std::make_unique<kke::DynamicMeshRenderer>(app);
        m_body->upload(v, idx);
    }
    // Climbs onto ledges ALS-style (kke/Mantle.h): the body follows the
    // mantle clip it plays. The mannequin baked its clips' curves; without
    // it the hand-made ones are used.
    kke::Locomotion::Settings& ls = m_loco->settings();
    ls.traversal = kke::Locomotion::TraversalStyle::Als;
    if (m_mannequin) ls.mantles = m_mannequin->mantles();

    app.window().setQuitOnEscape(false); // Esc releases the mouse instead
    registerLua();
}

// Your own Lua bindings: a table name, a function name and a C++ lambda.
// Arguments come off the Lua stack; push the results and return how many.
void PlayerModule::registerLua() {
    auto* scripts = m_app->getModule<kke::ScriptModule>();
    if (!scripts) return;
    kke::ScriptVM& vm = scripts->vm();
    vm.registerFunction("player", "position", [this](lua_State* L) {
        kke::ScriptVM::pushVec3(L, m_rigid->world().characterPosition(m_player));
        return 1;
    });
    vm.registerFunction("player", "teleport", [this](lua_State* L) {
        m_loco->teleport(kke::ScriptVM::toVec3(L, 1, spawn));
        return 0;
    });
    vm.registerFunction("player", "facing", [this](lua_State* L) {
        kke::ScriptVM::pushVec3(L, m_loco->facing());
        return 1;
    });
}

void PlayerModule::setCaptured(bool on) {
    m_captured = on;
    m_app->window().setMouseCaptured(on);
}

// Clicking the view grabs the mouse (so it can turn the camera); Esc lets
// it go.
void PlayerModule::onInput(const kke::InputEvent& e) {
    if (e.type == kke::EventType::MouseDown && !m_captured && !m_app->toolsCaptureMouse() && !m_app->uiCapturesMouse() && e.button == kke::MouseButton::Left) {
        setCaptured(true);
        m_grabClick = true; // this click grabbed the mouse: it is not a shot
    }
    if (e.type == kke::EventType::MouseUp && e.button == kke::MouseButton::Left) m_grabClick = false;
    if (e.type == kke::EventType::KeyDown && !e.repeat && e.key == kke::Key::Escape) setCaptured(false);
}

void PlayerModule::update(const kke::UpdateContext& ctx) {
    const float dt = ctx.dt;
    kke::InputMap& in = m_input->map(0);
    kke::RigidWorld& world = m_rigid->world();

    // Look: the mouse while it's captured, a stick or gyro any time.
    if (m_captured) {
        const glm::vec2 look = in.axis2("look");
        m_rig.addLook(look.x * m_mouseSensitivity, look.y * m_mouseSensitivity);
    }
    const glm::vec2 rate = in.axis2("look.rate");
    m_rig.addLook(rate.x * m_stickSpeed * dt, rate.y * m_stickSpeed * 0.7f * dt);
    if (in.pressed("camera.toggle"))
        m_rig.mode = m_rig.mode == kke::CameraRig::Mode::ThirdPerson ? kke::CameraRig::Mode::FirstPerson : kke::CameraRig::Mode::ThirdPerson;
    if (in.pressed("jump")) m_jumpQueued = true;
    // F1: the engine's developer panels (scripts and their console, stats).
    if (in.pressed("panels")) m_app->setPanelsVisible(!m_app->panelsVisible());

    // Move relative to where the camera looks. What "jump" turns into
    // (a jump, a vault over a fence, a climb onto a ledge) is Locomotion's
    // call, from what it sees in front of the character.
    const glm::vec2 move = m_controlsTaken ? glm::vec2(0.0f) : in.axis2("move");
    if (m_controlsTaken) m_jumpQueued = false;
    // Aiming (L2 / right mouse): the view narrows, as in any shooter.
    m_aimBlend = std::clamp(m_aimBlend + (in.held("aim") && !m_controlsTaken ? 1.0f : -1.0f) * dt * 8.0f, 0.0f, 1.0f);
    m_rig.settings.fovDegrees = 60.0f - 22.0f * m_aimBlend;
    m_rig.settings.armLength = 3.5f - 1.6f * m_aimBlend;
    kke::Locomotion::Input li;
    li.move = m_rig.forward() * move.y + m_rig.right() * move.x;
    li.move.y = 0.0f;
    if (glm::length(li.move) > 1e-3f) li.move = glm::normalize(li.move) * std::min(1.0f, glm::length(move));
    li.fast = in.held("sprint");
    li.slow = in.held("walk");
    li.goUp = m_jumpQueued;
    m_jumpQueued = false;
    if (m_rig.mode == kke::CameraRig::Mode::FirstPerson || m_faceCamera) {
        glm::vec3 f = m_rig.forward();
        f.y = 0.0f;
        if (glm::length(f) > 1e-3f) m_loco->setFacing(glm::normalize(f));
    }
    m_faceCamera = false; // the demo says so again next frame while it should
    if (m_autoWalk) {
        li.move = glm::vec3(m_autoMove.x, 0.0f, m_autoMove.z);
        li.fast = false;
        li.slow = true;
        li.goUp = false;
    }
    m_loco->update(li, dt);
    if (m_autoWalk) { // after the update: it would turn to where it walks
        if (glm::length(glm::vec2(m_autoFace.x, m_autoFace.z)) > 1e-3f) m_loco->setFacing(m_autoFace);
        m_autoWalk = false;
    }

    const glm::vec3 feet = world.characterPosition(m_player);
    if (feet.y < -20.0f) m_loco->teleport(spawn); // fell off the world

    // The camera never goes through walls: it asks Jolt what's in the way.
    // It follows the feet where they're drawn (between the last two
    // physics steps): the raw position moves in 60 Hz jumps, which shakes
    // the view on a faster screen, most of all while it turns.
    const glm::vec3 drawFeet = world.characterDrawPosition(m_player, m_app->fixedAlpha());
    // Recoil: the view jumped up with the shot (kick()); most of it comes
    // back over ~0.2 s, so fast shots climb a little, as in any shooter.
    if (std::fabs(m_kickBack) > 1e-4f) {
        const float back = m_kickBack * std::min(1.0f, dt * 9.0f);
        m_rig.addLook(0.0f, -back);
        m_kickBack -= back;
    }
    m_rig.update(dt, drawFeet, [&world](const glm::vec3& from, const glm::vec3& dir, float maxDist) {
        const auto hit = world.raycast(from, dir, maxDist);
        return hit.hit ? hit.distance : maxDist;
    }, m_app->camera());
    // The camera never moves on its own (Kees 2026-11-25): what is between it and you is cut away round you.
    m_app->lighting().cutouts[0] = m_rig.cutout();
    // The side view: from the character's side, a little ahead and above,
    // looking down at the focus (the breaker's chisel).
    {
        const bool want = m_sideWanted && m_rig.mode == kke::CameraRig::Mode::ThirdPerson;
        m_sideWanted = false;
        const float before = m_side;
        m_side = std::clamp(m_side + (want ? dt : -dt) * 3.5f, 0.0f, 1.0f);
        const glm::vec3 f = m_loco->facing();
        glm::vec3 face(f.x, 0.0f, f.z);
        face = glm::length(face) > 1e-4f ? glm::normalize(face) : glm::vec3(0.0f, 0.0f, -1.0f);
        const glm::vec3 right = glm::normalize(glm::cross(face, glm::vec3(0.0f, 1.0f, 0.0f)));
        kke::Camera& cam = m_app->camera();
        if (before <= 0.0f && m_side > 0.0f) m_sideSign = glm::dot(cam.position - drawFeet, right) < 0.0f ? -1.0f : 1.0f;
        if (m_side > 0.0f) {
            const float s = m_side * m_side * (3.0f - 2.0f * m_side); // smoothstep
            const glm::vec3 eye = m_sideFocus + glm::vec3(0.0f, m_sideLift, 0.0f);
            glm::vec3 out = (right * (m_sideSign * 2.4f) + face * 1.0f + glm::vec3(0.0f, 1.2f, 0.0f)) * m_sideDistance;
            const float len = glm::length(out);
            const auto hit = world.raycast(eye, out / len, len);
            if (hit.hit) out *= std::max(0.25f, (hit.distance - 0.2f) / len);
            cam.position = glm::mix(cam.position, eye + out, s);
            cam.target = glm::mix(cam.target, eye, s);
        }
    }
    if (m_shake > 1e-4f) {
        // A blast's shake: a random nudge each frame, dying away in ~0.5 s.
        auto r = [this] {
            m_shakeSeed ^= m_shakeSeed << 13;
            m_shakeSeed ^= m_shakeSeed >> 17;
            m_shakeSeed ^= m_shakeSeed << 5;
            return float(m_shakeSeed >> 8) / 16777216.0f * 2.0f - 1.0f;
        };
        const glm::vec3 nudge(r() * m_shake, r() * m_shake, r() * m_shake);
        m_app->camera().position += nudge;
        m_app->camera().target += nudge * 0.5f;
        m_shake *= std::exp(-dt * 6.0f);
    }
    if (m_mannequin) m_mannequin->update(*m_loco, world, m_player, drawFeet, m_rig.mode != kke::CameraRig::Mode::FirstPerson, dt);
}

glm::vec3 PlayerModule::feet() const { return m_rigid->world().characterDrawPosition(m_player, m_app->fixedAlpha()); }
glm::vec3 PlayerModule::facing() const { return m_loco->facing(); }
void PlayerModule::teleport(const glm::vec3& feet) {
    if (m_loco) m_loco->teleport(feet);
}

bool PlayerModule::moving() const { return m_loco->groundSpeed() > 0.4f; }
float PlayerModule::groundSpeed() const { return m_loco ? m_loco->groundSpeed() : 0.0f; }

void PlayerModule::render(const kke::RenderContext& ctx) {
    if (!m_body || m_rig.mode == kke::CameraRig::Mode::FirstPerson) return;
    const glm::vec3 feet = m_rigid->world().characterDrawPosition(m_player, m_app->fixedAlpha());
    const glm::mat4 t = glm::rotate(glm::translate(glm::mat4(1.0f), feet), glm::radians(-m_loco->facingYaw()), glm::vec3(0, 1, 0));
    m_body->draw(ctx, t, 0.0f, 0.6f);
}

void PlayerModule::renderShadow(const kke::ShadowRenderContext& ctx) {
    if (!m_body) return;
    const glm::vec3 feet = m_rigid->world().characterDrawPosition(m_player, m_app->fixedAlpha());
    m_body->drawShadow(ctx, glm::rotate(glm::translate(glm::mat4(1.0f), feet), glm::radians(-m_loco->facingYaw()), glm::vec3(0, 1, 0)));
}

} // namespace starter
