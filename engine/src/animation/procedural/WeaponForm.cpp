// The weapon form (khy/WeaponForm.h): a weapon style's stance, guard and four attacks as data, aimed, on the
// whole body. Credit: original; the principles and the sources are in the header and docs/WEAPON_FORMS.md.
#include "khy/WeaponForm.h"

#include "khy/DataFile.h"
#include "khy/ProceduralAnim.h"
#include "khy/SwordForm.h"

#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <sstream>
#include <system_error>

namespace khy {
namespace {

constexpr float kPi = 3.14159265358979f;
constexpr float kHipShare = 0.45f;   // of a key's chest turn the hips take
constexpr float kHeadKeeps = 0.85f;  // of the chest's turn the head takes back (the eyes stay on the aim)
constexpr float kFootHalf = 0.12f;   // m a foot supports the hips to either side of the line between the ankles

glm::vec3 unit(const glm::vec3& v, const glm::vec3& fallback) {
    const float l = glm::length(v);
    return l > 1e-6f ? v / l : fallback;
}

// The blade's frame: z along the tip, y the edge square to it, x across.
glm::quat bladeFrame(const glm::vec3& tip, const glm::vec3& edge) {
    const glm::vec3 z = unit(tip, glm::vec3(0, 0, 1));
    glm::vec3 y = edge - z * glm::dot(edge, z);
    y = unit(y, std::abs(z.y) < 0.9f ? unit(glm::vec3(0, 1, 0) - z * z.y, glm::vec3(1, 0, 0)) : glm::vec3(1, 0, 0));
    const glm::vec3 x = glm::cross(y, z);
    return glm::normalize(glm::quat_cast(glm::mat3(x, y, z)));
}

glm::quat rotationOf(const glm::mat4& m) {
    glm::mat3 r(m);
    for (int k = 0; k < 3; ++k) r[k] = unit(r[k], glm::vec3(k == 0, k == 1, k == 2));
    return glm::normalize(glm::quat_cast(r));
}

// The shortest turn taking the way `a` onto the way `b` (both unit).
glm::quat turnBetween(const glm::vec3& a, const glm::vec3& b) {
    const float c = std::clamp(glm::dot(a, b), -1.0f, 1.0f);
    if (c > 0.99999f) return glm::quat(1, 0, 0, 0);
    glm::vec3 axis = glm::cross(a, b);
    if (glm::length(axis) < 1e-6f) axis = std::abs(a.x) < 0.9f ? glm::cross(a, glm::vec3(1, 0, 0)) : glm::cross(a, glm::vec3(0, 1, 0));
    return glm::angleAxis(std::acos(c), glm::normalize(axis));
}

float smooth(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}


WeaponFormKey fromSword(const SwordKey& k) {
    WeaponFormKey out;
    out.hand = k.hand;
    out.tip = k.tip;
    out.edge = k.edge;
    return out;
}

size_t slot(SwingFrom from) {
    switch (from) {
    case SwingFrom::Left: return 1;
    case SwingFrom::Right: return 2;
    case SwingFrom::Top: return 3;
    case SwingFrom::Thrust:
    case SwingFrom::Any: break;
    }
    return 4;
}

// ---- reading a file

float num(const nlohmann::json& j, const char* name, float fallback) {
    const auto it = j.find(name);
    return it != j.end() && it->is_number() ? it->get<float>() : fallback;
}

std::string text(const nlohmann::json& j, const char* name, const std::string& fallback) {
    const auto it = j.find(name);
    return it != j.end() && it->is_string() ? it->get<std::string>() : fallback;
}

bool vec(const nlohmann::json& j, const char* name, glm::vec3& out) {
    const auto it = j.find(name);
    if (it == j.end()) return true; // not given: keeps what it has
    if (!it->is_array() || it->size() != 3) return false;
    for (int k = 0; k < 3; ++k) {
        if (!(*it)[static_cast<size_t>(k)].is_number()) return false;
        out[k] = (*it)[static_cast<size_t>(k)].get<float>();
    }
    return true;
}

bool readKey(const nlohmann::json& j, WeaponFormKey& out, std::string& why) {
    if (!j.is_object()) {
        why = "a key is an object {hand, tip, edge, twist, lean}";
        return false;
    }
    if (!vec(j, "hand", out.hand) || !vec(j, "tip", out.tip) || !vec(j, "edge", out.edge)) {
        why = "hand, tip and edge are three numbers each";
        return false;
    }
    if (glm::length(out.tip) < 1e-4f || glm::length(out.edge) < 1e-4f) {
        why = "tip and edge are directions, not zero";
        return false;
    }
    out.tip = glm::normalize(out.tip);
    out.edge = glm::normalize(out.edge);
    out.twist = std::clamp(num(j, "twist", out.twist), -90.0f, 90.0f);
    out.lean = std::clamp(num(j, "lean", out.lean), -30.0f, 60.0f);
    if (!vec(j, "elbow", out.elbow) || !vec(j, "offElbow", out.offElbow)) {
        why = "elbow and offElbow are three numbers each (a direction in the body's frame)";
        return false;
    }
    out.elbow = unit(out.elbow, glm::vec3(0.0f));
    out.offElbow = unit(out.offElbow, glm::vec3(0.0f));
    for (const auto& [label, target] : { std::pair<const char*, glm::vec2*>{ "shoulder", &out.shoulder }, { "offShoulder", &out.offShoulder } }) {
        const auto s = j.find(label);
        if (s == j.end()) continue;
        if (!s->is_array() || s->size() != 2 || !(*s)[0].is_number() || !(*s)[1].is_number()) {
            why = std::string(label) + " is two numbers (degrees up, degrees forward)";
            return false;
        }
        *target = glm::clamp(glm::vec2((*s)[0].get<float>(), (*s)[1].get<float>()), glm::vec2(-20.0f, -30.0f), glm::vec2(45.0f, 30.0f));
    }
    return true;
}

// ---- the body: a pose and its model-space bones kept together

struct Body {
    const ModelData& rig;
    Pose pose;
    std::vector<glm::mat4>& world;

    glm::vec3 at(int b) const { return glm::vec3(world[static_cast<size_t>(b)][3]); }
    glm::quat parentTurn(int b) const {
        const int p = rig.bones[static_cast<size_t>(b)].parent;
        return p >= 0 ? rotationOf(world[static_cast<size_t>(p)]) : glm::quat(1, 0, 0, 0);
    }
    // The bone's turn in model space becomes `q` (its children follow).
    void setTurn(int b, const glm::quat& q) {
        pose[static_cast<size_t>(b)].r = glm::normalize(glm::inverse(parentTurn(b)) * q);
        updateModelBelow(rig, pose, b, world);
    }
    // The bone turned by `q` (model space) about its own origin.
    void turn(int b, const glm::quat& q) { setTurn(b, q * rotationOf(world[static_cast<size_t>(b)])); }
    // The bone moved by `delta` (model space).
    void move(int b, const glm::vec3& delta) {
        const int p = rig.bones[static_cast<size_t>(b)].parent;
        const glm::vec3 local = p >= 0 ? glm::vec3(glm::inverse(world[static_cast<size_t>(p)]) * glm::vec4(delta, 0.0f)) : delta;
        pose[static_cast<size_t>(b)].t += local;
        updateModelBelow(rig, pose, b, world);
    }
    // A two-bone chain's end onto `target`, its middle joint bent toward `bend` (law of cosines: exact whatever
    // plane the clip bent it in). Returns where the end went (the target, or as far as the chain reaches).
    glm::vec3 reach(const TwoBoneChain& c, const glm::vec3& target, const glm::vec3& bendWay, const glm::vec3& fallbackWay) {
        const glm::vec3 S = at(c.upper);
        const float lu = glm::length(at(c.lower) - S), lf = glm::length(at(c.end) - at(c.lower));
        glm::vec3 d = target - S;
        const float dist = std::clamp(glm::length(d), std::abs(lu - lf) + 1e-3f, lu + lf - 1e-3f);
        d = unit(d, fallbackWay);
        const float along = (lu * lu - lf * lf + dist * dist) / (2.0f * dist);
        const float out = std::sqrt(std::max(0.0f, lu * lu - along * along));
        glm::vec3 bend = bendWay - d * glm::dot(bendWay, d);
        bend = unit(bend, unit(glm::cross(d, glm::vec3(0.31f, 0.89f, 0.33f)), glm::vec3(0, -1, 0)));
        const glm::vec3 mid = S + d * along + bend * out, end = S + d * dist;
        turn(c.upper, turnBetween(unit(at(c.lower) - S, fallbackWay), unit(mid - S, fallbackWay)));
        turn(c.lower, turnBetween(unit(at(c.end) - at(c.lower), fallbackWay), unit(end - at(c.lower), fallbackWay)));
        return end;
    }
};

int boneOf(const ModelData& m, const char* canonical) {
    for (size_t b = 0; b < m.bones.size(); ++b)
        if (canonicalBoneName(m.bones[b].name) == canonical) return static_cast<int>(b);
    return -1;
}

// How far `p` is from the segment a-b, on the ground (y ignored).
float flatDistance(glm::vec3 p, glm::vec3 a, glm::vec3 b) {
    p.y = a.y = b.y = 0.0f;
    const glm::vec3 ab = b - a;
    const float l2 = glm::dot(ab, ab);
    const float t = l2 > 1e-8f ? std::clamp(glm::dot(p - a, ab) / l2, 0.0f, 1.0f) : 0.0f;
    return glm::length(p - (a + ab * t));
}

} // namespace

const char* toString(FormStep s) {
    switch (s) {
    case FormStep::None: return "none";
    case FormStep::Pass: return "pass";
    case FormStep::Lunge: return "lunge";
    }
    return "none";
}

const WeaponFormAttack& WeaponFormData::attack(SwingFrom from) const { return attacks[slot(from)]; }

std::vector<std::string> WeaponFormData::check() const {
    std::vector<std::string> wrong;
    const std::string who = name.empty() ? std::string("the form") : name;
    auto keyOk = [&](const WeaponFormKey& k, const std::string& what) {
        if (std::abs(glm::dot(unit(k.tip, glm::vec3(0, 0, 1)), unit(k.edge, glm::vec3(0, 1, 0)))) > 0.9f)
            wrong.push_back(who + ": " + what + ": the edge points along the blade (it faces across it)");
        if (glm::length(k.hand) > 1.0f) wrong.push_back(who + ": " + what + ": the hand is further than the arm reaches (over 1 arm length)");
    };
    keyOk(guard, "guard");
    static const std::pair<SwingFrom, const char*> kAll[] = {
        { SwingFrom::Thrust, "thrust" }, { SwingFrom::Top, "top" }, { SwingFrom::Left, "left" }, { SwingFrom::Right, "right" } };
    for (const auto& [from, label] : kAll) {
        const WeaponFormAttack& a = attack(from);
        if (!a.given) {
            wrong.push_back(who + ": no " + label + " attack");
            continue;
        }
        keyOk(a.chamber, std::string(label) + " chamber");
        keyOk(a.strike, std::string(label) + " strike");
        keyOk(a.end, std::string(label) + " end");
        // A shafted weapon's main hand is the rear one (the other is up the shaft): it stays nearer the body.
        const bool rearHand = hands >= 2 && offHand > 0.0f;
        if (glm::length(a.strike.hand) < (rearHand ? 0.35f : 0.7f))
            wrong.push_back(who + ": " + label + ": the strike does not reach out (the arm under " + (rearHand ? "0.35" : "0.7") + " of its length)");
        if (glm::length(a.chamber.hand - a.strike.hand) < 0.15f) wrong.push_back(who + ": " + label + ": the chamber is where the strike is (nothing to swing through)");
    }
    if (hands != 1 && hands != 2) wrong.push_back(who + ": hands is 1 or 2");
    if (stance.on && (stance.width < 0.15f || stance.depth < 0.0f)) wrong.push_back(who + ": the stance's feet are on one line (width under 0.15 leg lengths)");
    return wrong;
}

WeaponFormData swordFormData() {
    WeaponFormData d;
    d.name = "sword";
    d.title = "One-handed sword, middle guard";
    d.source = "khy/SwordForm.h";
    d.hands = 1;
    d.stance.on = false; // the arm only, as the sword form always was
    d.guard = fromSword(swordGuard());
    for (const SwingFrom from : { SwingFrom::Left, SwingFrom::Right, SwingFrom::Top, SwingFrom::Thrust }) {
        SwordKey k[3];
        swordCut(from, k);
        WeaponFormAttack& a = d.attacks[slot(from)];
        a.chamber = fromSword(k[0]);
        a.strike = fromSword(k[1]);
        a.end = fromSword(k[2]);
        a.given = true;
    }
    return d;
}

bool loadWeaponForm(const std::string& textIn, WeaponFormData& out, std::string* error) {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    nlohmann::json j;
    std::string perr;
    if (!datafile::parse(textIn, datafile::Format::Json, j, &perr) && !datafile::parse(textIn, datafile::Format::Yaml, j, nullptr))
        return fail("not JSON or YAML: " + perr);
    if (!j.is_object()) return fail("a form file is an object with name, guard and attacks");
    WeaponFormData d;
    d.name = text(j, "name", "");
    if (d.name.empty()) return fail("the form has no name");
    d.title = text(j, "title", d.name);
    d.source = text(j, "source", "");
    d.hands = static_cast<int>(num(j, "hands", 1.0f));
    if (const auto oh = j.find("offHand"); oh != j.end() && oh->is_array()) {
        glm::vec3 at(0.0f, 0.0f, d.offHand);
        if (!vec(j, "offHand", at)) return fail(d.name + ": offHand is a number (metres along the weapon) or [across, edge, along]");
        d.offHandShift = glm::clamp(glm::vec2(at.x, at.y), glm::vec2(-0.15f), glm::vec2(0.15f));
        d.offHand = std::clamp(at.z, -2.0f, 2.0f);
    } else {
        d.offHand = std::clamp(num(j, "offHand", d.offHand), -2.0f, 2.0f);
    }
    d.hipLead = std::clamp(num(j, "hipLead", d.hipLead), 0.0f, 0.2f);
    if (d.hands == 1 && j.contains("freeHand") && vec(j, "freeHand", d.freeHand)) {
        d.hasFreeHand = true;
        if (const float far = glm::length(d.freeHand); far > 0.95f) d.freeHand *= 0.95f / far; // (the elbow keeps a bend)
    }
    if (const auto aim = j.find("aim"); aim != j.end() && aim->is_object()) {
        d.aimYaw = std::clamp(num(*aim, "yaw", d.aimYaw), 0.0f, 90.0f);
        d.aimPitch = std::clamp(num(*aim, "pitch", d.aimPitch), 0.0f, 80.0f);
    }
    if (const auto st = j.find("stance"); st != j.end()) {
        if (st->is_boolean()) {
            d.stance.on = st->get<bool>();
        } else if (st->is_object()) {
            WeaponFormStance& s = d.stance;
            s.on = true;
            s.width = std::clamp(num(*st, "width", s.width), 0.0f, 1.2f);
            s.depth = std::clamp(num(*st, "depth", s.depth), 0.0f, 1.2f);
            s.crouch = std::clamp(num(*st, "crouch", s.crouch), 0.0f, 0.4f);
            s.leadToe = std::clamp(num(*st, "leadToe", s.leadToe), -30.0f, 60.0f);
            s.rearToe = std::clamp(num(*st, "rearToe", s.rearToe), -30.0f, 100.0f);
            s.hipTurn = std::clamp(num(*st, "hipTurn", s.hipTurn), 0.0f, 60.0f);
            s.lift = std::clamp(num(*st, "lift", s.lift), 0.0f, 0.3f);
            const std::string lead = text(*st, "lead", s.leadLeft ? "left" : "right");
            if (lead != "left" && lead != "right") return fail(d.name + ": stance lead is left or right, not " + lead);
            s.leadLeft = lead == "left";
        } else {
            return fail(d.name + ": stance is an object {width, depth, crouch, leadToe, rearToe, hipTurn, lift, lead} or false");
        }
    }
    std::string why;
    const auto guard = j.find("guard");
    if (guard == j.end()) return fail(d.name + ": no guard");
    if (!readKey(*guard, d.guard, why)) return fail(d.name + ": guard: " + why);
    const auto attacks = j.find("attacks");
    if (attacks == j.end() || !attacks->is_object()) return fail(d.name + ": attacks is an object {thrust, top, left, right}");
    for (auto it = attacks->begin(); it != attacks->end(); ++it) {
        SwingFrom from = SwingFrom::Any;
        if (it.key() == "thrust") from = SwingFrom::Thrust;
        else if (it.key() == "top") from = SwingFrom::Top;
        else if (it.key() == "left") from = SwingFrom::Left;
        else if (it.key() == "right") from = SwingFrom::Right;
        else return fail(d.name + ": an attack is thrust, top, left or right, not " + it.key());
        const nlohmann::json& a = it.value();
        if (!a.is_object()) return fail(d.name + ": " + it.key() + " is an object {chamber, strike, end, step}");
        WeaponFormAttack at;
        at.chamber = at.strike = at.end = d.guard;
        for (WeaponFormKey* k : { &at.chamber, &at.strike, &at.end }) { // each key its own arms
            k->elbow = k->offElbow = glm::vec3(0.0f);
            k->shoulder = k->offShoulder = glm::vec2(0.0f);
        }
        for (const auto& [label, target] : { std::pair<const char*, WeaponFormKey*>{ "chamber", &at.chamber }, { "strike", &at.strike }, { "end", &at.end } }) {
            const auto k = a.find(label);
            if (k == a.end()) return fail(d.name + ": " + it.key() + " has no " + label);
            if (!readKey(*k, *target, why)) return fail(d.name + ": " + it.key() + " " + label + ": " + why);
        }
        const std::string step = text(a, "step", "none");
        if (step == "none") at.step = FormStep::None;
        else if (step == "pass") at.step = FormStep::Pass;
        else if (step == "lunge") at.step = FormStep::Lunge;
        else return fail(d.name + ": " + it.key() + ": step is none, pass or lunge, not " + step);
        at.stepLength = std::clamp(num(a, "stepLength", at.stepLength), 0.0f, 2.0f);
        if (const auto aim = a.find("aim"); aim != a.end()) {
            if (!aim->is_array() || aim->size() != 3 || !(*aim)[0].is_number() || !(*aim)[1].is_number() || !(*aim)[2].is_number())
                return fail(d.name + ": " + it.key() + ": aim is three numbers (the share of the aim the chamber, strike and end take)");
            at.aimChamber = std::clamp((*aim)[0].get<float>(), 0.0f, 1.0f);
            at.aimStrike = std::clamp((*aim)[1].get<float>(), 0.0f, 1.0f);
            at.aimEnd = std::clamp((*aim)[2].get<float>(), 0.0f, 1.0f);
        }
        at.given = true;
        d.attacks[slot(from)] = at;
    }
    if (const auto hp = j.find("handPose"); hp != j.end()) {
        if (!hp->is_object()) return fail(d.name + ": handPose is an object {bone: [pitch, yaw, roll]}");
        for (auto it = hp->begin(); it != hp->end(); ++it) {
            const nlohmann::json& v = it.value();
            if (!v.is_array() || v.size() != 3 || !v[0].is_number() || !v[1].is_number() || !v[2].is_number())
                return fail(d.name + ": handPose " + it.key() + " is three numbers (pitch, yaw, roll in degrees)");
            const glm::vec3 turn(v[0].get<float>(), v[1].get<float>(), v[2].get<float>());
            if (turn != glm::vec3(0.0f)) d.handPose[it.key()] = glm::clamp(turn, glm::vec3(-180.0f), glm::vec3(180.0f));
        }
    }
    if (const auto g = j.find("grip"); g != j.end()) {
        if (!g->is_object()) return fail(d.name + ": grip is an object {at: [across, edge, along], turn: [pitch, yaw, roll]}");
        if (!vec(*g, "at", d.grip)) return fail(d.name + ": grip at is three numbers (metres in the blade's axes)");
        if (!vec(*g, "turn", d.gripTurn)) return fail(d.name + ": grip turn is three numbers (degrees: pitch, yaw, roll)");
        d.grip = glm::clamp(d.grip, glm::vec3(-0.3f, -0.3f, -1.0f), glm::vec3(0.3f, 0.3f, 1.0f));
        d.gripTurn = glm::clamp(d.gripTurn, glm::vec3(-180.0f), glm::vec3(180.0f));
    }
    const std::vector<std::string> wrong = d.check();
    if (!wrong.empty()) return fail(wrong.front());
    out = std::move(d);
    return true;
}

namespace {

// A number as the style files write them: three decimals at most, no trailing zeros.
std::string formNumber(float v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.3f", static_cast<double>(v));
    std::string s(buf);
    if (s.find('.') != std::string::npos) {
        while (s.back() == '0') s.pop_back();
        if (s.back() == '.') s.pop_back();
    }
    return s == "-0" ? std::string("0") : s;
}
std::string formVec(const glm::vec3& v) { return "[" + formNumber(v.x) + ", " + formNumber(v.y) + ", " + formNumber(v.z) + "]"; }
std::string formKey(const WeaponFormKey& k) {
    std::string t = "{ \"hand\": " + formVec(k.hand) + ", \"tip\": " + formVec(k.tip) + ", \"edge\": " + formVec(k.edge) + ", \"twist\": " + formNumber(k.twist) +
                    ", \"lean\": " + formNumber(k.lean);
    if (k.elbow != glm::vec3(0.0f)) t += ", \"elbow\": " + formVec(k.elbow);
    if (k.offElbow != glm::vec3(0.0f)) t += ", \"offElbow\": " + formVec(k.offElbow);
    if (k.shoulder != glm::vec2(0.0f)) t += ", \"shoulder\": [" + formNumber(k.shoulder.x) + ", " + formNumber(k.shoulder.y) + "]";
    if (k.offShoulder != glm::vec2(0.0f)) t += ", \"offShoulder\": [" + formNumber(k.offShoulder.x) + ", " + formNumber(k.offShoulder.y) + "]";
    return t + " }";
}
std::string formString(const std::string& s) { return nlohmann::json(s).dump(); }

} // namespace

std::string weaponFormText(const WeaponFormData& d) {
    std::string t = "{\n";
    t += "  \"name\": " + formString(d.name) + ",\n";
    t += "  \"title\": " + formString(d.title) + ",\n";
    t += "  \"source\": " + formString(d.source) + ",\n";
    t += "  \"hands\": " + std::to_string(d.hands) + ",\n";
    if (d.hands >= 2)
        t += "  \"offHand\": " + (d.offHandShift == glm::vec2(0.0f) ? formNumber(d.offHand) : formVec(glm::vec3(d.offHandShift, d.offHand))) + ",\n";
    if (d.hasFreeHand) t += "  \"freeHand\": " + formVec(d.freeHand) + ",\n";
    t += "  \"aim\": { \"yaw\": " + formNumber(d.aimYaw) + ", \"pitch\": " + formNumber(d.aimPitch) + " },\n";
    t += "  \"hipLead\": " + formNumber(d.hipLead) + ",\n";
    const WeaponFormStance& st = d.stance;
    if (!st.on) {
        t += "  \"stance\": false,\n";
    } else {
        t += "  \"stance\": { \"width\": " + formNumber(st.width) + ", \"depth\": " + formNumber(st.depth) + ", \"crouch\": " + formNumber(st.crouch) +
             ", \"leadToe\": " + formNumber(st.leadToe) + ", \"rearToe\": " + formNumber(st.rearToe) + ", \"hipTurn\": " + formNumber(st.hipTurn) +
             ", \"lift\": " + formNumber(st.lift) + ", \"lead\": \"" + (st.leadLeft ? "left" : "right") + "\" },\n";
    }
    if (!d.handPose.empty()) {
        t += "  \"handPose\": {\n";
        size_t i = 0;
        for (const auto& [bone, turn] : d.handPose)
            t += "    " + formString(bone) + ": " + formVec(turn) + (++i < d.handPose.size() ? ",\n" : "\n");
        t += "  },\n";
    }
    if (d.hasGrip()) t += "  \"grip\": { \"at\": " + formVec(d.grip) + ", \"turn\": " + formVec(d.gripTurn) + " },\n";
    t += "  \"guard\": " + formKey(d.guard) + ",\n";
    t += "  \"attacks\": {\n";
    const std::pair<const char*, SwingFrom> sides[] = { { "thrust", SwingFrom::Thrust }, { "top", SwingFrom::Top }, { "left", SwingFrom::Left }, { "right", SwingFrom::Right } };
    std::vector<std::string> blocks;
    for (const auto& [label, from] : sides) {
        const WeaponFormAttack& a = d.attacks[slot(from)];
        if (!a.given) continue;
        std::string b = std::string("    \"") + label + "\": {\n";
        b += std::string("      \"step\": \"") + toString(a.step) + "\", \"stepLength\": " + formNumber(a.stepLength) + ", \"aim\": [" + formNumber(a.aimChamber) + ", " +
             formNumber(a.aimStrike) + ", " + formNumber(a.aimEnd) + "],\n";
        b += "      \"chamber\": " + formKey(a.chamber) + ",\n";
        b += "      \"strike\":  " + formKey(a.strike) + ",\n";
        b += "      \"end\":     " + formKey(a.end) + "\n";
        b += "    }";
        blocks.push_back(b);
    }
    for (size_t i = 0; i < blocks.size(); ++i) t += blocks[i] + (i + 1 < blocks.size() ? ",\n" : "\n");
    t += "  }\n}\n";
    return t;
}

bool saveWeaponFormFile(const std::filesystem::path& file, const WeaponFormData& data, std::string* error) {
    auto fail = [&](const std::string& why) {
        if (error) *error = file.filename().string() + ": " + why;
        return false;
    };
    const std::string name = file.filename().string();
    if (!name.ends_with(".json")) return fail("only a .json style file is written (this one is YAML)");
    const std::string text = weaponFormText(data);
    // What is written reads back: a style that would not load again is not put over the one that does.
    WeaponFormData back;
    std::string why;
    if (!loadWeaponForm(text, back, &why)) return fail(why);
    // The comment lines above the first brace are the style's own story (its master, its sources): kept.
    std::string head;
    if (std::ifstream in(file); in) {
        std::string line;
        while (std::getline(in, line)) {
            const size_t first = line.find_first_not_of(" \t\r");
            if (first != std::string::npos && line.compare(first, 2, "//") != 0) break;
            head += line + "\n";
        }
    }
    std::ofstream out(file, std::ios::trunc);
    if (!out) return fail("can't be written");
    out << head << text;
    out.flush();
    if (!out) return fail("can't be written");
    return true;
}

bool loadWeaponFormFile(const std::filesystem::path& file, WeaponFormData& out, std::string* error) {
    std::ifstream f(file);
    if (!f) {
        if (error) *error = file.filename().string() + ": can't be read";
        return false;
    }
    std::stringstream ss;
    ss << f.rdbuf();
    std::string why;
    if (!loadWeaponForm(ss.str(), out, &why)) {
        if (error) *error = file.filename().string() + ": " + why;
        return false;
    }
    return true;
}

std::vector<WeaponFormData> loadWeaponForms(const std::filesystem::path& folder, std::vector<std::string>* errors) {
    std::vector<WeaponFormData> out;
    std::error_code ec;
    std::vector<std::filesystem::path> files;
    for (const auto& e : std::filesystem::directory_iterator(folder, ec)) {
        const std::string n = e.path().filename().string();
        if (n.ends_with(".form.json") || n.ends_with(".form.yml") || n.ends_with(".form.yaml")) files.push_back(e.path());
    }
    std::sort(files.begin(), files.end());
    for (const auto& p : files) {
        WeaponFormData d;
        std::string why;
        if (loadWeaponFormFile(p, d, &why)) out.push_back(std::move(d));
        else if (errors) errors->push_back(why);
    }
    return out;
}

WeaponFormKey mixFormKeys(const WeaponFormKey& a, const WeaponFormKey& b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    WeaponFormKey k;
    // The hand on an arc about the shoulder: its way turned, its reach eased (a straight line between two keys
    // either side of the body would go through it).
    const float la = glm::length(a.hand), lb = glm::length(b.hand);
    const glm::vec3 da = unit(a.hand, glm::vec3(0, 0, 1)), db = unit(b.hand, glm::vec3(0, 0, 1));
    const float dp = std::clamp(glm::dot(da, db), -1.0f, 1.0f);
    glm::vec3 dir;
    if (dp > 0.9995f) {
        dir = unit(glm::mix(da, db, t), da);
    } else {
        glm::vec3 axis = glm::cross(da, db);
        if (glm::length(axis) < 1e-5f) axis = glm::vec3(0, 1, 0); // opposite: round the front of the body
        dir = glm::angleAxis(std::acos(dp) * t, glm::normalize(axis)) * da;
    }
    k.hand = dir * glm::mix(la, lb, t);
    const glm::quat q = glm::slerp(bladeFrame(a.tip, a.edge), bladeFrame(b.tip, b.edge), t);
    k.tip = q * glm::vec3(0, 0, 1);
    k.edge = q * glm::vec3(0, 1, 0);
    k.twist = glm::mix(a.twist, b.twist, t);
    k.lean = glm::mix(a.lean, b.lean, t);
    // The elbows: from one key's way to the next (a key with none takes the usual way, so it eases home).
    // (the usual way of each key is by its hand's height: formMainElbowFor)
    auto elbowMix = [&](const glm::vec3& ea, const glm::vec3& eb, const glm::vec3& usualA, const glm::vec3& usualB) {
        if (ea == glm::vec3(0.0f) && eb == glm::vec3(0.0f)) return glm::vec3(0.0f);
        const glm::vec3 from = unit(ea, usualA), to = unit(eb, usualB);
        return unit(glm::mix(from, to, t), unit(glm::mix(usualA, usualB, t), usualA)); // (opposite ways: the usual way between them)
    };
    k.elbow = elbowMix(a.elbow, b.elbow, formMainElbowFor(a.hand), formMainElbowFor(b.hand));
    k.offElbow = elbowMix(a.offElbow, b.offElbow, formOffElbowFor(a.hand), formOffElbowFor(b.hand));
    k.shoulder = glm::mix(a.shoulder, b.shoulder, t);
    k.offShoulder = glm::mix(a.offShoulder, b.offShoulder, t);
    return k;
}

glm::vec3 formMainElbowFor(const glm::vec3& hand) {
    const float up = glm::smoothstep(0.05f, 0.3f, hand.y);
    return glm::normalize(glm::mix(formMainElbow(), glm::vec3(0.5f, 0.85f, -0.1f), up));
}

glm::vec3 formOffElbowFor(const glm::vec3& /*hand*/) {
    // Down and in, whatever the hand's height: raised like the main one (mirrored), the other forearm went into the head
    // on the ox guard (BodyContact longsword test: 5.8 cm left with body contact, against 3.5 to 3.7 with it down).
    return formOffElbow();
}

glm::quat weaponFormGripTurn(const WeaponFormData& data) {
    const glm::vec3 r = glm::radians(data.gripTurn);
    return glm::normalize(glm::angleAxis(r.y, glm::vec3(0, 1, 0)) * glm::angleAxis(r.x, glm::vec3(1, 0, 0)) * glm::angleAxis(r.z, glm::vec3(0, 0, 1)));
}

glm::mat3 weaponFormBladeAxes(const glm::vec3& along, const glm::vec3& edge) {
    const glm::vec3 z = unit(along, glm::vec3(0, 0, 1));
    glm::vec3 y = edge - z * glm::dot(edge, z);
    y = unit(y, std::abs(z.y) < 0.9f ? unit(glm::vec3(0, 1, 0) - z * z.y, glm::vec3(1, 0, 0)) : glm::vec3(1, 0, 0));
    return glm::mat3(glm::cross(y, z), y, z);
}

WeaponFormKey aimFormKey(const WeaponFormKey& k, float yaw, float pitch) {
    if (std::abs(yaw) < 1e-4f && std::abs(pitch) < 1e-4f) return k;
    const float cp = std::cos(glm::radians(pitch)), sp = std::sin(glm::radians(pitch));
    const float cy = std::cos(glm::radians(yaw)), sy = std::sin(glm::radians(yaw));
    // Up first (ahead toward up), then round to the right (ahead toward the right), written out: the body's frame
    // (x right, y up, z ahead) is the mirror of the model's, so no quaternion's handedness is trusted here.
    auto turned = [&](const glm::vec3& v) {
        const glm::vec3 p(v.x, v.y * cp + v.z * sp, -v.y * sp + v.z * cp);
        return glm::vec3(p.x * cy + p.z * sy, p.y, -p.x * sy + p.z * cy);
    };
    WeaponFormKey out = k;
    out.hand = turned(k.hand);
    out.tip = turned(k.tip);
    out.edge = turned(k.edge);
    out.twist = k.twist + yaw * 0.5f; // the chest goes half the way round with it
    if (k.elbow != glm::vec3(0.0f)) out.elbow = turned(k.elbow);
    if (k.offElbow != glm::vec3(0.0f)) out.offElbow = turned(k.offElbow);
    return out;
}

// ---- WeaponForm

WeaponForm::WeaponForm() : WeaponForm(std::make_shared<const WeaponFormData>(swordFormData())) {}

WeaponForm::WeaponForm(std::shared_ptr<const WeaponFormData> data) { setData(std::move(data)); }

void WeaponForm::setData(std::shared_ptr<const WeaponFormData> data) {
    m_data = data ? std::move(data) : std::make_shared<const WeaponFormData>(swordFormData());
    m_pose = WeaponFormPose{};
    m_pose.key = m_data->guard;
    m_from = m_data->guard;
    m_leadLeft = m_data->stance.leadLeft;
    m_pose.leadLeft = m_leadLeft;
    m_cutting = false;
    m_stepDone = true;
    m_step = FormStep::None;
    m_t = m_back = 0.0f;
    m_advanced = m_advanceTaken = 0.0f;
    m_drawn = m_drawTo = 1.0f;
    m_walkV = m_walkHips = glm::vec2(0.0f);
    m_walkTurn = 0.0f;
    for (int i = 0; i < 2; ++i) {
        m_walkShift[i] = glm::vec2(0.0f);
        m_walkSwing[i] = -1.0f;
    }
    m_drawRate = 0.0f;
}

void WeaponForm::change(std::shared_ptr<const WeaponFormData> data, float seconds) {
    if (!data || data == m_data) return;
    m_data = std::move(data);
    toGuard(seconds); // from where the blade is to the new guard
    // A step under way ends where the new stance stands (a pass lands, a lunge comes back), as toGuard does.
}

void WeaponForm::draw(float seconds) {
    m_drawTo = 1.0f;
    m_drawRate = 1.0f / std::max(seconds, 1e-3f);
}

void WeaponForm::sheathe(float seconds) {
    m_drawTo = 0.0f;
    m_drawRate = 1.0f / std::max(seconds, 1e-3f);
    if (m_cutting) toGuard(std::min(seconds, 0.25f));
}

void WeaponForm::start(SwingFrom from, float windup, float active, float recovery, float aimYaw, float aimPitch) {
    const WeaponFormAttack* a = &m_data->attack(from);
    if (!a->given) a = &m_data->attack(SwingFrom::Thrust);
    m_from = m_pose.key;
    const float yaw = std::clamp(aimYaw, -m_data->aimYaw, m_data->aimYaw), pitch = std::clamp(aimPitch, -m_data->aimPitch, m_data->aimPitch);
    m_keys[0] = aimFormKey(a->chamber, yaw * a->aimChamber, pitch * a->aimChamber);
    m_keys[1] = aimFormKey(a->strike, yaw * a->aimStrike, pitch * a->aimStrike);
    m_keys[2] = aimFormKey(a->end, yaw * a->aimEnd, pitch * a->aimEnd);
    m_windup = std::max(windup, 1e-3f);
    m_active = std::max(active, 1e-3f);
    m_recovery = std::max(recovery, 1e-3f);
    m_t = 0.0f;
    m_back = 0.0f;
    m_cutting = true;
    // The feet: one step at a time. A step still under way finishes; this attack then goes without its own.
    if (m_stepDone && m_data->stance.on && a->step != FormStep::None) {
        m_step = a->step;
        m_stepLength = a->stepLength;
        m_stepDone = false;
        m_stepClock = 0.0f;
        m_stepWindup = m_windup;
        m_stepActive = m_active;
        m_stepRecovery = m_recovery;
        m_pose.leadLeft = m_leadLeft;
        m_advanceTaken -= m_advanced; // the stances gone so far are counted from zero again
        m_advanced = 0.0f;
    } else if (m_stepDone) {
        m_step = FormStep::None;
    }
}

void WeaponForm::toGuard(float seconds) {
    m_from = m_pose.key;
    m_back = std::max(seconds, 1e-3f);
    m_t = 0.0f;
    m_cutting = false;
}

WeaponFormKey WeaponForm::keyAt(float t) const {
    const WeaponFormKey& guard = m_data->guard;
    if (!m_cutting) return m_back > 0.0f ? mixFormKeys(m_from, guard, smooth(t / m_back)) : guard;
    const float w = m_windup, a = m_active, follow = m_recovery / 3.0f, back = m_recovery - follow;
    if (t < w) return mixFormKeys(m_from, m_keys[0], smooth(t / w));
    t -= w;
    if (t < a) {
        const float u = t / a;
        return mixFormKeys(m_keys[0], m_keys[1], u * u); // gathering speed into the strike
    }
    t -= a;
    if (t < follow) {
        const float u = t / follow;
        return mixFormKeys(m_keys[1], m_keys[2], 1.0f - (1.0f - u) * (1.0f - u)); // the follow-through slowing
    }
    t -= follow;
    if (t < back) return mixFormKeys(m_keys[2], guard, smooth(t / back));
    return guard;
}

void WeaponForm::update(float dt) {
    dt = std::max(dt, 0.0f);
    m_t += dt;
    m_stepClock += dt;
    if (m_drawn != m_drawTo) {
        const float step = m_drawRate * dt;
        m_drawn = m_drawTo > m_drawn ? std::min(m_drawTo, m_drawn + step) : std::max(m_drawTo, m_drawn - step);
    }
    m_pose.drawn = smooth(m_drawn);
    m_pose.key = keyAt(m_t);
    // The edge leads the cut: through the strike and the follow-through the edge is turned into the way the blade
    // is going (the keys give the cut's line; this keeps the edge in its plane on every line the aim turns it to).
    // A thrust goes along its own blade, so nothing turns.
    if (m_cutting && m_t >= m_windup && m_t < m_windup + m_active + m_recovery / 3.0f) {
        constexpr float kAhead = 1.0f / 120.0f, kArm = 0.55f, kOut = 0.6f; // s; m an arm is, m up the blade
        const WeaponFormKey next = keyAt(m_t + kAhead);
        const glm::vec3 tip = unit(m_pose.key.tip, glm::vec3(0, 0, 1));
        glm::vec3 v = ((next.hand * kArm + next.tip * kOut) - (m_pose.key.hand * kArm + m_pose.key.tip * kOut)) / kAhead;
        v -= tip * glm::dot(v, tip);
        const float speed = glm::length(v);
        const float lead = smooth((speed - 1.0f) / 3.0f); // from 1 m/s, all of it by 4
        if (lead > 0.0f) m_pose.key.edge = unit(glm::mix(m_pose.key.edge, v / speed, lead), m_pose.key.edge);
    }
    // The hips turn first: where the chest will be hipLead from now.
    m_pose.hipTwist = keyAt(m_t + m_data->hipLead).twist;

    // The step, on the attack's clock: the weapon moves first, the foot lands with the strike ("sword, arm, body").
    // (On the clock of the attack the step began with: a chained attack starts m_t over, the foot goes on.)
    const float w = m_windup, a = m_active;
    if (!m_stepDone) {
        const float sw = m_stepWindup, sa = m_stepActive, follow = m_stepRecovery / 3.0f, st = m_stepClock;
        if (m_step == FormStep::Pass) {
            // A pass goes on to its end even when the attack is cut short (a foot in the air comes down ahead).
            const float from = sw * 0.6f, to = sw + sa + follow * 0.5f;
            const float clock = m_cutting ? st : to; // cut short: the foot lands now
            const float p = smooth((clock - from) / std::max(to - from, 1e-3f));
            m_pose.step = FormStep::Pass;
            m_pose.stepT = p;
            m_pose.stepLength = 1.0f;
            m_advanced = p;
            if (p >= 1.0f) {
                m_leadLeft = !m_leadLeft;
                m_stepDone = true;
            }
        } else if (m_step == FormStep::Lunge) {
            const float out0 = sw * 0.6f, out1 = sw + sa, back0 = sw + sa + follow, back1 = sw + sa + m_stepRecovery;
            float p = 0.0f;
            if (!m_cutting) p = 0.0f; // cut short: the foot comes back with the weapon
            else if (st < out1) p = smooth((st - out0) / std::max(out1 - out0, 1e-3f));
            else if (st < back0) p = 1.0f;
            else p = 1.0f - smooth((st - back0) / std::max(back1 - back0, 1e-3f));
            m_pose.step = FormStep::Lunge;
            m_pose.stepLength = m_stepLength;
            if (!m_cutting) {
                // Eased home over the way back to the guard.
                m_pose.stepT = m_pose.stepT * (1.0f - smooth(m_back > 0.0f ? m_t / m_back : 1.0f));
                if (m_pose.stepT < 1e-3f) m_stepDone = true;
            } else {
                m_pose.stepT = p;
                if (st >= back1) m_stepDone = true;
            }
        }
    }
    if (m_stepDone) {
        m_pose.step = FormStep::None;
        m_pose.stepT = 0.0f;
        m_pose.leadLeft = m_leadLeft;
    }
    if (m_cutting && m_t >= w + a + m_recovery) {
        m_cutting = false;
        m_back = 0.0f;
    }
    stepWalk(dt);
}

void WeaponForm::walk(float ahead, float right, float turn) {
    m_walkV = glm::vec2(std::isfinite(right) ? right : 0.0f, std::isfinite(ahead) ? ahead : 0.0f);
    m_walkTurn = std::isfinite(turn) ? turn : 0.0f;
}

// Walking in the guard. Everything is in stance depths in the body's frame (x to its right, y ahead). A foot on
// the floor stays where it is in the world, so in the body's frame it goes back as the body goes on; when it is
// too far from its place in the stance it steps after the body, one foot at a time. (Fencing's advance and
// retreat, and the gathering side step, come out of this rule; the feet keep their own sides.)
void WeaponForm::stepWalk(float dt) {
    const WeaponFormStance& st = m_data->stance;
    if (!st.on || dt <= 0.0f) return;
    const float ratio = st.depth > 1e-3f ? st.width / st.depth : 1.0f;
    const int lead = m_pose.leadLeft ? 0 : 1;
    glm::vec2 home[2];
    for (int i = 0; i < 2; ++i) home[i] = glm::vec2(i == 0 ? -0.5f * ratio : 0.5f * ratio, i == lead ? 0.5f : -0.5f);
    float lift[2] = { 0.0f, 0.0f };
    if (!m_stepDone || m_drawn <= 0.0f) {
        // An attack's own step has the feet (or the weapon is away: the clip's legs): what walking left eases out.
        const float keep = std::exp(-12.0f * dt);
        for (int i = 0; i < 2; ++i) {
            m_walkShift[i] *= keep;
            m_walkSwing[i] = -1.0f;
        }
    } else {
        const glm::vec2 v = m_walkV;
        // (A turn moves the feet's places too: about 0.7 stance depths from the middle.)
        const float speed = glm::length(v) + 0.7f * std::abs(m_walkTurn);
        const float c = std::cos(m_walkTurn * dt), sn = std::sin(m_walkTurn * dt);
        for (int i = 0; i < 2; ++i) {
            if (m_walkSwing[i] >= 0.0f) continue;
            // (A turn to the right by a: a point of the floor goes to the left in the body's frame.)
            const glm::vec2 was = home[i] + m_walkShift[i];
            const glm::vec2 now(was.x * c - was.y * sn, was.x * sn + was.y * c);
            m_walkShift[i] = now - v * dt - home[i];
        }
        // How far a foot may be left behind before it steps, and how long the step takes: longer, quicker steps the
        // faster the body goes. Sideways counts more (the feet must not close up).
        const float limit = std::clamp(0.14f + 0.12f * speed, 0.14f, 0.36f);
        const float swing = std::clamp(0.28f - 0.06f * speed, 0.12f, 0.28f);
        auto off = [](const glm::vec2& s) { return glm::length(glm::vec2(s.x * 1.25f, s.y)); };
        // Faster than the feet can follow (about 2.5 stance depths a second: a walk, not a run), a foot left too far
        // behind is drawn along the floor rather than the leg pulled straight.
        for (int i = 0; i < 2; ++i) {
            if (m_walkSwing[i] < 0.0f && off(m_walkShift[i]) > 0.6f) m_walkShift[i] *= 0.6f / off(m_walkShift[i]);
        }
        if (m_walkSwing[0] < 0.0f && m_walkSwing[1] < 0.0f) {
            const bool still = speed < 0.1f;
            // A foot steps early enough that the other, which waits on the floor meanwhile, is not left behind
            // further than the limit.
            const float most = still ? 0.04f : std::max(0.06f, limit - speed * swing);
            // How far a foot is behind: a foot ahead of its place the way the body goes is not (it has just stepped).
            const glm::vec2 way = glm::length(v) > 1e-4f ? glm::normalize(v) : glm::vec2(0.0f);
            auto behind = [&](int i) { return off(m_walkShift[i] - way * std::max(0.0f, glm::dot(m_walkShift[i], way))); };
            int pick = -1;
            for (int i = 0; i < 2; ++i) {
                if (behind(i) <= most) continue;
                if (pick < 0) {
                    pick = i;
                    continue;
                }
                const float d = behind(i) - behind(pick);
                // Both as far behind (setting off from the stance): the foot on the side the body goes steps first.
                if (d > 1e-3f || (d > -1e-3f && glm::dot(home[i], v) > glm::dot(home[pick], v))) pick = i;
            }
            if (pick >= 0) {
                // (Hurried when the other foot, waiting on the floor, would be left too far behind meanwhile: a sudden
                // change of direction.)
                const float room = (0.5f - behind(1 - pick)) / std::max(speed * 1.25f, 1e-3f);
                m_walkTime = std::clamp(std::min(swing, room), 0.08f, swing);
                glm::vec2 to(0.0f);
                if (!still && glm::length(v) > 1e-4f) {
                    to = way * std::min(0.85f * limit, glm::length(v) * 0.45f);
                    to.x /= 1.25f;
                }
                if (!still) {
                    // Turning: the foot lands where its place will be in a fifth of a second (ahead of the turn).
                    const float a = std::clamp(m_walkTurn * 0.2f, -0.5f, 0.5f);
                    to += glm::vec2(home[pick].x * std::cos(a) + home[pick].y * std::sin(a), -home[pick].x * std::sin(a) + home[pick].y * std::cos(a)) - home[pick];
                }
                // It lands no nearer the other foot than six tenths of the stance's width (that one goes on back
                // while this one is in the air).
                const int other = 1 - pick;
                const float otherX = home[other].x + m_walkShift[other].x - v.x * m_walkTime;
                const float gap = 0.6f * ratio;
                if (pick == 0) to.x = std::min(to.x, otherX - gap - home[0].x);
                else to.x = std::max(to.x, otherX + gap - home[1].x);
                m_walkFrom[pick] = m_walkShift[pick];
                m_walkTo[pick] = to;
                m_walkSwing[pick] = 0.0f;
            }
        }
        for (int i = 0; i < 2; ++i) {
            if (m_walkSwing[i] < 0.0f) continue;
            m_walkSwing[i] += dt / std::max(m_walkTime, 1e-3f);
            const float p = smooth(std::min(m_walkSwing[i], 1.0f));
            m_walkShift[i] = glm::mix(m_walkFrom[i], m_walkTo[i], p);
            lift[i] = std::sin(kPi * std::min(m_walkSwing[i], 1.0f));
            if (m_walkSwing[i] >= 1.0f) {
                m_walkSwing[i] = -1.0f;
                lift[i] = 0.0f;
            }
        }
    }
    // The hips stay between the feet, eased (a tenth of a second) so they do not stop and go with every step.
    m_walkHips += (0.5f * (m_walkShift[0] + m_walkShift[1]) - m_walkHips) * (1.0f - std::exp(-dt / 0.10f));
    for (int i = 0; i < 2; ++i) {
        m_pose.footShift[i] = m_walkShift[i];
        m_pose.footLift[i] = lift[i];
    }
    m_pose.hipsShift = m_walkHips;
}

float WeaponForm::takeAdvance() {
    const float d = m_advanced - m_advanceTaken;
    m_advanceTaken = m_advanced;
    return d;
}

// ---- the body

WeaponFormRig weaponFormRig(const ModelData& rig) {
    WeaponFormRig r;
    r.arm[0] = TwoBoneChain{ boneOf(rig, "upperarm_l"), boneOf(rig, "lowerarm_l"), boneOf(rig, "hand_l") };
    r.arm[1] = TwoBoneChain{ boneOf(rig, "upperarm_r"), boneOf(rig, "lowerarm_r"), boneOf(rig, "hand_r") };
    r.leg[0] = TwoBoneChain{ boneOf(rig, "thigh_l"), boneOf(rig, "calf_l"), boneOf(rig, "foot_l") };
    r.leg[1] = TwoBoneChain{ boneOf(rig, "thigh_r"), boneOf(rig, "calf_r"), boneOf(rig, "foot_r") };
    r.ball[0] = boneOf(rig, "ball_l");
    r.ball[1] = boneOf(rig, "ball_r");
    r.pelvis = boneOf(rig, "pelvis");
    r.spine[0] = boneOf(rig, "spine_01");
    r.spine[1] = boneOf(rig, "spine_02");
    r.spine[2] = boneOf(rig, "spine_03");
    r.neck = boneOf(rig, "neck_01");
    r.head = boneOf(rig, "head");
    // Lengths from the rest pose.
    std::vector<glm::mat4> rest(rig.bones.size(), glm::mat4(1.0f));
    for (size_t b = 0; b < rig.bones.size(); ++b) {
        const int p = rig.bones[b].parent;
        rest[b] = p >= 0 ? rest[static_cast<size_t>(p)] * rig.bones[b].localRest : rig.bones[b].localRest;
    }
    auto length = [&](const TwoBoneChain& c) {
        if (!c.valid()) return 0.0f;
        const glm::vec3 a(rest[static_cast<size_t>(c.upper)][3]), b(rest[static_cast<size_t>(c.lower)][3]), e(rest[static_cast<size_t>(c.end)][3]);
        return glm::length(b - a) + glm::length(e - b);
    };
    float ankle = 0.0f;
    int ankles = 0;
    for (int s = 0; s < 2; ++s) {
        r.armLength[s] = length(r.arm[s]);
        r.legLength[s] = length(r.leg[s]);
        if (r.leg[s].valid()) {
            ankle += rest[static_cast<size_t>(r.leg[s].end)][3].y;
            ++ankles;
        }
    }
    r.ankleHeight = ankles > 0 ? std::max(0.0f, ankle / static_cast<float>(ankles)) : 0.0f;
    return r;
}

WeaponFormResult applyWeaponForm(const ModelData& rig, std::vector<glm::mat4>& bones, const WeaponFormRig& parts, const WeaponFormData& data,
                                 const WeaponFormPose& form, const glm::vec3& alongInHand, const glm::vec3& edgeInHand, bool left, float weight,
                                 float unitsPerMetre, const BodyContact* self, WeaponFormContactState* state) {
    WeaponFormResult result;
    const float units = unitsPerMetre > 1e-6f ? unitsPerMetre : 1.0f; // model units in a metre
    result.unitsPerMetre = units;
    const float offHand = data.offHand * units;
    weight = std::clamp(weight, 0.0f, 1.0f) * std::clamp(form.drawn, 0.0f, 1.0f);
    if (!parts.valid() || bones.size() != rig.bones.size()) return result;
    const int mainSide = left ? 0 : 1, offSide = 1 - mainSide;
    // The body's frame: ahead the way the model faces (level), up, and its right.
    const glm::vec3 F = unit(modelForward(rig) * glm::vec3(1, 0, 1), glm::vec3(0, 0, 1)), U(0, 1, 0);
    const glm::vec3 R = glm::cross(F, U);
    const float side = left ? -1.0f : 1.0f;
    auto toModel = [&](const glm::vec3& v) { return R * (v.x * side) + U * v.y + F * v.z; };
    // A turn about up by `degrees` to the body's right (the fighter's own right; a left-handed form's is mirrored).
    const float rightSign = glm::dot(glm::cross(U, F), R * side) >= 0.0f ? 1.0f : -1.0f;
    auto yaw = [&](float degrees) { return glm::angleAxis(glm::radians(degrees) * rightSign, U); };
    const glm::vec3 bowAxis = unit(glm::cross(U, F), glm::vec3(1, 0, 0)); // + about it tips up toward ahead

    auto report = [&](const std::vector<glm::mat4>& w) {
        for (int s = 0; s < 2; ++s) {
            result.hand[s] = glm::vec3(w[static_cast<size_t>(parts.arm[s].end)][3]);
            if (parts.leg[s].valid()) result.foot[s] = glm::vec3(w[static_cast<size_t>(parts.leg[s].end)][3]);
        }
        if (parts.pelvis >= 0) result.pelvis = glm::vec3(w[static_cast<size_t>(parts.pelvis)][3]);
        result.handsApart = glm::length(result.hand[0] - result.hand[1]) / units;
        if (parts.hasLegs()) {
            result.balance = std::max(0.0f, flatDistance(result.pelvis, result.foot[0], result.foot[1]) / units - kFootHalf);
            // The fighter's own left foot against its right one, along its right.
            const float across = glm::dot(result.foot[1] - result.foot[0], R);
            const float legs = 0.5f * (parts.legLength[0] + parts.legLength[1]);
            result.feetCrossed = across < 0.0f;
            result.feetInLine = std::abs(across) < data.stance.width * legs / 3.0f;
        }
    };
    if (weight <= 0.0f) {
        report(bones);
        return result;
    }

    const Pose clip = weight < 0.999f ? poseFromModel(rig, bones) : Pose{};
    Body body{ rig, poseFromModel(rig, bones), bones };
    const float legs = 0.5f * (parts.legLength[0] + parts.legLength[1]);

    // 1. The feet and the hips.
    const float stepT = std::clamp(form.stepT, 0.0f, 1.0f);
    // +1 the fighter's left foot leads, -1 its right one; through a pass it goes from one to the other.
    float lead = form.leadLeft ? 1.0f : -1.0f;
    if (form.step == FormStep::Pass) lead *= 1.0f - 2.0f * stepT;
    const float hipYaw = data.stance.on && parts.hasLegs() ? data.stance.hipTurn * lead + form.hipTwist * kHipShare : form.hipTwist * kHipShare;
    if (data.stance.on && parts.hasLegs() && legs > 1e-3f) {
        const WeaponFormStance& st = data.stance;
        const float W = st.width * legs, D = st.depth * legs;
        // Body frame (a right-handed fighter's): foot 0 its left (x = -W/2), foot 1 its right. Mirrored for a left-handed one
        // by toModel, so the bones swap sides too.
        glm::vec3 foot[2] = { { -0.5f * W, 0.0f, 0.0f }, { 0.5f * W, 0.0f, 0.0f } };
        float toe[2] = { 0.0f, 0.0f }; // degrees each foot is turned out to its own side
        const int leadFoot = form.leadLeft ? 0 : 1, rearFoot = 1 - leadFoot;
        float hipsAhead = 0.1f * D, hipsDown = st.crouch * legs;
        if (form.step == FormStep::Pass) {
            // The lead foot stays where it stands (the body goes over it: in the body's frame it goes back), the rear one
            // swings past on its own side and lands a stance ahead.
            foot[leadFoot].z = 0.5f * D - stepT * D;
            foot[rearFoot].z = -0.5f * D + stepT * D;
            foot[rearFoot].y = st.lift * legs * std::sin(kPi * stepT);
            toe[leadFoot] = glm::mix(st.leadToe, st.rearToe, stepT);
            toe[rearFoot] = glm::mix(st.rearToe, st.leadToe, stepT);
            hipsAhead = 0.1f * D * (1.0f - 2.0f * stepT) * (1.0f - 2.0f * stepT); // over the standing foot in the middle of it
        } else {
            foot[leadFoot].z = 0.5f * D;
            foot[rearFoot].z = -0.5f * D;
            toe[leadFoot] = st.leadToe;
            toe[rearFoot] = st.rearToe;
            if (form.step == FormStep::Lunge) {
                const float reach = stepT * form.stepLength * D;
                foot[leadFoot].z += reach;
                foot[leadFoot].y = 0.3f * st.lift * legs * std::sin(kPi * stepT);
                hipsAhead += 0.5f * reach; // the hips go with it, between the feet
                hipsDown += 0.04f * legs * stepT;
            }
        }
        // Walking in the guard: each foot where it stands on the floor (WeaponForm::walk), the hips between them.
        for (int s = 0; s < 2; ++s) {
            result.footDown[left ? 1 - s : s] = form.footLift[s] == 0.0f;
            foot[s].x += form.footShift[s].x * D;
            foot[s].z += form.footShift[s].y * D;
            foot[s].y += st.lift * legs * std::clamp(form.footLift[s], 0.0f, 1.0f);
        }
        // The hips: between the feet, a little toward the lead one, lowered so both knees bend; turned from the lead side.
        const glm::vec3 hips = body.at(parts.pelvis);
        const glm::vec3 between = toModel(glm::vec3(form.hipsShift.x * D, 0.0f, 0.5f * (foot[0].z + foot[1].z) - 0.5f * (form.footShift[0].y + form.footShift[1].y) * D + form.hipsShift.y * D + hipsAhead));
        glm::vec3 delta = between - hips;
        delta.y = -hipsDown;
        // Feet further apart than the legs reach from this height (a long step while walking in the guard): the hips
        // sink until both feet are on the floor, as a wide stance does.
        float sink = 0.0f;
        for (int s = 0; s < 2; ++s) {
            const int bone = left ? 1 - s : s;
            const TwoBoneChain& leg = parts.leg[bone];
            const float reach = 0.985f * parts.legLength[bone];
            if (!leg.valid() || !(reach > 1e-4f)) continue;
            const glm::vec3 hip = body.at(leg.upper) + delta;
            const glm::vec3 ankle = toModel(foot[s]) + U * parts.ankleHeight;
            const glm::vec3 flat = (ankle - hip) - U * glm::dot(ankle - hip, U);
            const float up = hip.y - ankle.y, far = glm::length(flat);
            if (far * far + up * up <= reach * reach || up <= 0.0f) continue;
            const float can = std::sqrt(std::max(reach * reach - far * far, 0.0f));
            sink = std::max(sink, up - can);
        }
        delta.y -= std::min(sink, 0.25f * legs);
        body.move(parts.pelvis, delta);
        body.turn(parts.pelvis, yaw(hipYaw));
        for (int s = 0; s < 2; ++s) {
            const int bone = left ? 1 - s : s; // the fighter's own left / right leg
            const TwoBoneChain& leg = parts.leg[bone];
            const glm::quat footWas = rotationOf(body.world[static_cast<size_t>(leg.end)]);
            const float out = s == 0 ? -toe[s] : toe[s]; // the left foot turns out to the left
            const glm::vec3 toeWay = unit(toModel(glm::vec3(std::sin(glm::radians(out)), 0.0f, std::cos(glm::radians(out)))), F);
            const glm::vec3 ankle = toModel(foot[s]) + U * parts.ankleHeight;
            body.reach(leg, ankle, toeWay + U * 0.15f, F); // the knee over the toes
            // The foot keeps the clip's flat sole, turned to its toe line.
            glm::quat sole = footWas;
            const int ball = parts.ball[bone];
            glm::vec3 clipToe = F;
            if (ball >= 0) {
                // Where the clip's foot pointed: its ball from its ankle, as the foot was turned before the leg moved.
                const glm::vec3 inFoot = glm::vec3(glm::inverse(body.world[static_cast<size_t>(leg.end)]) * glm::vec4(body.at(ball), 1.0f));
                clipToe = unit((footWas * inFoot) * glm::vec3(1, 0, 1), F);
            }
            sole = turnBetween(clipToe, toeWay) * footWas;
            body.setTurn(leg.end, sole);
        }
    } else if (parts.pelvis >= 0 && std::abs(hipYaw) > 1e-3f) {
        // No stance: the hips still lead the chest; the thighs are turned back so the clip's feet stay put.
        body.turn(parts.pelvis, yaw(hipYaw));
        for (int s = 0; s < 2; ++s)
            if (parts.leg[s].valid()) body.turn(parts.leg[s].upper, yaw(-hipYaw));
    }

    // 2. The chest: turned to the key's twist (the hips have their share already), bowed by its lean.
    const float chestYaw = form.key.twist + (data.stance.on && parts.hasLegs() ? data.stance.hipTurn * lead * 0.5f : 0.0f);
    int spines = 0;
    for (const int b : parts.spine) spines += b >= 0 ? 1 : 0;
    if (spines > 0) {
        const float each = (chestYaw - hipYaw) / static_cast<float>(spines), bow = form.key.lean / static_cast<float>(spines);
        for (const int b : parts.spine) {
            if (b < 0) continue;
            body.turn(b, yaw(each));
            if (std::abs(bow) > 1e-3f) body.turn(b, glm::angleAxis(glm::radians(bow), yaw(chestYaw) * bowAxis));
        }
    }
    // The head stays on the aim: most of the chest's turn and bow taken back.
    {
        const int headBones[2] = { parts.neck, parts.head };
        int n = 0;
        for (const int b : headBones) n += b >= 0 ? 1 : 0;
        for (const int b : headBones) {
            if (b < 0) continue;
            body.turn(b, yaw(-chestYaw * kHeadKeeps / static_cast<float>(n)));
            if (std::abs(form.key.lean) > 1e-3f) body.turn(b, glm::angleAxis(glm::radians(-form.key.lean * 0.7f / static_cast<float>(n)), bowAxis));
        }
    }

    // 2b. The shoulders (the key's shoulder, offShoulder): each collarbone raised and brought forward before the arms
    // reach, so the hands' places (from the shoulders) go with them.
    for (const auto& [arm, degrees] : { std::pair<int, glm::vec2>{ mainSide, form.key.shoulder }, { offSide, form.key.offShoulder } }) {
        if (degrees == glm::vec2(0.0f) || !parts.arm[arm].valid()) continue;
        const int clavicle = rig.bones[static_cast<size_t>(parts.arm[arm].upper)].parent;
        if (clavicle < 0 || std::find(std::begin(parts.spine), std::end(parts.spine), clavicle) != std::end(parts.spine) || clavicle == parts.neck)
            continue; // no collarbone of its own: the arm hangs from the chest
        const glm::vec3 out = unit((body.at(parts.arm[arm].upper) - body.at(clavicle)) * glm::vec3(1, 0, 1), R);
        // (About out x up the shoulder goes up; about out x ahead, forward: a turn about a x b takes a toward b.)
        const glm::vec3 chestAhead = yaw(chestYaw) * F;
        body.turn(clavicle, glm::angleAxis(glm::radians(degrees.y), unit(glm::cross(out, chestAhead), U)) *
                                glm::angleAxis(glm::radians(degrees.x), unit(glm::cross(out, U), F)));
    }

    // 3. The main arm: the hand to the key, the blade along its tip, the edge leading.
    const TwoBoneChain& mainArm = parts.arm[mainSide];
    const float armLength = parts.armLength[mainSide] > 1e-3f ? parts.armLength[mainSide]
                                                              : glm::length(body.at(mainArm.lower) - body.at(mainArm.upper)) + glm::length(body.at(mainArm.end) - body.at(mainArm.lower));
    const glm::vec3 tipWay = unit(toModel(form.key.tip), F), edgeWay = toModel(form.key.edge);
    const glm::quat blade = bladeFrame(tipWay, edgeWay);
    // The other hand's grip from the main hand: along the weapon, and off its line by offHandShift (blade axes).
    const glm::vec3 gripOff = blade * glm::vec3(data.offHandShift.x * units, data.offHandShift.y * units, offHand);
    glm::vec3 mainWant = body.at(mainArm.upper) + toModel(form.key.hand) * armLength;
    // The elbows' ways: the key's own (the Weapon Styles view sets them), else down and a little out (main) or in.
    // (A key without its own: by the hand's height, so a high guard's elbows rise; weapon arts design B, 2026-12-05.)
    const glm::vec3 mainBend = toModel(form.key.elbow != glm::vec3(0.0f) ? form.key.elbow : formMainElbowFor(form.key.hand)),
                    offBend = toModel(form.key.offElbow != glm::vec3(0.0f) ? form.key.offElbow : formOffElbowFor(form.key.hand));
    const bool twoHands = data.hands >= 2 && parts.arm[offSide].valid();
    if (twoHands) {
        // Both hands are anchors on the weapon: where the other arm can't reach its grip, the whole weapon comes toward
        // that shoulder until it can (the hands never leave it).
        const TwoBoneChain& offArm = parts.arm[offSide];
        const float offLength = parts.armLength[offSide] > 1e-3f ? parts.armLength[offSide] : armLength;
        for (int pass = 0; pass < 2; ++pass) {
            const glm::vec3 grip = mainWant + gripOff;
            const glm::vec3 toShoulder = body.at(offArm.upper) - grip;
            const float over = glm::length(toShoulder) - 0.90f * offLength; // (0.9: that elbow keeps a bend, about 130 degrees)
            if (over <= 0.0f) break;
            mainWant += unit(toShoulder, F) * over;
        }
    }
    result.handWant[mainSide] = mainWant;
    result.handUsed[mainSide] = true;
    body.reach(mainArm, mainWant, mainBend, F);
    const glm::quat mainTurn = glm::normalize(blade * glm::inverse(bladeFrame(alongInHand, edgeInHand)));
    body.setTurn(mainArm.end, mainTurn);

    // 4. The other hand onto the weapon: its grip mirrors the main hand's (from the rest pose, whatever way the rig's
    // bone axes point), so its thumb is toward the blade and its knuckles to the edge as well.
    glm::quat offTurn(1.0f, 0.0f, 0.0f, 0.0f);
    if (twoHands) {
        const TwoBoneChain& offArm = parts.arm[offSide];
        const glm::vec3 grip = body.at(mainArm.end) + gripOff;
        result.handWant[offSide] = grip;
        result.handUsed[offSide] = true;
        body.reach(offArm, grip, offBend, F);
        std::vector<glm::mat4> rest(rig.bones.size(), glm::mat4(1.0f));
        for (size_t b = 0; b < rig.bones.size(); ++b) {
            const int p = rig.bones[b].parent;
            rest[b] = p >= 0 ? rest[static_cast<size_t>(p)] * rig.bones[b].localRest : rig.bones[b].localRest;
        }
        const glm::quat restMain = rotationOf(rest[static_cast<size_t>(mainArm.end)]), restOff = rotationOf(rest[static_cast<size_t>(offArm.end)]);
        const glm::vec3 across = unit(R, glm::vec3(1, 0, 0));
        auto mirrored = [&](const glm::vec3& inMain) {
            const glm::vec3 w = restMain * inMain;
            return glm::inverse(restOff) * (w - across * (2.0f * glm::dot(w, across)));
        };
        offTurn = glm::normalize(blade * glm::inverse(bladeFrame(mirrored(alongInHand), mirrored(edgeInHand))));
        body.setTurn(offArm.end, offTurn);
    }

    // 4b. One hand on the weapon: the free hand where the style keeps it (a fist on the hip, behind the back).
    const bool freeHand = !twoHands && data.hasFreeHand && parts.arm[offSide].valid();
    glm::vec3 freeWant(0.0f);
    if (freeHand) {
        const TwoBoneChain& offArm = parts.arm[offSide];
        const float offLength = parts.armLength[offSide] > 1e-3f ? parts.armLength[offSide] : armLength;
        freeWant = body.at(offArm.upper) + toModel(data.freeHand) * offLength;
        result.handWant[offSide] = freeWant; // (handUsed stays false: it is not on the weapon)
        body.reach(offArm, freeWant, offBend, F);
    }

    // 4c. Body contact (khy/BodyContact.h): the arms may touch the body, they cannot go through it. First each elbow
    // swings round its shoulder-hand line (the hands stay where they are, on the weapon) to the nearest place its arm
    // is clear; where no elbow place clears it, the hand itself is inside, and the weapon (both hands with it) or the
    // free hand moves out of the body the way the contact points.
    if (self && self->valid()) {
        const TwoBoneChain& offArm = parts.arm[offSide];
        const bool offMoves = twoHands || freeHand;
        const std::vector<int> mainBones = { mainArm.upper, mainArm.lower, mainArm.end };
        const std::vector<int> offBones = { offArm.upper, offArm.lower, offArm.end };
        auto swung = [&](const glm::vec3& bend, const TwoBoneChain& c, const glm::vec3& target, float degrees) {
            if (degrees == 0.0f) return bend;
            return glm::angleAxis(glm::radians(degrees), unit(target - body.at(c.upper), F)) * bend;
        };
        auto placeMain = [&](const glm::vec3& at, float swivel) {
            body.reach(mainArm, at, swung(mainBend, mainArm, at, swivel), F);
            body.setTurn(mainArm.end, mainTurn);
        };
        auto placeOff = [&](const glm::vec3& freeAt, float swivel) {
            if (twoHands) {
                const glm::vec3 grip = body.at(mainArm.end) + gripOff;
                body.reach(offArm, grip, swung(offBend, offArm, grip, swivel), F);
                body.setTurn(offArm.end, offTurn);
            } else if (freeHand) {
                body.reach(offArm, freeAt, swung(offBend, offArm, freeAt, swivel), F);
            }
        };
        // Two hands on one weapon are joined by it: each arm ignores the other hand (and its fingers).
        const std::vector<int> notMain = twoHands ? std::vector<int>{ offArm.end } : std::vector<int>{};
        const std::vector<int> notOff = twoHands ? std::vector<int>{ mainArm.end } : std::vector<int>{};
        auto mainDepth = [&]() { return self->deepest(body.world, mainBones, notMain); };
        auto offDepth = [&]() { return offMoves ? self->deepest(body.world, offBones, notOff) : BodyContact::Touch{}; };
        result.selfBefore = std::max(mainDepth().depth, offDepth().depth);
        const bool was = state && (state->swivel[0] != 0.0f || state->swivel[1] != 0.0f || glm::dot(state->shift, state->shift) > 0.0f ||
                                   glm::dot(state->freeShift, state->freeShift) > 0.0f);
        if (state && state->measureOnly) {
            result.selfAfter = result.selfBefore;
        } else if (result.selfBefore > 0.0f || was) {
            // From last frame's answer (the elbows where they were swung to, the hand where it had given way, both
            // easing home), so the arm does not flick from one side of the body to the other between two frames.
            float swivel[2] = { state ? state->swivel[0] : 0.0f, state ? state->swivel[1] : 0.0f }; // 0 main, 1 other
            const float swivelWas[2] = { swivel[0], swivel[1] };
            const glm::vec3 shiftWas = state ? state->shift * 0.85f : glm::vec3(0.0f);
            const float offLength = parts.armLength[offSide] > 1e-3f ? parts.armLength[offSide] : armLength;
            const float reachLimit = 0.35f * armLength; // the most a hand gives way
            // A place for the main hand both arms can hold the weapon at (as step 3: the weapon comes toward the other
            // shoulder until that arm reaches its grip), no farther than the hand may give way.
            auto held = [&](glm::vec3 at, const glm::vec3& want) {
                if (const float far = glm::length(at - want); far > reachLimit) at = want + (at - want) * (reachLimit / far);
                if (twoHands) {
                    for (int pass = 0; pass < 3; ++pass) {
                        const glm::vec3 toShoulder = body.at(offArm.upper) - (at + gripOff);
                        const float over = glm::length(toShoulder) - 0.90f * offLength;
                        if (over <= 0.0f) break;
                        at += unit(toShoulder, F) * over;
                    }
                }
                const glm::vec3 fromShoulder = at - body.at(mainArm.upper);
                if (const float far = glm::length(fromShoulder); far > 0.98f * armLength) at = body.at(mainArm.upper) + fromShoulder * (0.98f * armLength / far);
                return at;
            };
            // What gives way: the weapon (0: the main hand, the other hand with it), or the free hand (1).
            glm::vec3 shift[2] = { shiftWas, state ? state->freeShift * 0.85f : glm::vec3(0.0f) };
            auto placeAll = [&]() {
                placeMain(held(mainWant + shift[0], mainWant), swivel[0]);
                glm::vec3 freeAt = freeWant + shift[1];
                if (const float far = glm::length(shift[1]); far > reachLimit) freeAt = freeWant + shift[1] * (reachLimit / far);
                placeOff(freeAt, swivel[1]);
            };
            struct Worst {
                BodyContact::Touch touch;
                int arm = 0; // whose hand gives way for it
            };
            auto worst = [&]() {
                const BodyContact::Touch m = mainDepth(), o = offDepth();
                return o.depth > m.depth ? Worst{ o, freeHand ? 1 : 0 } : Worst{ m, 0 };
            };
            // The elbow place nearest to home that is clear, within 30 degrees of last frame's; else the least deep.
            auto bestSwivel = [&](int arm) {
                float best = swivel[arm], bestCost = 1e30f;
                for (const float turn : { 0.0f, -15.0f, 15.0f, -30.0f, 30.0f }) {
                    const float s = std::clamp(swivelWas[arm] + turn, -90.0f, 90.0f);
                    swivel[arm] = s;
                    placeAll();
                    // (The main arm carries the other hand's grip with it: both count for it.)
                    const float deep = arm == 0 ? worst().touch.depth : offDepth().depth;
                    const float cost = deep * 1000.0f / std::max(self->height(), 1e-6f) + std::abs(s) * 0.02f;
                    if (cost < bestCost - 1e-4f) {
                        bestCost = cost;
                        best = s;
                    }
                }
                swivel[arm] = best;
            };
            const float perHeight = 1.0f / std::max(self->height(), 1e-6f);
            // Most frames are like the one before: last frame's answer eased one step toward home is tried first, then
            // last frame's answer as it was. Only when neither is clear is the search below run.
            bool settled = false;
            if (was && state) {
                const glm::vec3 eased[2] = { shift[0], shift[1] };
                for (int arm = 0; arm < 2; ++arm) swivel[arm] = swivelWas[arm] > 0.0f ? std::max(0.0f, swivelWas[arm] - 15.0f) : std::min(0.0f, swivelWas[arm] + 15.0f);
                placeAll();
                settled = worst().touch.depth <= 0.0f;
                if (!settled) {
                    swivel[0] = swivelWas[0];
                    swivel[1] = swivelWas[1];
                    shift[0] = state->shift;
                    shift[1] = state->freeShift;
                    placeAll();
                    settled = worst().touch.depth <= 0.0f;
                    if (!settled) {
                        shift[0] = eased[0];
                        shift[1] = eased[1];
                    }
                }
            }
            for (int pass = 0; pass < 2 && !settled; ++pass) {
                bestSwivel(0);
                if (offMoves) bestSwivel(1);
                placeAll();
                const Worst w = worst();
                if (w.touch.depth <= 0.0f) break;
                // Still inside with the best elbows: the hand gives way. Which way is tried, not assumed: the way out
                // of the piece it is in, straight ahead, between the two, and ahead and out to the weapon's side, each
                // at four distances, next to staying and to where it had given way last frame. The nearest place that
                // is clear wins (near to home and near to last frame's); with none clear, the least deep.
                const glm::vec3 ways[4] = { w.touch.out, F, unit(w.touch.out + F, F), unit(F + R * (side * 0.7f), F) };
                const glm::vec3 from = shift[w.arm];
                glm::vec3 best = from;
                float bestCost = 1e30f;
                auto tryShift = [&](const glm::vec3& to) {
                    shift[w.arm] = to;
                    placeAll();
                    const float cost = worst().touch.depth * perHeight * 100.0f + glm::length(to) * perHeight + 0.5f * glm::length(to - from) * perHeight;
                    if (cost < bestCost) {
                        bestCost = cost;
                        best = to;
                    }
                };
                tryShift(from);
                tryShift(glm::vec3(0.0f));
                for (const glm::vec3& way : ways)
                    for (const float far : { 0.2f, 0.45f, 0.7f, 1.0f }) tryShift(way * (far * reachLimit));
                // Halved back toward home while it stays clear.
                shift[w.arm] = best;
                placeAll();
                if (worst().touch.depth <= 0.0f) {
                    float inside = 0.0f, clear = 1.0f;
                    for (int k = 0; k < 3; ++k) {
                        const float mid = 0.5f * (inside + clear);
                        shift[w.arm] = best * mid;
                        placeAll();
                        (worst().touch.depth <= 0.0f ? clear : inside) = mid;
                    }
                    best *= clear;
                }
                shift[w.arm] = best;
                placeAll();
            }
            result.selfAfter = worst().touch.depth;
            result.selfShift = std::max(glm::length(body.at(mainArm.end) - mainWant), freeHand ? glm::length(shift[1]) : 0.0f);
            result.selfSwivel[mainSide] = swivel[0];
            result.selfSwivel[offSide] = swivel[1];
            if (state) {
                const float tiny = 1e-6f * armLength * armLength;
                state->swivel[0] = swivel[0];
                state->swivel[1] = swivel[1];
                state->shift = glm::dot(shift[0], shift[0]) > tiny ? shift[0] : glm::vec3(0.0f);
                state->freeShift = glm::dot(shift[1], shift[1]) > tiny ? shift[1] : glm::vec3(0.0f);
            }
        }
    }

    // 5. Part of the clip's body kept (taking the weapon up or putting it away).
    if (weight < 0.999f && clip.size() == body.pose.size()) {
        for (size_t b = 0; b < clip.size(); ++b) {
            body.pose[b].t = glm::mix(clip[b].t, body.pose[b].t, weight);
            body.pose[b].r = glm::slerp(clip[b].r, body.pose[b].r, weight);
        }
        bones = poseToModel(rig, body.pose);
    }
    // 6. The hands' own pose (data.handPose): the fingers round the grip, the other hand's wrist. Each turn is in the
    // bone's own axes, parents before children; whatever hangs from a turned bone goes with it.
    if (!left && !data.handPose.empty() && weight > 0.0f) {
        const auto inHands = [&](int b) {
            for (int p = b; p >= 0; p = rig.bones[static_cast<size_t>(p)].parent)
                if (p == parts.arm[0].end || p == parts.arm[1].end) return true;
            return false;
        };
        std::vector<std::pair<int, glm::quat>> turns;
        for (const auto& [name, degrees] : data.handPose) {
            const int b = boneOfKey(rig, name);
            if (b < 0 || static_cast<size_t>(b) >= bones.size() || b == mainArm.end || !inHands(b)) continue;
            const glm::vec3 r = glm::radians(degrees * std::min(weight, 1.0f));
            turns.emplace_back(b, glm::angleAxis(r.y, glm::vec3(0, 1, 0)) * glm::angleAxis(r.x, glm::vec3(1, 0, 0)) * glm::angleAxis(r.z, glm::vec3(0, 0, 1)));
        }
        std::sort(turns.begin(), turns.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        for (const auto& [b, q] : turns) {
            const glm::mat4 was = bones[static_cast<size_t>(b)];
            const glm::mat4 now = was * glm::mat4_cast(q);
            const glm::mat4 move = now * glm::inverse(was);
            for (size_t c = static_cast<size_t>(b) + 1; c < bones.size() && c < rig.bones.size(); ++c) {
                bool under = false;
                for (int p = rig.bones[c].parent; p >= 0; p = rig.bones[static_cast<size_t>(p)].parent)
                    if (p == b) {
                        under = true;
                        break;
                    }
                if (under) bones[c] = move * bones[c];
            }
            bones[static_cast<size_t>(b)] = now;
        }
    }
    result.tip = glm::normalize(glm::mat3(bones[static_cast<size_t>(mainArm.end)]) * alongInHand);
    result.edge = glm::normalize(glm::mat3(bones[static_cast<size_t>(mainArm.end)]) * edgeInHand);
    report(bones);
    return result;
}

} // namespace khy
