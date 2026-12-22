// Credit: see khy/MotionMatching.h.
#include "khy/MotionMatching.h"

#include "khy/AnimRig.h"
#include "khy/ModelAsset.h"
#include "khy/Index.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace khy::mm {

namespace {

constexpr int kStart[] = { 0, 6, 12, 15, 21, 27 };

// Model-space bone transforms of a pose (parents come first in ModelData).
void modelSpace(const ModelData& model, const Pose& pose, std::vector<glm::mat4>& locals, std::vector<glm::mat4>& world) {
    poseToLocals(pose, locals);
    const size_t n = std::min(model.bones.size(), locals.size());
    world.resize(n);
    for (size_t b = 0; b < n; ++b) {
        const int p = model.bones[b].parent;
        world[b] = p >= 0 && size_t(p) < b ? world[size_t(p)] * locals[b] : locals[b];
    }
}

int findCanonical(const ModelData& model, const char* canonical) {
    for (size_t b = 0; b < model.bones.size(); ++b)
        if (canonicalBoneName(model.bones[b].name) == canonical) return int(b);
    return -1;
}

glm::vec3 flat(glm::vec3 v) { return glm::vec3(v.x, 0.0f, v.z); }

glm::vec3 flatDir(glm::vec3 v, glm::vec3 fallback) {
    v = flat(v);
    const float l = glm::length(v);
    return l > 1e-5f ? v / l : fallback;
}

// The character's own frame at one moment: where it stands and which way it faces (model space).
struct Frame {
    glm::vec3 origin{ 0.0f };
    glm::vec3 fwd{ 0, 0, 1 }, right{ -1, 0, 0 };
    glm::vec3 toLocal(glm::vec3 v) const { return glm::vec3(glm::dot(v, right), v.y, glm::dot(v, fwd)); }
    glm::vec2 toLocal2(glm::vec3 v) const { return glm::vec2(glm::dot(v, right), glm::dot(v, fwd)); }
};

// One clip time, measured: feet, hips and facing in model space.
struct Sample {
    glm::vec3 foot[2], hips, facing;
    glm::vec3 ball[2];    // the ball of the foot (the ankle again when the rig has none)
    glm::vec3 contact[2]; // the lower of the ankle and the ball: where the foot touches the ground
};

// Unit right vector for a forward one (the character's right, Y up).
glm::vec3 rightOf(glm::vec3 fwd) { return glm::cross(fwd, glm::vec3(0, 1, 0)); }

} // namespace

const char* groupName(Group g) {
    switch (g) {
    case Group::FootPos: return "foot positions";
    case Group::FootVel: return "foot velocities";
    case Group::HipVel: return "hip velocity";
    case Group::TrajPos: return "path ahead";
    case Group::TrajDir: return "facing ahead";
    default: return "";
    }
}

int groupStart(Group g) { return kStart[int(g)]; }
int groupSize(Group g) { return kStart[int(g) + 1] - kStart[int(g)]; }

bool Database::build(const AnimationSet& set, const ModelData& model, const DatabaseOptions& options, std::string& error) {
    *this = Database();
    m_feet = { findCanonical(model, "foot_l"), findCanonical(model, "foot_r") };
    m_hips = findCanonical(model, "pelvis");
    const std::array<int, 2> balls{ findCanonical(model, "ball_l"), findCanonical(model, "ball_r") };
    m_balls = balls;
    m_floor = { 1e9f, 1e9f };
    if (m_feet[0] < 0 || m_feet[1] < 0 || m_hips < 0) {
        error = "the model has no feet and hips to measure (foot_l, foot_r, pelvis or names that mean them)";
        return false;
    }
    m_sampleRate = std::max(1.0f, options.sampleRate);
    std::vector<int> clips = options.clips;
    if (clips.empty())
        for (size_t c = 0; c < set.clipCount(); ++c) clips.push_back(int(c));
    const glm::vec3 restForward = modelForward(model);
    // The hips' model-space turn in the rest pose: a frame's facing is how far the hips turned from it.
    std::vector<glm::mat4> locals, world;
    modelSpace(model, set.restPose(), locals, world);
    const glm::quat restHips = glm::quat_cast(world[size_t(m_hips)]);
    Pose pose;
    auto measure = [&](int clip, float t, bool loop) {
        set.sample(clip, t, loop, pose);
        modelSpace(model, pose, locals, world);
        Sample s;
        for (int f = 0; f < 2; ++f) {
            s.foot[f] = s.ball[f] = glm::vec3(world[size_t(m_feet[size_t(f)])][3]);
            if (balls[size_t(f)] >= 0) s.ball[f] = glm::vec3(world[size_t(balls[size_t(f)])][3]);
            s.contact[f] = s.ball[f].y < s.foot[f].y ? s.ball[f] : s.foot[f];
            m_floor[0] = std::min(m_floor[0], s.foot[f].y);
            m_floor[1] = std::min(m_floor[1], s.ball[f].y);
        }
        s.hips = glm::vec3(world[size_t(m_hips)][3]);
        const glm::quat turn = glm::quat_cast(world[size_t(m_hips)]) * glm::inverse(restHips);
        s.facing = flatDir(turn * restForward, restForward);
        return s;
    };
    const float h = 1.0f / m_sampleRate;
    for (size_t i = 0; i < clips.size(); ++i) {
        const int clip = clips[i];
        if (clip < 0 || size_t(clip) >= set.clipCount()) continue;
        const float duration = set.duration(clip);
        if (duration < 2.0f * h) continue;
        const bool loop = i < options.loops.size() ? bool(options.loops[i]) : set.clipName(clip).find("Loop") != std::string::npos;
        // How the clip travels: its root motion; else the hips' drift; else, played in place (most Mixamo and UAL loops),
        // the speed its planted foot slides back at. "Planted" is the lower foot while its contact point (the lower of
        // the ankle and the ball of the foot, so a sprint's toe strike counts) is within 5 cm of the lowest it gets;
        // the pace is that point's mean velocity then, reversed. Feet in the air and the heel rising don't count, so the
        // world-space foot stands still while it carries the weight (46d-c: averaging every frame gave a jog 2.7 m/s
        // and a sprint 3.9 m/s whose planted feet slid at 5.9 and 8.9).
        glm::vec3 pace(0.0f);
        const bool rooted = set.hasRootMotion() && glm::length(flat(set.rootTravel(clip, 0.0f, duration, false))) > 0.05f;
        const Sample start = measure(clip, 0.0f, false), end = measure(clip, duration, false);
        const bool drifts = !rooted && glm::length(flat(end.hips - start.hips)) > 0.2f * duration;
        if (!rooted && !drifts) {
            std::vector<Sample> frames;
            for (int tStep = 0; float(tStep) * h <= duration; ++tStep) {
                const float t = float(tStep) * h;
                frames.push_back(measure(clip, t, false));
            }
            auto lower = [](const Sample& f) { return f.contact[0].y < f.contact[1].y ? 0 : 1; };
            float lowest = 1e9f;
            for (const Sample& f : frames) lowest = std::min(lowest, f.contact[lower(f)].y);
            constexpr float kPlanted = 0.05f;
            glm::vec3 slide(0.0f);
            int steps = 0;
            for (size_t k = 1; k < frames.size(); ++k) {
                const int low = lower(frames[k]);
                if (lower(frames[k - 1]) != low || frames[k].contact[low].y > lowest + kPlanted || frames[k - 1].contact[low].y > lowest + kPlanted)
                    continue;
                // One bone across the two frames (the one touching now): stepping from the heel to the ball is not a slide.
                const bool ball = frames[k].ball[low].y < frames[k].foot[low].y;
                const glm::vec3 now = ball ? frames[k].ball[low] : frames[k].foot[low], before = ball ? frames[k - 1].ball[low] : frames[k - 1].foot[low];
                slide -= flat(now - before) / h;
                ++steps;
            }
            if (steps > 0 && glm::length(slide) / float(steps) > 0.2f) pace = slide / float(steps);
        }
        m_pace.resize(std::max(m_pace.size(), size_t(clip) + 1), glm::vec3(0.0f));
        m_pace[size_t(clip)] = pace;
        // Ground travel between two clip times, whichever way the clip travels.
        auto travelBetween = [&](float t0, float t1) -> glm::vec3 {
            if (rooted) return flat(set.rootTravel(clip, t0, t1, loop));
            if (drifts) return flat(measure(clip, t1, loop).hips - measure(clip, t0, loop).hips);
            return pace * (t1 - t0);
        };
        // A clip that ends: its last few frames are left out, so the matcher never parks on the end.
        const float last = loop ? duration - 0.5f * h : duration - 3.0f * h;
        bool any = false;
        const int first = int(m_entries.size());
        for (int fi = 0;; ++fi) {
            const float t = float(fi) * h;
            if (t > last) break;
            const float back = !loop && t + h > duration ? -h : h; // velocities: forward difference, backward at the end
            const Sample now = measure(clip, t, loop), next = measure(clip, t + back, loop);
            Frame fr;
            fr.origin = flat(now.hips);
            fr.fwd = now.facing;
            fr.right = rightOf(fr.fwd);
            std::array<float, kFeatures> raw{};
            auto put = [&](int at, glm::vec3 v) {
                raw[size_t(at)] = v.x;
                raw[khy::toIndex(at + 1)] = v.y;
                raw[khy::toIndex(at + 2)] = v.z;
            };
            const glm::vec3 travelVel = (back > 0.0f ? travelBetween(t, t + back) : -travelBetween(t + back, t)) / std::abs(back);
            for (int f = 0; f < 2; ++f) {
                put(kStart[0] + 3 * f, fr.toLocal(now.foot[f] - fr.origin));
                put(kStart[1] + 3 * f, fr.toLocal((next.foot[f] - now.foot[f]) / back + travelVel));
            }
            put(kStart[2], fr.toLocal((next.hips - now.hips) / back + travelVel));
            for (size_t k = 0; k < kTrajTimes.size(); ++k) {
                const float tk = loop ? t + kTrajTimes[k] : std::min(t + kTrajTimes[k], duration);
                const Sample ahead = measure(clip, tk, loop);
                const glm::vec3 moved = travelBetween(t, tk);
                const glm::vec2 p = fr.toLocal2(moved), d = fr.toLocal2(ahead.facing);
                raw[khy::toIndex(kStart[3] + 2 * int(k))] = p.x;
                raw[khy::toIndex(kStart[3] + 2 * int(k) + 1)] = p.y;
                raw[khy::toIndex(kStart[4] + 2 * int(k))] = d.x;
                raw[khy::toIndex(kStart[4] + 2 * int(k) + 1)] = d.y;
            }
            m_topSpeed = std::max(m_topSpeed, glm::length(glm::vec2(raw[khy::toIndex(kStart[3] + 4)], raw[khy::toIndex(kStart[3] + 5)])) / kTrajTimes[2]);
            m_raw.insert(m_raw.end(), raw.begin(), raw.end());
            m_entries.push_back(Entry{ clip, t, loop });
            any = true;
        }
        if (any) {
            m_clips.push_back(clip);
            if (m_span.size() <= size_t(clip)) m_span.resize(size_t(clip) + 1, { -1, 0 });
            m_span[size_t(clip)] = { first, int(m_entries.size()) - first };
        }
    }
    if (m_entries.empty()) {
        error = "no clip had frames to use";
        return false;
    }
    // Normalise: each number minus its mean, each group divided by its spread (the mean standard deviation of its
    // numbers), so metres and metres per second weigh alike; then times the group's weight (Holden).
    const size_t n = m_entries.size();
    for (int d = 0; d < kFeatures; ++d) {
        double sum = 0.0;
        for (size_t f = 0; f < n; ++f) sum += double(m_raw[f * kFeatures + size_t(d)]);
        m_mean[size_t(d)] = float(sum / double(n));
    }
    for (int g = 0; g < int(Group::Count); ++g) {
        double spread = 0.0;
        for (int d = kStart[g]; d < kStart[g + 1]; ++d) {
            double var = 0.0;
            for (size_t f = 0; f < n; ++f) {
                const double x = double(m_raw[f * kFeatures + size_t(d)] - m_mean[size_t(d)]);
                var += x * x;
            }
            spread += std::sqrt(var / double(n));
        }
        spread /= double(kStart[g + 1] - kStart[g]);
        // A floor, so a group that hardly varies over these clips (every clip faces ahead) doesn't turn a small
        // difference in the query into a huge cost: 5 cm, 10 cm/s, 10 cm/s, 10 cm, a tenth of a unit vector.
        static constexpr double kFloor[] = { 0.05, 0.1, 0.1, 0.1, 0.1 };
        spread = std::max(spread, kFloor[g]);
        const float scale = options.weights[size_t(g)] / float(spread);
        for (int d = kStart[g]; d < kStart[g + 1]; ++d) m_scale[size_t(d)] = scale;
    }
    m_features.resize(m_raw.size());
    for (size_t f = 0; f < n; ++f) normalise(&m_raw[f * kFeatures], &m_features[f * kFeatures]);
    for (float& f : m_floor)
        if (f > 1e8f) f = 0.0f; // nothing measured
    return true;
}

void Database::normalise(const float* raw, float* out) const {
    for (int d = 0; d < kFeatures; ++d) out[d] = (raw[d] - m_mean[size_t(d)]) * m_scale[size_t(d)];
}

int Database::frameOf(int clip, float time) const {
    if (clip < 0 || size_t(clip) >= m_span.size() || m_span[size_t(clip)][0] < 0) return -1;
    const auto [first, count] = m_span[size_t(clip)];
    const Entry& e = m_entries[size_t(first)];
    const float length = float(count) / m_sampleRate;
    if (e.loop && length > 0.0f) time = std::fmod(std::max(0.0f, time), std::max(length, 1.0f / m_sampleRate));
    const int i = int(std::lround(std::max(0.0f, time) * m_sampleRate));
    return first + std::clamp(i, 0, count - 1);
}

Match Database::cost(const float* query, int frame) const {
    Match m;
    m.frame = frame;
    const float* x = features(frame);
    for (int g = 0; g < int(Group::Count); ++g) {
        float c = 0.0f;
        for (int d = kStart[g]; d < kStart[g + 1]; ++d) {
            const float e = query[d] - x[d];
            c += e * e;
        }
        m.groupCost[size_t(g)] = c;
        m.cost += c;
    }
    return m;
}

Match Database::search(const float* query, int skipClip, float skipTime, float skipWindow, std::vector<Match>* best) const {
    Match winner;
    winner.cost = std::numeric_limits<float>::max();
    const size_t keep = best ? best->capacity() : 0;
    if (best) best->clear();
    for (size_t f = 0; f < m_entries.size(); ++f) {
        const Entry& e = m_entries[f];
        if (e.clip == skipClip && std::abs(e.time - skipTime) < skipWindow) continue;
        // Plain sum first, and stop as soon as it is worse than the best so far (most frames stop early).
        const float* x = &m_features[f * kFeatures];
        const float limit = best && best->size() >= keep && keep > 0 ? best->back().cost : winner.cost;
        float c = 0.0f;
        for (int d = 0; d < kFeatures && c < limit; ++d) {
            const float diff = query[d] - x[d];
            c += diff * diff;
        }
        if (c >= limit) continue;
        if (c < winner.cost) {
            winner.cost = c;
            winner.frame = int(f);
        }
        if (keep > 0) {
            const Match m = cost(query, int(f));
            auto at = std::upper_bound(best->begin(), best->end(), m, [](const Match& a, const Match& b) { return a.cost < b.cost; });
            best->insert(at, m);
            if (best->size() > keep) best->pop_back();
        }
    }
    if (winner.frame < 0) return Match{};
    return cost(query, winner.frame);
}

Trajectory predict(glm::vec2 velocity, glm::vec2 desiredVelocity, glm::vec2 desiredFacing, float halfLife) {
    // The velocity closes on the goal exponentially, v(t) = goal + (v0 - goal) e^(-y t), the simplest of the springs in
    // Holden's "Spring-It-On"; its integral gives the position.
    Trajectory out;
    const float y = 0.69314718f / std::max(1e-4f, halfLife); // the gap halves every halfLife seconds
    const glm::vec2 j0 = velocity - desiredVelocity;
    const glm::vec2 face = glm::length(desiredFacing) > 1e-5f ? glm::normalize(desiredFacing) : glm::vec2(0, 1);
    for (size_t k = 0; k < kTrajTimes.size(); ++k) {
        const float t = kTrajTimes[k];
        const float e = std::exp(-y * t);
        out.pos[k] = desiredVelocity * t + j0 * (1.0f - e) / y;
        // The facing turns from straight ahead (0, 1) toward the goal at the same rate.
        const float a0 = 0.0f, a1 = std::atan2(face.x, face.y);
        const float a = a1 + (a0 - a1) * e;
        out.dir[k] = glm::vec2(std::sin(a), std::cos(a));
    }
    return out;
}

void Matcher::start(const AnimationSet& set, const Database& db) {
    m_set = &set;
    m_db = &db;
    m_inertia.reset();
    m_sinceSearch = 1e9f;
    m_searches = m_jumps = 0;
    m_lastBest.clear();
    m_lastBest.reserve(5);
    if (db.ready()) {
        m_clip = db.entry(0).clip;
        m_time = db.entry(0).time;
        m_loop = db.entry(0).loop;
    }
}

void Matcher::setGoal(glm::vec2 velocity, glm::vec2 facing) {
    m_wantVelocity = velocity;
    if (glm::length(facing) > 1e-5f) m_wantFacing = glm::normalize(facing);
}

void Matcher::search() {
    const Database& db = *m_db;
    const int here = db.frameOf(m_clip, m_time);
    if (here < 0) return;
    // The query: the pose playing now (its database frame), the simulated velocity and the path the player asks for
    // (Holden: the pose part from the current frame, the rest from the controller).
    std::array<float, kFeatures> raw;
    std::copy_n(db.rawFeatures(here), kFeatures, raw.begin());
    for (size_t k = 0; k < kTrajTimes.size(); ++k) {
        raw[khy::toIndex(groupStart(Group::TrajPos) + 2 * int(k))] = m_goal.pos[k].x;
        raw[khy::toIndex(groupStart(Group::TrajPos) + 2 * int(k) + 1)] = m_goal.pos[k].y;
        raw[khy::toIndex(groupStart(Group::TrajDir) + 2 * int(k))] = m_goal.dir[k].x;
        raw[khy::toIndex(groupStart(Group::TrajDir) + 2 * int(k) + 1)] = m_goal.dir[k].y;
    }
    raw[size_t(groupStart(Group::HipVel))] = m_velocity.x;
    raw[khy::toIndex(groupStart(Group::HipVel) + 2)] = m_velocity.y;
    db.normalise(raw.data(), m_query.data());
    ++m_searches;
    const Match stay = db.cost(m_query.data(), here);
    const bool atEnd = !m_loop && m_time >= m_set->duration(m_clip) - 3.0f / 30.0f;
    const Match best = db.search(m_query.data(), m_clip, m_time, 0.2f, &m_lastBest);
    if (best.frame >= 0 && (atEnd || best.cost + jumpMargin < stay.cost)) {
        const Entry& e = db.entry(best.frame);
        m_clip = e.clip;
        m_time = e.time;
        m_loop = e.loop;
        m_inertia.transition();
        ++m_jumps;
        m_lastMatch = best;
    } else {
        m_lastMatch = stay;
        m_lastMatch.frame = -1;
    }
}

float keepFeetAboveFloor(const ModelData& model, const Database& db, Pose& pose) {
    const int hips = db.hips();
    if (!db.ready() || hips < 0 || size_t(hips) >= pose.size() || size_t(hips) >= model.bones.size()) return 0.0f;
    thread_local std::vector<glm::mat4> locals, world;
    modelSpace(model, pose, locals, world);
    float lift = 0.0f;
    const std::array<int, 2> ankles{ db.leftFoot(), db.rightFoot() }, balls{ db.leftBall(), db.rightBall() };
    for (int f = 0; f < 2; ++f) {
        if (ankles[size_t(f)] >= 0 && size_t(ankles[size_t(f)]) < world.size()) lift = std::max(lift, db.ankleFloor() - world[size_t(ankles[size_t(f)])][3].y);
        if (balls[size_t(f)] >= 0 && size_t(balls[size_t(f)]) < world.size()) lift = std::max(lift, db.ballFloor() - world[size_t(balls[size_t(f)])][3].y);
    }
    if (lift <= 1e-4f) return 0.0f;
    // Up in model space, said in the hips' parent's space (an FBX armature is often scaled and turned).
    const int parent = model.bones[size_t(hips)].parent;
    const glm::mat3 up = parent >= 0 && size_t(parent) < world.size() ? glm::inverse(glm::mat3(world[size_t(parent)])) : glm::mat3(1.0f);
    pose[size_t(hips)].t += up * glm::vec3(0.0f, lift, 0.0f);
    return lift;
}

void Matcher::update(float dt, Pose& out) {
    m_travel = glm::vec3(0.0f);
    if (!m_set || !m_db || !m_db->ready() || m_clip < 0) return;
    dt = std::max(0.0f, dt);
    // The character's own velocity follows the goal on the spring (Holden's simulated controller): the path is
    // predicted from it, and it stands in for the hip velocity in the query, so the search leans toward the clip the
    // player wants within a few tenths of a second even when no clip blends from here to there.
    m_velocity += (m_wantVelocity - m_velocity) * (1.0f - std::exp(-0.69314718f / std::max(1e-4f, halfLife) * dt));
    // No faster than any clip goes (task 46d-b): asked for 6 m/s with a sprint of 3.9, the velocity stays at 3.9, so
    // when the ask drops to a jog it falls from the sprint's speed, not from 6, and the jog wins as soon as speeding up
    // won the sprint (it took the whole 2.5 s step before).
    if (const float top = m_db->topSpeed(), now = glm::length(m_velocity); top > 0.0f && now > top) m_velocity *= top / now;
    m_goal = predict(m_velocity, m_wantVelocity, m_wantFacing, halfLife);
    m_sinceSearch += dt;
    const bool atEnd = !m_loop && m_time >= m_set->duration(m_clip) - 3.0f / 30.0f;
    if (m_sinceSearch >= searchEvery || atEnd) {
        m_sinceSearch = 0.0f;
        search();
    }
    const float before = m_time;
    m_time += dt;
    if (!m_loop) m_time = std::min(m_time, m_set->duration(m_clip));
    if (m_set->hasRootMotion()) m_travel = m_set->rootTravel(m_clip, before, m_time, m_loop);
    if (glm::length(m_travel) < 1e-6f) m_travel = m_db->pace(m_clip) * (m_time - before); // a clip played in place
    if (m_loop && m_time > 1e4f) m_time = std::fmod(m_time, m_set->duration(m_clip));
    m_set->sample(m_clip, m_time, m_loop, out);
    m_inertia.halfLife = blendHalfLife;
    m_inertia.apply(out, dt);
}

} // namespace khy::mm
