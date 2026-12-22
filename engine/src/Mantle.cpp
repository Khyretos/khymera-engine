// ALS-style mantling. The motion (MantleMotion) follows ALS-Community's
// UALSMantleComponent::MantleStart / MantleUpdate (MIT, copyright 2020
// Doğa Can Yanıkoğlu & LongmireLocomotion); see khy/Mantle.h.
#include "khy/Mantle.h"
#include "khy/Index.h"

#include "khy/AnimRig.h"
#include "khy/Animator.h"
#include "khy/JsonRead.h"
#include "khy/ModelAsset.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace khy {

namespace {
// From the body at the wall to the wrists on the edge (Locomotion: the
// body is radius + 0.05 from the face with the default radius 0.3; the
// hands 0.08 in from the face).
constexpr float kMantleWallToEdge = 0.3f + 0.05f + 0.08f;
} // namespace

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
        else if (k == "follow") {
            if (v == "curve") a.follow = MantleFollow::Curve;
            else if (v == "warp") a.follow = MantleFollow::Warp;
            else {
                err = where + ".follow: \"curve\" or \"warp\"";
                return false;
            }
        } else if (k == "warp") {
            std::string why;
            if (!a.warp.fromJson(v.dump(), &why)) {
                err = where + ".warp: " + why;
                return false;
            }
        }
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
                 { "follow", a.follow == MantleFollow::Warp ? "warp" : "curve" },
                 { "warp", json::parse(a.warp.toJson()) },
                 { "keys", keys } };
}

} // namespace

bool MantleSet::fromJson(const std::string& text, std::string* error) try {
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
} catch (const std::exception& e) {
    return jsonread::refused(error, e);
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
                         float startYaw, const glm::vec3& targetFeet, float targetYaw, float wallDistance) {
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
    m_warp.stop();
    if (a.follow == MantleFollow::Warp && a.warp.path.size() > 1) {
        // The clip's path, bent so the body is at the wall when the hands
        // land ("frontLedge": sideways and in, its own height) and on the
        // target at the end ("top"). Everything relative to the target, so
        // a moving ledge carries it like the curve.
        std::shared_ptr<const WarpTrack> track(m_set, &a.warp); // shares the set, no copy
        const glm::vec3 fwd = forwardOf(targetYaw);
        const glm::vec3 right(-fwd.z, 0.0f, fwd.x);
        const float wall = wallDistance >= 0.0f ? wallDistance : a.back;
        const float start = std::min(m_startPosition, a.warp.duration());
        std::vector<WarpTarget> targets{ { "top", glm::vec3(0.0f), WarpAll } };

        float scale = a.down > 0.05f ? std::clamp(height / a.down, 0.3f, 2.0f) : 1.0f;
        const WarpWindow* front = a.warp.window("frontLedge");
        const WarpContact* hand = nullptr;
        for (const WarpContact& c : a.warp.contacts)
            if (c.limb <= WarpHandR && (!hand || c.start < hand->start)) hand = &c;
        const glm::vec3 edge = -fwd * std::max(0.0f, wall - kMantleWallToEdge); // the top's near edge, from the target
        // How far onto the top the clip ends (bakeMantle put its feet there:
        // the rear one a heel's length past the face), from the face the
        // first hand hold gives, the same way the bake found it.
        auto endIn = [&a](const WarpContact& h, float fallback) {
            const float face = a.warp.at(h.start).z + h.offset.z - 0.08f;
            const float in = a.warp.at(a.warp.duration()).z - face;
            return std::clamp(in > 0.05f ? in : fallback, 0.25f, 1.2f);
        };
        if (hand && front && start < hand->start) {
            // Contacts: the body where the hands take the edge (the face is
            // radius + 0.05 behind the body at the wall, the wrists 0.08 in
            // from the face) at the clip's own height under the top.
            const glm::vec3 body = edge - right * hand->offset.x - fwd * hand->offset.z +
                                   glm::vec3(0.0f, a.warp.at(hand->start).y - a.down, 0.0f);
            targets.push_back({ "frontLedge", body, WarpAll });
            scale = 1.0f; // the contacts set the height
            // On the top where the clip's own travel from there takes it:
            // the feet land where the clip puts them, not short of it.
            const glm::vec3 d = a.warp.at(a.warp.duration()) - a.warp.at(hand->start);
            const glm::vec3 end = glm::vec3(body.x, 0.0f, body.z) + right * d.x + fwd * d.z;
            targets[0].position = edge + fwd * endIn(*hand, glm::dot(end - edge, fwd)) + right * glm::dot(end, right);
        } else if (hand) {
            // Started past the hands' landing (a lower top skips the clip's
            // start): the clip's rise from here, scaled to the top. The
            // body goes, quickly, to where the holding hand is on the edge
            // (a copy of the track with its own windows from here), then
            // follows the clip's travel onto the top.
            const float len = a.warp.duration();
            const float rise = a.warp.at(len).y - a.warp.at(start).y;
            if (rise > 0.05f) scale = std::clamp(height / rise, 0.3f, 2.0f);
            const WarpContact* held = hand; // the hand hold at (or else next after) the start
            for (const WarpContact& c : a.warp.contacts)
                if (c.limb <= WarpHandR && c.start <= start && c.end >= start) held = &c;
            const float at = std::max(start, held->start);
            // While a hand holds, it stays where it took hold: from the body
            // it is its offset less the body's travel since then.
            const glm::vec3 off = held->offset + a.warp.at(held->start) - a.warp.at(at);
            const glm::vec3 body = edge - right * off.x - fwd * off.z;
            const float settle = std::min(len, std::max(at, start + 0.15f));
            const glm::vec3 d = a.warp.at(len) - a.warp.at(settle);
            const glm::vec3 end = body + right * d.x + fwd * d.z;
            targets[0].position = edge + fwd * endIn(*hand, glm::dot(end - edge, fwd)) + right * glm::dot(end, right);
            targets.push_back({ "frontLedge", body, WarpRight | WarpForward });
            auto copy = std::make_shared<WarpTrack>(a.warp);
            copy->windows = { { "frontLedge", start, settle }, { "top", settle, len } };
            track = copy;
        } else {
            targets.push_back({ "frontLedge", -fwd * wall, WarpRight | WarpForward });
        }
        m_warp.start(track, m_actual, targetYaw, targets, scale, start);
        m_length = std::max(1e-3f, a.warp.duration() - m_warp.startTime());
    }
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
    if (m_warp.active()) {
        // Warp mode: the position is the bent clip path, the turn the curve's.
        Pose p;
        p.feet = targetFeet + m_warp.at(m_warp.startTime() + m_time);
        const float blend = a.blendIn > 1e-4f ? smooth01(m_time / a.blendIn) : 1.0f;
        p.yaw = wrapDegrees(targetYaw + glm::mix(m_actualYaw, glm::mix(correctedYaw, 0.0f, k.position), blend));
        return p;
    }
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
    float restAnkle = -1.0f;
    int limbs[4] = { -1, -1, -1, -1 }; // hand_l, hand_r, foot_l, foot_r
    {
        float ankle = 1e9f, endFoot = 1e9f;
        for (size_t b = 0; b < model.bones.size(); ++b) {
            const std::string n = canonicalBoneName(model.bones[b].name);
            if (n == "hand_l") limbs[0] = static_cast<int>(b);
            if (n == "hand_r") limbs[1] = static_cast<int>(b);
            if (n == "foot_l") limbs[2] = static_cast<int>(b);
            if (n == "foot_r") limbs[3] = static_cast<int>(b);
            if (n != "foot_l" && n != "foot_r") continue;
            glm::mat4 m(1.0f);
            std::vector<int> chain;
            for (int i = static_cast<int>(b); i >= 0; i = model.bones[static_cast<size_t>(i)].parent) chain.push_back(i);
            for (auto it = chain.rbegin(); it != chain.rend(); ++it) m = m * model.bones[static_cast<size_t>(*it)].localRest;
            ankle = std::min(ankle, m[3].y);
            endFoot = std::min(endFoot, set.boneTrack(model, static_cast<int>(b), clip, 2).back().y);
        }
        if (ankle < 1e8f) restAnkle = ankle;
        if (ankle < 1e8f && endFoot - ankle > 0.3f) down = endFoot - ankle;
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
        hMax = std::max(hMax, std::clamp((track[static_cast<size_t>(i)].y - p0.y) / rise, 0.0f, 1.0f));
        fMax = std::max(fMax, forward > 0.05f ? std::clamp(glm::dot(track[static_cast<size_t>(i)] - p0, fwd) / forward, 0.0f, 1.0f) : hMax);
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
    // The warp mode's path. With hands and feet: from the clip's contacts
    // (a hand stays on the edge while it holds it, a foot on the floor or
    // the top), so the body never sinks into the top or steps on air; that
    // is then the default. Without: the pelvis path. Windows: frontLedge
    // until a hand takes the edge, then top from where a foot lands on it.
    a.warp = bakeWarpTrack(set, model, clip, pelvisBone);
    float half = len;
    for (int i = 0; i < static_cast<int>(track.size()); ++i)
        if (track[static_cast<size_t>(i)].y - p0.y >= 0.5f * rise) {
            half = len * static_cast<float>(i) / static_cast<float>(track.size() - 1);
            break;
        }
    a.warp.windows = { { "frontLedge", 0.0f, half }, { "top", half, len } };
    bool contactPath = false;
    if (restAnkle >= 0.0f && limbs[0] >= 0 && limbs[1] >= 0 && limbs[2] >= 0 && limbs[3] >= 0) {
        // Where the hands hold: the height they rest at, near the top.
        std::vector<float> rests;
        const int n = static_cast<int>(track.size());
        for (int h = 0; h < 2; ++h) {
            const std::vector<glm::vec3> hand = set.boneTrack(model, limbs[h], clip, n);
            for (int i = 1; i + 1 < n; ++i) {
                const float vy = (hand[khy::toIndex(i + 1)].y - hand[static_cast<size_t>(i - 1)].y) * 0.5f * static_cast<float>(n - 1) / len;
                if (std::abs(vy) < 0.3f && std::abs(hand[static_cast<size_t>(i)].y - down) < 0.25f) rests.push_back(hand[static_cast<size_t>(i)].y);
            }
        }
        {
            // A clip whose hands push off as they land (never rest) still
            // holds the edge: the top is `down` up, the wrists just above it.
            float edgeY = down + 0.05f;
            if (!rests.empty()) {
                std::nth_element(rests.begin(), rests.begin() + static_cast<long>(rests.size() / 2), rests.end());
                edgeY = rests[rests.size() / 2];
            }
            WarpTrack contact = a.warp;
            if (bakeContactPath(contact, set, model, clip, pelvisBone, limbs, restAnkle, down + restAnkle, edgeY)) {
                float firstHand = len, firstTop = len * 0.6f;
                bool top = false;
                for (const WarpContact& c : contact.contacts) {
                    if (c.limb <= WarpHandR) firstHand = std::min(firstHand, c.start);
                    else if (contact.at(c.start).y + c.offset.y > 0.5f * down && (!top || c.start < firstTop)) {
                        firstTop = c.start;
                        top = true;
                    }
                }
                // Forward: an in-place clip has no travel of its own, and the
                // contacts alone let the feet and knees go into the wall.
                // The body stays in front of the face while a foot is below
                // the top (where the clip's hands say the edge is), and goes
                // in, to where its feet end on the top, as they come up.
                const WarpContact* hand = nullptr;
                for (const WarpContact& c : contact.contacts)
                    if (c.limb <= WarpHandR && (!hand || c.start < hand->start)) hand = &c;
                if (hand) {
                    const float face = contact.at(hand->start).z + hand->offset.z - 0.08f; // the wrists hold 8 cm in from the face
                    const int frames = static_cast<int>(contact.path.size());
                    glm::vec3 fwdM = modelForward(model);
                    fwdM.y = 0.0f;
                    fwdM = glm::length(fwdM) > 1e-4f ? glm::normalize(fwdM) : glm::vec3(0, 0, 1);
                    const std::vector<glm::vec3> footL = set.boneTrack(model, limbs[2], clip, frames), footR = set.boneTrack(model, limbs[3], clip, frames);
                    auto ahead = [&](const std::vector<glm::vec3>& f, int i, float& y) {
                        y = f[static_cast<size_t>(i)].y; // clip heights: the floor the clip starts on is 0
                        return glm::dot(f[static_cast<size_t>(i)] - glm::vec3(0.0f), fwdM);
                    };
                    const float toe = 0.1f; // ankle to toe tip (a toe may touch the wall)
                    // Where it ends: in far enough that both feet are on the top.
                    float endIn = contact.path.back().z;
                    {
                        float yl = 0.0f, yr = 0.0f;
                        const float rear = std::min(ahead(footL, frames - 1, yl), ahead(footR, frames - 1, yr));
                        endIn = std::max(endIn, face + 0.08f - rear); // the rear ankle a heel's length onto the top
                    }
                    std::vector<float> f(static_cast<size_t>(frames));
                    for (int i = 0; i < frames; ++i) {
                        float bound = endIn;
                        for (const std::vector<glm::vec3>* foot : { &footL, &footR }) {
                            float y = 0.0f;
                            const float off = ahead(*foot, i, y); // the played foot's forward offset (no travel across)
                            if (y < down + restAnkle - 0.03f) bound = std::min(bound, face - toe - off);
                        }
                        f[static_cast<size_t>(i)] = bound;
                    }
                    // Smoothed (no jerks), then the bound again: never into the wall.
                    std::vector<float> g = f;
                    for (int i = 0; i < frames; ++i) {
                        float sum = 0.0f;
                        int cnt = 0;
                        for (int k = std::max(0, i - 3); k <= std::min(frames - 1, i + 3); ++k, ++cnt) sum += f[static_cast<size_t>(k)];
                        g[static_cast<size_t>(i)] = std::min(sum / static_cast<float>(cnt), f[static_cast<size_t>(i)]);
                    }
                    // It starts where the body is: a start offset (braced toes
                    // touching the wall) fades out over the first fifth.
                    for (int i = 0; i < frames; ++i) {
                        const float u = std::clamp(static_cast<float>(i) / (0.2f * static_cast<float>(frames - 1)), 0.0f, 1.0f);
                        contact.path[static_cast<size_t>(i)].z = g[static_cast<size_t>(i)] - g[0] * (1.0f - u * u * (3.0f - 2.0f * u));
                    }
                }
                contact.windows.clear();
                if (firstHand > 0.05f) contact.windows.push_back({ "frontLedge", 0.0f, firstHand });
                contact.windows.push_back({ "top", std::max(firstTop, contact.windows.empty() ? 0.0f : firstHand), len });
                a.warp = std::move(contact);
                a.follow = MantleFollow::Warp;
                contactPath = true;
            }
        }
    }
    if (makeInPlace && contactPath) {
        // Only the feet's rise is the body's (the path's up): the rest of
        // the clip's movement stays in it, so hands and feet keep their
        // heights against the edge and the top.
        const WarpTrack& w = a.warp;
        set.moveBone(model, pelvisBone, clip, [&w](const glm::vec3& at, const glm::vec3&, float t) { return at - glm::vec3(0.0f, w.at(t).y, 0.0f); });
    } else if (makeInPlace) {
        set.removeTravel(model, pelvisBone, clip);
    }
    out.ok = true;
    return out;
}

} // namespace khy
