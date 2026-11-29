// Credit: original (two-bone IK is the law of cosines on two limb lengths; no source needed).
#include <glm/gtc/constants.hpp>
#include "khy/PoweredRagdoll.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <deque>
#include <string>

namespace khy {

namespace {
constexpr glm::vec3 kUp{0.0f, 1.0f, 0.0f};
constexpr float kGravity = 9.81f;

glm::vec3 posOf(const glm::mat4& m) { return glm::vec3(m[3]); }
glm::vec3 flat(glm::vec3 v) { v.y = 0.0f; return v; }
float smooth(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
glm::quat rotOf(const glm::mat4& m) {
    glm::mat3 r(m);
    for (int k = 0; k < 3; ++k) {
        const float len = glm::length(r[k]);
        if (len > 1e-6f) r[k] /= len;
    }
    return glm::normalize(glm::quat_cast(r));
}
glm::mat4 compose(const glm::quat& q, const glm::vec3& p) {
    glm::mat4 m = glm::mat4_cast(q);
    m[3] = glm::vec4(p, 1.0f);
    return m;
}
// Turns `m` about `axis` through `pivot` by `degrees`.
glm::mat4 turnAbout(const glm::mat4& m, const glm::vec3& pivot, const glm::vec3& axis, float degrees) {
    if (std::abs(degrees) < 1e-3f || glm::length(axis) < 1e-6f) return m;
    const glm::quat q = glm::angleAxis(glm::radians(degrees), glm::normalize(axis));
    return compose(q * rotOf(m), pivot + q * (posOf(m) - pivot));
}
} // namespace

const char* toString(HitReaction r) {
    switch (r) {
    case HitReaction::None: return "none";
    case HitReaction::Flinch: return "flinch";
    case HitReaction::Stagger: return "stagger";
    case HitReaction::Fall: return "fall";
    case HitReaction::Braced: return "braced";
    }
    return "none";
}

HitReaction hitReaction(float speed, float balance, float brace, bool forceFall, const PoweredRagdollSettings& s) {
    if (forceFall) return HitReaction::Fall;
    if (!(speed > 1e-4f)) return HitReaction::None;
    brace = std::clamp(brace, 0.0f, 1.0f);
    const float takes = s.absorb * std::clamp(balance, 0.0f, 1.0f) + s.braceAbsorb * brace;
    if (speed >= takes) return HitReaction::Fall;
    if (brace > 0.0f) return HitReaction::Braced;
    return speed < s.flinchShare * takes ? HitReaction::Flinch : HitReaction::Stagger;
}

const char* toString(FallCause c) {
    switch (c) {
    case FallCause::None: return "none";
    case FallCause::Hit: return "hit";
    case FallCause::Forced: return "knocked down";
    case FallCause::Tilt: return "leaned too far";
    case FallCause::Drop: return "legs gave";
    case FallCause::Balance: return "lost its balance";
    case FallCause::Limp: return "went limp";
    case FallCause::Wall: return "hit a wall";
    }
    return "none";
}

glm::vec3 capturePoint(const glm::vec3& pelvisGround, const glm::vec3& velocity, float pelvisHeight) {
    return pelvisGround + flat(velocity) * std::sqrt(std::max(0.2f, pelvisHeight) / kGravity);
}

PoweredRagdoll::PoweredRagdoll(const RagdollDesc& desc, const Settings& settings) : m_desc(desc), m_s(settings) {
    const size_t nb = desc.bodies.size(), nj = desc.joints.size();
    if (nb == 0) return;
    m_bodyJoint.assign(nb, -1);
    m_strength.assign(nj, 1.0f);
    m_adjacent.assign(nj, {});
    for (size_t j = 0; j < nj; ++j) {
        const RagdollJoint& a = desc.joints[j];
        if (a.bodyB >= 0 && static_cast<size_t>(a.bodyB) < nb) m_bodyJoint[static_cast<size_t>(a.bodyB)] = static_cast<int>(j);
        for (size_t k = 0; k < nj; ++k) {
            if (k == j) continue;
            const RagdollJoint& b = desc.joints[k];
            if (a.bodyA == b.bodyA || a.bodyA == b.bodyB || a.bodyB == b.bodyA || a.bodyB == b.bodyB) m_adjacent[j].push_back(static_cast<int>(k));
        }
    }
    m_pelvis = std::max(0, desc.findBody("pelvis"));
    m_torso = desc.findBody("torso");
    if (m_torso < 0) m_torso = desc.findBody("chest");
    m_thigh[0] = desc.findBody("thigh_l");
    m_thigh[1] = desc.findBody("thigh_r");
    m_calf[0] = desc.findBody("calf_l");
    m_calf[1] = desc.findBody("calf_r");
    for (int i = 0; i < 2; ++i)
        if (m_calf[i] >= 0)
            for (const RagdollJoint& j : desc.joints)
                if (j.hinge && j.bodyB == m_calf[i])
                    m_ankleInCalf[i] = -glm::vec3(glm::inverse(desc.bodies[static_cast<size_t>(m_calf[i])].transform) * glm::vec4(j.anchor, 1.0f));
    m_upperArm[0] = desc.findBody("upperarm_l");
    m_upperArm[1] = desc.findBody("upperarm_r");
    m_forearm[0] = desc.findBody("lowerarm_l");
    m_forearm[1] = desc.findBody("lowerarm_r");
    m_targets.resize(nb);
    for (size_t b = 0; b < nb; ++b) m_targets[b] = desc.bodies[b].transform;
    m_pushes.assign(nb, glm::vec3(0.0f));
}

void PoweredRagdoll::setRoot(const glm::vec3& root, const glm::vec3& facing) {
    m_root = root;
    const glm::vec3 f = flat(facing);
    if (glm::length(f) > 1e-4f) m_facing = glm::normalize(f);
    if (valid()) m_pelvisHeight = std::max(0.3f, posOf(m_desc.bodies[static_cast<size_t>(m_pelvis)].transform).y - root.y);
}

void PoweredRagdoll::plantFeet(const glm::vec3& left, const glm::vec3& right) {
    m_foot[0] = left;
    m_foot[1] = right;
    m_stepLeg = -1;
}

float PoweredRagdoll::footLift(float t) const { return t <= 0.0f || t >= 1.0f ? 0.0f : m_s.stepHeight * std::sin(t * glm::pi<float>()); }

void PoweredRagdoll::enter(State s) {
    m_state = s;
    m_time = 0.0f;
    m_calm = 0.0f;
    m_still = 0.0f;
    if (s == State::Limp) {
        m_balance = 0.0f;
        m_stepLeg = -1;
        m_lean = 0.0f;
        m_slide = glm::vec3(0.0f);
    } else if (s == State::Animated || s == State::Settling) {
        std::fill(m_strength.begin(), m_strength.end(), 1.0f);
        m_balance = 1.0f;
        m_load = 0.0f;
        m_buckle = 0.0f;
        m_buckleT = 1.0f;
    } else if (s == State::Reacting) {
        m_steps = 0;
    }
}

void PoweredRagdoll::fall(FallCause why) {
    enter(State::Limp);
    m_fallCause = why;
    ++m_falls;
}

void PoweredRagdoll::goLimp() {
    if (valid()) fall(FallCause::Limp);
}

bool PoweredRagdoll::isLimb(int body) const {
    if (body < 0 || static_cast<size_t>(body) >= m_desc.bodies.size()) return false;
    const std::string& n = m_desc.bodies[static_cast<size_t>(body)].name;
    for (const char* k : { "arm", "hand", "thigh", "calf", "shin", "foot", "leg" })
        if (n.find(k) != std::string::npos) return true;
    return false;
}

void PoweredRagdoll::weaken(int body, float speed) {
    std::vector<int> depth(m_strength.size(), -1);
    std::deque<int> open;
    for (size_t j = 0; j < m_desc.joints.size(); ++j)
        if (m_desc.joints[j].bodyA == body || m_desc.joints[j].bodyB == body) {
            depth[j] = 0;
            open.push_back(static_cast<int>(j));
        }
    while (!open.empty()) {
        const int j = open.front();
        open.pop_front();
        if (depth[static_cast<size_t>(j)] >= m_s.hitSpread) continue;
        for (int k : m_adjacent[static_cast<size_t>(j)])
            if (depth[static_cast<size_t>(k)] < 0) {
                depth[static_cast<size_t>(k)] = depth[static_cast<size_t>(j)] + 1;
                open.push_back(k);
            }
    }
    const float drop = m_s.hitWeakening * speed;
    for (size_t j = 0; j < m_strength.size(); ++j)
        if (depth[j] >= 0) m_strength[j] = std::max(std::min(m_strength[j], m_s.minStrength), m_strength[j] - drop / float(1 << depth[j]));
}

HitReaction PoweredRagdoll::hit(int body, const glm::vec3& push, float brace, bool forceFall, const glm::vec3& towardAttacker,
                                const glm::vec3& guardFacing) {
    std::fill(m_pushes.begin(), m_pushes.end(), glm::vec3(0.0f));
    m_wallImpact = 0.0f;
    if (!valid() || body < 0 || static_cast<size_t>(body) >= m_desc.bodies.size()) return HitReaction::None;
    const float speed = glm::length(push);
    if (!std::isfinite(speed)) return HitReaction::None;
    const size_t b = static_cast<size_t>(body), pelvis = static_cast<size_t>(m_pelvis);
    // On the floor or getting up: any blow puts it (back) down, loose.
    if (m_state == State::Limp || m_state == State::Rising) {
        fall(forceFall ? FallCause::Forced : FallCause::Hit);
        m_pushes[b] = push;
        return HitReaction::Fall;
    }
    // The shield side: the guard counts for the share of the blow that comes at it (the angle between where the blow comes from and the way
    // the guard faces), whole within braceArc, fading to nothing over braceFade.
    if (brace > 0.0f && glm::length(flat(guardFacing)) > 1e-4f) {
        glm::vec3 from = flat(towardAttacker);
        if (glm::length(from) < 1e-4f) from = -flat(push);
        if (glm::length(from) > 1e-4f) {
            const float c = std::clamp(glm::dot(glm::normalize(from), glm::normalize(flat(guardFacing))), -1.0f, 1.0f);
            const float angle = glm::degrees(std::acos(c));
            brace *= 1.0f - smooth((angle - m_s.braceArc) / std::max(1.0f, m_s.braceFade));
        }
    }
    // A second blow while still reeling counts the first one's leftover too.
    const float chained = m_state == State::Reacting ? m_s.chainShare * m_load : 0.0f;
    const HitReaction r = hitReaction(speed + chained, m_state == State::Animated ? 1.0f : m_balance, brace, forceFall, m_s);
    if (r == HitReaction::None) return r;
    m_load += speed;
    if (m_state == State::Animated || m_state == State::Settling) {
        if (m_state == State::Animated) m_balance = 1.0f;
        enter(State::Reacting);
    }
    const glm::vec3 dir = speed > 1e-4f ? push / speed : glm::vec3(0.0f);
    // A blow on a leg buckles that knee (2026-11-25, Kees via the coordinator: a leg hit drops the partner toward one knee, not just a stagger).
    if ((r == HitReaction::Stagger || r == HitReaction::Flinch) && speed + chained >= m_s.buckleMinSpeed)
        for (int i = 0; i < 2; ++i)
            if (body == m_thigh[i] || body == m_calf[i]) {
                m_buckleLeg = i;
                m_buckleT = 0.0f;
            }
    // Task 196b: every reaction has a time, and the body turns back toward whoever hit it.
    m_time = 0.0f;
    m_budget = r == HitReaction::Stagger ? m_s.staggerSeconds : m_s.reactSeconds;
    if (glm::length(flat(towardAttacker)) > 1e-4f) m_toward = glm::normalize(flat(towardAttacker));
    else if (glm::length(flat(dir)) > 1e-4f) m_toward = -glm::normalize(flat(dir));
    // A wall behind it (the way the blow pushes): the step or slide stops short of it, and what is left of the push hits it.
    float wallD = -1.0f;
    if (m_wallAt && glm::length(flat(dir)) > 1e-4f) {
        const float d = m_wallAt(m_root + glm::vec3(0.0f, 0.9f, 0.0f), glm::normalize(flat(dir)));
        if (d >= 0.0f && d < m_s.wallReach) wallD = d;
    }
    // A blow on the body (not a limb) steps back once, the other foot planted.
    auto stepBack = [&](float scale) {
        if (m_stepLeg >= 0 || isLimb(body) || m_steps >= m_s.maxSteps) return;
        glm::vec3 away = flat(dir);
        if (glm::length(away) < 1e-4f) return;
        float len = std::min(m_s.maxStep, scale * (m_s.stepBack + m_s.stepPerPush * speed));
        if (wallD >= 0.0f) len = std::min(len, std::max(0.0f, wallD - 0.1f));
        planStep((m_foot[0] + m_foot[1]) * 0.5f + glm::normalize(away) * len);
    };
    switch (r) {
    case HitReaction::Flinch:
        weaken(body, speed);
        m_balance = std::max(0.05f, m_balance - m_s.balanceLoss * speed * 0.5f);
        m_pushes[b] = push;
        stepBack(1.0f);
        break;
    case HitReaction::Stagger:
        weaken(body, speed);
        m_balance = std::max(0.05f, m_balance - m_s.balanceLoss * speed);
        m_pushes[b] = push;
        if (b != pelvis) m_pushes[pelvis] += push * 0.35f;
        stepBack(1.5f);
        break;
    case HitReaction::Braced: {
        // The guard takes it: the arms give a little, the body leans in and slides back.
        weaken(body, speed * 0.3f);
        m_balance = std::max(0.2f, m_balance - m_s.balanceLoss * speed * 0.3f);
        m_pushes[b] = push * 0.3f;
        m_slide += flat(push) * m_s.braceSlide;
        if (wallD >= 0.0f && glm::length(m_slide) > std::max(0.0f, wallD - 0.1f)) m_slide = glm::normalize(m_slide) * std::max(0.0f, wallD - 0.1f);
        glm::vec3 toward = flat(towardAttacker);
        if (glm::length(toward) < 1e-4f) toward = -flat(dir);
        if (glm::length(toward) > 1e-4f) {
            m_leanAxis = glm::normalize(glm::cross(kUp, glm::normalize(toward)));
            m_lean = m_s.braceLean;
        }
        break;
    }
    case HitReaction::Fall: {
        fall(forceFall ? FallCause::Forced : FallCause::Hit);
        // What the balance couldn't take sends the whole body; the struck part takes the blow.
        const float takes = m_s.absorb * m_balance + m_s.braceAbsorb * std::clamp(brace, 0.0f, 1.0f);
        // (Flat, mostly: a body knocked down is knocked over, not thrown up; the struck part takes
        // the blow minus what the whole body got, so it isn't counted twice.)
        glm::vec3 flatDir = flat(dir);
        if (glm::length(flatDir) > 1e-4f) flatDir = glm::normalize(flatDir);
        const glm::vec3 fling = flatDir * (m_s.fallFling * std::max(0.0f, speed - takes) + 0.3f);
        for (glm::vec3& p : m_pushes) p = fling;
        m_pushes[b] = push * 0.6f;
        break;
    }
    case HitReaction::None: break;
    }
    if (wallD >= 0.0f) {
        m_wallImpact = speed * (1.0f - wallD / std::max(0.05f, m_s.wallReach));
        if (m_wallImpact > 0.0f && r != HitReaction::Fall) {
            weaken(m_pelvis, m_wallImpact);
            m_balance = std::max(0.05f, m_balance - m_s.balanceLoss * m_s.wallStagger * m_wallImpact);
            m_budget = std::max(m_budget, m_s.staggerSeconds);
            if (m_wallImpact >= m_s.wallFallSpeed) {
                fall(FallCause::Wall);
                m_calm = 0.0f;
                return HitReaction::Fall;
            }
        }
    }
    m_calm = 0.0f;
    return r;
}

void PoweredRagdoll::planStep(const glm::vec3& capture) {
    const glm::vec3 centre = (m_foot[0] + m_foot[1]) * 0.5f;
    // The foot further from where the body has to go steps; it keeps its place beside the other.
    const float d0 = glm::length(flat(m_foot[0] - capture)), d1 = glm::length(flat(m_foot[1] - capture));
    const int leg = d0 >= d1 ? 0 : 1;
    glm::vec3 to = capture + (m_foot[leg] - centre);
    glm::vec3 move = flat(to - m_foot[leg]);
    const float len = glm::length(move);
    if (len > m_s.maxStep) move *= m_s.maxStep / len;
    if (glm::length(move) < 0.03f) return;
    m_stepLeg = leg;
    m_stepT = 0.0f;
    m_from = m_foot[leg];
    const glm::vec3 landed = m_from + move; // (move is flat: the foot lands at the height it left)
    m_rootFrom = m_root;
    m_rootTo = glm::vec3((landed.x + m_foot[1 - leg].x) * 0.5f, m_root.y, (landed.z + m_foot[1 - leg].z) * 0.5f);
    m_landed = landed;
}

void PoweredRagdoll::update(float dt, const std::vector<glm::mat4>& bodyWorld, const std::vector<glm::mat4>& animTargets) {
    if (!valid() || !(dt > 0.0f)) return;
    m_time += dt;
    const size_t nb = m_desc.bodies.size();
    const bool haveBodies = bodyWorld.size() == nb;
    const glm::vec3 pelvis = haveBodies ? posOf(bodyWorld[static_cast<size_t>(m_pelvis)]) : m_root;
    const glm::vec3 vel = m_haveLast ? (pelvis - m_lastPelvis) / dt : glm::vec3(0.0f);
    m_lastPelvis = pelvis;
    m_haveLast = haveBodies;
    if (animTargets.size() == nb) m_targets = animTargets;

    switch (m_state) {
    case State::Animated: return;
    case State::Reacting: {
        for (float& s : m_strength) s = std::min(1.0f, s + m_s.recoverPerSecond * dt);
        m_balance = std::min(1.0f, m_balance + m_s.balanceRecover * dt);
        m_load *= std::exp(-m_s.chainDecay * dt);
        if (m_buckleT < 1.0f) {
            m_buckleT = std::min(1.0f, m_buckleT + dt / std::max(0.1f, m_s.buckleSeconds));
            m_buckle = m_buckleT < 0.2f ? smooth(m_buckleT / 0.2f) : 1.0f - smooth((m_buckleT - 0.2f) / 0.8f);
        } else m_buckle = 0.0f;
        // A braced hit: the guard leans into it (easing out) and the feet slide back.
        m_lean *= std::exp(-4.0f * dt);
        if (glm::length(m_slide) > 1e-4f) {
            const glm::vec3 d = m_slide * (1.0f - std::exp(-12.0f * dt));
            m_slide -= d;
            m_root += d;
            m_rootFrom += d;
            m_rootTo += d;
            m_foot[0] += d;
            m_foot[1] += d;
            m_from += d;
            m_landed += d;
        }
        // Back toward the attacker, at a person's turn.
        if (glm::length(m_toward) > 0.5f) {
            const float a = std::atan2(m_facing.x, m_facing.z), want = std::atan2(m_toward.x, m_toward.z);
            const float d = std::remainder(want - a, 2.0f * glm::pi<float>());
            const float stepA = glm::radians(m_s.turnRate) * dt;
            const float y = a + std::clamp(d, -stepA, stepA);
            m_facing = glm::vec3(std::sin(y), 0.0f, std::cos(y));
        }
        // Stepping toward the capture point.
        if (m_stepLeg >= 0) {
            m_stepT = std::min(1.0f, m_stepT + dt / std::max(0.05f, m_s.stepTime));
            const float e = smooth(m_stepT);
            const glm::vec3 landed = m_landed + glm::vec3(0.0f, footLift(m_stepT), 0.0f);
            m_foot[m_stepLeg] = m_from + (m_landed - m_from) * e + glm::vec3(0.0f, footLift(m_stepT), 0.0f);
            m_root = m_rootFrom + (m_rootTo - m_rootFrom) * e;
            if (m_stepT >= 1.0f) {
                m_foot[m_stepLeg] = landed;
                m_stepLeg = -1;
                ++m_steps;
            }
        } else if (haveBodies && m_steps < m_s.maxSteps && m_lean < 1.0f) { // a braced guard slides, it doesn't step
            const glm::vec3 ground(pelvis.x, m_root.y, pelvis.z);
            const glm::vec3 cp = capturePoint(ground, vel, m_pelvisHeight);
            const glm::vec3 centre = (m_foot[0] + m_foot[1]) * 0.5f;
            if (glm::length(flat(cp - centre)) > m_s.stepThreshold) planStep(cp);
        }
        float tilt = 0.0f;
        if (haveBodies && m_torso >= 0) {
            const glm::vec3 now = posOf(bodyWorld[static_cast<size_t>(m_torso)]) - pelvis;
            const glm::vec3 want = posOf(m_targets[static_cast<size_t>(m_torso)]) - posOf(m_targets[static_cast<size_t>(m_pelvis)]);
            if (glm::length(now) > 1e-4f && glm::length(want) > 1e-4f)
                tilt = glm::degrees(std::acos(std::clamp(glm::dot(glm::normalize(now), glm::normalize(want)), -1.0f, 1.0f)));
            const float drop = posOf(m_targets[static_cast<size_t>(m_pelvis)]).y - pelvis.y - m_buckle * m_s.buckleDrop; // (a buckle's own sink is wanted)
            m_tilt = tilt;
            if (tilt > m_s.fallTilt || drop > m_s.fallDrop * m_pelvisHeight || m_balance <= 0.0f) {
                fall(tilt > m_s.fallTilt ? FallCause::Tilt : (m_balance <= 0.0f ? FallCause::Balance : FallCause::Drop));
                return;
            }
        }
        // Its time is up (task 196b): the clip has it again, wherever the physics is (the skin blends
        // over settleSeconds). Never a lean held for seconds.
        if (m_time >= m_budget && m_stepLeg < 0) {
            enter(State::Settling);
            return;
        }
        bool steady = m_balance >= 0.99f && tilt < m_s.calmTilt && m_stepLeg < 0 && glm::length(flat(vel)) < 0.3f && m_lean < 1.0f;
        for (float s : m_strength) steady = steady && s >= 0.99f;
        m_calm = steady ? m_calm + dt : 0.0f;
        if (m_calm >= m_s.calmSeconds) enter(State::Settling);
        return;
    }
    case State::Limp: {
        m_still = glm::length(vel) < m_s.stillSpeed ? m_still + dt : 0.0f;
        if (m_still >= m_s.riseDelay && haveBodies) {
            // Up from where it lies: the root under the pelvis (on the floor it stood on), facing the
            // way it will come up (face up: toward its feet; face down: toward its head).
            m_lying = bodyWorld;
            const glm::vec3 head = m_torso >= 0 ? posOf(bodyWorld[static_cast<size_t>(m_torso)]) : pelvis + m_facing;
            glm::vec3 along = flat(head - pelvis);
            m_faceUp = m_torso < 0 || glm::dot(glm::vec3(bodyWorld[static_cast<size_t>(m_torso)][2]), kUp) >= 0.0f;
            if (glm::length(along) > 1e-3f) m_facing = glm::normalize(m_faceUp ? -along : along);
            // Face up: it sits up where it lies and pulls its feet in, so it stands 0.3 m on toward its
            // feet (the sit-up of the rise, below). Face down: under the pelvis, as before.
            const bool legs = m_thigh[0] >= 0 && m_thigh[1] >= 0 && m_calf[0] >= 0 && m_calf[1] >= 0;
            const bool sitUp = m_faceUp && legs;
            // (Face down with legs named: from the knees one foot is planted ahead of the hips and the body stands up over it
            // (Kees 2026-11-26: "at least one leg should serve as a base, directly under you"), so it stands getUpBaseStep on
            // from where the pelvis lay; the face-down get-up is below.)
            const glm::vec3 offset = sitUp ? m_facing * 0.30f : (!m_faceUp && legs ? m_facing * m_s.getUpBaseStep : glm::vec3(0.0f));
            m_baseSet = false;
            m_baseWait = 0.0f;
            m_root = glm::vec3(pelvis.x, m_root.y, pelvis.z) + offset;
            // The floor it lies on, not the one it stood on: down a flight of stairs or off a ledge it came up to
            // the standing height of the top, in the air (ragdoll demo, task 219).
            // The ray starts over the lying pelvis, not over the height it fell from (CB 2026-11-26, Kees: a rival thrown
            // off its feet got up floating: the old height, from a jump or a wall top, was more than the ray's reach above
            // where it lay, so the stood-on height was kept).
            if (m_floorAt) m_root.y = m_floorAt(glm::vec3(m_root.x, pelvis.y, m_root.z));
            m_foot[0] = m_foot[1] = m_root;
            m_stepLeg = -1;
            enter(State::Rising);
        }
        return;
    }
    case State::Rising: {
        const float u = std::clamp(m_time / std::max(0.1f, m_s.riseSeconds), 0.0f, 1.0f);
        const bool legsNamed = m_thigh[0] >= 0 && m_thigh[1] >= 0 && m_calf[0] >= 0 && m_calf[1] >= 0;
        const bool sitUp = m_faceUp && legsNamed;
        // The stand goes over the base (Kees 2026-11-26): once the feet are in, the root moves to where they really are on
        // the floor (a foot that could not reach its spot must not leave the hips to stand up beside it; the rise test measured
        // the centre of mass 0.3 to 0.5 m off the nearest planted foot as the hips lifted). Face down: over the front foot;
        // face up: over both. From the next frame on the standing targets are built on it.
        const float baseAt = sitUp ? (m_s.pushOffGetUp ? 0.35f : 0.50f) : 0.56f;
        if (!m_baseSet && legsNamed && u >= baseAt && bodyWorld.size() == nb && animTargets.size() == nb) {
            m_baseSet = true;
            auto ankle = [&](const std::vector<glm::mat4>& bodies, int i) {
                return glm::vec3(bodies[static_cast<size_t>(m_calf[i])] * glm::vec4(m_ankleInCalf[i], 1.0f));
            };
            const glm::vec3 have = sitUp ? 0.5f * (ankle(bodyWorld, 0) + ankle(bodyWorld, 1)) : ankle(bodyWorld, 0);
            const glm::vec3 want = sitUp ? 0.5f * (ankle(animTargets, 0) + ankle(animTargets, 1)) : ankle(animTargets, 0);
            glm::vec3 move = flat(have - want);
            if (glm::length(move) > 0.4f) move *= 0.4f / glm::length(move); // (a foot thrown far by a bad frame does not drag the stand)
            m_root += move;
            if (m_floorAt) m_root.y = m_floorAt(m_root);
        }
        // The hips lift only once the weight is over that foot: up to getUpBaseWait the rise holds there (the targets keep
        // the hips going over the foot) while the centre of mass is more than 12 cm from every planted foot.
        const float liftAt = sitUp ? (m_s.pushOffGetUp ? 0.55f : 0.62f) : 0.70f;
        if (m_baseSet && u >= liftAt && u < liftAt + 0.1f && m_baseWait < m_s.getUpBaseWait && bodyWorld.size() == nb) {
            glm::vec3 com(0.0f);
            float mass = 0.0f;
            for (size_t b = 0; b < nb; ++b) {
                com += posOf(bodyWorld[b]) * m_desc.bodies[b].mass;
                mass += m_desc.bodies[b].mass;
            }
            com /= std::max(mass, 1e-4f);
            float gap = 1e9f;
            for (int i = 0; i < 2; ++i) {
                const glm::vec3 a(bodyWorld[static_cast<size_t>(m_calf[i])] * glm::vec4(m_ankleInCalf[i], 1.0f));
                if (a.y - (m_floorAt ? m_floorAt(a) : m_root.y) < 0.15f) gap = std::min(gap, glm::length(flat(com - a)));
            }
            if (gap > 0.12f) {
                m_baseWait += dt;
                m_time -= dt;
            }
        }
        if (m_lying.size() == nb && animTargets.size() == nb && !legsNamed) {
            // No legs named: lying to standing at once, as before.
            const float w = smooth(u);
            for (size_t b = 0; b < nb; ++b) {
                const glm::quat q = glm::slerp(rotOf(m_lying[b]), rotOf(animTargets[b]), w);
                m_targets[b] = compose(q, glm::mix(posOf(m_lying[b]), posOf(animTargets[b]), w));
            }
            m_balance = w;
        } else if (m_lying.size() == nb && animTargets.size() == nb && !sitUp) {
            // Face down, the way a person gets up from the floor on the belly (2026-11-25):
            //  1. up onto hands and knees: the hips come up over the knees (thigh upright, shin along the floor behind),
            //     the chest and arms are the standing pose pitched forward 90 degrees about the hips (the arms hang
            //     straight down to the floor, the back level);
            //  2. the feet are drawn in and the body comes up out of that to standing: the pitch goes back, the legs
            //     blend to standing, the hips go back over the feet.
            const float wQ = smooth(u / 0.45f), wS = smooth((u - 0.58f) / 0.42f);
            const glm::vec3 pelvisStand = posOf(animTargets[static_cast<size_t>(m_pelvis)]);
            const glm::vec3 lyingPelvis = posOf(m_lying[static_cast<size_t>(m_pelvis)]);
            // The pitch that tips "up" toward where the head points (m_facing): about the body's side axis.
            const glm::vec3 axis = glm::normalize(glm::cross(kUp, m_facing));
            const glm::quat pitch = glm::angleAxis(glm::half_pi<float>(), axis);
            // Floor: the lowest lying body's centre is about one radius up; the knees rest at the ankles' lying height.
            float floorY = 1e9f;
            for (size_t b = 0; b < nb; ++b) floorY = std::min(floorY, posOf(m_lying[b]).y);
            const float Lt0 = glm::length(posOf(animTargets[static_cast<size_t>(m_thigh[0])]) - posOf(animTargets[static_cast<size_t>(m_calf[0])]));
            glm::vec3 pelvisQ = lyingPelvis;
            pelvisQ.y = floorY + Lt0 + 0.05f; // the hips over the knees
            auto arc = [](glm::vec3 from, glm::vec3 to) {
                from = glm::normalize(from);
                to = glm::normalize(to);
                const float dp = glm::clamp(glm::dot(from, to), -1.0f, 1.0f);
                if (dp > 0.9999f) return glm::quat(1, 0, 0, 0);
                glm::vec3 ax = glm::cross(from, to);
                if (glm::length(ax) < 1e-5f) ax = glm::cross(from, kUp);
                return glm::angleAxis(std::acos(dp), glm::normalize(ax));
            };
            // Hand IK (2026-11-25): with a floor query the hands go on the floor under them, not on a flat one: each arm is a
            // two-bone chain from its (pitched) shoulder to the wrist, the elbow back; a floor higher than the flat one bends
            // the arm, a lower one stretches it to its length (the hand hangs). Without a query: the arm hangs as before.
            std::vector<glm::vec3> armPos(nb);
            std::vector<glm::quat> armRot(nb);
            std::vector<char> armSet(nb, 0);
            if (m_floorAt) {
                for (int i = 0; i < 2; ++i) {
                    if (m_upperArm[i] < 0 || m_forearm[i] < 0) continue;
                    const size_t ua = static_cast<size_t>(m_upperArm[i]), fa = static_cast<size_t>(m_forearm[i]);
                    const glm::vec3 pu = posOf(animTargets[ua]), pl = posOf(animTargets[fa]);
                    const glm::vec3 E0 = 0.5f * (pu + pl), S0 = pu + (pu - E0), W0 = pl + (pl - E0);
                    const float Lu = glm::length(E0 - S0), Lf = glm::length(W0 - E0);
                    const glm::vec3 S = pelvisQ + pitch * (S0 - pelvisStand);
                    glm::vec3 Wt = S + (W0 - S0);
                    Wt.y += m_floorAt(Wt) - m_floorAt(lyingPelvis); // (the lying body's own floor is the flat reference)
                    glm::vec3 d = Wt - S;
                    const float len = std::clamp(glm::length(d), 0.05f, (Lu + Lf) * 0.999f);
                    d = glm::normalize(d);
                    const glm::vec3 W = S + d * len;
                    const float a = (Lu * Lu - Lf * Lf + len * len) / (2.0f * len);
                    const float h = std::sqrt(std::max(0.0f, Lu * Lu - a * a));
                    glm::vec3 pole = -m_facing - d * glm::dot(-m_facing, d);
                    pole = glm::length(pole) > 1e-4f ? glm::normalize(pole) : glm::vec3(0, 0, 1);
                    const glm::vec3 E = S + d * a + pole * h;
                    armPos[ua] = 0.5f * (S + E);
                    armPos[fa] = 0.5f * (E + W);
                    armRot[ua] = arc(E0 - S0, E - S) * rotOf(animTargets[ua]);
                    armRot[fa] = arc(W0 - E0, W - E) * rotOf(animTargets[fa]);
                    armSet[ua] = armSet[fa] = 1;
                }
            }
            std::vector<char> leg(nb, 0);
            for (int i = 0; i < 2; ++i) leg[static_cast<size_t>(m_thigh[i])] = leg[static_cast<size_t>(m_calf[i])] = 1;
            for (size_t b = 0; b < nb; ++b) {
                if (leg[b]) continue;
                glm::vec3 quadPos = pelvisQ + pitch * (posOf(animTargets[b]) - pelvisStand);
                glm::quat quadRot = pitch * rotOf(animTargets[b]);
                // The arms are not pitched with the body: they hang straight down from the pitched shoulders to the floor.
                for (int i = 0; i < 2; ++i) {
                    if (m_upperArm[i] < 0 || m_forearm[i] < 0) continue;
                    const int bi = static_cast<int>(b);
                    if (bi != m_upperArm[i] && bi != m_forearm[i]) continue;
                    const glm::vec3 pu = posOf(animTargets[static_cast<size_t>(m_upperArm[i])]), pl = posOf(animTargets[static_cast<size_t>(m_forearm[i])]);
                    const glm::vec3 shoulderStand = pu + (pu - 0.5f * (pu + pl));
                    quadPos = pelvisQ + pitch * (shoulderStand - pelvisStand) + (posOf(animTargets[b]) - shoulderStand);
                    quadRot = rotOf(animTargets[b]);
                }
                if (armSet[b]) {
                    quadPos = armPos[b];
                    quadRot = armRot[b];
                }
                const bool isPelvis = static_cast<int>(b) == m_pelvis;
                const glm::vec3 p0 = glm::mix(posOf(m_lying[b]), isPelvis ? pelvisQ : quadPos, wQ);
                const glm::quat q0 = glm::slerp(rotOf(m_lying[b]), isPelvis ? pitch * rotOf(animTargets[b]) : quadRot, wQ);
                glm::vec3 p1 = glm::mix(p0, posOf(animTargets[b]), wS);
                if (isPelvis) {
                    // The hips go back over the base foot first (sit back), then up: across at three times the stand's pace.
                    const float wX = smooth((u - 0.58f) / 0.14f);
                    p1.x = glm::mix(p0.x, posOf(animTargets[b]).x, wX);
                    p1.z = glm::mix(p0.z, posOf(animTargets[b]).z, wX);
                }
                m_targets[b] = compose(glm::slerp(q0, rotOf(animTargets[b]), wS), p1);
            }
            for (int i = 0; i < 2; ++i) {
                const size_t t = static_cast<size_t>(m_thigh[i]), c = static_cast<size_t>(m_calf[i]);
                glm::vec3 H0, K0, A0;
                {
                    const glm::vec3 knee = 0.5f * (posOf(animTargets[t]) + posOf(animTargets[c]));
                    K0 = knee;
                    H0 = 2.0f * posOf(animTargets[t]) - knee;
                    A0 = 2.0f * posOf(animTargets[c]) - knee;
                }
                const float Lt = glm::length(H0 - K0), Lc = glm::length(K0 - A0);
                // The kneeling leg: the hip over the knee, the thigh upright, the shin along the floor behind it.
                const glm::vec3 H = pelvisQ + (H0 - pelvisStand);
                const glm::vec3 K = H - kUp * Lt;
                const glm::vec3 A = K - m_facing * Lc;
                const glm::quat qt = arc(K0 - H0, K - H) * rotOf(animTargets[t]);
                const glm::quat qc = arc(A0 - K0, A - K) * rotOf(animTargets[c]);
                const glm::vec3 pt = glm::mix(posOf(m_lying[t]), 0.5f * (H + K), wQ), pc = glm::mix(posOf(m_lying[c]), 0.5f * (K + A), wQ);
                const glm::quat st = glm::slerp(rotOf(m_lying[t]), qt, wQ), sc = glm::slerp(rotOf(m_lying[c]), qc, wQ);
                // The feet come in before the hips rise (a person on hands and knees puts a foot flat on the floor under the chest, then
                // the other, and only then lifts the hips): each ankle goes from the kneeling shin to a spot on the floor in front of the
                // stand's (the first foot further ahead, for balance), the knee solved from the hip (two-bone IK), the hips still low over
                // them; as the hips and chest come up the first foot slides back under the body and the leg is the standing pose.
                // The front foot (leg 0) is planted on its standing spot (the root is getUpBaseStep ahead of the kneeling hips) and
                // stays there: the base the body stands up over. The back knee stays down until the hips go up, then that foot steps in.
                const float wF = i == 0 ? smooth((u - 0.28f) / 0.28f) : smooth((u - 0.58f - m_s.getUpStagger) / 0.30f);
                glm::vec3 Ap = A0;                                                       // the standing ankle (floor level: the root stands on it)
                Ap.y += 0.06f * std::sin(glm::pi<float>() * wF);                         // lifted, not slid
                const glm::vec3 Aw = glm::mix(A, Ap, wF);
                glm::vec3 dd = Aw - H;
                const float distMin = std::sqrt(std::max(1e-4f, Lt * Lt + Lc * Lc - 2.0f * Lt * Lc * std::cos(glm::radians(40.0f))));
                const float dist = std::max(distMin, std::min(glm::length(dd), Lt + Lc - 1e-3f));
                dd = glm::normalize(dd);
                const float aa = (Lt * Lt - Lc * Lc + dist * dist) / (2.0f * dist);
                const float hh = std::sqrt(std::max(Lt * Lt - aa * aa, 0.0f));
                glm::vec3 pole = m_facing + kUp * 0.3f;
                pole -= dd * glm::dot(pole, dd);
                pole = glm::length(pole) > 1e-3f ? glm::normalize(pole) : m_facing;
                const glm::vec3 Kw = H + dd * aa + pole * hh, Awr = H + dd * dist;
                const glm::quat qt2 = arc(K0 - H0, Kw - H) * rotOf(animTargets[t]);
                const glm::quat qc2 = arc(A0 - K0, Awr - Kw) * rotOf(animTargets[c]);
                const glm::vec3 pt2 = 0.5f * (H + Kw), pc2 = 0.5f * (Kw + Awr);
                const glm::quat kt = glm::slerp(st, qt2, wF), kc = glm::slerp(sc, qc2, wF);
                const glm::vec3 kpt = glm::mix(pt, pt2, wF), kpc = glm::mix(pc, pc2, wF);
                const float wE = smooth((u - 0.92f) / 0.08f); // the last of it: exactly the standing pose
                m_targets[t] = compose(glm::slerp(kt, rotOf(animTargets[t]), wE), glm::mix(kpt, posOf(animTargets[t]), wE));
                m_targets[c] = compose(glm::slerp(kc, rotOf(animTargets[c]), wE), glm::mix(kpc, posOf(animTargets[c]), wE));
            }
            m_balance = std::max(0.5f * wQ, wS);
        } else if (m_lying.size() == nb && animTargets.size() == nb) {
            // Face up, the way a person gets up (2026-11-25, CB: the get-up floated: the assist lifted the
            // pelvis while the feet still lay 0.7 m away, the body hung in the air on the pull):
            //  1. sits up: the torso, head and arms come up over the pelvis, which stays where it lies;
            //  2. the feet come in along the floor, the knees up (each leg a two-bone chain from its hip to
            //     the ankle's spot near the hips, the knee up);
            //  3. the hips go over the feet and up to the standing pose.
            const bool push = m_s.pushOffGetUp;
            // pushOff: quicker, overlapped phases (CB: a knockdown lasts about a second): sit up 0-25 %, feet in 10-35 %, hips pushed up over them 30-60 %, stand 55-100 %.
            const float wA = push ? smooth(u / 0.25f) : smooth(u / 0.30f), wB = push ? smooth((u - 0.10f) / 0.25f) : smooth((u - 0.25f) / 0.25f);
            const float wH = push ? smooth((u - 0.30f) / 0.30f) : smooth((u - 0.30f) / 0.32f), wC = push ? smooth((u - 0.55f) / 0.45f) : smooth((u - 0.62f) / 0.38f);
            const glm::vec3 pelvisStand = posOf(animTargets[static_cast<size_t>(m_pelvis)]);
            const glm::vec3 shift = posOf(m_lying[static_cast<size_t>(m_pelvis)]) - pelvisStand; // the standing pose sat on the pelvis
            // The legs' bodies (not the pelvis, not the legs themselves) first: seated = standing shifted, lying to it by wA, then to standing by wC.
            std::vector<char> leg(nb, 0);
            for (int i = 0; i < 2; ++i) leg[static_cast<size_t>(m_thigh[i])] = leg[static_cast<size_t>(m_calf[i])] = 1;
            for (size_t b = 0; b < nb; ++b) {
                if (leg[b]) continue;
                const bool isPelvis = static_cast<int>(b) == m_pelvis;
                // The upper body goes with the hips as they scoot in over the feet (held at the sit-up spot it pulls the pelvis back).
                const glm::vec3 seated = posOf(animTargets[b]) + shift + flat(-shift) * wH;
                // (the hips scoot in over the feet from 45 % on, and go up with wC)
                glm::vec3 pelvisPos = glm::mix(posOf(m_lying[b]), posOf(animTargets[b]), wC);
                if (isPelvis) {
                    pelvisPos.x = glm::mix(posOf(m_lying[b]).x, posOf(animTargets[b]).x, wH);
                    pelvisPos.z = glm::mix(posOf(m_lying[b]).z, posOf(animTargets[b]).z, wH);
                }
                const glm::vec3 pos = isPelvis ? pelvisPos
                                               : glm::mix(glm::mix(posOf(m_lying[b]), seated, wA), posOf(animTargets[b]), wC);
                const float kr = isPelvis ? std::max(0.8f * wA, wC) : 1.0f - (1.0f - wA) * (1.0f - wC);
                m_targets[b] = compose(glm::slerp(rotOf(m_lying[b]), rotOf(animTargets[b]), kr), pos);
            }
            const glm::vec3 lyingPelvis = posOf(m_lying[static_cast<size_t>(m_pelvis)]);
            // The upper body leans forward over the feet as the hips come over them (the squat: a person getting up from sitting
            // puts the chest over the feet before the legs straighten), eased in with the scoot and out as the stand takes over.
            if (m_s.getUpLean > 0.0f) {
                const float lean = m_s.getUpLean * wH * (1.0f - wC); // degrees
                const glm::vec3 pivot = posOf(m_targets[static_cast<size_t>(m_pelvis)]);
                const glm::vec3 axis = glm::normalize(glm::cross(kUp, m_facing));
                for (size_t b = 0; b < nb; ++b) {
                    if (leg[b] || static_cast<int>(b) == m_pelvis || posOf(m_targets[b]).y < pivot.y + 0.05f) continue;
                    m_targets[b] = turnAbout(m_targets[b], pivot, axis, lean);
                }
            }
            if (push) {
                // The hips are pushed up in an arc: the pelvis rises 25 cm over the scoot (the bridge) and comes down to the stand's line, so it
                // leaves the floor while it moves (it did not slide on the floor: the lower body held as one bunch).
                glm::mat4& tp = m_targets[static_cast<size_t>(m_pelvis)];
                tp[3].y += 0.25f * smooth(std::min(1.0f, 2.0f * wH)) * (1.0f - wC); // up over the scoot and held there till the stand takes over (it came back down to the floor with the hips over the ankles: a leg folded flat, past the knee's limit)
                // The hands plant beside the hips (two-bone arms from the seated shoulders to the floor at the sides) from 15 % and push; they let go
                // as the body stands.
                const float wP = smooth((u - 0.12f) / 0.18f) * (1.0f - wC);
                const glm::vec3 side = glm::normalize(glm::cross(kUp, m_facing));
                for (int i = 0; i < 2; ++i) {
                    if (m_upperArm[i] < 0 || m_forearm[i] < 0 || wP <= 0.0f) continue;
                    const size_t ua = static_cast<size_t>(m_upperArm[i]), fa = static_cast<size_t>(m_forearm[i]);
                    const glm::vec3 pu = posOf(animTargets[ua]), pl = posOf(animTargets[fa]);
                    const glm::vec3 E0 = 0.5f * (pu + pl), S0 = pu + (pu - E0), W0 = pl + (pl - E0);
                    const float Lu = glm::length(E0 - S0), Lf = glm::length(W0 - E0);
                    const glm::vec3 pelvisNow = posOf(m_targets[static_cast<size_t>(m_pelvis)]);
                    const glm::vec3 S = posOf(m_targets[ua]) + (S0 - pu);                  // the seated shoulder
                    const float sgn = glm::dot(posOf(animTargets[ua]) - posOf(animTargets[static_cast<size_t>(m_pelvis)]), side) >= 0.0f ? 1.0f : -1.0f;
                    glm::vec3 Wt = lyingPelvis + side * (0.28f * sgn) - m_facing * 0.05f;   // beside the hips, a little back
                    Wt.y = posOf(m_lying[fa]).y;                                            // on the floor (where the lying forearm rests)
                    glm::vec3 d = Wt - S;
                    const float len = std::clamp(glm::length(d), 0.05f, (Lu + Lf) * 0.999f);
                    d = glm::normalize(d);
                    const glm::vec3 W = S + d * len;
                    const float a = (Lu * Lu - Lf * Lf + len * len) / (2.0f * len);
                    const float h = std::sqrt(std::max(0.0f, Lu * Lu - a * a));
                    glm::vec3 pole = side * sgn - d * glm::dot(side * sgn, d);             // elbow out to the side
                    pole = glm::length(pole) > 1e-4f ? glm::normalize(pole) : kUp;
                    const glm::vec3 E = S + d * a + pole * h;
                    auto arcq = [](glm::vec3 from, glm::vec3 to) {
                        from = glm::normalize(from);
                        to = glm::normalize(to);
                        const float dp = glm::clamp(glm::dot(from, to), -1.0f, 1.0f);
                        if (dp > 0.9999f) return glm::quat(1, 0, 0, 0);
                        glm::vec3 ax = glm::cross(from, to);
                        if (glm::length(ax) < 1e-5f) ax = glm::cross(from, kUp);
                        return glm::angleAxis(std::acos(dp), glm::normalize(ax));
                    };
                    const glm::quat qu = arcq(E0 - S0, E - S) * rotOf(animTargets[ua]), qf = arcq(W0 - E0, W - E) * rotOf(animTargets[fa]);
                    m_targets[ua] = compose(glm::slerp(rotOf(m_targets[ua]), qu, wP), glm::mix(posOf(m_targets[ua]), 0.5f * (S + E), wP));
                    m_targets[fa] = compose(glm::slerp(rotOf(m_targets[fa]), qf, wP), glm::mix(posOf(m_targets[fa]), 0.5f * (E + W), wP));
                    (void)pelvisNow;
                }
            }
            for (int i = 0; i < 2; ++i) {
                const size_t t = static_cast<size_t>(m_thigh[i]), c = static_cast<size_t>(m_calf[i]);
                // Joints from the body centres (a thigh's and a calf's, the knee between them).
                auto chain = [](const glm::mat4& th, const glm::mat4& ca, glm::vec3& hip, glm::vec3& knee, glm::vec3& ankle) {
                    knee = 0.5f * (posOf(th) + posOf(ca));
                    hip = 2.0f * posOf(th) - knee;
                    ankle = 2.0f * posOf(ca) - knee;
                };
                glm::vec3 H0, K0, A0, H1, K1, A1;
                chain(animTargets[t], animTargets[c], H0, K0, A0);
                chain(m_lying[t], m_lying[c], H1, K1, A1);
                const float Lt = glm::length(H0 - K0), Lc = glm::length(K0 - A0);
                const glm::vec3 H = (push ? posOf(m_targets[static_cast<size_t>(m_pelvis)]) : lyingPelvis) + (H0 - pelvisStand); // the hip stays with the pelvis (pushed up: where its target is)
                const glm::vec3 A = glm::mix(A1, A0, wB);                       // the ankle slides in to the standing spot
                glm::vec3 d = A - H;
                // Never closer than the knee folds (about 40 degrees open: 0.3 m for these legs), never further than the leg is long.
                const float distMin = std::sqrt(std::max(1e-4f, Lt * Lt + Lc * Lc - 2.0f * Lt * Lc * std::cos(glm::radians(40.0f))));
                const float dist = std::max(distMin, std::min(glm::length(d), Lt + Lc - 1e-3f));
                d = glm::normalize(d);
                const float a = (Lt * Lt - Lc * Lc + dist * dist) / (2.0f * dist);
                const float h = std::sqrt(std::max(Lt * Lt - a * a, 0.0f));
                // The knee points up and forward (a knee that points only up has no direction when the ankle is under the hip, and its
                // target jumped 0.3 m between frames as the hips came over the feet).
                const glm::vec3 poleWant = kUp * 0.6f + m_facing;
                glm::vec3 pole = poleWant - d * glm::dot(poleWant, d);
                pole = glm::length(pole) > 1e-3f ? glm::normalize(pole) : m_facing;
                const glm::vec3 K = H + d * a + pole * h;                       // the knee up and forward
                auto arc = [](glm::vec3 from, glm::vec3 to) {
                    from = glm::normalize(from);
                    to = glm::normalize(to);
                    const float dp = glm::clamp(glm::dot(from, to), -1.0f, 1.0f);
                    if (dp > 0.9999f) return glm::quat(1, 0, 0, 0);
                    glm::vec3 ax = glm::cross(from, to);
                    if (glm::length(ax) < 1e-5f) ax = glm::cross(from, kUp);
                    return glm::angleAxis(std::acos(dp), glm::normalize(ax));
                };
                // The sit pose of this leg: from the lying pose (straight legs along the floor) by wB, then standing by wC.
                const glm::quat qt = arc(K0 - H0, K - H) * rotOf(animTargets[t]);
                const glm::quat qc = arc(A0 - K0, A - K) * rotOf(animTargets[c]);
                const glm::quat lt = rotOf(m_lying[t]), lc = rotOf(m_lying[c]);
                const glm::vec3 pt = glm::mix(posOf(m_lying[t]), 0.5f * (H + K), wB), pc = glm::mix(posOf(m_lying[c]), 0.5f * (K + A), wB);
                const glm::quat st = glm::slerp(lt, qt, wB), sc = glm::slerp(lc, qc, wB);
                m_targets[t] = compose(glm::slerp(st, rotOf(animTargets[t]), wC), glm::mix(pt, posOf(animTargets[t]), wC));
                m_targets[c] = compose(glm::slerp(sc, rotOf(animTargets[c]), wC), glm::mix(pc, posOf(animTargets[c]), wC));
            }
            // The torso is helped up while it sits up; the pelvis is lifted only when the hips go over the feet.
            m_balance = std::max(0.5f * wA, std::max(wH, wC));
            if (push) m_balance = std::max(0.15f * wA, smooth((u - 0.28f) / 0.10f)); // (the bridge needs the full help from its start)
        }
        for (size_t j = 0; j < m_strength.size(); ++j) {
            const float tone = m_desc.joints[j].tone >= 0.0f ? m_desc.joints[j].tone : m_s.tone;
            m_strength[j] = tone + (1.0f - tone) * smooth(m_time / std::max(0.1f, m_s.riseSeconds * 0.2f));
        }
        if (m_time >= m_s.riseSeconds) enter(State::Settling);
        return;
    }
    case State::Settling:
        if (glm::length(m_toward) > 0.5f) {
            const float a = std::atan2(m_facing.x, m_facing.z), want = std::atan2(m_toward.x, m_toward.z);
            const float d = std::remainder(want - a, 2.0f * glm::pi<float>());
            const float stepA = glm::radians(m_s.turnRate) * dt;
            const float y = a + std::clamp(d, -stepA, stepA);
            m_facing = glm::vec3(std::sin(y), 0.0f, std::cos(y));
        }
        if (m_time >= m_s.settleSeconds) enter(State::Animated);
        return;
    }
}

RagdollDrive PoweredRagdoll::drive() const {
    RagdollDrive d;
    if (!physical()) return d;
    const size_t nj = m_desc.joints.size();
    d.targets = m_targets;
    // The braced lean: the torso (and what rides it) turned about the pelvis toward the attacker.
    if (m_state == State::Reacting && std::abs(m_lean) > 0.05f && m_torso >= 0 && d.targets.size() > static_cast<size_t>(m_torso)) {
        const glm::vec3 pivot = posOf(d.targets[static_cast<size_t>(m_pelvis)]);
        for (size_t b = 0; b < d.targets.size(); ++b) {
            // Above the pelvis only: the torso, the head, the arms.
            if (static_cast<int>(b) == m_pelvis || posOf(d.targets[b]).y < pivot.y + 0.05f) continue;
            d.targets[b] = turnAbout(d.targets[b], pivot, m_leanAxis, m_lean);
        }
    }
    // A buckled knee (a blow on a leg): the hips sink, that ankle comes up and back, both legs fold at the knee, the feet stay.
    if (m_state == State::Reacting && m_buckle > 0.01f) {
        const float h = m_buckle * m_s.buckleDrop;
        std::vector<char> leg(d.targets.size(), 0);
        for (int i = 0; i < 2; ++i) {
            if (m_thigh[i] >= 0) leg[static_cast<size_t>(m_thigh[i])] = 1;
            if (m_calf[i] >= 0) leg[static_cast<size_t>(m_calf[i])] = 1;
        }
        for (size_t b = 0; b < d.targets.size(); ++b)
            if (!leg[b]) d.targets[b][3].y -= h;
        auto arcq = [](glm::vec3 from, glm::vec3 to) {
            from = glm::normalize(from);
            to = glm::normalize(to);
            const float dp = glm::clamp(glm::dot(from, to), -1.0f, 1.0f);
            if (dp > 0.9999f) return glm::quat(1, 0, 0, 0);
            glm::vec3 ax = glm::cross(from, to);
            if (glm::length(ax) < 1e-5f) ax = glm::cross(from, kUp);
            return glm::angleAxis(std::acos(dp), glm::normalize(ax));
        };
        for (int i = 0; i < 2; ++i) {
            if (m_thigh[i] < 0 || m_calf[i] < 0) continue;
            const size_t t = static_cast<size_t>(m_thigh[i]), c = static_cast<size_t>(m_calf[i]);
            const glm::vec3 K0 = 0.5f * (posOf(m_targets[t]) + posOf(m_targets[c]));
            const glm::vec3 H0 = 2.0f * posOf(m_targets[t]) - K0, A0 = 2.0f * posOf(m_targets[c]) - K0;
            const float Lt = glm::length(H0 - K0), Lc = glm::length(K0 - A0);
            const glm::vec3 H = H0 - kUp * h;
            glm::vec3 A = A0;
            if (i == m_buckleLeg) A += kUp * (0.10f * m_buckle) - m_facing * (0.22f * m_buckle);
            glm::vec3 dd = A - H;
            const float dist = std::max(1e-3f, std::min(glm::length(dd), Lt + Lc - 1e-3f));
            dd = glm::normalize(dd);
            const float a = (Lt * Lt - Lc * Lc + dist * dist) / (2.0f * dist);
            const float hh = std::sqrt(std::max(Lt * Lt - a * a, 0.0f));
            glm::vec3 pole = m_facing - dd * glm::dot(m_facing, dd); // the knee goes forward
            pole = glm::length(pole) > 1e-3f ? glm::normalize(pole) : kUp;
            const glm::vec3 K = H + dd * a + pole * hh;
            d.targets[t] = compose(arcq(K0 - H0, K - H) * rotOf(m_targets[t]), 0.5f * (H + K));
            d.targets[c] = compose(arcq(A0 - K0, A - K) * rotOf(m_targets[c]), 0.5f * (K + A));
        }
    }
    d.jointStrength = m_strength;
    d.jointFrequency.resize(nj);
    for (size_t j = 0; j < nj; ++j) d.jointFrequency[j] = std::max(0.05f, m_desc.joints[j].stiffness);
    d.assistBodies = { m_pelvis };
    // Reacting (task 196b): after the first give (a fifth of its time) the chest is pulled back too,
    // harder as the time runs out, so the torso returns instead of hanging leaned back.
    const float back = m_state == State::Reacting ? smooth((m_time - 0.2f * m_budget) / std::max(0.05f, 0.6f * m_budget)) : 0.0f;
    if (m_torso >= 0 && (m_state == State::Rising || m_state == State::Settling || (m_state == State::Reacting && back > 0.0f))) d.assistBodies.push_back(m_torso);
    // Rising face up: the feet are held where the sit-up put them (they slid away as the legs straightened).
    if (m_state == State::Rising)
        for (int i = 0; i < 2; ++i)
            if (m_calf[i] >= 0) d.assistBodies.push_back(m_calf[i]);
    // Face down, the hands carry the chest on all fours: the forearms are held where the pose puts them (on the floor).
    if (m_state == State::Rising && !m_faceUp)
        for (int i = 0; i < 2; ++i)
            if (m_forearm[i] >= 0) d.assistBodies.push_back(m_forearm[i]);
    switch (m_state) {
    case State::Reacting: d.assist = std::max(m_s.assist * m_balance, m_s.recover * back); break;
    case State::Rising: d.assist = m_s.assist * m_balance; break;
    case State::Settling: d.assist = m_s.assist; break;
    default: d.assist = 0.0f; break;
    }
    if (m_state == State::Limp) {
        // Muscle tone: every joint springs softly toward its own rest, a little of its muscle left.
        d.relaxed.assign(nj, 1);
        d.restAngle.resize(nj);
        for (size_t j = 0; j < nj; ++j) {
            const RagdollJoint& jt = m_desc.joints[j];
            d.jointStrength[j] = jt.tone >= 0.0f ? jt.tone : m_s.tone;
            d.jointFrequency[j] *= m_s.toneFrequency;
            d.restAngle[j] = jt.hinge ? jt.straightDegrees + jt.restDegrees : 0.0f;
        }
    }
    return d;
}

float PoweredRagdoll::skinBlend() const {
    switch (m_state) {
    case State::Animated: return 1.0f;
    case State::Settling: return smooth(m_time / std::max(0.05f, m_s.settleSeconds));
    default: return 0.0f;
    }
}

float PoweredRagdoll::rise() const {
    switch (m_state) {
    case State::Rising: return smooth(m_time / std::max(0.1f, m_s.riseSeconds));
    case State::Settling:
    case State::Animated: return 1.0f;
    default: return 0.0f;
    }
}

} // namespace khy
