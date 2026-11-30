#include "Walker.h"

#include "PlayerBody.h"

#include "khy/AnimRig.h"
#include "khy/Application.h"
#include "khy/AssetCatalog.h"
#include "khy/Equipment.h"
#include "khy/Log.h"
#include "khy/SceneLoader.h"

#include <algorithm>
#include <cmath>

namespace khy_sandbox {

namespace {

const char* kLog = "Sandbox";

} // namespace

Walker::Walker() = default;

Walker::~Walker() {
    // The modules may be gone already at destruction: end() is the
    // sandbox's to call from shutdown(). Only forget what we'd point at.
    m_world = nullptr;
    m_models = nullptr;
}

// The shared player's body (games/template/animation): loaded once; without the mannequin's files the walker is a capsule.
void Walker::loadBody() {
    if (m_bodyTried || !m_models) return;
    m_bodyTried = true;
    auto body = std::make_unique<starter::PlayerBody>();
    if (!body->load(*m_models)) {
        khy::log::get(kLog)->warn("the mannequin's files (assets/animations) were not found: the walker is a capsule");
        return;
    }
    // Where the bones are as drawn each frame (palm(), shoulder()): the body keeps them once a game asks.
    body->afterIk = [](const khy::ModelData&, khy::Pose&, const glm::mat4&) {};
    m_body = std::move(body);
}

void Walker::begin(khy::Application& app, khy::RigidWorld& world, const glm::vec3& feet, float yaw) {
    if (m_id) end();
    m_app = &app;
    m_world = &world;
    m_models = app.getModule<khy::ModelModule>();
    khy::RigidWorld::CharacterDesc cd;
    cd.position = feet;
    m_id = world.addCharacter(cd);
    m_loco = std::make_unique<khy::Locomotion>(world, m_id);
    const glm::vec3 dir(-std::sin(glm::radians(yaw)), 0.0f, -std::cos(glm::radians(yaw)));
    m_loco->setFacing(dir);
    m_rig.mode = khy::CameraRig::Mode::ThirdPerson;
    m_rig.yaw = yaw;
    m_rig.pitch = -12.0f;
    m_crouch = false;
    m_jump = false;
    loadBody();
    // The parkour of every game (the starter's PlayerModule settings): mantles that follow their clips, the vault warped
    // onto each fence, a hold squats or braces before a jump, a quick jump on the move, a fall faster than the rise.
    khy::Locomotion::Settings& ls = m_loco->settings();
    ls.traversal = khy::Locomotion::TraversalStyle::Als;
    ls.windup = true;
    ls.quickJumpSpeed = 0.5f;
    ls.fallGravity = 1.7f;
    ls.jumpSpeed = 4.6f;
    if (m_body) {
        ls.mantles = m_body->mantles();
        ls.vaultWarp = m_body->vaultWarp();
        m_body->noteTeleport();
        if (!m_character.empty() && !m_skin) m_character.clear(); // (the person comes back with useCharacter)
    }
}

void Walker::end() {
    if (m_world && m_id) m_world->removeCharacter(m_id);
    m_id = 0;
    m_loco.reset();
    if (m_models && m_body && m_body->instance()) m_models->setVisible(m_body->instance(), false);
    if (m_models && m_skin && m_skin->instance) m_models->setVisible(m_skin->instance, false);
}

// A Synty person over the body (as the starter's player.skin): the body's pose retargeted onto its bones each frame, its
// hands and feet pinned where the body's are. "" takes it off: the mannequin again.
bool Walker::useCharacter(const khy::AssetCatalog* catalog, const std::string& asset) {
    if (!m_models) return false;
    loadBody();
    if (!m_body) return false;
    if (asset.empty()) {
        if (m_skin && m_skin->instance) m_models->remove(m_skin->instance);
        m_skin.reset();
        m_character.clear();
        return true;
    }
    if (!catalog) return false;
    const khy::CatalogAsset* a = catalog->find(asset);
    if (!a) return false;
    const khy::ModelModule::ModelId model = m_models->load(a->path, khy::packLoadOptions(*catalog, *a));
    const khy::ModelData* d = model ? m_models->model(model) : nullptr;
    if (!d || d->bones.empty()) {
        khy::log::get(kLog)->warn("walker: '{}' has no skeleton", asset);
        return false;
    }
    auto s = std::make_unique<Skin>();
    s->model = model;
    s->retarget = khy::PoseRetarget(m_body->rig(), *d, khy::matchBones(m_body->rig(), *d), true);
    // A person needs at least the hips, the spine, the arms and the legs to follow.
    if (!s->retarget.valid() || s->retarget.match().matched < 15) {
        khy::log::get(kLog)->warn("walker: only {} of '{}''s bones match the mannequin's", s->retarget.valid() ? s->retarget.match().matched : 0, asset);
        return false;
    }
    s->rig = d;
    s->pins = khy::RetargetPins(m_body->rig(), *d, s->retarget.placement());
    if (m_skin && m_skin->instance) m_models->remove(m_skin->instance);
    s->instance = m_models->spawn(model, m_body->instance() ? m_models->transform(m_body->instance()) : glm::mat4(1.0f));
    m_models->setOverlayEnabled(s->instance, false);
    m_skin = std::move(s);
    m_character = asset;
    updateSkin();
    return true;
}

void Walker::updateSkin() {
    if (!m_body || !m_body->instance()) return;
    const bool shown = m_id != 0 && !firstPerson();
    if (!m_skin || !m_skin->instance) {
        m_models->setVisible(m_body->instance(), shown);
        return;
    }
    std::vector<glm::mat4>* from = m_models->boneLocals(m_body->instance());
    std::vector<glm::mat4>* to = m_models->boneLocals(m_skin->instance);
    if (!from || !to) return;
    m_skin->retarget.apply(*from, *to);
    if (m_skin->pins.valid() && m_skin->rig) m_skin->pins.apply(m_body->rig(), *from, *m_skin->rig, *to);
    m_models->setTransform(m_skin->instance, m_models->transform(m_body->instance()) * m_skin->retarget.placement());
    m_models->setVisible(m_skin->instance, shown);
    m_models->setVisible(m_body->instance(), false);
}

// A one-off clip on the arms over the moves (the body's strike layer): "PickUp_Table", "Sword_Attack".
bool Walker::playOnce(const std::string& clip, float speed) {
    return m_body && m_body->strike(clip, speed, false, 0.08f);
}

void Walker::holdPose(const std::string& clip) {
    if (!m_body) return;
    m_body->setUpper(clip.empty() ? starter::PlayerBody::Upper::None : clip.find("Pistol") != std::string::npos ? starter::PlayerBody::Upper::GunLow
                                                                                                                 : starter::PlayerBody::Upper::Tool);
}

void Walker::hand(khy::CharacterIk::Side side, const glm::vec3& point, const std::optional<glm::vec3>& elbow) {
    m_hands[side] = { point, elbow, true };
}

khy::ModelModule::InstanceId Walker::body() const {
    if (m_skin && m_skin->instance) return m_skin->instance;
    return m_body ? m_body->instance() : 0;
}

glm::vec3 Walker::feet() const {
    return m_world && m_id ? m_world->characterDrawPosition(m_id, m_app->fixedAlpha()) : glm::vec3(0.0f);
}
void Walker::launch(const glm::vec3& push) {
    if (!m_world || !m_id) return;
    m_world->launchCharacter(m_id, push);
}

glm::vec3 Walker::velocity() const { return m_world && m_id ? m_world->characterVelocity(m_id) : glm::vec3(0.0f); }
float Walker::facingYaw() const { return m_loco ? m_loco->facingYaw() : 0.0f; }
glm::vec3 Walker::facing() const { return m_loco ? m_loco->facing() : glm::vec3(0.0f, 0.0f, -1.0f); }
void Walker::face(const glm::vec3& direction) {
    if (m_loco && glm::length(glm::vec2(direction.x, direction.z)) > 1e-4f) m_loco->setFacing(direction);
}
void Walker::teleport(const glm::vec3& at) {
    if (m_loco) m_loco->teleport(at);
    if (m_body) m_body->noteTeleport();
}

glm::vec3 Walker::shoulder(khy::CharacterIk::Side side) const {
    if (m_body && !m_body->bones().empty()) return m_body->shoulder(side == khy::CharacterIk::Left ? 0 : 1);
    const glm::vec3 right(-facing().z, 0.0f, facing().x);
    return feet() + glm::vec3(0.0f, 1.42f, 0.0f) + right * (side == khy::CharacterIk::Right ? 0.18f : -0.18f);
}

bool Walker::palm(khy::CharacterIk::Side side, glm::mat4& out) const {
    if (!m_body) return false;
    const std::vector<glm::mat4>& bones = m_body->bones();
    const khy::HandRig rig = khy::makeHandRig(m_body->rig(), side == khy::CharacterIk::Left);
    if (rig.hand < 0 || static_cast<size_t>(rig.hand) >= bones.size()) return false;
    out = m_body->toWorld() * rig.palmSocket().world(bones);
    return true;
}

void Walker::update(float dt, float alpha, const Controls& c, khy::Camera& camera) {
    if (!m_id || !m_loco) return;
    (void)alpha;
    m_rig.addLook(c.look.x, c.look.y);
    if (c.toggleView) m_rig.mode = firstPerson() ? khy::CameraRig::Mode::ThirdPerson : khy::CameraRig::Mode::FirstPerson;
    if (c.zoom != 0.0f) m_rig.settings.armLength = std::clamp(m_rig.settings.armLength - c.zoom, 1.5f, 10.0f);
    if (c.jump) m_jump = true;
    m_crouch = c.crouch;

    // Move relative to where the camera looks; what "jump" becomes (a
    // jump, a vault, a climb) is Locomotion's call.
    khy::Locomotion::Input in;
    in.move = m_rig.forward() * c.move.y + m_rig.right() * c.move.x;
    in.move.y = 0.0f;
    if (glm::length(in.move) > 1e-3f) in.move = glm::normalize(in.move) * std::min(1.0f, glm::length(c.move));
    in.fast = c.sprint && !m_crouch;
    in.slow = c.walk;
    in.crouch = m_crouch;
    in.goUp = m_jump;
    m_jump = false;
    // On stairs no faster than the legs can step (the stair gait's limit), as the starter's player.
    if (m_body && m_body->onStairs()) {
        const khy::Locomotion::Settings& ls = m_loco->settings();
        const float base = in.fast ? ls.sprintSpeed : in.slow ? ls.walkSpeed : ls.runSpeed;
        const float legs = m_body->stairSpeedLimit();
        if (legs > 0.0f && base > legs) in.move *= legs / base;
    }
    if (firstPerson()) m_loco->setFacing(m_rig.forward());
    m_loco->update(in, dt);
    if (m_world->characterPosition(m_id).y < -20.0f) teleport(glm::vec3(0.0f, 0.1f, 6.0f)); // fell off the world

    const glm::vec3 drawFeet = feet();
    if (m_body) {
        const khy::Locomotion::Settings& ls = m_loco->settings();
        m_body->setPosture(m_crouch ? 1.0f : 0.0f, 0.0f);
        // Hands where the sandbox put them this frame (a tool's handle); hanging and climbing the body puts them itself.
        const khy::Locomotion::State st = m_loco->state();
        if (st != khy::Locomotion::State::Hang && st != khy::Locomotion::State::Climb)
            for (int i = 0; i < 2; ++i)
                if (m_hands[i].set) m_body->hand(i, m_hands[i].point, m_hands[i].elbow);
        m_body->setIntent(in.move * (in.fast ? ls.sprintSpeed : in.slow ? ls.walkSpeed : ls.runSpeed));
        m_body->update(*m_loco, *m_world, m_id, drawFeet, !firstPerson(), dt);
        updateSkin();
    }
    m_hands[0].set = m_hands[1].set = false;
    // The camera stays out of the level, but not out of crates and
    // ragdolls: only static bodies stop the arm (a crate rolling past
    // would make it jump in and out).
    khy::RigidWorld& w = *m_world;
    m_rig.update(dt, drawFeet, [&w](const glm::vec3& from, const glm::vec3& d, float maxD) {
        const khy::RigidWorld::RayHit h = w.raycast(from, d, maxD, [](khy::RigidWorld::BodyId, khy::RigidWorld::Motion m) { return m == khy::RigidWorld::Motion::Static; });
        return h.hit ? h.distance : maxD;
    }, camera);
    // The camera never moves on its own (Kees 2026-11-25): what is between it and you is cut away round you.
    m_app->lighting().cutouts[0] = m_rig.cutout();
}

} // namespace khy_sandbox
