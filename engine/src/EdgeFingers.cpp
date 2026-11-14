#include "kke/EdgeFingers.h"

#include "kke/AnimRig.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

namespace kke {

namespace {

glm::vec3 positionOf(const glm::mat4& m) { return glm::vec3(m[3]); }

glm::quat rotationOf(const glm::mat4& m) {
    glm::mat3 r(m);
    for (int i = 0; i < 3; ++i) {
        const float len = glm::length(r[i]);
        if (len > 1e-8f) r[i] /= len;
    }
    return glm::normalize(glm::quat_cast(r));
}

// A person's finger joints (degrees, + curls toward the palm): the
// knuckle bends back a little and forward about 90, the middle joint
// hardly back and 105 forward, the tip a little back and 75 forward
// (the same ranges wrapFingers uses). The thumb's are relative to the
// clip (its first joint sits at an angle to the hand): at most this far
// either way.
constexpr float kFingerMin[3] = { -25.0f, -5.0f, -10.0f };
constexpr float kFingerMax[3] = { 90.0f, 105.0f, 75.0f };
constexpr float kThumbOpen = 45.0f, kThumbClose = 35.0f;

struct Finger {
    glm::vec3 p[4];   // joints 0..2 and the tip
    glm::vec3 axis;   // curling turns about it
    bool ok = false;
};

Finger fingerAt(const std::vector<glm::mat4>& world, const int* bones, float tipLength, const glm::vec3& palm, const glm::vec3& along, bool thumb) {
    Finger f;
    if (bones[0] < 0 || bones[1] < 0 || bones[2] < 0) return f;
    for (int j = 0; j < 3; ++j) f.p[j] = positionOf(world[static_cast<size_t>(bones[j])]);
    const glm::vec3 last = f.p[2] - f.p[1];
    if (glm::length(last) < 1e-6f) return f;
    f.p[3] = bones[3] >= 0 ? positionOf(world[static_cast<size_t>(bones[3])]) : f.p[2] + glm::normalize(last) * tipLength;
    // A finger curls about the hand's side axis (from the hand, not from
    // the finger: a finger the clip curls toward the palm normal would
    // give an axis that flips between frames, and the pinky popped 30-45
    // degrees). The thumb, set at an angle, curls about its own.
    const glm::vec3 handAxis = glm::cross(along, palm);
    glm::vec3 axis = handAxis;
    if (thumb) {
        const glm::vec3 own = glm::cross(glm::normalize(f.p[1] - f.p[0]), palm);
        if (glm::length(own) > 0.3f) axis = own;
    }
    if (glm::length(axis) < 1e-6f) return f;
    f.axis = glm::normalize(axis);
    f.ok = true;
    return f;
}

// The finger from joint j on: its closest skin (point on the bones minus
// the finger's radius) to the block. Three points a segment.
float clearance(const EdgeSolid& e, const glm::vec3* p, int j, float radius) {
    float best = 1e9f;
    for (int k = j; k < 3; ++k)
        for (float t : { 0.34f, 0.67f, 1.0f }) best = std::min(best, e.distance(glm::mix(p[k], p[k + 1], t)) - radius);
    return best;
}

// The signed bend at joint j: from the bone before it to its own, about `axis`.
float bendAt(const glm::vec3& before, const glm::vec3& seg, const glm::vec3& axis) {
    return std::atan2(glm::dot(glm::cross(before, seg), axis), glm::dot(before, seg));
}

void turnFrom(glm::vec3* p, int j, const glm::quat& q) {
    for (int k = j + 1; k <= 3; ++k) p[k] = p[j] + q * (p[k] - p[j]);
}

// One finger's corrections (knuckle first), each found by stepping then halving.
struct Solved {
    std::array<float, 3> angle{};
    bool touches = false; // on the block after the corrections (or in it as far as it opens)
};
Solved solveFinger(Finger f, const glm::vec3& handFingers, bool thumb, float radius, const EdgeSolid& e, float squeeze) {
    Solved res;
    std::array<float, 3>& out = res.angle;
    if (!f.ok) return res;
    const float target = -squeeze;
    for (int j = 0; j < 3; ++j) {
        const glm::vec3 before = j == 0 ? handFingers : f.p[j] - f.p[j - 1];
        const float now = bendAt(before, f.p[j + 1] - f.p[j], f.axis);
        float lo = 0.0f, hi = 0.0f;
        if (thumb) {
            lo = -glm::radians(kThumbOpen);
            hi = glm::radians(kThumbClose);
        } else {
            lo = std::min(0.0f, glm::radians(kFingerMin[j]) - now);
            hi = std::max(0.0f, glm::radians(kFingerMax[j]) - now);
        }
        auto at = [&](float a) {
            glm::vec3 p[4] = { f.p[0], f.p[1], f.p[2], f.p[3] };
            turnFrom(p, j, glm::angleAxis(a, f.axis));
            return clearance(e, p, j, radius);
        };
        const float c0 = at(0.0f);
        float angle = 0.0f;
        constexpr int kSteps = 10;
        if (c0 > target) {
            // Off the block: curl until it touches (if it can).
            float a0 = 0.0f, a1 = -1.0f;
            for (int i = 1; i <= kSteps; ++i) {
                const float a = hi * static_cast<float>(i) / kSteps;
                if (at(a) <= target) {
                    a1 = a;
                    break;
                }
                a0 = a;
            }
            if (a1 >= 0.0f && hi > 0.0f) {
                for (int i = 0; i < 6; ++i) {
                    const float m = (a0 + a1) * 0.5f;
                    (at(m) <= target ? a1 : a0) = m;
                }
                angle = a1;
            }
        } else if (c0 < target) {
            // In the block: open until it is out (or as far as the joint goes).
            float a0 = 0.0f, a1 = 1.0f, bestA = 0.0f, bestC = c0;
            for (int i = 1; i <= kSteps; ++i) {
                const float a = lo * static_cast<float>(i) / kSteps;
                const float c = at(a);
                if (c > bestC) {
                    bestC = c;
                    bestA = a;
                }
                if (c >= target) {
                    a1 = a;
                    break;
                }
                a0 = a;
            }
            if (a1 <= 0.0f && lo < 0.0f) {
                for (int i = 0; i < 6; ++i) {
                    const float m = (a0 + a1) * 0.5f;
                    (at(m) >= target ? a1 : a0) = m;
                }
                angle = a1;
            } else {
                angle = bestA;
            }
        }
        out[static_cast<size_t>(j)] = angle;
        if (angle != 0.0f) turnFrom(f.p, j, glm::angleAxis(angle, f.axis));
    }
    res.touches = clearance(e, f.p, 0, radius) <= target + 0.002f;
    return res;
}

std::array<Solved, 5> solveHand(const HandRig& hand, const EdgeSolid& edge, const std::vector<glm::mat4>& world, const EdgeFingerSettings& s) {
    std::array<Solved, 5> out{};
    if (!hand.valid()) return out;
    const glm::quat hr = rotationOf(world[static_cast<size_t>(hand.hand)]);
    const glm::vec3 palm = glm::normalize(hr * hand.palmNormal), along = glm::normalize(hr * hand.fingers);
    for (int f = 0; f < 4; ++f)
        out[static_cast<size_t>(f)] = solveFinger(fingerAt(world, hand.finger[f], hand.fingerTip[f], palm, along, false), along, false, hand.fingerRadius, edge, s.squeeze);
    if (s.thumb) out[4] = solveFinger(fingerAt(world, hand.thumb, hand.thumbTip, palm, along, true), along, true, hand.fingerRadius * 1.1f, edge, s.squeeze);
    return out;
}

// Toward `want`, at most `speed` and changing speed by at most `accel`
// a second, slowing in time to stop on it.
void ease(float& value, float& rate, float want, float dt, float speed, float accel) {
    const float err = want - value;
    const float stop = std::sqrt(2.0f * accel * std::abs(err));
    float need = std::min({ speed, stop, std::abs(err) / dt }) * (err < 0.0f ? -1.0f : 1.0f);
    rate += std::clamp(need - rate, -accel * dt, accel * dt);
    const float next = value + rate * dt;
    if ((want - next) * err < 0.0f) { // went past it
        value = want;
        rate = 0.0f;
        return;
    }
    value = next;
}

// Each joint's bend as the pose has it (about the finger's curl axis).
std::array<std::array<float, 3>, 5> bendsOf(const HandRig& hand, const std::vector<glm::mat4>& world) {
    std::array<std::array<float, 3>, 5> out{};
    const glm::quat hr = rotationOf(world[static_cast<size_t>(hand.hand)]);
    const glm::vec3 palm = glm::normalize(hr * hand.palmNormal), along = glm::normalize(hr * hand.fingers);
    for (int f = 0; f < 5; ++f) {
        const Finger fg = fingerAt(world, f < 4 ? hand.finger[f] : hand.thumb, f < 4 ? hand.fingerTip[f] : hand.thumbTip, palm, along, f == 4);
        if (!fg.ok) continue;
        for (int j = 0; j < 3; ++j)
            out[static_cast<size_t>(f)][static_cast<size_t>(j)] = bendAt(j == 0 ? along : fg.p[j] - fg.p[j - 1], fg.p[j + 1] - fg.p[j], fg.axis);
    }
    return out;
}

} // namespace

float EdgeSolid::distance(const glm::vec3& p) const {
    const float h = glm::dot(p - corner, up), d = glm::dot(p - corner, out);
    if (h < 0.0f && d < 0.0f) return std::max(h, d);
    if (h >= 0.0f && d >= 0.0f) return std::sqrt(h * h + d * d);
    return std::max(h, d);
}

std::array<std::array<float, 3>, 5> EdgeFingers::solve(const HandRig& hand, const EdgeSolid& edge, const std::vector<glm::mat4>& world, const EdgeFingerSettings& s) {
    std::array<std::array<float, 3>, 5> out{};
    const std::array<Solved, 5> sol = solveHand(hand, edge, world, s);
    for (size_t f = 0; f < 5; ++f) out[f] = sol[f].angle;
    return out;
}

void EdgeFingers::reset() {
    for (int h = 0; h < 2; ++h) {
        m_weight[h] = 0.0f;
        m_delta[h] = {};
        m_rate[h] = {};
        m_drawn[h] = {};
        m_haveDrawn[h] = false;
        m_contact[h] = Contact{};
    }
}

void EdgeFingers::apply(const ModelData& model, Pose& pose, const HandRig& hand, int side, const EdgeSolid& edge, float hold, float dt,
                        std::vector<glm::mat4>& world) {
    const size_t h = static_cast<size_t>(side & 1);
    Contact& c = m_contact[h];
    c = Contact{};
    if (!hand.valid() || dt <= 0.0f || world.size() < model.bones.size()) return;
    m_weight[h] += (std::clamp(hold, 0.0f, 1.0f) - m_weight[h]) * (1.0f - std::exp(-m_s.blendSpeed * dt));
    if (hold <= 0.0f && m_weight[h] < 1e-3f) m_weight[h] = 0.0f;
    const float w = m_weight[h];
    std::array<Solved, 5> want{};
    if (w > 0.0f) want = solveHand(hand, edge, world, m_s);
    // The speed limits hold on the finger as drawn (the clip's bend plus
    // the correction), not on the correction: a clip that curls the
    // fingers into the block fast is met by a correction as fast, so the
    // drawn finger stays still on the top instead of dipping in and
    // climbing out again (task 121c, seen on the shimmy steps). Opening
    // out of the block counts in full even while the hold eases off; the
    // curl down onto the top is weighed by the hold.
    const std::array<std::array<float, 3>, 5> now = bendsOf(hand, world);
    bool any = false;
    for (int f = 0; f < 5; ++f)
        for (int j = 0; j < 3; ++j) {
            const size_t fi = static_cast<size_t>(f), ji = static_cast<size_t>(j);
            float& d = m_delta[h][fi][ji];
            float& rate = m_rate[h][fi][ji];
            const float clip = now[fi][ji];
            const float solved = want[fi].angle[ji];
            float wanted = solved < 0.0f ? solved : solved * w;
            if (w <= 0.0f && std::abs(d) < 1e-4f) { // let go and settled: the clip's, exactly
                d = 0.0f;
                rate = 0.0f;
                m_drawn[h][fi][ji] = clip; // the next hold starts from the clip's bend
                continue;
            }
            float drawn = clip + d;
            if (m_haveDrawn[h]) drawn = m_drawn[h][fi][ji];
            // A hand that holds but whose finger can't reach the block this
            // frame (lifted a little as it moves on along the edge) keeps the
            // finger as it was, so it comes back down onto the top flat, not
            // with the clip's curl dipping into it; it goes back to the
            // clip's only as the hold goes.
            if (!want[fi].touches && w > 0.0f) {
                const float keep = std::clamp(w / 0.3f, 0.0f, 1.0f);
                wanted = (drawn - clip) * keep;
            }
            // Out of the block a little faster (a finger meeting a surface
            // gives way at once; a person's finger extends at well over
            // 1000 degrees a second), never faster than openSpeed.
            const bool opening = clip + wanted < drawn && solved < 0.0f;
            ease(drawn, rate, clip + wanted, dt, opening ? m_s.openSpeed : m_s.maxSpeed, m_s.maxAccel * (opening ? 2.0f : 1.0f));
            d = drawn - clip;
            m_drawn[h][fi][ji] = drawn;
            any = any || d != 0.0f;
        }
    m_haveDrawn[h] = true;
    if (any) {
        const glm::quat hq = rotationOf(world[static_cast<size_t>(hand.hand)]);
        const glm::vec3 palm = glm::normalize(hq * hand.palmNormal), along = glm::normalize(hq * hand.fingers);
        for (int f = 0; f < 5; ++f) {
            const int* bones = f < 4 ? hand.finger[f] : hand.thumb;
            const Finger fg = fingerAt(world, bones, f < 4 ? hand.fingerTip[f] : hand.thumbTip, palm, along, f == 4);
            if (!fg.ok) continue;
            const int parent = model.bones[static_cast<size_t>(bones[0])].parent;
            glm::quat parentRot = parent >= 0 ? rotationOf(world[static_cast<size_t>(parent)]) : glm::quat(1, 0, 0, 0);
            glm::quat turned(1, 0, 0, 0); // what the joints before this one turned (model space)
            for (int j = 0; j < 3; ++j) {
                const glm::quat own = turned * rotationOf(world[static_cast<size_t>(bones[j])]);
                const float a = m_delta[h][static_cast<size_t>(f)][static_cast<size_t>(j)];
                const glm::vec3 axis = turned * fg.axis;
                if (a != 0.0f) {
                    BoneTRS& b = pose[static_cast<size_t>(bones[j])];
                    b.r = glm::normalize(glm::angleAxis(a, glm::inverse(parentRot) * axis) * b.r);
                    turned = glm::angleAxis(a, axis) * turned;
                }
                parentRot = a != 0.0f ? glm::angleAxis(a, axis) * own : own;
            }
        }
        updateModelBelow(model, pose, hand.hand, world);
    }
    // How they sit now.
    c = measure(hand, edge, world);
    c.placed = w > 0.0f;
}

EdgeFingers::Contact EdgeFingers::measure(const HandRig& hand, const EdgeSolid& edge, const std::vector<glm::mat4>& world) {
    Contact c;
    if (!hand.valid() || static_cast<size_t>(hand.hand) >= world.size()) return c;
    const glm::quat hq = rotationOf(world[static_cast<size_t>(hand.hand)]);
    const glm::vec3 palm = glm::normalize(hq * hand.palmNormal), along = glm::normalize(hq * hand.fingers);
    for (int f = 0; f < 5; ++f) {
        const Finger fg = fingerAt(world, f < 4 ? hand.finger[f] : hand.thumb, f < 4 ? hand.fingerTip[f] : hand.thumbTip, palm, along, f == 4);
        if (!fg.ok) continue;
        const float r = f < 4 ? hand.fingerRadius : hand.fingerRadius * 1.1f;
        const float cl = clearance(edge, fg.p, 0, r);
        c.gap[static_cast<size_t>(f)] = cl;
        c.inside[static_cast<size_t>(f)] = std::max(0.0f, -cl);
    }
    return c;
}

} // namespace kke
