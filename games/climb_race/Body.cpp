// The climbers' bodies: the UAL mannequin (Quaternius' Universal Animation
// Library, CC0, assets/animations/UAL1_Standard.fbx) on the capsule. On
// foot it runs the usual clips from khy::Locomotion's state; on the rock a
// hanging pose, and two-bone IK puts each hand on its hold and each foot
// on its foothold, so what you see is exactly what khy::Climber holds.

#include "ClimbRaceModule.h"
#include "khy/Mannequin.h"
#include "khy/RuntimeFolder.h"

#include "khy/Application.h"
#include "khy/Log.h"
#include "khy/modules/RigidBodyModule.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <algorithm>

namespace climb_race {

namespace {
constexpr float kWalkSpeed = 1.6f, kJogSpeed = 3.6f, kSprintSpeed = 6.2f;
constexpr float kKneeClear = 0.07f; // a knee stays this far out of the rock (m)
float yawOf(const glm::vec3& d) { return glm::degrees(std::atan2(d.x, -d.z)); }

} // namespace

std::unique_ptr<khy::Climber> ClimbRaceModule::makeClimber(int lane) const {
    return std::make_unique<khy::Climber>(*m_lanes[static_cast<size_t>(lane)]->wall, m_climbSettings);
}

void ClimbRaceModule::loadCharacter() {
    if (!m_models) return;
    const char* base = khy::runtimeBasePath();
    const std::string file = khy::findMannequinFiles(base ? base : "").standard;
    if (file.empty()) {
        khy::log::get(name())->warn("animation library not found (assets/animations/UAL1_Standard.fbx): the climbers are blocks");
        return;
    }
    const khy::ModelModule::ModelId loaded = m_models->load(file);
    const khy::ModelData* d = loaded ? m_models->model(loaded) : nullptr;
    if (!d || d->bones.empty() || d->animations.empty()) return;
    // The mannequin is orange; a light grey copy takes each climber's
    // colour from the menu (the tint multiplies), with its joints kept dark.
    khy::ModelData grey = *d;
    for (khy::ModelMaterial& m : grey.materials) m.baseColor = m.name.find("Joint") != std::string::npos ? glm::vec3(0.12f) : glm::vec3(0.8f);
    m_baseBody = grey;
    m_people.scan(name());
    m_charModel = m_models->add(std::move(grey), "climb_race/climber");
    d = m_models->model(m_charModel);
    m_rigData = khy::ModelData{};
    m_rigData.bones = d->bones;
    m_rigData.animations = d->animations;
    m_animSet = std::make_unique<khy::AnimationSet>(m_rigData);
    // The limbs, hands and body shape the climbing pose needs (khy/HoldClimbPose.h),
    // and the body's proportions from the rest pose: the climber's reach is
    // what these arms reach, so the IK can always put the hands on the holds.
    m_climbRig = khy::HoldClimbRig::build(m_rigData, m_animSet->restPose(), *d);
    const khy::HoldClimbRig& cr = m_climbRig;
    m_feet = khy::FootPlacer(m_rigData, cr.leg[0], cr.leg[1], cr.pelvis);
    const glm::vec3 fwd = khy::modelForward(m_rigData);
    m_modelYaw = 180.0f - glm::degrees(std::atan2(fwd.x, fwd.z));
    if (cr.valid()) {
        khy::Climber::Settings& cs = m_climbSettings;
        cs = cr.proportions(m_rigData, m_animSet->restPose(), cs);
        khy::log::get(name())->info("climber proportions from the skeleton: arm reach {:.2f} m, shoulders {:.2f} m up and {:.2f} m out, leg {:.2f} m",
                                    cs.armReach, cs.shoulderUp, cs.shoulderHalf, cs.legReach);
    }
}

// The mannequin in these clothes: one copy per outfit, shared by every
// climber wearing it.
khy::ModelModule::ModelId ClimbRaceModule::outfitModel(const khy::Outfit& outfit) {
    if (m_baseBody.meshes.empty()) return 0;
    const std::string key = khy::outfitKey(outfit);
    if (const auto it = m_outfits.find(key); it != m_outfits.end()) return it->second;
    const khy::ModelModule::ModelId id = m_models->add(khy::dressModel(m_baseBody, outfit), "climb_race/climber/" + key);
    m_outfits[key] = id;
    return id;
}

// A climber's model instance in its outfit (the ghost stays the plain,
// tinted mannequin). A new pick in the menu, here or on another screen,
// swaps the instance; the animator and the pose carry on.
void ClimbRaceModule::dress(Racer& r) {
    if (!r.model || r.ghost) return;
    const std::string key = khy::outfitKey(r.outfit);
    if (key != r.dressedAs) {
        if (const khy::ModelModule::ModelId id = outfitModel(r.outfit)) {
            const glm::mat4 xf = m_models->transform(r.model);
            m_models->remove(r.model);
            r.model = m_models->spawn(id, xf);
            m_models->setOverlayEnabled(r.model, false);
            r.dressedAs = key;
        }
    }
    // A Synty person (the Body row): drawn instead of the mannequin, which
    // still animates underneath and lends it its pose (animateBody).
    const int person = m_people.has(r.person) ? r.person : 0;
    if (person != r.personShown) {
        if (r.personModel) m_models->remove(r.personModel);
        r.personModel = 0;
        if (const khy::PeopleLibrary::Body* b = person ? m_people.body(person, *m_models, m_baseBody) : nullptr) {
            r.personModel = m_models->spawn(b->model, m_models->transform(r.model) * b->retarget.placement());
            m_models->setOverlayEnabled(r.personModel, false);
        }
        r.personShown = person;
    }
    m_models->setVisible(r.model, r.personModel == 0);
}

void ClimbRaceModule::setupBody(Racer& r) {
    if (!m_charModel || !m_animSet) return;
    r.model = m_models->spawn(m_charModel, glm::mat4(1.0f));
    m_models->setOverlayEnabled(r.model, false);
    m_models->setTint(r.model, r.tint);
    r.dressedAs.clear();
    dress(r);
    r.anim = std::make_unique<khy::Animator>(*m_animSet);
    r.feet = m_feet; // its own: nobody else's steps move its hips
    khy::Animator& a = *r.anim;
    const khy::AnimationSet& s = *m_animSet;
    auto pick = [&](std::initializer_list<const char*> names) {
        for (const char* n : names)
            if (int c = s.find(n); c >= 0) return c;
        return -1;
    };
    // Same order on every animator, so the state numbers match.
    m_stMove = a.addBlendState("move", { { { s.find("|Idle_Loop"), 0.0f },
                                          { s.find("|Walk_Loop"), kWalkSpeed },
                                          { s.find("Jog_Fwd_Loop"), kJogSpeed },
                                          { s.find("Sprint_Loop"), kSprintSpeed } } });
    m_stJump = a.addClipState("jump", s.find("Jump_Start"), false, 2.0f);
    m_stFall = a.addClipState("fall", s.find("Jump_Loop"), true);
    m_stLand = a.addClipState("land", s.find("Jump_Land"), false, 1.8f);
    // On the rock: the idle's upright torso (its breathing slowed); IK puts
    // the limbs on the holds.
    m_stHang = a.addClipState("hang", pick({ "Hang_Idle", "|Idle_Loop" }), true, 0.5f);
    // Over the top: a crouch while the legs come up under the body.
    m_stTop = a.addClipState("top", pick({ "Crouch_Idle_Loop", "Idle_Loop" }), true);
    a.play(m_stMove, 0.0f);
}

ClimbRaceModule::BodyInput ClimbRaceModule::bodyInput(const Racer& r) const {
    BodyInput b;
    const khy::RigidWorld& w = m_rigid->world();
    // Drawn between the last two physics steps (smooth on a screen faster
    // than the physics).
    b.feet = w.characterDrawPosition(r.id, m_app->fixedAlpha());
    if (r.remote) {
        // Online: what its own machine sent (Net.cpp keeps the jump and
        // landing flags from the state's changes).
        const netrace::Pose& p = r.net;
        b.yaw = p.yaw;
        const float rad = glm::radians(p.yaw);
        b.in = glm::vec3(std::sin(rad), 0.0f, -std::cos(rad));
        b.climbing = p.climbing;
        b.mantle = p.mantle;
        b.mantleProgress = p.mantleProgress;
        b.loco = static_cast<khy::Locomotion::State>(std::min<uint8_t>(p.loco, static_cast<uint8_t>(khy::Locomotion::State::WallRun)));
        b.stateTime = r.netStateTime;
        b.groundSpeed = p.groundSpeed;
        b.fallHeight = p.fallHeight;
        b.jumped = r.netJumped;
        b.landed = r.netLanded;
        for (int s = 0; s < 2; ++s) {
            b.grip[s] = p.grip[s];
            b.normal[s] = p.normal[s];
            b.closed[s] = p.closed[s];
            b.onRock[s] = p.onRock[s];
            b.held[s] = p.held[s];
            b.foot[s] = p.foot[s];
        }
        b.hips = p.hips;
        return b;
    }
    const khy::Climber& c = *r.climber;
    b.climbing = c.climbing();
    b.mantle = c.state() == khy::Climber::State::Mantle;
    b.mantleProgress = b.mantle ? c.mantleProgress() : 0.0f;
    b.yaw = b.climbing ? yawOf(c.facing()) : r.loco->facingYaw();
    b.in = b.climbing ? c.facing() : r.loco->facing();
    b.loco = r.loco->state();
    b.stateTime = r.loco->stateTime();
    b.groundSpeed = r.loco->groundSpeed();
    b.fallHeight = r.loco->fallHeight();
    b.jumped = r.loco->jumped();
    b.landed = r.loco->landed();
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 right = glm::normalize(glm::cross(b.in, up)); // the climber's right
    const auto& holds = c.wall().holds();
    // Where each hand closes (the knuckles), the rock's normal there, and
    // how closed the fingers are.
    for (int s = 0; s < 2; ++s) {
        b.normal[s] = -b.in;
        if (b.climbing) {
            const int hold = c.handHold(s);
            if (hold >= 0) {
                const khy::ClimbHold& h = holds[static_cast<size_t>(hold)];
                b.grip[s] = toWorld(r, c.grip(s)); // where on it (along a lip, beside the other hand)
                b.normal[s] = h.normal;
                b.holdKind[s] = h.kind;
                b.holdSize[s] = h.size;
                b.onRock[s] = b.held[s] = true;
                b.closed[s] = 1.0f;
            } else if (c.handMoving(s)) {
                const int t = c.handTarget(s);
                b.grip[s] = toWorld(r, c.hand(s));
                b.normal[s] = t >= 0 ? holds[static_cast<size_t>(t)].normal : -b.in;
                if (t >= 0) {
                    b.holdKind[s] = holds[static_cast<size_t>(t)].kind;
                    b.holdSize[s] = holds[static_cast<size_t>(t)].size;
                }
                b.onRock[s] = true;
                b.closed[s] = std::clamp((c.handProgress(s) - 0.8f) / 0.2f, 0.0f, 1.0f); // open, closing as it arrives
            } else if (c.flying()) {
                // In the air: both hands up and out for the catch, open.
                b.grip[s] = toWorld(r, c.hand(s));
                b.onRock[s] = true;
                b.closed[s] = 0.0f;
            } else {
                // Hanging free: the arm is the animation's (onRock false),
                // not pulled to a point by the body.
                b.grip[s] = toWorld(r, c.hand(s));
                b.closed[s] = 0.3f;
            }
        } else {
            // Locomotion's own ledge hang: shoulder-width on the edge.
            const float side = s == 0 ? -1.0f : 1.0f;
            b.grip[s] = r.loco->hangEdge() + right * (0.22f * side) + b.in * 0.04f;
            b.onRock[s] = true;
            b.holdKind[s] = khy::ClimbHold::Kind::Edge;
            b.closed[s] = 1.0f;
        }
        b.foot[s] = toWorld(r, c.foot(s));
    }
    b.hips = toWorld(r, c.hips());
    return b;
}

void ClimbRaceModule::animateBody(Racer& r, float dt) {
    if (!r.model || !r.anim) return;
    khy::RigidWorld& w = m_rigid->world();
    khy::Animator& a = *r.anim;
    const khy::Climber& c = *r.climber; // for its hand geometry only: the state is in b
    const BodyInput b = bodyInput(r);
    const bool climbing = b.climbing;
    const glm::vec3 feet = b.feet;
    const float yaw = b.yaw;
    const glm::mat4 xf = glm::rotate(glm::translate(glm::mat4(1.0f), feet), glm::radians(m_modelYaw - yaw), glm::vec3(0, 1, 0));
    m_models->setTransform(r.model, xf);

    // The state machine: the rock, or khy::Locomotion's state.
    using LS = khy::Locomotion::State;
    const int cur = a.current();
    if (climbing) {
        const int want = b.mantle && b.mantleProgress > 0.45f ? m_stTop : m_stHang;
        if (cur != want) a.play(want, 0.15f);
    } else {
        const LS st = b.loco;
        if (b.jumped) a.play(m_stJump, 0.08f, true);
        if (st == LS::Ground) {
            if (b.landed && b.fallHeight > 0.6f) a.play(m_stLand, 0.06f);
            const bool landing = a.current() == m_stLand && !a.finished();
            const bool jumping = a.current() == m_stJump && a.stateTime() < 0.2f;
            if (!landing && !jumping && a.current() != m_stMove) a.play(m_stMove, 0.2f);
        } else if (st == LS::Hang) {
            if (cur != m_stHang) a.play(m_stHang, 0.12f);
        } else if (cur == m_stJump && a.finished()) {
            a.play(m_stFall, 0.15f);
        } else if (cur != m_stJump && cur != m_stFall && b.stateTime > 0.15f) {
            a.play(m_stFall, 0.2f);
        }
    }
    a.setParameter(b.groundSpeed);
    a.update(dt);

    std::vector<glm::mat4>* locals = m_models->boneLocals(r.model);
    if (!locals) return;
    khy::Pose pose = a.pose();
    const glm::mat4 inv = glm::inverse(xf);
    auto model = [&](const glm::vec3& p) { return glm::vec3(inv * glm::vec4(p, 1.0f)); };
    const float k = 1.0f - std::exp(-12.0f * dt);

    // Feet on the ground when walking about.
    const bool ground = !climbing && b.loco == LS::Ground;
    r.footWeight += ((ground ? 1.0f : 0.0f) - r.footWeight) * k;
    auto groundQuery = [&](const glm::vec3& from, glm::vec3& hit, glm::vec3& normal) {
        const glm::vec3 start = glm::vec3(xf * glm::vec4(from, 1.0f));
        const khy::RigidWorld::RayHit h = w.raycast(start, glm::vec3(0, -1, 0), 1.2f);
        if (!h.hit || h.normal.y < 0.5f) return false;
        hit = model(h.point);
        normal = glm::normalize(glm::mat3(inv) * h.normal);
        return true;
    };
    if (r.feet.valid() && r.footWeight > 0.01f) r.feet.apply(m_rigData, pose, khy::FootPlacer::SurfaceQuery(groundQuery), dt, r.footWeight);

    // On the rock: hands on their holds (or on their way), feet on theirs
    // (khy/HoldClimbPose.h); in Locomotion's ledge hang, the hands on the edge.
    khy::HoldClimbInput h;
    h.climbing = climbing;
    h.ledgeHang = !climbing && b.loco == LS::Hang;
    h.mantle = b.mantle ? b.mantleProgress : 0.0f;
    h.in = b.in;
    h.hips = b.hips;
    for (int s = 0; s < 2; ++s) {
        h.grip[s] = b.grip[s];
        h.normal[s] = b.normal[s];
        h.closed[s] = b.closed[s];
        h.onRock[s] = b.onRock[s];
        h.held[s] = b.held[s];
        h.holdKind[s] = b.holdKind[s];
        h.holdSize[s] = b.holdSize[s];
        h.foot[s] = b.foot[s];
    }
    h.fingerTilt = m_climbSettings.fingerTilt;
    h.shoulderHalf = m_climbSettings.shoulderHalf;
    h.kneeClear = kKneeClear;
    h.intoRock = [&](const glm::vec3& p) {
        const glm::vec3 q = toWall(r, p);
        return c.wall().surfaceZ(q.x, q.y) - q.z;
    };
    khy::applyHoldClimb(m_rigData, m_climbRig, r.hold, pose, xf, h, dt);
    // How well the hands sit on their holds: the knuckles against the
    // point the climber holds (logged by the KHY_CLIMB_QUIT report).
    if (climbing && !r.remote && r.hold.armWeight > 0.98f) {
        const std::vector<glm::mat4> final = khy::poseToModel(m_rigData, pose);
        for (int s = 0; s < 2; ++s) {
            const int hold = c.handHold(s), knuckle = m_climbRig.hand[s].middleKnuckle;
            if (hold < 0 || knuckle < 0 || r.hold.grip[s] < 0.95f || r.hold.handAim[s] < 0.95f) continue;
            const glm::vec3 at = glm::vec3(xf * final[static_cast<size_t>(knuckle)][3]);
            const khy::ClimbHold& hold_ = c.wall().holds()[static_cast<size_t>(hold)];
            const glm::vec3 want = khy::gripOnHold(toWorld(r, c.grip(s)), hold_.normal, hold_.kind, hold_.size, m_climbRig.hands[s].fingerRadius * 1.3f).knuckles;
            const float d = glm::length(at - want);
            r.gripError.worst = std::max(r.gripError.worst, d);
            r.gripError.sum += d;
            ++r.gripError.samples;
        }
    }
    khy::poseToLocals(pose, *locals);
    if (r.personModel)
        if (const khy::PeopleLibrary::Body* body = m_people.body(r.personShown, *m_models, m_baseBody))
            khy::PeopleLibrary::follow(*m_models, r.personModel, *body, *locals, xf);
}

} // namespace climb_race
