// ALS-style mantling. The motion (MantleMotion) follows ALS-Community's
// UALSMantleComponent::MantleStart / MantleUpdate (MIT, copyright 2020
// Doğa Can Yanıkoğlu & LongmireLocomotion); see kke/Mantle.h.
#include "kke/Mantle.h"

#include "kke/AnimRig.h"
#include "kke/Animator.h"
#include "kke/ModelAsset.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace kke {

namespace {

float mapClamped(float x, float x0, float x1, float y0, float y1) {
    if (std::abs(x1 - x0) < 1e-6f) return y0;
    const float t = std::clamp((x - x0) / (x1 - x0), 0.0f, 1.0f);
    return y0 + (y1 - y0) * t;
}

float wrapDegrees(float a) {
    a = std::fmod(a + 180.0f, 360.0f);
    if (a < 0.0f) a += 360.0f;
    return a - 180.0f;
}

glm::vec3 forwardOf(float yaw) {
    const float r = glm::radians(yaw);
    return glm::vec3(std::sin(r), 0.0f, -std::cos(r));
}

float smooth01(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// A hand-made curve: keys (time, position, xy, z, height).
MantleCurve curveOf(std::initializer_list<std::array<float, 5>> keys) {
    MantleCurve c;
    for (const auto& k : keys) c.keys.push_back(MantleKey{ k[0], k[1], k[2], k[3], k[4] });
    return c;
}

} // namespace

const char* mantleTypeName(MantleType type) {
    switch (type) {
    case MantleType::Low: return "low";
    case MantleType::High: return "high";
    case MantleType::FallingCatch: return "fallingCatch";
    case MantleType::FromHang: return "fromHang";
    }
    return "low";
}

MantleKey MantleCurve::sample(float time) const {
    MantleKey out;
    if (keys.empty()) {
        out.position = out.xyCorrection = out.zCorrection = out.height = 1.0f;
        return out;
    }
    auto fill = [](MantleKey k) {
        if (k.height < 0.0f) k.height = k.position;
        return k;
    };
    if (time <= keys.front().time) return fill(keys.front());
    if (time >= keys.back().time) return fill(keys.back());
    const auto it = std::upper_bound(keys.begin(), keys.end(), time, [](float t, const MantleKey& k) { return t < k.time; });
    const MantleKey a = fill(*(it - 1)), b = fill(*it);
    const float span = b.time - a.time;
    const float u = span > 1e-6f ? (time - a.time) / span : 1.0f;
    out.time = time;
    out.position = a.position + (b.position - a.position) * u;
    out.xyCorrection = a.xyCorrection + (b.xyCorrection - a.xyCorrection) * u;
    out.zCorrection = a.zCorrection + (b.zCorrection - a.zCorrection) * u;
    out.height = a.height + (b.height - a.height) * u;
    return out;
}

float MantleAsset::playRate(float height) const { return mapClamped(height, lowHeight, highHeight, lowPlayRate, highPlayRate); }

float MantleAsset::startPosition(float height) const {
    const float s = mapClamped(height, lowHeight, highHeight, lowStartPosition, highStartPosition);
    return std::clamp(s, 0.0f, std::max(0.0f, curve.length() - 1e-3f));
}

void MantleAsset::fitStartPositions() {
    if (curve.keys.empty() || down <= 1e-3f) return;
    // The first time the height progress reaches 1 - top / down.
    auto at = [this](float top) {
        const float want = std::clamp(1.0f - top / down, 0.0f, 1.0f);
        const float len = curve.length();
        const int steps = 200;
        for (int i = 0; i <= steps; ++i) {
            const float t = len * static_cast<float>(i) / steps;
            if (curve.sample(t).height >= want - 1e-4f) return t;
        }
        return len;
    };
    lowStartPosition = std::max(lowStartPosition, at(lowHeight));
    highStartPosition = std::max(highStartPosition, at(highHeight));
}

const MantleAsset& MantleSet::get(MantleType type) const {
    switch (type) {
    case MantleType::High: return high;
    case MantleType::FallingCatch: return fallingCatch;
    case MantleType::FromHang: return fromHang;
    default: return low;
    }
}

MantleAsset& MantleSet::get(MantleType type) {
    return const_cast<MantleAsset&>(static_cast<const MantleSet&>(*this).get(type));
}

MantleSet MantleSet::defaults() {
    MantleSet s;
    // Low (about 1 m): hands on the top, a short push up, then a step in.
    // Corrections settle in the first fifth; height leads, position follows.
    s.low.clip = "ClimbUp_1m";
    s.low.curve = curveOf({ { 0.0f, 0.0f, 0.0f, 1.0f, 0.0f },
                            { 0.2f, 0.0f, 1.0f, 1.0f, 0.12f },
                            { 0.45f, 0.08f, 1.0f, 1.0f, 0.55f },
                            { 0.65f, 0.35f, 1.0f, 1.0f, 0.92f },
                            { 0.85f, 0.85f, 1.0f, 1.0f, 1.0f },
                            { 1.0f, 1.0f, 1.0f, 1.0f, 1.0f } });
    s.low.back = 0.55f;
    s.low.down = 1.0f;
    s.low.lowHeight = 0.5f;
    s.low.highHeight = 1.0f;
    s.low.lowStartPosition = s.low.highStartPosition = 0.0f;
    s.low.fitStartPositions();
    // High (about 2 m): a hang-and-pull: longer up, a knee on the edge, in.
    s.high.clip = "ClimbUp_2m";
    s.high.curve = curveOf({ { 0.0f, 0.0f, 0.0f, 1.0f, 0.0f },
                             { 0.25f, 0.0f, 1.0f, 1.0f, 0.08f },
                             { 0.7f, 0.05f, 1.0f, 1.0f, 0.6f },
                             { 1.0f, 0.3f, 1.0f, 1.0f, 0.95f },
                             { 1.25f, 0.85f, 1.0f, 1.0f, 1.0f },
                             { 1.4f, 1.0f, 1.0f, 1.0f, 1.0f } });
    s.high.back = 0.5f;
    s.high.down = 2.0f;
    s.high.lowHeight = 1.25f;
    s.high.highHeight = 2.0f;
    s.high.lowPlayRate = 1.2f; // ALS plays its 2 m mantle faster for lower tops
    s.high.lowStartPosition = s.high.highStartPosition = 0.0f;
    s.high.fitStartPositions();
    // Falling catch: the same pull from a hang, entered with momentum.
    s.fallingCatch = s.high;
    s.fallingCatch.lowHeight = 0.6f;
    s.fallingCatch.lowPlayRate = 1.1f;
    s.fallingCatch.blendIn = 0.12f;
    s.fallingCatch.lowStartPosition = s.fallingCatch.highStartPosition = 0.0f;
    s.fallingCatch.fitStartPositions();
    // From a hang: the body starts about 2 m below the top (Locomotion's
    // hangReach), the high pull without its first part.
    s.fromHang = s.high;
    s.fromHang.clip = "Braced_Hang_To_Crouch";
    s.fromHang.lowHeight = 1.6f;
    s.fromHang.highHeight = 2.2f;
    s.fromHang.lowPlayRate = 1.0f;
    s.fromHang.blendIn = 0.1f;
    s.fromHang.lowStartPosition = s.fromHang.highStartPosition = 0.0f;
    s.fromHang.fitStartPositions();
    return s;
}

MantleType chooseMantle(const MantleSet& set, float height, bool inAir, bool fromHang) {
    if (fromHang) return MantleType::FromHang;
    if (inAir) return MantleType::FallingCatch;
    return height > set.highFrom ? MantleType::High : MantleType::Low;
}

// ---------------------------------------------------------------------------
// JSON
// ---------------------------------------------------------------------------

namespace {

using nlohmann::json;

bool readAsset(const json& j, MantleAsset& a, const std::string& where, std::string& err) {
    if (!j.is_object()) {
        err = where + ": not an object";
        return false;
    }
    for (auto it = j.begin(); it != j.end(); ++it) {
        const std::string& k = it.key();
        const json& v = it.value();
        auto num = [&](float& out) {
            if (!v.is_number()) {
                err = where + "." + k + ": not a number";
                return false;
            }
            out = v.get<float>();
            return true;
        };
        if (k == "clip") {
            if (!v.is_string()) {
                err = where + ".clip: not a string";
                return false;
            }
            a.clip = v.get<std::string>();
        } else if (k == "back") { if (!num(a.back)) return false; }
        else if (k == "down") { if (!num(a.down)) return false; }
        else if (k == "lowHeight") { if (!num(a.lowHeight)) return false; }
        else if (k == "lowPlayRate") { if (!num(a.lowPlayRate)) return false; }
        else if (k == "lowStartPosition") { if (!num(a.lowStartPosition)) return false; }
        else if (k == "highHeight") { if (!num(a.highHeight)) return false; }
        else if (k == "highPlayRate") { if (!num(a.highPlayRate)) return false; }
        else if (k == "highStartPosition") { if (!num(a.highStartPosition)) return false; }
        else if (k == "blendIn") { if (!num(a.blendIn)) return false; }
        else if (k == "keys") {
            if (!v.is_array()) {
                err = where + ".keys: not an array";
                return false;
            }
            MantleCurve c;
            for (const json& key : v) {
                if (!key.is_array() || key.size() < 4 || key.size() > 5) {
                    err = where + ".keys: each key is [time, position, xy, z] or [time, position, xy, z, height]";
                    return false;
                }
                for (const json& n : key)
                    if (!n.is_number()) {
                        err = where + ".keys: not a number";
                        return false;
                    }
                MantleKey m;
                m.time = key[0].get<float>();
                m.position = key[1].get<float>();
                m.xyCorrection = key[2].get<float>();
                m.zCorrection = key[3].get<float>();
                m.height = key.size() == 5 ? key[4].get<float>() : -1.0f;
                if (!c.keys.empty() && m.time < c.keys.back().time) {
                    err = where + ".keys: times must not go down";
                    return false;
                }
                c.keys.push_back(m);
            }
            a.curve = std::move(c);
        } else {
            err = where + ": unknown field \"" + k + "\"";
            return false;
        }
    }
    return true;
}

json writeAsset(const MantleAsset& a) {
    json keys = json::array();
    for (const MantleKey& k : a.curve.keys) {
        json key = { k.time, k.position, k.xyCorrection, k.zCorrection };
        if (k.height >= 0.0f) key.push_back(k.height);
        keys.push_back(key);
    }
    return json{ { "clip", a.clip },
                 { "back", a.back },
                 { "down", a.down },
                 { "lowHeight", a.lowHeight },
                 { "lowPlayRate", a.lowPlayRate },
                 { "lowStartPosition", a.lowStartPosition },
                 { "highHeight", a.highHeight },
                 { "highPlayRate", a.highPlayRate },
                 { "highStartPosition", a.highStartPosition },
                 { "blendIn", a.blendIn },
                 { "keys", keys } };
}

} // namespace

bool MantleSet::fromJson(const std::string& text, std::string* error) {
    std::string err;
    const json doc = json::parse(text, nullptr, false);
    MantleSet out = *this;
    bool ok = true;
    if (doc.is_discarded() || !doc.is_object()) {
        err = "not a JSON object";
        ok = false;
    }
    for (auto it = ok ? doc.begin() : doc.end(); ok && it != doc.end(); ++it) {
        const std::string& k = it.key();
        if (k == "highFrom") {
            if (!it.value().is_number()) {
                err = "highFrom: not a number";
                ok = false;
            } else {
                out.highFrom = it.value().get<float>();
            }
        } else if (k == "low") ok = readAsset(it.value(), out.low, k, err);
        else if (k == "high") ok = readAsset(it.value(), out.high, k, err);
        else if (k == "fallingCatch") ok = readAsset(it.value(), out.fallingCatch, k, err);
        else if (k == "fromHang") ok = readAsset(it.value(), out.fromHang, k, err);
        else {
            err = "unknown field \"" + k + "\"";
            ok = false;
        }
    }
    if (!ok) {
        if (error) *error = err;
        return false;
    }
    *this = std::move(out);
    return true;
}

std::string MantleSet::toJson() const {
    const json doc{ { "highFrom", highFrom }, { "low", writeAsset(low) }, { "high", writeAsset(high) }, { "fallingCatch", writeAsset(fallingCatch) }, { "fromHang", writeAsset(fromHang) } };
    return doc.dump(2);
}

// ---------------------------------------------------------------------------
// Motion
// ---------------------------------------------------------------------------

const MantleSet& defaultMantles() {
    static const MantleSet set = MantleSet::defaults();
    return set;
}

const MantleAsset& MantleMotion::asset() const { return (m_set ? *m_set : defaultMantles()).get(m_type); }

void MantleMotion::start(std::shared_ptr<const MantleSet> set, MantleType type, float height, const glm::vec3& startFeet,
                         float startYaw, const glm::vec3& targetFeet, float targetYaw) {
    // ALS MantleStart, steps 1, 3, 4 and 6 (2 is the caller's: it keeps
    // the target relative to the ledge's body and passes it every update).
    m_set = std::move(set);
    m_type = type;
    m_height = height;
    const MantleAsset& a = asset();
    m_playRate = std::max(0.05f, a.playRate(height));
    m_startPosition = a.startPosition(height);
    m_length = std::max(1e-3f, a.curve.length() - m_startPosition);
    m_time = 0.0f;
    m_actual = startFeet - targetFeet;
    m_actualYaw = wrapDegrees(startYaw - targetYaw);
    m_active = true;
}

MantleMotion::Pose MantleMotion::pose(const glm::vec3& targetFeet, float targetYaw) const {
    // ALS MantleUpdate, step 3. Offsets are from the target; the animated
    // start is `back` away from the wall and `down` below the target.
    const MantleAsset& a = asset();
    const MantleKey k = a.curve.sample(m_startPosition + m_time);
    const glm::vec3 fwd = forwardOf(targetYaw);
    const glm::vec3 animated = -fwd * a.back - glm::vec3(0.0f, a.down, 0.0f);
    // Horizontal onto the animated start (and its yaw: square to the wall)
    // by the xy alpha; vertical by the z alpha.
    glm::vec3 corrected;
    corrected.x = glm::mix(m_actual.x, animated.x, k.xyCorrection);
    corrected.z = glm::mix(m_actual.z, animated.z, k.xyCorrection);
    corrected.y = glm::mix(m_actual.y, animated.y, k.zCorrection);
    const float correctedYaw = glm::mix(m_actualYaw, 0.0f, k.xyCorrection);
    // From there to the target by the position alpha (ours: height by its own).
    glm::vec3 result;
    result.x = glm::mix(corrected.x, 0.0f, k.position);
    result.z = glm::mix(corrected.z, 0.0f, k.position);
    result.y = glm::mix(corrected.y, 0.0f, k.height);
    float resultYaw = glm::mix(correctedYaw, 0.0f, k.position);
    // The blend in from the real start (ALS's timeline curve): no pop when
    // the top is lower than the clip's.
    const float blend = a.blendIn > 1e-4f ? smooth01(m_time / a.blendIn) : 1.0f;
    result = glm::mix(m_actual, result, blend);
    resultYaw = glm::mix(m_actualYaw, resultYaw, blend);
    Pose p;
    p.feet = targetFeet + result;
    p.yaw = wrapDegrees(targetYaw + resultYaw);
    return p;
}

MantleMotion::Pose MantleMotion::update(float dt, const glm::vec3& targetFeet, float targetYaw) {
    if (m_active) m_time = std::min(m_length, m_time + std::max(0.0f, dt) * m_playRate);
    return pose(targetFeet, targetYaw);
}

// ---------------------------------------------------------------------------
// Baking from a clip
// ---------------------------------------------------------------------------

MantleBake bakeMantle(AnimationSet& set, const ModelData& model, int clip, int pelvisBone, bool makeInPlace) {
    MantleBake out;
    if (clip < 0 || clip >= static_cast<int>(set.clipCount())) {
        out.why = "no such clip";
        return out;
    }
    if (pelvisBone < 0 || pelvisBone >= static_cast<int>(model.bones.size())) {
        out.why = "no pelvis bone";
        return out;
    }
    const float len = set.duration(clip);
    if (len <= 0.05f) {
        out.why = "clip too short";
        return out;
    }
    const int samples = std::max(8, static_cast<int>(std::ceil(len * 30.0f)) + 1);
    const std::vector<glm::vec3> track = set.boneTrack(model, pelvisBone, clip, samples);
    if (track.size() < 2) {
        out.why = "no pelvis track";
        return out;
    }
    glm::vec3 fwd = modelForward(model);
    fwd.y = 0.0f;
    fwd = glm::length(fwd) > 1e-4f ? glm::normalize(fwd) : glm::vec3(0, 0, 1);
    const glm::vec3 p0 = track.front();
    // The highest and furthest-in point, not the last one: clips that end
    // by snapping back (authored in place) still bake.
    float rise = 0.0f, forward = 0.0f;
    for (const glm::vec3& p : track) {
        rise = std::max(rise, p.y - p0.y);
        forward = std::max(forward, glm::dot(p - p0, fwd));
    }
    out.rise = rise;
    out.forward = forward;
    if (rise < 0.3f) {
        out.why = "the clip does not climb (pelvis rises under 0.3 m)";
        return out;
    }
    // How high the clip climbs: where the lower foot ends, above where a
    // foot is standing (the rest pose), so a clip that starts with the feet
    // on the wall (from a hang) still measures from the floor it left.
    float down = rise;
    {
        float restAnkle = 1e9f, endFoot = 1e9f;
        for (size_t b = 0; b < model.bones.size(); ++b) {
            const std::string n = canonicalBoneName(model.bones[b].name);
            if (n != "foot_l" && n != "foot_r") continue;
            glm::mat4 m(1.0f);
            std::vector<int> chain;
            for (int i = static_cast<int>(b); i >= 0; i = model.bones[static_cast<size_t>(i)].parent) chain.push_back(i);
            for (auto it = chain.rbegin(); it != chain.rend(); ++it) m = m * model.bones[static_cast<size_t>(*it)].localRest;
            restAnkle = std::min(restAnkle, m[3].y);
            endFoot = std::min(endFoot, set.boneTrack(model, static_cast<int>(b), clip, 2).back().y);
        }
        if (restAnkle < 1e8f && endFoot - restAnkle > 0.3f) down = endFoot - restAnkle;
    }
    out.climb = down;
    MantleAsset& a = out.asset;
    a.clip = set.clipName(clip);
    a.down = down;
    a.back = std::max(0.1f, forward);
    // Progress never goes back: a running maximum, normalised.
    float hMax = 0.0f, fMax = 0.0f;
    const float correctUntil = 0.2f * len;
    for (int i = 0; i < static_cast<int>(track.size()); ++i) {
        const float t = len * static_cast<float>(i) / static_cast<float>(track.size() - 1);
        hMax = std::max(hMax, std::clamp((track[i].y - p0.y) / rise, 0.0f, 1.0f));
        fMax = std::max(fMax, forward > 0.05f ? std::clamp(glm::dot(track[i] - p0, fwd) / forward, 0.0f, 1.0f) : hMax);
        MantleKey k;
        k.time = t;
        k.position = fMax;
        k.height = hMax;
        k.xyCorrection = smooth01(t / correctUntil);
        k.zCorrection = 1.0f;
        a.curve.keys.push_back(k);
    }
    a.curve.keys.back().position = a.curve.keys.back().height = 1.0f;
    a.lowHeight = std::max(0.3f, down * 0.5f);
    a.highHeight = down;
    a.lowStartPosition = a.highStartPosition = 0.0f;
    a.fitStartPositions();
    if (makeInPlace) set.removeTravel(model, pelvisBone, clip);
    out.ok = true;
    return out;
}

} // namespace kke
