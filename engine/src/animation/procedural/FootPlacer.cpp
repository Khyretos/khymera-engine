// Credit: original (two-bone IK is the law of cosines on two limb lengths; no source needed).
// FootPlacer (khy/AnimRig.h): the feet on the ground under them, the hips as low as a standing foot needs, footstep
// planning onto one tread. Part of the procedural body layers: see README.md in this folder.
#include "khy/AnimRig.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace khy {

namespace {

// Rotation of a transform that may carry (uniform) scale.
glm::quat rotationOf(const glm::mat4& m) {
    glm::mat3 r(m);
    for (int i = 0; i < 3; ++i) {
        const float len = glm::length(r[i]);
        if (len > 1e-8f) r[i] /= len;
    }
    return glm::normalize(glm::quat_cast(r));
}

glm::vec3 positionOf(const glm::mat4& m) { return glm::vec3(m[3]); }

// Shortest rotation taking direction `from` onto `to`.
glm::quat rotationBetween(glm::vec3 from, glm::vec3 to) {
    const float lf = glm::length(from), lt = glm::length(to);
    if (lf < 1e-8f || lt < 1e-8f) return glm::quat(1, 0, 0, 0);
    from /= lf;
    to /= lt;
    const float d = glm::clamp(glm::dot(from, to), -1.0f, 1.0f);
    if (d < -0.99999f) {
        glm::vec3 axis = glm::cross(glm::vec3(1, 0, 0), from);
        if (glm::length(axis) < 1e-4f) axis = glm::cross(glm::vec3(0, 1, 0), from);
        return glm::angleAxis(glm::pi<float>(), glm::normalize(axis));
    }
    // The half-way quaternion: exact for small turns too. (acos of a dot
    // near 1 loses them: a cut-off at 0.99999 left a two-bone chain up to
    // a quarter of a degree short, 3 mm at the end of a leg.)
    const glm::vec3 c = glm::cross(from, to);
    return glm::normalize(glm::quat(1.0f + d, c.x, c.y, c.z));
}

} // namespace

// ---------------------------------------------------------------------
// Foot placement

FootPlacer::FootPlacer(const ModelData& model, const TwoBoneChain& left, const TwoBoneChain& right, int pelvis)
    : FootPlacer(model, left, right, pelvis, Settings{}) {}

FootPlacer::FootPlacer(const ModelData& model, const TwoBoneChain& left, const TwoBoneChain& right, int pelvis, const Settings& s)
    : m_left(left), m_right(right), m_pelvis(pelvis), m_s(s) {
    if (!valid()) return;
    std::vector<glm::mat4> rest(model.bones.size());
    for (size_t b = 0; b < model.bones.size(); ++b)
        rest[b] = model.bones[b].parent >= 0 ? rest[static_cast<size_t>(model.bones[b].parent)] * model.bones[b].localRest : model.bones[b].localRest;
    const TwoBoneChain* legs[2] = { &m_left, &m_right };
    for (int i = 0; i < 2; ++i) {
        const int foot = legs[i]->end;
        for (size_t b = 0; b < model.bones.size(); ++b)
            if (model.bones[b].parent == foot) {
                m_ball[i] = static_cast<int>(b);
                break;
            }
        // Heights above the lowest point of the foot at rest (the floor).
        const float ankle = positionOf(rest[static_cast<size_t>(foot)]).y;
        const float ball = m_ball[i] >= 0 ? positionOf(rest[static_cast<size_t>(m_ball[i])]).y : ankle;
        const float floor = std::min(0.0f, std::min(ankle, ball));
        m_ankleRest[i] = ankle - floor;
        m_ballRest[i] = ball - floor;
        if (m_ball[i] >= 0) {
            glm::vec3 along = positionOf(rest[static_cast<size_t>(m_ball[i])]) - positionOf(rest[static_cast<size_t>(foot)]);
            along.y = 0.0f;
            m_footFront[i] = glm::length(along) * (1.0f + m_s.tipLength);
        }
    }
    m_forward = modelForward(model);
    m_forward.y = 0.0f;
    m_forward = glm::length(m_forward) > 1e-4f ? glm::normalize(m_forward) : glm::vec3(0.0f, 0.0f, 1.0f);
}

// Task 122g: where along `forward` (m, + = further) the foot about to land at
// `landing` should come down so all of it, heel to toe, stands on one tread.
// 0 off stairs, or when no spot within planFoothold is clear.
float FootPlacer::planShift(int foot, const glm::vec3& landing, const glm::vec3& forward, const SurfaceQuery& ground, float otherFloor,
                            bool otherDown, bool* stairs, const float* keepTread, float* tread) const {
    constexpr int kHalf = 32;          // samples each way
    constexpr float kStep = 0.02f;     // m between them
    constexpr float kRiser = 0.04f;    // a jump this high between two samples is a step's edge
    constexpr float kSame = 0.015f;    // within this, one tread
    float h[2 * kHalf + 1];
    bool ok[2 * kHalf + 1];
    const float base = otherDown ? otherFloor : 0.0f;
    const float top = base + m_s.maxRaise + 0.25f;
    bool riser = false;
    for (int k = -kHalf; k <= kHalf; ++k) {
        const glm::vec3 q = landing + forward * (float(k) * kStep);
        glm::vec3 hit, n;
        const size_t j = khy::toIndex(k + kHalf);
        // Within a step's reach of the standing foot's floor (the body's own height moves through
        // the swing: what is out of reach now from the body's origin is not from the other foot).
        ok[j] = ground(glm::vec3(q.x, top, q.z), hit, n) && n.y > 0.7f && hit.y < base + m_s.maxRaise + 0.05f && hit.y > base - m_s.maxDrop - 0.05f;
        h[j] = ok[j] ? hit.y : 0.0f;
        if (j > 0 && ok[j] && ok[j - 1] && std::abs(h[j] - h[j - 1]) > kRiser) riser = true;
    }
    if (stairs) *stairs = riser;
    if (!riser) return 0.0f; // flat ground or a slope: the clip's step is fine
    const int back = static_cast<int>(std::ceil((m_s.planHeelBack + m_s.planMargin) / kStep));
    const int front = static_cast<int>(std::ceil((m_footFront[foot & 1] + m_s.planMargin) / kStep));
    const int reach = std::min(kHalf - std::max(back, front), static_cast<int>(m_s.planFoothold / kStep));
    float best = 1e9f, bestShift = 0.0f;
    for (int c = -reach; c <= reach; ++c) {
        const size_t jc = khy::toIndex(c + kHalf);
        if (!ok[jc]) continue;
        bool clear = true;
        for (int k = c - back; k <= c + front && clear; ++k) {
            const size_t j = khy::toIndex(k + kHalf);
            clear = ok[j] && std::abs(h[j] - h[jc]) < kSame;
        }
        if (!clear) continue;
        float cost = std::abs(float(c) * kStep);
        // One foot to a tread: the one the other foot stands on costs more.
        if (otherDown && std::abs(h[jc] - otherFloor) < 0.03f && std::abs(h[jc] - h[static_cast<size_t>(kHalf)]) < 0.3f) cost += 0.12f;
        // The second look keeps the first one's tread (told apart by its height over the other
        // foot's floor, which the body's rising does not change), unless it is no longer clear.
        if (keepTread && otherDown && std::abs((h[jc] - otherFloor) - *keepTread) > 0.03f) cost += 0.15f;
        if (cost < best) {
            best = cost;
            bestShift = float(c) * kStep;
            if (tread) *tread = h[jc] - base;
        }
    }
    return bestShift;
}

// Task 122g: the swing's footstep. Learns, from each landing, where the clip
// puts the ankle down and how long a swing lasts; as the foot lifts (and
// again at 40 % of the swing) predicts this landing (that spot, carried on
// by the body's motion for the rest of the swing) and plans the move there;
// grows the move over the swing. Returns this frame's move (model space).
glm::vec3 FootPlacer::planFootstep(int i, const glm::vec3& clipAnkle, float soleAbove, const SurfaceQuery& ground, float dt) {
    const bool inAir = soleAbove > 0.02f;
    if (inAir && !m_air[i]) { // lifting off: a new swing
        m_airTime[i] = 0.0f;
        m_plans[i] = 0;
        m_planStairs[i] = false;
        m_plan[i] = glm::vec3(0.0f);
        m_planApplied[i] = glm::vec3(0.0f);
    } else if (!inAir && m_air[i]) { // landing: what this swing was
        if (m_airTime[i] > 0.08f && m_airTime[i] < 1.2f)
            m_swingTime[i] = m_swingTime[i] > 0.0f ? 0.5f * (m_swingTime[i] + m_airTime[i]) : m_airTime[i];
        m_landAt[i] = clipAnkle;
        m_haveLand[i] = true;
        if (glm::length(m_planApplied[i]) > 0.005f) ++m_plannedLandings;
    }
    m_air[i] = inAir;
    if (!inAir) {
        m_planFloorOk[i] = false;
        return m_planApplied[i]; // standing where it was put down (the lock holds it there)
    }
    m_airTime[i] += dt;
    glm::vec3 v(m_bodyVelocity.x, 0.0f, m_bodyVelocity.z);
    const float speed = glm::length(v);
    const float swing = m_swingTime[i];
    if (m_haveLand[i] && swing > 0.1f && speed > 0.3f && m_plans[i] < 2 && (m_plans[i] == 0 || m_airTime[i] > 0.4f * swing)) {
        ++m_plans[i];
        const glm::vec3 forward = v / speed;
        glm::vec3 landing = m_landAt[i] + v * std::max(0.0f, swing - m_airTime[i]);
        landing.y = clipAnkle.y;
        // The other foot's floor: where it stands now (it is down while this one swings).
        float otherFloor = 0.0f;
        bool otherDown = !m_air[1 - i]; // last frame's: this frame's is not known yet for the right foot
        if (otherDown) {
            glm::vec3 hit, n;
            const glm::vec3 other = m_lastFoot[1 - i];
            otherDown = ground(glm::vec3(other.x, m_s.maxRaise + 0.25f, other.z), hit, n);
            otherFloor = hit.y;
        }
        bool stairs = false;
        float tread = 0.0f;
        const float keep = m_planTread[i];
        m_plan[i] = forward * planShift(i, landing, forward, ground, otherFloor, otherDown, &stairs, m_plans[i] > 1 && m_planStairs[i] ? &keep : nullptr, &tread);
        m_planStairs[i] = stairs;
        m_planTread[i] = tread;
        if (stairs) m_stairsAge = 0.0f;
    }
    // On stairs, the tread it will land on, looked up again each frame (the body rises and moves
    // on under it): the swing goes to that height, not to a step seen further on (apply).
    m_planFloorOk[i] = false;
    if (m_planStairs[i] && m_haveLand[i] && swing > 0.1f) {
        glm::vec3 landing = m_landAt[i] + v * std::max(0.0f, swing - m_airTime[i]) + m_plan[i];
        glm::vec3 hit, n;
        if (ground(glm::vec3(landing.x, m_s.maxRaise + 0.25f, landing.z), hit, n) && hit.y < m_s.maxRaise + 0.05f) {
            m_planFloor[i] = hit.y;
            m_planFloorOk[i] = true;
        }
    }
    const float reach = std::max(0.05f, m_s.planReach * (swing > 0.1f ? swing : 0.35f));
    const float t = glm::clamp(m_airTime[i] / reach, 0.0f, 1.0f);
    const glm::vec3 want = m_plan[i] * (t * t * (3.0f - 2.0f * t));
    // A re-plan that moves the spot eases to it (never a jump in one frame).
    m_planApplied[i] += (want - m_planApplied[i]) * (dt > 0.0f ? 1.0f - std::exp(-25.0f * dt) : 1.0f);
    return m_planApplied[i];
}

void FootPlacer::apply(const ModelData& model, Pose& pose, const GroundQuery& ground, float dt, float weight) {
    SurfaceQuery flat;
    if (ground)
        flat = [&ground](const glm::vec3& from, glm::vec3& hit, glm::vec3& normal) {
            normal = glm::vec3(0.0f, 1.0f, 0.0f);
            return ground(from, hit);
        };
    apply(model, pose, flat, dt, weight);
}

void FootPlacer::apply(const ModelData& model, Pose& pose, const SurfaceQuery& ground, float dt, float weight) {
    if (!valid()) return;
    // The ground stays where it is in the world while the body rises or sinks over it (setBodyRise).
    if (std::abs(m_bodyRise) > 1e-6f && std::abs(m_bodyRise) < 0.5f) {
        for (int i = 0; i < 2; ++i) {
            m_footOffset[i] -= m_bodyRise;
            if (m_aheadFloor[i] > -1e8f) m_aheadFloor[i] -= m_bodyRise;
        }
    }
    m_bodyRise = 0.0f;
    if (dt > 0.0f && m_stairsAge < 1e8f) m_stairsAge += dt;
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    // On a flight of stairs at a jog the body lags the treads (the capsule eases up): the toes' ground is further over the model's
    // origin than a step; maxRaise alone made the probe drop it as a wall and clamped the foot 16 cm into the riser.
    const float raiseMax = m_s.maxRaise + (m_stairsAge < 1.5f ? m_s.stairsRaiseExtra : 0.0f);
    const float maxTilt = glm::radians(m_s.maxTilt);
    glm::vec3 wantNormal[2] = { up, up };
    weight = glm::clamp(weight, 0.0f, 1.0f);
    const std::vector<glm::mat4> world = poseToModel(model, pose);
    const TwoBoneChain* legs[2] = { &m_left, &m_right };
    glm::vec3 feet[2], clipFeet[2];
    float want[2] = { 0.0f, 0.0f };
    float floorOf[2] = { 0.0f, 0.0f };   // the highest ground under the foot, unclamped
    float snap[2] = { 0.0f, 0.0f };      // how far down a nearly planted sole goes to lie flush (Settings::soleSnap)
    glm::vec3 backOff[2]{};              // a toe over the next step: the foot moves back by this (Settings::toeBackOff)
    float soleAbove[2] = { 0.0f, 0.0f }; // how high the animated sole is off its floor
    bool found[2] = { false, false };
    for (int i = 0; i < 2; ++i) {
        feet[i] = positionOf(world[static_cast<size_t>(legs[i]->end)]);
        glm::vec3 ball = m_ball[i] >= 0 ? positionOf(world[static_cast<size_t>(m_ball[i])]) : feet[i];
        // (below the model's floor plane is kept, down to -maxSunk: a blend of the run and the walk clips has the ball 7 cm under it,
        // and a sole that is not seen under the ground is not lifted out of it)
        soleAbove[i] = std::max(-m_s.maxSunk, std::min(feet[i].y - m_ankleRest[i], ball.y - m_ballRest[i]));
        clipFeet[i] = feet[i];
        if (weight <= 0.0f || !ground) continue;
        // Task 122g: the footstep planned as the foot lifted; the foot is probed, and put down, there.
        if (m_s.planFoothold > 0.0f) {
            const glm::vec3 shift = planFootstep(i, clipFeet[i], soleAbove[i], ground, dt);
            feet[i] += shift;
            ball += shift;
        }
        // Heel, ball and tip: the highest ground under any of them is the
        // foot's (stepping onto a box with the toes, it rises before they
        // would go in). The normal is the one under the ankle, else the
        // highest point's.
        glm::vec3 along(ball.x - feet[i].x, 0.0f, ball.z - feet[i].z);
        // A foot in the air also probes where its toe tip is going.
        glm::vec3 ahead(0.0f);
        if (m_haveLastFoot && dt > 0.0f && soleAbove[i] > 0.02f) {
            ahead = (clipFeet[i] - m_lastFoot[i]) * (m_s.lookAhead / dt);
            ahead.y = 0.0f;
        }
        const glm::vec3 points[4] = { feet[i] - along * m_s.heelLength, ball, ball + along * m_s.tipLength, ball + along * m_s.tipLength + ahead };
        int count = m_ball[i] >= 0 && glm::length(along) > 1e-3f ? 3 : 1;
        if (count == 3 && glm::length(ahead) > 0.01f) count = 4;
        glm::vec3 normal = up;
        glm::vec3 ballHit(0.0f), ballNormal = up;
        bool haveBall = false;
        glm::vec3 probeHit[3]{}, probeNormal[3] = { up, up, up };
        backOff[i] = glm::vec3(0.0f);
        bool probeOk[3] = { false, false, false };
        bool freshAhead = false; // the look-ahead sees a riser above the foot right now
        for (int k = 0; k < count; ++k) {
            const glm::vec3 at = k == 0 && count == 1 ? feet[i] : points[k];
            glm::vec3 hit, n;
            if (!ground(at + glm::vec3(0.0f, m_s.probeUp, 0.0f), hit, n)) continue;
            // Too high is a wall, not a floor for this foot; a hit where the
            // ray starts means it started inside something (toes in a wall).
            if (hit.y > raiseMax + 0.05f || hit.y > at.y + m_s.probeUp - 0.01f) continue;
            if (k < 3) {
                probeHit[k] = hit;
                probeNormal[k] = n;
                probeOk[k] = true;
            }
            if (!found[i] || hit.y > floorOf[i] + 1e-3f) {
                floorOf[i] = hit.y;
                normal = n;
            }
            found[i] = true;
            if (k == 1) {
                ballHit = hit;
                ballNormal = n;
                haveBall = true;
            }
            // A step seen ahead stays wanted for the rest of the swing (the
            // look-ahead probe flickers on and off the step's edge). Task
            // 122c: a step, not the slope going on: on a dune the ground
            // 1 m ahead is 25 cm higher, and kept for the rest of the swing
            // that height put the foot down 17 cm over the sand, where the
            // lock then held it. Ahead counts only above the plane under the
            // ball by more than a kerb.
            if (k == 3) {
                bool step = true;
                if (haveBall && ballNormal.y > 0.3f) {
                    const glm::vec3 d = hit - ballHit;
                    const float onPlane = ballHit.y - (ballNormal.x * d.x + ballNormal.z * d.z) / ballNormal.y;
                    step = hit.y > onPlane + 0.04f;
                }
                if (step) {
                    m_aheadFloor[i] = std::max(m_aheadFloor[i], hit.y);
                    freshAhead = hit.y > at.y + 0.02f;
                }
            }
        }
        // Task 122c: on a slope the foot's floor is the plane under its ball,
        // at the ankle; heel or toe count over it only as a step (a kerb's
        // height above the plane). Before, the highest of heel, ball and toe
        // was the floor: walking up a 14 degree dune that is the toe's, and
        // the standing foot stood 5-7 cm over the sand.
        if (m_s.slopePlane && haveBall && ballNormal.y > 0.3f && count >= 3) {
            auto onPlane = [&](const glm::vec3& p) { return ballHit.y - (ballNormal.x * (p.x - ballHit.x) + ballNormal.z * (p.z - ballHit.z)) / ballNormal.y; };
            floorOf[i] = onPlane(feet[i]);
            normal = ballNormal;
            // A heel over another tread than the ball's (a stair's edge
            // under the arch): forward, until the heel is on the ball's
            // tread too, if that is near (task 122d).
            bool heelMoved = false;
            if (probeOk[0] && m_s.heelOnTread > 0.0f && soleAbove[i] < m_s.toeBackOff &&
                std::abs(probeHit[0].y - onPlane(points[0])) > 0.04f) {
                float a = 0.0f, b = 1.0f; // heel .. ball: the edge
                for (int it = 0; it < 6; ++it) {
                    const float m = (a + b) * 0.5f;
                    glm::vec3 h2, n2;
                    const glm::vec3 q = glm::mix(points[0], points[1], m);
                    const bool other = !ground(q + glm::vec3(0.0f, m_s.probeUp, 0.0f), h2, n2) || std::abs(h2.y - onPlane(q)) > 0.04f;
                    (other ? a : b) = m;
                }
                glm::vec3 fwd = points[1] - points[0];
                fwd.y = 0.0f;
                const float len = glm::length(fwd);
                const float shift = len * (a + b) * 0.5f + 0.015f;
                if (len > 1e-4f && shift <= m_s.heelOnTread) {
                    // Faded in as it comes down (all of it 3 cm over the floor, where the lock takes hold).
                    const float t = glm::clamp((m_s.toeBackOff - soleAbove[i]) / std::max(1e-3f, m_s.toeBackOff - 0.03f), 0.0f, 1.0f);
                    backOff[i] = fwd / len * shift * (t * t * (3.0f - 2.0f * t));
                    heelMoved = true;
                }
            }
            for (int k : { 0, 2 })
                if (!(k == 0 && heelMoved) && probeOk[k] && probeHit[k].y > onPlane(points[k]) + 0.04f && probeHit[k].y > floorOf[i]) {
                    // Only the toe over a higher step, the ball not (a foot
                    // coming down just short of the next stair): back off the
                    // edge instead of up onto it, where the rest of the foot
                    // would stand on air (task 122c).
                    if (k == 2 && heelMoved) continue; // both ends off the tread: the heel's move stands
                    if (k == 2 && m_s.toeBackOff > 0.0f && soleAbove[i] < m_s.toeBackOff) {
                        float a = 0.0f, b = 1.0f; // ball .. toe: the edge
                        for (int it = 0; it < 6; ++it) {
                            const float m = (a + b) * 0.5f;
                            glm::vec3 h2, n2;
                            const glm::vec3 q = glm::mix(points[1], points[2], m);
                            const bool high = ground(q + glm::vec3(0.0f, m_s.probeUp, 0.0f), h2, n2) && h2.y > onPlane(q) + 0.04f;
                            (high ? b : a) = m;
                        }
                        glm::vec3 back = points[1] - points[2];
                        back.y = 0.0f;
                        backOff[i] = back * (1.0f - (a + b) * 0.5f) + (glm::length(back) > 1e-4f ? glm::normalize(back) * 0.015f : glm::vec3(0.0f));
                        continue;
                    }
                    floorOf[i] = probeHit[k].y;
                    normal = probeNormal[k];
                }
        }
        // Task 122c: coming down, the step it is going to land on is under it
        // by now. Kept to the end of the swing, a step seen 0.3 s ahead (the
        // next tread, or the one after) put the foot down on air over the
        // one it landed on, 20 cm up (Kees: "walks like a kid" on the stairs).
        if (m_haveLastFoot && dt > 0.0f && m_s.lookAheadUntilDown && (clipFeet[i].y - m_lastFoot[i].y) / dt < -0.05f && !freshAhead) m_aheadFloor[i] = -1e9f;
        // Task 122g: on stairs the planned landing's tread is where the swing goes (a step seen 0.3 s
        // ahead lifted the foot to the tread after it, and it came down late, landing 5-10 cm over the step).
        if (m_planFloorOk[i] && soleAbove[i] > 0.02f) m_aheadFloor[i] = m_planFloor[i];
        if (soleAbove[i] <= 0.02f) m_aheadFloor[i] = -1e9f; // planted: the swing is over
        else if (found[i] && m_aheadFloor[i] > floorOf[i]) floorOf[i] = m_aheadFloor[i];
        if (!found[i]) continue;
        want[i] = glm::clamp(floorOf[i], -m_s.maxDrop, raiseMax);
        if (m_s.soleSnap > 0.0f && soleAbove[i] < m_s.soleSnap) {
            const float t = glm::clamp(2.0f * soleAbove[i] / m_s.soleSnap - 1.0f, 0.0f, 1.0f); // 0 up to half, 1 at soleSnap
            snap[i] = soleAbove[i] * (1.0f - t * t * (3.0f - 2.0f * t)); // not the pelvis's business: a leg reaches 2 cm
        }
        // A foot in the air over higher ground clears it by the clip's swing
        // height or `swingClearance`, whichever is less, instead of lifting
        // the whole swing on top of it: a trailing foot over the step behind
        // it, walking down stairs, came up to the hip and the leg folded
        // and flipped (task 121b). It is the same as before once it lands.
        if (m_s.swingClearance >= 0.0f && soleAbove[i] > 0.02f && want[i] > 0.0f)
            want[i] = std::max(0.0f, want[i] - soleAbove[i] + std::min(soleAbove[i], m_s.swingClearance));
        // Tilt toward the slope, at most maxTilt, scaled by weight.
        const glm::vec3 axis = glm::cross(up, normal);
        const float sn = glm::length(axis);
        if (sn > 1e-4f && normal.y > 0.0f) {
            const float angle = std::min(std::atan2(sn, normal.y), maxTilt) * weight;
            wantNormal[i] = glm::angleAxis(angle, axis / sn) * up;
        }
    }
    // Bug 218-34 (Kees: "you always try to have your optimal height based on the ground you're
    // touching with your feet"): only the feet that stand say how low the hips go. A swinging
    // foot over lower ground (the trailing foot off a kerb) pulled them down the whole step.
    // No foot down (a run's flight): the hips stay where they are.
    float lowestStanding = 1e9f;
    for (int i = 0; i < 2; ++i)
        if (soleAbove[i] <= 0.02f) lowestStanding = std::min(lowestStanding, want[i]);
    const float wantPelvis = lowestStanding < 1e8f ? std::max(-m_s.maxDrop, std::min(0.0f, lowestStanding)) : m_pelvisOffset;
    for (int i = 0; i < 2; ++i) {
        if (m_s.soleSnapIn > 0.0f && dt > 0.0f) {
            // On quickly but not at once; off at once (a foot lifting off is let go as before).
            if (snap[i] > m_snapNow[i]) m_snapNow[i] += (snap[i] - m_snapNow[i]) * (1.0f - std::exp(-m_s.soleSnapIn * dt));
            else m_snapNow[i] = snap[i];
            snap[i] = m_snapNow[i];
        }
        want[i] -= snap[i];
    }
    const float k = dt > 0.0f ? 1.0f - std::exp(-m_s.smoothing * dt) : 1.0f;
    const float kUp = dt > 0.0f ? 1.0f - std::exp(-std::max(m_s.riseSmoothing, m_s.smoothing) * dt) : 1.0f;
    for (int i = 0; i < 2; ++i) {
        const float before = m_footOffset[i];
        const bool inAir = soleAbove[i] > 0.02f;
        // Bug 218-34: a foot in the air goes down to lower ground as quickly as up (it lands there,
        // it doesn't pop: it is moving down anyway). At `smoothing` a run's foot came down off a
        // kerb 4-5 cm over the ground below and was held there, floating, the hips low over it.
        if ((inAir || m_dropVel[i] < 0.0f) && want[i] < before && m_s.swingDropHalfLife > 0.0f && dt > 0.0f) {
            // Down to lower ground in the air: a critically damped spring from where it is and how fast it is already
            // coming down (it eases in and out; integrated exactly, so 4 frames at 15 fps follow the path of 16 at 60).
            // Once the clip has it down it goes on with the spring to the floor (at `smoothing` the last cm hung on).
            const float w = 2.0f * 0.69314718f / m_s.swingDropHalfLife;
            const float gap = before - want[i];
            const float j1 = m_dropVel[i] + gap * w;
            const float e = std::exp(-w * dt);
            m_footOffset[i] = want[i] + std::max(0.0f, e * (gap + j1 * dt)); // never past the ground it goes to
            m_dropVel[i] = std::min(0.0f, e * (m_dropVel[i] - j1 * w * dt));
        } else {
            m_footOffset[i] += (want[i] - m_footOffset[i]) * (want[i] > m_footOffset[i] || inAir ? kUp : k);
            m_dropVel[i] = 0.0f;
        }
        // A foot in the air rises onto a step at a limited speed (a knee
        // that snaps up in one frame is a pop); a planted one at once.
        // Task 122h (Kees: "you see the character shaking a lot" on the stairs): a foot whose floor
        // comes up by more than a kerb at once is not standing on that floor yet: it is a foot
        // starting its swing with the toes still down (the clip's sole under 2 cm), slid over the
        // next tread's edge. It was put up the whole riser in one frame (16 cm, the knee 61 degrees
        // in a frame, once a step), and from a foot held below the model's origin the old limit
        // (from max(before, 0)) let it jump to the origin's height at once too. Both rise at the
        // swing's speed now, from where the foot is.
        // The rise eases in (swingRiseAccel): a near-straight knee turns fast for a little rise of
        // the foot, and 5 cm in the first frame still bent a straight standing knee 35 degrees.
        const bool stepUp = m_haveLastFoot && want[i] - before > m_s.stepUpAtOnce; // (the first frame: where it is put, at once)
        const bool limited = (inAir || stepUp) && dt > 0.0f && m_s.swingRiseSpeed > 0.0f;
        if (!limited || want[i] <= before) m_riseSpeed[i] = 0.0f;
        else m_riseSpeed[i] = m_s.swingRiseAccel > 0.0f ? std::min(m_s.swingRiseSpeed, m_riseSpeed[i] + m_s.swingRiseAccel * dt) : m_s.swingRiseSpeed;
        const float maxUp = limited ? std::max(m_riseSpeed[i], 0.05f) * dt : 1e9f;
        m_footOffset[i] = std::min(m_footOffset[i], before + maxUp);
        // Never into the ground: a sole lower than the floor under it comes
        // up at once (a planted foot); one still in the air may ease in.
        if (found[i] && weight > 0.0f) {
            const float least = (soleAbove[i] < 0.0f ? floorOf[i] - soleAbove[i] : std::min(want[i], floorOf[i] - soleAbove[i])) * weight;
            m_footOffset[i] = std::max(m_footOffset[i], limited ? std::min(least, before + maxUp) : least);
        }
        m_lastFoot[i] = clipFeet[i];
        m_footNormal[i] = glm::normalize(m_footNormal[i] + (wantNormal[i] - m_footNormal[i]) * k);
    }
    m_haveLastFoot = true;
    {
        float next = m_pelvisOffset + (wantPelvis - m_pelvisOffset) * k;
        if (dt > 0.0f && m_s.pelvisRiseAccel > 0.0f && next > m_pelvisOffset)
            next = std::min(next, m_pelvisOffset + (m_pelvisSpeed + m_s.pelvisRiseAccel * dt) * dt);
        // Bug 218-34 (Kees: "the hips drop at once" stepping off a kerb): down no faster than pelvisDropSpeed.
        if (dt > 0.0f && m_s.pelvisDropSpeed > 0.0f) next = std::max(next, m_pelvisOffset - m_s.pelvisDropSpeed * dt);
        m_pelvisSpeed = dt > 0.0f ? (next - m_pelvisOffset) / dt : 0.0f;
        m_pelvisOffset = next;
    }
    const bool level = m_footNormal[0].y > 0.99999f && m_footNormal[1].y > 0.99999f;
    if (level && std::abs(m_pelvisOffset) < 1e-5f && std::abs(m_footOffset[0]) < 1e-5f && std::abs(m_footOffset[1]) < 1e-5f &&
        glm::length(m_backOff[0]) < 1e-5f && glm::length(m_backOff[1]) < 1e-5f)
        return;

    // Lower the pelvis (in its parent's space), by `weight` of the offset: on stairs the stair gait puts the
    // hips (CharacterIk::stairLegs) and hands this placer 1 - its weight, which only nears 0. Applied in full,
    // the drop worked out for flat ground (the floors under the feet over a model origin between two treads)
    // left the hips 29 cm low standing on the stairs, a squat the stair raise could not undo (Kees 2026-11-29).
    const int parent = model.bones[static_cast<size_t>(m_pelvis)].parent;
    const glm::mat4 parentWorld = parent >= 0 ? world[static_cast<size_t>(parent)] : glm::mat4(1.0f);
    const glm::vec3 pelvisPos = positionOf(world[static_cast<size_t>(m_pelvis)]) + glm::vec3(0.0f, m_pelvisOffset * weight, 0.0f);
    pose[static_cast<size_t>(m_pelvis)].t = glm::vec3(glm::inverse(parentWorld) * glm::vec4(pelvisPos, 1.0f));

    // Then each leg reaches its foot's ground.
    const std::vector<glm::mat4> lowered = poseToModel(model, pose);
    for (int i = 0; i < 2; ++i) {
        const glm::vec3 hip = positionOf(lowered[static_cast<size_t>(legs[i]->upper)]);
        const glm::vec3 knee = positionOf(lowered[static_cast<size_t>(legs[i]->lower)]);
        m_backOff[i] += (backOff[i] - m_backOff[i]) * (dt > 0.0f ? 1.0f - std::exp(-30.0f * dt) : 1.0f);
        glm::vec3 target = feet[i] + glm::vec3(0.0f, m_footOffset[i], 0.0f) + m_backOff[i];
        // A foot in the air never comes closer to its hip than minReach of
        // the leg: there the knee is folded flat and its side is a guess, so
        // it flipped 50-100 degrees in a frame (task 121b: the trailing foot
        // passing under the hip as the body went down a step). Square
        // under the hip it goes down; further out, less (continuous).
        if (m_s.minReach > 0.0f && soleAbove[i] > 0.02f) {
            const glm::vec3 ankle = positionOf(lowered[static_cast<size_t>(legs[i]->end)]);
            const float rmin = m_s.minReach * (glm::length(knee - hip) + glm::length(ankle - knee));
            const float h2 = (target.x - hip.x) * (target.x - hip.x) + (target.z - hip.z) * (target.z - hip.z);
            if (h2 < rmin * rmin) {
                const float top = hip.y - std::sqrt(rmin * rmin - h2);
                if (target.y > top) {
                    target.y = top;
                    m_footOffset[i] = target.y - feet[i].y; // and it goes on from there
                }
            }
        }
        // Keep the knee bending the way the animation bends it; a
        // straight leg bends forward.
        glm::vec3 bend = knee - (hip + positionOf(lowered[static_cast<size_t>(legs[i]->end)])) * 0.5f;
        if (glm::length(bend) < 1e-3f) bend = glm::vec3(0.0f, 0.0f, 1.0f);
        solveTwoBone(model, pose, *legs[i], target, knee + glm::normalize(bend) * 0.5f);
    }

    // Finally the feet lie along the ground: the animated foot rotation
    // (from before the leg IK, which would otherwise swing it along with
    // the calf), turned in model space by the tilt from level to the slope.
    // On level ground too: a knee bent for a step would otherwise tip the
    // toes down into it.
    const std::vector<glm::mat4> solved = poseToModel(model, pose);
    for (int i = 0; i < 2; ++i) {
        const int foot = legs[i]->end, parentBone = model.bones[static_cast<size_t>(foot)].parent;
        const glm::quat tilt = rotationBetween(up, m_footNormal[i]);
        const glm::quat footModel = tilt * rotationOf(world[static_cast<size_t>(foot)]);
        const glm::quat parentModel = parentBone >= 0 ? rotationOf(solved[static_cast<size_t>(parentBone)]) : glm::quat(1, 0, 0, 0);
        pose[static_cast<size_t>(foot)].r = glm::normalize(glm::inverse(parentModel) * footModel);
    }
}


} // namespace khy
