#include "khy/Interactions.h"
#include "khy/Isolation.h"
#include "khy/Uuid.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#ifndef GLM_ENABLE_EXPERIMENTAL
#define GLM_ENABLE_EXPERIMENTAL
#endif
#include <glm/gtx/euler_angles.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <optional>
#include <sstream>
#include <system_error>
#include <utility>

namespace khy::interact {

glm::vec3 turnOfFrame(glm::mat4 m) {
    for (int c = 0; c < 3; ++c) {
        const float len = glm::length(glm::vec3(m[c]));
        if (len > 1e-6f) m[c] = glm::vec4(glm::vec3(m[c]) / len, 0.0f);
    }
    const glm::vec3 fwd(m[2]);
    return glm::degrees(glm::vec3(std::asin(std::clamp(-fwd.y, -1.0f, 1.0f)), std::atan2(fwd.x, fwd.z), std::atan2(m[0].y, m[1].y)));
}


namespace {
constexpr const char* kKindNames[] = { "grab", "sit", "use", "body", "slot" };
constexpr const char* kHandNames[] = { "power", "pinch", "two_hands", "by_leg", "by_handle", "trigger" };
constexpr const char* kHandsNames[] = { "either", "right", "left", "both" };
constexpr const char* kBodyFormNames[] = { "box", "sphere", "capsule", "convex", "exact" };
static_assert(std::size(kBodyFormNames) == size_t(BodyForm::Count));
static_assert(std::size(kKindNames) == size_t(ShapeKind::Count));
static_assert(std::size(kHandNames) == size_t(Hand::Count));
static_assert(std::size(kHandsNames) == size_t(Hands::Count));

template <size_t N, typename E>
bool fromNames(const char* const (&names)[N], const std::string& name, E& out) {
    for (size_t i = 0; i < N; ++i)
        if (name == names[i]) {
            out = E(i);
            return true;
        }
    return false;
}

glm::vec3 vec3Of(const nlohmann::json& j, const char* key, glm::vec3 fallback) {
    const auto it = j.find(key);
    if (it == j.end() || !it->is_array() || it->size() != 3) return fallback;
    for (const auto& v : *it)
        if (!v.is_number()) return fallback;
    return { (*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>() };
}
// Rounded to 4 decimals as a double: a float written as is came out as float noise (0.018 -> 0.017999999225139618).
double tidy(float v) { return std::round(double(v) * 10000.0) / 10000.0; }
// {"a": 1, "b": [1, 2]}: an object or list on one line with a space after each comma and colon.
std::string oneLine(const nlohmann::ordered_json& j) {
    if (j.is_object()) {
        std::string s = "{ ";
        bool first = true;
        for (auto it = j.begin(); it != j.end(); ++it) {
            s += (first ? "" : ", ") + nlohmann::ordered_json(it.key()).dump() + ": " + oneLine(it.value());
            first = false;
        }
        return s + " }";
    }
    if (j.is_array()) {
        std::string s = "[";
        for (size_t i = 0; i < j.size(); ++i) s += (i ? ", " : "") + oneLine(j[i]);
        return s + "]";
    }
    if (j.is_number_float()) { // whole numbers as people write them: 0 and -90, not 0.0 and -90.0
        const double v = j.get<double>();
        if (v == std::trunc(v) && std::abs(v) < 1e9) return std::to_string(static_cast<long long>(v));
    }
    return j.dump(-1, ' ', false, nlohmann::ordered_json::error_handler_t::replace);
}
nlohmann::ordered_json arrayOf(const glm::vec3& v) { return nlohmann::ordered_json::array({ tidy(v.x), tidy(v.y), tidy(v.z) }); }
// "carry" and "worn": only the fields set are read and written.
bool readBool(const nlohmann::json& j, const char* key, std::optional<bool>& out, std::string& err) {
    const auto it = j.find(key);
    if (it == j.end()) return true;
    if (!it->is_boolean()) {
        err = std::string("\"") + key + "\" is not true or false";
        return false;
    }
    out = it->get<bool>();
    return true;
}
bool readNumber(const nlohmann::json& j, const char* key, std::optional<float>& out, float lo, float hi, std::string& err) {
    const auto it = j.find(key);
    if (it == j.end()) return true;
    if (!it->is_number() || !std::isfinite(it->get<double>())) {
        err = std::string("\"") + key + "\" is not a number";
        return false;
    }
    out = std::clamp(it->get<float>(), lo, hi);
    return true;
}
bool readCarry(const nlohmann::json& j, Carry& c, std::string& err) {
    std::optional<bool> left;
    if (const auto h = j.find("hand"); h != j.end()) {
        if (!h->is_string() || (h->get<std::string>() != "left" && h->get<std::string>() != "right")) {
            err = "\"hand\" is not \"left\" or \"right\"";
            return false;
        }
        left = h->get<std::string>() == "left";
    }
    c.leftHand = left;
    return readBool(j, "low", c.low, err) && readNumber(j, "rest_tilt", c.restTilt, 0.0f, 170.0f, err) &&
           readBool(j, "two_hands", c.twoHands, err) && readNumber(j, "support", c.support, 0.0f, 1.0f, err) &&
           readNumber(j, "kg", c.kg, 0.0f, 500.0f, err);
}
bool readWorn(const nlohmann::json& j, Worn& w, std::string& err) {
    if (const auto s = j.find("slot"); s != j.end()) {
        const std::string v = s->is_string() ? s->get<std::string>() : std::string();
        if (v != "hip_right" && v != "hip_left" && v != "back") {
            err = "\"slot\" is not \"hip_right\", \"hip_left\" or \"back\"";
            return false;
        }
        w.slot = v;
    }
    return readBool(j, "swing", w.swing, err) && readNumber(j, "spring", w.spring, 0.0f, 400.0f, err) &&
           readNumber(j, "damping", w.damping, 0.0f, 50.0f, err) && readNumber(j, "max_angle", w.maxAngle, 0.0f, 90.0f, err) &&
           readNumber(j, "tilt_out", w.tiltOut, -45.0f, 45.0f, err) && readNumber(j, "loop_below_top", w.loopBelowTop, -0.5f, 0.5f, err) &&
           readNumber(j, "out", w.out, -0.3f, 0.3f, err);
}
nlohmann::ordered_json carryJson(const Carry& c) {
    nlohmann::ordered_json j = nlohmann::ordered_json::object();
    if (c.low) j["low"] = *c.low;
    if (c.restTilt) j["rest_tilt"] = tidy(*c.restTilt);
    if (c.leftHand) j["hand"] = *c.leftHand ? "left" : "right";
    if (c.twoHands) j["two_hands"] = *c.twoHands;
    if (c.support) j["support"] = tidy(*c.support);
    if (c.kg) j["kg"] = tidy(*c.kg);
    return j;
}
nlohmann::ordered_json wornJson(const Worn& w) {
    nlohmann::ordered_json j = nlohmann::ordered_json::object();
    if (w.slot) j["slot"] = *w.slot;
    if (w.swing) j["swing"] = *w.swing;
    if (w.spring) j["spring"] = tidy(*w.spring);
    if (w.damping) j["damping"] = tidy(*w.damping);
    if (w.maxAngle) j["max_angle"] = tidy(*w.maxAngle);
    if (w.tiltOut) j["tilt_out"] = tidy(*w.tiltOut);
    if (w.loopBelowTop) j["loop_below_top"] = tidy(*w.loopBelowTop);
    if (w.out) j["out"] = tidy(*w.out);
    return j;
}
} // namespace

const char* kindName(ShapeKind kind) { return kind < ShapeKind::Count ? kKindNames[size_t(kind)] : "?"; }
bool kindFromName(const std::string& name, ShapeKind& out) { return fromNames(kKindNames, name, out); }
const char* handName(Hand hand) { return hand < Hand::Count ? kHandNames[size_t(hand)] : "?"; }
bool handFromName(const std::string& name, Hand& out) { return fromNames(kHandNames, name, out); }
const char* bodyFormName(BodyForm form) { return form < BodyForm::Count ? kBodyFormNames[size_t(form)] : "?"; }
bool bodyFormFromName(const std::string& name, BodyForm& out) { return fromNames(kBodyFormNames, name, out); }
const char* handsName(Hands hands) { return hands < Hands::Count ? kHandsNames[size_t(hands)] : "?"; }
bool handsFromName(const std::string& name, Hands& out) { return fromNames(kHandsNames, name, out); }

HandLook handLook(Hand hand) {
    switch (hand) {
    case Hand::Pinch: return { 0.25f, true, 1, false, false, "Thumb and index tips meet on it: a coin, a key, a card, a cup's ear." };
    case Hand::TwoHands: return { 0.3f, false, 4, true, false, "Both palms flat on the sides, fingers spread up: a crate, a box, a barrel." };
    case Hand::ByLeg: return { 0.85f, true, 4, false, false, "A fist round a leg or a rung, low, to drag or tip it: a chair, a ladder." };
    case Hand::ByHandle: return { 0.6f, false, 4, false, false, "Fingers hooked through a handle, the thumb free: a bucket, a bag, a lantern's ring." };
    case Hand::Trigger: return { 0.75f, true, 4, false, true, "The index finger stays out along the frame, the other three close round the grip: a pistol, a rifle." };
    default: return { 0.75f, true, 4, false, false, "The whole hand round a handle, the thumb over the fingers: a torch, a sword, a hammer." };
    }
}

std::vector<glm::vec3> ghostFinger(const Shape& s, int finger, const std::vector<GripBlock>& blocks) {
    const HandLook look = handLook(s.hand);
    constexpr float kPiF = 3.14159265358979f;
    const float skin = 0.012f, span = 0.04f, fingerLen = 0.085f;
    const float mirror = s.hands == Hands::Left ? -1.0f : 1.0f;
    const float R = std::max(s.halfSize.x, 0.006f) + skin + std::max(s.fingerRoom, 0.0f);
    const glm::mat4 toItem = s.local();
    auto inBlock = [&](const glm::vec3& v) {
        const glm::vec3 m = glm::vec3(toItem * glm::vec4(v, 1.0f));
        for (const GripBlock& b : blocks)
            if (glm::all(glm::lessThanEqual(glm::abs(m - b.centre), b.half + glm::vec3(0.006f)))) return true;
        return false;
    };
    auto around = [&](float theta, float y) { return glm::vec3(mirror * R * std::sin(theta), y, R * std::cos(theta)); };
    std::vector<glm::vec3> pts;
    if (look.fingers <= 1 || look.mirrored) return pts;
    if (finger < 0) { // the thumb
        if (!look.thumbWraps) return pts;
        const float wrap = std::min(0.6f * kPiF, 0.06f / R);
        pts.push_back({ mirror * -0.06f, span + 0.005f, R });
        for (int k = 0; k <= 6; ++k) {
            pts.push_back(around(-wrap * float(k) / 6.0f, span + 0.012f));
            if (k > 0 && inBlock(pts.back())) break;
        }
        return pts;
    }
    if (finger >= look.fingers) return pts;
    const float y = span * (0.75f - 0.5f * float(finger));
    if (look.indexOut && finger == 0) return { { 0.0f, y, R }, { fingerLen * mirror, y, R + 0.004f } };
    const float wrap = std::min(look.curl * 1.5f * kPiF, fingerLen / R);
    for (int k = 0; k <= 8; ++k) {
        pts.push_back(around(wrap * float(k) / 8.0f, y));
        if (k > 0 && inBlock(pts.back())) break;
    }
    return pts;
}

const char* gripKindName(Hand hand) {
    switch (hand) {
    case Hand::Pinch: return "pinch";
    case Hand::Trigger: return "trigger";
    default: return "power";
    }
}

const std::vector<std::string>& suggestedTags() {
    static const std::vector<std::string> tags = { "interactable", "pickup", "inventory", "garbage", "sittable", "openable", "breakable", "climbable" };
    return tags;
}

const char* impactFormName(ImpactForm form) {
    switch (form) {
    case ImpactForm::Line: return "line";
    case ImpactForm::Disc: return "disc";
    case ImpactForm::Point: break;
    }
    return "point";
}

bool impactFormFromName(const std::string& name, ImpactForm& out) {
    for (const ImpactForm f : { ImpactForm::Point, ImpactForm::Line, ImpactForm::Disc })
        if (name == impactFormName(f)) {
            out = f;
            return true;
        }
    return false;
}

float Shape::impactContactRadius() const {
    if (impactForm != ImpactForm::Line) return impactRadius;
    // The edge's area (length x thickness, the thickness twice the radius) as a circle.
    return std::sqrt(std::max(0.0f, impactLength) * 2.0f * std::max(0.0f, impactRadius) / 3.14159265f);
}

bool impactBlow(const Shape& tool, const std::string& targetMaterial, float thickness, float size, MaterialInfo::Response& out, bool* cuts) {
    const MaterialInfo* target = MaterialLibrary::shared().find(targetMaterial);
    const MaterialInfo* hitter = MaterialLibrary::shared().find(tool.impactMaterial);
    if (!target || !hitter) return false;
    out = MaterialInfo::Response{};
    const bool harder = hitter->compression >= target->compression;
    if (cuts) *cuts = harder;
    if (!harder) return true; // it glances off: a wooden mallet on rock
    MaterialInfo::Impact b;
    b.speed = std::max(0.01f, tool.impactSpeed);
    b.mass = std::max(0.0f, tool.impactImpulse) / b.speed;
    b.radius = std::max(1e-4f, tool.impactContactRadius());
    b.thickness = thickness;
    b.size = size;
    out = target->impact(b);
    return true;
}

glm::mat4 Shape::local() const {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), position);
    m = glm::rotate(m, glm::radians(rotationDegrees.y), glm::vec3(0.0f, 1.0f, 0.0f));
    m = glm::rotate(m, glm::radians(rotationDegrees.x), glm::vec3(1.0f, 0.0f, 0.0f));
    m = glm::rotate(m, glm::radians(rotationDegrees.z), glm::vec3(0.0f, 0.0f, 1.0f));
    return m;
}

Entry ownTagsEntry(const std::vector<std::string>& tags) {
    Entry e;
    e.tags.reserve(tags.size() + 1);
    e.tags.emplace_back(kOwnTagsMarker);
    for (const std::string& t : tags)
        if (t != kOwnTagsMarker) e.tags.push_back(t);
    return e;
}

bool ownTags(const Entry& entry, std::vector<std::string>* out) {
    if (entry.tags.empty() || entry.tags.front() != kOwnTagsMarker) return false;
    if (out) out->assign(entry.tags.begin() + 1, entry.tags.end());
    return true;
}

std::vector<std::string> tagsFor(const Table& table, const std::string& asset, const std::string& copyKey, bool* own) {
    if (own) *own = false;
    std::vector<std::string> tags;
    if (!copyKey.empty())
        if (const Entry* e = table.get("copy:" + copyKey); e && ownTags(*e, &tags)) {
            if (own) *own = true;
            return tags;
        }
    if (const Entry* e = asset.empty() ? nullptr : table.get(asset)) tags = e->tags;
    return tags;
}

bool Entry::hasTag(const std::string& tag) const {
    for (const std::string& t : tags)
        if (t == tag) return true;
    return false;
}

int Entry::find(const std::string& shapeName) const {
    for (size_t i = 0; i < shapes.size(); ++i)
        if (shapes[i].name == shapeName) return int(i);
    return -1;
}

std::string Entry::uniqueName(const std::string& base) const {
    if (find(base) < 0) return base;
    for (int n = 2;; ++n)
        if (const std::string s = base + std::to_string(n); find(s) < 0) return s;
}

const Shape* Entry::firstOf(ShapeKind kind) const {
    for (const Shape& s : shapes)
        if (s.kind == kind) return &s;
    return nullptr;
}

bool inside(const glm::mat4& instance, const Shape& shape, const glm::vec3& worldPoint) {
    const glm::mat4 world = shapeWorld(instance, shape);
    // Into the shape's own axes, the instance's scale kept (a crate scaled 2x has a seat 2x as wide).
    glm::vec3 p = worldPoint - glm::vec3(world[3]);
    glm::vec3 q;
    for (int a = 0; a < 3; ++a) {
        const glm::vec3 axis(world[a]);
        const float len2 = glm::dot(axis, axis);
        q[a] = len2 > 1e-12f ? glm::dot(p, axis) / len2 : 0.0f;
    }
    glm::vec3 h = shape.halfSize;
    if (shape.kind == ShapeKind::Sit && h.y <= 0.0f) { // a plane: from it up to 0.3 m above
        if (q.y < -0.02f || q.y > 0.3f) return false;
        return std::abs(q.x) <= h.x && std::abs(q.z) <= h.z;
    }
    return std::abs(q.x) <= h.x && std::abs(q.y) <= h.y && std::abs(q.z) <= h.z;
}

bool fromJson(const std::string& text, std::map<std::string, Entry>& out, std::string* error) {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    // One shape ("shapes", or a key pose's): `owner` holds the ones read before it (names are unique in it).
    auto readShape = [&](const nlohmann::json& sj, const std::string& where, const Entry& owner, Shape& s) -> bool {
        const std::string kind = sj.value("kind", std::string());
        s.name = sj.value("name", std::string());
        if (!kindFromName(kind, s.kind)) return fail("\"" + where + "\" shape \"" + s.name + "\": unknown kind \"" + kind + "\" (grab, sit, use, body, slot)");
        if (s.name.empty()) s.name = owner.uniqueName(kind);
        if (owner.find(s.name) >= 0) return fail("\"" + where + "\": two shapes are called \"" + s.name + "\"");
        if (s.kind == ShapeKind::Sit) s.halfSize = { 0.22f, 0.0f, 0.22f };
        if (s.kind == ShapeKind::Use) s.halfSize = { 0.4f, 0.9f, 0.3f };
        s.position = vec3Of(sj, "pos", s.position);
        s.rotationDegrees = vec3Of(sj, "rot", s.rotationDegrees);
        s.halfSize = glm::max(vec3Of(sj, "half", s.halfSize), glm::vec3(0.0f));
        if (sj.contains("room")) {
            if (!sj["room"].is_number()) return fail("\"" + where + "\" shape \"" + s.name + "\": \"room\" is not a number of metres");
            s.fingerRoom = std::clamp(sj["room"].get<float>(), 0.0f, 0.05f);
        }
        if (const std::string hand = sj.value("hand", std::string()); !hand.empty() && !handFromName(hand, s.hand))
            return fail("\"" + where + "\" shape \"" + s.name + "\": unknown hand \"" + hand + "\" (power, pinch, two_hands, by_leg, by_handle, trigger)");
        if (const std::string form = sj.value("collider", std::string()); !form.empty()) {
            if (s.kind != ShapeKind::Body) return fail("\"" + where + "\" shape \"" + s.name + "\": \"collider\" is for a body shape only");
            if (!bodyFormFromName(form, s.bodyForm))
                return fail("\"" + where + "\" shape \"" + s.name + "\": unknown collider \"" + form + "\" (box, sphere, capsule, convex, exact)");
        }
        s.bone = sj.value("bone", std::string()); // a slot's bone, or the bone a bone rotation ("bone:<bone>") turns
        if (s.kind == ShapeKind::Sit || s.name == "stand") s.clip = sj.value("clip", std::string()); // the clip a body sits (or stands, "stand") in here
        if (s.kind == ShapeKind::Slot) {
            if (s.bone.empty()) return fail("\"" + where + "\" slot \"" + s.name + "\": no \"bone\" (the bone it rides on, e.g. \"pelvis\")");
            if (const auto fits = sj.find("fits"); fits != sj.end()) {
                if (!fits->is_array()) return fail("\"" + where + "\" slot \"" + s.name + "\": \"fits\" is not a list of tags");
                for (const auto& f : *fits)
                    if (f.is_string()) s.fits.push_back(f.get<std::string>());
            }
        }
        if (const std::string hands = sj.value("hands", std::string()); !hands.empty() && !handsFromName(hands, s.hands))
            return fail("\"" + where + "\" shape \"" + s.name + "\": unknown hands \"" + hands + "\" (either, right, left, both)");
        s.uuid = sj.value("id", std::string());
        s.part = sj.value("part", std::string());
        if (const auto imp = sj.find("impact"); imp != sj.end()) {
            if (!imp->is_object()) return fail("\"" + where + "\" shape \"" + s.name + "\": \"impact\" is { \"impulse\": N s, \"radius\": m }");
            s.impact = true;
            s.impactImpulse = std::max(0.0f, imp->value("impulse", s.impactImpulse));
            s.impactRadius = std::max(0.0f, imp->value("radius", s.impactRadius));
            if (const auto form = imp->find("form"); form != imp->end()) {
                if (!form->is_string() || !impactFormFromName(form->get<std::string>(), s.impactForm))
                    return fail("\"" + where + "\" shape \"" + s.name + "\": \"impact\" \"form\" is \"point\", \"line\" or \"disc\"");
            }
            s.impactLength = std::max(0.0f, imp->value("length", s.impactLength));
            s.impactMaterial = imp->value("material", s.impactMaterial);
            s.impactSpeed = std::max(0.01f, imp->value("speed", s.impactSpeed));
        }
        return true;
    };
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return fail("not a JSON object (asset -> {tags, shapes})");
    std::map<std::string, Entry> entries;
    for (auto it = j.begin(); it != j.end(); ++it) {
        if (it.key().empty() || it.key()[0] == '_') continue; // "_about" and the like: notes for people
        const nlohmann::json& ej = it.value();
        if (!ej.is_object()) return fail("\"" + it.key() + "\" is not an object");
        Entry e;
        if (const auto tags = ej.find("tags"); tags != ej.end()) {
            if (!tags->is_array()) return fail("\"" + it.key() + "\": \"tags\" is not a list");
            for (const auto& t : *tags)
                if (t.is_string() && !t.get<std::string>().empty() && !e.hasTag(t.get<std::string>())) e.tags.push_back(t.get<std::string>());
        }
        if (const auto shapes = ej.find("shapes"); shapes != ej.end()) {
            if (!shapes->is_array()) return fail("\"" + it.key() + "\": \"shapes\" is not a list");
            for (const auto& sj : *shapes) {
                if (!sj.is_object()) return fail("\"" + it.key() + "\": a shape is not an object");
                Shape s;
                if (!readShape(sj, it.key(), e, s)) return false;
                e.shapes.push_back(std::move(s));
            }
        }
        e.forward = vec3Of(ej, "forward", e.forward);
        e.up = vec3Of(ej, "up", e.up);
        if (const auto blocks = ej.find("grip_blocks"); blocks != ej.end()) {
            if (!blocks->is_array()) return fail("\"" + it.key() + "\": \"grip_blocks\" is not a list");
            for (const auto& bj : *blocks) {
                if (!bj.is_object()) return fail("\"" + it.key() + "\": a grip block is not an object");
                GripBlock b;
                b.centre = vec3Of(bj, "pos", b.centre);
                b.half = vec3Of(bj, "half", b.half);
                if (b.half.x <= 0.0f || b.half.y <= 0.0f || b.half.z <= 0.0f) return fail("\"" + it.key() + "\": a grip block's \"half\" sizes must be above 0");
                e.gripBlocks.push_back(b);
            }
        }
        if (const auto parts = ej.find("parts"); parts != ej.end()) {
            if (!parts->is_array()) return fail("\"" + it.key() + "\": \"parts\" is not a list");
            for (const auto& pj : *parts) {
                if (!pj.is_object()) return fail("\"" + it.key() + "\": a part is not an object");
                Part part;
                part.mesh = pj.value("part", std::string());
                if (part.mesh.empty()) return fail("\"" + it.key() + "\": a part has no \"part\" (the mesh part's name)");
                if (!partKindFromName(pj.value("kind", std::string("fixed")), part.kind))
                    return fail("\"" + it.key() + "\" part \"" + part.mesh + "\": unknown kind (fixed, physical, animated)");
                part.pivot = vec3Of(pj, "pivot", part.pivot);
                part.axis = vec3Of(pj, "axis", part.axis);
                if (glm::length(part.axis) < 1e-6f) part.axis = glm::vec3(1.0f, 0.0f, 0.0f);
                part.uuid = pj.value("id", std::string());
                if (!partMotionFromName(pj.value("motion", std::string("none")), part.motion))
                    return fail("\"" + it.key() + "\" part \"" + part.mesh + "\": unknown motion (none, spin, stroke)");
                part.rate = std::max(0.0f, pj.value("rate", 0.0f));
                part.travel = std::max(0.0f, pj.value("travel", 0.0f));
                part.parent = pj.value("parent", std::string());
                e.parts.push_back(std::move(part));
            }
        }
        if (const auto anims = ej.find("anims"); anims != ej.end()) {
            if (!anims->is_array()) return fail("\"" + it.key() + "\": \"anims\" is not a list");
            for (const auto& aj : *anims) {
                if (!aj.is_object()) return fail("\"" + it.key() + "\": an animation is not an object");
                ObjectAnim a;
                a.name = aj.value("name", std::string());
                if (a.name.empty()) return fail("\"" + it.key() + "\": an animation has no \"name\"");
                if (const auto f = aj.find("for"); f != aj.end() && f->is_array())
                    for (const auto& w : *f)
                        if (w.is_string()) a.forWhom.push_back(w.get<std::string>());
                a.pivot = vec3Of(aj, "pivot", a.pivot);
                a.loop = aj.value("loop", false);
                if (const auto keys = aj.find("keys"); keys != aj.end() && keys->is_array())
                    for (const auto& kj : *keys) {
                        if (!kj.is_object()) continue;
                        ObjectKey k;
                        k.time = kj.value("t", 0.0f);
                        k.turnDegrees = vec3Of(kj, "turn", k.turnDegrees);
                        k.move = vec3Of(kj, "move", k.move);
                        if (const auto ps = kj.find("parts"); ps != kj.end() && ps->is_object())
                            for (auto pi = ps->begin(); pi != ps->end(); ++pi)
                                if (pi->is_number()) k.parts[pi.key()] = pi->get<float>();
                        a.keys.push_back(std::move(k));
                    }
                std::sort(a.keys.begin(), a.keys.end(), [](const ObjectKey& x, const ObjectKey& y) { return x.time < y.time; });
                e.anims.push_back(std::move(a));
            }
        }
        if (const auto still = ej.find("still"); still != ej.end()) {
            if (!still->is_array()) return fail("\"" + it.key() + "\": \"still\" is not a list of bone names");
            for (const auto& b : *still)
                if (b.is_string() && !b.get<std::string>().empty()) e.stillBones.push_back(b.get<std::string>());
        }
        if (const auto hp = ej.find("hold_pose"); hp != ej.end()) {
            if (!hp->is_object()) return fail("\"" + it.key() + "\": \"hold_pose\" is not a table of bone turns");
            for (auto bi = hp->begin(); bi != hp->end(); ++bi) {
                if (!bi->is_array() || bi->size() != 3) return fail("\"" + it.key() + "\" hold_pose \"" + bi.key() + "\": not three numbers");
                e.holdPose[bi.key()] = vec3Of(*hp, bi.key().c_str(), glm::vec3(0.0f));
            }
        }
        std::string err;
        if (const auto cj = ej.find("carry"); cj != ej.end()) {
            if (!cj->is_object()) return fail("\"" + it.key() + "\": \"carry\" is not a table");
            if (!readCarry(*cj, e.carry, err)) return fail("\"" + it.key() + "\" carry: " + err);
        }
        if (const auto wj = ej.find("worn"); wj != ej.end()) {
            if (!wj->is_object()) return fail("\"" + it.key() + "\": \"worn\" is not a table");
            if (!readWorn(*wj, e.worn, err)) return fail("\"" + it.key() + "\" worn: " + err);
        }
        if (const auto poses = ej.find("poses"); poses != ej.end()) {
            if (!poses->is_array()) return fail("\"" + it.key() + "\": \"poses\" is not a list of key poses");
            for (const auto& kj : *poses) {
                if (!kj.is_object()) return fail("\"" + it.key() + "\": a key pose is not an object");
                KeyPose k;
                k.name = kj.value("name", std::string());
                if (k.name.empty()) return fail("\"" + it.key() + "\": a key pose has no \"name\"");
                if (e.keyPose(k.name)) return fail("\"" + it.key() + "\": two key poses are called \"" + k.name + "\"");
                k.uuid = kj.value("id", std::string());
                if (const auto ks = kj.find("shapes"); ks != kj.end()) {
                    if (!ks->is_array()) return fail("\"" + it.key() + "\" key pose \"" + k.name + "\": \"shapes\" is not a list");
                    Entry seen;
                    for (const auto& sj : *ks) {
                        if (!sj.is_object()) return fail("\"" + it.key() + "\" key pose \"" + k.name + "\": a shape is not an object");
                        Shape sh;
                        if (!readShape(sj, it.key() + "\" key pose \"" + k.name, seen, sh)) return false;
                        seen.shapes.push_back(sh);
                    }
                    k.shapes = std::move(seen.shapes);
                }
                e.poses.push_back(std::move(k));
            }
        }
        if (const auto vj = ej.find("vehicle"); vj != ej.end()) {
            if (!vj->is_object()) return fail("\"" + it.key() + "\": \"vehicle\" is not an object");
            Vehicle& v = e.vehicle;
            v.seat = vj->value("seat", std::string());
            v.cockpitEye = vec3Of(*vj, "cockpit_eye", v.cockpitEye);
            v.cockpitLook = vec3Of(*vj, "cockpit_look", v.cockpitLook);
            v.chaseOffset = vec3Of(*vj, "chase_offset", v.chaseOffset);
            if (!driveKindFromName(vj->value("drive", std::string("none")), v.drive)) return fail("\"" + it.key() + "\" vehicle: unknown drive (none, tank, car)");
            v.maxSpeed = std::max(0.0f, vj->value("max_speed", v.maxSpeed));
            v.turnRate = std::max(0.0f, vj->value("turn_rate", v.turnRate));
            v.leftInput = vj->value("left_input", v.leftInput);
            v.rightInput = vj->value("right_input", v.rightInput);
            v.throttleInput = vj->value("throttle_input", v.throttleInput);
            v.steerInput = vj->value("steer_input", v.steerInput);
            v.hud = vj->value("hud", true);
            if (const auto cs = vj->find("controls"); cs != vj->end() && cs->is_array())
                for (const auto& cj : *cs) {
                    VehicleControl c;
                    c.name = cj.value("name", std::string());
                    if (c.name.empty()) return fail("\"" + it.key() + "\" vehicle: a control has no \"name\"");
                    c.uuid = cj.value("id", std::string());
                    c.part = cj.value("part", std::string());
                    c.hand = cj.value("hand", std::string());
                    c.input = cj.value("input", std::string());
                    c.minDegrees = cj.value("min", c.minDegrees);
                    c.maxDegrees = cj.value("max", c.maxDegrees);
                    v.controls.push_back(std::move(c));
                }
            if (const auto js = vj->find("joints"); js != vj->end() && js->is_array())
                for (const auto& jj : *js) {
                    VehicleJoint jHere;
                    jHere.name = jj.value("name", std::string());
                    if (jHere.name.empty()) return fail("\"" + it.key() + "\" vehicle: a joint has no \"name\"");
                    jHere.uuid = jj.value("id", std::string());
                    jHere.part = jj.value("part", std::string());
                    jHere.input = jj.value("input", std::string());
                    jHere.minDegrees = jj.value("min", jHere.minDegrees);
                    jHere.maxDegrees = jj.value("max", jHere.maxDegrees);
                    if (jHere.maxDegrees < jHere.minDegrees) std::swap(jHere.minDegrees, jHere.maxDegrees);
                    jHere.speed = std::max(0.0f, jj.value("speed", jHere.speed));
                    jHere.spin = jj.value("spin", false);
                    v.joints.push_back(std::move(jHere));
                }
        }
        entries[it.key()] = std::move(e);
    }
    out = std::move(entries);
    return true;
}

const char* driveKindName(DriveKind kind) {
    switch (kind) {
    case DriveKind::Tank: return "tank";
    case DriveKind::Car: return "car";
    default: return "none";
    }
}

bool driveKindFromName(const std::string& name, DriveKind& out) {
    for (const DriveKind k : { DriveKind::None, DriveKind::Tank, DriveKind::Car })
        if (name == driveKindName(k)) {
            out = k;
            return true;
        }
    return false;
}

const VehicleControl* Vehicle::control(const std::string& nameOrId) const {
    for (const VehicleControl& c : controls)
        if (c.name == nameOrId || (!c.uuid.empty() && c.uuid == nameOrId)) return &c;
    return nullptr;
}

const VehicleJoint* Vehicle::joint(const std::string& nameOrId) const {
    for (const VehicleJoint& j : joints)
        if (j.name == nameOrId || (!j.uuid.empty() && j.uuid == nameOrId)) return &j;
    return nullptr;
}

const char* partKindName(PartKind kind) {
    switch (kind) {
        case PartKind::Physical: return "physical";
        case PartKind::Animated: return "animated";
        default: return "fixed";
    }
}

bool partKindFromName(const std::string& name, PartKind& out) {
    if (name == "fixed") out = PartKind::Fixed;
    else if (name == "physical") out = PartKind::Physical;
    else if (name == "animated") out = PartKind::Animated;
    else return false;
    return true;
}

const Part* Entry::part(const std::string& mesh) const {
    for (const Part& p : parts)
        if (p.mesh == mesh || (!p.uuid.empty() && p.uuid == mesh)) return &p;
    return nullptr;
}

const Shape* Entry::shape(const std::string& nameOrId) const {
    for (const Shape& s : shapes)
        if (s.name == nameOrId || (!s.uuid.empty() && s.uuid == nameOrId)) return &s;
    return nullptr;
}

bool isPosePoint(const std::string& shapeName) {
    static const char* const kPoints[] = { "seat", "stand", "hand_l", "hand_r", "foot_l", "foot_r", "elbow_l", "elbow_r", "knee_l", "knee_r" };
    for (const char* p : kPoints)
        if (shapeName == p) return true;
    return shapeName.rfind(kBoneRotationPrefix, 0) == 0;
}

namespace {
float smoother(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * x * (x * (x * 6.0f - 15.0f) + 10.0f);
}
// Limbs lead (done by 80% of the way), the body follows (starts at 20%).
float limbT(float t) { return smoother(t / 0.8f); }
float bodyT(float t) { return smoother((t - 0.2f) / 0.8f); }
bool isLimbPoint(const std::string& n) {
    return n.rfind("hand_", 0) == 0 || n.rfind("foot_", 0) == 0 || n.rfind("elbow_", 0) == 0 || n.rfind("knee_", 0) == 0;
}
// Shape::local's turn: yaw, then pitch, then roll.
glm::quat shapeTurn(const glm::vec3& deg) {
    const glm::vec3 r = glm::radians(deg);
    return glm::normalize(glm::angleAxis(r.y, glm::vec3(0, 1, 0)) * glm::angleAxis(r.x, glm::vec3(1, 0, 0)) * glm::angleAxis(r.z, glm::vec3(0, 0, 1)));
}
glm::vec3 shapeDegrees(const glm::quat& q) {
    float yaw = 0.0f, pitch = 0.0f, roll = 0.0f;
    glm::extractEulerAngleYXZ(glm::mat4_cast(glm::normalize(q)), yaw, pitch, roll);
    return glm::degrees(glm::vec3(pitch, yaw, roll));
}
float shortAngle(float a, float b, float t) {
    float d = std::fmod(b - a, 360.0f);
    if (d > 180.0f) d -= 360.0f;
    if (d < -180.0f) d += 360.0f;
    return a + d * t;
}
const Shape* poseShape(const KeyPose& k, const std::string& name) {
    for (const Shape& s : k.shapes)
        if (s.name == name) return &s;
    return nullptr;
}
// The point the body stands or sits on in a pose (its upright line goes through it), or null.
const Shape* bodyPoint(const KeyPose& k) {
    if (const Shape* s = poseShape(k, "stand")) return s;
    return poseShape(k, "seat");
}
glm::vec2 flat(const glm::vec3& v) { return { v.x, v.z }; }
} // namespace

KeyPose inBetween(const KeyPose& from, const KeyPose& to, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    const float tl = limbT(t), tb = bodyT(t);
    KeyPose out;
    std::vector<std::string> names;
    for (const KeyPose* k : { &from, &to })
        for (const Shape& s : k->shapes)
            if (std::find(names.begin(), names.end(), s.name) == names.end()) names.push_back(s.name);
    const Shape* bodyA = bodyPoint(from);
    const Shape* bodyB = bodyPoint(to);
    for (const std::string& name : names) {
        const Shape* a = poseShape(from, name);
        const Shape* b = poseShape(to, name);
        const bool limb = isLimbPoint(name);
        const float u = limb ? tl : tb;
        if (!a || !b) {
            // A point only one pose has. Each end is exactly its own pose (BUILD's PC check: the move began with the other
            // pose's elbow point and clipped where the pose alone did not): a bone's turn grows from none or fades to
            // none; another point (a hand, an elbow's pole) is there for the half of the move nearer its pose.
            const Shape& only = a ? *a : *b;
            if (name.rfind(kBoneRotationPrefix, 0) == 0) {
                Shape s = only;
                s.rotationDegrees = only.rotationDegrees * (a ? 1.0f - u : u);
                out.shapes.push_back(s);
            } else if ((a && u < 0.5f) || (b && u >= 0.5f)) {
                out.shapes.push_back(only);
            }
            continue;
        }
        Shape s = u < 0.5f ? *a : *b; // the settings that do not blend (hand, room, clip) switch half way
        s.uuid = u < 0.5f ? a->uuid : b->uuid;
        s.position = glm::mix(a->position, b->position, u);
        s.halfSize = glm::mix(a->halfSize, b->halfSize, u);
        if (name.rfind(kBoneRotationPrefix, 0) == 0) {
            // A bone's own turn (degrees about its axes, on top of the pose): each angle the short way.
            for (int i = 0; i < 3; ++i) s.rotationDegrees[i] = shortAngle(a->rotationDegrees[i], b->rotationDegrees[i], u);
        } else {
            s.rotationDegrees = shapeDegrees(glm::slerp(shapeTurn(a->rotationDegrees), shapeTurn(b->rotationDegrees), u));
        }
        // Round the body, not through it: a hand or elbow keeps at least the distance from the upright line it has at
        // the ends (blended), measured flat, from the body point as it is now.
        const bool aroundBody = name.rfind("hand_", 0) == 0 || name.rfind("elbow_", 0) == 0;
        if (aroundBody && bodyA && bodyB && a->bone.empty() && b->bone.empty()) {
            const glm::vec2 axis = glm::mix(flat(bodyA->position), flat(bodyB->position), tb);
            const float ra = glm::length(flat(a->position) - flat(bodyA->position));
            const float rb = glm::length(flat(b->position) - flat(bodyB->position));
            const float want = glm::mix(ra, rb, u);
            glm::vec2 off = flat(s.position) - axis;
            const float have = glm::length(off);
            if (have < want) {
                glm::vec2 dir;
                if (have > 1e-4f) {
                    dir = off / have;
                } else {
                    // Straight through the line: go round on the side the hand started on, turned a quarter toward its end.
                    const glm::vec2 da = flat(a->position) - flat(bodyA->position);
                    dir = glm::length(da) > 1e-4f ? glm::normalize(glm::vec2(-da.y, da.x)) : glm::vec2(1.0f, 0.0f);
                }
                const glm::vec2 p = axis + dir * want;
                s.position.x = p.x;
                s.position.z = p.y;
            }
        }
        out.shapes.push_back(s);
    }
    return out;
}

float HandDetour::at(float u) const {
    if (!on || u <= 0.0f || u >= 1.0f) return 0.0f;
    if (u < from) return smoother(u / std::max(from, 1e-3f));
    if (u > to) return smoother((1.0f - u) / std::max(1.0f - to, 1e-3f));
    return 1.0f;
}

KeyPose inBetween(const KeyPose& from, const KeyPose& to, float t, const HandDetours& detours) {
    KeyPose out = inBetween(from, to, t);
    const float u = limbT(std::clamp(t, 0.0f, 1.0f));
    for (Shape& s : out.shapes) {
        const int side = s.name == "hand_l" ? 0 : s.name == "hand_r" ? 1 : -1;
        if (side < 0 || !detours.hand[side].on) continue;
        const Shape* a = poseShape(from, s.name);
        const Shape* b = poseShape(to, s.name);
        if (!a || !b || !a->bone.empty() || !b->bone.empty()) continue;
        s.position += detours.hand[side].way * detours.hand[side].at(u);
    }
    return out;
}

const KeyPose* Entry::keyPose(const std::string& nameOrId) const {
    for (const KeyPose& k : poses)
        if (k.name == nameOrId || (!k.uuid.empty() && k.uuid == nameOrId)) return &k;
    return nullptr;
}

KeyPose Entry::takePose(const std::string& name) const {
    KeyPose k;
    k.name = name;
    for (const Shape& s : shapes)
        if (isPosePoint(s.name)) k.shapes.push_back(s);
    return k;
}

void Entry::applyPose(const KeyPose& pose) {
    shapes.erase(std::remove_if(shapes.begin(), shapes.end(), [](const Shape& s) { return isPosePoint(s.name); }), shapes.end());
    for (const Shape& s : pose.shapes)
        if (isPosePoint(s.name)) shapes.push_back(s);
}

bool Entry::ensureIds() {
    bool any = false;
    for (Shape& s : shapes)
        if (s.uuid.empty()) { s.uuid = Uuid::make().str(); any = true; }
    for (KeyPose& k : poses) {
        if (k.uuid.empty()) { k.uuid = Uuid::make().str(); any = true; }
        for (Shape& s : k.shapes)
            if (s.uuid.empty()) { s.uuid = Uuid::make().str(); any = true; }
    }
    for (Part& p : parts)
        if (p.uuid.empty()) { p.uuid = Uuid::make().str(); any = true; }
    for (VehicleControl& c : vehicle.controls)
        if (c.uuid.empty()) { c.uuid = Uuid::make().str(); any = true; }
    for (VehicleJoint& j : vehicle.joints)
        if (j.uuid.empty()) { j.uuid = Uuid::make().str(); any = true; }
    return any;
}

const char* partMotionName(PartMotion motion) {
    switch (motion) {
        case PartMotion::Spin: return "spin";
        case PartMotion::Stroke: return "stroke";
        default: return "none";
    }
}

bool partMotionFromName(const std::string& name, PartMotion& out) {
    if (name == "none") out = PartMotion::None;
    else if (name == "spin") out = PartMotion::Spin;
    else if (name == "stroke") out = PartMotion::Stroke;
    else return false;
    return true;
}

const ObjectAnim* Entry::anim(const std::string& name) const {
    for (const ObjectAnim& a : anims)
        if (a.name == name) return &a;
    return nullptr;
}

ObjectKey ObjectAnim::at(float t) const {
    if (keys.empty()) return {};
    if (loop && length() > 0.0f) t = std::fmod(std::max(0.0f, t), length());
    if (t <= keys.front().time) return keys.front();
    if (t >= keys.back().time) return keys.back();
    size_t i = 1;
    while (i < keys.size() && keys[i].time < t) ++i;
    const ObjectKey& a = keys[i - 1];
    const ObjectKey& b = keys[i];
    const float w = b.time > a.time ? (t - a.time) / (b.time - a.time) : 1.0f;
    ObjectKey out;
    out.time = t;
    out.turnDegrees = glm::mix(a.turnDegrees, b.turnDegrees, w);
    out.move = glm::mix(a.move, b.move, w);
    for (const auto& [mesh, deg] : a.parts) out.parts[mesh] = deg;
    for (const auto& [mesh, deg] : b.parts) {
        const auto it = a.parts.find(mesh);
        out.parts[mesh] = (it == a.parts.end() ? 0.0f : it->second) * (1.0f - w) + deg * w;
    }
    for (auto& [mesh, deg] : out.parts)
        if (b.parts.find(mesh) == b.parts.end()) deg *= (1.0f - w);
    return out;
}

namespace {

// One shape as it is filed ("shapes", or a key pose's).
nlohmann::ordered_json shapeJson(const Shape& s) {
    nlohmann::ordered_json sj;
    sj["name"] = s.name;
    sj["kind"] = kindName(s.kind);
    sj["pos"] = arrayOf(s.position);
    if (s.rotationDegrees != glm::vec3(0.0f)) sj["rot"] = arrayOf(s.rotationDegrees);
    sj["half"] = arrayOf(s.halfSize);
    if (s.kind == ShapeKind::Grab) sj["hand"] = handName(s.hand);
    if (s.kind == ShapeKind::Body && s.bodyForm != BodyForm::Box) sj["collider"] = bodyFormName(s.bodyForm);
    if (s.kind == ShapeKind::Grab && s.fingerRoom > 0.0f) sj["room"] = std::round(s.fingerRoom * 10000.0f) / 10000.0f;
    if (s.hands != Hands::Either) sj["hands"] = handsName(s.hands);
    if (!s.bone.empty()) sj["bone"] = s.bone;
    if ((s.kind == ShapeKind::Sit || s.name == "stand") && !s.clip.empty()) sj["clip"] = s.clip;
    if (s.kind == ShapeKind::Slot && !s.fits.empty()) sj["fits"] = s.fits;
    if (!s.part.empty()) sj["part"] = s.part;
    if (s.impact) {
        nlohmann::json ij = { { "impulse", std::round(s.impactImpulse * 100.0f) / 100.0f }, { "radius", std::round(s.impactRadius * 10000.0f) / 10000.0f } };
        if (s.impactForm != ImpactForm::Point) ij["form"] = impactFormName(s.impactForm);
        if (s.impactForm == ImpactForm::Line) ij["length"] = std::round(s.impactLength * 10000.0f) / 10000.0f;
        if (s.impactMaterial != "steel") ij["material"] = s.impactMaterial;
        if (s.impactSpeed != 5.0f) ij["speed"] = std::round(s.impactSpeed * 100.0f) / 100.0f;
        sj["impact"] = std::move(ij);
    }
    if (!s.uuid.empty()) sj["id"] = s.uuid;
    return sj;
}

} // namespace

std::string toJson(const std::map<std::string, Entry>& entries) {
    // Written the way people write it (one line per shape, short lists on one line), so a change in the editor is a
    // one-line diff and not the whole file reflowed (b41 mouse test).
    std::string out = "{";
    bool firstAsset = true;
    for (const auto& [asset, e] : entries) {
        if (e.empty()) continue;
        nlohmann::ordered_json ej;
        if (!e.tags.empty()) ej["tags"] = e.tags;
        if (e.forward != glm::vec3(0.0f)) ej["forward"] = arrayOf(e.forward);
        if (e.up != glm::vec3(0.0f)) ej["up"] = arrayOf(e.up);
        if (!e.stillBones.empty()) ej["still"] = e.stillBones;
        if (!e.holdPose.empty()) {
            nlohmann::ordered_json hp = nlohmann::ordered_json::object();
            for (const auto& [bone, turn] : e.holdPose) hp[bone] = arrayOf(turn);
            ej["hold_pose"] = std::move(hp);
        }
        if (!e.carry.empty()) ej["carry"] = carryJson(e.carry);
        if (!e.worn.empty()) ej["worn"] = wornJson(e.worn);
        if (!e.parts.empty()) {
            nlohmann::ordered_json parts = nlohmann::ordered_json::array();
            for (const Part& part : e.parts) {
                nlohmann::ordered_json pj;
                pj["part"] = part.mesh;
                pj["kind"] = partKindName(part.kind);
                if (part.kind != PartKind::Fixed) {
                    pj["pivot"] = arrayOf(part.pivot);
                    pj["axis"] = arrayOf(part.axis);
                }
                if (part.motion != PartMotion::None) {
                    pj["motion"] = partMotionName(part.motion);
                    pj["rate"] = std::round(part.rate * 1000.0f) / 1000.0f;
                    if (part.motion == PartMotion::Stroke) pj["travel"] = std::round(part.travel * 10000.0f) / 10000.0f;
                }
                if (!part.uuid.empty()) pj["id"] = part.uuid;
                if (!part.parent.empty()) pj["parent"] = part.parent;
                parts.push_back(std::move(pj));
            }
            ej["parts"] = std::move(parts);
        }
        if (!e.anims.empty()) {
            nlohmann::ordered_json anims = nlohmann::ordered_json::array();
            for (const ObjectAnim& a : e.anims) {
                nlohmann::ordered_json aj;
                aj["name"] = a.name;
                if (!a.forWhom.empty()) aj["for"] = a.forWhom;
                aj["pivot"] = arrayOf(a.pivot);
                if (a.loop) aj["loop"] = true;
                nlohmann::ordered_json keys = nlohmann::ordered_json::array();
                for (const ObjectKey& k : a.keys) {
                    nlohmann::ordered_json kj;
                    kj["t"] = tidy(k.time);
                    if (k.turnDegrees != glm::vec3(0.0f)) kj["turn"] = arrayOf(k.turnDegrees);
                    if (k.move != glm::vec3(0.0f)) kj["move"] = arrayOf(k.move);
                    if (!k.parts.empty()) {
                        nlohmann::ordered_json ps = nlohmann::ordered_json::object();
                        for (const auto& [mesh, deg] : k.parts) ps[mesh] = tidy(deg);
                        kj["parts"] = std::move(ps);
                    }
                    keys.push_back(std::move(kj));
                }
                aj["keys"] = std::move(keys);
                anims.push_back(std::move(aj));
            }
            ej["anims"] = std::move(anims);
        }
        if (!e.gripBlocks.empty()) {
            nlohmann::ordered_json blocks = nlohmann::ordered_json::array();
            for (const GripBlock& b : e.gripBlocks) {
                nlohmann::ordered_json bj;
                bj["pos"] = arrayOf(b.centre);
                bj["half"] = arrayOf(b.half);
                blocks.push_back(std::move(bj));
            }
            ej["grip_blocks"] = std::move(blocks);
        }
        if (!e.shapes.empty()) {
            nlohmann::ordered_json shapes = nlohmann::ordered_json::array();
            for (const Shape& s : e.shapes) {
                nlohmann::ordered_json sj = shapeJson(s);
                shapes.push_back(std::move(sj));
            }
            ej["shapes"] = std::move(shapes);
        }
        if (!e.poses.empty()) {
            nlohmann::ordered_json poses = nlohmann::ordered_json::array();
            for (const KeyPose& k : e.poses) {
                nlohmann::ordered_json kj;
                kj["name"] = k.name;
                if (!k.uuid.empty()) kj["id"] = k.uuid;
                nlohmann::ordered_json ks = nlohmann::ordered_json::array();
                for (const Shape& sh : k.shapes) ks.push_back(shapeJson(sh));
                kj["shapes"] = std::move(ks);
                poses.push_back(std::move(kj));
            }
            ej["poses"] = std::move(poses);
        }
        if (!e.vehicle.empty()) {
            const Vehicle& v = e.vehicle;
            nlohmann::ordered_json vj;
            if (!v.seat.empty()) vj["seat"] = v.seat;
            vj["cockpit_eye"] = arrayOf(v.cockpitEye);
            vj["cockpit_look"] = arrayOf(v.cockpitLook);
            vj["chase_offset"] = arrayOf(v.chaseOffset);
            vj["drive"] = driveKindName(v.drive);
            if (v.drive != DriveKind::None) {
                vj["max_speed"] = tidy(v.maxSpeed);
                vj["turn_rate"] = tidy(v.turnRate);
            }
            if (v.drive == DriveKind::Tank) {
                vj["left_input"] = v.leftInput;
                vj["right_input"] = v.rightInput;
            }
            if (v.drive == DriveKind::Car) {
                vj["throttle_input"] = v.throttleInput;
                vj["steer_input"] = v.steerInput;
            }
            nlohmann::ordered_json cs = nlohmann::ordered_json::array(), js = nlohmann::ordered_json::array();
            for (const VehicleControl& c : v.controls) {
                nlohmann::ordered_json cj;
                cj["name"] = c.name;
                if (!c.uuid.empty()) cj["id"] = c.uuid;
                if (!c.part.empty()) cj["part"] = c.part;
                if (!c.hand.empty()) cj["hand"] = c.hand;
                if (!c.input.empty()) cj["input"] = c.input;
                cj["min"] = tidy(c.minDegrees);
                cj["max"] = tidy(c.maxDegrees);
                cs.push_back(std::move(cj));
            }
            for (const VehicleJoint& j : v.joints) {
                nlohmann::ordered_json jj;
                jj["name"] = j.name;
                if (!j.uuid.empty()) jj["id"] = j.uuid;
                if (!j.part.empty()) jj["part"] = j.part;
                if (!j.input.empty()) jj["input"] = j.input;
                jj["min"] = tidy(j.minDegrees);
                jj["max"] = tidy(j.maxDegrees);
                jj["speed"] = tidy(j.speed);
                if (j.spin) jj["spin"] = true;
                js.push_back(std::move(jj));
            }
            if (!cs.empty()) vj["controls"] = std::move(cs);
            if (!js.empty()) vj["joints"] = std::move(js);
            if (!v.hud) vj["hud"] = false;
            ej["vehicle"] = std::move(vj);
        }
        out += firstAsset ? "\n" : ",\n";
        firstAsset = false;
        out += "  " + nlohmann::ordered_json(asset).dump() + ": {";
        bool firstField = true;
        for (auto it = ej.begin(); it != ej.end(); ++it) {
            out += firstField ? "\n" : ",\n";
            firstField = false;
            out += "    " + nlohmann::ordered_json(it.key()).dump() + ": ";
            const bool list = it.key() == "shapes" || it.key() == "grip_blocks" || it.key() == "parts" || it.key() == "anims" || it.key() == "poses";
            if (!list) {
                out += oneLine(it.value());
                continue;
            }
            out += "[";
            for (size_t i = 0; i < it.value().size(); ++i) out += std::string(i ? ",\n" : "\n") + "      " + oneLine(it.value()[i]);
            out += "\n    ]";
        }
        out += "\n  }";
    }
    out += firstAsset ? "}\n" : "\n}\n";
    return out;
}

void Table::setFile(const std::filesystem::path& file) {
    if (file == m_file) return;
    m_file = file;
    m_entries.clear();
    m_read = false;
    m_problem.clear();
}

bool Table::refresh() {
    std::error_code ec;
    if (m_file.empty() || !std::filesystem::is_regular_file(m_file, ec)) {
        m_read = true;
        if (m_time == std::filesystem::file_time_type{}) return false; // never was a file: entries put by the editor stay
        m_time = {};                                                   // the file was deleted: so are its entries
        m_entries.clear();
        m_problem.clear();
        ++m_generation;
        return true;
    }
    const auto time = std::filesystem::last_write_time(m_file, ec);
    if (m_read && time == m_time) return false;
    m_read = true;
    m_time = time;
    isolation::ifstream in(m_file, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    std::map<std::string, Entry> entries;
    std::string why;
    if (!fromJson(ss.str(), entries, &why)) {
        m_problem = why;
        ++m_generation;
        return true; // the old entries stay: a typo mid-edit does not empty the game
    }
    m_problem.clear();
    m_entries = std::move(entries);
    ++m_generation;
    return true;
}

const Entry* Table::get(const std::string& asset) const {
    const auto it = m_entries.find(asset);
    return it == m_entries.end() ? nullptr : &it->second;
}

void Table::put(const std::string& asset, const Entry& entry) {
    ++m_generation;
    if (entry.empty()) {
        m_entries.erase(asset);
        return;
    }
    Entry& e = m_entries[asset] = entry;
    e.ensureIds(); // every shape and part has its id from the moment it is made (UUID everywhere)
}

bool Table::save(std::string* error) {
    if (m_file.empty()) {
        if (error) *error = "no game folder";
        return false;
    }
    std::error_code ec;
    // The file on disk has a fault (a typo, "collider": "blob"): writing now would replace every entry it holds with only
    // the ones read before the fault, or none (shadow desktop 19 Dec, Physics 8). It is fixed in the file first.
    if (!m_problem.empty() && std::filesystem::is_regular_file(m_file, ec)) {
        if (error) *error = m_file.filename().string() + " has a fault, so saving would overwrite it: " + m_problem + ". Fix the file first.";
        return false;
    }
    if (m_file.has_parent_path()) khy::isolation::makeFolders(m_file.parent_path(), ec);
    {
        khy::isolation::ofstream out(m_file, std::ios::binary | std::ios::trunc);
        out << toJson(m_entries);
        if (!out) {
            if (error) *error = "could not write " + m_file.string();
            return false;
        }
    }
    m_time = std::filesystem::last_write_time(m_file, ec);
    m_read = true;
    m_problem.clear();
    return true;
}

} // namespace khy::interact

namespace khy::interact {

const char* defaultName(ShapeKind kind) {
    switch (kind) {
    case ShapeKind::Grab: return "grip";
    case ShapeKind::Sit: return "seat";
    case ShapeKind::Use: return "front";
    case ShapeKind::Body: return "body";
    case ShapeKind::Slot: return "slot";
    case ShapeKind::Count: break;
    }
    return "shape";
}

void placeDefault(Shape& s, const glm::vec3& lo, const glm::vec3& hi, bool character) {
    const glm::vec3 mid = (lo + hi) * 0.5f, half = (hi - lo) * 0.5f;
    switch (s.kind) {
    case ShapeKind::Grab:
        s.position = { mid.x, lo.y + (hi.y - lo.y) * 0.3f, mid.z };
        s.halfSize = { std::clamp(std::min(half.x, half.z), 0.008f, 0.05f), std::clamp(half.y * 0.25f, 0.03f, 0.08f), 0.0f };
        break;
    case ShapeKind::Sit:
        s.position = { mid.x, hi.y, mid.z };
        s.halfSize = { std::max(half.x * 0.8f, 0.1f), 0.0f, std::max(half.z * 0.8f, 0.1f) };
        break;
    case ShapeKind::Body: {
        s.position = mid;
        s.halfSize = character ? glm::vec3(std::min(half.x, 0.25f), half.y, std::min(half.z, 0.25f)) : glm::max(half * 0.95f, glm::vec3(0.02f));
        break;
    }
    case ShapeKind::Slot: // on its bone, at the bone itself until moved (the bone is the caller's to pick)
        s.position = glm::vec3(0.0f);
        s.halfSize = glm::vec3(0.05f);
        if (s.bone.empty()) s.bone = "pelvis";
        break;
    case ShapeKind::Use:
    case ShapeKind::Count:
        s.position = { mid.x, lo.y + 0.9f, hi.z + 0.45f };
        s.halfSize = { std::max(half.x, 0.35f), 0.9f, 0.3f };
        s.rotationDegrees = { 0.0f, 180.0f, 0.0f }; // facing the thing
        break;
    }
}

} // namespace khy::interact
