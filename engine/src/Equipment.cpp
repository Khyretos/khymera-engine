#include "khy/Equipment.h"

#include "khy/Interactions.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cctype>

#include <chrono>
#include <cmath>
#include <mutex>

namespace khy {

namespace {

glm::vec3 positionOf(const glm::mat4& m) { return glm::vec3(m[3]); }

// Rotation of a transform that may carry (uniform) scale.
glm::quat rotationOf(const glm::mat4& m) {
    glm::mat3 r(m);
    for (int i = 0; i < 3; ++i) {
        const float len = glm::length(r[i]);
        if (len > 1e-8f) r[i] /= len;
    }
    return glm::normalize(glm::quat_cast(r));
}

int findBone(const ModelData& model, const std::string& name) {
    const std::string want = canonicalBoneName(name);
    for (size_t i = 0; i < model.bones.size(); ++i)
        if (canonicalBoneName(model.bones[i].name) == want) return static_cast<int>(i);
    return -1;
}

std::vector<glm::mat4> restWorld(const ModelData& model) {
    std::vector<glm::mat4> w(model.bones.size());
    for (size_t b = 0; b < model.bones.size(); ++b)
        w[b] = model.bones[b].parent >= 0 ? w[static_cast<size_t>(model.bones[b].parent)] * model.bones[b].localRest : model.bones[b].localRest;
    return w;
}

// A right-handed frame from +Y and +Z (Z kept, Y made perpendicular) at `origin`.
glm::mat4 frameYZ(const glm::vec3& origin, glm::vec3 y, glm::vec3 z) {
    z = glm::normalize(z);
    y = y - z * glm::dot(y, z);
    y = glm::length(y) > 1e-6f ? glm::normalize(y) : glm::normalize(glm::cross(z, glm::vec3(1, 0, 0)));
    const glm::vec3 x = glm::cross(y, z);
    return glm::mat4(glm::vec4(x, 0.0f), glm::vec4(y, 0.0f), glm::vec4(z, 0.0f), glm::vec4(origin, 1.0f));
}

float percentile(std::vector<float>& v, float fraction) {
    if (v.empty()) return 0.0f;
    const size_t k = std::min(v.size() - 1, static_cast<size_t>(std::lround(fraction * static_cast<float>(v.size() - 1))));
    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(k), v.end());
    return v[k];
}

} // namespace

// ---------------------------------------------------------------------
// Hands

HandRig makeHandRig(const ModelData& model, bool left) {
    HandRig h;
    h.left = left;
    const std::string side = left ? "_l" : "_r";
    h.hand = findBone(model, "hand" + side);
    if (h.hand < 0) h.hand = findBone(model, left ? "lefthand" : "righthand");
    if (h.hand < 0) return h;
    static const char* names[4] = { "index", "middle", "ring", "pinky" };
    for (int f = 0; f < 4; ++f)
        for (int k = 0; k < 4; ++k) h.finger[f][k] = findBone(model, std::string(names[f]) + "_0" + std::to_string(k + 1) + side);
    for (int k = 0; k < 4; ++k) h.thumb[k] = findBone(model, "thumb_0" + std::to_string(k + 1) + side);
    // Synty's two-finger rigs: one "Finger_0N" chain stands for middle, ring
    // and pinky. They share it, and curl together.
    for (int f = 2; f < 4; ++f)
        if (h.finger[f][0] < 0 && h.finger[1][0] >= 0)
            for (int k = 0; k < 4; ++k) h.finger[f][k] = h.finger[1][k];

    const std::vector<glm::mat4> rest = restWorld(model);
    auto at = [&](int b) { return positionOf(rest[static_cast<size_t>(b)]); };
    const glm::mat4 toHand = glm::inverse(rest[static_cast<size_t>(h.hand)]);
    const glm::quat toHandR = glm::inverse(rotationOf(rest[static_cast<size_t>(h.hand)]));
    const glm::vec3 W = at(h.hand);
    // Tip lengths: a tip bone, else most of the middle segment's length.
    for (int f = 0; f < 4; ++f) {
        const int* s = h.finger[f];
        if (s[1] >= 0 && s[2] >= 0) h.fingerTip[f] = s[3] >= 0 ? glm::length(at(s[3]) - at(s[2])) : glm::length(at(s[2]) - at(s[1])) * 0.85f;
    }
    if (h.thumb[1] >= 0 && h.thumb[2] >= 0) h.thumbTip = h.thumb[3] >= 0 ? glm::length(at(h.thumb[3]) - at(h.thumb[2])) : glm::length(at(h.thumb[2]) - at(h.thumb[1])) * 0.9f;

    const int index = h.finger[0][0], middle = h.finger[1][0], ring = h.finger[2][0], pinky = h.finger[3][0];
    if (index < 0 || middle < 0 || pinky < 0) {
        // No fingers: the palm half-way along the hand's own axis.
        glm::vec3 fwd = glm::vec3(0, 1, 0);
        for (size_t b = 0; b < model.bones.size(); ++b)
            if (model.bones[b].parent == h.hand) fwd = glm::normalize(at(static_cast<int>(b)) - W);
        h.fingers = glm::normalize(toHandR * fwd);
        h.palm = glm::translate(glm::mat4(1.0f), h.fingers * (h.knuckles * 0.6f));
        return h;
    }
    const glm::vec3 kn = ring >= 0 ? (at(index) + at(middle) + at(ring) + at(pinky)) * 0.25f : (at(index) + at(middle) + at(pinky)) / 3.0f;
    const glm::vec3 F = glm::normalize(at(middle) - W);
    glm::vec3 T = at(index) - at(pinky);
    T = glm::normalize(T - F * glm::dot(T, F));
    // A right hand's palm faces cross(thumb side, fingers); a left hand is its mirror.
    const glm::vec3 N = glm::normalize(left ? glm::cross(F, T) : glm::cross(T, F));
    h.knuckles = glm::length(at(middle) - W);
    h.fingers = glm::normalize(toHandR * F);
    h.thumbSide = glm::normalize(toHandR * T);
    h.palmNormal = glm::normalize(toHandR * N);

    // The palm's skin: how far the hand's own vertices reach out of the
    // palm from its middle (the mesh, when there is one).
    const glm::vec3 C = W + (kn - W) * 0.62f;
    float skin = h.knuckles * 0.16f;
    float fingerR = h.knuckles * 0.09f;
    if (!model.meshes.empty()) {
        std::vector<glm::mat4> locals(model.bones.size());
        for (size_t b = 0; b < model.bones.size(); ++b) locals[b] = model.bones[b].localRest;
        const std::vector<glm::mat4> skinM = computeSkinMatrices(model, locals);
        std::vector<float> out, radii;
        const int mid2 = h.finger[1][1], mid3 = h.finger[1][2];
        for (const ModelMesh& mesh : model.meshes)
            for (const ModelVertex& v : mesh.vertices) {
                int best = 0;
                for (int k = 1; k < 4; ++k)
                    if (v.weights[k] > v.weights[best]) best = k;
                if (v.weights[best] <= 0.0f) continue;
                const int bone = static_cast<int>(v.joints[best]);
                if (bone != h.hand && bone != mid2) continue;
                glm::vec3 p, n;
                skinVertex(v, skinM, p, n);
                if (bone == h.hand) {
                    // Only the palm's middle: near C across the hand.
                    const glm::vec3 d = p - C;
                    if (std::abs(glm::dot(d, F)) < h.knuckles * 0.3f && std::abs(glm::dot(d, T)) < h.knuckles * 0.35f) out.push_back(glm::dot(d, N));
                } else if (mid3 >= 0) {
                    const glm::vec3 a = at(mid2), b = at(mid3);
                    const glm::vec3 ab = b - a;
                    const float t = glm::dot(p - a, ab) / std::max(1e-8f, glm::dot(ab, ab));
                    if (t > 0.2f && t < 0.8f) radii.push_back(glm::length(p - (a + ab * t)));
                }
            }
        if (out.size() >= 6) skin = std::max(0.004f, percentile(out, 0.9f));
        if (radii.size() >= 6) fingerR = std::max(0.004f, percentile(radii, 0.6f));
    }
    h.fingerRadius = fingerR;
    // The handle lies across the palm from the heel of the hand toward the
    // index knuckle: along the thumb side, tipped toward the fingers.
    const glm::mat4 palmModel = frameYZ(C + N * skin, T + F * 0.45f, N);
    h.palm = toHand * palmModel;
    return h;
}

namespace {

// Human finger joint ranges (degrees): knuckle, middle, tip; the thumb's.
constexpr float kFingerMax[3] = { 90.0f, 105.0f, 75.0f };
constexpr float kThumbMax[3] = { 40.0f, 50.0f, 65.0f };
// How far each joint bends back past straight (hyperextension), kept under a person's: the American Academy of
// Orthopaedic Surgeons' average ranges give about 45 at the finger knuckle, 0 in the middle, 10 at the tip; the thumb's
// tip about 20 (AAOS, "Joint Motion: Method of Measuring and Recording", 1965). A little under, so it never looks forced.
constexpr float kFingerBack[3] = { 30.0f, 5.0f, 10.0f };
constexpr float kThumbBack[3] = { 40.0f, 10.0f, 20.0f }; // the first joint is the thumb's base (CMC), which opens wide (AAOS: about 50 radial abduction)

// A segment (capsule `seg`) against a box: sampled along it, the distance from the point to the block under the radius.
bool touchesBox(const Capsule& seg, const GripSurface::Box& b) {
    const glm::mat4 inv = glm::inverse(b.frame);
    for (int i = 0; i <= 4; ++i) {
        const glm::vec3 p = glm::vec3(inv * glm::vec4(glm::mix(seg.a, seg.b, static_cast<float>(i) * 0.25f), 1.0f));
        const glm::vec3 d = glm::max(glm::abs(p) - b.half, glm::vec3(0.0f));
        if (glm::dot(d, d) < seg.radius * seg.radius) return true;
    }
    return false;
}

// A segment against a convex hull: sampled along it, a point within the radius of it is behind every plane pushed out by
// the radius (exact over a face, a little early round an edge or a corner: the finger stops a hair before it there).
bool touchesHull(const Capsule& seg, const GripSurface::Hull& h) {
    if (h.planes.empty()) return false;
    for (int i = 0; i <= 4; ++i) {
        const glm::vec3 p = glm::mix(seg.a, seg.b, static_cast<float>(i) * 0.25f);
        bool inside = true;
        for (const GripSurface::Plane& pl : h.planes)
            if (glm::dot(p - pl.point, pl.normal) >= seg.radius) {
                inside = false;
                break;
            }
        if (inside) return true;
    }
    return false;
}

bool touches(const Capsule& seg, const GripSurface& s) {
    for (const GripSurface::Box& b : s.boxes)
        if (touchesBox(seg, b)) return true;
    for (const GripSurface::Hull& h : s.hulls)
        if (touchesHull(seg, h)) return true;
    for (const Capsule& c : s.capsules) {
        glm::vec3 dir;
        if (capsuleOverlap(seg, c, dir) > 0.0f) return true;
    }
    for (const GripSurface::Plane& p : s.planes)
        if (glm::dot(seg.a - p.point, p.normal) < seg.radius || glm::dot(seg.b - p.point, p.normal) < seg.radius) return true;
    return false;
}

} // namespace

namespace {
// A finger or thumb as a BendChain: joints bones[0..2], the tip bones[3] or `tip` m on, bending toward the palm.
BendChain digitChain(const int* bones, float tip, const float* maxDeg, const float* extendDeg, const glm::vec3& palm, float radius) {
    BendChain c;
    if (bones[0] < 0 || bones[1] < 0 || bones[2] < 0) return c;
    c.bones = { bones[0], bones[1], bones[2] };
    if (bones[3] >= 0) c.bones.push_back(bones[3]);
    else c.tipLength = tip;
    c.maxDegrees = { maxDeg[0], maxDeg[1], maxDeg[2] };
    c.extendDegrees = { extendDeg[0], extendDeg[1], extendDeg[2] };
    c.bendToward = palm;
    c.radius = radius;
    return c;
}
} // namespace

int conformChain(const ModelData& model, Pose& pose, const std::vector<glm::mat4>& world, const BendChain& chain, const GripSurface& surface, float close) {
    const size_t nb = chain.bones.size();
    if (nb < 2 && !(nb == 1 && chain.tipLength > 0.0f)) return 0;
    if (close <= 0.0f) return 0;
    for (int b : chain.bones)
        if (b < 0 || static_cast<size_t>(b) >= world.size() || static_cast<size_t>(b) >= pose.size()) return 0;
    // The chain's points: each bone, then the tip.
    std::vector<glm::vec3> p;
    std::vector<glm::quat> rot;
    p.reserve(nb + 1);
    for (int b : chain.bones) {
        p.push_back(positionOf(world[static_cast<size_t>(b)]));
        rot.push_back(rotationOf(world[static_cast<size_t>(b)]));
    }
    if (chain.tipLength > 0.0f) {
        const glm::vec3 d = nb >= 2 ? p[nb - 1] - p[nb - 2] : rot[0] * glm::vec3(0.0f, 1.0f, 0.0f);
        p.push_back(p[nb - 1] + (glm::length(d) > 1e-6f ? glm::normalize(d) : glm::vec3(0.0f, 1.0f, 0.0f)) * chain.tipLength);
    }
    const size_t joints = p.size() - 1; // each joint turns the points past it
    const int parent = model.bones[static_cast<size_t>(chain.bones[0])].parent;
    glm::quat parentRot = parent >= 0 ? rotationOf(world[static_cast<size_t>(parent)]) : glm::quat(1, 0, 0, 0);
    int touched = 0;
    for (size_t j = 0; j < joints; ++j) {
        glm::vec3 axis(0.0f);
        if (j < chain.hinges.size() && glm::length(chain.hinges[j]) > 1e-6f) axis = rot[j] * chain.hinges[j];
        else axis = glm::cross(p[j + 1] - p[j], chain.bendToward);
        if (glm::length(axis) < 1e-6f) {
            parentRot = rot[j];
            continue;
        }
        axis = glm::normalize(axis);
        auto hit = [&](float angle) {
            const glm::quat q = glm::angleAxis(angle, axis);
            glm::vec3 prev = p[j];
            for (size_t k = j + 1; k < p.size(); ++k) {
                const glm::vec3 next = p[j] + q * (p[k] - p[j]);
                if (touches({ prev, next, chain.radius }, surface)) return true;
                prev = next;
            }
            return false;
        };
        const float maxA = glm::radians(j < chain.maxDegrees.size() ? chain.maxDegrees[j] : 90.0f) * close;
        float angle = 0.0f;
        if (hit(0.0f)) {
            ++touched;
            // Already in: bend back out, at most extendDegrees, to the first angle clear of it (then halve to the contact).
            const float back = glm::radians(j < chain.extendDegrees.size() ? chain.extendDegrees[j] : 0.0f);
            if (back > 0.0f) {
                const int steps = std::max(1, chain.steps);
                float in = 0.0f, out = 1.0f;
                for (int i = 1; i <= steps; ++i) {
                    const float a = -back * static_cast<float>(i) / static_cast<float>(steps);
                    if (!hit(a)) {
                        out = a;
                        break;
                    }
                    in = a;
                }
                if (out > 0.0f) {
                    angle = -back; // never clear within its range: as far out as it goes
                } else {
                    for (int i = 0; i < chain.refine; ++i) {
                        const float m = (in + out) * 0.5f;
                        (hit(m) ? in : out) = m;
                    }
                    angle = out;
                }
            }
        } else {
            const int steps = std::max(1, chain.steps);
            float lo = 0.0f, hi = -1.0f;
            for (int i = 1; i <= steps; ++i) {
                const float a = maxA * static_cast<float>(i) / static_cast<float>(steps);
                if (hit(a)) {
                    hi = a;
                    break;
                }
                lo = a;
            }
            if (hi < 0.0f) {
                angle = maxA;
            } else {
                for (int i = 0; i < chain.refine; ++i) {
                    const float m = (lo + hi) * 0.5f;
                    (hit(m) ? hi : lo) = m;
                }
                angle = lo;
                ++touched;
            }
        }
        if (angle != 0.0f && j < nb) {
            const glm::quat q = glm::angleAxis(angle, axis);
            for (size_t k = j + 1; k < p.size(); ++k) p[k] = p[j] + q * (p[k] - p[j]);
            BoneTRS& bt = pose[static_cast<size_t>(chain.bones[j])];
            bt.r = glm::normalize(glm::angleAxis(angle, glm::inverse(parentRot) * axis) * bt.r);
            for (size_t k = j; k < nb; ++k) rot[k] = q * rot[k];
        }
        parentRot = rot[j];
    }
    return touched;
}

void wrapFingers(const ModelData& model, Pose& pose, const HandRig& hand, const GripSurface& surface, float close, float thumb, const float* fingerClose) {
    if (!hand.valid() || close <= 0.0f) return;
    std::vector<glm::mat4> world = poseToModel(model, pose);
    wrapFingers(model, pose, hand, surface, close, thumb, world, fingerClose);
}

void wrapFingers(const ModelData& model, Pose& pose, const HandRig& hand, const GripSurface& surface, float close, float thumb,
                 std::vector<glm::mat4>& world, const float* fingerClose) {
    if (!hand.valid() || close <= 0.0f) return;
    // Every finger reads the bones as they were before any curled (as one
    // pass over a copy of the skeleton would), then the hand's bones are
    // brought up to date once.
    const glm::vec3 palm = glm::normalize(rotationOf(world[static_cast<size_t>(hand.hand)]) * hand.palmNormal);
    for (int f = 0; f < 4; ++f) {
        bool shared = false; // a chain several fingers share curls once
        for (int g = 0; g < f; ++g) shared = shared || (hand.finger[f][0] >= 0 && hand.finger[f][0] == hand.finger[g][0]);
        if (shared) continue;
        conformChain(model, pose, world, digitChain(hand.finger[f], hand.fingerTip[f], kFingerMax, kFingerBack, palm, hand.fingerRadius), surface,
                     close * (fingerClose ? fingerClose[f] : 1.0f));
    }
    if (thumb > 0.0f) conformChain(model, pose, world, digitChain(hand.thumb, hand.thumbTip, kThumbMax, kThumbBack, palm, hand.fingerRadius * 1.1f), surface, close * thumb);
    updateModelBelow(model, pose, hand.hand, world);
}

// ---------------------------------------------------------------------
// Equipment

const char* equipSlotName(EquipSlot slot) {
    switch (slot) {
    case EquipSlot::LeftHand: return "left hand";
    case EquipSlot::RightHand: return "right hand";
    case EquipSlot::Back: return "back";
    case EquipSlot::HipLeft: return "left hip";
    case EquipSlot::HipRight: return "right hip";
    case EquipSlot::Head: return "head";
    case EquipSlot::Count: break;
    }
    return "?";
}

Equippable::Equippable() { worn.fill(glm::mat4(1.0f)); }

int Equippable::grip(const std::string& n) const {
    for (size_t i = 0; i < grips.size(); ++i)
        if (grips[i].name == n) return static_cast<int>(i);
    return -1;
}

Equipment::Equipment(const ModelData& model) {
    m_hands[0] = makeHandRig(model, true);
    m_hands[1] = makeHandRig(model, false);
    m_sockets[static_cast<size_t>(EquipSlot::LeftHand)] = m_hands[0].palmSocket();
    m_sockets[static_cast<size_t>(EquipSlot::RightHand)] = m_hands[1].palmSocket();
    // Worn places on the body's surface: behind the upper chest, out from
    // each hip, on top of the head (from the fitted body shape).
    const BodyShape body = BodyShape::fit(model);
    const std::vector<glm::mat4> rest = restWorld(model);
    const glm::vec3 up(0, 1, 0), fwd = modelForward(model), right = glm::normalize(glm::cross(fwd, up));
    auto place = [&](EquipSlot slot, BodyPart part, const glm::vec3& out, bool atEnd) {
        const BodyShape::Part* p = body.part(part);
        if (!p) return;
        const Capsule c = body.posed(*p, rest);
        // The middle of the capsule, or (a hip) its end on the `out` side.
        glm::vec3 origin = (c.a + c.b) * 0.5f;
        if (atEnd) origin = glm::dot(c.b - c.a, out) > 0.0f ? c.b : c.a;
        m_sockets[static_cast<size_t>(slot)] = { p->bone, glm::inverse(rest[static_cast<size_t>(p->bone)]) * frameYZ(origin + out * c.radius, up, out) };
    };
    place(EquipSlot::Back, BodyPart::UpperChest, -fwd, false);
    place(EquipSlot::HipLeft, BodyPart::Pelvis, -right, true);
    place(EquipSlot::HipRight, BodyPart::Pelvis, right, true);
    if (const BodyShape::Part* p = body.part(BodyPart::Head)) {
        const Capsule c = body.posed(*p, rest);
        m_sockets[static_cast<size_t>(EquipSlot::Head)] = { p->bone, glm::inverse(rest[static_cast<size_t>(p->bone)]) * frameYZ(c.a + up * c.radius, fwd, up) };
    }
}

bool Equipment::equip(EquipSlot slot, const Equippable& item, int grip) {
    const size_t s = static_cast<size_t>(slot);
    if (s >= kEquipSlots || !(item.slots & slotBit(slot))) return false;
    const bool hand = slot == EquipSlot::LeftHand || slot == EquipSlot::RightHand;
    if (hand && (grip < 0 || grip >= static_cast<int>(item.grips.size()))) return false;
    m_items[s] = { &item, hand ? grip : 0 };
    return true;
}

void Equipment::unequip(EquipSlot slot) { m_items[static_cast<size_t>(slot)] = Held{}; }

glm::mat4 Equipment::inHand(int side, const Equippable& item, int grip) const {
    if (grip < 0 || grip >= static_cast<int>(item.grips.size())) return glm::mat4(1.0f);
    const ItemGrip& g = item.grips[static_cast<size_t>(grip)];
    return m_hands[side & 1].palm * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, g.radius)) * glm::inverse(g.frame);
}

glm::mat4 Equipment::itemTransform(EquipSlot slot, const std::vector<glm::mat4>& world) const {
    const Held& h = m_items[static_cast<size_t>(slot)];
    const Socket& sock = m_sockets[static_cast<size_t>(slot)];
    if (slot == EquipSlot::LeftHand || slot == EquipSlot::RightHand) {
        int side = slot == EquipSlot::LeftHand ? 0 : 1, grip = h.grip;
        if (h.item && grip != 0)
            for (int other = 0; other < 2; ++other) {
                const Held& o = m_items[static_cast<size_t>(other == 0 ? EquipSlot::LeftHand : EquipSlot::RightHand)];
                if (o.item == h.item && o.grip == 0) {
                    side = other;
                    grip = 0;
                }
            }
        const HandRig& hr = m_hands[static_cast<size_t>(side)];
        if (!hr.valid()) return glm::mat4(1.0f);
        const glm::mat4& bone = world[static_cast<size_t>(hr.hand)];
        return h.item ? bone * inHand(side, *h.item, grip) : bone * hr.palm;
    }
    if (!sock.valid()) return glm::mat4(1.0f);
    return h.item ? sock.world(world) * h.item->worn[static_cast<size_t>(slot)] : sock.world(world);
}

glm::mat4 Equipment::handFor(int side, const Equippable& item, int grip, const glm::mat4& itemModel) const {
    return itemModel * glm::inverse(inHand(side, item, grip));
}

ArmGoal Equipment::armGoal(int side, const Equippable& item, int grip, const glm::mat4& itemModel) const {
    const glm::mat4 h = handFor(side, item, grip, itemModel);
    ArmGoal g;
    g.hand = positionOf(h);
    g.handRotation = rotationOf(h);
    return g;
}

std::vector<Capsule> Equipment::heldShape(int side) const {
    std::vector<Capsule> out;
    const Held& h = m_items[static_cast<size_t>(side == 0 ? EquipSlot::LeftHand : EquipSlot::RightHand)];
    if (!h.item) return out;
    const glm::mat4 m = inHand(side, *h.item, h.grip);
    for (const Capsule& c : h.item->shape) out.push_back({ glm::vec3(m * glm::vec4(c.a, 1.0f)), glm::vec3(m * glm::vec4(c.b, 1.0f)), c.radius });
    return out;
}

void Equipment::closeHand(const ModelData& model, Pose& pose, int side, float close) const {
    const EquipSlot slot = side == 0 ? EquipSlot::LeftHand : EquipSlot::RightHand;
    const Held& h = m_items[static_cast<size_t>(slot)];
    const HandRig& hr = m_hands[static_cast<size_t>(side & 1)];
    if (!h.item || !hr.valid()) return;
    std::vector<glm::mat4> world = poseToModel(model, pose);
    closeHand(model, pose, side, close, world);
}

void Equipment::closeHand(const ModelData& model, Pose& pose, int side, float close, std::vector<glm::mat4>& world) const {
    const EquipSlot slot = side == 0 ? EquipSlot::LeftHand : EquipSlot::RightHand;
    const Held& h = m_items[static_cast<size_t>(slot)];
    const HandRig& hr = m_hands[static_cast<size_t>(side & 1)];
    if (!h.item || !hr.valid()) return;
    closeHandAround(model, pose, side, close, world, itemTransform(slot, world));
}

void Equipment::closeHandOn(const ModelData& model, Pose& pose, int side, float close, const glm::mat4& itemInModel) const {
    const EquipSlot slot = side == 0 ? EquipSlot::LeftHand : EquipSlot::RightHand;
    if (!m_items[static_cast<size_t>(slot)].item || !m_hands[static_cast<size_t>(side & 1)].valid()) return;
    std::vector<glm::mat4> world = poseToModel(model, pose);
    closeHandAround(model, pose, side, close, world, itemInModel);
}

void Equipment::closeHandAround(const ModelData& model, Pose& pose, int side, float close, std::vector<glm::mat4>& world, const glm::mat4& item) const {
    const EquipSlot slot = side == 0 ? EquipSlot::LeftHand : EquipSlot::RightHand;
    const Held& h = m_items[static_cast<size_t>(slot)];
    const HandRig& hr = m_hands[static_cast<size_t>(side & 1)];
    const ItemGrip& g = h.item->grips[static_cast<size_t>(h.grip)];
    const glm::mat4 f = item * g.frame;
    GripSurface s;
    s.capsules.push_back({ glm::vec3(f * glm::vec4(0.0f, -g.halfLength, 0.0f, 1.0f)), glm::vec3(f * glm::vec4(0.0f, g.halfLength, 0.0f, 1.0f)), g.radius });
    for (const ItemGrip::Box& b : g.boxes) s.boxes.push_back({ f * glm::translate(glm::mat4(1.0f), b.centre), b.half });
    // Power: every finger. Pinch: thumb, index and middle finger (the others stay as animated). Trigger: the index finger stays out.
    static constexpr float kPower[4] = { 1.0f, 1.0f, 1.0f, 1.0f }, kPinch[4] = { 1.0f, 1.0f, 0.0f, 0.0f }, kTrigger[4] = { 0.0f, 1.0f, 1.0f, 1.0f };
    const float* fingers = g.kind == ItemGrip::Kind::Pinch ? kPinch : g.kind == ItemGrip::Kind::Trigger ? kTrigger : kPower;
    wrapFingers(model, pose, hr, s, close, 1.0f, world, fingers);
}

bool gripKindFromName(const std::string& name, ItemGrip::Kind* out) {
    std::string n;
    for (const char c : name) n += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (n == "power") *out = ItemGrip::Kind::Power;
    else if (n == "pinch") *out = ItemGrip::Kind::Pinch;
    else if (n == "trigger") *out = ItemGrip::Kind::Trigger;
    else return false;
    return true;
}

bool applyInteractionGrip(const interact::Entry& entry, ItemGrip& grip) {
    const interact::Shape* g = entry.firstOf(interact::ShapeKind::Grab);
    if (!g && entry.gripBlocks.empty()) return false;
    if (g) gripKindFromName(interact::gripKindName(g->hand), &grip.kind);
    grip.boxes.clear();
    for (const interact::GripBlock& b : entry.gripBlocks) grip.boxes.push_back({ b.centre, b.half });
    return true;
}

const char* gripKindName(ItemGrip::Kind kind) {
    switch (kind) {
    case ItemGrip::Kind::Power: return "power";
    case ItemGrip::Kind::Pinch: return "pinch";
    case ItemGrip::Kind::Trigger: return "trigger";
    }
    return "power";
}

float surfaceDepth(const Capsule& seg, const GripSurface& surface) {
    float worst = 0.0f;
    for (int i = 0; i <= 4; ++i) {
        const glm::vec3 p = glm::mix(seg.a, seg.b, static_cast<float>(i) * 0.25f);
        for (const GripSurface::Hull& h : surface.hulls) {
            if (h.planes.empty()) continue;
            float far = -1e9f;
            for (const GripSurface::Plane& pl : h.planes) far = std::max(far, glm::dot(p - pl.point, pl.normal));
            worst = std::max(worst, seg.radius - far);
        }
        for (const GripSurface::Box& b : surface.boxes) {
            const glm::vec3 l(glm::inverse(b.frame) * glm::vec4(p, 1.0f));
            const glm::vec3 q = glm::abs(l) - b.half;
            const float out = glm::length(glm::max(q, glm::vec3(0.0f))); // exact distance outside a box
            const float far = out > 0.0f ? out : std::max(q.x, std::max(q.y, q.z));
            worst = std::max(worst, seg.radius - far);
        }
    }
    return worst;
}

namespace {
struct ShownEntry {
    ShownEquip shown;
    std::chrono::steady_clock::time_point at;
};
std::mutex& shownMutex() {
    static std::mutex m;
    return m;
}
std::vector<ShownEntry>& shownList() {
    static std::vector<ShownEntry> list;
    return list;
}
} // namespace

void reportShownEquip(const ShownEquip& shown) {
    std::lock_guard<std::mutex> lock(shownMutex());
    const auto now = std::chrono::steady_clock::now(); // determinism: ok (the editor's preview: an entry shown in the last half second)
    for (ShownEntry& e : shownList())
        if (e.shown.slot == shown.slot) {
            e = { shown, now };
            return;
        }
    shownList().push_back({ shown, now });
}

bool shownEquip(const std::string& item, EquipSlot slot, ShownEquip& out) {
    std::lock_guard<std::mutex> lock(shownMutex());
    const auto now = std::chrono::steady_clock::now(); // determinism: ok (the editor's preview: an entry shown in the last half second)
    for (const ShownEntry& e : shownList())
        if (e.shown.slot == slot && e.shown.item == item && now - e.at < std::chrono::milliseconds(500)) {
            out = e.shown;
            return true;
        }
    return false;
}

} // namespace khy
