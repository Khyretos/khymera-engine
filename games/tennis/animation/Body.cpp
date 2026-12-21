// The people (Body.h): the UAL mannequin with its walk, jog and sprint
// clips (UAL 2's side steps and cheers when there), a racket in the right
// hand and procedural swings: two-bone IK takes the racket hand along a
// path through the ball, so every shot meets the ball where it is.

#include "Body.h"
#include "Court.h"
#include "khy/Mannequin.h"
#include "khy/AssetWarnings.h"
#include "khy/RuntimeFolder.h"

#include "khy/AnimRig.h"
#include "khy/Application.h"
#include "khy/AssetCatalog.h"
#include "khy/Log.h"
#include "khy/ProceduralAnim.h"
#include "khy/SphereImpostors.h"
#include "khy/modules/PhysicsModule.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

namespace tennis {

namespace fs = std::filesystem;

namespace {

// The arm's limits for a player's arms (199b round 2). The engine caps the collarbone's lift at 25 deg
// (ArmLimits::shoulderLiftMax, CB 15 Dec: a hang clip pushed the shoulders into the head). A serve meets the ball
// at full reach overhead, and the cap held its shoulder low: on Windows 149e44c85 the kick serve met the ball 18.4 cm
// and the flat serve 27.6 cm off the face's middle (5.7 and 12.9 cm on 61bc88178, before the cap). A player's
// collarbone lifts as far as the girdle's shrug takes it, as before. KHY_SHOULDER_LIFT_MAX=25 puts the cap back (A/B).
khy::ArmLimits playerArmLimits() {
    khy::ArmLimits l;
    l.shoulderLiftMax = 0.0f; // 0: no cap
    return l;
}

// Task 199b: the shaft's lie in the strings' plane near contact (Body::pose).
constexpr float kLieSteps[] = { -30.0f, -10.0f, 10.0f, 30.0f }; // degrees tried each frame round last frame's lie
constexpr float kLieMost = 90.0f;                 // degrees from the stroke's own lie, at most
constexpr float kLieGoodEnough = 3.0f;            // score (degrees) under which the stroke's own lie is kept untried
constexpr float kLieBetterBy = 0.5f;              // a new lie must beat the kept one by this much (no flicker between equals)
constexpr float kLieMissDegreesPerMetre = 200.0f; // the score: face degrees off the shot + 2 per cm the strings' middle is off the ball
constexpr float kLieReturn = 240.0f;              // degrees a second back to the stroke's own lie, out of the contact window
// 199b r3: the racket carried between points, the shaft's way from the hand: this much forward, this much down.
constexpr float kCarryForward = 0.8f;
constexpr float kCarryDown = 0.6f;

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

// A box turned about Z (the racket's face normal): for the frame's ring.
void appendTiltedBox(const glm::vec3& center, const glm::vec3& half, float angle, const glm::vec3& color, std::vector<khy::Vertex>& v,
                     std::vector<uint32_t>& idx) {
    const size_t first = v.size();
    appendBox(glm::vec3(0.0f), half, color, v, idx);
    const float c = std::cos(angle), s = std::sin(angle);
    for (size_t i = first; i < v.size(); ++i) {
        glm::vec3& p = v[i].position;
        glm::vec3& n = v[i].normal;
        p = glm::vec3(c * p.x - s * p.y, s * p.x + c * p.y, p.z) + center;
        n = glm::vec3(c * n.x - s * n.y, s * n.x + c * n.y, n.z);
    }
}

// The strings' look: 2.5 mm ribbons, a pale synthetic gut.
void uploadStrings(const StringLayout& layout, const std::vector<glm::vec3>& points, khy::DynamicMeshRenderer& mesh) {
    std::vector<khy::Vertex> v;
    std::vector<uint32_t> idx;
    layout.mesh(points, 0.0025f, glm::vec3(0.93f, 0.92f, 0.82f), v, idx);
    mesh.upload(v, idx);
}

// Body frame (x right, y up, z forward) -> the mannequin's model space.
struct Frame {
    glm::vec3 right, up{ 0.0f, 1.0f, 0.0f }, fwd;
    glm::vec3 toModel(const glm::vec3& b) const { return right * b.x + up * b.y + fwd * b.z; }
};

glm::quat rotationOf(const glm::mat4& m) {
    const glm::mat3 r(glm::normalize(glm::vec3(m[0])), glm::normalize(glm::vec3(m[1])), glm::normalize(glm::vec3(m[2])));
    return glm::normalize(glm::quat_cast(r));
}

// Turns a bone by `q` (model space), children and all. `world` is
// poseToModel(pose), kept so (khy::updateModelBelow).
void turnBone(const khy::ModelData& rig, khy::Pose& pose, int bone, const glm::quat& q, std::vector<glm::mat4>& world) {
    if (bone < 0 || static_cast<size_t>(bone) >= pose.size()) return;
    const int parent = rig.bones[static_cast<size_t>(bone)].parent;
    glm::quat parentRot(1.0f, 0.0f, 0.0f, 0.0f);
    if (parent >= 0) parentRot = rotationOf(world[static_cast<size_t>(parent)]);
    pose[static_cast<size_t>(bone)].r = glm::normalize(glm::inverse(parentRot) * q * parentRot * pose[static_cast<size_t>(bone)].r);
    khy::updateModelBelow(rig, pose, bone, world);
}

// A stroke's body: the hips drop by `crouch` m (the knees bend, the feet
// stay where they are) and the shoulders turn `twist` degrees toward the
// racket side, a third of it in the hips.
// `world` is poseToModel(pose) on the way in and out (khy::updateModelBelow).
void bendAndTurn(const Rig& r, khy::Pose& pose, const glm::vec3& up, const glm::vec3& fwd, const glm::vec3& right, float crouch, float twist,
                 std::vector<glm::mat4>& world) {
    const khy::ModelData& rig = r.data();
    const int pelvis = r.pelvis();
    if (pelvis < 0 || (std::abs(crouch) < 1e-3f && std::abs(twist) < 0.1f)) return;
    const bool legs = r.leg(0).valid() && r.leg(1).valid();
    glm::vec3 feet[2]{};
    if (legs)
        for (int side = 0; side < 2; ++side) feet[side] = glm::vec3(world[static_cast<size_t>(r.leg(side).end)][3]);
    const int parent = rig.bones[static_cast<size_t>(pelvis)].parent;
    const glm::mat4 parentM = parent >= 0 ? world[static_cast<size_t>(parent)] : glm::mat4(1.0f); // before anything turned
    if (std::abs(twist) > 0.1f) {
        const glm::vec3 axis = glm::normalize(glm::cross(fwd, right)); // turns forward toward the right
        const float a = glm::radians(twist);
        turnBone(rig, pose, pelvis, glm::angleAxis(a * 0.3f, axis), world);
        for (int s = 0; s < 3; ++s) turnBone(rig, pose, r.spine(s), glm::angleAxis(a * 0.7f / 3.0f, axis), world);
    }
    if (std::abs(crouch) > 1e-3f) {
        pose[static_cast<size_t>(pelvis)].t += glm::vec3(glm::inverse(parentM) * glm::vec4(-up * crouch, 0.0f));
        khy::updateModelBelow(rig, pose, pelvis, world);
    }
    // The feet stay where they were (the hips turned and dropped above them).
    if (legs)
        for (int side = 0; side < 2; ++side) {
            const glm::vec3 knee = feet[side] + up * 0.5f + fwd * 0.6f + right * (side == 0 ? -0.15f : 0.15f);
            khy::solveTwoBone(rig, pose, r.leg(side), feet[side], knee, 1.0f, world);
        }
}

} // namespace

// ------------------------------------------------------------------ Rig

Rig::Rig(khy::Application& app) : m_app(app) {
    // The fallback body: a torso and a dark visor on the front (-Z).
    std::vector<khy::Vertex> v;
    std::vector<uint32_t> idx;
    appendBox({ 0.0f, 0.9f, 0.0f }, { 0.25f, 0.9f, 0.18f }, glm::vec3(0.8f), v, idx);
    appendBox({ 0.0f, 1.55f, -0.18f }, { 0.18f, 0.07f, 0.03f }, glm::vec3(0.1f), v, idx);
    m_block = std::make_unique<khy::DynamicMeshRenderer>(app);
    m_block->upload(v, idx);

    // The racket, grip at the origin, shaft along +Y, strings facing +Z:
    // a 69 cm frame with an oval head.
    v.clear();
    idx.clear();
    const glm::vec3 grip(0.12f, 0.12f, 0.14f), frame(0.9f, 0.9f, 0.92f), accent(0.85f, 0.2f, 0.15f);
    appendBox({ 0.0f, 0.1f, 0.0f }, { 0.016f, 0.1f, 0.013f }, grip, v, idx);
    appendTiltedBox({ -0.045f, 0.245f, 0.0f }, { 0.008f, 0.06f, 0.009f }, 0.45f, accent, v, idx);
    appendTiltedBox({ 0.045f, 0.245f, 0.0f }, { 0.008f, 0.06f, 0.009f }, -0.45f, accent, v, idx);
    const glm::vec2 centre(0.0f, 0.46f), radii(0.125f, 0.165f);
    constexpr int kSegments = 20;
    for (int i = 0; i < kSegments; ++i) {
        const float a0 = 6.2831853f * static_cast<float>(i) / kSegments, a1 = 6.2831853f * static_cast<float>(i + 1) / kSegments;
        const glm::vec2 p0 = centre + radii * glm::vec2(std::cos(a0), std::sin(a0));
        const glm::vec2 p1 = centre + radii * glm::vec2(std::cos(a1), std::sin(a1));
        const glm::vec2 mid = (p0 + p1) * 0.5f, d = p1 - p0;
        appendTiltedBox({ mid.x, mid.y, 0.0f }, { 0.5f * glm::length(d) + 0.004f, 0.009f, 0.011f }, std::atan2(d.y, d.x), frame, v, idx);
    }
    m_racket = std::make_unique<khy::DynamicMeshRenderer>(app);
    m_racket->upload(v, idx);
    m_strings.centre = centre;
    m_strings.radii = radii * 0.93f;
    m_strings.build();
    m_stringsMesh = std::make_unique<khy::DynamicMeshRenderer>(app);
    uploadStrings(m_strings, m_strings.points, *m_stringsMesh);
    makeRacketItem();
}

Rig::~Rig() = default;

void Rig::makeRacketItem() {
    // Grips in our racket frame (shaft +Y, strings +Z). The right palm
    // holds the handle 8-9 cm up from the butt, turned 40 degrees round the
    // handle from the strings' way (a semi-western forehand grip, task 199b):
    // with the palm square to the strings (eastern) the forearm and wrist
    // ran out of turn on drives in front of the body and the face met the
    // ball 27 degrees off the shot on average (KHY_TENNIS_SWINGLOG, same
    // rally: 0 deg 27.3, 25 deg 16.6, 40 deg 11.9, 55 deg 7.6 but flats,
    // slices and backhands worse). The left hand holds it with
    // its palm the other way, above the right (a two-handed backhand) or
    // at the throat.
    khy::Equippable& r = m_racketItem;
    r = khy::Equippable{};
    r.name = "tennis racket";
    r.slots = khy::kBothHands;
    const glm::mat4 flip = glm::rotate(glm::mat4(1.0f), glm::pi<float>(), glm::vec3(0, 1, 0));
    constexpr float kForehandGripTurn = 40.0f; // degrees round the handle (see above)
    r.grips.push_back({ "main", glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.035f, 0.0f)) * glm::rotate(glm::mat4(1.0f), glm::radians(kForehandGripTurn), glm::vec3(0, 1, 0)),
                        0.016f, 0.05f });
    r.grips.push_back({ "support", glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.125f, 0.0f)) * flip, 0.016f, 0.045f });
    r.grips.push_back({ "throat", glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, m_strings.centre.y - m_strings.radii.y - 0.06f, 0.0f)) * flip, 0.02f, 0.03f });
    m_supportGrip = r.grip("support");
    m_racketStrike.kind = khy::StrikeKind::Face;
    m_racketStrike.bothSides = true;
    m_racketStrike.from = (m_strings.centre.y - m_strings.radii.y) / (m_strings.centre.y + m_strings.radii.y);
    m_racketStrike.to = 1.0f;
    m_throatGrip = r.grip("throat");
    // Its shape: the shaft, and the head's rim as a ring of capsules (the
    // head is flat: one big ball round it would push the arm away from
    // nothing).
    const glm::vec2 c = m_strings.centre, rad = m_strings.radii / 0.93f;
    r.shape.push_back({ { 0.0f, -0.05f, 0.0f }, { 0.0f, c.y - rad.y, 0.0f }, 0.016f });
    constexpr int kRim = 8;
    for (int i = 0; i < kRim; ++i) {
        const float a0 = 6.2831853f * static_cast<float>(i) / kRim, a1 = 6.2831853f * static_cast<float>(i + 1) / kRim;
        r.shape.push_back({ glm::vec3(c + rad * glm::vec2(std::cos(a0), std::sin(a0)), 0.0f), glm::vec3(c + rad * glm::vec2(std::cos(a1), std::sin(a1)), 0.0f), 0.012f });
    }
    // Down the middle of the strings, so nothing passes through the bed.
    r.shape.push_back({ glm::vec3(c.x, c.y - rad.y * 0.8f, 0.0f), glm::vec3(c.x, c.y + rad.y * 0.8f, 0.0f), 0.012f });
}

bool Rig::load(khy::ModelModule& models) {
    const char* base = khy::runtimeBasePath();
    const khy::MannequinFiles files = khy::findMannequinFiles(base ? base : "");
    const std::string& ual1 = files.standard;
    if (ual1.empty()) {
        khy::log::get("Tennis")->info("animation library not found (assets/animations/UAL1_Standard.fbx): the people are blocks");
        return false;
    }
    const khy::ModelModule::ModelId loaded = models.load(ual1);
    const khy::ModelData* d = loaded ? models.model(loaded) : nullptr;
    if (!d || d->bones.empty() || d->animations.empty()) return false;
    // A light grey copy takes each person's colour (the tint multiplies);
    // the joints stay dark.
    m_base = *d;
    m_people.scan("Tennis");
    khy::ModelData grey = *d;
    for (khy::ModelMaterial& m : grey.materials) m.baseColor = m.name.find("Joint") != std::string::npos ? glm::vec3(0.12f) : glm::vec3(0.78f);
    m_model = models.add(std::move(grey), "tennis/person");
    d = models.model(m_model);
    m_rig = khy::ModelData{};
    m_rig.bones = d->bones;
    m_rig.animations = d->animations;
    // UAL 2 (side steps, cheers): next to UAL 1, or the pack in the asset folder.
    m_sideSteps = khy::appendMissingClips(m_rig, files.ual2, "Tennis");
    if (!m_sideSteps)
        khy::assetwarn::report("ual2", std::string("UAL2.fbx not found: players turn to run sideways instead of side-stepping (stand-in poses); ") +
                                           khy::assetwarn::kGetUal2);
    m_set = std::make_unique<khy::AnimationSet>(m_rig);
    m_arm[0] = khy::findChain(m_rig, "upperarm_l", "lowerarm_l", "hand_l");
    m_arm[1] = khy::findChain(m_rig, "upperarm_r", "lowerarm_r", "hand_r");
    m_human[0] = khy::makeHumanArm(m_rig, m_arm[0], m_arm[1]);
    m_human[1] = khy::makeHumanArm(m_rig, m_arm[1], m_arm[0]);
    // The body the arms keep out of, and the palms the racket sits in,
    // from the mannequin's own mesh.
    m_body = khy::BodyShape::fit(*d);
    m_equip = khy::Equipment(*d);
    m_leg[0] = khy::findChain(m_rig, "thigh_l", "calf_l", "foot_l");
    m_leg[1] = khy::findChain(m_rig, "thigh_r", "calf_r", "foot_r");
    m_pelvis = m_rig.findBone("pelvis");
    m_spine[0] = m_rig.findBone("spine_01");
    m_spine[1] = m_rig.findBone("spine_02");
    m_spine[2] = m_rig.findBone("spine_03");
    const glm::vec3 fwd = khy::modelForward(m_rig);
    m_forward = fwd;
    m_modelYaw = 180.0f - glm::degrees(std::atan2(fwd.x, fwd.z));
    return true;
}

bool Rig::loadRacket(khy::ModelModule& models) {
    const char* base = khy::runtimeBasePath();
    const std::string dir = khy::findAssetFolder("assets/synty", { "KHY_ASSETS_DIR" }, base ? base : "");
    if (dir.empty()) return false;
    std::string fbx, atlas;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end; it != end && (fbx.empty() || atlas.empty());
         it.increment(ec)) {
        if (ec) break;
        const std::string file = it->path().filename().string();
        if (file == "SM_Prop_Sport_Tennis_Racket_01.fbx") fbx = it->path().string();
        else if (file == "PolygonShops_Texture_01_A.png") atlas = it->path().string();
    }
    if (fbx.empty()) {
        khy::log::get("Tennis")->info("POLYGON Shops' tennis racket not found under {}: the rackets are drawn from boxes", dir);
        return false;
    }
    khy::ModelData data;
    try {
        khy::ModelLoadOptions o;
        o.fallbackTexture = atlas; // the file names the artist's own .psd
        o.loadAnimations = false;
        data = khy::loadModel(fbx, o);
    } catch (const std::exception& e) {
        khy::log::get("Tennis")->warn("{}: {}", fbx, e.what());
        return false;
    }
    // The model: butt at y -0.16, the strings' middle at y 0.58, 0.97 long.
    // A real racket is 0.67-0.69 m: the hand 5 cm up from the butt, the
    // strings' middle 0.46 m up from the hand.
    constexpr float kScale = 0.689f;
    m_racketAlign = glm::scale(glm::mat4(1.0f), glm::vec3(kScale)) * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.087f, 0.0f));
    // Its strings are a flat see-through sheet (material Sports_Gear_Net):
    // out, the FEMFX strings go where it was, as big as it was.
    for (size_t i = 0; i < data.meshes.size(); ++i) {
        const khy::ModelMesh& m = data.meshes[i];
        if (m.material >= data.materials.size() || data.materials[m.material].name.find("Net") == std::string::npos) continue;
        glm::vec3 lo(1e9f), hi(-1e9f);
        for (const khy::ModelVertex& vx : m.vertices) {
            const glm::vec3 p = glm::vec3(m_racketAlign * glm::vec4(vx.position, 1.0f));
            lo = glm::min(lo, p);
            hi = glm::max(hi, p);
        }
        if (!m.vertices.empty()) {
            m_strings.centre = glm::vec2(0.5f * (lo + hi));
            m_strings.radii = glm::vec2(0.5f * (hi - lo));
            m_strings.build();
            uploadStrings(m_strings, m_strings.points, *m_stringsMesh);
        }
        data.meshes.erase(data.meshes.begin() + static_cast<std::ptrdiff_t>(i));
        break;
    }
    m_racketModel = models.add(std::move(data), fbx);
    if (!m_racketModel) return false;
    m_racketTexture = atlas;
    makeRacketItem();
    khy::log::get("Tennis")->info("racket: {} (strings {:.3f} x {:.3f} m)", fbx, 2.0f * m_strings.radii.x, 2.0f * m_strings.radii.y);
    return true;
}

std::unique_ptr<StringBed> Rig::makeStringBed() {
    // Every hitting racket in a full sport center (10 courts x 4), and some.
    constexpr int kMostBeds = 64;
    if (!m_physics || (m_freeBeds.empty() && m_stringBeds >= kMostBeds)) return nullptr;
    int slot = m_stringBeds;
    if (!m_freeBeds.empty()) {
        slot = m_freeBeds.back();
        m_freeBeds.pop_back();
    } else {
        ++m_stringBeds;
    }
    auto bed = std::make_unique<StringBed>(*m_physics, m_strings, slot);
    if (!bed->valid()) {
        m_freeBeds.push_back(slot);
        return nullptr;
    }
    return bed;
}

khy::ModelModule::ModelId Rig::outfitModel(khy::ModelModule& models, const khy::Outfit& outfit) {
    if (m_base.meshes.empty()) return 0;
    const std::string key = khy::outfitKey(outfit);
    if (const auto it = m_outfits.find(key); it != m_outfits.end()) return it->second;
    const khy::ModelModule::ModelId id = models.add(khy::dressModel(m_base, outfit), "tennis/person/" + key);
    m_outfits[key] = id;
    return id;
}

// ------------------------------------------------------------------ Body

Body::Body(Rig& rig, khy::ModelModule& models, const glm::vec3& tint, bool racket)
    : m_rig(rig), m_models(models), m_hasRacket(racket), m_tint(tint) {
    // Made now, so it has settled into its frame by the first hit.
    if (racket) m_bed = rig.makeStringBed();
    m_equip = rig.equipment();
    if (racket) m_equip.equip(khy::EquipSlot::RightHand, rig.racketItem());
    if (racket && rig.racketModel()) {
        m_racketInstance = models.spawn(rig.racketModel());
        models.setOverlayEnabled(m_racketInstance, false);
        if (!rig.racketTexture().empty()) models.setTextureOverride(m_racketInstance, rig.racketTexture());
    }
    if (!rig.loaded()) return;
    m_instance = models.spawn(rig.model());
    models.setOverlayEnabled(m_instance, false);
    models.setTint(m_instance, tint);
    m_anim = std::make_unique<khy::Animator>(rig.set());
    if (racket) {
        khy::GazeSettings g;
        g.maxTurnRate = 450.0f; // a ball is quick: the head keeps up with it
        g.follow = 14.0f;
        m_gaze = khy::Gaze(rig.data(), g);
    }
    const khy::AnimationSet& s = rig.set();
    auto pick = [&](std::initializer_list<const char*> names) {
        for (const char* n : names)
            if (int c = s.find(n); c >= 0) return c;
        return -1;
    };
    m_st.idle = m_anim->addBlendState("move", { { { pick({ "|Idle_Loop" }), 0.0f },
                                                  { pick({ "|Walk_Loop" }), 1.6f },
                                                  { pick({ "|Jog_Fwd_Loop" }), 3.6f },
                                                  { pick({ "|Sprint_Loop" }), 6.2f } } });
    if (rig.sideSteps()) {
        m_st.left = m_anim->addClipState("left", pick({ "|Walk_L_Loop" }), true, 1.8f);
        m_st.right = m_anim->addClipState("right", pick({ "|Walk_R_Loop" }), true, 1.8f);
        m_st.back = m_anim->addClipState("back", pick({ "|Walk_Bwd_Loop" }), true, 1.6f);
    }
    m_st.sit = m_anim->addClipState("sit", pick({ "|Sitting_Idle_Loop", "|Sitting_Talking_Loop" }), true);
    m_st.cheer = m_anim->addClipState("cheer", pick({ "|Yes", "|Dance_Loop" }), true);
    m_st.clap = m_anim->addClipState("clap", pick({ "|Idle_Rail_Call", "|Dance_Loop", "|Yes" }), true);
    m_st.groan = m_anim->addClipState("groan", pick({ "|Idle_No_Loop", "|Surprise", "|Idle_Talking_Loop" }), true);
    m_anim->play(m_st.idle, 0.0f);
}

Body::~Body() {
    if (m_instance) m_models.remove(m_instance);
    if (m_personInstance) m_models.remove(m_personInstance);
    if (m_racketInstance) m_models.remove(m_racketInstance);
    if (m_bed) m_rig.freeStringBed(*m_bed);
}

void Body::setTint(const glm::vec3& tint) {
    m_tint = tint;
    if (m_instance && m_dressedAs.empty()) m_models.setTint(m_instance, tint);
}

// A new outfit swaps the model instance; the animator and the pose carry on.
void Body::setOutfit(const khy::Outfit& outfit) {
    const std::string key = khy::outfitKey(outfit);
    if (!m_instance || key == m_dressedAs) return;
    const khy::ModelModule::ModelId id = m_rig.outfitModel(m_models, outfit);
    if (!id) return;
    m_models.remove(m_instance);
    m_instance = m_models.spawn(id, m_xf);
    m_models.setOverlayEnabled(m_instance, false);
    m_models.setVisible(m_instance, m_visible && !m_personInstance);
    m_dressedAs = key;
}

// The mannequin keeps animating (hidden) and lends the person its pose.
void Body::setPerson(int person) {
    if (!m_instance || !m_rig.people().has(person)) person = 0;
    if (person == m_person) return;
    if (m_personInstance) m_models.remove(m_personInstance);
    m_personInstance = 0;
    m_person = 0;
    if (const khy::PeopleLibrary::Body* b = person ? m_rig.person(m_models, person) : nullptr) {
        m_personInstance = m_models.spawn(b->model, m_xf * b->retarget.placement());
        m_models.setOverlayEnabled(m_personInstance, false);
        m_models.setVisible(m_personInstance, m_visible);
        m_person = person;
    }
    m_models.setVisible(m_instance, m_visible && !m_personInstance);
}

void Body::setVisible(bool visible) {
    m_visible = visible;
    if (m_instance) m_models.setVisible(m_instance, visible && !m_personInstance);
    if (m_personInstance) m_models.setVisible(m_personInstance, visible);
    if (m_racketInstance) m_models.setVisible(m_racketInstance, visible);
}

void Body::update(const glm::vec3& feet, float yawDegrees, const glm::vec3& velocity, const SwingPose& swing, Mood mood, float dt) {
    pose(feet, yawDegrees, velocity, swing, mood, dt);
    apply(dt);
}

void Body::apply(float dt) {
    if (m_instance && m_anim) {
        m_models.setTransform(m_instance, m_xf);
        if (std::vector<glm::mat4>* locals = m_models.boneLocals(m_instance)) {
            locals->swap(m_locals); // this frame's in; last frame's back, to be written over next frame
            if (m_personInstance)
                if (const khy::PeopleLibrary::Body* b = m_rig.person(m_models, m_person)) khy::PeopleLibrary::follow(m_models, m_personInstance, *b, *locals, m_xf);
        }
    }
    if (m_racketInstance) m_models.setTransform(m_racketInstance, m_racketWorld * m_rig.racketAlign());
    if (m_instance && m_anim) updateStrings(dt);
}

void Body::pose(const glm::vec3& feet, float yawDegrees, const glm::vec3& velocity, const SwingPose& swing, Mood mood, float dt) {
    const float yawR = glm::radians(yawDegrees);
    const glm::vec3 facing(std::sin(yawR), 0.0f, std::cos(yawR));
    const float turn = glm::degrees(std::atan2(facing.x, -facing.z)); // 0 = facing -Z
    const glm::vec3 worldRight = glm::normalize(glm::cross(facing, glm::vec3(0, 1, 0)));
    if (!m_instance || !m_anim) {
        m_xf = glm::rotate(glm::translate(glm::mat4(1.0f), feet), glm::radians(-turn), glm::vec3(0, 1, 0));
        // Blocks still hold a racket: out to the right, head up.
        const glm::vec3 hand = feet + glm::vec3(0.0f, 1.0f, 0.0f) + worldRight * 0.35f + facing * 0.25f;
        m_racketWorld = glm::mat4(glm::vec4(worldRight * -1.0f, 0.0f), glm::vec4(0, 1, 0, 0), glm::vec4(facing, 0.0f), glm::vec4(hand, 1.0f));
        m_tossHand = feet + glm::vec3(0.0f, 1.2f, 0.0f) - worldRight * 0.3f + facing * 0.3f;
        return;
    }
    m_xf = glm::rotate(glm::translate(glm::mat4(1.0f), feet), glm::radians(m_rig.modelYaw() - turn), glm::vec3(0, 1, 0));

    // Legs: the move blend by speed; while playing, sideways and backwards
    // steps keep the body facing the net (UAL 2), otherwise it turns.
    khy::Animator& a = *m_anim;
    const glm::vec3 flatV(velocity.x, 0.0f, velocity.z);
    const float speed = glm::length(flatV);
    int want = m_st.idle;
    switch (mood) {
    case Mood::Sit: want = m_st.sit; break;
    case Mood::Cheer: want = m_st.cheer; break;
    case Mood::Groan: want = m_st.groan; break;
    case Mood::Stand: break;
    case Mood::Play:
        if (speed > 0.6f && m_st.left >= 0 && speed < 4.5f) {
            const float side = glm::dot(flatV, worldRight), fwd = glm::dot(flatV, facing);
            if (std::abs(side) > std::abs(fwd) * 1.2f) want = side > 0.0f ? m_st.right : m_st.left;
            else if (fwd < -0.6f) want = m_st.back;
        }
        break;
    }
    if (want < 0) want = m_st.idle;
    if (a.current() != want) a.play(want, 0.2f);
    a.setParameter(speed);
    a.update(dt);
    khy::Pose pose = a.pose();

    // The stroke (Swing.h): the shoulders turn, the knees bend, the racket
    // arm follows the stroke's path; in the body's frame.
    const khy::ModelData& rig = m_rig.data();
    const glm::vec3 fwdM = m_rig.forward();
    Frame fr{ glm::normalize(glm::cross(fwdM, glm::vec3(0, 1, 0))), glm::vec3(0, 1, 0), fwdM };
    const khy::TwoBoneChain& rArm = m_rig.arm(1);
    const khy::TwoBoneChain& lArm = m_rig.arm(0);
    glm::vec3 handBody(0.3f, 1.05f, 0.35f), shaftBody(0.15f, 0.9f, 0.4f);
    RacketPose rp;
    const bool playing = mood == Mood::Play;
    const bool swinging = playing && swing.stroke != Stroke::Ready && swing.t > kSwingIdle + 0.5f;
    const glm::mat4 bodyToWorld = glm::mat4(glm::vec4(worldRight, 0.0f), glm::vec4(0, 1, 0, 0), glm::vec4(facing, 0.0f), glm::vec4(feet, 1.0f));
    const glm::mat4 worldToBody = glm::inverse(bodyToWorld);
    // Task 199: where the ball is met and the way the shot goes, in this
    // body's own frame (it may face elsewhere than the net).
    glm::vec3 contact = swing.contact;
    glm::vec3 shotWay(0.0f, 0.0f, 1.0f);
    if (swing.worldAim) {
        contact = glm::vec3(worldToBody * glm::vec4(swing.contactWorld, 1.0f));
        glm::vec3 w = glm::vec3(worldToBody * glm::vec4(swing.faceWorld, 0.0f));
        w.y = 0.0f;
        if (glm::length(w) > 1e-3f) shotWay = glm::normalize(w);
    }
    if (glm::length(contact) < 0.01f) contact = shapeOf(swing.stroke).contact * glm::vec3(swing.backhand ? -1.0f : 1.0f, 1.0f, 1.0f);
    // The strings at contact: facing the shot's way, opened (slice, lob) or
    // closed (topspin) by the stroke; their middle a ball's radius behind
    // the ball's centre. The racket hits with either face (the strike
    // surface is a face, both sides): a backhand meets the ball with the
    // back face, the palm behind the handle.
    const float hitSign = swing.backhand && m_rig.racketStrike().bothSides ? -1.0f : 1.0f;
    const float openAtContact = glm::radians(swinging ? shapeOf(swing.stroke).faceOpen : 0.0f);
    const glm::vec3 strikeNormal = glm::normalize(std::cos(openAtContact) * shotWay + std::sin(openAtContact) * glm::vec3(0, 1, 0));
    const glm::vec3 sweetAtContact = contact - strikeNormal * kBallRadius;
    // How much the contact's face rules now: all of it around contact,
    // blending in from the takeback and out over the follow-through.
    float atContact = 0.0f;
    if (swinging && !(swing.tossing && swing.t <= -1.0f)) {
        const auto smooth = [](float aHere, float b, float x) {
            const float u = std::clamp((x - aHere) / (b - aHere), 0.0f, 1.0f);
            return u * u * (3.0f - 2.0f * u);
        };
        atContact = swing.t <= 0.0f ? smooth(-0.6f, -0.05f, swing.t) : 1.0f - smooth(0.05f, 0.4f, swing.t);
    }
    if (playing) {
        rp = racketAt(swinging ? swing.stroke : Stroke::Ready, swing.backhand, swinging ? swing.t : kSwingIdle, sweetAtContact);
        if (swing.tossing && swing.t <= -1.0f) rp.head = shapeOf(Stroke::Toss).takeback; // the trophy position while the ball goes up
    }
    // Every bone in model space, computed once and then kept up to date
    // branch by branch as the IK below moves them (khy::updateModelBelow).
    // Spectators without a racket need none of it.
    const bool needBones = playing || (m_hasRacket && rArm.valid());
    std::vector<glm::mat4>& world = m_world;
    if (needBones) khy::updateModelBelow(rig, pose, -1, world); // all of them (poseToModel, without a new vector)
    if (playing) bendAndTurn(m_rig, pose, fr.up, fr.fwd, fr.right, rp.crouch, rp.twist, world);
    const std::vector<glm::mat4>& bones = world;
    const glm::quat modelToWorld = rotationOf(m_xf);
    // The racket as the stroke wants it (world): the shaft, and the strings
    // facing where the shoulders face, opened (slice, lob) or closed
    // (topspin) by the stroke; near contact, the shot's way (above). A
    // backhand turns the racket over in the takeback (about its shaft) so
    // the back face leads.
    const float flip = swinging && swing.backhand ? std::clamp((swing.t + 2.0f) / 0.5f, 0.0f, 1.0f) : 0.0f;
    auto racketFace = [&](const glm::vec3& shaft) {
        const float turned = glm::radians(swing.backhand ? rp.twist : -rp.twist) * 0.6f;
        const glm::vec3 shoulders = std::cos(turned) * facing + std::sin(turned) * worldRight;
        glm::vec3 face = shoulders - shaft * glm::dot(shoulders, shaft);
        face = glm::length(face) > 1e-3f ? glm::normalize(face) : glm::vec3(0, 1, 0);
        glm::vec3 up = glm::vec3(0, 1, 0) - shaft * glm::dot(glm::vec3(0, 1, 0), shaft) - face * glm::dot(glm::vec3(0, 1, 0), face);
        if (glm::length(up) > 1e-3f) {
            const float open = glm::radians(rp.faceOpen);
            face = glm::normalize(std::cos(open) * face + std::sin(open) * glm::normalize(up));
        }
        if (flip > 0.0f) {
            const float aHere = 3.14159265f * flip;
            face = glm::normalize(std::cos(aHere) * face + std::sin(aHere) * glm::cross(shaft, face));
        }
        if (atContact > 0.0f) {
            glm::vec3 wantHere = glm::vec3(bodyToWorld * glm::vec4(strikeNormal * hitSign, 0.0f));
            wantHere -= shaft * glm::dot(wantHere, shaft);
            if (glm::length(wantHere) > 1e-3f) {
                wantHere = glm::normalize(wantHere);
                // Turn toward it about the shaft (never through zero).
                const float cosA = std::clamp(glm::dot(face, wantHere), -1.0f, 1.0f);
                const float sinA = glm::dot(glm::cross(face, wantHere), shaft);
                const float aHere = std::atan2(sinA, cosA) * atContact;
                face = glm::normalize(std::cos(aHere) * face + std::sin(aHere) * glm::cross(shaft, face));
            }
        }
        return face;
    };
    glm::vec3 handWorld = glm::vec3(bodyToWorld * glm::vec4(handBody, 1.0f));
    glm::vec3 shaft = glm::normalize(glm::vec3(bodyToWorld * glm::vec4(shaftBody, 0.0f)));
    glm::vec3 face = racketFace(shaft);
    // The racket is equipment (khy/Equipment.h): its handle in the right
    // palm, the fingers round it. The arms keep out of the body, and the
    // racket too (khy/BodyShape.h): where a stroke would take either
    // through the chest or the head, the elbow swings round or the hand
    // gives way.
    const glm::quat toModel = glm::inverse(modelToWorld);
    const khy::Equippable& racketItem = m_rig.racketItem();
    const khy::BodyShape& shape = m_rig.bodyShape();
    const glm::vec4 sweetLocal(m_rig.strings().centre, 0.0f, 1.0f); // the strings' middle, racket frame
    glm::mat4 racketM(1.0f); // the racket in model space, as the hand holds it
    float penetration[2] = { 0.0f, 0.0f };
    float lieTurn = 0.0f, scoreBeforeLie = -1.0f; // task 199b: the shaft's turn in the strings' plane, and the score before it
    if (m_hasRacket && rArm.valid()) {
        khy::ArmGoal goal;
        glm::mat4 held(1.0f);
        if (playing) {
            const glm::vec3 shoulderM(bones[static_cast<size_t>(rArm.upper)][3]);
            const glm::vec3 shoulder(glm::dot(shoulderM, fr.right), shoulderM.y, glm::dot(shoulderM, fr.fwd));
            // The racket head's centre is ~0.46 m up the shaft from the hand;
            // the racket stays nearer level than the arm, as long as the hand
            // can still get there (task 199): for a low ball the head drops
            // below the hand, for an overhead it reaches up, until the hand
            // is within the arm's reach of the shoulder.
            const glm::vec3 elbowM(bones[static_cast<size_t>(rArm.lower)][3]), wristM(bones[static_cast<size_t>(rArm.end)][3]);
            const float reach = 0.97f * (glm::length(elbowM - shoulderM) + glm::length(wristM - elbowM));
            const float shaftLen = m_rig.strings().centre.y;
            const glm::vec3 raw = rp.head - shoulder;
            const bool overhead = swinging && shapeOf(swing.stroke).overhead;
            glm::vec3 sb(0.0f, 1.0f, 0.0f);
            float best = 1e9f;
            for (int step = overhead ? 4 : 0; step <= 4; ++step) {
                const float k = static_cast<float>(step) / 4.0f; // 0: levelled, 1: along the arm's line
                glm::vec3 dir = raw;
                dir.y = glm::mix(raw.y * 0.4f + 0.25f, raw.y, k);
                glm::vec3 c = glm::normalize(dir);
                if (atContact > 0.0f) {
                    // Near contact the shaft lies in the strings' plane.
                    const glm::vec3 inPlane = c - strikeNormal * glm::dot(c, strikeNormal);
                    if (glm::length(inPlane) > 1e-3f) c = glm::normalize(glm::mix(c, glm::normalize(inPlane), atContact));
                }
                const float handFromShoulder = glm::length(rp.head - c * shaftLen - shoulder);
                if (handFromShoulder < best) {
                    best = handFromShoulder;
                    sb = c;
                }
                if (handFromShoulder <= reach) {
                    sb = c;
                    break;
                }
            }
            shaftBody = sb;
            handBody = rp.head - shaftBody * m_rig.strings().centre.y;
            shaft = glm::normalize(glm::vec3(bodyToWorld * glm::vec4(shaftBody, 0.0f)));
            face = racketFace(shaft);
            // Where the stroke wants the racket; the arm takes the hand to
            // hold it there, as far as a person's joints go.
            const glm::vec3 y = glm::normalize(toModel * shaft);
            glm::vec3 z = toModel * face;
            z = glm::normalize(z - y * glm::dot(z, y));
            held = glm::mat4(glm::vec4(glm::cross(y, z), 0.0f), glm::vec4(y, 0.0f), glm::vec4(z, 0.0f), glm::vec4(fr.toModel(handBody), 1.0f));
            goal = m_equip.armGoal(1, racketItem, 0, held);
        } else {
            // Not playing (walking between points, at the bench): the racket carried in the hand as the clip swings it,
            // its head forward and down, the strings facing sideways. 199b r3: held by the hand bone's own turn the
            // walk clip pointed the shaft up the forearm into the arm, and the near player seemed to hold no racket
            // between points (a96545f02 film, frame t9). KHY_TENNIS_CARRY=0 = before.
            static const bool carry = [] {
                const char* e = std::getenv("KHY_TENNIS_CARRY");
                return !(e && e[0] == '0' && e[1] == '\0');
            }();
            const glm::mat4& h = bones[static_cast<size_t>(rArm.end)];
            if (carry) {
                const glm::vec3 y = glm::normalize(fr.fwd * kCarryForward - fr.up * kCarryDown);
                glm::vec3 z = fr.right - y * glm::dot(fr.right, y);
                z = glm::normalize(z);
                held = glm::mat4(glm::vec4(glm::cross(y, z), 0.0f), glm::vec4(y, 0.0f), glm::vec4(z, 0.0f), h[3]);
                goal = m_equip.armGoal(1, racketItem, 0, held);
            } else {
                goal.hand = glm::vec3(h[3]);
                goal.handRotation = rotationOf(h);
            }
        }
        khy::BodyAvoid avoid;
        avoid.held = m_equip.heldShape(1);
        khy::BodyAvoidResult got = khy::solveHumanArm(rig, pose, m_rig.humanArm(1), goal, shape, avoid, &m_avoid[1], playerArmLimits(), world);
        racketM = m_equip.itemTransform(khy::EquipSlot::RightHand, world);
        if (playing && atContact > 0.0f) {
            // Closed loop (task 199): where the joints' ranges left the
            // strings' middle off the ball, keep the turn the wrist reached
            // and move the racket by the miss, then solve again (four times
            // at most): the arm stops fighting a turn it can't make, and the
            // strings themselves go onto the ball.
            const glm::vec3 wantHere = fr.toModel(rp.head);
            for (int pass = 0; pass < 4; ++pass) {
                const glm::vec3 miss = wantHere - glm::vec3(racketM * sweetLocal);
                if (glm::length(miss) < 0.004f) break;
                glm::mat4 onBall = racketM;
                onBall[3] += glm::vec4(miss * atContact, 0.0f);
                goal = m_equip.armGoal(1, racketItem, 0, onBall);
                got = khy::solveHumanArm(rig, pose, m_rig.humanArm(1), goal, shape, avoid, &m_avoid[1], playerArmLimits(), world);
                racketM = m_equip.itemTransform(khy::EquipSlot::RightHand, world);
            }
        }
        // 199b r3: serves and smashes keep the stroke's own lie (a96545f02: the search turned the kick serve 20 deg and met
        // the ball 18.8 cm off the strings' middle, 5.7 without; the slice serve 17.0, 11.5 without).
        const bool lieSearch = swing.lieSearch && !(swinging && shapeOf(swing.stroke).overhead);
        if (!playing || !lieSearch) m_lieTurn = 0.0f;
        if (playing && lieSearch && (atContact > 0.5f || m_lieTurn != 0.0f)) {
            // Task 199b: the face is set by the shot, but the shaft may lie
            // any way in the strings' plane. Where the forearm's twist runs
            // out (drives met 13-44 degrees off the shot), the shaft turns
            // round the face's normal (more upright or more laid back) to a
            // lie the arm can hold: each frame a few lies near last frame's
            // are solved and moved onto the ball as above, from the same
            // start, and the one whose DRAWN face is nearest the shot (and
            // whose strings' middle is on the ball) is kept: at most 30
            // degrees a frame from where it was, and past the contact window
            // it eases back to the stroke's own lie.
            const glm::vec3 wantW = glm::vec3(bodyToWorld * glm::vec4(strikeNormal, 0.0f));
            const glm::vec3 wantSweet = fr.toModel(rp.head);
            auto score = [&](const glm::mat4& r) {
                const glm::vec3 f = glm::normalize(glm::vec3((m_xf * r)[2])) * hitSign;
                const float off = glm::degrees(std::acos(std::clamp(glm::dot(f, wantW), -1.0f, 1.0f)));
                const float missed = glm::length(wantSweet - glm::vec3(r * sweetLocal));
                return off + missed * kLieMissDegreesPerMetre;
            };
            const float startScore = score(racketM);
            if (startScore > kLieGoodEnough || m_lieTurn != 0.0f) {
                const khy::BodyAvoidResult startGot = got;
                const khy::Pose startPose = pose;
                const std::vector<glm::mat4> startWorld = world;
                const khy::BodyAvoidState startAvoid = m_avoid[1];
                const glm::vec3 startShaft = shaftBody;
                float lastTried = 0.0f;
                bool triedAny = false;
                auto tryLie = [&](float lie) {
                    lastTried = lie;
                    triedAny = true;
                    pose = startPose;
                    world = startWorld;
                    m_avoid[1] = startAvoid;
                    const glm::vec3 sb = glm::normalize(glm::angleAxis(glm::radians(lie), strikeNormal) * startShaft);
                    const glm::vec3 hand = rp.head - sb * m_rig.strings().centre.y;
                    const glm::vec3 sw = glm::normalize(glm::vec3(bodyToWorld * glm::vec4(sb, 0.0f)));
                    const glm::vec3 y = glm::normalize(toModel * sw);
                    glm::vec3 z = toModel * racketFace(sw);
                    z = glm::normalize(z - y * glm::dot(z, y));
                    const glm::mat4 h(glm::vec4(glm::cross(y, z), 0.0f), glm::vec4(y, 0.0f), glm::vec4(z, 0.0f), glm::vec4(fr.toModel(hand), 1.0f));
                    khy::ArmGoal g = m_equip.armGoal(1, racketItem, 0, h);
                    got = khy::solveHumanArm(rig, pose, m_rig.humanArm(1), g, shape, avoid, &m_avoid[1], playerArmLimits(), world);
                    racketM = m_equip.itemTransform(khy::EquipSlot::RightHand, world);
                    for (int pass = 0; pass < 4; ++pass) {
                        const glm::vec3 miss = wantSweet - glm::vec3(racketM * sweetLocal);
                        if (glm::length(miss) < 0.004f) break;
                        glm::mat4 onBall = racketM;
                        onBall[3] += glm::vec4(miss * atContact, 0.0f);
                        g = m_equip.armGoal(1, racketItem, 0, onBall);
                        got = khy::solveHumanArm(rig, pose, m_rig.humanArm(1), g, shape, avoid, &m_avoid[1], playerArmLimits(), world);
                        racketM = m_equip.itemTransform(khy::EquipSlot::RightHand, world);
                    }
                    return score(racketM);
                };
                if (atContact <= 0.5f) {
                    // Out of the contact window: back to the stroke's own lie.
                    const float back = kLieReturn * dt;
                    m_lieTurn = std::abs(m_lieTurn) <= back ? 0.0f : m_lieTurn - std::copysign(back, m_lieTurn);
                }
                const bool search = atContact > 0.5f;
                // Lie 0 is what the arm already holds (startScore).
                float bestScore = m_lieTurn == 0.0f ? startScore : tryLie(m_lieTurn), bestTurn = m_lieTurn;
                for (float step : kLieSteps) {
                    if (!search) break;
                    const float lie = std::clamp(m_lieTurn + step, -kLieMost, kLieMost);
                    if (lie == m_lieTurn) continue;
                    const float lieScore = tryLie(lie);
                    if (lieScore < bestScore - kLieBetterBy) {
                        bestScore = lieScore;
                        bestTurn = lie;
                    }
                }
                // 199b r3: the arm's own lie (lie 0, already solved: startScore) is always in the running. The search went
                // round last frame's lie only, so a lie that was best early in the window stayed as the ball came on and met
                // it worse than the arm's own would have (a drive 24 deg off the shot kept at 10 deg, own 29.7 -> 31.2 score;
                // a slice 101 deg off on Windows). Back toward it at most 30 deg a frame, as the search moves.
                if (search && m_lieTurn != 0.0f && startScore < bestScore - kLieBetterBy) {
                    const float most = kLieSteps[3];
                    bestTurn = std::abs(m_lieTurn) <= most ? 0.0f : m_lieTurn - std::copysign(most, m_lieTurn);
                    if (bestTurn != 0.0f) bestScore = tryLie(bestTurn);
                }
                // Leave the arm as the kept lie solved it (the arm's own,
                // untouched, when that is lie 0 and nothing beat it).
                if (bestTurn != 0.0f) {
                    if (!triedAny || lastTried != bestTurn) tryLie(bestTurn);
                } else {
                    pose = startPose;
                    world = startWorld;
                    m_avoid[1] = startAvoid;
                    racketM = m_equip.itemTransform(khy::EquipSlot::RightHand, world);
                    got = startGot;
                }
                m_lieTurn = bestTurn;
                lieTurn = bestTurn;
                scoreBeforeLie = startScore;
            }
        }
        penetration[1] = got.penetration;
        const glm::mat4 rw = m_xf * racketM;
        handWorld = glm::vec3(rw[3]);
        shaft = glm::normalize(glm::vec3(rw[1]));
        face = glm::normalize(glm::vec3(rw[2]));
        handBody = glm::vec3(worldToBody * glm::vec4(handWorld, 1.0f));
        shaftBody = glm::normalize(glm::vec3(worldToBody * glm::vec4(shaft, 0.0f)));
        if (swing.measure) {
            // How close the racket came (KHY_TENNIS_SWINGLOG): the ball's
            // centre against the hitting face's middle plus a radius, and the
            // face's way against the shot's.
            const glm::vec3 sweet = glm::vec3(rw * sweetLocal);
            const glm::vec3 hitFace = face * hitSign;
            const glm::vec3 wantFace = glm::vec3(bodyToWorld * glm::vec4(strikeNormal, 0.0f));
            m_report.fresh = true;
            m_report.gap = glm::length(swing.contactWorld - (sweet + hitFace * kBallRadius));
            m_report.faceDegrees = glm::degrees(std::acos(std::clamp(glm::dot(hitFace, wantFace), -1.0f, 1.0f)));
            m_report.ballInFront = glm::dot(swing.contactWorld - sweet, hitFace);
            m_report.lieTurn = lieTurn;
            m_report.scoreBeforeLie = scoreBeforeLie;
        }
    }
    // The other hand: on the handle above the right for a two-handed
    // backhand, up at the ball for a toss or a smash, otherwise at the
    // racket's throat or out for balance.
    glm::vec3 tossBody(-0.25f, 1.15f, 0.35f);
    int leftGrip = -1;
    if (lArm.valid() && playing) {
        khy::ArmGoal goal;
        auto at = [&](const glm::vec3& body) { goal.hand = fr.toModel(body); };
        if (rp.twoHands && m_hasRacket) leftGrip = m_rig.supportGrip();
        else if (swing.tossing && swing.t <= -1.0f) at(glm::vec3(-0.05f, 2.05f, 0.4f));
        else if (swinging && swing.stroke == Stroke::Smash && swing.t <= -1.0f) at(glm::vec3(-0.3f, 2.0f, 0.45f));
        else if (!swinging && m_hasRacket) leftGrip = m_rig.throatGrip();
        else at(glm::vec3(-0.45f, 1.05f, 0.25f) + glm::vec3(0.0f, 0.0f, 0.2f) * (swing.t < 0.0f ? 1.0f : 0.0f));
        if (leftGrip >= 0) goal = m_equip.armGoal(0, racketItem, leftGrip, racketM);
        khy::BodyAvoid avoid;
        avoid.otherArm = leftGrip < 0; // both hands on the racket: the forearms may cross
        const khy::BodyAvoidResult reached = khy::solveHumanArm(rig, pose, m_rig.humanArm(0), goal, shape, avoid, &m_avoid[0], playerArmLimits(), world);
        penetration[0] = reached.penetration;
        if (swing.tossing && swing.t <= -1.0f) tossBody = glm::vec3(glm::inverse(bodyToWorld) * (m_xf * glm::vec4(reached.arm.hand, 1.0f)));
    }
    // Fingers closed round the handle (and the throat).
    if (m_hasRacket) {
        m_equip.closeHand(rig, pose, 1, 1.0f, world);
        if (leftGrip >= 0 && m_equip.equip(khy::EquipSlot::LeftHand, racketItem, leftGrip)) m_equip.closeHand(rig, pose, 0, 1.0f, world);
        else m_equip.unequip(khy::EquipSlot::LeftHand);
    }
    if (swing.measure) {
        m_report.penetration[0] = penetration[0];
        m_report.penetration[1] = penetration[1];
    }
    // The eyes follow the ball (task 199): neck and head, after the arms
    // (khy::Gaze, the walk demo's; the spine carries the racket, so it stays).
    if (m_gaze.valid()) {
        const glm::vec3 target = glm::vec3(glm::inverse(m_xf) * glm::vec4(swing.ballWorld, 1.0f));
        m_gaze.apply(rig, pose, playing && swing.seeBall ? &target : nullptr, dt);
    }
    khy::poseToLocals(pose, m_locals); // handed to the model in apply()

    // The racket in the world, in the hand.
    const glm::vec3 x = glm::cross(shaft, face);
    m_racketWorld = glm::mat4(glm::vec4(x, 0.0f), glm::vec4(shaft, 0.0f), glm::vec4(face, 0.0f), glm::vec4(handWorld, 1.0f));
    m_tossHand = glm::vec3(bodyToWorld * glm::vec4(tossBody + glm::vec3(0.0f, 0.08f, 0.0f), 1.0f));
    const glm::vec3 head = glm::vec3(m_racketWorld * glm::vec4(m_rig.strings().centre, 0.0f, 1.0f));
    if (dt > 0.0f) m_racketVel = (head - m_racketHead) / dt;
    m_racketHead = head;
}

void Body::hashPose(uint64_t& h) const {
    auto add = [&h](const void* data, size_t bytes) {
        const auto* b = static_cast<const unsigned char*>(data);
        for (size_t i = 0; i < bytes; ++i) h = (h ^ b[i]) * 1099511628211ull;
    };
    if (m_instance)
        if (const std::vector<glm::mat4>* locals = m_models.boneLocals(m_instance)) add(locals->data(), locals->size() * sizeof(glm::mat4));
    add(&m_xf, sizeof(m_xf));
    add(&m_racketWorld, sizeof(m_racketWorld));
    add(&m_tossHand, sizeof(m_tossHand));
}

void Body::dumpPose(std::vector<float>& out) const {
    auto add = [&out](const float* f, size_t n) { out.insert(out.end(), f, f + n); };
    if (m_instance)
        if (const std::vector<glm::mat4>* locals = m_models.boneLocals(m_instance)) add(&(*locals)[0][0][0], locals->size() * 16);
    add(&m_xf[0][0], 16);
    add(&m_racketWorld[0][0], 16);
    add(&m_tossHand[0], 3);
}

void Body::hitStrings(const glm::vec3& ball, const glm::vec3& velocity) {
    if (!m_bed) return;
    // Into the racket's frame; the ball's speed as the strings feel it.
    const glm::mat4 toRacket = glm::inverse(m_racketWorld);
    const glm::vec3 at = glm::vec3(toRacket * glm::vec4(ball, 1.0f)), rel = glm::vec3(toRacket * glm::vec4(velocity - m_racketVel, 0.0f));
    m_bed->strike(at, rel);
}

void Body::updateStrings(float dt) {
    if (!m_bed) return;
    const bool bent = m_bed->update(dt, m_bentPoints);
    if (bent) {
        if (!m_bentStrings) m_bentStrings = std::make_unique<khy::DynamicMeshRenderer>(m_rig.app());
        uploadStrings(m_rig.strings(), m_bentPoints, *m_bentStrings);
    }
    m_bent = bent;
}

void Body::render(const khy::RenderContext& ctx) {
    if (!m_visible) return;
    if (!m_instance) m_rig.block().draw(ctx, m_xf, 0.0f, 0.6f);
    if (m_hasRacket && !m_racketInstance) m_rig.racketMesh().draw(ctx, m_racketWorld, 0.1f, 0.45f);
    if (m_hasRacket) (m_bent ? *m_bentStrings : m_rig.stringsMesh()).draw(ctx, m_racketWorld, 0.0f, 0.5f);
}

void Body::renderShadow(const khy::ShadowRenderContext& ctx) {
    if (!m_visible) return;
    if (!m_instance) m_rig.block().drawShadow(ctx, m_xf);
    if (m_hasRacket && !m_racketInstance) m_rig.racketMesh().drawShadow(ctx, m_racketWorld);
}

} // namespace tennis
