// Credit: see khy/MotionLimits.h.

// Human speed and acceleration limits on what the layers add to a clip,
// and the meters that check them (task 122b). See khy/MotionLimits.h.

#include "khy/MotionLimits.h"

#include <cstdio>

#include "khy/AnimRig.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace khy {

namespace {

// A unit quaternion as a rotation vector (axis * angle, radians), the short way round.
glm::vec3 logRot(glm::quat q) {
    if (q.w < 0.0f) q = -q;
    const glm::vec3 v(q.x, q.y, q.z);
    const float s = glm::length(v);
    if (s < 1e-7f) return v * 2.0f;
    const float angle = 2.0f * std::atan2(s, q.w);
    return v * (angle / s);
}
glm::quat expRot(const glm::vec3& r) {
    const float angle = glm::length(r);
    if (angle < 1e-7f) return glm::normalize(glm::quat(1.0f, r.x * 0.5f, r.y * 0.5f, r.z * 0.5f));
    const float h = angle * 0.5f;
    const glm::vec3 axis = r / angle;
    return glm::quat(std::cos(h), axis * std::sin(h));
}
bool starts(const std::string& s, const char* p) { return s.rfind(p, 0) == 0; }
float percentile(std::vector<float> v, float p) {
    if (v.empty()) return 0.0f;
    const size_t k = std::min(v.size() - 1, static_cast<size_t>(std::lround(p * static_cast<float>(v.size() - 1))));
    std::nth_element(v.begin(), v.begin() + static_cast<std::ptrdiff_t>(k), v.end());
    return v[k];
}

} // namespace

// ---------------------------------------------------------------- PoseRateLimiter

JointRate PoseRateLimiter::rateFor(const std::string& c, const Settings& s, bool* limited) {
    bool on = true;
    JointRate r = s.arm;
    if (starts(c, "spine")) r = s.spine;
    else if (starts(c, "neck") || c == "head") r = s.neck;
    else if (starts(c, "clavicle")) r = s.shoulder;
    else if (starts(c, "upperarm") || starts(c, "lowerarm")) r = s.arm;
    else if (starts(c, "hand")) r = s.hand;
    else if (starts(c, "thumb") || starts(c, "index") || starts(c, "middle") || starts(c, "ring") || starts(c, "pinky")) r = s.finger;
    else if (starts(c, "thigh") || starts(c, "calf") || starts(c, "foot") || starts(c, "ball")) {
        r = s.leg;
        on = s.legs;
    } else on = false; // root, pelvis (the IK's: it carries the feet), twist bones, props
    if (limited) *limited = on;
    return r;
}

PoseRateLimiter::PoseRateLimiter(const ModelData& rig) { build(rig); }
PoseRateLimiter::PoseRateLimiter(const ModelData& rig, const Settings& settings) : m_s(settings) { build(rig); }

void PoseRateLimiter::build(const ModelData& rig) {
    const size_t n = rig.bones.size();
    m_rate.resize(n);
    m_limited.assign(n, 0);
    m_offset.assign(n, glm::quat(1, 0, 0, 0));
    m_vel.assign(n, glm::vec3(0.0f));
    for (size_t b = 0; b < n; ++b) {
        const std::string c = canonicalBoneName(rig.bones[b].name);
        bool on = false;
        m_rate[b] = rateFor(isHumanBoneName(c) ? c : std::string(), m_s, &on);
        m_limited[b] = (on && isHumanBoneName(c)) ? 1 : 0;
    }
    m_have = false;
}

void PoseRateLimiter::apply(const Pose& clip, Pose& pose, float dt) {
    m_stats = Stats{};
    const size_t n = m_rate.size();
    if (!m_s.on || n == 0 || clip.size() != n || pose.size() != n) {
        m_have = false;
        return;
    }
    // Eased off (contacts, a superpower) or back on: the limits scale up to
    // 40x over relaxSeconds, and back down, so the switch itself never pops.
    if (dt > 0.0f) {
        m_free = std::max(0.0f, m_free - dt);
        const bool loose = !m_active || m_free > 0.0f;
        const float relax = std::max(0.02f, m_s.relaxSeconds);
        const float k = std::log(40.0f) / relax * dt;
        m_scale = loose ? std::min(40.0f, m_scale * std::exp(k)) : std::max(1.0f, m_scale * std::exp(-k));
    }
    if (!m_have || dt <= 0.0f || m_scale >= 39.9f) {
        // Nothing to compare with (or no limits now): take the pose as it is.
        for (size_t b = 0; b < n; ++b) {
            const glm::quat off = glm::normalize(glm::inverse(clip[b].r) * pose[b].r);
            if (m_have && dt > 0.0f) {
                glm::quat d = glm::inverse(m_offset[b]) * off;
                m_vel[b] = logRot(d) / dt;
            } else {
                m_vel[b] = glm::vec3(0.0f);
            }
            m_offset[b] = off;
        }
        m_have = true;
        return;
    }
    // Rates are capped per frame, so a long frame (a hitch) does not
    // add up to a jump: at most what 1/30 s allows.
    const float h = std::min(dt, 1.0f / 30.0f);
    for (size_t b = 0; b < n; ++b) {
        const glm::quat want = glm::normalize(glm::inverse(clip[b].r) * pose[b].r);
        if (!m_limited[b]) {
            m_offset[b] = want;
            m_vel[b] = glm::vec3(0.0f);
            continue;
        }
        const float vmax = m_rate[b].speed * m_scale, amax = m_rate[b].accel * m_scale;
        glm::quat prev = m_offset[b];
        if (glm::dot(prev, want) < 0.0f) prev = -prev;
        const glm::vec3 gap = logRot(glm::inverse(prev) * want); // still to turn (rad, offset frame)
        const float dist = glm::length(gap);
        // The speed wanted: all the way this frame, but never faster than
        // the limit, nor faster than it can brake from before it gets there.
        if (dist < 1e-6f) {
            // There (braked on the way in): at rest on the goal.
            m_offset[b] = want;
            m_vel[b] = glm::vec3(0.0f);
            continue;
        }
        // The fastest speed from which it can still stop on the goal in
        // whole frames of braking: v with v*h + v*h - a*h^2 + ... = dist,
        // i.e. v = a*h*(sqrt(1/4 + 2*dist/(a*h^2)) - 1/2) (the discrete
        // form of sqrt(2*a*d), which overshoots by a frame's worth).
        const float ah = amax * h;
        const float brake = ah * (std::sqrt(0.25f + 2.0f * dist / (ah * h)) - 0.5f);
        const glm::vec3 vWant = gap / dist * std::min({ dist / h, vmax, brake });
        glm::vec3 dv = vWant - m_vel[b];
        const float dvLen = glm::length(dv);
        if (dvLen > amax * h) dv *= amax * h / dvLen;
        glm::vec3 v = m_vel[b] + dv;
        const float vLen = glm::length(v);
        if (vLen > vmax) v *= vmax / vLen;
        glm::vec3 step = v * h;
        // Never past the goal (along the gap).
        const float along = glm::dot(step, gap / dist);
        if (along > dist) step *= dist / along;
        const glm::quat out = glm::normalize(prev * expRot(step));
        m_vel[b] = step / h;
        m_offset[b] = out;
        const float lag = glm::degrees(glm::length(logRot(glm::inverse(out) * want)));
        if (lag > 0.05f) {
            ++m_stats.limited;
            if (lag > m_stats.worstLagDeg) {
                m_stats.worstLagDeg = lag;
                m_stats.worstBone = static_cast<int>(b);
            }
        }
        pose[b].r = glm::normalize(clip[b].r * out);
    }
}

void PoseRateLimiter::track(const Pose& clip, const Pose& pose) {
    if (!m_have || clip.size() != m_offset.size() || pose.size() != m_offset.size()) return;
    for (size_t b = 0; b < m_offset.size(); ++b) m_offset[b] = glm::normalize(glm::inverse(clip[b].r) * pose[b].r);
}

// ---------------------------------------------------------------- TwitchMeter

TwitchMeter::TwitchMeter(const ModelData& rig)
    : TwitchMeter(rig, { "hand_l", "hand_r", "lowerarm_l", "lowerarm_r", "upperarm_l", "upperarm_r", "head", "spine_03", "pelvis", "calf_l", "calf_r",
                         "foot_l", "foot_r" }) {}

TwitchMeter::TwitchMeter(const ModelData& rig, const std::vector<std::string>& joints) {
    for (const std::string& want : joints) {
        for (size_t b = 0; b < rig.bones.size(); ++b) {
            if (canonicalBoneName(rig.bones[b].name) != want) continue;
            Track t;
            t.bone = static_cast<int>(b);
            t.j.name = want;
            m_tracks.push_back(std::move(t));
            m_bones.push_back(static_cast<int>(b));
            break;
        }
    }
}

void TwitchMeter::clear() {
    for (Track& t : m_tracks) {
        const std::string name = t.j.name;
        t.speeds.clear();
        t.accels.clear();
        t.j = Joint{};
        t.j.name = name;
        t.hist.clear();
        t.histClip.clear();
        t.devHave = 0;
    }
    m_have = 0;
    m_frames = m_framesOver = 0;
}

void TwitchMeter::feed(const ModelData& rig, const Pose& clip, const Pose& pose, float dt, const glm::mat4& toWorld) {
    if (m_tracks.empty() || clip.size() != rig.bones.size() || pose.size() != rig.bones.size() || dt <= 0.0f) return;
    const std::vector<glm::mat4> a = poseToModel(rig, clip), b = poseToModel(rig, pose);
    ++m_frames;
    bool over = false;
    m_lastOver.clear();
    if (m_limits.smoothed) {
        // A joint's own path: the drawn position minus the mean of the frames around it. A smooth motion (a walk,
        // a swing, a step up) leaves almost nothing; a pop leaves most of its size. Its speed and acceleration
        // (of that deviation) are the twitch.
        const size_t n = static_cast<size_t>(2 * std::max(1, m_limits.window) + 1);
        for (Track& t : m_tracks) {
            const glm::vec3 f(toWorld * b[static_cast<size_t>(t.bone)][3]);
            t.hist.push_back(f);
            if (t.hist.size() > n) t.hist.erase(t.hist.begin());
            glm::vec3 cd(0.0f);
            if (m_limits.minusClip) {
                t.histClip.push_back(glm::vec3(toWorld * a[static_cast<size_t>(t.bone)][3]));
                if (t.histClip.size() > n) t.histClip.erase(t.histClip.begin());
            }
            if (t.hist.size() < n) continue;
            glm::vec3 mean(0.0f);
            for (const glm::vec3& h : t.hist) mean += h;
            mean /= static_cast<float>(n);
            glm::vec3 d = t.hist[n / 2] - mean;
            if (m_limits.minusClip && t.histClip.size() == n) {
                glm::vec3 cm(0.0f);
                for (const glm::vec3& h : t.histClip) cm += h;
                cm /= static_cast<float>(n);
                cd = t.histClip[n / 2] - cm;
            }
            // (minusClip: the clip's deviation is measured the same way and only what the drawn joint has MORE of counts:
            // subtracting the vectors would count a clip pop the layers smoothed away as a twitch of the drawn joint.)
            float frameSpeed = 0.0f, frameAccel = 0.0f;
            if (t.devHave >= 1) {
                frameSpeed = std::max(0.0f, glm::length(d - t.dev1) - (m_limits.minusClip ? glm::length(cd - t.cdev1) : 0.0f)) / dt;
                t.speeds.push_back(frameSpeed);
                t.j.worstSpeed = std::max(t.j.worstSpeed, frameSpeed);
                if (frameSpeed > m_limits.speed) {
                    ++t.j.overSpeed;
                    over = true;
                }
            }
            if (t.devHave >= 2) {
                frameAccel = std::max(0.0f, glm::length(d - 2.0f * t.dev1 + t.dev2) - (m_limits.minusClip ? glm::length(cd - 2.0f * t.cdev1 + t.cdev2) : 0.0f)) / (dt * dt);
                t.accels.push_back(frameAccel);
                if (frameAccel > t.j.worstAccel) {
                    t.j.worstAccel = frameAccel;
                    t.j.worstFrame = m_frames;
                    t.j.worstContext = m_context;
                }
                if (frameAccel > m_limits.accel) {
                    ++t.j.overAccel;
                    over = true;
                }
            }
            if (frameSpeed > m_limits.speed || frameAccel > m_limits.accel) {
                char buf[96];
                std::snprintf(buf, sizeof(buf), "%s%s %.1f m/s %.0f m/s^2", m_lastOver.empty() ? "" : ", ", t.j.name.c_str(), double(frameSpeed), double(frameAccel));
                m_lastOver += buf;
            }
            t.dev2 = t.dev1;
            t.dev1 = d;
            t.cdev2 = t.cdev1;
            t.cdev1 = cd;
            t.devHave = std::min(2, t.devHave + 1);
        }
        if (over) ++m_framesOver;
        m_lastDt = dt;
        return;
    }
    for (Track& t : m_tracks) {
        float frameSpeed = 0.0f, frameAccel = 0.0f;
        const size_t i = static_cast<size_t>(t.bone);
        // The drawn joint and the clip's, each with its own speed and
        // acceleration: what counts is how much faster or sharper the drawn
        // one moves than the clip's. Not the speed of (drawn - clip): a foot
        // the lock holds still while the clip's foot comes down would count
        // the clip's own foot strike as a twitch.
        const glm::vec3 f(toWorld * b[i][3]), c(toWorld * a[i][3]);
        if (m_have >= 1) {
            const float speed = std::max(0.0f, glm::length(f - t.last) - glm::length(c - t.lastClip)) / dt;
            frameSpeed = speed;
            t.speeds.push_back(speed);
            t.j.worstSpeed = std::max(t.j.worstSpeed, speed);
            if (speed > m_limits.speed) {
                ++t.j.overSpeed;
                over = true;
            }
        }
        if (m_have >= 2) {
            // Central difference over the two frames' times.
            const float dt0 = std::max(1e-4f, m_lastDt), h = 0.5f * (dt + dt0);
            const glm::vec3 af = ((f - t.last) / dt - (t.last - t.last2) / dt0) / h;
            const glm::vec3 ac = ((c - t.lastClip) / dt - (t.lastClip - t.last2Clip) / dt0) / h;
            const float accel = std::max(0.0f, glm::length(af) - glm::length(ac));
            frameAccel = accel;
            t.accels.push_back(accel);
            if (accel > t.j.worstAccel) {
                t.j.worstAccel = accel;
                t.j.worstFrame = m_frames;
                t.j.worstContext = m_context;
            }
            if (accel > m_limits.accel) {
                ++t.j.overAccel;
                over = true;
            }
        }
        if (frameSpeed > m_limits.speed || frameAccel > m_limits.accel) {
            char buf[96];
            std::snprintf(buf, sizeof(buf), "%s%s %.1f m/s %.0f m/s^2", m_lastOver.empty() ? "" : ", ", t.j.name.c_str(), double(frameSpeed), double(frameAccel));
            m_lastOver += buf;
        }
        t.last2 = t.last;
        t.last = f;
        t.last2Clip = t.lastClip;
        t.lastClip = c;
    }
    if (over) ++m_framesOver;
    m_lastDt = dt;
    m_have = std::min(2, m_have + 1);
}

std::vector<TwitchMeter::Joint> TwitchMeter::report() const {
    std::vector<Joint> out;
    out.reserve(m_tracks.size());
    for (const Track& t : m_tracks) {
        Joint j = t.j;
        j.p99Speed = percentile(t.speeds, 0.99f);
        j.p99Accel = percentile(t.accels, 0.99f);
        out.push_back(std::move(j));
    }
    const Limits l = m_limits;
    std::sort(out.begin(), out.end(), [l](const Joint& x, const Joint& y) {
        return std::max(x.worstAccel / l.accel, x.worstSpeed / l.speed) > std::max(y.worstAccel / l.accel, y.worstSpeed / l.speed);
    });
    return out;
}

float TwitchMeter::worstSpeed() const {
    float w = 0.0f;
    for (const Track& t : m_tracks) w = std::max(w, t.j.worstSpeed);
    return w;
}
float TwitchMeter::worstAccel() const {
    float w = 0.0f;
    for (const Track& t : m_tracks) w = std::max(w, t.j.worstAccel);
    return w;
}

// ---------------------------------------------------------------- StanceSlideMeter

void StanceSlideMeter::feed(const glm::vec3 foot[2], const bool down[2], float dt) {
    // Single support: exactly one foot down.
    const int stand = down[0] != down[1] ? (down[0] ? 0 : 1) : -1;
    auto end = [this] {
        if (m_phase >= 0 && m_time > 0.08) { // a phase shorter than 5 frames is a flicker, not a step
            m_cm.push_back(m_path * 100.0);
            m_speed.push_back(m_path * 100.0 / m_time);
        }
        m_phase = -1;
    };
    if (stand != m_phase) {
        end();
        if (stand >= 0) {
            m_phase = stand;
            m_from = m_last = foot[stand];
            m_path = m_time = 0.0;
        }
        return;
    }
    if (m_phase < 0) return;
    // Over the ground only: a heel rising is not a slide.
    glm::vec3 d = foot[m_phase] - m_last;
    d.y = 0.0f;
    m_path += glm::length(d);
    m_time += dt;
    m_last = foot[m_phase];
}

StanceSlideMeter::Result StanceSlideMeter::result() const {
    Result r;
    r.phases = static_cast<int>(m_cm.size());
    if (m_cm.empty()) return r;
    double sum = 0.0, speed = 0.0;
    for (size_t i = 0; i < m_cm.size(); ++i) {
        sum += m_cm[i];
        speed += m_speed[i];
        r.worstCm = std::max(r.worstCm, m_cm[i]);
    }
    r.meanCm = sum / double(m_cm.size());
    r.meanSpeedCmS = speed / double(m_cm.size());
    std::vector<float> v;
    v.reserve(m_cm.size());
    for (double c : m_cm) v.push_back(static_cast<float>(c));
    r.p95Cm = double(percentile(v, 0.95f));
    return r;
}

// ---------------------------------------------------------------- clipStrideSpeed

float clipStrideSpeed(const ModelData& rig, const AnimationSet& set, int clip) {
    if (clip < 0 || rig.bones.empty()) return 0.0f;
    const float length = set.duration(clip);
    if (!(length > 0.1f)) return 0.0f;
    auto find = [&rig](const char* name) {
        for (size_t b = 0; b < rig.bones.size(); ++b)
            if (canonicalBoneName(rig.bones[b].name) == name) return static_cast<int>(b);
        return -1;
    };
    int feet[2] = { find("ball_l"), find("ball_r") };
    if (feet[0] < 0) feet[0] = find("foot_l");
    if (feet[1] < 0) feet[1] = find("foot_r");
    if (feet[0] < 0 || feet[1] < 0) return 0.0f;
    const glm::vec3 fwd = modelForward(rig);
    const int samples = std::max(8, static_cast<int>(length * 120.0f));
    const float h = length / static_cast<float>(samples);
    std::vector<glm::vec3> path[2];
    Pose pose;
    for (int k = 0; k <= samples; ++k) {
        set.sample(clip, static_cast<float>(k) * h, true, pose);
        const std::vector<glm::mat4> m = poseToModel(rig, pose);
        for (int i = 0; i < 2; ++i) path[i].push_back(glm::vec3(m[static_cast<size_t>(feet[i])][3]));
    }
    static const bool contactOnly = [] {
        const char* v = std::getenv("KHY_STRIDE_CONTACT");
        return !(v && v[0] == '0');
    }();
    constexpr float kStanceVerticalSpeed = 0.25f; // m/s: a foot moving up or down faster than this is not standing
    std::vector<float> speeds, all;
    for (int i = 0; i < 2; ++i) {
        float low = 1e9f;
        for (const glm::vec3& p : path[i]) low = std::min(low, p.y);
        for (size_t k = 1; k < path[i].size(); ++k) {
            if (path[i][k].y > low + 0.02f || path[i][k - 1].y > low + 0.02f) continue;
            // Over the wrap a loop's foot jumps back to its start: skip it.
            const glm::vec3 d = path[i][k] - path[i][k - 1];
            if (glm::length(d) > 0.2f) continue;
            // Only the stance itself (CB 12 Dec, floaty run: UAL's jog read 5.89 m/s against a 3.6 m/s run): a run's foot
            // is within 2 cm of its lowest point only briefly, and those frames include the landing and the push-off,
            // where the foot still moves fast up or down (and fast back); the planted foot hardly moves up or down.
            // KHY_STRIDE_CONTACT=0: every low frame, as before (for the A/B).
            all.push_back(-glm::dot(d, fwd) / h);
            if (contactOnly && std::abs(d.y) / h > kStanceVerticalSpeed) continue;
            speeds.push_back(-glm::dot(d, fwd) / h);
        }
    }
    if (speeds.size() < 6) speeds = all; // (too few still frames: every low one, as before)
    if (speeds.size() < 6) return 0.0f;
    const float median = percentile(speeds, 0.5f);
    return median > 0.1f ? median : 0.0f;
}

// ---------------------------------------------------------------- RetargetPins

RetargetPins::RetargetPins(const ModelData& source, const ModelData& target, const glm::mat4& placement) : m_toTarget(glm::inverse(placement)) {
    auto chain = [](const ModelData& m, const char* a, const char* b, const char* c) {
        auto find = [&m](const char* name) {
            for (size_t i = 0; i < m.bones.size(); ++i)
                if (canonicalBoneName(m.bones[i].name) == name) return static_cast<int>(i);
            return -1;
        };
        TwoBoneChain t;
        t.upper = find(a);
        t.lower = find(b);
        t.end = find(c);
        return t;
    };
    const char* names[4][3] = { { "thigh_l", "calf_l", "foot_l" }, { "thigh_r", "calf_r", "foot_r" },
                                { "upperarm_l", "lowerarm_l", "hand_l" }, { "upperarm_r", "lowerarm_r", "hand_r" } };
    for (int i = 0; i < 4; ++i) {
        Limb l;
        l.source = chain(source, names[i][0], names[i][1], names[i][2]);
        l.target = chain(target, names[i][0], names[i][1], names[i][2]);
        l.foot = i < 2;
        if (!l.source.valid() || !l.target.valid()) continue;
        m_limb[m_count++] = l;
    }
}

void RetargetPins::apply(const ModelData& source, const std::vector<glm::mat4>& sourceLocals, const ModelData& target,
                         std::vector<glm::mat4>& targetLocals) const {
    m_lastGap = 0.0f;
    if (m_count == 0 || sourceLocals.size() != source.bones.size() || targetLocals.size() != target.bones.size() || m_s.weight <= 0.0f) return;
    auto model = [](const ModelData& m, const std::vector<glm::mat4>& locals) {
        std::vector<glm::mat4> w(locals.size());
        for (size_t b = 0; b < locals.size(); ++b) { // parents come first in the bone list
            const int p = m.bones[b].parent;
            w[b] = p >= 0 ? w[static_cast<size_t>(p)] * locals[b] : locals[b];
        }
        return w;
    };
    const std::vector<glm::mat4> src = model(source, sourceLocals);
    // The target as a Pose (TRS from each local), solved, and written back for the limbs only.
    Pose pose(targetLocals.size());
    for (size_t b = 0; b < targetLocals.size(); ++b) {
        const glm::mat4& l = targetLocals[b];
        pose[b].t = glm::vec3(l[3]);
        pose[b].s = glm::vec3(glm::length(glm::vec3(l[0])), glm::length(glm::vec3(l[1])), glm::length(glm::vec3(l[2])));
        glm::mat3 r(l);
        for (int k = 0; k < 3; ++k)
            if (pose[b].s[k] > 1e-8f) r[k] /= pose[b].s[k];
        pose[b].r = glm::normalize(glm::quat_cast(r));
    }
    std::vector<glm::mat4> world = poseToModel(target, pose);
    std::vector<int> touched;
    for (int i = 0; i < m_count; ++i) {
        const Limb& l = m_limb[i];
        if ((l.foot && !m_s.feet) || (!l.foot && !m_s.hands)) continue;
        const glm::vec3 want = glm::vec3(m_toTarget * glm::vec4(glm::vec3(src[static_cast<size_t>(l.source.end)][3]), 1.0f));
        const size_t end = static_cast<size_t>(l.target.end);
        const glm::vec3 now(world[end][3]);
        m_lastGap = std::max(m_lastGap, glm::length(want - now));
        if (glm::length(want - now) < 1e-4f) continue;
        glm::mat3 er(world[end]);
        for (int k = 0; k < 3; ++k) {
            const float len = glm::length(er[k]);
            if (len > 1e-8f) er[k] /= len;
        }
        const glm::quat endModel = glm::normalize(glm::quat_cast(er));
        const glm::vec3 hip(world[static_cast<size_t>(l.target.upper)][3]), knee(world[static_cast<size_t>(l.target.lower)][3]);
        glm::vec3 bend = knee - (hip + now) * 0.5f;
        if (glm::length(bend) < 1e-4f) bend = glm::vec3(0.0f, 0.0f, 1.0f);
        solveTwoBone(target, pose, l.target, glm::mix(now, want, std::min(1.0f, m_s.weight)), knee + glm::normalize(bend) * 0.5f, 1.0f, world);
        // The end keeps the turn the retarget gave it (a sole flat on the ground, a palm round a handle).
        const int parent = target.bones[end].parent;
        if (parent >= 0) {
            glm::mat3 pr(world[static_cast<size_t>(parent)]);
            for (int k = 0; k < 3; ++k) {
                const float len = glm::length(pr[k]);
                if (len > 1e-8f) pr[k] /= len;
            }
            pose[end].r = glm::normalize(glm::inverse(glm::normalize(glm::quat_cast(pr))) * endModel);
            updateModelBelow(target, pose, static_cast<int>(end), world);
        }
        touched.push_back(l.target.upper);
        touched.push_back(l.target.lower);
        touched.push_back(l.target.end);
    }
    for (int b : touched) {
        const BoneTRS& t = pose[static_cast<size_t>(b)];
        targetLocals[static_cast<size_t>(b)] = glm::translate(glm::mat4(1.0f), t.t) * glm::mat4_cast(t.r) * glm::scale(glm::mat4(1.0f), t.s);
    }
}

// ---------------------------------------------------------------- GaitMeter (task 122c)

GaitMeter::GaitMeter(const ModelData& rig, float idlePelvisY) : m_idle(idlePelvisY) {
    auto find = [&rig](const char* name) {
        for (size_t i = 0; i < rig.bones.size(); ++i)
            if (canonicalBoneName(rig.bones[i].name) == name) return static_cast<int>(i);
        return -1;
    };
    m_pelvis = find("pelvis");
    const char* names[2][4] = { { "thigh_l", "calf_l", "foot_l", "ball_l" }, { "thigh_r", "calf_r", "foot_r", "ball_r" } };
    const std::vector<glm::mat4> rest = computeRestPose(rig);
    for (int i = 0; i < 2; ++i) {
        m_hip[i] = find(names[i][0]);
        m_knee[i] = find(names[i][1]);
        m_ankle[i] = find(names[i][2]);
        m_ball[i] = find(names[i][3]);
        if (m_hip[i] < 0 || m_knee[i] < 0 || m_ankle[i] < 0) m_pelvis = -1;
        if (m_pelvis < 0) return;
        const float ankle = rest[static_cast<size_t>(m_ankle[i])][3].y;
        const float ball = m_ball[i] >= 0 ? rest[static_cast<size_t>(m_ball[i])][3].y : ankle;
        const float floor = std::min(0.0f, std::min(ankle, ball));
        m_ankleRest[i] = ankle - floor;
        m_ballRest[i] = ball - floor;
    }
}

void GaitMeter::feed(const ModelData& rig, const Pose& pose, const glm::mat4& toWorld, const bool planted[2], const glm::vec3& forward, bool walking,
                     const Ground& ground) {
    m_last.clear();
    if (m_pelvis < 0 || !walking || pose.size() != rig.bones.size()) return;
    const std::vector<glm::mat4> model = poseToModel(rig, pose);
    auto at = [&](int b) { return glm::vec3(toWorld * model[static_cast<size_t>(b)][3]); };
    const glm::vec3 pelvis = at(m_pelvis);
    glm::vec3 fwd(forward.x, 0.0f, forward.z);
    if (glm::length(fwd) < 1e-4f) return;
    fwd = glm::normalize(fwd);
    float lowestSole = 1e9f;
    bool any = false;
    for (int i = 0; i < 2; ++i) {
        if (!planted[i]) continue;
        const glm::vec3 ankle = at(m_ankle[i]), ball = m_ball[i] >= 0 ? at(m_ball[i]) : ankle;
        const float sole = std::min(ankle.y - m_ankleRest[i], ball.y - m_ballRest[i]);
        lowestSole = std::min(lowestSole, sole);
        any = true;
        glm::vec3 hit;
        const glm::vec3 mid = (ankle + ball) * 0.5f;
        if (ground && ground(glm::vec3(mid.x, mid.y + 0.5f, mid.z), hit)) {
            const float gap = (sole - hit.y) * 1000.0f;
            m_gaps.push_back(gap);
            const glm::vec3 ka = glm::normalize(at(m_hip[i]) - at(m_knee[i])), kb = glm::normalize(ankle - at(m_knee[i]));
            m_last.push_back({ i, gap, hit, float(glm::degrees(std::acos(glm::clamp(glm::dot(ka, kb), -1.0f, 1.0f)))) });
            m_insideWorst = std::max(m_insideWorst, double(-gap));
        }
        if (std::abs(glm::dot(ankle - pelvis, fwd)) < 0.05f) {
            const glm::vec3 a = glm::normalize(at(m_hip[i]) - at(m_knee[i])), b = glm::normalize(ankle - at(m_knee[i]));
            const double deg = glm::degrees(std::acos(glm::clamp(glm::dot(a, b), -1.0f, 1.0f)));
            m_kneeSum += deg;
            m_kneeMin = std::min(m_kneeMin, deg);
            ++m_mid;
        }
    }
    if (!any) return;
    const double low = (m_idle - (pelvis.y - lowestSole)) * 100.0;
    m_lowSum += low;
    m_lowWorst = std::max(m_lowWorst, low);
    ++m_frames;
}

GaitMeter::Result GaitMeter::result() const {
    Result r;
    r.frames = m_frames;
    r.pelvisLowCm = m_frames ? m_lowSum / double(m_frames) : 0.0;
    r.pelvisLowWorstCm = m_lowWorst;
    r.midStances = m_mid;
    r.stanceKneeDeg = m_mid ? m_kneeSum / m_mid : 0.0;
    r.stanceKneeMinDeg = m_mid ? m_kneeMin : 0.0;
    r.soleFrames = m_gaps.size();
    if (!m_gaps.empty()) {
        double sum = 0.0;
        for (float g : m_gaps) sum += g;
        r.soleGapMm = sum / double(m_gaps.size());
        r.soleGapP95Mm = percentile(m_gaps, 0.95f);
    }
    r.soleInsideWorstMm = m_insideWorst;
    return r;
}

void GaitMeter::clear() {
    m_last.clear();
    m_frames = 0;
    m_lowSum = m_lowWorst = m_kneeSum = m_insideWorst = 0.0;
    m_kneeMin = 180.0;
    m_mid = 0;
    m_gaps.clear();
}

} // namespace khy
