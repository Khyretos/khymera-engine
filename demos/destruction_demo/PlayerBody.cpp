#include "PlayerBody.h"
#include "kke/RuntimeFolder.h"

#include "kke/AnimRig.h"
#include "kke/AssetCatalog.h"
#include "kke/KnownPacks.h"
#include "kke/Locomotion.h"
#include "kke/Log.h"

#include <SDL3/SDL.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>

namespace starter {

namespace {

// The Universal Animation Library 2 clips this body plays, when the file is there.
constexpr const char* kUal2Clips[] = { "ClimbUp_1m", "ClimbUp_2m", "SafetyVault", "WallRun_L_Loop", "WallRun_R_Loop" };

// UAL2.fbx next to UAL1, or in a pack folder under it (the download
// unpacks as "Universal Animation Library 2[Source]/Unity/UAL2.fbx").
std::string findUal2(const std::string& dir) {
    if (dir.empty()) return {};
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path direct = fs::path(dir) / "UAL2.fbx";
    if (fs::exists(direct, ec)) return direct.string();
    fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        if (it.depth() > 3) {
            it.disable_recursion_pending();
            continue;
        }
        if (it->path().filename() == "UAL2.fbx" && it->is_regular_file(ec)) return it->path().string();
    }
    return {};
}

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

    // Volume 2: real climb and vault clips, added by bone name.
    std::string ual2 = findUal2(dir);
    if (ual2.empty()) ual2 = kke::findPackFile("Universal Animation Library 2", "UAL2.fbx", exeDir);
    if (!ual2.empty() && std::filesystem::exists(ual2, ec)) {
        try {
            kke::ModelLoadOptions o;
            o.allowNoMeshes = true;
            kke::ModelData more = kke::loadModel(ual2, o);
            std::erase_if(more.animations, [](const kke::ModelAnimation& a) {
                return std::none_of(std::begin(kUal2Clips), std::end(kUal2Clips),
                                    [&](const char* keep) { return a.name.find(keep) != std::string::npos; });
            });
            const size_t added = kke::appendClipsByBoneName(m_rig, more);
            kke::log::get("Player")->info("{}: {} climb, vault and wall-run clips", ual2, added);
        } catch (const std::exception& e) {
            kke::log::get("Player")->warn("{}: {}", ual2, e.what());
        }
    } else {
        kke::log::get("Player")->info("UAL2.fbx not found (assets/animations, or the 'Universal Animation Library 2' pack): "
                                      "climbs and vaults use stand-in poses");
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

void PlayerBody::update(const kke::Locomotion& loco, kke::RigidWorld& world, kke::RigidWorld::CharacterId id, const glm::vec3& feet,
                        bool visible, float dt) {
    if (!m_instance) return;
    m_models->setVisible(m_instance, visible);
    m_models->setTransform(m_instance, glm::rotate(glm::translate(glm::mat4(1.0f), feet), glm::radians(m_modelYaw - loco.facingYaw()),
                                                   glm::vec3(0, 1, 0)));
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
    m_ik.apply(m_rig, pose, m_models->transform(m_instance), ground, velocity, dt);
    kke::poseToLocals(pose, *locals);
}

} // namespace starter
