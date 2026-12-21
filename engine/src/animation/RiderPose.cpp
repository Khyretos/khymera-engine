// Credit: see khy/RiderPose.h.
#include "khy/RiderPose.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <map>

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

// The shortest turn taking unit vector `from` onto unit vector `to`.
glm::quat turnOnto(const glm::vec3& from, const glm::vec3& to) {
    const float c = glm::dot(from, to);
    if (c < -0.9999f) { // opposite: half a turn about any axis across `from`
        glm::vec3 axis = glm::cross(glm::vec3(1.0f, 0.0f, 0.0f), from);
        if (glm::length(axis) < 1e-3f) axis = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), from);
        return glm::angleAxis(glm::pi<float>(), glm::normalize(axis));
    }
    const glm::vec3 axis = glm::cross(from, to);
    return glm::normalize(glm::quat(1.0f + c, axis.x, axis.y, axis.z));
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
        if (const interact::Shape* s = shape(hands[i]); s && s->kind == interact::ShapeKind::Grab) {
            glm::mat3 f(vehicle * s->local());
            for (int k = 0; k < 3; ++k) f[k] = glm::normalize(f[k]);
            out.handFrame[i] = f;
            out.handTurned[i] = s->rotationDegrees != glm::vec3(0.0f);
            out.handRadius[i] = std::max(s->halfSize.x, 0.0f);
            out.handHalfLength[i] = std::max(s->halfSize.y, 0.0f);
            out.handRoom[i] = std::max(s->fingerRoom, 0.0f);
            out.handGrip[i] = int(s->hand);
        }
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
    m_humanArm[0] = makeHumanArm(model, m_arm[0], m_arm[1]);
    m_humanArm[1] = makeHumanArm(model, m_arm[1], m_arm[0]);
    m_body = BodyShape::fit(model);
    m_capsules = measureBodyCapsules(model);
    m_hand[0] = makeHandRig(model, true);
    m_hand[1] = makeHandRig(model, false);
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
            if (score > best) { best = score; m_neck = int(k); }
        }
    }
    const int pelvis = hips >= 0 ? hips : boneNamed(model, "pelvis");
    m_pelvis = pelvis;
    for (const char* name : kDefaultWalkClips)
        if (m_walkClip < 0) m_walkClip = named(name);
    if (pelvis >= 0) m_legBones.push_back(pelvis);
    for (int side = 0; side < 2; ++side)
        if (m_leg[side].valid())
            for (size_t k = 0; k < model.bones.size(); ++k)
                if (hangsFrom(model, int(k), m_leg[side].upper) && std::find(m_legBones.begin(), m_legBones.end(), int(k)) == m_legBones.end())
                    m_legBones.push_back(int(k));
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
    // Walking while it holds on: the hips and legs from the walk clip, played at the walking speed (backwards for a
    // negative one), eased in over the first 0.3 m/s; the rest of the body keeps the standing clip, and the reach,
    // the lean and the arms below work on top as when standing.
    if (points.standing && std::abs(points.walk) > 0.01f && m_walkClip >= 0 && !m_legBones.empty()) {
        const float length = m_clips->duration(m_walkClip);
        if (length > 1e-3f) {
            float t = std::fmod(time * glm::clamp(std::abs(points.walk) / kWalkClipSpeed, 0.3f, 2.0f), length);
            if (points.walk < 0.0f) t = length - t;
            Pose step = m_clips->restPose();
            m_clips->sample(m_walkClip, t, true, step);
            const float w = glm::clamp(std::abs(points.walk) / 0.3f, 0.0f, 1.0f);
            for (const int b : m_legBones) {
                BoneTRS& to = pose[size_t(b)];
                const BoneTRS& from = step[size_t(b)];
                to.r = glm::normalize(glm::slerp(to.r, from.r, w));
                to.t = glm::mix(to.t, from.t, w);
            }
        }
    }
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
    // A hand that closes on a handle: its own turns (the hand's and its fingers', dragged in the editor) go on after the
    // fingers wrap, so Kees's corrections sit on top of the guess.
    bool closes[2] = { false, false };
    for (int side = 0; side < 2; ++side)
        closes[side] = points.hasHand[side] && points.handRadius[side] > 0.0f && m_arm[side].valid() && m_hand[side].valid();
    const auto inHand = [&](int b, int side) { return closes[side] && hangsFrom(m_model, b, m_hand[side].hand); };
    const auto isSolved = [&](int b) {
        return std::find(solved.begin(), solved.end(), b) != solved.end() || inHand(b, 0) || inHand(b, 1);
    };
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
    const auto leanStep = [&] {
        const glm::quat step = glm::angleAxis(glm::radians(kStep * front / float(spines)), glm::vec3(1.0f, 0.0f, 0.0f));
        for (const int b : m_spine) {
            turnBone(m_model, pose, world, b, step);
            world = poseToModel(m_model, pose);
        }
        leant += kStep;
    };
    // Standing with both hands on grips (a wheelbarrow's handles, a two-handed tool): the shoulders square up to them,
    // the spine turning (up to 40 degrees, shared along it) until their line lies across the way to the grips. A
    // standing clip with a turned chest (an idle's twist) otherwise keeps one shoulder back and pushes that upper arm
    // into the chest (Kees: clipping is a bug).
    if (points.standing && spines > 0 && points.hasHand[0] && points.hasHand[1] && m_arm[0].valid() && m_arm[1].valid()) {
        const glm::vec3 up(0.0f, 1.0f, 0.0f);
        const glm::vec3 l = at(m_arm[0].upper), r = at(m_arm[1].upper);
        const glm::vec3 chest = 0.5f * (l + r), grips = 0.5f * (local(points.hand[0]) + local(points.hand[1]));
        glm::vec3 across(l.x - r.x, 0.0f, l.z - r.z), to(grips.x - chest.x, 0.0f, grips.z - chest.z);
        if (glm::length(across) > 1e-3f && glm::length(to) > 0.05f) {
            across = glm::normalize(across);
            const glm::vec3 want = glm::normalize(glm::cross(up, to)); // the body's left = up x forward
            const float angle = glm::clamp(std::atan2(glm::dot(glm::cross(across, want), up), glm::dot(across, want)), glm::radians(-40.0f), glm::radians(40.0f));
            const glm::quat step = glm::angleAxis(angle / float(spines), up);
            for (const int b : m_spine) {
                turnBone(m_model, pose, world, b, step);
                world = poseToModel(m_model, pose);
            }
        }
    }
    if (points.standing && m_pelvis >= 0) {
        // Standing at grips lower than the hanging hands (a wheelbarrow's handles on its legs): as a person bends to
        // them, the back leans first (a hinge at the hips, up to 60 degrees), the hips going back as the chest goes
        // forward so the body's weight stays over the feet, which stay where the clip has them; only what the lean
        // cannot reach bends the knees (the hips going down, up to 0.35 m). BUILD's PC check: lowering and leaning
        // together walked a barrow in a deep squat.
        glm::vec3 ankles[2];
        glm::quat soles[2]; // each foot's turn: it stays on the floor as the knees bend
        // Standing still, a foot is flat on the floor: its turn and ankle height as at rest (the model's own pose has
        // its feet flat), only the way it points from the clip (BUILD's PC check: the clip's back foot stood on its
        // toes with the heel up). Walking, the walk clip's feet roll heel to toe as it has them.
        const float flatFeet = 1.0f - glm::clamp(std::abs(points.walk) / 0.3f, 0.0f, 1.0f);
        const std::vector<glm::mat4> rest = flatFeet > 0.0f ? poseToModel(m_model, m_clips->restPose()) : std::vector<glm::mat4>{};
        const auto turnOf = [](const glm::mat4& m) {
            glm::mat3 f(m);
            for (int k = 0; k < 3; ++k) f[k] = glm::normalize(f[k]);
            return glm::quat_cast(f);
        };
        for (int side = 0; side < 2; ++side)
            if (m_leg[side].valid()) {
                ankles[side] = at(m_leg[side].end);
                soles[side] = turnOf(world[size_t(m_leg[side].end)]);
                if (flatFeet > 0.0f && size_t(m_leg[side].end) < rest.size()) {
                    const glm::quat restSole = turnOf(rest[size_t(m_leg[side].end)]);
                    const glm::quat delta = glm::normalize(soles[side] * glm::inverse(restSole));
                    glm::quat yaw(delta.w, 0.0f, delta.y, 0.0f); // the part of the clip's turn about up
                    yaw = glm::length(yaw) > 1e-4f ? glm::normalize(yaw) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
                    soles[side] = glm::normalize(glm::slerp(soles[side], glm::normalize(yaw * restSole), flatFeet));
                    const float restY = glm::vec3(rest[size_t(m_leg[side].end)][3]).y;
                    ankles[side].y = glm::mix(ankles[side].y, restY, flatFeet);
                }
            }
        const int above = m_model.bones[size_t(m_pelvis)].parent;
        const glm::mat4 toParent = above >= 0 ? glm::inverse(world[size_t(above)]) : glm::mat4(1.0f);
        const auto moveHips = [&](const glm::vec3& by) {
            pose[size_t(m_pelvis)].t += glm::vec3(toParent * glm::vec4(by, 0.0f));
            world = poseToModel(m_model, pose);
        };
        constexpr float kDrop = 0.015f, kLowest = 0.35f, kStandLean = 60.0f, kTorso = 0.2f; // m, m, degrees, m
        float lowered = 0.0f, back = 0.0f;
        // 1. The lean: the least that reaches the grips, else the one that comes nearest (a small lean barely lowers
        // the shoulders, so every step up to the most is tried, not only while each helps).
        // The lean is toward the grips (worked out from where they are, not from which way the model faces).
        glm::vec3 toGrips(0.0f);
        for (int side = 0; side < 2; ++side)
            if (points.hasHand[side] && m_arm[side].valid()) toGrips += local(points.hand[side]) - at(m_arm[side].upper);
        toGrips.y = 0.0f;
        if (spines > 0 && glm::length(toGrips) > 1e-3f && outOfReach() > 0.0f) {
            toGrips = glm::normalize(toGrips);
            const glm::vec3 leanAxis = glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), toGrips); // a turn about it tips up toward the grips
            // Most of it a hinge at the hips (the pelvis tips; the legs are bent back under it below), the rest along the
            // spine: a back that only curls barely brings the shoulders down.
            const glm::quat hinge = glm::angleAxis(glm::radians(kStep * 0.7f), leanAxis);
            const glm::quat curl = glm::angleAxis(glm::radians(kStep * 0.3f / float(spines)), leanAxis);
            const glm::vec3 hipsAt = glm::vec3(world[size_t(m_pelvis)][3]);
            Pose best = pose;
            float bestReach = outOfReach(), bestLeant = 0.0f, bestBack = 0.0f;
            while (leant < kStandLean) {
                turnBone(m_model, pose, world, m_pelvis, hinge);
                world = poseToModel(m_model, pose);
                for (const int b : m_spine) {
                    turnBone(m_model, pose, world, b, curl);
                    world = poseToModel(m_model, pose);
                }
                leant += kStep;
                // The hips go back as the chest goes forward, so the weight stays over the feet.
                back = kTorso * std::sin(glm::radians(leant));
                moveHips(hipsAt - toGrips * back - glm::vec3(world[size_t(m_pelvis)][3]));
                const float now = outOfReach();
                if (now < bestReach - 1e-4f) { best = pose; bestReach = now; bestLeant = leant; bestBack = back; }
                if (now <= 0.0f) break;
            }
            pose = best;
            world = poseToModel(m_model, pose);
            leant = bestLeant;
            back = bestBack;
        }
        // 2. The knees, for what is still out of reach.
        for (float reach = outOfReach(); reach > 0.0f && lowered < kLowest;) {
            moveHips(glm::vec3(0.0f, -kDrop, 0.0f));
            lowered += kDrop;
            const float now = outOfReach();
            if (now >= reach) break;
            reach = now;
        }
        if (lowered > 0.0f || back > 0.0f) {
            for (int side = 0; side < 2; ++side)
                if (m_leg[side].valid() && !points.hasFoot[side]) {
                    const glm::vec3 knee = at(m_leg[side].lower);
                    // Twice: the first pass bends in the plane the knee had, which can fall short when the clip's knee
                    // points away from the pole (BUILD's PC check: the back foot 3 cm into the floor, tipped); the second
                    // bends in the pole's plane. The better of the two is kept.
                    const glm::vec3 pole = knee + glm::vec3(0.0f, 0.0f, 0.5f * front);
                    solveTwoBone(m_model, pose, m_leg[side], ankles[side], pole, 1.0f, world);
                    const Pose once = pose;
                    const float missOnce = glm::length(at(m_leg[side].end) - ankles[side]);
                    solveTwoBone(m_model, pose, m_leg[side], ankles[side], pole, 1.0f, world);
                    if (glm::length(at(m_leg[side].end) - ankles[side]) > missOnce) pose = once;
                    world = poseToModel(m_model, pose);
                    // The foot as the clip had it (BUILD's PC check: a bent leg tipped its foot off the floor).
                    glm::mat3 f(world[size_t(m_leg[side].end)]);
                    for (int k = 0; k < 3; ++k) f[k] = glm::normalize(f[k]);
                    turnBone(m_model, pose, world, m_leg[side].end, glm::normalize(soles[side] * glm::inverse(glm::quat_cast(f))));
                    world = poseToModel(m_model, pose);
                }
            world = poseToModel(m_model, pose);
        }
    } else
        for (float reach = outOfReach(); spines > 0 && reach > 0.0f && leant < kMost;) {
            leanStep();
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
            glm::vec3 wrist = wristAt(side, shoulder);
            const glm::vec3 pole = points.hasElbow[side] ? local(points.elbow[side]) : elbow + glm::vec3(0.3f * out, -0.4f, -0.1f * front);
            // A turned grab shape says how the handle lies: the hand turns so its palm lies on the handle (the palm's
            // +Z into it, its +Y along it, whichever way along is the smaller turn) and the wrist goes where that puts
            // the palm on the handle's skin.
            const HandRig& hr = m_hand[side];
            const glm::vec3 grip = local(points.hand[side]);
            const float radius = points.handRadius[side];
            bool turnHand = false;
            glm::quat handWant(1.0f, 0.0f, 0.0f, 0.0f);
            glm::vec3 along(0.0f), into(0.0f);
            if (closes[side] && points.handTurned[side]) {
                glm::mat3 frame = glm::mat3(inBody) * points.handFrame[side];
                for (int k = 0; k < 3; ++k) frame[k] = glm::normalize(frame[k]);
                into = -frame[2];
                const glm::mat4 palm = world[size_t(hr.hand)] * hr.palm;
                const glm::vec3 palmY = glm::normalize(glm::vec3(palm[1])), palmZ = glm::normalize(glm::vec3(palm[2]));
                // Two turns: the palm's +Z onto `into`, then about it the palm's +Y onto `along` (any handedness).
                const glm::quat first = turnOnto(palmZ, into);
                const glm::vec3 y1 = first * palmY;
                // Which way along is the smaller turn is judged after the first turn, where the second one starts: judged
                // on the clip's palm before it, a palm lying across the handle could pick the way more than 90 degrees
                // round, past the wrist's range, and the hand stopped beside the handle (soucouyant 49e3e11e1, left hand
                // at a 0.6 m grip: palm 90 degrees off; another compiler's rounding picked the other way and passed).
                along = glm::dot(frame[1], y1) < 0.0f ? -frame[1] : frame[1];
                const glm::vec3 a = glm::normalize(y1 - into * glm::dot(y1, into)), b = glm::normalize(along - into * glm::dot(along, into));
                const glm::quat second = glm::angleAxis(std::atan2(glm::dot(glm::cross(a, b), into), glm::dot(a, b)), into);
                const glm::quat turn = glm::normalize(second * first);
                glm::mat3 hand(world[size_t(hr.hand)]);
                for (int k = 0; k < 3; ++k) hand[k] = glm::normalize(hand[k]);
                handWant = glm::normalize(turn * glm::quat_cast(hand));
                const glm::vec3 wristToPalm = glm::vec3(palm[3] - world[size_t(hr.hand)][3]);
                wrist = grip - into * radius - turn * wristToPalm;
                turnHand = true;
            }
            if (turnHand) {
                // A person's arm (khy::solveHumanArm): the elbow a hinge, the shoulder, forearm and wrist within their
                // ranges, the hand turned onto the handle as far as the wrist allows (Kees: within joint limits).
                // How far the hand ends from the turn and place asked for: radians + decimetres.
                const auto reach = [&](Pose& toPose, std::vector<glm::mat4>& toWorld, const glm::vec3* elbowAt) {
                    ArmGoal goal;
                    goal.hand = wrist;
                    goal.handRotation = handWant;
                    if (elbowAt) goal.elbowToward = *elbowAt;
                    if (m_body.valid()) {
                        // Round the body (Kees: clipping is a bug): the elbow swings out rather than the upper arm going
                        // into the chest; the hand stays on its handle (it may give 2 cm at most).
                        BodyAvoid avoid;
                        avoid.maxShift = 0.02f;
                        avoid.headTilt = 0.0f;
                        solveHumanArm(m_model, toPose, m_humanArm[side], goal, m_body, avoid, nullptr, ArmLimits{}, toWorld);
                    } else {
                        solveHumanArm(m_model, toPose, m_humanArm[side], goal, ArmLimits{}, toWorld);
                    }
                    glm::mat3 got(toWorld[size_t(hr.hand)]);
                    for (int k = 0; k < 3; ++k) got[k] = glm::normalize(got[k]);
                    const float same = std::min(1.0f, std::abs(glm::dot(glm::normalize(glm::quat_cast(got)), handWant)));
                    return 2.0f * std::acos(same) + 10.0f * glm::length(glm::vec3(toWorld[size_t(hr.hand)][3]) - wrist);
                };
                const Pose before = pose;
                const std::vector<glm::mat4> worldBefore = world;
                float miss = reach(pose, world, points.hasElbow[side] ? &pole : nullptr);
                // Past the wrist's range with the elbow where the clip has it, the palm stops beside the handle: a person
                // moves the elbow. Some places round the arm are tried and the one that brings the hand closest is kept
                // (an elbow the thing itself places stays where it says).
                if (miss > 0.1f && !points.hasElbow[side]) {
                    const glm::vec3 reachWay = wrist - shoulder;
                    const glm::vec3 axis = glm::length(reachWay) > 1e-4f ? glm::normalize(reachWay) : glm::vec3(0.0f, -1.0f, 0.0f);
                    for (const float degrees : { 0.0f, 25.0f, -25.0f, 50.0f, -50.0f, 80.0f, -80.0f }) {
                        const glm::vec3 to = shoulder + glm::angleAxis(glm::radians(degrees), axis) * (pole - shoulder);
                        Pose tryPose = before;
                        std::vector<glm::mat4> tryWorld = worldBefore;
                        const float m = reach(tryPose, tryWorld, &to);
                        if (m < miss - 0.001f) {
                            miss = m;
                            pose = std::move(tryPose);
                            world = std::move(tryWorld);
                        }
                    }
                }
            } else
                solveTwoBone(m_model, pose, m_arm[side], wrist, pole, 1.0f, world);
            const TwoBoneChain& arm = m_arm[side];
            turnAll([&arm](int b) { return b == arm.upper || b == arm.lower; });
            if (closes[side]) {
                // The fingers close on the handle until they touch it (khy::wrapFingers). Unturned: a handle as thick as
                // the shape across the palm as the clip holds it.
                const glm::mat4 palm = world[size_t(hr.hand)] * hr.palm;
                if (!turnHand) {
                    along = glm::normalize(glm::vec3(palm[1]));
                    into = glm::normalize(glm::vec3(palm[2]));
                }
                const glm::vec3 centre = turnHand ? grip : glm::vec3(palm[3]) + into * radius;
                const float half = std::max(points.handHalfLength[side], 0.05f);
                GripSurface surface;
                surface.capsules.push_back({ centre - along * half, centre + along * half, radius + points.handRoom[side] });
                // Power: every finger. Pinch: thumb, index and middle. Trigger: the index finger stays out.
                static constexpr float kPower[4] = { 1.0f, 1.0f, 1.0f, 1.0f }, kPinch[4] = { 1.0f, 1.0f, 0.0f, 0.0f },
                                       kTrigger[4] = { 0.0f, 1.0f, 1.0f, 1.0f };
                const auto kind = interact::Hand(points.handGrip[side]);
                const float* fingers = kind == interact::Hand::Pinch ? kPinch : kind == interact::Hand::Trigger ? kTrigger : kPower;
                wrapFingers(m_model, pose, hr, surface, 1.0f, 1.0f, world, fingers);
                turnAll([&](int b) { return inHand(b, side); });
            }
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

interact::HandDetours RiderRig::planBetween(const interact::KeyPose& from, const interact::KeyPose& to,
                                            const std::function<VehicleRiderPoints(const interact::KeyPose&)>& pointsOf, float time) const {
    interact::HandDetours plan;
    if (m_capsules.size() == 0) return plan;
    const auto pairOf = [](const BodyClip& c) { return std::make_pair(std::min(c.a, c.b), std::max(c.a, c.b)); };
    // What the poses clip themselves: those pairs count only deeper than that (as the Studio's report counts them).
    std::map<std::pair<int, int>, float> own;
    for (const interact::KeyPose* k : { &from, &to })
        for (const BodyClip& c : findBodyClipping(m_capsules, bones(pointsOf(*k), time))) own[pairOf(c)] = std::max(own[pairOf(c)], c.depth);
    constexpr int kSamples = 60; // as fine as the Studio's frames: a clip between coarser samples was still a clip
    // How much the move clips past the poses, summed over its frames, and per frame (for where the detour must be out).
    const auto score = [&](const interact::HandDetours& d, std::vector<float>* each) {
        float sum = 0.0f;
        for (int i = 1; i < kSamples; ++i) {
            float frame = 0.0f;
            for (const BodyClip& c : findBodyClipping(m_capsules, bones(pointsOf(interact::inBetween(from, to, float(i) / float(kSamples), d)), time))) {
                const auto it = own.find(pairOf(c));
                frame = std::max(frame, c.depth - (it != own.end() ? it->second + 0.005f : 0.0f));
            }
            sum += frame;
            if (each) each->push_back(frame);
        }
        return sum;
    };
    std::vector<float> frames;
    float now = score(plan, &frames);
    if (now <= 0.0f) return plan;
    // Each hand in turn, twice: the second pass fits each hand to the other's detour.
    for (int pass = 0; pass < 4 && now > 0.0f; ++pass) {
        const int side = pass % 2;
        const char* name = side == 0 ? "hand_l" : "hand_r";
        const interact::Shape *a = nullptr, *b = nullptr;
        for (const interact::Shape& s : from.shapes)
            if (s.name == name) a = &s;
        for (const interact::Shape& s : to.shapes)
            if (s.name == name) b = &s;
        if (!a || !b || !a->bone.empty() || !b->bone.empty()) continue;
        const glm::vec3 path = b->position - a->position;
        if (glm::length(path) < 0.01f) continue;
        const glm::vec3 dir = glm::normalize(path);
        // Out over the stretch of the move that clips (in the limbs' own easing: t through limbT), with room to ease.
        float first = 1.0f, last = 0.0f;
        for (size_t i = 0; i < frames.size(); ++i)
            if (frames[i] > 0.0f) {
                const float x = std::clamp(float(i + 1) / float(kSamples) / 0.8f, 0.0f, 1.0f);
                const float u = x * x * x * (x * (x * 6.0f - 15.0f) + 10.0f);
                first = std::min(first, u); last = std::max(last, u);
            }
        glm::vec3 e1 = glm::cross(dir, glm::vec3(0.0f, 1.0f, 0.0f));
        if (glm::length(e1) < 1e-3f) e1 = glm::cross(dir, glm::vec3(1.0f, 0.0f, 0.0f));
        e1 = glm::normalize(e1);
        const glm::vec3 e2 = glm::normalize(glm::cross(dir, e1));
        interact::HandDetours best = plan;
        float bestScore = now, bestFar = 1e9f;
        for (int k = 0; k < 8; ++k) {
            const float ang = float(k) * glm::quarter_pi<float>();
            const glm::vec3 side3 = e1 * std::cos(ang) + e2 * std::sin(ang);
            for (const float far : { 0.04f, 0.07f, 0.1f, 0.14f, 0.19f, 0.25f, 0.32f, 0.4f }) {
                interact::HandDetours trial = plan;
                interact::HandDetour& h = trial.hand[side];
                h.on = true;
                h.from = std::clamp(first - 0.12f, 0.05f, 0.9f);
                h.to = std::clamp(last + 0.12f, h.from, 0.95f);
                h.way = side3 * far;
                const float sc = score(trial, nullptr);
                if (sc < bestScore - 1e-5f || (sc <= bestScore + 1e-5f && sc <= 1e-5f && far < bestFar)) {
                    best = trial;
                    bestScore = sc;
                    bestFar = far;
                }
                if (sc <= 1e-5f) break; // the least way out this way; further only goes further
            }
        }
        plan = best;
        frames.clear();
        now = score(plan, &frames);
    }
    return plan;
}

} // namespace khy
