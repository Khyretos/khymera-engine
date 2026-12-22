// Credit: see khy/StairGait.h.
#include "khy/Parse.h"
#include "khy/StairGait.h"
#include "khy/Index.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace khy {

float StairGait::downHold() const {
    static const float env = [] { const char* e = std::getenv("KHY_STAIR_DOWN_HOLD"); return e && *e ? std::max(0.0f, khy::toFloat(e)) : -1.0f; }();
    return env >= 0.0f ? env : m_s.downHold;
}

bool StairGait::turnLetGoOn() {
    static const bool on = !(std::getenv("KHY_STAIR_TURN_LETGO") && std::getenv("KHY_STAIR_TURN_LETGO")[0] == '0');
    return on;
}

namespace {
// 1/s: how fast the gait's weight goes when it lets go after a turn about mid-flight (G172 r2), as for turnedOver.
constexpr float kTurnLetGoRate = 20.0f;
// m past the centre of mass a settle step lands, on the other side of it from the standing foot (the feet then straddle it).
constexpr float kSettleUnder = 0.05f;
// m from the centre of mass past which a step in the air lands nearer once the body has stopped.
constexpr float kStopReach = 0.3f;

float smooth(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float fade(float dt, float rate) { return dt > 0.0f ? 1.0f - std::exp(-rate * dt) : 1.0f; }
// s: frames longer than this (under 40 fps) carry what is left of a landing's frame into the next step (G404 r3)
constexpr float kCarryFrameFrom = 1.0f / 40.0f;
// KHY_STAIR_CARRY=0: a step starts the frame after the last one landed, from t 0, whatever was left of the frame (before G404 r3).
bool stairCarryOn() {
    static const bool on = [] {
        const char* v = std::getenv("KHY_STAIR_CARRY");
        return !(v && v[0] == '0');
    }();
    return on;
}

float along(const glm::vec3& p, const glm::vec3& origin, const glm::vec3& dir) { return (p.x - origin.x) * dir.x + (p.z - origin.z) * dir.z; }

} // namespace

void StairGait::reset() {
    m_weight = 0.0f;
    m_active = false;
    m_lagging = false;
    m_treads.clear();
    m_lastStepper = -1;
    m_sinceLanding = 1.0f;
    m_turnLetGo = false;
    for (Foot& f : m_foot) f = Foot{};
}

float StairGait::leadFloor() const {
    const Foot& a = m_foot[0];
    const Foot& b = m_foot[1];
    // The one that landed last (a foot in the air has not: the other one stands).
    if (!a.planted) return b.floor;
    if (!b.planted) return a.floor;
    return a.landed >= b.landed ? a.floor : b.floor;
}

float StairGait::bodyFloor() const {
    // Walking up: the lead foot's floor (the body rises once that foot is down and pushes).
    // Running up (two treads a step) the body is carried up through the swing: the push off the
    // standing leg sends it up before the foot lands (it lagged 20 cm under the capsule, the hips
    // crouched 40 cm and the swing foot came up to the hip's height: the knees flipped).
    const bool running = m_speed > m_s.runBody;
    if (!m_down && !running) return leadFloor();
    // Going down the body is lowered all through the swing (the standing knee bends as the
    // other foot reaches down to its tread), not dropped when the foot lands.
    for (int i = 0; i < 2; ++i) {
        const Foot& f = m_foot[i];
        if (f.planted) continue;
        const Foot& stand = m_foot[1 - i];
        // (down: the body stays over the standing leg, its knee straight, through the first part
        // of the swing and goes down as the foot reaches the lower tread)
        const float t = glm::clamp(m_down ? (f.t - 0.35f) / 0.65f : f.t, 0.0f, 1.0f);
        const float k = t * t * (3.0f - 2.0f * t);
        const float to = m_down ? std::min(stand.floor, f.floor) : std::max(stand.floor, f.floor);
        return stand.floor + (to - stand.floor) * k;
    }
    return m_down ? std::min(m_foot[0].floor, m_foot[1].floor) : leadFloor();
}

int StairGait::swinging() const {
    for (int i = 0; i < 2; ++i)
        if (!m_foot[i].planted) return i;
    return -1;
}

// The ground along the walk, every `sample` m from lookBehind behind the origin to lookAhead in
// front, cut into treads where it jumps by more than half riserMin between two samples.
void StairGait::profile(const glm::vec3& origin, const glm::vec3& dir, const Ground& ground) {
    const int n = std::max(2, static_cast<int>((m_s.lookBehind + m_s.lookAhead) / m_s.sample) + 1);
    m_h.assign(static_cast<size_t>(n), 0.0f);
    m_hOk.assign(static_cast<size_t>(n), 0);
    // CB 2026-11-26 (the cost of a body a frame: 181 rays here, about 0.1 ms): not on the stairs, every
    // coarseEvery-th sample first. Ground under all of them, all within half riserMin of each other: no
    // riser to start the gait on (any tread is wider than coarseEvery samples), one flat tread, the
    // samples between filled in. Otherwise (or on the stairs) every sample, as before.
    m_coarse = false;
    if (!m_active && m_s.coarseEvery > 1) {
        const int step = m_s.coarseEvery;
        float lo = 1e9f, hi = -1e9f;
        bool flat = true;
        for (int k = 0; flat; k = std::min(n - 1, k + step)) {
            const glm::vec3 p = origin + dir * (-m_s.lookBehind + float(k) * m_s.sample);
            glm::vec3 hit;
            if (!ground(glm::vec3(p.x, origin.y + 1.6f, p.z), 3.2f, hit)) flat = false;
            else {
                m_h[static_cast<size_t>(k)] = hit.y;
                m_hOk[static_cast<size_t>(k)] = 1;
                lo = std::min(lo, hit.y);
                hi = std::max(hi, hit.y);
                flat = hi - lo <= 0.5f * m_s.riserMin;
            }
            if (k == n - 1) break;
        }
        if (flat) {
            for (int k = 0; k < n; ++k) {
                if (m_hOk[static_cast<size_t>(k)]) continue;
                const int k0 = (k / step) * step, k1 = std::min(n - 1, k0 + step);
                const float t = float(k - k0) / float(std::max(1, k1 - k0));
                m_h[static_cast<size_t>(k)] = m_h[static_cast<size_t>(k0)] + (m_h[static_cast<size_t>(k1)] - m_h[static_cast<size_t>(k0)]) * t;
                m_hOk[static_cast<size_t>(k)] = 1;
            }
            Tread one;
            one.s0 = -m_s.lookBehind;
            one.s1 = -m_s.lookBehind + float(n - 1) * m_s.sample + 0.5f * m_s.sample;
            one.y = m_h[static_cast<size_t>(n - 1)];
            m_treads.clear();
            m_treads.push_back(one);
            m_coarse = true;
            return;
        }
        std::fill(m_hOk.begin(), m_hOk.end(), char{ 0 });
    }
    for (int k = 0; k < n; ++k) {
        const float s = -m_s.lookBehind + float(k) * m_s.sample;
        const glm::vec3 p = origin + dir * s;
        glm::vec3 hit;
        // From well over the body (stairs going up ahead) down to well under it (going down).
        if (ground(glm::vec3(p.x, origin.y + 1.6f, p.z), 3.2f, hit)) {
            m_h[static_cast<size_t>(k)] = hit.y;
            m_hOk[static_cast<size_t>(k)] = 1;
        }
    }
    m_treads.clear();
    Tread cur;
    bool open = false;
    float sum = 0.0f;
    int count = 0;
    for (int k = 0; k < n; ++k) {
        const float s = -m_s.lookBehind + float(k) * m_s.sample;
        if (!m_hOk[static_cast<size_t>(k)]) {
            if (open) {
                cur.y = sum / float(count);
                m_treads.push_back(cur);
            }
            open = false;
            continue;
        }
        const float h = m_h[static_cast<size_t>(k)];
        const bool edge = open && std::abs(h - m_h[static_cast<size_t>(k - 1)]) > 0.5f * m_s.riserMin;
        if (edge) {
            // The edge lies between the two samples.
            cur.s1 = s - 0.5f * m_s.sample;
            cur.y = sum / float(count);
            m_treads.push_back(cur);
            open = false;
        }
        if (!open) {
            cur = Tread{};
            cur.s0 = k == 0 || !m_hOk[static_cast<size_t>(k - 1)] ? s : s - 0.5f * m_s.sample;
            open = true;
        }
        cur.s1 = s + 0.5f * m_s.sample;
        // A tread's height: the last sample's (a slope goes on rising along a long "tread").
        sum = h;
        count = 1;
    }
    if (open) {
        cur.y = sum / float(count);
        m_treads.push_back(cur);
    }
}

int StairGait::treadAt(float s) const {
    for (size_t i = 0; i < m_treads.size(); ++i)
        if (s < m_treads[i].s1) return static_cast<int>(i);
    return m_treads.empty() ? -1 : static_cast<int>(m_treads.size()) - 1;
}

// The highest ground under the sole (heel to toe) of an ankle at `ankle`: the toe probe.
float StairGait::floorUnder(const glm::vec3& ankle, const glm::vec3& dir, const Ground& ground, bool* ok, float heelShare) const {
    float best = -1e9f;
    bool any = false;
    // (the heel sample 0.3 of the way in from the heel's end: a heel hanging 1-2 cm over the riser's edge behind it was lifted 13 cm
    // by the sample, then set down in one frame, 460 m/s^2 in the calf going down; stairs-2 f244-250)
    // (and the toe sample 2.5 cm in from the tip: a toe 2 cm past the planned tread's end, the sampled edge being off by a ray's width,
    // lifted the landing foot 17 cm over the tread until the landing, then dropped it in one frame; stairs-1 f162, 550 m/s^2)
    const float toe = m_s.toeFront - 0.025f;
    const float heel = -std::clamp(heelShare, 0.0f, 1.0f) * m_s.heelBack;
    const float at[3] = { heel, 0.5f * (toe + heel), toe };
    for (float s : at) {
        const glm::vec3 p = ankle + dir * s;
        glm::vec3 hit;
        if (ground(glm::vec3(p.x, ankle.y + 0.45f, p.z), 1.4f, hit)) {
            best = std::max(best, hit.y);
            any = true;
        }
    }
    if (ok) *ok = any;
    return best;
}

// Plans foot i's next step (onto the tread n past the other foot, or a nearer one in reach) and
// takes it if, at the swing's speed, it lands with the body half a step behind it.
bool StairGait::planStep(int i, float speed, bool force) {
    if (m_treads.empty()) return false;
    Foot& f = m_foot[i];
    const Foot& front = m_foot[1 - i];
    const glm::vec3 right(-m_dir.z, 0.0f, m_dir.x);
    const float side = i == 0 ? -1.0f : 1.0f;
    // (a front foot still in the air, running: where it lands)
    const float frontS = along(front.planted ? front.at : front.to, m_origin, m_dir);
    const float footS = along(f.at, m_origin, m_dir);
    const int frontTread = treadAt(frontS + 0.5f * (m_s.toeFront - m_s.heelBack));
    if (frontTread < 0) return false;
    const bool together = std::abs(front.floor - f.floor) < 0.5f * m_s.riserMin && treadAt(footS + 0.5f * (m_s.toeFront - m_s.heelBack)) == frontTread;
    // Treads a step: as many as the pace covers at `cadence` steps a second (one at a walk, two
    // running), never fewer than one (the legs pass each other) nor more than two.
    const int nextTread = std::min(frontTread + 1, static_cast<int>(m_treads.size()) - 1);
    const float depth = std::clamp(m_treads[static_cast<size_t>(nextTread)].s1 - m_treads[static_cast<size_t>(nextTread)].s0, 0.2f, 0.6f);
    // (and two only where two treads are no longer than maxTwoTreads: the walk_demo's 0.4 m treads two at a time at a run were
    // 0.8 m lunges, the foot landing 0.8 m ahead of the standing one, the hips down to half of standing, the stairs proof 2026-11-30)
    const int most = 2.0f * depth > m_s.maxTwoTreads ? 1 : treadsUp(std::abs(m_treads[static_cast<size_t>(nextTread)].y - m_treads[static_cast<size_t>(frontTread)].y));
    // (past it: a jump or a vault, not a step). Down, by the flight's tread depth, not the next tread's: the last step lands on
    // the floor at the foot, whose depth (clamped 0.6) let a body held to it (downHold) speed up to 1.5 m/s on a 1.0 m/s flight
    // (BUILD gate b30fd5278, G405 test: fastestHeld 1.5).
    if (m_down) m_speedLimit = m_flightDepth * m_s.maxCadenceDown;
    else {
        const float full = most == 1 ? depth * m_s.maxCadenceSingle : 2.0f * depth * m_s.maxCadence;
        m_speedLimit = std::max(full * m_s.upPaceShare, std::min(full, m_s.upPaceFloor));
    }
    // Up, the step is timed for the pace the body will keep on the flight, not the run it comes in with: the controller holds
    // the body to speedLimit (2026-11-29, a sprint onto the starter's stairs: the first foot landed timed for 3.9 m/s, the body
    // then slowed to the flight's 1.3 and sat back 45 cm behind that foot, hips low, a squat on the first tread).
    if (!m_down || downHold() > 0.0f) speed = std::min(speed, m_speedLimit); // (down: held to it, Settings::downHold)
    int n = std::clamp(static_cast<int>(std::lround(speed / (m_s.cadence * depth))), 1, most);
    // The first step off a floor goes onto the first tread (the floor is not a tread to count from).
    if (m_treads[static_cast<size_t>(frontTread)].s1 - m_treads[static_cast<size_t>(frontTread)].s0 > 0.9f) n = 1;
    // Down the stairs a tread a step, running too (two down at once is a jump, not a step).
    // (a tread a step down at any pace: two at once measured 0.34 m drops past the hip's range, 121 hard frames at 1.9 m/s)
    // G346/G405 (BUILD 322e12fe7 base_steps, and already in trace 8352c710c f558-590): going down, a body ahead of its
    // standing foot was given the catch-up below, two treads at once: the leading foot went from the third tread to the
    // floor while the trailing one stood on the second, the pelvis came down to 0.30-0.35 m over that ankle and the
    // trailing leg folded flat along the tread, a near-kneel for ~20 frames. Down is never caught up so: one tread a step.
    else if (m_down) n = 1;
    // A body that has got ahead of its feet (the standing foot behind it) catches up a tread (up only).
    else if (frontS < -0.2f) n = std::min(n + 1, std::max(most, 1)); // (never past what a step may rise)
    if (speed < m_s.stepToSpeed) n = together ? 1 : 0; // step-to: one up, the other beside it
    if (m_settleUnder) n = 0; // settling: beside the body, on the floor it stands on
    // The hip as high over the floors as a walking body carries it (knees a little bent), between
    // the standing foot's floor and the landing's as the body goes from one to the other.
    const float walkHip = std::min(m_s.hipHeight, m_s.ankleHeight + 0.92f * m_s.legLength);
    // (at most maxFlatStep: coming in at a sprint, 0.8 m steps on the floor before the flight sat the hips 11 cm down to reach
    // both feet, 2026-11-29)
    const float flatLen = std::min(std::max(m_s.flatStep, speed / m_s.cadence), std::max(m_s.flatStep, m_s.maxFlatStep));
    for (int k = n; k >= 0; --k) {
        int ti = std::min(frontTread + k, static_cast<int>(m_treads.size()) - 1);
        // Walking up to the stairs on a floor: the next tread further than a step and a half
        // away is not stepped to yet; one more step on the floor first (the approach).
        bool approach = false;
        if (k > 0 && ti > frontTread && m_treads[static_cast<size_t>(frontTread)].s1 - m_treads[static_cast<size_t>(frontTread)].s0 > 0.9f &&
            m_treads[static_cast<size_t>(ti)].s0 - frontS > 1.3f * flatLen) {
            ti = frontTread;
            approach = true;
        }
        const Tread& T = m_treads[static_cast<size_t>(ti)];
        float s;
        if (T.s1 - T.s0 > 0.9f) {
            // Ground with no riser in it (the floor at either end): a flat step's length on.
            // (as long as the pace asks for at `cadence`: a run's steps are longer)
            // (and ahead of the body: a step lands in front of where the body will be, so feet
            // that fell behind catch up)
            s = k == 0 ? (m_settleUnder ? m_settleAt : frontS) : std::max(frontS + flatLen, 1.05f * flatLen);
            s = std::max(s, T.s0 + m_s.heelBack + m_s.margin);
            if (k > 0 && s > T.s1 - m_s.toeFront - m_s.margin && ti > frontTread) s = T.s0 + m_s.heelBack + m_s.margin;
            // The approach: the step evened out so the one after it reaches the first tread (two
            // steps over what is left), and never with the toes over the first riser.
            if (approach) {
                const Tread& next = m_treads[khy::toIndex(frontTread + 1)];
                const float first = next.s0 + m_s.heelBack + m_s.margin;
                const float steps = std::max(1.0f, std::round((first - frontS) / flatLen));
                s = frontS + (first - frontS) / steps;
                s = std::max(s, 0.85f * flatLen); // still ahead of the body (feet that fell behind catch up)
                s = std::min(s, T.s1 - m_s.toeFront - m_s.margin);
            }
        } else {
            const float lo = T.s0 + m_s.heelBack + m_s.margin, hi = T.s1 - m_s.toeFront - m_s.margin;
            // A tread too short for the whole foot: the heel hangs over the back edge before the toe goes into the next riser (the
            // foot centred on it had its tip exactly on the edge: a ray's width past it, the tip was 15 cm into the riser, task 46);
            // never with the ankle itself off the tread.
            s = lo <= hi ? 0.5f * (lo + hi) : std::max(hi, T.s0 + m_s.margin);
        }
        if (k > 0 && s < footS + 0.05f) continue; // never a step backwards
        const float b = std::max(0.0f, s - frontS); // what the body covers over this step
        // (and a foot never flies faster than maxFootSpeed: one left far behind takes longer)
        const float travel = std::abs(s - footS);
        // A body ahead of its feet (the standing foot behind it): a quicker swing, to catch up.
        const float share = (frontS < -0.2f ? 0.6f : 1.0f) * (speed > m_s.runBody ? 0.75f : 1.0f) * m_s.swingShare;
        float D = std::clamp(std::max(share * std::max(b, 0.2f) / std::max(speed, 0.2f), travel / m_s.maxFootSpeed), m_s.minSwing, m_s.maxSwing);
        // Taken over in the air (the stair gait starting while the clip has this foot up): the
        // rest of a swing, as long as its way there takes at twice the body's speed.
        if (force && f.at.y - f.floor - m_s.ankleHeight > 0.03f) D = std::clamp(travel / (2.0f * std::max(speed, 0.5f)), m_s.minSwing, m_s.maxSwing);
        // When: it lands with the body half the step behind it (the body is at s = 0 now).
        // (running up two treads a step: earlier, the body still 0.7 of the step behind as it lands;
        // at half a step the foot behind was 0.6 m back and two treads down at lift-off, the hips
        // crouched 45 cm to reach it)
        // (two treads a step only: one tread a step at a run, a foot landing with the body 0.7 of it behind sat the hips down
        // 9 cm to reach it, the starter stairs 2026-11-29)
        const float behind = speed > m_s.runBody && !m_down && ti - frontTread >= 2 ? 0.7f : 0.5f;
        // Due when the swing timed to the body says so, or sooner when the body's capture point has reached the standing
        // foot (the body would fall past it: the leg goes before the body, Settings::captureMargin).
        const float capture = speed * std::sqrt(std::max(0.3f, m_s.hipHeight) / 9.81f);
        if (!force && speed * D < s - behind * b - 0.02f && capture < frontS - m_s.captureMargin) return false;
        // The sole lands on the ground under it (the highest sample heel to toe), not on the
        // tread's height: a long "tread" (the floor at the foot of the stairs) may be a slope that
        // goes on rising (the dunes past walk_demo's stairs: its far end 1 m over the landing).
        // (on a slope with no edge under the foot, the ground under the middle of the sole: the
        // highest point, at the toe, left the standing sole 4 cm over the dune past the stairs)
        float landY = -1e9f;
        {
            float lowY = 1e9f, midY = -1e9f, midD = 1e9f;
            const float mid = s + 0.5f * (m_s.toeFront - m_s.heelBack);
            const int nq = static_cast<int>(m_h.size());
            for (int q = 0; q < nq; ++q) {
                if (!m_hOk[static_cast<size_t>(q)]) continue;
                const float sq = -m_s.lookBehind + float(q) * m_s.sample;
                if (sq >= s - m_s.heelBack && sq <= s + m_s.toeFront) {
                    const float hq = m_h[static_cast<size_t>(q)];
                    landY = std::max(landY, hq);
                    lowY = std::min(lowY, hq);
                    if (std::abs(sq - mid) < midD) { midD = std::abs(sq - mid); midY = hq; }
                }
            }
            if (landY < -1e8f) landY = T.y;
            else if (landY - lowY < m_s.riserMin) landY = midY;
        }
        // (lowered as far as the hips go down for a step without a deep crouch: stepCrouch)
        const float hipY = 0.5f * (front.floor + landY) + walkHip - m_s.stepCrouch;
        const glm::vec3 target = m_origin + m_dir * s + right * (side * m_s.halfWidth) + glm::vec3(0.0f, landY + m_s.ankleHeight - m_origin.y, 0.0f);
        // Within the leg's reach from where the hip will be when it lands.
        // (where the body will be, by its own pace: the player's wish leads the steps' timing, but a body setting off up the
        // stairs at 0.3 m/s with the wish at 1.6 put the first foot 68 cm ahead and two treads up, and the hips came down
        // 28 cm in two frames to reach it as it landed, the stairs proof 2026-11-30 f169. A nearer tread instead.)
        const float bodyGoes = std::min(speed, m_bodySpeed + 0.5f * m_s.startAccel * D) * D;
        const glm::vec3 hip = m_origin + m_dir * bodyGoes + right * (side * m_s.halfWidth) + glm::vec3(0.0f, hipY - m_origin.y, 0.0f);
        if (!force && glm::length(target - hip) > m_s.maxReach * m_s.legLength) {
            if (k > 0) ++m_stats.nearer;
            continue;
        }
        // The flight's peak: every edge between here and there cleared by `clearance`, heel to toe.
        float top = std::max(f.at.y, target.y);
        const float s0 = std::min(footS, s), s1 = std::max(footS, s);
        const int n0 = static_cast<int>(m_h.size());
        for (int q = 0; q < n0; ++q) {
            if (!m_hOk[static_cast<size_t>(q)]) continue;
            const float sq = -m_s.lookBehind + float(q) * m_s.sample;
            if (sq < s0 - m_s.heelBack || sq > s1 + m_s.toeFront) continue;
            top = std::max(top, m_h[static_cast<size_t>(q)] + m_s.ankleHeight + m_s.clearance);
        }
        top = std::max(top, std::max(f.at.y, target.y) + 0.03f);
        // Within the knee and the hip: the swing leg may fold only so far (its foot no nearer the
        // hip than about half the leg). A riser it cannot clear is not stepped over: a nearer tread.
        // (as the swing passes its peak the hip is still over the standing foot, at least)
        const float hipAtPeak = std::max(hipY, front.floor + walkHip - m_s.stepCrouch);
        if (hipAtPeak - top < 0.42f * m_s.legLength && k > 0) {
            ++m_stats.nearer;
            continue;
        }
        f.planted = false;
        f.probeLift = 0.0f;
        f.liftHeel = f.heel;
        f.heel = 0.0f;
        f.t = 0.0f;
        f.duration = D;
        f.planSpeed = std::max(speed, 0.3f);
        f.from = f.at;
        f.to = target;
        f.peak = top;
        f.floor = landY;
        f.overSteps = std::abs(ti - treadAt(footS + 0.5f * (m_s.toeFront - m_s.heelBack))) >= 3 || travel > 1.1f;
        m_plan = Plan{ i, ti, frontTread, n, s, frontS, footS, D, top, force };
        ++m_stats.steps;
        if (k >= 2 && ti >= frontTread + 2) ++m_stats.skipped;
        if (k == 0) ++m_stats.stepTo;
        m_lastStepper = i;
        return true;
    }
    return false;
}

void StairGait::update(const glm::vec3& body, const glm::vec3& velocity, const glm::vec3& facing, const glm::vec3 ankles[2], bool grounded,
                       const Ground& ground, float dt) {
    if (dt <= 0.0f) return;
    if (!m_s.on || !ground || !grounded) {
        // A jump, a fall or a climb: the clip's legs at once. Switched off: eased back.
        m_weight = !grounded ? 0.0f : m_weight * (1.0f - fade(dt, m_s.blendOut));
        m_fadingOut = true;
        m_lagging = false;
        if (m_weight < 1e-3f) {
            m_weight = 0.0f;
            m_active = false;
        }
        return;
    }
    // The walk's direction: where the player means to go (setIntent), else where the body goes (facing when it stands),
    // held while a foot flies. Intention leads (Kees 2026-11-29: "move the legs first and the body follows"): turning about
    // at the head of a flight, the steps go down it from the first one, not after the body has turned and set off.
    glm::vec3 v(velocity.x, 0.0f, velocity.z);
    const float vlen = glm::length(v);
    const glm::vec3 intent(m_intent.x, 0.0f, m_intent.z);
    const float ilen = glm::length(intent);
    glm::vec3 want = ilen > 0.25f ? intent / ilen : vlen > 0.25f ? v / vlen : glm::vec3(facing.x, 0.0f, facing.z);
    if (glm::length(want) < 1e-3f) want = m_dir;
    want = glm::normalize(want);
    // Turned about (the wish against the walk's way), the way flips at once even with a foot in the air (the stairs proof's
    // quick turns, 2026-11-30: a walk up turned into a walk down kept planning upward while the body went down; both feet
    // stayed planted two treads up behind it, a split with the hips 45 cm low).
    if (m_active && glm::dot(want, m_dir) < -0.3f) m_dir = want;
    else if (swinging() < 0 || !m_active) m_dir = glm::normalize(m_dir + (want - m_dir) * (m_active ? fade(dt, 10.0f) : 1.0f));
    m_origin = body;
    // The pace the steps are planned for: the body's or the player's wish, whichever is more (starting, the legs go first;
    // stopping, they still catch the body).
    m_speed += (std::max({ 0.0f, glm::dot(v, m_dir), glm::dot(intent, m_dir) }) - m_speed) * fade(dt, 8.0f);
    m_bodySpeed = std::max(0.0f, glm::dot(v, m_dir));
    profile(m_origin, m_dir, ground);

    // Stairs here: a riser near the body or between the feet.
    bool stairs = false;
    float lo = -0.6f, hi = m_s.enterWithin;
    if (m_active) {
        // Kept for a riser between the feet or ahead of them, not one both have left behind.
        const float a0 = along(m_foot[0].at, m_origin, m_dir), a1 = along(m_foot[1].at, m_origin, m_dir);
        lo = std::min(a0, a1);
        hi = std::max(hi, std::max(a0, a1) + 0.3f);
    }
    // Bug 218-34 (Kees: on a 5 cm kerb "it tries to reach out with their legs to some impossible positions"): a riser
    // alone (a kerb, a doorstep, a ledge) is no flight of stairs: the plain foot placement steps over it like the walk
    // does (FootPlacer), the hips steady. The stair gait takes over where minRisers risers follow each other, the
    // treads between them no deeper than maxTread.
    auto riser = [&](size_t t) {
        if (t == 0 || t >= m_treads.size()) return false;
        const float rise = std::abs(m_treads[t].y - m_treads[t - 1].y);
        const bool joined = m_treads[t].s0 - m_treads[t - 1].s1 < 2.0f * m_s.sample;
        return joined && rise >= m_s.riserMin && rise <= m_s.riserMax;
    };
    for (size_t t = 1; t < m_treads.size(); ++t) {
        if (!riser(t) || m_treads[t].s0 <= lo || m_treads[t].s0 >= hi) continue;
        // How many risers in a row this one is part of (back and forth over treads no deeper than maxTread).
        // Risers that go the same way only: up and straight down again over a short slab (a lip) is no flight.
        const auto upward = [&](size_t u) { return m_treads[u].y > m_treads[u - 1].y; };
        const bool up = upward(t);
        int run = 1;
        for (size_t u = t; u + 1 < m_treads.size() && riser(u + 1) && upward(u + 1) == up && m_treads[u].s1 - m_treads[u].s0 <= m_s.maxTread; ++u) ++run;
        for (size_t u = t; u >= 2 && riser(u - 1) && upward(u - 1) == up && m_treads[u - 1].s1 - m_treads[u - 1].s0 <= m_s.maxTread; --u) ++run;
        if (run >= std::max(1, m_s.minRisers)) stairs = true;
    }
    // Up or down: the first riser ahead of the body.
    size_t first = 0;
    for (size_t t = 1; t < m_treads.size(); ++t)
        if (m_treads[t].s0 > -0.2f && std::abs(m_treads[t].y - m_treads[t - 1].y) >= m_s.riserMin) {
            first = t;
            m_down = m_treads[t].y < m_treads[t - 1].y;
            // The flight's tread depth from whole treads only: the last tread the samples reach is cut off at lookAhead
            // (2026-11-29, the starter game's stairs: a 0.18 m stub read as the flight's depth set the pace limit to
            // 1.3 m/s, every walk up was taken for a jog and the gait never came on: toes 24 cm in the steps).
            const float end = -m_s.lookBehind + float(m_h.size() - 1) * m_s.sample;
            float depth = 0.0f;
            for (size_t u = t; u < std::min(t + 2, m_treads.size()); ++u) {
                if (m_treads[u].s1 >= end - 0.5f * m_s.sample) break; // runs past the samples: not its real depth
                const float d = m_treads[u].s1 - m_treads[u].s0;
                depth = depth > 0.0f ? std::min(depth, d) : d;
            }
            if (depth > 0.0f) m_flightDepth = std::clamp(depth, 0.2f, 0.6f);
            break;
        }
    // A jog (faster than the legs can follow, speedLimit): not this gait, the clip's legs carry it.
    // Down: two-tread steps measured past the hip's range (121 hard frames at 1.9 m/s) and quick one-tread steps left the feet
    // 0.5 m behind the body (walk16 PC film: the trailing foot flicked to hip height); the clip's legs with the foot floor probe
    // did better at full speed.
    // Up: only a short rise (at most maxJogRisers risers, then a floor): a run onto a two-step platform with the gait's steps went
    // down on its knees and slid (b12 PC film, walk_demo TOUR run, 2026-11-29); the 27 Nov build ran it with the clip's legs and
    // was clean. A whole flight up still steps (the clip's legs ran through the treads: toes 18-24 cm in the steps at a run, the
    // web demo, 2026-11-29), and the controller holds the pace to what its steps follow (speedLimit).
    // Decided as the flight comes, or standing at its head with both feet on the top floor (b12 PC film, walk_demo stairsdown
    // sprint: started standing at the top, the gait was already on, never handed the jog over and stepped 1.8 m/s down a
    // 1.0 m/s flight: the legs folded under), not mid-flight: a hand-over through the speed ramp measured worse than either.
    // Kept until the flight is behind.
    {
        int risers = 0;
        bool shortRise = false;
        if (first > 0 && !m_down) {
            for (size_t u = first; u < m_treads.size(); ++u) {
                if (m_treads[u].y - m_treads[u - 1].y >= m_s.riserMin) ++risers;
                else if (std::abs(m_treads[u].y - m_treads[u - 1].y) >= m_s.riserMin) break; // down again
                // Only a real floor ends a rise, not where the samples stop: seen from 2 m off its foot, a long flight looked like one riser and a
                // floor (the samples end) and was run on the clip's legs, 6-7 treads skipped a stride and toes 11-19 cm in the steps (Kees
                // 2026-12-01, the run-up film: "I would expect him to skip 2 to 3, not 6"; clean feet over full speed).
                // (A floor cut off by the samples' end still counts when as much of it as jogTopFloor is seen.)
                const bool top = m_treads[u].s1 - m_treads[u].s0 >= m_s.jogTopFloor;
                if (top && (u + 1 >= m_treads.size() || m_treads[u + 1].y - m_treads[u].y < m_s.riserMin)) {
                    shortRise = risers <= m_s.maxJogRisers;
                    break;
                }
                if (risers > m_s.maxJogRisers) break;
            }
        }
        const float limit = m_down ? m_flightDepth * m_s.maxCadenceDown : 2.0f * m_flightDepth * m_s.maxCadence;
        const bool standingTop = m_active && first > 0 &&
                                 std::abs(m_foot[0].floor - m_treads[first - 1].y) < 0.5f * m_s.riserMin &&
                                 std::abs(m_foot[1].floor - m_treads[first - 1].y) < 0.5f * m_s.riserMin;
        // A jog is kept to the end of its flight, not past a turn about on it (the stairs proof's quick turns, 2026-11-30: a
        // run down turned into a walk up the same flight kept the clip's legs; feet went 14-20 cm into the risers).
        // Turned about on the flight, jog or not, the choice is made again from the new way's pace (a quick turn into a run
        // down is a jog again; the gait's steps at that pace squatted).
        const bool turned = glm::dot(m_dir, m_jogDir) < 0.0f;
        if (m_jog && turned) m_jog = false;
        m_sinceTurn = turned ? 0.0f : m_sinceTurn + dt;
        if (!stairs || (!m_down && !shortRise && !m_jog)) m_jog = false;
        else if (!m_jog && (!m_active || standingTop || m_sinceTurn < 0.6f)) {
            // Just turned (0.6 s), the body is still slow and the gait holds it to its steps' pace: the player's wish decides.
            const float pace = m_sinceTurn < 0.6f ? std::max(m_speed, ilen) : m_speed;
            m_jog = limit > 0.0f && pace > limit * 1.05f;
            // Down, a pace the controller is to hold back to the gait's (Settings::downHold) is stepped, not jogged.
            if (m_down && downHold() > 0.0f && pace <= downHold()) m_jog = false;
            if (m_jog) m_jogDir = m_dir;
            // G172 r2 (stairs proof c53eef97d, the quick turns from a run up into a walk down, f2620, f2789, f3205): let go here
            // mid-flight, the gait's weight eased out at blendOut, 0.95 to 0.6 over 10 frames, holding both feet where the walk up
            // had set them while the body turned about over them: toes 7-15 cm into the risers, and the feet crossed 3 cm, so the
            // proof's fall rule took the body down (46.65 s, the folded sit on the stairs). Let go after a turn about, the feet go
            // to the clip as fast as when the body turns over them (turnedOver).
            if (m_jog && m_active && m_sinceTurn < 0.6f && turnLetGoOn()) m_turnLetGo = true;
            if (m_jog) m_active = false; // (at the head of the flight: both feet go back to the clip, eased out, as if it had never come on)
        }
        if (m_jog) stairs = false;
        if (turned) m_jogDir = m_dir; // (kept between turns: the way to turn about from)
    }
    // Two floors: heights apart by more than `above`, with a step between them, not a slope. On sloped sand every long step
    // lands a few cm under the other foot, and the gait, kept "on two floors", stayed on for the whole walk away from the
    // stairs: walking off sideways from the foot of the stone stairs, its 0.8 m steps on the slope left the hips 0.44 m down
    // (0.23 of standing), the run-up proof 2026-12-01. The ground halfway between tells them apart: on a slope it is about
    // halfway up, on stairs it is one of the two floors. (A slope allowance by distance instead cost the motion suite's
    // step up from standing a both-feet-up frame: there a tread and the floor are 0.6 m apart.)
    const auto twoFloors = [&](const glm::vec3& a, float ya, const glm::vec3& b, float yb, float above) {
        const float diff = std::abs(ya - yb);
        if (diff <= above) return false;
        bool ok = false;
        const float mid = floorUnder(0.5f * (a + b) + glm::vec3(0.0f, 0.5f * diff, 0.0f), m_dir, ground, &ok);
        return !ok || std::abs(mid - 0.5f * (ya + yb)) > 0.25f * diff;
    };
    const bool feetApart = m_active && twoFloors(m_foot[0].at, m_foot[0].floor, m_foot[1].at, m_foot[1].floor, 0.5f * m_s.riserMin);
    // Kept while the feet are on two floors, or the foot in the air goes from one floor to another.
    const int air = swinging();
    bool keep = m_active && (feetApart || (air >= 0 && (twoFloors(m_foot[air].to, m_foot[air].to.y - m_s.ankleHeight, m_foot[air].from,
                                                                        m_foot[air].from.y - m_foot[air].liftHeel - m_s.ankleHeight, m_s.riserMin) ||
                                                              twoFloors(m_foot[air].to, m_foot[air].floor, m_foot[1 - air].at, m_foot[1 - air].floor, 0.5f * m_s.riserMin))));

    // Standing still for a moment with both feet on one floor: no stair gait (a lip or a flight's foot is no reason to
    // keep the hips lowered). Walking on starts it again.
    // Turning is told by the facing's turn rate (degrees a second, eased): a walk onto the stairs keeps its facing.
    {
        glm::vec3 fNow(facing.x, 0.0f, facing.z);
        if (glm::dot(fNow, fNow) > 1e-6f) {
            fNow = glm::normalize(fNow);
            const float turned = m_haveFacing ? glm::degrees(std::acos(std::clamp(glm::dot(fNow, m_lastFacing), -1.0f, 1.0f))) / dt : 0.0f;
            m_turnRate += (turned - m_turnRate) * fade(dt, 10.0f);
            m_lastFacing = fNow;
            m_haveFacing = true;
        }
    }
    // A turn on the spot counts as standing (Kees 2026-12-01, the run-up film: turning about at the foot of the flight one leg
    // went through the other). The turn's little drift (0.27 m/s) kept the gait on, and it moves no foot for a turn: both stayed
    // where they stood while the body turned over them, crossed 27 cm. Off, the plain feet step round (FootLock::turnStep).
    m_stillFor = (m_speed < 0.05f || (m_turnRate > 45.0f && vlen < m_s.stepToSpeed && m_bodySpeed < m_s.stepToSpeed)) ? m_stillFor + dt : 0.0f;
    if (m_stillFor >= 0.5f && !feetApart && !keep) stairs = false;
    // Sooner with both feet ahead of the body: stopped at the top of the everyday steps after the jog up the feet stood on the
    // landing 15-40 cm ahead and the body behind them, the centre of mass 14 cm behind the heels for a second (the run proof
    // 2026-12-01: it fell). Let go, the plain feet stand under the body. (Both ankles 5 cm ahead: at 12 cm it still stood 5-10 cm
    // behind them, 2026-12-02.)
    else if (m_stillFor >= 0.15f && !feetApart && !keep &&
             std::min(along(m_foot[0].at, m_origin, m_dir), along(m_foot[1].at, m_origin, m_dir)) > 0.05f) stairs = false;
    // At once when the body has turned over its feet so far that the right foot is no longer to its right (a turn about right
    // after arriving at the foot of the flight: no half second to wait, the legs would cross meanwhile).
    // (Also on two floors: the gait moves no foot for a turn, the plain feet step round on any ground. On the dune at the
    // stone stairs' foot the sand under the two feet was 11 cm apart and counted as two floors: the gait kept both feet.)
    bool turnedOver = false;
    // Slow, the body turned off the way the steps go (more than 45 degrees): a foot in the air was planned for the old way and
    // lands across the new one (arriving at a jog at the stone stairs' foot and turning to the flight, the right foot came down
    // 9 cm left of the left one, the balance proof 2026-12-02). Let go; the plain feet step round.
    if (m_active && !feetApart && m_bodySpeed < m_s.stepToSpeed && vlen < m_s.stepToSpeed && swinging() >= 0) {
        const glm::vec3 f(facing.x, 0.0f, facing.z);
        if (glm::dot(f, f) > 1e-6f && glm::dot(glm::normalize(f), m_dir) < 0.7f) { stairs = keep = false; turnedOver = true; }
    }
    // Below a jog, feet crossed against the body's facing are let go at once, a foot in the air or not and on one floor or
    // two (walking off from a turn back at the stone stairs' foot the gait took the feet still set for the other way, the
    // balance proof 2026-12-02 with falls on: crossed 30 cm).
    if (m_active && vlen < 1.0f && m_bodySpeed < 1.0f) {
        glm::vec3 across = m_foot[1].at - m_foot[0].at;
        across.y = 0.0f;
        if (glm::dot(across, glm::vec3(-facing.z, 0.0f, facing.x)) < 0.0f) { stairs = keep = false; turnedOver = true; }
    }
    if (m_active && vlen < m_s.stepToSpeed && swinging() < 0) {
        const glm::vec3 rightOfBody(-facing.z, 0.0f, facing.x);
        glm::vec3 across = m_foot[1].at - m_foot[0].at;
        across.y = 0.0f;
        // (from 40 degrees off the feet's line: further and the feet cross before the plain ones have stepped round)
        // (while turning on the spot; else only once crossed: a foot ahead of the other is no turn. Arriving at a jog and slowing into
        // the turn the feet land one ahead of the other: the gait let go of them, the plain feet stepped the back one across, and it
        // took them again crossed, the balance proof 2026-12-01. Held, they stand 29 cm apart.)
        const float side = glm::dot(across, rightOfBody);
        if (side < 0.05f || (m_turnRate > 45.0f && m_stillFor >= 0.25f && side < 0.77f * glm::length(across))) { stairs = keep = false; turnedOver = true; }
    }

    // It starts for a walk onto the stairs, not for a turn on the spot facing them: the plain feet stepping round move the capsule
    // about 0.5 m/s (balance proof 2026-12-01: turning back to the flight the gait came on mid-turn and held the feet, crossed 19 cm).
    if (!m_active && stairs && m_turnRate > 45.0f && m_bodySpeed < 0.6f) stairs = false;
    // Nor for a walk off sideways or back from standing: its steps go along the way to walk with the feet set across that way,
    // so the right foot went out past the left one, 40 cm, at the stone stairs' foot setting off sideways to the everyday steps
    // (the run proof 2026-12-01; the body fell). The plain feet turn the body first.
    if (!m_active && stairs && m_bodySpeed < m_s.stepToSpeed) {
        const glm::vec3 f(facing.x, 0.0f, facing.z);
        if (glm::dot(f, f) > 1e-6f && glm::dot(glm::normalize(f), m_dir) < 0.7f) stairs = false;
    }
    // Nor from crossed feet: it would hold them crossed. Slowing into a turn at the stone stairs' foot after the jog back, the gait
    // let go of the turned-over feet, then took them again still crossed, three times over (balance proof 2026-12-01). The plain feet
    // step round first.
    if (!m_active && stairs && vlen < 1.0f) {
        glm::vec3 across = ankles[1] - ankles[0];
        across.y = 0.0f;
        if (glm::dot(across, glm::vec3(-facing.z, 0.0f, facing.x)) < 0.05f) stairs = false;
    }
    // At any pace, nor from feet crossed against the way it will walk: it plants both where they are and steps along m_dir, so it
    // would hold them crossed. Setting off up the flight from standing at its foot facing away, the walk was at 0.76 m/s by the
    // gait's first frame (past every slow-start rule above): it took the right foot where it stood, left of the left one, and the
    // body turned over the held feet, crossed 4-17 cm, and fell (stairs proof n105: 11.75 s, 26.88 s and 63.12 s). The plain feet
    // step round first; the gait comes on once they stand the right way.
    if (!m_active && stairs) {
        glm::vec3 across = ankles[1] - ankles[0];
        across.y = 0.0f;
        if (glm::dot(across, glm::vec3(-m_dir.z, 0.0f, m_dir.x)) < 0.0f) stairs = false;
    }
    if (!m_active && stairs) {
        // Start from where the feet are drawn: each planted there, on the floor under it (a foot
        // the clip has in the air flies from there to its first planned step).
        m_active = true;
        m_lastStepper = -1;
        m_sinceLanding = 0.0f;
        for (int i = 0; i < 2; ++i) {
            Foot& f = m_foot[i];
            bool ok = false;
            const float fl = floorUnder(ankles[i], m_dir, ground, &ok);
            f = Foot{};
            f.at = ankles[i];
            f.floor = ok ? fl : body.y;
            f.planted = true;
            f.landed = ++m_landings;
            f.at.y = std::max(f.at.y, f.floor + m_s.ankleHeight);
        }
        // The higher one (lifted in the clip's swing) is the one in the air.
        const int airHere = m_foot[0].at.y - m_foot[0].floor > m_foot[1].at.y - m_foot[1].floor ? 0 : 1;
        if (m_foot[airHere].at.y - m_foot[airHere].floor - m_s.ankleHeight > 0.03f) {
            // In the air: it flies on from there to its first planned step (no drop to the floor
            // first, a knee pop); if no step is in reach, it is put down where it is, eased in.
            // (the body all but standing: put down where it is. Turned about at the foot of the stairs, 2026-11-30: the gait came on
            // with a foot still up from the turn and sent it 0.6 m on at a planned 0.5 m/s while the body stood, the hips 45 cm down)
            if (m_bodySpeed < 0.3f || !planStep(airHere, std::max(m_speed, 0.5f), true)) m_foot[airHere].at.y = m_foot[airHere].floor + m_s.ankleHeight;
        }
    }
    if (!m_active) {
        m_weight = std::max(0.0f, m_weight - fade(dt, m_turnLetGo ? kTurnLetGoRate : m_s.blendOut) * m_weight);
        if (m_weight < 1e-3f) m_turnLetGo = false;
        m_fadingOut = true;
        m_lagging = false;
        return;
    }
    m_turnLetGo = false;

    // The foot in the air flies on.
    m_sinceLanding += dt;
    for (int i = 0; i < 2; ++i) {
        Foot& f = m_foot[i];
        if (f.planted) continue;
        // A swing planned at the pace of a standing start (a long swing) while the body goes on faster: the feet
        // fell 0.18 m behind it (218-36 stairs-5). The swing runs faster as the pace passes the planned one.
        const float quicken = std::clamp(m_speed / f.planSpeed, 1.0f, 3.0f);
        const float raw = f.t + quicken * dt / std::max(0.05f, f.duration);
        f.t = std::min(1.0f, raw);
        // (s of this frame left after it lands: the next step has them. G404 r3, the stairs proof b302d76a4 at 15 fps: each step
        // landed part way into a frame, the next one waited for the frame after and started from t 0, 5 frames a step for a
        // 0.21 s swing; the feet fell 0.66 m behind a 1.5 m/s jog up and the hips crouched 0.45 m to reach the one behind,
        // then rose 10-17 cm a frame)
        // (only at a low frame rate, a frame over kCarryFrameFrom: at 60 fps a frame is a twentieth of a swing and the steps
        // were right as they were; carried there, MotionSuite stairs-5-up-from-standing went from 0 to 3 hard frames, gate 9)
        const bool carry = stairCarryOn() && dt > kCarryFrameFrom;
        const float over = raw > 1.0f && carry ? (raw - 1.0f) * std::max(0.05f, f.duration) / quicken : 0.0f;
        // (Its landing is chosen once, at lift-off. Choosing it again every frame until the foot was up at stepping height, from
        // where the body would be then, put it two treads ahead walking up and sat the hips down to reach it: the stairs proof
        // 2026-11-29, 927 squat frames to 877 with it, 541 without.)
        // A step over two treads or more (running): along and up together, over the steps: the sole is kept `clearance` over every edge
        // under it and, ahead of the toe, over a cone that rises kRiseAhead m per m nearer to it, so
        // the foot lifts as it comes to a riser, clear of it in time (Kees: "lift up your feet
        // enough for you to be able to reach the next step"). (The first flight rose to its peak
        // first: on a run's two-tread steps that put the foot at the hip's height while still
        // under the body, the knee folded flat and the leg turned over in one frame.)
        // (a step up to the next tread lifts first and travels after: the leg goes up before it goes along; down a flight
        // the foot goes out over the edge first, as before: travelling late, the sole came down 5.5 cm into the riser)
        const float p = (f.overSteps || m_down) ? smooth((f.t - 0.08f) / 0.84f) : smooth((f.t - 0.15f) / 0.77f);
        // The body stopped under a step still in the air, planned at the pace it came in with: it lands where the body is,
        // not a stride on. (Stopped at the top of the everyday steps after the jog up, a step planned at the eased pace
        // landed 0.66 m ahead of the body, the centre of mass behind both heels: a fall, the run proof 2026-12-02.) On a floor
        // only, and the foot's way so far kept (from moves with to, so `at` does not jump).
        // (Also while it brakes with no wish to go on, under half the pace the step was planned for: stopped on the top landing
        // after the walk up, the body was still only once the swing was past 0.8 and the step landed 25 cm ahead of the body,
        // both feet ahead, the centre of mass 7-8 cm behind the soles: it fell, the stairs proof n109 at 25.3 s at 60 fps and
        // 43.8 s at 15 fps.)
        const bool braking = ilen < 0.25f && m_bodySpeed < 0.5f * f.planSpeed;
        if (m_hasCom && (m_bodyStillFor > 0.05f || braking) && p < 0.8f) {
            const float c = along(m_com, m_origin, m_dir), sTo = along(f.to, m_origin, m_dir);
            const float sStand = along(m_foot[1 - i].at, m_origin, m_dir);
            const int tread = treadAt(sTo);
            if (std::abs(sTo - c) > kStopReach && tread >= 0 && m_treads[khy::toIndex(tread)].s1 - m_treads[khy::toIndex(tread)].s0 > 0.9f &&
                treadAt(c) == tread) {
                const float wantHere = c - std::copysign(kSettleUnder, sStand - c);
                const glm::vec3 move = m_dir * (wantHere - sTo);
                const glm::vec3 atNow = f.from + (f.to - f.from) * p;
                f.to += move;
                f.from = (atNow - f.to * p) / (1.0f - p);
            }
        }
        glm::vec3 at = f.from + (f.to - f.from) * p;
        float envNeed = -1e9f; // the over-the-steps cone's height, eased in below with the toe probe's
        if (!f.overSteps) {
            // A step to the next tread: up first, then along, then down onto it (the foot lifted
            // clear of the riser in front of it before it travels toward it).
            const float up = f.from.y + (f.peak - f.from.y) * smooth(f.t / 0.32f);
            at.y = up + (f.to.y - f.peak) * (m_down ? smooth((f.t - 0.45f) / 0.55f) : smooth((f.t - 0.55f) / 0.45f));
        } else {
            at.y = f.from.y + (f.to.y - f.from.y) * p;
            constexpr float kRiseAhead = 1.4f, kConeLength = 0.35f;
            const float c = m_s.clearance * (1.0f - smooth((f.t - 0.7f) / 0.3f));
            const float sAt = along(at, m_origin, m_dir), sTo = along(f.to, m_origin, m_dir), sFrom = along(f.from, m_origin, m_dir);
            const float fwd = sTo >= sFrom ? 1.0f : -1.0f;
            const float toe = sAt + fwd * m_s.toeFront, heel = sAt - fwd * m_s.heelBack;
            float env = -1e9f;
            const int nq = static_cast<int>(m_h.size());
            for (int q = 0; q < nq; ++q) {
                if (!m_hOk[static_cast<size_t>(q)]) continue;
                const float sq = -m_s.lookBehind + float(q) * m_s.sample;
                const float rel = (sq - toe) * fwd;         // m ahead of the toe tip
                const float back = (sq - heel) * fwd;       // m ahead of the heel
                if (back < 0.0f || rel > kConeLength) continue;
                if ((sq - sTo) * fwd > m_s.toeFront) continue; // past where it lands (the toe's own bound, as the landing height has)
                const float h = m_h[static_cast<size_t>(q)] + m_s.ankleHeight + c - kRiseAhead * std::max(0.0f, rel);
                env = std::max(env, h);
            }
            // (and a little arc of its own: a foot is lifted, not slid over the tread)
            at.y += 0.5f * m_s.clearance * std::sin(3.14159265f * f.t);
            envNeed = env;
        }
        // The toe probe: the sole never into the ground under it (heel, middle and toe tip,
        // looked at a little ahead of where the foot goes), lifted over it instead.
        // (Bug 218-34, found by the motion verifier: the look ahead was a fixed 4 cm. Standing by a riser
        // at lift-off and coming down onto a tread with the next riser just past the toe, it saw the
        // tread above: the ankle went up 15 cm in one frame, then down 17 cm as it landed. Now it looks
        // as far ahead as the foot goes in the next few frames, never past where it lands, and the lift
        // is eased in and out at most kLiftSpeed.)
        glm::vec3 moving = f.to - f.from;
        moving.y = 0.0f;
        glm::vec3 step = at - f.at;
        step.y = 0.0f;
        const float soon = std::min(0.04f, glm::length(step) / dt * 0.08f); // m it goes in 80 ms
        const float left = std::max(0.0f, glm::dot(f.to - at, glm::length(moving) > 1e-3f ? glm::normalize(moving) : glm::vec3(0.0f)));
        const glm::vec3 ahead = glm::length(moving) > 1e-3f ? glm::normalize(moving) * std::min(soon, left) : glm::vec3(0.0f);
        bool ok = false, okHere = false;
        // where it is (the heel still over the higher tread, going down) and a little ahead (the toe)
        // G405 r3 (BUILD trace g405r2-trace.txt, held walk down at 1.0 m/s, frame 210): the swing came down as its heel sample
        // (30% in from the heel's end) passed the tread's edge behind it, while the heel's last 2 cm were still over that tread:
        // 3.6 cm of sole into its nosing for a frame. Going down, before the landing (t under 0.85), the heel's end itself is
        // looked at where the foot is now: the foot stays up until all of it has left the edge, then comes down eased
        // (probeLift, liftSpeed). The 30% inset stays for the landing and for a planted heel hanging over an edge behind it
        // (stairs-2 f244-250: lifted 13 cm, then set down in one frame).
        const float heelShare = (m_down && f.t < 0.85f) ? 1.0f : 0.7f;
        const float under = std::max(floorUnder(at + ahead, m_dir, ground, &ok), floorUnder(at, m_dir, ground, &okHere, heelShare));
        ok = ok || okHere;
        const float least = under + m_s.ankleHeight + (f.t < 0.85f ? 0.5f * m_s.clearance : 0.0f);
        const float wantHere = f.t < 0.999f ? std::max({ 0.0f, ok ? least - at.y : 0.0f, envNeed - at.y }) : 0.0f;
        // (m/s: about a swing's own lift speed; quicker running, the toe comes to the riser sooner)
        const float liftSpeed = std::max(2.0f, 2.0f * m_speed);
        f.probeLift += std::clamp(wantHere - f.probeLift, -liftSpeed * dt, liftSpeed * dt);
        if (wantHere > 0.0f) {
            ++m_stats.toeLifts;
            m_stats.worstToeLift = std::max(m_stats.worstToeLift, wantHere);
            f.peak = std::max(f.peak, least); // and the rest of the flight stays over it
        }
        at.y += f.probeLift;
        f.at = at;
        if (f.t >= 1.0f) {
            f.landDrop = std::clamp(at.y - f.to.y, 0.0f, 0.2f);
            f.at = f.to;
            f.heel = 0.0f;
            f.planted = true;
            f.landed = ++m_landings;
            m_sinceLanding = over;
        }
    }
    // A foot that has just landed from over the tread's edge goes down the last centimetres eased (stairs-2 f246:
    // set down 17 cm in one frame, 590 m/s^2 in the leg).
    for (int i = 0; i < 2; ++i) {
        Foot& f = m_foot[i];
        if (!f.planted || f.landDrop <= 0.0f) continue;
        f.landDrop = f.landDrop < 0.002f ? 0.0f : f.landDrop * std::exp(-dt / 0.045f);
        f.at.y = f.to.y + f.landDrop;
    }
    // The push-off: a planted foot behind the hip rolls onto its ball (the heel comes up) as far as
    // keeps its ankle within pushReach of the leg from the hip; a foot in front puts its heel down.
    {
        const float hipY = leadFloor() + m_s.hipHeight * 0.96f;
        for (int i = 0; i < 2; ++i) {
            Foot& f = m_foot[i];
            if (!f.planted) continue;
            const float s = along(f.at, m_origin, m_dir);
            float wantHere = 0.0f;
            if (s < -0.05f) {
                const float R = m_s.pushReach * m_s.legLength;
                const float h2 = s * s;
                const float y = f.floor + m_s.ankleHeight; // the ankle with the heel down
                const float lowest = h2 < R * R ? hipY - std::sqrt(R * R - h2) : hipY; // the lowest the ankle may be
                wantHere = std::clamp(lowest - y, 0.0f, m_s.heelLift);
            }
            f.heel += (wantHere - f.heel) * fade(dt, 10.0f);
            f.at.y = f.floor + m_s.ankleHeight + f.heel;
        }
    }
    // Both down: the one behind steps, when its step is due.
    // (a run's steps follow each other with no pause on both feet: down the stairs at a run the
    // feet fell behind the body a few cm a step, until a forced two-tread lunge)
    const float pause = m_speed > m_s.quickSteps ? 0.02f : 0.08f;
    // Running up two treads a step, the foot behind leaves before the front one is down (a run's
    // flight): waiting for both feet down left it 0.6 m behind and two treads under the body, the
    // hips crouched 45 cm to reach it and the knee of the swing came up to the hip.
    const int flying = swinging();
    if (flying >= 0 && m_foot[1 - flying].planted && m_speed > m_s.runBody && m_foot[flying].overSteps && m_foot[flying].t > 0.7f &&
        !m_down) {
        const int back = 1 - flying;
        if (!planStep(back, m_speed) && -along(m_foot[back].at, m_origin, m_dir) > 0.5f * m_s.legLength) planStep(back, m_speed, true);
    } else if (flying < 0 && m_sinceLanding > pause && m_speed > 0.05f && m_bodyStillFor < 0.1f) {
        // (not once the body has stopped: the eased pace takes a third of a second to fall, and stopped at the top of the
        // everyday steps the feet went on stepping 25 cm past the body, its centre of mass 8 cm behind the heels, the run
        // proof 2026-12-02. Standing, the settle below brings a foot left far behind up beside the other.)
        const float s0 = along(m_foot[0].at, m_origin, m_dir), s1 = along(m_foot[1].at, m_origin, m_dir);
        int back = s0 < s1 - 0.05f ? 0 : (s1 < s0 - 0.05f ? 1 : (m_lastStepper == 0 ? 1 : 0));
        // A body that has gone on so far that no step is in reach any more (pushed, a stall): the
        // foot behind steps anyway, the nearest tread, rather than staying behind.
        if (planStep(back, m_speed) || (-along(m_foot[back].at, m_origin, m_dir) > 0.8f * m_s.legLength && planStep(back, m_speed, true))) {
            // The step was due part way into this frame (the pause after the landing ran out then): it has flown that long
            // already, as at a high frame rate (G404 r3, above at the landing). Only then: a step that waited for something
            // else (setting off from standing, the body still) starts from t 0.
            Foot& f = m_foot[back];
            const float spare = m_sinceLanding - pause;
            if (stairCarryOn() && dt > kCarryFrameFrom && !f.planted && spare > 0.0f && spare < dt) {
                const float quicken = std::clamp(m_speed / f.planSpeed, 1.0f, 3.0f);
                f.t = std::min(0.5f, quicken * spare / std::max(0.05f, f.duration));
            }
        }
    }
    // Both feet behind the body (the front one too) by more than catchUpLag: the body is held back until a step lands
    // ahead again (decided with both feet down, kept through the swing).
    if (flying < 0) {
        const float s0 = along(m_foot[0].at, m_origin, m_dir), s1 = along(m_foot[1].at, m_origin, m_dir);
        m_lagging = -std::max(s0, s1) > m_s.catchUpLag * m_s.legLength;
    }
    // (the body standing a quarter of a second counts too, whatever the wish: turning about at the foot of the stairs the wish
    // already points up them while the body stands; a foot sent 0.56 m on held the hips 45 cm down for a second, the stairs
    // proof 2026-11-30)
    m_bodyStillFor = m_bodySpeed < 0.05f ? m_bodyStillFor + dt : 0.0f;
    if (flying < 0 && m_sinceLanding > pause && (m_speed <= 0.05f || m_bodyStillFor > 0.25f)) {
        // Standing: feet left far apart come together. (Kees 2026-11-29, the stairs proof: stopped at the foot of the
        // stairs after a run down, the foot behind stayed planted 0.9 m back, no step being due with the body still, and the
        // hips went down 45 cm to reach it: a split, then a walk up on the knees.) The foot further from the body steps
        // beside the other, as a person who stops brings the back foot up.
        // (m along the walk between the feet that a standing body closes; at 0.3 it stepped as a walk up from standing began:
        // 27 hard frames in the motion suite)
        constexpr float kSettleApart = 0.5f;
        const float s0 = along(m_foot[0].at, m_origin, m_dir), s1 = along(m_foot[1].at, m_origin, m_dir);
        // (or one foot far from the body with both on one side of it: turned about at the foot of the stairs, both feet 0.24 and
        // 0.72 m ahead of the standing body, 0.48 apart, and the hips 45 cm down to reach them)
        constexpr float kSettleFar = 0.45f;
        // (or the centre of mass not between the feet along the walk, the nearer foot more than kSettleNear past it: stopped at
        // the top of the everyday steps after the jog up, both feet 8 and 17 cm ahead of the centre of mass, which a standing
        // body's pelvis carries 6 to 10 cm behind the capsule, and it fell 3 cm off its heels, the run proof 2026-12-02. That
        // settle steps the foot furthest from it to kSettleUnder on its other side, so the feet straddle it.)
        constexpr float kSettleNear = 0.06f;
        const float c = m_hasCom ? along(m_com, m_origin, m_dir) : 0.0f;
        const float d0 = s0 - c, d1 = s1 - c;
        const bool oneSide = m_hasCom && d0 * d1 > 0.0f && std::min(std::abs(d0), std::abs(d1)) > kSettleNear;
        if (std::abs(s0 - s1) > kSettleApart || std::max(std::abs(s0), std::abs(s1)) > kSettleFar || oneSide) {
            // Both feet past the centre of mass: the one furthest from it steps to its other side, so they straddle it.
            const int stepper = oneSide ? (std::abs(d0) > std::abs(d1) ? 0 : 1) : (std::abs(s0) > std::abs(s1) ? 0 : 1);
            m_settleUnder = oneSide;
            m_settleAt = c - std::copysign(kSettleUnder, stepper == 0 ? d1 : d0);
            planStep(stepper, 0.0f, true);
            m_settleUnder = false;
        }
    }
    if (!stairs && !keep) {
        // Off the stairs, both feet on one floor: back to the walk clip's feet (eased, and done
        // within about a second: the long tail of an easing is a foot half on its own path).
        // (quickly when the body turned over its feet: the plain feet step round from there, 0.1 s)
        m_weight = std::max(0.0f, m_weight - fade(dt, turnedOver ? 20.0f : m_s.blendOut) * m_weight - 0.4f * dt);
        m_fadingOut = true;
        // (held while a foot the gait still stands on has not swung back to the clip: CharacterIk
        // hands each foot over in the air; standing still, after a moment, it lets go anyway)
        if (m_stillFor < 0.5f && !turnedOver) m_weight = std::max(m_weight, m_hold);
        if (m_weight < 1e-3f) {
            m_weight = 0.0f;
            m_active = false;
        }
    } else if (!(m_fadingOut && !stairs && vlen < m_s.stepToSpeed)) {
        m_weight += (1.0f - m_weight) * fade(dt, m_s.blendIn);
        m_fadingOut = false;
    }
    // (Standing, fading out, only "kept" by the feet on two floors: held where it is, not brought back. Turning on the dune at the
    // stairs' foot, the turn's drift and the sand's two heights took the gait from 0.15 back to 1.)
}

} // namespace khy
