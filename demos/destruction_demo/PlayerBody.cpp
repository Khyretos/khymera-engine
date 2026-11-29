#include "PlayerBody.h"
#include "kke/AssetWarnings.h"
#include "kke/RuntimeFolder.h"

#include "kke/AnimRig.h"
#include "kke/AssetCatalog.h"
#include "kke/KnownPacks.h"
#include "kke/Locomotion.h"
#include "kke/Log.h"
#include "kke/ProceduralAnim.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>
#include <vector>

namespace starter {

namespace {

// The Universal Animation Library 2 clips this body plays, when the files are there.
constexpr const char* kUal2RootMotionClips[] = { "ClimbUp_1m", "ClimbUp_2m" }; // bakeMantles reads their rise and takes it out
// The vault plays in place here (no motion warping, unlike games/template).
constexpr const char* kUal2InPlaceClips[] = { "SafetyVault", "WallRun_L_Loop", "WallRun_R_Loop", "OverhandThrow" };

} // namespace

PlayerBody::PlayerBody() = default;
PlayerBody::~PlayerBody() = default;

bool PlayerBody::load(kke::ModelModule& models) {
    m_models = &models;
    const char* base = kke::runtimeBasePath();
    const std::string exeDir = base ? base : "";
    const std::string dir = kke::findAssetFolder("assets/animations", { "KKE_ANIMATIONS_DIR" }, exeDir);
    const std::filesystem::path file = dir.empty() ? std::filesystem::path() : std::filesystem::path(dir) / "UAL1_Standard.fbx";
    std::error_code ec;
    if (file.empty() || !std::filesystem::exists(file, ec)) {
        kke::log::get("Player")->info("assets/animations/UAL1_Standard.fbx not found: the player is a block");
        return false;
    }
    m_model = models.load(file.string());
    const kke::ModelData* data = m_model ? models.model(m_model) : nullptr;
    if (!data || data->bones.empty() || data->animations.empty()) return false;
    m_rig.bones = data->bones;
    m_rig.animations = data->animations;
    // The bones the bend and the reach use, by their usual names (any rig's spelling).
    const auto bone = [this](const std::string& want) {
        for (size_t i = 0; i < m_rig.bones.size(); ++i)
            if (kke::canonicalBoneName(m_rig.bones[i].name) == want) return static_cast<int>(i);
        return -1;
    };
    for (int i = 0; i < 3; ++i) m_spine[i] = bone("spine_0" + std::to_string(i + 1));
    for (int side = 0; side < 2; ++side) {
        const std::string s = side == 0 ? "_l" : "_r";
        m_upperArm[side] = bone("upperarm" + s);
        m_lowerArm[side] = bone("lowerarm" + s);
        m_handBone[side] = bone("hand" + s);
    }

    // Volume 2: real climb and vault clips, added by bone name: the climbs
    // and the vault from the root-motion export (UAL2_RM.fbx: the in-place
    // UAL2.fbx has their rise taken out, so a mantle baked from it "does not
    // climb"), wall runs and the throw from UAL2.fbx. As games/template.
    // Looked for on its own: the nearest assets/animations may have UAL1 only (task 138).
    auto addUal2 = [&](const std::string& path, const char* const* keep, size_t count) {
        if (path.empty()) return;
        try {
            kke::ModelLoadOptions o;
            o.allowNoMeshes = true;
            kke::ModelData more = kke::loadModel(path, o);
            std::erase_if(more.animations, [&](const kke::ModelAnimation& a) {
                return std::none_of(keep, keep + count, [&](const char* k) { return a.name.find(k) != std::string::npos; }) ||
                       std::any_of(m_rig.animations.begin(), m_rig.animations.end(), [&](const kke::ModelAnimation& have) { return have.name == a.name; });
            });
            const size_t added = kke::appendClipsByBoneName(m_rig, more);
            kke::log::get("Player")->info("{}: {} clips", path, added);
        } catch (const std::exception& e) {
            kke::log::get("Player")->warn("{}: {}", path, e.what());
        }
    };
    std::string ual2 = kke::findAnimationFile("UAL2.fbx", exeDir);
    if (ual2.empty()) ual2 = kke::findPackFile("Universal Animation Library 2", "UAL2.fbx", exeDir);
    std::string ual2rm; // the one next to UAL2.fbx first: the two come as a pair
    if (!ual2.empty()) {
        const std::filesystem::path next = std::filesystem::path(ual2).parent_path() / "UAL2_RM.fbx";
        if (std::filesystem::exists(next, ec)) ual2rm = next.string();
    }
    if (ual2rm.empty()) ual2rm = kke::findAnimationFile("UAL2_RM.fbx", exeDir);
    if (ual2.empty() && ual2rm.empty()) {
        kke::assetwarn::report("ual2", "UAL2.fbx not found (assets/animations, or the 'Universal Animation Library 2' pack): "
                                       "climbs and vaults use stand-in poses");
    } else {
        if (ual2rm.empty()) kke::log::get("Player")->warn("UAL2_RM.fbx not found next to {}: its in-place climbs have no rise to follow", ual2);
        addUal2(ual2rm.empty() ? ual2 : ual2rm, kUal2RootMotionClips, std::size(kUal2RootMotionClips));
        addUal2(ual2.empty() ? ual2rm : ual2, kUal2InPlaceClips, std::size(kUal2InPlaceClips));
    }

    m_set = std::make_unique<kke::AnimationSet>(m_rig);
    bakeMantles(); // before the player exists: baking edits the clips
    m_player = std::make_unique<kke::AnimPlayer>(*m_set);
    kke::AnimPlayer& p = *m_player;

    // One number, the speed, blends standing, walking, jogging and
    // sprinting (Locomotion's speeds, so the feet never slide); the mixer
    // keeps its phase when the weights move (no catching-up feet).
    const kke::Locomotion::Settings speeds;
    m_move = p.linearMixer("move", { { "Idle_Loop", 0.0f },
                                     { "Walk_Loop", speeds.walkSpeed },
                                     { "Jog_Fwd_Loop", speeds.runSpeed },
                                     { "Sprint_Loop", speeds.sprintSpeed } });
    m_jump = clip("Jump_Start", false);
    m_fall = clip("Jump_Loop", true);
    m_land = clip("Jump_Land", false);
    if (m_jump) m_jump->speed = 2.0f;
    if (m_land) m_land->speed = 1.8f;
    // Stand-ins without UAL2: the tucked jump for vaults, the take-off reach for climbs.
    m_vaultStandIn = p.clipState(p.findClip("Jump_Loop"), "vault_standin");
    m_climbStandIn = p.clipState(p.findClip("Jump_Start"), "climb_standin");
    m_vault = clip("SafetyVault", false);
    m_wallRunL = clip("WallRun_L_Loop", true);
    m_wallRunR = clip("WallRun_R_Loop", true);
    for (int t = 0; t < 3; ++t) {
        const std::string& name = m_mantles->get(static_cast<kke::MantleType>(t)).clip;
        const int c = m_realMantle[t] ? p.findClip(name) : -1;
        m_mantleState[t] = c >= 0 ? p.clipState(c, std::string("mantle_") + kke::mantleTypeName(static_cast<kke::MantleType>(t))) : nullptr;
    }
    // The arms' layer: guns held low or aimed (Pistol_Aim_* blended by the
    // camera's pitch), a shot's kick, a throw, a press. From the spine up,
    // so the legs keep walking.
    m_gunLow = clip("Pistol_Idle_Loop", true);
    m_gunAim = p.linearMixer("gun_aim", { { "Pistol_Aim_Down", -45.0f }, { "Pistol_Aim_Neutral", 0.0f }, { "Pistol_Aim_Up", 45.0f } });
    m_shoot = clip("Pistol_Shoot", false);
    m_throw = p.findClip("OverhandThrow") >= 0 ? clip("OverhandThrow", false) : clip("Spell_Simple_Shoot", false);
    m_place = clip("Interact", false);
    if (m_shoot) m_shoot->speed = 1.6f;
    if (m_throw) m_throw->speed = 1.4f;
    if (m_place) m_place->speed = 1.5f;
    p.layer(1).mask = kke::boneMask(m_rig, { "spine_01" });
    p.layer(1).setWeight(0.0f);
    // Clips posed from Locomotion's progress don't run on their own.
    for (kke::AnimState* s : { m_vaultStandIn, m_climbStandIn, m_vault, m_mantleState[0], m_mantleState[1], m_mantleState[2] })
        if (s) s->speed = 0.0f;
    if (m_move) {
        kke::AnimPlay now;
        now.fade = 0.0f;
        p.play(*m_move, now);
    }

    m_ik = kke::CharacterIk(m_rig, data);
    const glm::vec3 fwd = kke::modelForward(m_rig);
    m_modelYaw = 180.0f - glm::degrees(std::atan2(fwd.x, fwd.z));
    m_instance = models.spawn(m_model);
    return true;
}

kke::AnimState* PlayerBody::clip(const char* name, bool loop) {
    const int c = m_player->findClip(name);
    if (c < 0) return nullptr;
    kke::AnimState* s = m_player->clipState(c);
    if (s) s->loop = loop;
    return s;
}

// ALS mantles from the clips: each one's pelvis path becomes its curve
// (kke::bakeMantle) and the clip plays in place, the body carrying it.
// A type without its clip keeps the hand-made curve.
void PlayerBody::bakeMantles() {
    kke::MantleSet set = kke::MantleSet::defaults();
    int pelvis = -1;
    for (size_t b = 0; b < m_rig.bones.size() && pelvis < 0; ++b)
        if (kke::canonicalBoneName(m_rig.bones[b].name) == "pelvis") pelvis = static_cast<int>(b);
    auto bake = [&](kke::MantleType type) {
        kke::MantleAsset& a = set.get(type);
        const int c = m_set->find(a.clip);
        if (c < 0 || pelvis < 0) return;
        const kke::MantleBake b = kke::bakeMantle(*m_set, m_rig, c, pelvis, true);
        if (!b.ok) {
            kke::log::get("Player")->warn("mantle {}: {} ({}), the hand-made curve stays", kke::mantleTypeName(type), b.why, a.clip);
            return;
        }
        // Keep the type's own height range; the curve, offsets and clip are the clip's.
        const float lowH = a.lowHeight, highH = a.highHeight, rateLow = a.lowPlayRate;
        a = b.asset;
        a.lowHeight = lowH;
        a.highHeight = highH;
        a.lowPlayRate = rateLow;
        a.lowStartPosition = a.highStartPosition = 0.0f;
        a.fitStartPositions();
        m_realMantle[static_cast<int>(type)] = true;
        kke::log::get("Player")->info("mantle {}: {} rises {:.2f} m, in {:.2f} m, {:.2f} s", kke::mantleTypeName(type), a.clip, b.rise,
                                      b.forward, a.curve.length());
    };
    bake(kke::MantleType::Low);
    bake(kke::MantleType::High);
    // The falling catch uses the high clip (already baked and in place).
    if (m_realMantle[static_cast<int>(kke::MantleType::High)]) {
        const kke::MantleAsset catchDefaults = set.fallingCatch;
        set.fallingCatch = set.high;
        set.fallingCatch.lowHeight = catchDefaults.lowHeight;
        set.fallingCatch.lowPlayRate = catchDefaults.lowPlayRate;
        set.fallingCatch.blendIn = catchDefaults.blendIn;
        set.fallingCatch.lowStartPosition = set.fallingCatch.highStartPosition = 0.0f;
        set.fallingCatch.fitStartPositions();
        m_realMantle[static_cast<int>(kke::MantleType::FallingCatch)] = true;
    }
    m_mantles = std::make_shared<const kke::MantleSet>(std::move(set));
}

void PlayerBody::setUpper(Upper u, float pitchDegrees) {
    if (!m_player) return;
    kke::AnimPlayer& p = *m_player;
    m_pitch = pitchDegrees;
    if (m_gunAim) m_gunAim->setParameter(std::clamp(pitchDegrees, -45.0f, 45.0f));
    m_upper = u;
    if (m_once && !m_once->isFinished()) return; // a shot or a throw finishes first
    m_once = nullptr;
    kke::AnimState* want = u == Upper::GunLow ? m_gunLow : u == Upper::GunAim ? m_gunAim : nullptr;
    kke::AnimLayer& arms = p.layer(1);
    if (!want) {
        // Started once (each new start would fade from where it is: it would never get there).
        if (m_armsTarget != 0.0f) arms.fadeTo(0.0f, 0.15f);
        m_armsTarget = 0.0f;
        return;
    }
    if (arms.current() != want || m_armsTarget != 1.0f) {
        kke::AnimPlay how;
        how.layer = 1;
        how.fade = 0.12f;
        p.play(*want, how);
        arms.fadeTo(1.0f, 0.12f);
        m_armsTarget = 1.0f;
    }
}

void PlayerBody::playOnce(Once what) {
    if (!m_player) return;
    kke::AnimState* s = what == Once::Shoot ? m_shoot : what == Once::Throw ? m_throw : m_place;
    if (!s) return;
    kke::AnimPlay how;
    how.layer = 1;
    how.fade = what == Once::Shoot ? 0.04f : 0.1f;
    how.startTime = 0.0f;
    m_player->play(*s, how);
    m_player->layer(1).fadeTo(1.0f, 0.06f);
    m_armsTarget = 1.0f;
    m_once = s;
}

void PlayerBody::hand(int side, const glm::vec3& point, const std::optional<glm::vec3>& elbow, const std::optional<glm::quat>& rotation) {
    m_ik.hand(side == 0 ? kke::CharacterIk::Left : kke::CharacterIk::Right, point, elbow, rotation);
}

void PlayerBody::update(const kke::Locomotion& loco, kke::RigidWorld& world, kke::RigidWorld::CharacterId id, const glm::vec3& feet,
                        bool visible, float dt) {
    if (!m_instance) return;
    m_models->setVisible(m_instance, visible);
    m_toWorld = glm::rotate(glm::translate(glm::mat4(1.0f), feet), glm::radians(m_modelYaw - loco.facingYaw()), glm::vec3(0, 1, 0));
    m_models->setTransform(m_instance, m_toWorld);
    // A shot or a throw that has finished hands the arms back.
    if (m_once && m_once->isFinished()) {
        m_once = nullptr;
        const Upper u = m_upper;
        m_upper = Upper::None;
        setUpper(u, m_pitch); // where it was aiming, not level for a frame
    }
    animate(loco, dt);
    m_player->update(dt);
    pose(loco, world, id, dt);
}

// What plays: Locomotion's state picks it, AnimPlayer fades between them.
void PlayerBody::animate(const kke::Locomotion& loco, float) {
    using State = kke::Locomotion::State;
    kke::AnimPlayer& p = *m_player;
    auto play = [&p](kke::AnimState* s, float fade, bool restart = false) {
        if (!s) return;
        kke::AnimPlay how;
        how.fade = fade;
        if (restart) how.startTime = 0.0f;
        p.play(*s, how);
    };
    kke::AnimState* cur = p.layer(0).current();
    if (loco.jumped()) play(m_jump, 0.08f, true);
    const float progress = loco.traversalProgress();
    switch (loco.state()) {
    case State::Vault: {
        kke::AnimState* v = m_vault ? m_vault : m_vaultStandIn;
        if (cur != v) play(v, 0.08f);
        if (v) v->setNormalizedTime(progress);
        break;
    }
    case State::Climb:
        if (loco.mantling() && m_mantleState[static_cast<int>(loco.mantle().type())]) {
            // ALS: the clip at the mantle's own time; the body follows the same curve.
            kke::AnimState* s = m_mantleState[static_cast<int>(loco.mantle().type())];
            if (cur != s) play(s, 0.1f);
            s->setTime(loco.mantle().clipTime());
        } else if (m_climbStandIn) {
            if (cur != m_climbStandIn) play(m_climbStandIn, 0.1f);
            m_climbStandIn->setNormalizedTime(std::min(progress, 0.7f));
        }
        break;
    case State::Ladder: // on a ladder: the hang's pose (no ladder clip yet, as in the showcase)
    case State::Hang:
        if (m_climbStandIn) {
            if (cur != m_climbStandIn) play(m_climbStandIn, 0.12f);
            m_climbStandIn->setNormalizedTime(0.35f);
        }
        break;
    case State::WallRun: {
        kke::AnimState* w = loco.wallRunSide() > 0.0f ? m_wallRunR : m_wallRunL;
        if (!w) w = m_move;
        if (cur != w) play(w, 0.12f);
        break;
    }
    case State::Air:
    case State::Leap:
        if (cur == m_jump && m_jump && m_jump->isFinished()) play(m_fall, 0.15f);
        // Walked off an edge (not a jump): fall after a moment.
        else if (cur != m_jump && cur != m_fall && loco.stateTime() > 0.15f) play(m_fall, 0.2f);
        break;
    case State::Ground: {
        if (loco.landed() && loco.fallHeight() > 0.6f) play(m_land, 0.06f, true);
        cur = p.layer(0).current();
        const bool landing = cur == m_land && m_land && !m_land->isFinished() && loco.groundSpeed() < 1.0f;
        const bool jumping = cur == m_jump && m_jump && m_jump->time() < 0.2f;
        if (!landing && !jumping && cur != m_move) play(m_move, loco.landed() ? 0.12f : 0.2f);
        break;
    }
    }
    if (m_move) m_move->setParameter(loco.groundSpeed()); // the measured speed: the legs match the ground, in turns too
}

// The clip is the base; CharacterIk puts the feet (and, for stand-in
// poses, the hands) where the world says they are and leans the body.
void PlayerBody::pose(const kke::Locomotion& loco, kke::RigidWorld& world, kke::RigidWorld::CharacterId id, float dt) {
    std::vector<glm::mat4>* locals = m_models->boneLocals(m_instance);
    if (!locals) return;
    using State = kke::Locomotion::State;
    kke::Pose pose = m_player->pose();
    const State st = loco.state();
    const float progress = loco.traversalProgress();
    auto ground = [&world](const glm::vec3& from, glm::vec3& hit, glm::vec3& normal) {
        const kke::RigidWorld::RayHit h = world.raycast(from, glm::vec3(0, -1, 0), 1.2f);
        if (!h.hit || h.normal.y < 0.5f) return false;
        hit = h.point;
        normal = h.normal;
        return true;
    };
    const bool realMantle = loco.mantling() && m_mantleState[static_cast<int>(loco.mantle().type())] != nullptr;
    m_ik.feetOnGround(st == State::Ground || (st == State::Climb && progress > (realMantle ? 0.9f : 0.75f)));
    // Hands on the top edge while going over it, unless a real clip does it.
    const bool standInVault = st == State::Vault && !m_vault && progress < 0.45f;
    const bool standInClimb = st == State::Climb && !realMantle && progress < 0.7f;
    if (standInVault || standInClimb || st == State::Hang) {
        const kke::Locomotion::Obstacle& o = loco.lastObstacle();
        const glm::vec3 in = -o.normal;
        const glm::vec3 side(in.z, 0.0f, -in.x);
        const glm::vec3 grip = st == State::Hang ? loco.hangEdge() : glm::vec3(o.face.x, o.target.y, o.face.z);
        const glm::vec3 edge(grip.x + in.x * 0.08f, grip.y + 0.02f, grip.z + in.z * 0.08f);
        // Left hand to the character's left (-side seen facing the wall).
        for (int i = 0; i < 2; ++i) {
            const float s = i == kke::CharacterIk::Left ? 1.0f : -1.0f;
            const glm::vec3 hand = edge + side * (0.22f * s);
            m_ik.hand(static_cast<kke::CharacterIk::Side>(i), hand, hand - in * 0.3f + side * (0.35f * s) - glm::vec3(0, 0.5f, 0));
        }
    }
    const glm::vec3 velocity = st == State::Ground || st == State::Air ? world.characterVelocity(id) : glm::vec3(0.0f);
    // Bent over from the waist (a breaker's handles): spread over the
    // spine, each bone turned round the body's right, forward.
    m_bendDrawn = 0.0f;
    if (std::fabs(m_bend) > 0.01f && m_spine[0] >= 0) {
        std::vector<glm::mat4> bonesNow = kke::poseToModel(m_rig, pose);
        const glm::vec3 axis = glm::normalize(glm::transpose(glm::mat3(m_toWorld)) * m_bendRight); // m_toWorld: a turn and a move
        int n = 0;
        for (int b : m_spine) n += b >= 0 ? 1 : 0;
        const glm::quat turn = glm::angleAxis(-glm::radians(m_bend) / static_cast<float>(n), axis);
        for (int b : m_spine) {
            if (b < 0) continue;
            const int parent = m_rig.bones[static_cast<size_t>(b)].parent;
            const glm::quat parentW = parent >= 0 ? glm::quat_cast(glm::mat3(bonesNow[static_cast<size_t>(parent)])) : glm::quat(1, 0, 0, 0);
            const glm::quat boneW = glm::quat_cast(glm::mat3(bonesNow[static_cast<size_t>(b)]));
            pose[static_cast<size_t>(b)].r = glm::normalize(glm::inverse(parentW) * turn * boneW);
            kke::updateModelBelow(m_rig, pose, b, bonesNow);
        }
        m_bendDrawn = m_bend;
    }
    // What the hands hold, placed from the clip's pose (a gun in the right
    // palm), and the hands put on it (the left on a rifle's handguard).
    if (beforeIk) beforeIk(kke::poseToModel(m_rig, pose), m_toWorld);
    m_ik.apply(m_rig, pose, m_toWorld, ground, velocity, dt);
    if (afterIk) afterIk(m_rig, pose, m_toWorld);
    kke::poseToLocals(pose, *locals);
    m_bones = kke::poseToModel(m_rig, pose);
}

glm::vec3 PlayerBody::bendPivot() const {
    const int b = m_spine[0] >= 0 ? m_rig.bones[static_cast<size_t>(m_spine[0])].parent : -1;
    const int at = b >= 0 ? b : m_spine[0];
    if (at < 0 || size_t(at) >= m_bones.size()) return glm::vec3(m_toWorld[3]) + glm::vec3(0.0f, 1.0f, 0.0f);
    return glm::vec3(m_toWorld * m_bones[static_cast<size_t>(at)][3]);
}

glm::vec3 PlayerBody::shoulder(int side) const {
    const int b = m_upperArm[side & 1];
    if (b < 0 || size_t(b) >= m_bones.size()) return glm::vec3(m_toWorld[3]) + glm::vec3(0.0f, 1.45f, 0.0f);
    return glm::vec3(m_toWorld * m_bones[static_cast<size_t>(b)][3]);
}

float PlayerBody::armLength(int side) const {
    const int u = m_upperArm[side & 1], l = m_lowerArm[side & 1], h = m_handBone[side & 1];
    if (u < 0 || l < 0 || h < 0 || size_t(std::max({ u, l, h })) >= m_bones.size()) return 0.55f;
    const auto at = [this](int b) { return glm::vec3(m_toWorld * m_bones[static_cast<size_t>(b)][3]); };
    return glm::length(at(l) - at(u)) + glm::length(at(h) - at(l));
}

} // namespace starter
