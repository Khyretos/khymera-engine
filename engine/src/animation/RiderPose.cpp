// Credit: see khy/RiderPose.h.
#include "khy/RiderPose.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <iterator>

namespace khy {
namespace {

int boneNamed(const ModelData& m, const char* canonical) {
    for (size_t i = 0; i < m.bones.size(); ++i)
        if (canonicalBoneName(m.bones[i].name) == canonical) return static_cast<int>(i);
    return -1;
}

// The chains come from the skeleton itself (Kees 2026-11-28: no hard-coded bones): only a limb's end (the hand, the
// foot) is found by its name, the one thing the rig's names (canonicalBoneName, any rig's spelling) must say; its
// upper and lower bones are its parents, and the spine is what joins the shoulders to the hips.

// The nearest parent of `b` whose joint is somewhere else (a helper or twist bone on the same joint skipped), -1 at the top.
int parentApart(const ModelData& m, const std::vector<glm::mat4>& rest, int b) {
    if (b < 0) return -1;
    int p = m.bones[size_t(b)].parent;
    while (p >= 0 && glm::length(glm::vec3(rest[size_t(p)][3]) - glm::vec3(rest[size_t(b)][3])) < 0.01f) p = m.bones[size_t(p)].parent;
    return p;
}

// A limb from its end bone up: the end's parent and that one's.
TwoBoneChain limbOf(const ModelData& m, const std::vector<glm::mat4>& rest, int end) {
    const int lower = parentApart(m, rest, end);
    return TwoBoneChain{ parentApart(m, rest, lower), lower, end };
}

// `b` and its parents, `b` first.
std::vector<int> lineage(const ModelData& m, int b) {
    std::vector<int> out;
    for (; b >= 0; b = m.bones[size_t(b)].parent) out.push_back(b);
    return out;
}

// The lowest bone both `a` and `b` hang from (-1 for none, or when either is missing).
int sharedAncestor(const ModelData& m, int a, int b) {
    if (a < 0 || b < 0) return -1;
    const std::vector<int> up = lineage(m, b);
    for (int x : lineage(m, a))
        if (std::find(up.begin(), up.end(), x) != up.end()) return x;
    return -1;
}

// Where a limb joins the body: with both sides, the lowest bone both hang from; with one, the first bone above it that
// branches (the chest the neck and the arms leave from; a collarbone, carrying only its arm, is part of the arm).
int limbsJoin(const ModelData& m, int a, int b) {
    if (a >= 0 && b >= 0) return sharedAncestor(m, a, b);
    for (int x = a >= 0 ? a : b; x >= 0;) {
        x = m.bones[size_t(x)].parent;
        if (x < 0) break;
        const auto children = std::count_if(m.bones.begin(), m.bones.end(), [x](const ModelBone& c) { return c.parent == x; });
        if (children > 1) return x;
    }
    return -1;
}

// True when `b` hangs from `above` (or is it).
bool hangsFrom(const ModelData& m, int b, int above) {
    for (; b >= 0; b = m.bones[size_t(b)].parent)
        if (b == above) return true;
    return false;
}

// Turns bone `b` by `turn` (model space) about its own joint, in `pose`.
void turnBone(const ModelData& m, Pose& pose, const std::vector<glm::mat4>& world, int b, const glm::quat& turn) {
    const int parent = m.bones[size_t(b)].parent;
    glm::mat3 p(parent >= 0 ? world[size_t(parent)] : glm::mat4(1.0f));
    for (int k = 0; k < 3; ++k) p[k] = glm::normalize(p[k]);
    const glm::quat above = glm::quat_cast(p);
    pose[size_t(b)].r = glm::normalize(glm::inverse(above) * turn * above * pose[size_t(b)].r);
}

} // namespace

VehicleRiderPoints riderPoints(const glm::mat4& vehicle, const interact::Entry* own, const std::vector<interact::Shape>& guesses,
                               const glm::vec3& seat) {
    auto shape = [&](const char* name) -> const interact::Shape* {
        if (own) {
            const int i = own->find(name);
            if (i >= 0) return &own->shapes[size_t(i)];
        }
        const auto it = std::find_if(guesses.begin(), guesses.end(), [name](const interact::Shape& s) { return s.name == name; });
        return it == guesses.end() ? nullptr : &*it;
    };
    VehicleRiderPoints out;
    if (const interact::Shape* s = shape("seat")) {
        out.seat = vehicle * s->local() * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, s->halfSize.y, 0.0f)); // a box is sat on at its top
        out.clip = s->clip;
    } else if (const interact::Shape* st = shape("stand")) {
        out.seat = vehicle * st->local(); // the feet on the ground there, facing its +Z
        out.clip = st->clip;
        out.standing = true;
    } else
        out.seat = vehicle * glm::translate(glm::mat4(1.0f), seat);
    auto point = [&](const char* name, glm::vec3& at, bool& has) {
        if (const interact::Shape* s = shape(name)) {
            at = glm::vec3(vehicle * glm::vec4(s->position, 1.0f));
            has = true;
        }
    };
    const char* const hands[2] = { "hand_l", "hand_r" }, * const feet[2] = { "foot_l", "foot_r" };
    const char* const elbows[2] = { "elbow_l", "elbow_r" }, * const knees[2] = { "knee_l", "knee_r" };
    // A shape's own turn as a turn in the world (about its own place): identity when it has none.
    glm::mat3 v(vehicle);
    for (int k = 0; k < 3; ++k) v[k] = glm::normalize(v[k]);
    const glm::quat vq = glm::quat_cast(v);
    auto worldTurn = [&vq](const glm::vec3& degrees) {
        if (degrees == glm::vec3(0.0f)) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        interact::Shape turned;
        turned.rotationDegrees = degrees;
        return glm::normalize(vq * glm::quat_cast(glm::mat3(turned.local())) * glm::inverse(vq));
    };
    for (int i = 0; i < 2; ++i) {
        point(hands[i], out.hand[i], out.hasHand[i]);
        point(feet[i], out.foot[i], out.hasFoot[i]);
        point(elbows[i], out.elbow[i], out.hasElbow[i]);
        point(knees[i], out.knee[i], out.hasKnee[i]);
    }
    // Bone rotations ("bone:<bone>" shapes, the thing's own only): any bone.
    if (own)
        for (const interact::Shape& s : own->shapes)
            if (s.name.rfind(interact::kBoneRotationPrefix, 0) == 0 && !s.bone.empty() && s.rotationDegrees != glm::vec3(0.0f))
                out.boneTurns.emplace_back(s.bone, worldTurn(s.rotationDegrees)); // its key (boneKey): "#2" tells same-named bones apart
    return out;
}

RiderRig::RiderRig(const ModelData& model, const std::string& clip, bool standing)
    : m_model(model), m_clips(std::make_unique<AnimationSet>(model)), m_clipName(clip), m_standing(standing) {
    // The thing's own clip first (its seat's "clip"), then the defaults, as Unity's and Godot's rider setups name a sit
    // animation per seat with the character's own as the fallback.
    // By its whole name first ("Armature|Idle_Loop" is Idle_Loop), then any clip containing it: "Idle_Loop" alone also
    // matched "Crouch_Idle_Loop", and a standing body crouched (cloud run 2026-11-30).
    const auto named = [this](const std::string& name) {
        for (size_t i = 0; i < m_clips->clipCount(); ++i) {
            const std::string& c = m_clips->clipName(int(i));
            if (c == name || (c.size() > name.size() && c.compare(c.size() - name.size(), name.size(), name) == 0 &&
                              c[c.size() - name.size() - 1] == '|'))
                return int(i);
        }
        return m_clips->find(name);
    };
    if (!clip.empty()) m_clip = named(clip);
    if (standing)
        for (const char* name : kDefaultStandClips)
            if (m_clip < 0) m_clip = named(name);
    for (const char* name : kDefaultSitClips)
        if (m_clip < 0 && !standing) m_clip = named(name);
    const std::vector<glm::mat4> rest = poseToModel(model, m_clips->restPose());
    m_arm[0] = limbOf(model, rest, boneNamed(model, "hand_l"));
    m_arm[1] = limbOf(model, rest, boneNamed(model, "hand_r"));
    m_leg[0] = limbOf(model, rest, boneNamed(model, "foot_l"));
    m_leg[1] = limbOf(model, rest, boneNamed(model, "foot_r"));
    // Which way the body faces: its toes (the foot's child) point forward from its ankles. -Z (UAL's mannequin): turned round.
    if (const int foot = m_leg[0].end; foot >= 0)
        for (size_t k = 0; k < model.bones.size(); ++k)
            if (model.bones[k].parent == foot && std::abs(rest[k][3].z - rest[size_t(foot)][3].z) > 0.01f) {
                m_turn = rest[k][3].z < rest[size_t(foot)][3].z;
                break;
            }
    Pose first = m_clips->restPose();
    if (m_clip >= 0) m_clips->sample(m_clip, 0.0f, true, first);
    // The hips: where the legs meet. The shoulders: where the arms meet. The spine: the bones between, hips first.
    const int hips = limbsJoin(model, m_leg[0].upper, m_leg[1].upper);
    const int shoulders = limbsJoin(model, m_arm[0].upper, m_arm[1].upper);
    if (shoulders >= 0 && shoulders != hips) {
        // Without legs to say where the hips are: up to (not with) the top bone, which carries the whole body.
        for (int b = shoulders; b >= 0 && b != hips && (hips >= 0 || model.bones[size_t(b)].parent >= 0); b = model.bones[size_t(b)].parent)
            m_spine.insert(m_spine.begin(), b);
        if (hips >= 0 && !hangsFrom(model, shoulders, hips)) m_spine.clear(); // the arms don't hang from the hips: no back to lean
        // The neck: the shoulders' child that is on neither arm, the one carrying on the way the back goes.
        const int below = model.bones[size_t(shoulders)].parent;
        const glm::vec3 up = below >= 0 ? glm::vec3(rest[size_t(shoulders)][3] - rest[size_t(below)][3]) : glm::vec3(0.0f, 1.0f, 0.0f);
        float best = -2.0f;
        for (size_t k = 0; k < model.bones.size(); ++k) {
            if (model.bones[k].parent != shoulders || hangsFrom(model, m_arm[0].upper, int(k)) || hangsFrom(model, m_arm[1].upper, int(k))) continue;
            const glm::vec3 d = glm::vec3(rest[k][3] - rest[size_t(shoulders)][3]);
            const float score = glm::length(d) > 1e-4f && glm::length(up) > 1e-4f ? glm::dot(glm::normalize(d), glm::normalize(up)) : -1.0f;
            if (score > best) best = score, m_neck = int(k);
        }
    }
    const int pelvis = hips >= 0 ? hips : boneNamed(model, "pelvis");
    if (pelvis >= 0) m_hips = glm::vec3(poseToModel(model, first)[size_t(pelvis)][3]);
}

std::vector<std::string> RiderRig::clipNames() const {
    std::vector<std::string> out;
    out.reserve(m_clips->clipCount());
    for (size_t i = 0; i < m_clips->clipCount(); ++i) out.push_back(m_clips->clipName(int(i)));
    return out;
}

glm::mat4 RiderRig::place(const VehicleRiderPoints& points) const {
    // The hips a little over the seat (the pelvis joint is above what sits), the body facing the seat's front.
    const glm::mat4 turn = m_turn ? glm::rotate(glm::mat4(1.0f), glm::pi<float>(), glm::vec3(0.0f, 1.0f, 0.0f)) : glm::mat4(1.0f);
    if (points.standing) return points.seat * turn; // the feet (the model's origin) where it stands
    const glm::vec3 hips = glm::vec3(turn * glm::vec4(m_hips, 1.0f));
    return points.seat * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.14f, 0.0f) - hips) * turn;
}

std::vector<glm::mat4> RiderRig::bones(const VehicleRiderPoints& points, float time) const {
    Pose pose = m_clips->restPose();
    if (m_clip >= 0) m_clips->sample(m_clip, time, true, pose);
    std::vector<glm::mat4> world = poseToModel(m_model, pose);
    const glm::mat4 inBody = glm::inverse(place(points));
    // A turn in the world as one in the body's (model) space.
    glm::mat3 body(place(points));
    for (int k = 0; k < 3; ++k) body[k] = glm::normalize(body[k]);
    const glm::quat bodyQ = glm::quat_cast(body);
    const auto inBodyTurn = [&bodyQ](const glm::quat& w) { return glm::normalize(glm::inverse(bodyQ) * w * bodyQ); };
    // Bone rotations, parents before children, each on top of the pose as it is by then, so a turn dragged in the
    // editor is the turn seen: after the leaning (which would turn it again), before the reach for the bones the reach
    // leaves alone (so the arms still reach the grips from a turned back), and after it for the ones it solves (an
    // arm's or a leg's upper and lower bone, when its hand or foot has a point), which it would undo.
    std::vector<std::pair<int, glm::quat>> turns;
    for (const auto& [name, turn] : points.boneTurns)
        if (const int b = boneOfKey(m_model, name); b >= 0) turns.emplace_back(b, inBodyTurn(turn));
    std::sort(turns.begin(), turns.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<int> solved;
    for (int side = 0; side < 2; ++side) {
        if (points.hasHand[side] && m_arm[side].valid()) solved.insert(solved.end(), { m_arm[side].upper, m_arm[side].lower });
        if (points.hasFoot[side] && m_leg[side].valid()) solved.insert(solved.end(), { m_leg[side].upper, m_leg[side].lower });
    }
    const auto isSolved = [&solved](int b) { return std::find(solved.begin(), solved.end(), b) != solved.end(); };
    // Turns the bones of `which` (the not-solved ones, or one chain's) in order.
    const auto turnAll = [&](const auto& which) {
        for (const auto& [b, turn] : turns)
            if (which(b)) {
                turnBone(m_model, pose, world, b, turn);
                world = poseToModel(m_model, pose);
            }
    };
    auto local = [&inBody](const glm::vec3& p) { return glm::vec3(inBody * glm::vec4(p, 1.0f)); };
    // In model space: elbows hang down and out, knees point forward and a little out.
    const float front = m_turn ? -1.0f : 1.0f;
    // A rider whose grips are further than an arm reaches leans forward to them, as a person does on a sports bike.
    const auto at = [&world](int bone) { return glm::vec3(world[size_t(bone)][3]); };
    const auto wristAt = [&](int side, const glm::vec3& shoulder) { // a palm short of the grip
        const glm::vec3 grip = local(points.hand[side]), toGrip = grip - shoulder;
        const float d = glm::length(toGrip);
        return d > 0.1f ? grip - toGrip / d * 0.07f : grip;
    };
    const auto outOfReach = [&] {
        float worst = 0.0f;
        for (int side = 0; side < 2; ++side) {
            const TwoBoneChain& arm = m_arm[side];
            if (!points.hasHand[side] || !arm.valid()) continue;
            const float length = glm::length(at(arm.lower) - at(arm.upper)) + glm::length(at(arm.end) - at(arm.lower));
            worst = std::max(worst, glm::length(wristAt(side, at(arm.upper)) - at(arm.upper)) - 0.97f * length);
        }
        return worst;
    };
    const int spines = int(m_spine.size());
    constexpr float kStep = 2.5f, kMost = 50.0f; // degrees
    float leant = 0.0f;
    for (float reach = outOfReach(); spines > 0 && reach > 0.0f && leant < kMost;) {
        const glm::quat step = glm::angleAxis(glm::radians(kStep * front / float(spines)), glm::vec3(1.0f, 0.0f, 0.0f));
        for (const int b : m_spine) {
            turnBone(m_model, pose, world, b, step);
            world = poseToModel(m_model, pose);
        }
        leant += kStep;
        const float now = outOfReach();
        if (now >= reach) break; // leaning no longer helps (a grip below or behind)
        reach = now;
    }
    if (m_neck >= 0 && leant > 0.0f) { // the head stays up, looking where it rides
        turnBone(m_model, pose, world, m_neck, glm::angleAxis(glm::radians(-0.7f * leant * front), glm::vec3(1.0f, 0.0f, 0.0f)));
        world = poseToModel(m_model, pose);
    }
    turnAll([&isSolved](int b) { return !isSolved(b); });
    for (int side = 0; side < 2; ++side) {
        const float out = (side == 0 ? 1.0f : -1.0f) * front; // the body's left is +X when it faces +Z
        if (points.hasHand[side] && m_arm[side].valid()) {
            const glm::vec3 elbow = glm::vec3(world[size_t(m_arm[side].lower)][3]);
            const glm::vec3 shoulder = glm::vec3(world[size_t(m_arm[side].upper)][3]);
            const glm::vec3 wrist = wristAt(side, shoulder);
            const glm::vec3 pole = points.hasElbow[side] ? local(points.elbow[side]) : elbow + glm::vec3(0.3f * out, -0.4f, -0.1f * front);
            solveTwoBone(m_model, pose, m_arm[side], wrist, pole, 1.0f, world);
            const TwoBoneChain& arm = m_arm[side];
            turnAll([&arm](int b) { return b == arm.upper || b == arm.lower; });
        }
        if (points.hasFoot[side] && m_leg[side].valid()) {
            const glm::vec3 knee = glm::vec3(world[size_t(m_leg[side].lower)][3]);
            const glm::vec3 ankle = local(points.foot[side] + glm::vec3(0.0f, 0.08f, 0.0f));
            const glm::vec3 pole = points.hasKnee[side] ? local(points.knee[side]) : knee + glm::vec3(0.15f * out, 0.1f, 0.5f * front);
            solveTwoBone(m_model, pose, m_leg[side], ankle, pole, 1.0f, world);
            const TwoBoneChain& leg = m_leg[side];
            turnAll([&leg](int b) { return b == leg.upper || b == leg.lower; });
        }
    }
    return world;
}

} // namespace khy
