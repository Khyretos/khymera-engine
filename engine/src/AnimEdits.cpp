// Clip edits kept beside a model file: trims, bone fixes and the events placed on a clip's frames.
// Events learned from (ideas only, no code copied): Unity's Animation Events
// (https://docs.unity3d.com/Manual/script-AnimationWindowEvent.html) and Godot's method tracks on an Animation
// (https://docs.godotengine.org/en/stable/tutorials/animation/animation_track_types.html).
#include "khy/Isolation.h"
#include "khy/AnimEdits.h"

#include "khy/AnimRig.h"
#include "khy/ModelAsset.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <memory>
#include <system_error>
#include <utility>

namespace khy {
namespace {

float smooth(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

// 0 outside [from - easeIn, to + easeOut], 1 inside [from, to], a smooth step between.
float rangeWeight(float x, float from, float to, float easeIn, float easeOut) {
    if (to < from) std::swap(from, to);
    if (x >= from && x <= to) return 1.0f;
    if (x < from) return easeIn > 0.0f ? smooth((x - (from - easeIn)) / easeIn) : 0.0f;
    return easeOut > 0.0f ? smooth(1.0f - (x - to) / easeOut) : 0.0f;
}

float degreesOf(const glm::quat& q) { return glm::degrees(2.0f * std::acos(std::clamp(std::abs(q.w), 0.0f, 1.0f))); }

glm::quat restRotation(const glm::mat4& m) {
    glm::mat3 r(m);
    for (int c = 0; c < 3; ++c) {
        const float l = glm::length(r[c]);
        if (l > 1e-8f) r[c] /= l;
    }
    return glm::normalize(glm::quat_cast(r));
}

// delta = swing * twist, twist about `a`.
void swingTwist(const glm::quat& delta, const glm::vec3& a, glm::quat& swing, glm::quat& twist) {
    const glm::vec3 v(delta.x, delta.y, delta.z);
    const glm::vec3 p = a * glm::dot(v, a);
    twist = glm::quat(delta.w, p.x, p.y, p.z);
    const float len = glm::length(twist);
    twist = len > 1e-7f ? twist / len : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    swing = glm::normalize(delta * glm::inverse(twist));
}

glm::quat deltaOf(const glm::quat& rest, const glm::quat& now) {
    glm::quat d = glm::normalize(glm::inverse(rest) * now);
    if (d.w < 0.0f) d = -d;
    return d;
}

bool endsWithSide(const std::string& c) { return c.size() > 2 && (c.ends_with("_l") || c.ends_with("_r")); }

nlohmann::json vec(const glm::vec3& v) { return nlohmann::json::array({ v.x, v.y, v.z }); }
glm::vec3 vecOf(const nlohmann::json& j) {
    glm::vec3 v(0.0f);
    if (j.is_array())
        for (size_t i = 0; i < 3 && i < j.size(); ++i)
            if (j[i].is_number()) v[int(i)] = j[i].get<float>();
    return v;
}

} // namespace

float BoneFix::weight(float frame) const { return rangeWeight(frame, from, to, easeIn, easeOut); }

void ClipEdit::sortEvents() {
    std::stable_sort(events.begin(), events.end(), [](const ClipEventMark& a, const ClipEventMark& b) { return a.frame < b.frame; });
}

bool ClipEdit::changesPose() const {
    if (trimmed()) return true;
    return std::any_of(fixes.begin(), fixes.end(), [](const BoneFix& f) { return f.enabled && (f.turn != glm::vec3(0.0f) || f.move != glm::vec3(0.0f)); });
}

const ClipEdit* AnimEdits::clip(const std::string& name) const {
    const auto it = clips.find(name);
    return it == clips.end() ? nullptr : &it->second;
}

JointLimit AnimEdits::limit(const std::string& bone) const {
    const auto it = limits.find(bone);
    return it == limits.end() ? defaultJointLimit(bone) : it->second;
}

bool AnimEdits::operator==(const AnimEdits& o) const { return toJson() == o.toJson(); }

bool applyWarpEdit(WarpTrack& track, const ClipEdit& edit) {
    const float rate = track.sampleRate > 0.0f ? track.sampleRate : 30.0f;
    const float last = track.duration();
    bool changed = false;
    for (const WarpSpan& w : edit.warpWindows) {
        const float start = std::clamp(w.from / rate, 0.0f, last), end = std::clamp(w.to / rate, start, last);
        auto it = std::find_if(track.windows.begin(), track.windows.end(), [&](const WarpWindow& x) { return x.target == w.name; });
        if (it == track.windows.end()) {
            track.windows.push_back({ w.name, start, end });
        } else {
            it->start = start;
            it->end = end;
        }
        changed = true;
    }
    if (changed)
        std::sort(track.windows.begin(), track.windows.end(), [](const WarpWindow& a, const WarpWindow& b) { return a.start < b.start; });
    static const char* limbs[] = { "handL", "handR", "footL", "footR" };
    for (const WarpSpan& w : edit.warpContacts) {
        const auto named = std::find_if(std::begin(limbs), std::end(limbs), [&](const char* n) { return w.name == n; });
        if (named == std::end(limbs)) continue;
        const auto limb = static_cast<uint8_t>(named - std::begin(limbs));
        int seen = 0;
        for (WarpContact& k : track.contacts) {
            if (k.limb != limb || seen++ != w.index) continue;
            k.start = std::clamp(w.from / rate, 0.0f, last);
            k.end = std::clamp(w.to / rate, k.start, last);
            changed = true;
            break;
        }
    }
    return changed;
}

std::shared_ptr<const WarpTrack> editedWarp(const std::shared_ptr<const WarpTrack>& baked, const AnimEdits* edits) {
    const ClipEdit* e = baked && edits ? edits->clip(baked->clip) : nullptr;
    if (!e || (e->warpWindows.empty() && e->warpContacts.empty())) return baked;
    auto copy = std::make_shared<WarpTrack>(*baked);
    applyWarpEdit(*copy, *e);
    return copy;
}

std::string AnimEdits::toJson() const {
    nlohmann::json doc;
    doc["version"] = 1;
    nlohmann::json cs = nlohmann::json::object();
    for (const auto& [name, e] : clips) {
        if (e.empty()) continue;
        nlohmann::json c = nlohmann::json::object();
        if (e.trimmed()) c["trim"] = nlohmann::json::array({ e.trimStart, e.trimEnd });
        if (!e.marks.empty()) {
            nlohmann::json ms = nlohmann::json::array();
            for (const ClipMark& m : e.marks) {
                nlohmann::json j{ { "frame", m.frame }, { "text", m.text } };
                if (m.problem) j["problem"] = true;
                ms.push_back(std::move(j));
            }
            c["marks"] = std::move(ms);
        }
        if (!e.fixes.empty()) {
            nlohmann::json fs = nlohmann::json::array();
            for (const BoneFix& f : e.fixes) {
                nlohmann::json j{ { "bone", f.bone }, { "from", f.from }, { "to", f.to }, { "easeIn", f.easeIn }, { "easeOut", f.easeOut } };
                j["turn"] = vec(f.turn);
                if (f.move != glm::vec3(0.0f)) j["move"] = vec(f.move);
                if (!f.enabled) j["on"] = false;
                if (!f.note.empty()) j["note"] = f.note;
                fs.push_back(std::move(j));
            }
            c["fixes"] = std::move(fs);
        }
        auto spans = [](const std::vector<WarpSpan>& list, bool contacts) {
            nlohmann::json a = nlohmann::json::array();
            for (const WarpSpan& w : list) {
                nlohmann::json j{ { "name", w.name }, { "from", w.from }, { "to", w.to } };
                if (contacts && w.index != 0) j["index"] = w.index;
                a.push_back(std::move(j));
            }
            return a;
        };
        if (!e.warpWindows.empty()) c["warpWindows"] = spans(e.warpWindows, false);
        if (!e.warpContacts.empty()) c["warpContacts"] = spans(e.warpContacts, true);
        if (!e.events.empty()) {
            nlohmann::json es = nlohmann::json::array();
            for (const ClipEventMark& v : e.events) es.push_back(nlohmann::json{ { "frame", v.frame }, { "name", v.name } });
            c["events"] = std::move(es);
        }
        cs[name] = std::move(c);
    }
    doc["clips"] = std::move(cs);
    nlohmann::json ls = nlohmann::json::object();
    for (const auto& [bone, l] : limits) {
        nlohmann::json j{ { "swing", l.swing }, { "twist", l.twist } };
        if (l.enforce) j["enforce"] = true;
        ls[bone] = std::move(j);
    }
    doc["limits"] = std::move(ls);
    return doc.dump(2) + "\n";
}

bool AnimEdits::fromJson(const std::string& text, std::string* error) {
    const nlohmann::json doc = nlohmann::json::parse(text, nullptr, false);
    if (!doc.is_object()) {
        if (error) *error = "not a JSON object";
        return false;
    }
    if (doc.value("version", 1) > 1) {
        if (error) *error = "made by a newer engine (version " + std::to_string(doc.value("version", 1)) + ")";
        return false;
    }
    AnimEdits out;
    if (doc.contains("clips") && doc["clips"].is_object()) {
        for (const auto& [name, c] : doc["clips"].items()) {
            if (!c.is_object()) continue;
            ClipEdit e;
            if (c.contains("trim") && c["trim"].is_array() && c["trim"].size() == 2 && c["trim"][0].is_number() && c["trim"][1].is_number()) {
                e.trimStart = std::max(0.0f, c["trim"][0].get<float>());
                e.trimEnd = c["trim"][1].get<float>();
            }
            if (c.contains("marks") && c["marks"].is_array())
                for (const nlohmann::json& m : c["marks"]) {
                    if (!m.is_object()) continue;
                    ClipMark mark;
                    mark.frame = m.value("frame", 0.0f);
                    mark.text = m.value("text", std::string());
                    mark.problem = m.value("problem", false);
                    e.marks.push_back(std::move(mark));
                }
            if (c.contains("events") && c["events"].is_array()) {
                for (const nlohmann::json& v : c["events"]) {
                    if (!v.is_object() || !v.contains("name") || !v["name"].is_string() || v["name"].get<std::string>().empty()) continue;
                    ClipEventMark ev;
                    ev.frame = std::max(0.0f, v.value("frame", 0.0f));
                    ev.name = v["name"].get<std::string>();
                    e.events.push_back(std::move(ev));
                }
                e.sortEvents();
            }
            if (c.contains("fixes") && c["fixes"].is_array())
                for (const nlohmann::json& f : c["fixes"]) {
                    if (!f.is_object() || !f.contains("bone") || !f["bone"].is_string()) continue;
                    BoneFix fix;
                    fix.bone = f["bone"].get<std::string>();
                    fix.from = f.value("from", 0.0f);
                    fix.to = f.value("to", fix.from);
                    fix.easeIn = std::max(0.0f, f.value("easeIn", 3.0f));
                    fix.easeOut = std::max(0.0f, f.value("easeOut", 3.0f));
                    if (f.contains("turn")) fix.turn = vecOf(f["turn"]);
                    if (f.contains("move")) fix.move = vecOf(f["move"]);
                    fix.enabled = f.value("on", true);
                    fix.note = f.value("note", std::string());
                    e.fixes.push_back(std::move(fix));
                }
            const auto spans = [](const nlohmann::json& clip, const char* key, std::vector<WarpSpan>& list) {
                if (!clip.contains(key) || !clip[key].is_array()) return;
                for (const nlohmann::json& w : clip[key]) {
                    if (!w.is_object() || !w.contains("name") || !w["name"].is_string()) continue;
                    WarpSpan span;
                    span.name = w["name"].get<std::string>();
                    span.index = std::max(0, w.value("index", 0));
                    span.from = std::max(0.0f, w.value("from", 0.0f));
                    span.to = std::max(span.from, w.value("to", span.from));
                    list.push_back(std::move(span));
                }
            };
            spans(c, "warpWindows", e.warpWindows);
            spans(c, "warpContacts", e.warpContacts);
            out.clips[name] = std::move(e);
        }
    }
    if (doc.contains("limits") && doc["limits"].is_object())
        for (const auto& [bone, l] : doc["limits"].items()) {
            if (!l.is_object()) continue;
            JointLimit lim;
            lim.swing = std::clamp(l.value("swing", 180.0f), 0.0f, 180.0f);
            lim.twist = std::clamp(l.value("twist", 180.0f), 0.0f, 180.0f);
            lim.enforce = l.value("enforce", false);
            out.limits[bone] = lim;
        }
    *this = std::move(out);
    return true;
}

bool AnimEdits::load(const std::filesystem::path& file, std::string* error) {
    std::error_code ec;
    if (!std::filesystem::exists(file, ec)) {
        *this = AnimEdits{};
        return true;
    }
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        if (error) *error = file.string() + ": can't be read";
        return false;
    }
    std::stringstream ss;
    ss << in.rdbuf();
    std::string why;
    if (!fromJson(ss.str(), &why)) {
        if (error) *error = file.string() + ": " + why;
        return false;
    }
    return true;
}

bool AnimEdits::save(const std::filesystem::path& file, std::string* error) const {
    // Written next to it first, then moved over it: a crash halfway leaves the old one.
    const std::filesystem::path tmp = file.string() + ".tmp";
    {
        khy::isolation::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) {
            if (error) *error = tmp.string() + ": can't be written";
            return false;
        }
        out << toJson();
        if (!out) {
            if (error) *error = tmp.string() + ": writing failed";
            return false;
        }
    }
    std::error_code ec;
    khy::isolation::rename(tmp, file, ec);
    if (ec) {
        if (error) *error = file.string() + ": " + ec.message();
        std::filesystem::remove(tmp, ec);
        return false;
    }
    return true;
}

JointLimit defaultJointLimit(const std::string& boneName) {
    const std::string c = canonicalBoneName(boneName);
    auto is = [&](const char* part) { return c.rfind(part, 0) == 0; };
    auto lim = [](float swing, float twist) {
        JointLimit l;
        l.swing = swing;
        l.twist = twist;
        return l;
    };
    if (!isHumanBoneName(c) || is("root") || is("pelvis")) return lim(180.0f, 180.0f);
    if (is("spine")) return lim(50.0f, 70.0f);
    if (is("neck")) return lim(60.0f, 70.0f);
    if (is("head")) return lim(60.0f, 80.0f);
    if (is("clavicle")) return lim(40.0f, 35.0f);
    if (is("upperarm")) return lim(150.0f, 110.0f);
    if (is("lowerarm")) return lim(160.0f, 120.0f);
    if (is("hand")) return lim(95.0f, 110.0f);
    if (is("thigh")) return lim(155.0f, 70.0f);
    if (is("calf")) return lim(160.0f, 60.0f);
    if (is("foot")) return lim(95.0f, 45.0f);
    if (is("ball")) return lim(80.0f, 30.0f);
    if (is("thumb") || is("index") || is("middle") || is("ring") || is("pinky")) return lim(110.0f, 60.0f);
    return lim(180.0f, 180.0f);
}

glm::vec3 boneAxis(const ModelData& rig, int bone) {
    if (bone < 0 || size_t(bone) >= rig.bones.size()) return glm::vec3(0.0f, 1.0f, 0.0f);
    // Towards a child: on the body's middle line one in the middle (the spine's next, not a collarbone), else the first.
    const bool middle = !endsWithSide(canonicalBoneName(rig.bones[size_t(bone)].name));
    int child = -1;
    for (size_t b = 0; b < rig.bones.size(); ++b) {
        if (rig.bones[b].parent != bone) continue;
        if (glm::length(glm::vec3(rig.bones[b].localRest[3])) < 1e-6f) continue;
        if (child < 0) child = int(b);
        if (middle && !endsWithSide(canonicalBoneName(rig.bones[b].name))) {
            child = int(b);
            break;
        }
    }
    if (child >= 0) return glm::normalize(glm::vec3(rig.bones[size_t(child)].localRest[3]));
    // No child: on the way it came from its parent.
    const glm::mat4& m = rig.bones[size_t(bone)].localRest;
    const glm::vec3 t(m[3]);
    if (glm::length(t) > 1e-6f) {
        const glm::vec3 own = glm::inverse(restRotation(m)) * t;
        if (glm::length(own) > 1e-6f) return glm::normalize(own);
    }
    return glm::vec3(0.0f, 1.0f, 0.0f);
}

JointAngles jointAngles(const glm::quat& rest, const glm::quat& now, const glm::vec3& axis) {
    glm::quat swing, twist;
    swingTwist(deltaOf(rest, now), glm::normalize(axis), swing, twist);
    return JointAngles{ degreesOf(swing), degreesOf(twist) };
}

glm::quat clampJoint(const glm::quat& rest, const glm::quat& now, const glm::vec3& axis, const JointLimit& limit) {
    const glm::vec3 a = glm::normalize(axis);
    glm::quat swing, twist;
    swingTwist(deltaOf(rest, now), a, swing, twist);
    bool changed = false;
    if (degreesOf(swing) > limit.swing) {
        if (swing.w < 0.0f) swing = -swing;
        const glm::vec3 v(swing.x, swing.y, swing.z);
        if (glm::length(v) > 1e-7f) swing = glm::angleAxis(glm::radians(limit.swing), glm::normalize(v));
        changed = true;
    }
    // Twist with its sign: about +a or -a.
    if (twist.w < 0.0f) twist = -twist;
    const float signedTwist = glm::degrees(2.0f * std::atan2(glm::dot(glm::vec3(twist.x, twist.y, twist.z), a), twist.w));
    if (std::abs(signedTwist) > limit.twist) {
        twist = glm::angleAxis(glm::radians(std::copysign(limit.twist, signedTwist)), a);
        changed = true;
    }
    return changed ? glm::normalize(rest * swing * twist) : now;
}

void ClipLayer::Mirror::apply(Pose& pose) const {
    const size_t n = std::min(pose.size(), partner.size());
    std::vector<glm::mat4> world(n), mirrored(n);
    for (size_t b = 0; b < n; ++b) {
        const BoneTRS& x = pose[b];
        const glm::mat4 local = glm::translate(glm::mat4(1.0f), x.t) * glm::mat4_cast(x.r) * glm::scale(glm::mat4(1.0f), x.s);
        world[b] = parent[b] >= 0 ? world[size_t(parent[b])] * local : local;
    }
    for (size_t b = 0; b < n; ++b) {
        const size_t q = size_t(partner[b]) < n ? size_t(partner[b]) : b;
        mirrored[b] = reflect * (world[q] * restInv[q]) * reflect * rest[b]; // as khy::mirrorAnimation
    }
    for (size_t b = 0; b < n; ++b) {
        const glm::mat4 local = parent[b] >= 0 ? glm::inverse(mirrored[size_t(parent[b])]) * mirrored[b] : mirrored[b];
        BoneTRS& x = pose[b];
        x.t = glm::vec3(local[3]);
        x.s = glm::vec3(glm::length(glm::vec3(local[0])), glm::length(glm::vec3(local[1])), glm::length(glm::vec3(local[2])));
        const glm::mat3 m(glm::vec3(local[0]) / x.s.x, glm::vec3(local[1]) / x.s.y, glm::vec3(local[2]) / x.s.z);
        x.r = glm::normalize(glm::quat_cast(m));
    }
}

void ClipLayer::apply(float time, Pose& pose) const {
    if (mirror && !fixes.empty()) mirror->apply(pose); // back to the clip the fixes were made on
    for (const Fix& f : fixes) {
        if (f.bone < 0 || size_t(f.bone) >= pose.size()) continue;
        const float w = rangeWeight(time, f.from, f.to, f.easeIn, f.easeOut);
        if (w <= 0.0f) continue;
        BoneTRS& b = pose[size_t(f.bone)];
        b.r = glm::normalize(b.r * glm::slerp(glm::quat(1.0f, 0.0f, 0.0f, 0.0f), f.turn, w));
        b.t += f.move * w;
    }
    if (mirror && !fixes.empty()) mirror->apply(pose); // and mirrored again
}

void LimitLayer::apply(Pose& pose) const {
    for (const Held& h : held)
        if (h.bone >= 0 && size_t(h.bone) < pose.size()) pose[size_t(h.bone)].r = clampJoint(h.rest, pose[size_t(h.bone)].r, h.axis, h.limit);
}

std::shared_ptr<const ClipLayer> makeClipLayer(const ModelData& rig, const ClipEdit& edit, float sampleRate, float duration) {
    const float rate = sampleRate > 0.0f ? sampleRate : 30.0f;
    auto layer = std::make_shared<ClipLayer>();
    if (edit.trimmed() && duration > 0.0f) {
        const float start = std::clamp(edit.trimStart / rate, 0.0f, duration);
        const float end = edit.trimEnd < 0.0f ? duration : std::clamp(edit.trimEnd / rate, 0.0f, duration);
        if (end - start > 0.5f / rate) {
            layer->trimStart = start;
            layer->trimEnd = end;
        }
    }
    for (const BoneFix& f : edit.fixes) {
        if (!f.enabled || (f.turn == glm::vec3(0.0f) && f.move == glm::vec3(0.0f))) continue;
        const int bone = rig.findBone(f.bone);
        if (bone < 0) continue;
        ClipLayer::Fix x;
        x.bone = bone;
        x.from = std::min(f.from, f.to) / rate;
        x.to = std::max(f.from, f.to) / rate;
        x.easeIn = f.easeIn / rate;
        x.easeOut = f.easeOut / rate;
        x.turn = glm::normalize(glm::quat(glm::radians(f.turn)));
        x.move = f.move;
        layer->fixes.push_back(x);
    }
    if (duration > 0.0f) {
        const float from = layer->trimmed() ? layer->trimStart : 0.0f, to = layer->trimmed() ? layer->trimEnd : duration;
        for (const ClipEventMark& v : edit.events) {
            const float at = std::clamp(v.frame / rate, 0.0f, duration);
            if (at >= from && at <= to && to > from) addAnimEvent(layer->events, (at - from) / (to - from), v.name);
        }
    }
    if (!layer->trimmed() && layer->fixes.empty() && layer->events.empty()) return nullptr;
    return layer;
}

std::shared_ptr<const ClipLayer> makeMirroredClipLayer(const ModelData& rig, const ClipEdit& edit, float sampleRate, float duration) {
    std::shared_ptr<const ClipLayer> plain = makeClipLayer(rig, edit, sampleRate, duration);
    if (!plain || plain->fixes.empty()) return plain;
    auto layer = std::make_shared<ClipLayer>(*plain);
    auto m = std::make_shared<ClipLayer::Mirror>();
    const size_t n = rig.bones.size();
    m->partner = mirrorBones(rig);
    m->parent.resize(n);
    m->rest.resize(n);
    m->restInv.resize(n);
    for (size_t b = 0; b < n; ++b) {
        const int p = rig.bones[b].parent;
        m->parent[b] = p;
        m->rest[b] = p >= 0 ? m->rest[size_t(p)] * rig.bones[b].localRest : rig.bones[b].localRest;
        m->restInv[b] = glm::inverse(m->rest[b]);
    }
    const glm::vec3 side = glm::normalize(glm::cross(glm::vec3(0, 1, 0), modelForward(rig)));
    for (int c = 0; c < 3; ++c)
        for (int r = 0; r < 3; ++r) m->reflect[c][r] -= 2.0f * side[c] * side[r];
    layer->mirror = std::move(m);
    return layer;
}

std::shared_ptr<const LimitLayer> makeLimitLayer(const ModelData& rig, const AnimEdits& edits) {
    auto layer = std::make_shared<LimitLayer>();
    for (const auto& [name, l] : edits.limits) {
        if (!l.enforce || (l.swing >= 180.0f && l.twist >= 180.0f)) continue;
        const int bone = rig.findBone(name);
        if (bone < 0) continue;
        LimitLayer::Held h;
        h.bone = bone;
        h.rest = restRotation(rig.bones[size_t(bone)].localRest);
        h.axis = boneAxis(rig, bone);
        h.limit = l;
        layer->held.push_back(h);
    }
    if (layer->held.empty()) return nullptr;
    return layer;
}

size_t applyAnimEdits(AnimationSet& set, const ModelData& rig, const AnimEdits& edits) {
    size_t layered = 0;
    for (size_t i = 0; i < set.clipCount(); ++i) {
        const int c = int(i);
        const std::string& name = set.clipName(c);
        const ClipEdit* e = edits.clip(name);
        std::shared_ptr<const ClipLayer> layer = e ? makeClipLayer(rig, *e, set.sampleRate(c), set.fullDuration(c)) : nullptr;
        if (!e) // a mirrored clip without edits of its own: those of the clip it mirrors, mirrored
            for (const ModelAnimation& a : rig.animations)
                if (a.name == name && !a.mirrorOf.empty()) {
                    if (const ClipEdit* from = edits.clip(a.mirrorOf))
                        layer = makeMirroredClipLayer(rig, *from, set.sampleRate(c), set.fullDuration(c));
                    break;
                }
        if (layer) ++layered;
        set.setClipLayer(c, std::move(layer));
    }
    set.setLimitLayer(makeLimitLayer(rig, edits));
    return layered;
}

std::vector<ClipFinding> checkClip(const AnimationSet& set, const ModelData& rig, int clip, const AnimEdits& edits, const CheckOptions& options) {
    std::vector<ClipFinding> out;
    if (clip < 0 || size_t(clip) >= set.clipCount()) return out;
    const size_t bones = std::min(set.boneCount(), rig.bones.size());
    if (bones == 0) return out;
    const float rate = set.sampleRate(clip);
    const int last = std::max(0, int(std::floor(set.duration(clip) * rate + 0.5f)));
    std::vector<Pose> poses(size_t(last) + 1);
    for (int f = 0; f <= last; ++f) set.sample(clip, std::min(float(f) / rate, set.duration(clip)), false, poses[size_t(f)], AnimationSet::Layers::NoLimits);

    // Past a limit: per bone, runs of frames, each reported at its worst.
    const Pose& rest = set.restPose();
    for (size_t b = 0; b < bones; ++b) {
        const JointLimit lim = edits.limit(rig.bones[b].name);
        if (lim.swing >= 180.0f && lim.twist >= 180.0f) continue;
        const glm::vec3 axis = boneAxis(rig, int(b));
        ClipFinding run;
        bool inRun = false;
        auto flush = [&] {
            if (inRun) out.push_back(run);
            inRun = false;
        };
        for (int f = 0; f <= last; ++f) {
            const JointAngles a = jointAngles(rest[b].r, poses[size_t(f)][b].r, axis);
            const float overSwing = a.swing - lim.swing, overTwist = a.twist - lim.twist;
            const float over = std::max(overSwing, overTwist);
            if (over <= 0.5f) {
                flush();
                continue;
            }
            if (inRun && options.mergeRuns) {
                if (over > run.amount) {
                    run.frame = f;
                    run.amount = over;
                    run.twist = overTwist > overSwing;
                }
                continue;
            }
            flush();
            run = ClipFinding{ ClipFinding::Kind::Limit, f, int(b), over, overTwist > overSwing, lim.enforce };
            inRun = true;
            if (!options.mergeRuns) flush();
        }
        flush();
    }

    // Jumps: a bone turning far more in one frame than in the frames either side.
    if (last >= 2) {
        const float threshold = options.jumpDegrees * (30.0f / std::max(rate, 1.0f));
        const int steps = last; // step s goes from frame s-1 to s (s = 1..last); step 0 is the seam, last -> 0
        std::vector<float> d(size_t(steps) + 1);
        for (size_t b = 0; b < bones; ++b) {
            for (int s = 0; s <= steps; ++s) {
                const glm::quat& q0 = poses[size_t(s == 0 ? last : s - 1)][b].r;
                const glm::quat& q1 = poses[size_t(s)][b].r;
                d[size_t(s)] = degreesOf(glm::normalize(glm::inverse(q0) * q1));
            }
            const bool seam = options.loop;
            for (int s = seam ? 0 : 1; s <= steps; ++s) {
                const float here = d[size_t(s)];
                if (here < threshold) continue;
                auto at = [&](int i) -> float {
                    if (i < 0) i = seam ? steps : -1;
                    if (i > steps) i = seam ? 0 : -1;
                    if (i == 0 && !seam) return 0.0f;
                    return i < 0 ? 0.0f : d[size_t(i)];
                };
                const float around = std::max(at(s - 1), at(s + 1));
                if (here <= options.jumpRatio * around) continue;
                out.push_back(ClipFinding{ ClipFinding::Kind::Jump, s, int(b), here, false, false });
            }
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const ClipFinding& a, const ClipFinding& b) { return a.frame != b.frame ? a.frame < b.frame : a.bone < b.bone; });
    return out;
}

glm::vec3 turnAfter(const glm::vec3& turnDegrees, const glm::quat& delta) {
    // The fix is applied as clip * quat(turn) (AnimEdits::layer), so a turn about the bone's own axes multiplies on the right.
    const glm::quat q = glm::normalize(glm::quat(glm::radians(turnDegrees)) * delta);
    glm::vec3 d = glm::degrees(glm::eulerAngles(q));
    for (int k = 0; k < 3; ++k)
        if (std::abs(d[k]) < 1e-4f) d[k] = 0.0f; // no -0.0 in the file
    return d;
}

} // namespace khy
