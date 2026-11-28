// Credit: see kke/Animator.h.
#include "kke/Animator.h"

#include "kke/AnimCompress.h"
#include "kke/AnimEdits.h"
#include "kke/AnimRig.h"

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/matrix_decompose.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace kke {

namespace {

BoneTRS decompose(const glm::mat4& m) {
    BoneTRS out;
    glm::vec3 skew;
    glm::vec4 persp;
    if (!glm::decompose(m, out.s, out.r, out.t, skew, persp)) out = BoneTRS{};
    out.r = glm::normalize(out.r);
    return out;
}

// Wraps (looping) or clamps a time into [0, duration].
float clipTime(float t, float duration, bool loop) {
    if (duration <= 0.0f) return 0.0f;
    if (loop) {
        t = std::fmod(t, duration);
        return t < 0.0f ? t + duration : t;
    }
    return std::clamp(t, 0.0f, duration);
}

} // namespace

void blendPoses(const Pose& a, const Pose& b, float w, Pose& out) {
    const size_t n = std::min(a.size(), b.size());
    out.resize(n);
    w = std::clamp(w, 0.0f, 1.0f);
    for (size_t i = 0; i < n; ++i) {
        out[i].t = glm::mix(a[i].t, b[i].t, w);
        out[i].s = glm::mix(a[i].s, b[i].s, w);
        out[i].r = glm::slerp(a[i].r, b[i].r, w); // glm::slerp takes the short way
    }
}

void poseToLocals(const Pose& pose, std::vector<glm::mat4>& locals) {
    locals.resize(pose.size());
    for (size_t i = 0; i < pose.size(); ++i)
        locals[i] = glm::translate(glm::mat4(1.0f), pose[i].t) * glm::mat4_cast(pose[i].r) * glm::scale(glm::mat4(1.0f), pose[i].s);
}

AnimationSet::AnimationSet(const ModelData& model) {
    m_rest.reserve(model.bones.size());
    for (const ModelBone& b : model.bones) m_rest.push_back(decompose(b.localRest));
    for (const ModelAnimation& a : model.animations) m_clips.push_back(makeClip(a));
}

AnimationSet::Clip AnimationSet::makeClip(const ModelAnimation& a) {
    Clip c;
    c.name = a.name;
    c.duration = a.duration;
    c.fullDuration = a.duration;
    c.sampleRate = a.sampleRate > 0.0f ? a.sampleRate : 30.0f;
    c.frames.reserve(a.frames.size());
    for (const auto& frame : a.frames) {
        Pose p(frame.size());
        for (size_t b = 0; b < frame.size(); ++b) p[b] = decompose(frame[b]);
        c.frames.push_back(std::move(p));
    }
    return c;
}

size_t AnimationSet::appendClips(const ModelData& model, size_t first) {
    size_t added = 0;
    for (size_t i = first; i < model.animations.size(); ++i) {
        Clip c = makeClip(model.animations[i]);
        if (m_rootBone >= 0) takeRootMotion(model, c);
        if (m_packOptions && !c.frames.empty()) {
            PackedClip p;
            if (packFrames(c.frames, c.name, c.fullDuration, c.sampleRate, *m_packOptions, p, nullptr)) {
                c.packed = std::make_shared<const PackedClip>(std::move(p));
                c.frames.clear();
                c.frames.shrink_to_fit();
            }
        }
        m_clips.push_back(std::move(c));
        ++added;
    }
    return added;
}

void AnimationSet::unpack(Clip& c) {
    if (!c.packed) return;
    c.frames = c.packed->unpack();
    c.packed.reset();
}

size_t AnimationSet::compress(const AnimCompressionOptions& options, AnimCompressionStats* stats) {
    m_packOptions = std::make_shared<const AnimCompressionOptions>(options); // clips appended later pack the same way
    size_t packed = 0;
    for (Clip& c : m_clips) {
        if (c.packed || c.frames.empty()) continue;
        PackedClip p;
        AnimCompressionStats s;
        if (!packFrames(c.frames, c.name, c.fullDuration, c.sampleRate, options, p, &s)) continue;
        c.packed = std::make_shared<const PackedClip>(std::move(p));
        c.frames.clear();
        c.frames.shrink_to_fit();
        if (stats) *stats += s;
        ++packed;
    }
    return packed;
}

int AnimationSet::find(const std::string& part) const {
    for (size_t i = 0; i < m_clips.size(); ++i)
        if (m_clips[i].name.find(part) != std::string::npos) return static_cast<int>(i);
    return -1;
}

void AnimationSet::sample(int clip, float time, bool loop, Pose& out) const { sample(clip, time, loop, out, Layers::All); }

void AnimationSet::sampleFrames(const Clip& c, float time, bool loop, Pose& out) {
    if (c.packed) {
        c.packed->sample(time, loop, out);
        return;
    }
    const float t = clipTime(time, c.fullDuration, loop);
    const float f = t * c.sampleRate;
    const size_t last = c.frames.size() - 1;
    size_t f0 = std::min(static_cast<size_t>(f), last);
    size_t f1 = f0 + 1;
    if (f1 > last) f1 = loop ? 0 : last;
    blendPoses(c.frames[f0], c.frames[f1], f - static_cast<float>(f0), out);
}

void AnimationSet::sample(int clip, float time, bool loop, Pose& out, Layers layers) const {
    if (clip < 0 || clip >= static_cast<int>(m_clips.size()) || (m_clips[toIndex(clip)].frames.empty() && !m_clips[toIndex(clip)].packed)) {
        out = m_rest;
        return;
    }
    const Clip& c = m_clips[toIndex(clip)];
    const ClipLayer* layer = layers == Layers::None ? nullptr : c.layer.get();
    if (layer && layer->trimmed()) {
        // The trimmed clip's own time, wrapped or held inside the trim, onto the clip as authored.
        const float at = layer->trimStart + clipTime(time, c.duration, loop);
        sampleFrames(c, at, false, out);
        layer->apply(at, out);
    } else {
        sampleFrames(c, time, loop, out);
        if (layer) layer->apply(clipTime(time, c.fullDuration, loop), out);
    }
    if (layers == Layers::All && m_limits) m_limits->apply(out);
}

void AnimationSet::setClipLayer(int clip, std::shared_ptr<const ClipLayer> layer) {
    if (clip < 0 || clip >= static_cast<int>(m_clips.size())) return;
    Clip& c = m_clips[toIndex(clip)];
    c.layer = std::move(layer);
    c.duration = c.layer && c.layer->trimmed() ? c.layer->trimEnd - c.layer->trimStart : c.fullDuration;
}

const ClipLayer* AnimationSet::clipLayer(int clip) const {
    return clip >= 0 && clip < static_cast<int>(m_clips.size()) ? m_clips[toIndex(clip)].layer.get() : nullptr;
}

void AnimationSet::extractRootMotion(const ModelData& model, int bone) {
    if (bone < 0 || bone >= static_cast<int>(model.bones.size()) || m_rootBone >= 0) return;
    m_rootBone = bone;
    for (Clip& c : m_clips) takeRootMotion(model, c);
}

void AnimationSet::takeRootMotion(const ModelData& model, Clip& c) const {
    const int bone = m_rootBone;
    // The parents' rest transform takes the bone's local travel to model space.
    glm::mat4 parent(1.0f);
    std::vector<int> chain;
    for (int p = model.bones[static_cast<size_t>(bone)].parent; p >= 0; p = model.bones[static_cast<size_t>(p)].parent) chain.push_back(p);
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) parent = parent * model.bones[static_cast<size_t>(*it)].localRest;
    const glm::mat4 toLocal = glm::inverse(parent);
    c.root.clear();
    unpack(c);
    if (c.frames.empty()) return;
    const glm::vec3 start = glm::vec3(parent * glm::vec4(c.frames[0][static_cast<size_t>(bone)].t, 1.0f));
    for (Pose& f : c.frames) {
        glm::vec3 p = glm::vec3(parent * glm::vec4(f[static_cast<size_t>(bone)].t, 1.0f));
        const glm::vec3 travel(p.x - start.x, 0.0f, p.z - start.z);
        c.root.push_back(travel);
        f[static_cast<size_t>(bone)].t = glm::vec3(toLocal * glm::vec4(p - travel, 1.0f));
    }
}

int AnimationSet::removeLift(const ModelData& model, int bone, const std::string& clipPart) {
    if (bone < 0 || bone >= static_cast<int>(model.bones.size()) || bone >= static_cast<int>(m_rest.size())) return 0;
    glm::mat4 parent(1.0f);
    std::vector<int> chain;
    for (int p = model.bones[static_cast<size_t>(bone)].parent; p >= 0; p = model.bones[static_cast<size_t>(p)].parent) chain.push_back(p);
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) parent = parent * model.bones[static_cast<size_t>(*it)].localRest;
    const glm::mat4 toLocal = glm::inverse(parent);
    int changed = 0;
    for (Clip& c : m_clips) {
        if ((c.frames.empty() && !c.packed) || c.name.find(clipPart) == std::string::npos) continue;
        unpack(c);
        const float startY = (parent * glm::vec4(c.frames[0][static_cast<size_t>(bone)].t, 1.0f)).y;
        for (Pose& f : c.frames) {
            glm::vec3 p = glm::vec3(parent * glm::vec4(f[static_cast<size_t>(bone)].t, 1.0f));
            p.y = startY;
            f[static_cast<size_t>(bone)].t = glm::vec3(toLocal * glm::vec4(p, 1.0f));
        }
        ++changed;
    }
    return changed;
}

namespace {

// Model-space matrix of `bone`'s parent in one frame (the chain posed).
glm::mat4 parentMatrix(const ModelData& model, const Pose& f, int bone) {
    std::vector<int> chain;
    for (int p = model.bones[toIndex(bone)].parent; p >= 0; p = model.bones[toIndex(p)].parent) chain.push_back(p);
    glm::mat4 m(1.0f);
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        const BoneTRS& k = f[static_cast<size_t>(*it)];
        m = m * glm::translate(glm::mat4(1.0f), k.t) * glm::mat4_cast(k.r) * glm::scale(glm::mat4(1.0f), k.s);
    }
    return m;
}

} // namespace

bool AnimationSet::moveBone(const ModelData& model, int bone, int clip,
                            const std::function<glm::vec3(const glm::vec3& at, const glm::vec3& start, float time)>& to) {
    if (bone < 0 || bone >= static_cast<int>(model.bones.size()) || bone >= static_cast<int>(m_rest.size())) return false;
    if (clip < 0 || clip >= static_cast<int>(m_clips.size())) return false;
    Clip& c = m_clips[toIndex(clip)];
    const size_t b = toIndex(bone);
    if (c.frames.empty() && !c.packed) return false;
    unpack(c);
    // Parents posed per frame: a clip whose travel is on an animated root
    // (a root-motion export) comes out right too.
    const glm::vec3 start = glm::vec3(parentMatrix(model, c.frames[0], bone) * glm::vec4(c.frames[0][b].t, 1.0f));
    const size_t frames = c.frames.size();
    for (size_t i = 0; i < frames; ++i) {
        Pose& f = c.frames[i];
        const glm::mat4 parent = parentMatrix(model, f, bone);
        const glm::vec3 at = glm::vec3(parent * glm::vec4(f[b].t, 1.0f));
        const float time = std::min(c.duration, static_cast<float>(i) / std::max(1e-3f, c.sampleRate)); // as sample() reads it
        f[b].t = glm::vec3(glm::inverse(parent) * glm::vec4(to(at, start, time), 1.0f));
    }
    return true;
}

bool AnimationSet::removeTravel(const ModelData& model, int bone, int clip) {
    return moveBone(model, bone, clip, [](const glm::vec3&, const glm::vec3& start, float) { return start; });
}

bool AnimationSet::offsetBone(const ModelData& model, int bone, int clip, const glm::vec3& delta) {
    return moveBone(model, bone, clip, [delta](const glm::vec3& at, const glm::vec3&, float) { return at + delta; });
}

std::vector<glm::vec3> AnimationSet::boneTrack(const ModelData& model, int bone, int clip, int samples) const {
    std::vector<glm::vec3> out;
    if (bone < 0 || bone >= static_cast<int>(model.bones.size()) || bone >= static_cast<int>(m_rest.size())) return out;
    if (clip < 0 || clip >= static_cast<int>(m_clips.size()) || samples < 2) return out;
    std::vector<int> chain; // bone up to the root
    for (int b = bone; b >= 0; b = model.bones[toIndex(b)].parent) chain.push_back(b);
    Pose pose;
    out.reserve(static_cast<size_t>(samples));
    for (int i = 0; i < samples; ++i) {
        const float t = m_clips[toIndex(clip)].duration * static_cast<float>(i) / static_cast<float>(samples - 1);
        sample(clip, t, false, pose);
        glm::mat4 m(1.0f);
        for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
            const BoneTRS& k = pose[static_cast<size_t>(*it)];
            m = m * glm::translate(glm::mat4(1.0f), k.t) * glm::mat4_cast(k.r) * glm::scale(glm::mat4(1.0f), k.s);
        }
        out.push_back(glm::vec3(m[3]));
    }
    return out;
}

glm::vec3 AnimationSet::rootAt(const Clip& c, float t) const {
    if (c.root.empty()) return glm::vec3(0.0f);
    const float f = t * c.sampleRate;
    const size_t last = c.root.size() - 1;
    const size_t f0 = std::min(static_cast<size_t>(std::max(0.0f, f)), last);
    const size_t f1 = std::min(f0 + 1, last);
    return glm::mix(c.root[f0], c.root[f1], glm::clamp(f - static_cast<float>(f0), 0.0f, 1.0f));
}

glm::vec3 AnimationSet::rootTravel(int clip, float from, float to, bool loop) const {
    if (clip < 0 || clip >= static_cast<int>(m_clips.size()) || m_clips[static_cast<size_t>(clip)].root.empty()) return glm::vec3(0.0f);
    const Clip& c = m_clips[static_cast<size_t>(clip)];
    if (c.layer && c.layer->trimmed()) { // the travel inside the trim; a whole cycle is the trim's
        const float s = c.layer->trimStart;
        auto at = [&](float t, bool wrap) { return rootAt(c, s + clipTime(t, c.duration, wrap)); };
        if (!loop || c.duration <= 0.0f) return at(to, false) - at(from, false);
        const float cycles = std::floor(to / c.duration) - std::floor(from / c.duration);
        return at(to, true) - at(from, true) + cycles * (rootAt(c, c.layer->trimEnd) - rootAt(c, s));
    }
    if (!loop || c.duration <= 0.0f) return rootAt(c, clipTime(to, c.duration, false)) - rootAt(c, clipTime(from, c.duration, false));
    const float cycles = std::floor(to / c.duration) - std::floor(from / c.duration);
    return rootAt(c, clipTime(to, c.duration, true)) - rootAt(c, clipTime(from, c.duration, true)) + cycles * c.root.back();
}

Animator::Animator(const AnimationSet& set) : m_set(&set), m_pose(set.restPose()) {}

int Animator::addClipState(const std::string& name, int clip, bool loop, float speed) {
    State s;
    s.name = name;
    s.clip = clip;
    s.loop = loop;
    s.speed = speed;
    m_states.push_back(std::move(s));
    return static_cast<int>(m_states.size()) - 1;
}

namespace {
// The signed angle from a to b (radians, -pi..pi); 0 when either has no length.
float angleBetween(glm::vec2 a, glm::vec2 b) {
    if (glm::dot(a, a) < 1e-12f || glm::dot(b, b) < 1e-12f) return 0.0f;
    return std::atan2(a.x * b.y - a.y * b.x, glm::dot(a, b));
}
} // namespace

// Gradient band interpolation: point i's weight is the smallest, over every
// other point j, of how far `at` still is from j along the line i -> j
// (1 at i, 0 at j, clamped), then all are made to sum to 1. In polar mode
// that line is drawn in (speed, angle) space: speeds relative to the pair's
// mean, angles scaled by 2 (Johansen's alpha), so direction counts as much
// as speed and the origin (idle) only blends by speed.
void blendSpace2DWeights(const BlendSpace2D& space, glm::vec2 at, std::vector<float>& weights) {
    const auto& pts = space.points;
    weights.assign(pts.size(), 0.0f);
    float sum = 0.0f;
    for (size_t i = 0; i < pts.size(); ++i) {
        float w = 1.0f;
        for (size_t j = 0; j < pts.size() && w > 0.0f; ++j) {
            if (j == i) continue;
            glm::vec2 ij, ip;
            if (space.polar) {
                const float mi = glm::length(pts[i].at), mj = glm::length(pts[j].at), m = glm::length(at);
                const float mean = std::max(1e-6f, 0.5f * (mi + mj));
                constexpr float kAngle = 2.0f;
                const bool origin = mi < 1e-6f || mj < 1e-6f; // a line to idle is speed only
                ij = glm::vec2((mj - mi) / mean, origin ? 0.0f : angleBetween(pts[i].at, pts[j].at) * kAngle);
                ip = glm::vec2((m - mi) / mean, origin ? 0.0f : angleBetween(pts[i].at, at) * kAngle);
            } else {
                ij = pts[j].at - pts[i].at;
                ip = at - pts[i].at;
            }
            const float len2 = glm::dot(ij, ij);
            if (len2 < 1e-12f) continue; // two points in one place
            w = std::min(w, std::clamp(1.0f - glm::dot(ip, ij) / len2, 0.0f, 1.0f));
        }
        weights[i] = w;
        sum += w;
    }
    if (sum > 1e-6f) {
        for (float& w : weights) w /= sum;
        return;
    }
    // Nowhere inside the bands (should not happen): the nearest point.
    size_t best = 0;
    for (size_t i = 1; i < pts.size(); ++i)
        if (glm::distance(pts[i].at, at) < glm::distance(pts[best].at, at)) best = i;
    if (!pts.empty()) weights[best] = 1.0f;
}

int Animator::addBlendState2D(const std::string& name, BlendSpace2D space, bool loop) {
    State s;
    s.name = name;
    s.space2 = std::move(space);
    s.loop = loop;
    m_states.push_back(std::move(s));
    return static_cast<int>(m_states.size()) - 1;
}

int Animator::addBlendState(const std::string& name, BlendSpace1D space, bool loop) {
    std::sort(space.points.begin(), space.points.end(), [](const auto& a, const auto& b) { return a.value < b.value; });
    State s;
    s.name = name;
    s.space = std::move(space);
    s.loop = loop;
    m_states.push_back(std::move(s));
    return static_cast<int>(m_states.size()) - 1;
}

int Animator::findState(const std::string& name) const {
    for (size_t i = 0; i < m_states.size(); ++i) if (m_states[i].name == name) return static_cast<int>(i);
    return -1;
}

void Animator::play(int state, float fade, bool restart) {
    if (state < 0 || state >= static_cast<int>(m_states.size())) return;
    if (state == m_current && !restart) return;
    m_previous = m_current;
    m_prevTime = m_time;
    m_prevPhase = m_phase;
    m_current = state;
    m_time = 0.0f;
    m_phase = 0.0f;
    m_fadeLength = m_previous >= 0 ? std::max(0.0f, fade) : 0.0f;
    m_fade = 0.0f;
    m_started = true;
    m_eventPhase = 0.0f;
}

void Animator::addEvent(int state, float fraction, const std::string& name) {
    if (state < 0 || state >= static_cast<int>(m_states.size())) return;
    addAnimEvent(m_states[static_cast<size_t>(state)].events, std::clamp(fraction, 0.0f, 1.0f), name);
}

void Animator::setProgress(float fraction) {
    if (m_current < 0) return;
    const State& s = m_states[static_cast<size_t>(m_current)];
    m_time = std::clamp(fraction, 0.0f, 1.0f) * stateDuration(s);
    m_phase = std::clamp(fraction, 0.0f, 1.0f);
    m_held = true;
}

float Animator::stateDuration(const State& s) const {
    if (s.clip >= 0) return m_set->duration(s.clip) / std::max(1e-3f, s.speed);
    if (!s.space2.points.empty()) {
        // The weighted mean of the clips' lengths: one shared cycle.
        blendSpace2DWeights(s.space2, m_param2, m_weights);
        float d = 0.0f;
        for (size_t i = 0; i < m_weights.size(); ++i) d += m_weights[i] * m_set->duration(s.space2.points[i].clip);
        return d;
    }
    const auto& pts = s.space.points;
    if (pts.empty()) return 0.0f;
    if (m_param <= pts.front().value) return m_set->duration(pts.front().clip);
    if (m_param >= pts.back().value) return m_set->duration(pts.back().clip);
    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        if (m_param > pts[i + 1].value) continue;
        float w = (m_param - pts[i].value) / std::max(1e-6f, pts[i + 1].value - pts[i].value);
        return glm::mix(m_set->duration(pts[i].clip), m_set->duration(pts[i + 1].clip), w);
    }
    return m_set->duration(pts.back().clip);
}

bool Animator::finished() const {
    if (m_current < 0) return true;
    const State& s = m_states[static_cast<size_t>(m_current)];
    return !s.loop && m_time >= stateDuration(s);
}

void Animator::evaluate(const State& s, float time, float& phase, Pose& out) const {
    if (s.clip >= 0) {
        m_set->sample(s.clip, time * s.speed, s.loop, out);
        return;
    }
    // Shared phase: every clip in the space at the same fraction of its cycle.
    auto at = [&](int clip) { return phase * m_set->duration(clip); };
    if (!s.space2.points.empty()) {
        // Each clip with a weight, folded in one by one: blending the next
        // at weight w / (weight so far + w) gives every clip its share.
        blendSpace2DWeights(s.space2, m_param2, m_weights);
        float total = 0.0f;
        Pose clip;
        for (size_t i = 0; i < m_weights.size(); ++i) {
            const float w = m_weights[i];
            if (w < 1e-4f) continue;
            const int c = s.space2.points[i].clip;
            if (total == 0.0f) {
                m_set->sample(c, at(c), s.loop, out);
            } else {
                m_set->sample(c, at(c), s.loop, clip);
                Pose mixed;
                blendPoses(out, clip, w / (total + w), mixed);
                out.swap(mixed);
            }
            total += w;
        }
        return;
    }
    const auto& pts = s.space.points;
    if (pts.empty()) { out = m_set->restPose(); return; }
    if (pts.size() == 1 || m_param <= pts.front().value) { m_set->sample(pts.front().clip, at(pts.front().clip), s.loop, out); return; }
    if (m_param >= pts.back().value) { m_set->sample(pts.back().clip, at(pts.back().clip), s.loop, out); return; }
    for (size_t i = 0; i + 1 < pts.size(); ++i) {
        if (m_param > pts[i + 1].value) continue;
        float w = (m_param - pts[i].value) / std::max(1e-6f, pts[i + 1].value - pts[i].value);
        Pose a, b;
        m_set->sample(pts[i].clip, at(pts[i].clip), s.loop, a);
        m_set->sample(pts[i + 1].clip, at(pts[i + 1].clip), s.loop, b);
        blendPoses(a, b, w, out);
        return;
    }
}

void Animator::update(float dt) {
    m_fired.clear();
    if (m_current < 0) { m_pose = m_set->restPose(); return; }
    auto advance = [&](const State& s, float& time, float& phase) {
        time += dt;
        const float d = stateDuration(s);
        if (d > 0.0f) {
            phase += dt / d;
            phase = s.loop ? phase - std::floor(phase) : std::min(phase, 1.0f);
        }
    };
    const State& cur = m_states[static_cast<size_t>(m_current)];
    auto travel = [&](const State& s, float before, float after) {
        return s.clip >= 0 ? m_set->rootTravel(s.clip, before * s.speed, after * s.speed, s.loop) : glm::vec3(0.0f);
    };
    const float curBefore = m_time;
    // Events: how far the phase moved this update. Advancing, by dt over
    // the cycle (so a loop that wrapped counts its passes); held by
    // setProgress(), the jump it made, forward only.
    float eventAdvance = 0.0f;
    if (!m_held) {
        const float d = stateDuration(cur);
        eventAdvance = d > 0.0f ? std::max(0.0f, dt) / d : 0.0f;
        advance(cur, m_time, m_phase);
    } else {
        eventAdvance = std::max(0.0f, m_phase - m_eventPhase);
    }
    m_held = false;
    if (!cur.events.empty()) {
        m_passed.clear();
        passedEvents(cur.events, m_eventPhase, eventAdvance, 1.0f, cur.loop, m_started, m_passed);
        for (const AnimEvent* e : m_passed) m_fired.push_back({m_current, e->name});
    }
    m_started = false;
    m_eventPhase = m_phase;
    m_rootDelta = travel(cur, curBefore, m_time);
    evaluate(cur, m_time, m_phase, m_scratchA);
    if (m_previous >= 0 && m_fade < m_fadeLength) {
        const State& prev = m_states[static_cast<size_t>(m_previous)];
        const float prevBefore = m_prevTime;
        advance(prev, m_prevTime, m_prevPhase);
        const glm::vec3 prevDelta = travel(prev, prevBefore, m_prevTime);
        evaluate(prev, m_prevTime, m_prevPhase, m_scratchB);
        m_fade += dt;
        // Smoothstep: no visible "kink" at the start and end of a fade.
        float w = std::clamp(m_fade / std::max(1e-6f, m_fadeLength), 0.0f, 1.0f);
        w = w * w * (3.0f - 2.0f * w);
        blendPoses(m_scratchB, m_scratchA, w, m_pose);
        m_rootDelta = glm::mix(prevDelta, m_rootDelta, w);
    } else {
        m_previous = -1;
        m_pose = m_scratchA;
    }
}


float boneStrikeAt(const AnimationSet& set, const ModelData& model, int bone, int clip, int relativeTo) {
    if (clip < 0 || static_cast<size_t>(clip) >= set.clipCount()) return -1.0f;
    const int bones = static_cast<int>(std::min(model.bones.size(), set.boneCount()));
    if (bone < 0 || bone >= bones || relativeTo >= bones) return -1.0f;
    const float length = set.duration(clip);
    if (!(length > 0.0f)) return -1.0f;
    const int samples = std::clamp(static_cast<int>(length * 120.0f) + 1, 8, 2400);
    const glm::mat4 rest = relativeTo >= 0 ? poseToModel(model, set.restPose())[toIndex(relativeTo)] : glm::mat4(1.0f);
    std::vector<glm::vec3> track;
    track.reserve(static_cast<size_t>(samples));
    Pose pose;
    for (int i = 0; i < samples; ++i) {
        set.sample(clip, length * static_cast<float>(i) / static_cast<float>(samples - 1), false, pose);
        const std::vector<glm::mat4> w = poseToModel(model, pose);
        glm::vec4 p = w[toIndex(bone)][3];
        if (relativeTo >= 0) p = rest * glm::inverse(w[toIndex(relativeTo)]) * p;
        track.emplace_back(p);
    }
    const glm::vec3 forward = modelForward(model);
    std::vector<float> step(track.size() - 1);
    for (size_t i = 0; i + 1 < track.size(); ++i) step[i] = glm::length(track[i + 1] - track[i]);
    std::vector<float> speed(step.size(), 0.0f);
    float fastest = 0.0f;
    for (size_t i = 1; i + 1 < step.size(); ++i) {
        speed[i] = step[i - 1] + step[i] + step[i + 1];
        fastest = std::max(fastest, speed[i]);
    }
    if (!(fastest > 1e-5f)) return -1.0f;
    float front = -1e9f;
    size_t at = 0;
    for (size_t i = 1; i + 1 < step.size(); ++i) {
        if (speed[i] < fastest / 3.0f) continue;
        const float z = glm::dot(0.5f * (track[i] + track[i + 1]), forward);
        if (z > front) {
            front = z;
            at = i;
        }
    }
    return length * (static_cast<float>(at) + 0.5f) / static_cast<float>(samples - 1);
}

float boneWindUpAt(const AnimationSet& set, const ModelData& model, int bone, int clip, int relativeTo) {
    const float hit = boneStrikeAt(set, model, bone, clip, relativeTo);
    if (!(hit > 0.0f)) return hit;
    const glm::mat4 rest = relativeTo >= 0 ? poseToModel(model, set.restPose())[toIndex(relativeTo)] : glm::mat4(1.0f);
    const glm::vec3 forward = modelForward(model);
    const int samples = std::clamp(static_cast<int>(hit * 120.0f) + 1, 4, 2400);
    Pose pose;
    float back = 1e9f, at = 0.0f, start = 0.0f;
    for (int i = 0; i < samples; ++i) {
        const float t = hit * static_cast<float>(i) / static_cast<float>(samples - 1);
        set.sample(clip, t, false, pose);
        const std::vector<glm::mat4> w = poseToModel(model, pose);
        glm::vec4 p = w[toIndex(bone)][3];
        if (relativeTo >= 0) p = rest * glm::inverse(w[toIndex(relativeTo)]) * p;
        const float z = glm::dot(glm::vec3(p), forward);
        if (i == 0) start = z;
        if (z < back) {
            back = z;
            at = t;
        }
    }
    // under 3 cm further back than the start is no wind-up
    return start - back < 0.03f ? 0.0f : at;
}

float rateToReachAt(float clipAt, float at, float fallback) {
    if (!(clipAt > 0.0f) || !(at > 0.0f)) return fallback;
    return std::clamp(clipAt / at, 0.4f, 3.0f);
}

} // namespace kke
