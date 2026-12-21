// combat.*: melee combat for Lua (khy/ScriptCombat.h, docs/COMBAT.md, task 175).
#include "khy/ScriptCombat.h"

#include "khy/Equipment.h"
#include "khy/LuaAux.h"
#include "khy/ModelAsset.h"
#include "khy/ModelShape.h"
#include "khy/ScriptVM.h"
#include "khy/modules/ModelModule.h"

#include <lua.h>

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <system_error>

namespace khy {

namespace {

// Degrees: how far a wrist turns a held blade off the line of the hand (a fist round a handle, Kees's b64 dungeon film).
constexpr float kMaxWristTurn = 55.0f;

// A style's own grip (WeaponFormData::grip, gripTurn) in the item's space: the item moved so its point `grip` (metres
// in the blade's axes from the handle combat.wield found) sits in the palm, and turned about the palm. `perMetre`: the
// item's units in a metre. Identity when the style keeps the grip it was wielded with.
glm::mat4 styleGripMatrix(const WeaponFormData& d, const WeaponGrip& held, const glm::vec3& wide, float perMetre) {
    if (!d.hasGrip()) return glm::mat4(1.0f);
    const glm::mat3 axes = weaponFormBladeAxes(held.along, wide);
    const glm::mat3 turn = axes * glm::mat3_cast(weaponFormGripTurn(d)) * glm::transpose(axes);
    const glm::vec3 point = held.handle + axes * (d.grip * perMetre);
    glm::mat4 m(turn);
    m[3] = glm::vec4(held.handle - turn * point, 1.0f);
    return m;
}

const char* stateName(Combatant::State s) {
    switch (s) {
    case Combatant::State::Idle: return "idle";
    case Combatant::State::Windup: return "windup";
    case Combatant::State::Active: return "active";
    case Combatant::State::Recovery: return "recovery";
    case Combatant::State::Stunned: return "stunned";
    case Combatant::State::Dodging: return "dodging";
    case Combatant::State::Knockdown: return "knockdown";
    case Combatant::State::Dead: return "dead";
    case Combatant::State::Crawling: return "crawling";
    }
    return "?";
}

// Task 186: how a wielded weapon meets flesh now. A blade's edge cuts, a point (a thrust, a spear) stabs; a hammer's
// face, a stick, or a blade landing flat or on its side is blunt.
StrikeCut cutOfSurface(const std::string& surface, StrikeKind kind, bool round) {
    if (round || kind == StrikeKind::Face) return StrikeCut::Blunt;
    if (surface == "edge") return StrikeCut::Edge;
    if (surface == "point") return StrikeCut::Point;
    return StrikeCut::Blunt;
}

bool sideOf(const char* s, SwingFrom& out) {
    if (!s) return false;
    const std::string t(s);
    if (t == "left") out = SwingFrom::Left;
    else if (t == "right") out = SwingFrom::Right;
    else if (t == "top" || t == "overhead") out = SwingFrom::Top;
    else if (t == "thrust") out = SwingFrom::Thrust;
    else if (t == "any") out = SwingFrom::Any;
    else return false;
    return true;
}

bool guardOf(const char* s, GuardSide& out) {
    if (!s) return false;
    const std::string t(s);
    if (t == "left") out = GuardSide::Left;
    else if (t == "right") out = GuardSide::Right;
    else if (t == "top") out = GuardSide::Top;
    else return false;
    return true;
}

bool finite(const glm::vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

void setField(lua_State* L, const char* k, float v) {
    lua_pushnumber(L, static_cast<lua_Number>(v));
    lua_setfield(L, -2, k);
}
void setField(lua_State* L, const char* k, const char* v) {
    lua_pushstring(L, v);
    lua_setfield(L, -2, k);
}
void setBool(lua_State* L, const char* k, bool v) {
    lua_pushboolean(L, v ? 1 : 0);
    lua_setfield(L, -2, k);
}
void setVec(lua_State* L, const char* k, const glm::vec3& v) {
    ScriptVM::pushVec3(L, v);
    lua_setfield(L, -2, k);
}

void pushMove(lua_State* L, const MoveStart& s) {
    lua_createtable(L, 0, 10);
    setField(L, "move", s.move ? s.move->id.c_str() : "");
    setField(L, "input", s.move ? toString(s.move->input) : "light");
    setField(L, "clip", s.clip.c_str());
    // The clip names to try, first that exists.
    lua_createtable(L, 0, 0);
    if (s.move) {
        const std::vector<std::string> names = s.move->clipNames();
        for (size_t i = 0; i < names.size(); ++i) {
            lua_pushstring(L, names[i].c_str());
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
    }
    lua_setfield(L, -2, "clips");
    setField(L, "from", toString(s.from));
    setBool(L, "mirror", s.mirror);
    setField(L, "rate", s.rate);
    setField(L, "step", static_cast<float>(s.step));
    setField(L, "windup", s.attack.windup);
    setField(L, "active", s.attack.active);
    setField(L, "recovery", s.attack.recovery);
    setField(L, "length", s.attack.windup + s.attack.active + s.attack.recovery);
}

} // namespace

ScriptCombat::ScriptCombat() = default;
ScriptCombat::~ScriptCombat() = default;

void ScriptCombat::setFolders(std::vector<std::filesystem::path> folders) {
    m_folders = std::move(folders);
    m_weapons.clear();
}

const Weapon* ScriptCombat::weapon(const std::string& name, std::string* error) {
    if (auto it = m_weapons.find(name); it != m_weapons.end()) return &it->second;
    std::string why = "no weapon file " + name + ".combo.json in";
    for (const auto& dir : m_folders) {
        for (const char* ext : { ".combo.json", ".combo.yml", ".combo.yaml" }) {
            const std::filesystem::path p = dir / (name + ext);
            std::error_code ec;
            if (!std::filesystem::is_regular_file(p, ec)) continue;
            Weapon w;
            std::string err;
            if (!loadWeaponFile(p, w, &err)) {
                if (error) *error = err;
                return nullptr;
            }
            return &m_weapons.emplace(name, std::move(w)).first->second;
        }
        why += " " + dir.string();
    }
    if (error) *error = why;
    return nullptr;
}

std::shared_ptr<const WeaponFormData> ScriptCombat::weaponForm(const std::string& name, std::string* error) {
    if (auto it = m_forms.find(name); it != m_forms.end()) return it->second;
    std::string why = "no style file " + name + ".form.json in";
    for (const auto& dir : m_folders) {
        for (const char* ext : { ".form.json", ".form.yml", ".form.yaml" }) {
            const std::filesystem::path p = dir / (name + ext);
            std::error_code ec;
            if (!std::filesystem::is_regular_file(p, ec)) continue;
            WeaponFormData d;
            std::string err;
            if (!loadWeaponFormFile(p, d, &err)) {
                if (error) *error = err;
                return nullptr;
            }
            return m_forms.emplace(name, std::make_shared<WeaponFormData>(std::move(d))).first->second;
        }
        why += " " + dir.string();
    }
    if (error) *error = why;
    return nullptr;
}

std::vector<ScriptCombat::StyleFighter> ScriptCombat::styleFighters() const {
    std::vector<StyleFighter> out;
    for (const auto& [id, f] : m_fighters) {
        if (!f.styleOn) continue;
        StyleFighter s;
        s.id = id;
        s.body = f.body;
        s.item = f.item;
        s.weapon = f.weaponName;
        s.style = f.style.data().name;
        s.left = f.left;
        s.held = f.styleHeld;
        out.push_back(std::move(s));
    }
    return out;
}

WeaponFormData* ScriptCombat::editStyle(const std::string& name) {
    const auto it = m_forms.find(name);
    return it == m_forms.end() ? nullptr : it->second.get();
}

std::filesystem::path ScriptCombat::styleFile(const std::string& name) const {
    for (const auto& dir : m_folders) {
        for (const char* ext : { ".form.json", ".form.yml", ".form.yaml" }) {
            const std::filesystem::path p = dir / (name + ext);
            std::error_code ec;
            if (std::filesystem::is_regular_file(p, ec)) return p;
        }
    }
    return {};
}

bool ScriptCombat::saveStyle(const std::string& name, std::filesystem::path* written, std::string* error) {
    const WeaponFormData* d = editStyle(name);
    const std::filesystem::path file = styleFile(name);
    if (!d || file.empty()) {
        if (error) *error = "no style " + name + " is loaded from a file here";
        return false;
    }
    const std::vector<std::string> wrong = d->check();
    if (!wrong.empty()) {
        if (error) *error = wrong.front();
        return false;
    }
    if (!saveWeaponFormFile(file, *d, error)) return false;
    if (written) *written = file;
    return true;
}

bool ScriptCombat::reloadStyle(const std::string& name, std::string* error) {
    WeaponFormData* d = editStyle(name);
    const std::filesystem::path file = styleFile(name);
    if (!d || file.empty()) {
        if (error) *error = "no style " + name + " is loaded from a file here";
        return false;
    }
    WeaponFormData fresh;
    if (!loadWeaponFormFile(file, fresh, error)) return false;
    *d = std::move(fresh);
    return true;
}

void ScriptCombat::holdStyleKey(CombatantId id, const WeaponFormKey* key) {
    const auto it = m_fighters.find(id);
    if (it == m_fighters.end()) return;
    it->second.styleHeld = key != nullptr;
    if (key) it->second.styleHeldKey = *key;
}

const WeaponFormResult* ScriptCombat::styleResult(CombatantId id) const {
    const auto it = m_fighters.find(id);
    return it == m_fighters.end() || !it->second.styleOn ? nullptr : &it->second.styleResult;
}

glm::mat4 ScriptCombat::styleGrip(const Fighter& f) const {
    if (!f.styleOn || !f.style.data().hasGrip()) return glm::mat4(1.0f);
    // The item's units in a metre: its length from the handle both ways against the weapon's length in metres.
    const float units = f.held.toTip + f.held.toEnd;
    const float perMetre = f.length > 1e-3f && units > 1e-6f ? units / f.length : 1.0f;
    return styleGripMatrix(f.style.data(), f.held, f.wide, perMetre);
}

std::vector<std::string> ScriptCombat::styleNames() const {
    std::vector<std::string> out;
    for (const auto& dir : m_folders) {
        std::error_code ec;
        if (!std::filesystem::is_directory(dir, ec)) continue;
        for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
            const std::string file = e.path().filename().string();
            for (const char* ext : { ".form.json", ".form.yml", ".form.yaml" }) {
                const std::string x(ext);
                if (file.size() > x.size() && file.compare(file.size() - x.size(), x.size(), x) == 0) {
                    out.push_back(file.substr(0, file.size() - x.size()));
                    break;
                }
            }
        }
    }
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

std::string ScriptCombat::styleWeapon(const std::string& style) {
    std::vector<std::string> names;
    for (const auto& dir : m_folders) {
        std::error_code ec;
        if (!std::filesystem::is_directory(dir, ec)) continue;
        for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
            const std::string file = e.path().filename().string();
            const std::string x = ".combo.json";
            if (file.size() > x.size() && file.compare(file.size() - x.size(), x.size(), x) == 0) names.push_back(file.substr(0, file.size() - x.size()));
        }
    }
    std::sort(names.begin(), names.end());
    for (const std::string& n : names)
        if (const Weapon* w = weapon(n); w && w->form == style) return n;
    // Else by its name: the longest weapon name it starts with and an underscore.
    std::string best;
    for (const std::string& n : names)
        if (style.size() > n.size() && style.compare(0, n.size(), n) == 0 && style[n.size()] == '_' && n.size() > best.size()) best = n;
    return best;
}

bool ScriptCombat::setFighterStyle(CombatantId id, const std::string& name, float seconds, std::string* error) {
    const auto it = m_fighters.find(id);
    if (it == m_fighters.end() || !it->second.styleOn) {
        if (error) *error = "this fighter has no style to change from";
        return false;
    }
    const std::shared_ptr<const WeaponFormData> data = weaponForm(name, error);
    if (!data) return false;
    it->second.style.change(data, std::clamp(seconds, 0.0f, 60.0f));
    return true;
}

bool ScriptCombat::previewStyleAttack(CombatantId id, SwingFrom from, float speed) {
    const auto it = m_fighters.find(id);
    if (it == m_fighters.end() || !it->second.styleOn) return false;
    Fighter& f = it->second;
    if (!f.style.data().attack(from).given) return false;
    const AttackDesc light; // a light attack's times
    const float k = 1.0f / std::clamp(speed, 0.05f, 4.0f);
    f.style.start(f.left ? mirrored(from) : from, light.windup * k, light.active * k, light.recovery * k, 0.0f, 0.0f);
    return true;
}

bool ScriptCombat::styleCutting(CombatantId id) const {
    const auto it = m_fighters.find(id);
    return it != m_fighters.end() && it->second.styleOn && it->second.style.cutting();
}

void ScriptCombat::release(const std::string& source) {
    for (auto it = m_fighters.begin(); it != m_fighters.end();) {
        if (it->second.source == source) {
            m_world.remove(it->first);
            it = m_fighters.erase(it);
        } else {
            ++it;
        }
    }
}

std::vector<targeting::Candidate> ScriptCombat::enemiesOf(const Fighter& f) const {
    std::vector<targeting::Candidate> out;
    const Combatant& me = m_world.get(f.id);
    m_world.forEach([&](const Combatant& e) {
        if (e.id() == f.id || e.team() == me.team() || !e.alive()) return;
        targeting::Candidate c;
        c.id = e.id();
        c.feet = e.feet();
        c.threat = e.state() == Combatant::State::Active ? 1.0f : e.state() == Combatant::State::Windup ? 0.8f : 0.0f;
        out.push_back(c);
    });
    return out;
}

ScriptCombat::Fighter* ScriptCombat::fighter(lua_State* L, int index, const char* fn) {
    const lua_Integer id = luaL_checkinteger(L, index);
    auto it = m_fighters.find(static_cast<CombatantId>(id));
    if (it == m_fighters.end()) {
        luaL_error(L, "%s: %d is not a fighter (combat.add)", fn, static_cast<int>(id));
        return nullptr;
    }
    return &it->second;
}

bool liftHeldOffFloor(glm::mat4& held, const WeaponGrip& grip, float floorY, const glm::vec3& facing) {
    const glm::vec3 p(held * glm::vec4(grip.handle, 1.0f));
    glm::vec3 d = glm::mat3(held) * grip.along;
    const float len = glm::length(d);
    if (!(len > 1e-6f) || !(p.y > floorY)) return false; // the hand itself is down there: nothing to tilt
    d /= len;
    // The blade may point down only so far that the tip stays above the floor, and up only so far
    // that the pommel does.
    const float lo = grip.toTip > 1e-4f ? (floorY - p.y) / grip.toTip : -1.0f;
    const float hi = grip.toEnd > 1e-4f ? (p.y - floorY) / grip.toEnd : 1.0f;
    float dy = d.y;
    if (dy < lo) dy = lo;
    else if (dy > hi) dy = std::max(hi, lo);
    dy = std::clamp(dy, -1.0f, 1.0f);
    if (std::abs(dy - d.y) < 1e-5f) return false;
    glm::vec3 h(d.x, 0.0f, d.z);
    if (glm::dot(h, h) < 1e-8f) h = glm::vec3(facing.x, 0.0f, facing.z);
    if (glm::dot(h, h) < 1e-8f) h = glm::vec3(0.0f, 0.0f, 1.0f);
    const glm::vec3 w = glm::normalize(glm::normalize(h) * std::sqrt(std::max(0.0f, 1.0f - dy * dy)) + glm::vec3(0.0f, dy, 0.0f));
    const glm::vec3 axis = glm::cross(d, w);
    const float s = glm::length(axis);
    if (!(s > 1e-6f)) return false;
    const glm::quat turn = glm::angleAxis(std::atan2(s, glm::dot(d, w)), axis / s);
    held = glm::translate(glm::mat4(1.0f), p) * glm::mat4_cast(turn) * glm::translate(glm::mat4(1.0f), -p) * held;
    return true;
}

bool layHeldOnFloor(glm::mat4& held, const WeaponGrip& grip, float floorY, const glm::vec3& away, float amount) {
    if (!(amount > 0.0f)) return false;
    const glm::vec3 p(held * glm::vec4(grip.handle, 1.0f));
    glm::vec3 d = glm::mat3(held) * grip.along;
    const float len = glm::length(d);
    if (!(len > 1e-6f)) return false;
    d /= len;
    glm::vec3 h(away.x, 0.0f, away.z);
    if (glm::dot(h, h) < 1e-8f) h = glm::vec3(d.x, 0.0f, d.z);
    if (glm::dot(h, h) < 1e-8f) h = glm::vec3(0.0f, 0.0f, 1.0f);
    // The tip on the floor; a hand above it slopes the blade down to it, a hand on it lays it flat.
    const float dy = grip.toTip > 1e-4f ? std::clamp((floorY - p.y) / grip.toTip, -0.9f, 0.0f) : 0.0f;
    const glm::vec3 w = glm::normalize(glm::normalize(h) * std::sqrt(1.0f - dy * dy) + glm::vec3(0.0f, dy, 0.0f));
    const glm::vec3 axis = glm::cross(d, w);
    const float s = glm::length(axis), cs = glm::dot(d, w);
    if (!(s > 1e-6f) && cs > 0.0f) return false;
    const glm::vec3 ax = s > 1e-6f ? axis / s : glm::normalize(glm::cross(d, std::abs(d.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0)));
    const glm::quat turn = glm::angleAxis(std::atan2(s, cs) * std::min(1.0f, amount), ax);
    held = glm::translate(glm::mat4(1.0f), p) * glm::mat4_cast(turn) * glm::translate(glm::mat4(1.0f), -p) * held;
    return true;
}

bool keepHeldOutOfBody(glm::mat4& held, const WeaponGrip& grip, float bladeRadius, const std::vector<Capsule>& body) {
    if (grip.toTip <= 0.0f || body.empty()) return false;
    bool turned = false;
    for (int iter = 0; iter < 4; ++iter) {
        const glm::vec3 p(held * glm::vec4(grip.handle, 1.0f));
        const glm::vec3 d = glm::normalize(glm::mat3(held) * grip.along);
        // The blade from a little past the hand (the fist round the handle is the hand's) to the tip.
        const float from = std::min(0.08f, grip.toTip * 0.5f);
        const glm::vec3 a = p + d * from, b = p + d * grip.toTip;
        float deepest = 0.0f, at = 0.0f;
        glm::vec3 out(0.0f);
        for (const Capsule& c : body) {
            glm::vec3 onBlade, onBody;
            closestSegmentPoints(a, b, c.a, c.b, onBlade, onBody);
            const glm::vec3 gap = onBlade - onBody;
            const float dist = glm::length(gap);
            const float depth = c.radius + bladeRadius - dist;
            if (depth <= deepest) continue;
            deepest = depth;
            at = glm::length(onBlade - p);
            // Away from the capsule's axis, across the blade.
            glm::vec3 n = dist > 1e-5f ? gap / dist : glm::cross(d, glm::normalize(c.b - c.a + glm::vec3(1e-4f)));
            n -= d * glm::dot(n, d);
            if (glm::dot(n, n) < 1e-10f) n = glm::cross(d, glm::vec3(0.0f, 1.0f, 0.0f));
            out = glm::normalize(n);
        }
        if (deepest <= 0.0f || at < 1e-3f) break;
        const glm::vec3 axis = glm::cross(d, out);
        const float s = glm::length(axis);
        if (s < 1e-6f) break;
        const float angle = std::min(glm::radians(60.0f), std::atan2(deepest + 0.005f, at));
        held = glm::translate(glm::mat4(1.0f), p) * glm::mat4_cast(glm::angleAxis(angle, axis / s)) * glm::translate(glm::mat4(1.0f), -p) * held;
        turned = true;
    }
    return turned;
}

bool restHeld(glm::mat4& held, const WeaponGrip& grip, const glm::vec3& facing, bool left, float weight) {
    glm::vec3 fwd(facing.x, 0.0f, facing.z);
    if (glm::dot(fwd, fwd) < 1e-8f || !(weight > 0.0f)) return false;
    fwd = glm::normalize(fwd);
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::vec3 out = glm::cross(fwd, up) * (left ? -1.0f : 1.0f); // the holding hand's side
    const glm::vec3 want = glm::normalize(fwd * std::cos(kHeldRestDown) - up * std::sin(kHeldRestDown) + out * kHeldRestOut);
    const glm::vec3 p(held * glm::vec4(grip.handle, 1.0f));
    const glm::vec3 d0 = glm::mat3(held) * grip.along;
    if (glm::dot(d0, d0) < 1e-10f) return false;
    const glm::vec3 d = glm::normalize(d0);
    const glm::vec3 axis = glm::cross(d, want);
    const float s = glm::length(axis);
    const float angle = std::atan2(s, glm::dot(d, want)) * std::clamp(weight, 0.0f, 1.0f);
    if (!(angle > 1e-4f)) return false;
    // Pointing straight away from it: any axis across the blade.
    const glm::vec3 about = s > 1e-6f ? axis / s : glm::normalize(glm::cross(d, std::fabs(d.y) < 0.9f ? up : fwd));
    held = glm::translate(glm::mat4(1.0f), p) * glm::mat4_cast(glm::angleAxis(angle, about)) * glm::translate(glm::mat4(1.0f), -p) * held;
    return true;
}

namespace {

// The palm round `frame` (item space: origin on the handle's axis, +Y toward the working end, +Z the
// way the palm faces through it), and how far the item reaches past it each way.
WeaponGrip gripFromFrame(const ModelData& body, int handBone, bool left, const ModelData& item, const glm::mat4& frame, float handleRadius) {
    WeaponGrip g;
    const Equipment hands(body);
    const int side = left ? 0 : 1;
    if (hands.hand(side).valid() && hands.hand(side).hand == handBone) {
        ItemGrip ig;
        ig.name = "main";
        ig.frame = frame;
        ig.radius = std::clamp(handleRadius, 0.005f, 0.06f);
        ig.halfLength = 0.05f;
        Equippable e;
        e.name = "weapon";
        e.grips = { ig };
        g.inBone = hands.inHand(side, e, 0);
        g.palm = true;
    }
    g.handle = glm::vec3(frame[3]);
    const glm::vec3 y(frame[1]);
    g.along = glm::dot(y, y) > 1e-12f ? glm::normalize(y) : glm::vec3(0.0f, 1.0f, 0.0f);
    float tip = 0.0f, end = 0.0f;
    for (const ModelMesh& m : item.meshes) {
        if (m.skinned) continue;
        for (const ModelVertex& v : m.vertices) {
            const float t = glm::dot(v.position - g.handle, g.along);
            tip = std::max(tip, t);
            end = std::max(end, -t);
        }
    }
    g.toTip = tip;
    g.toEnd = end;
    return g;
}

} // namespace

WeaponGrip weaponGrip(const ModelData& body, int handBone, bool left, const ModelData& item, float gripAt, float handleRadius) {
    const float at = std::clamp(gripAt, 0.0f, 1.0f);
    const HeldShape shape = modelHeldShape(item, at);
    // Task 202b: the palm faces the blade's flat side, so the edge leads the swing.
    WeaponGrip g = gripFromFrame(body, handBone, left, item, bladeFacedGrip(item, shape.grip), handleRadius);
    g.toTip = shape.length * (1.0f - at);
    g.toEnd = shape.length * at;
    return g;
}

WeaponGrip weaponGripAt(const ModelData& body, int handBone, bool left, const ModelData& item, const glm::mat4& gripFrame, float handleRadius) {
    return gripFromFrame(body, handBone, left, item, gripFrame, handleRadius);
}

void ScriptCombat::placeHurtBoxes(Fighter& f) {
    if (!f.hurtBody || !f.hitboxes || !m_models) return;
    ModelModule* models = m_models();
    if (!models || !models->model(models->instanceModel(f.hurtBody))) return;
    std::vector<HurtBox> hurt;
    const glm::mat4 model = models->transform(f.hurtBody);
    const std::vector<glm::mat4> bones = models->boneWorld(f.hurtBody);
    placeHitboxes(*f.hitboxes, model, bones, hurt);
    m_world.get(f.id).setHurtBoxes(hurt);
    if (f.skin) {
        const ModelData* rig = models->model(models->instanceModel(f.hurtBody));
        f.skinMatrices.resize(bones.size());
        for (size_t b = 0; b < bones.size(); ++b) f.skinMatrices[b] = b < rig->bones.size() ? bones[b] * rig->bones[b].inverseBind : bones[b];
        m_world.get(f.id).setSkin(f.skin.get(), model, f.skinMatrices);
    }
}

std::shared_ptr<const std::vector<BonePiece>> ScriptCombat::skinOf(uint32_t instance, glm::mat4* model, std::vector<glm::mat4>* skin) {
    ModelModule* models = m_models ? m_models() : nullptr;
    const ModelData* rig = models ? models->model(models->instanceModel(instance)) : nullptr;
    if (!rig || rig->bones.empty()) return nullptr;
    std::shared_ptr<const std::vector<BonePiece>>& made = m_skins[rig];
    if (!made) made = std::make_shared<const std::vector<BonePiece>>(cutBonePieces(*rig));
    if (made->empty()) return nullptr;
    if (model) *model = models->transform(instance);
    if (skin) {
        const std::vector<glm::mat4> bones = models->boneWorld(instance);
        skin->resize(bones.size());
        for (size_t b = 0; b < bones.size(); ++b) (*skin)[b] = b < rig->bones.size() ? bones[b] * rig->bones[b].inverseBind : bones[b];
    }
    return made;
}

glm::vec3 strikeWideAxis(const ModelData& item, const WeaponGrip& grip, float from, float to, float* flatness) {
    const glm::vec3 along = glm::length(grip.along) > 1e-6f ? glm::normalize(grip.along) : glm::vec3(0, 1, 0);
    glm::vec3 e1 = glm::cross(along, std::abs(along.x) < 0.9f ? glm::vec3(1, 0, 0) : glm::vec3(0, 0, 1));
    e1 = glm::normalize(e1);
    const glm::vec3 e2 = glm::cross(along, e1);
    const float reach = std::max(grip.toTip, 1e-3f);
    // The cross-section's spread (2x2 covariance) over the striking part only: a sword's guard is
    // wider than its blade, a hammer's handle thinner than its head.
    double sxx = 0, syy = 0, sxy = 0, mx = 0, my = 0;
    size_t n = 0;
    for (const ModelMesh& m : item.meshes)
        for (const ModelVertex& v : m.vertices) {
            const glm::vec3 d = v.position - grip.handle;
            const float t = glm::dot(d, along) / reach;
            if (t < from || t > to) continue;
            const double x = double(glm::dot(d, e1)), y = double(glm::dot(d, e2));
            mx += x;
            my += y;
            sxx += x * x;
            syy += y * y;
            sxy += x * y;
            ++n;
        }
    if (flatness) *flatness = 1.0f;
    if (n < 3) return e1;
    mx /= double(n);
    my /= double(n);
    sxx = sxx / double(n) - mx * mx;
    syy = syy / double(n) - my * my;
    sxy = sxy / double(n) - mx * my;
    // The major axis of the spread, and how much wider than thick.
    const double half = 0.5 * (sxx + syy), root = std::sqrt(0.25 * (sxx - syy) * (sxx - syy) + sxy * sxy);
    if (flatness) *flatness = static_cast<float>(std::sqrt(std::max(half + root, 0.0) / std::max(half - root, 1e-12)));
    const double angle = 0.5 * std::atan2(2.0 * sxy, sxx - syy);
    const glm::vec3 w = e1 * static_cast<float>(std::cos(angle)) + e2 * static_cast<float>(std::sin(angle));
    return glm::normalize(w);
}

void ScriptCombat::formOff(Fighter& f) {
    if (!f.formOn && !f.styleOn) return;
    f.formOn = f.styleOn = false;
    if (ModelModule* models = m_models ? m_models() : nullptr; models && f.body) models->setPoseModifier(f.body, nullptr);
}

void ScriptCombat::aim(Fighter& f, const glm::mat4& base, float dt) {
    const StrikeSurface& st = f.combo->weapon().strike;
    const Combatant& c = m_world.get(f.id);
    const glm::mat3 r(base);
    const glm::vec3 along = glm::normalize(r * f.held.along);
    const float mid = 0.5f * (st.from + st.to);
    const glm::vec3 handleW(base * glm::vec4(f.held.handle, 1.0f));
    const glm::vec3 centre(base * glm::vec4(f.held.handle + glm::normalize(f.held.along) * (mid * f.held.toTip), 1.0f));
    glm::vec3 vel(0.0f);
    if (f.haveLast && dt > 1e-5f) vel = (centre - f.lastCentre) / dt;
    if (!finite(vel)) vel = glm::vec3(0.0f);
    f.lastCentre = centre;
    f.haveLast = true;
    const bool swinging = c.state() == Combatant::State::Windup || c.state() == Combatant::State::Active;
    const bool thrust = st.kind == StrikeKind::Point || c.currentAttack().from == SwingFrom::Thrust;
    const glm::vec3 wideW = glm::normalize(r * f.wide);
    const glm::vec3 vperp = vel - along * glm::dot(vel, along);
    const float sp = glm::length(vperp);
    float wantRoll = 0.0f, wantTilt = 0.0f;
    if (swinging && !thrust && sp > 0.8f && !f.round) {
        // Roll about the length until the striking way lies along the motion (the edge leads).
        const glm::vec3 d = vperp / sp;
        float ang = glm::degrees(std::atan2(glm::dot(glm::cross(wideW, d), along), glm::dot(wideW, d)));
        if (!st.bothSides && st.flip) ang += 180.0f;
        while (ang > 180.0f) ang -= 360.0f;
        while (ang < -180.0f) ang += 360.0f;
        if (st.bothSides) {
            if (ang > 90.0f) ang -= 180.0f;
            else if (ang < -90.0f) ang += 180.0f;
        }
        wantRoll = std::clamp(ang, -st.aimDegrees, st.aimDegrees);
    }
    if (swinging && thrust) {
        // A thrust's point onto the nearest body it can reach: the middle of its nearest hurt box.
        glm::vec3 best(0.0f);
        float bestD = 3.0f;
        for (const auto& [oid, o] : m_fighters) {
            if (oid == f.id) continue;
            for (const HurtBox& h : m_world.get(oid).hurtBoxes()) {
                const glm::vec3 m = (h.shape.a + h.shape.b) * 0.5f;
                const float dd = glm::length(m - handleW);
                if (dd < bestD) {
                    bestD = dd;
                    best = m;
                }
            }
        }
        if (bestD < 3.0f) {
            const glm::vec3 to = glm::normalize(best - handleW);
            const glm::vec3 axis = glm::cross(along, to);
            const float ang = glm::degrees(std::acos(std::clamp(glm::dot(along, to), -1.0f, 1.0f)));
            if (glm::length(axis) > 1e-4f) {
                f.tiltAxis = glm::normalize(glm::inverse(r) * glm::normalize(axis));
                wantTilt = std::min(ang, st.thrustTilt);
            }
        }
    }
    const float stepDeg = st.aimRate * std::max(dt, 0.0f);
    f.roll += std::clamp(wantRoll - f.roll, -stepDeg, stepDeg);
    f.tilt += std::clamp(wantTilt - f.tilt, -stepDeg, stepDeg);
    glm::mat4 adj = glm::translate(glm::mat4(1.0f), f.held.handle);
    if (std::abs(f.roll) > 1e-3f) adj = glm::rotate(adj, glm::radians(f.roll), glm::normalize(f.held.along));
    if (std::abs(f.tilt) > 1e-3f && glm::length(f.tiltAxis) > 1e-4f) adj = glm::rotate(adj, glm::radians(f.tilt), glm::normalize(f.tiltAxis));
    adj = glm::translate(adj, -f.held.handle);
    f.adjust = adj;
    if (std::abs(f.roll) > 5.0f) ++f.aimed;
    // How it meets the motion now (after the roll): its striking way along the motion, or not.
    const float speed = glm::length(vel);
    f.quality = 1.0f;
    f.surface = toString(thrust ? StrikeKind::Point : st.kind);
    if (f.round) f.surface = "round"; // a stick strikes with any side
    if (c.state() == Combatant::State::Active && speed > 1.2f && !f.round) {
        const glm::mat3 ra(base * adj);
        const glm::vec3 dir = vel / speed;
        float lead = 0.0f;
        if (thrust) {
            lead = glm::dot(glm::normalize(ra * f.held.along), dir);
        } else {
            const glm::vec3 vp = vperp / std::max(sp, 1e-4f);
            const float k = glm::dot(glm::normalize(ra * f.wide) * (st.flip ? -1.0f : 1.0f), vp);
            lead = st.bothSides ? std::abs(k) : k;
            if (sp < 0.5f * speed) lead = 1.0f; // moving along the blade (a draw cut): the edge is on it
        }
        if (lead < st.lead) {
            f.quality = st.wrongScale;
            f.surface = st.kind == StrikeKind::Edge && !thrust ? "flat" : "side";
            ++f.wrong;
        }
    }
}

void ScriptCombat::follow(Fighter& f, float dt) {
    if (!f.item || !f.body || f.bone < 0 || !m_models) return;
    ModelModule* models = m_models();
    if (!models || !models->model(models->instanceModel(f.body)) || !models->model(models->instanceModel(f.item))) return;
    const std::vector<glm::mat4> bones = models->boneWorld(f.body);
    if (static_cast<size_t>(f.bone) >= bones.size()) return;
    Combatant& c = m_world.get(f.id);
    glm::mat4 held(1.0f);
    // Task 196: the bodies the blade may touch but not go through (every other fighter's hurt boxes,
    // a little thinner: a cut sinks in kBladeSink, then the blade is held out at the skin).
    std::vector<Capsule> others;
    for (const auto& [oid, o] : m_fighters) {
        if (oid == f.id) continue;
        for (const HurtBox& h : m_world.get(oid).hurtBoxes()) {
            Capsule cc = h.shape;
            cc.radius = std::max(0.005f, cc.radius - kBladeSink);
            others.push_back(cc);
        }
    }
    if (f.placed) {
        // Someone else holds it (the starter player's hand, with its own body avoidance): read it. It
        // lays on the turn this gave it (combat.heldAdjust -> player.holdAdjust) when the script passes it.
        const glm::mat4 drawn = models->transform(f.item);
        // How far the handle is drawn from where this fist would hold it (the R11 check the dungeon spar holds the player's
        // sword to as well: b67's film showed the player's blade apart from its hand in a cut).
        const glm::mat4 fist = models->transform(f.body) * bones[static_cast<size_t>(f.bone)];
        f.gripGap = f.down <= 0.0f ? glm::length(glm::vec3(drawn * glm::vec4(f.held.handle, 1.0f)) -
                                                 glm::vec3(fist * f.grip * glm::vec4(f.held.handle, 1.0f)))
                                   : 0.0f;
        const glm::mat4 base = f.adjustShared ? drawn * glm::inverse(f.adjust) : drawn;
        aim(f, base, dt);
        held = base * f.adjust;
        if (!others.empty() && keepHeldOutOfBody(held, f.held, f.radius, others)) ++f.keptOff;
        f.adjust = glm::inverse(base) * held;
        if (!f.adjustShared) held = drawn; // nobody lays it on: the blade is where the hand has it
    } else {
        // Where the handle was drawn against where the fist it was placed on was drawn (ModelModule::attachedBone): the
        // pose may already have moved on this frame (b68: the sword form's cut, a frame of it read as 3 cm off the fist).
        const glm::mat4 fist = models->transform(f.body) * bones[static_cast<size_t>(f.bone)];
        glm::mat4 drawnFist = fist;
        const bool onBone = models->attachedBone(f.item, drawnFist);
        f.gripGap = f.haveInHand && f.down <= 0.0f
                        ? glm::length(glm::vec3(models->transform(f.item) * glm::vec4(f.held.handle, 1.0f)) -
                                      glm::vec3((onBone ? drawnFist : fist) * f.inHand * glm::vec4(f.held.handle, 1.0f)))
                        : 0.0f;
        const glm::mat4 base = fist * f.grip * styleGrip(f); // (a style's own grip: the hand elsewhere on the handle)
        aim(f, base, dt);
        held = base * f.adjust;
        // Task 202b: standing idle, the blade eases into a low guard at the hand's side (forward, down and a
        // little out), whatever the idle clip does with the wrist: at rest the partner's blade lay across its
        // own body. A swing, a block or a stagger takes the hand's own line back within a few frames (no snap).
        const bool resting = c.state() == Combatant::State::Idle && !c.blocking();
        f.rest = resting ? std::min(1.0f, f.rest + dt * kHeldRestRate) : std::max(0.0f, f.rest - dt * kHeldRestLeave);
        // (restHeld no longer lays the blade over: it turned the blade alone, 95 degrees off the fist; the arms hold the guard.)
        // Out of its own body first (the hurt boxes of combat.body, but the arm that holds it), then
        // off the floor (the floor wins: a blade in the floor shows more than one by the thigh).
        if (f.hurtBody == f.body && !c.hurtBoxes().empty()) {
            std::vector<Capsule> own;
            own.reserve(c.hurtBoxes().size());
            for (const HurtBox& h : c.hurtBoxes()) {
                const int bone = f.hitboxes && h.part >= 0 && static_cast<size_t>(h.part) < f.hitboxes->capsules.size()
                                     ? f.hitboxes->capsules[static_cast<size_t>(h.part)].bone
                                     : -1;
                if (std::find(f.armChain.begin(), f.armChain.end(), bone) == f.armChain.end()) own.push_back(h.shape);
            }
            if (keepHeldOutOfBody(held, f.held, f.radius, own)) ++f.kept;
        }
        // Into a body it hits only as far as a cut sinks (task 196: a blade never passes through).
        if (!others.empty() && keepHeldOutOfBody(held, f.held, f.radius, others)) ++f.keptOff;
        if (liftHeldOffFloor(held, f.held, c.feet().y + kHeldFloorClearance, c.facing())) ++f.lifted;
        // Kees, b64 dungeon film: "the sword is not in the hand". Every turn above rotates the blade about its handle and
        // none of them asks the fist: the partner's blade stood a median 95 degrees (up to 178) off the way its hand
        // holds it. A wrist turns about 55 degrees: past that the blade comes back toward the hand's own line.
        {
            const glm::vec3 p(held * glm::vec4(f.held.handle, 1.0f));
            const glm::vec3 dN = glm::normalize(glm::mat3(base) * f.held.along), dH = glm::normalize(glm::mat3(held) * f.held.along);
            const float ang = std::acos(std::clamp(glm::dot(dN, dH), -1.0f, 1.0f));
            const float most = glm::radians(kMaxWristTurn);
            const glm::vec3 ax = glm::cross(dH, dN);
            if (ang > most && glm::length(ax) > 1e-6f) {
                held = glm::translate(glm::mat4(1.0f), p) * glm::mat4_cast(glm::angleAxis(ang - most, glm::normalize(ax))) * glm::translate(glm::mat4(1.0f), -p) * held;
                ++f.wristLimited;
            }
        }
        {
            // How far the blade stands off the hand's own line now (the check the dungeon fight and its film hold to).
            const glm::vec3 dN = glm::normalize(glm::mat3(base) * f.held.along), dH = glm::normalize(glm::mat3(held) * f.held.along);
            f.wristTurn = glm::degrees(std::acos(std::clamp(glm::dot(dN, dH), -1.0f, 1.0f)));
        }
        // Down (knocked down, dead, getting up): the grip goes loose and the weapon lies on the floor
        // beside the body, pointing away from it (the 202b run: a sword stood on its point by the body).
        // Task 186: a fighter whose weapon arm was cut off, or that crawls, has dropped it too.
        const bool down = c.state() == Combatant::State::Knockdown || c.state() == Combatant::State::Dead ||
                          c.state() == Combatant::State::Crawling || !c.wounds().armed();
        f.down = std::clamp(f.down + (down ? 5.0f : -4.0f) * dt, 0.0f, 1.0f);
        if (f.down > 0.0f) {
            const glm::vec3 hand(held * glm::vec4(f.held.handle, 1.0f));
            if (layHeldOnFloor(held, f.held, c.feet().y + f.radius, hand - c.feet(), f.down)) ++f.laid;
            f.wristTurn = 0.0f;
        }
        models->setTransform(f.item, held);
        // In the hand: placed again from the pose that is drawn (ModelModule::attach), so a fast swing's blade does not
        // trail its fist by a frame (the walk thread's probe: p99 21 cm at 60 fps). Loose (down): it lies where it is.
        f.inHand = glm::inverse(fist) * held;
        f.haveInHand = true;
        if (f.down > 0.0f) models->detach(f.item);
        else models->attach(f.item, f.body, f.bone, f.inHand);
    }
    c.setStrikeScale(f.quality);
    c.setStrikeCut(cutOfSurface(f.surface, f.combo->weapon().strike.kind, f.round));
    if (f.length > 0.0f) {
        // The blade from just past the hand to its tip, along the item's handle axis.
        const glm::vec3 p(held * glm::vec4(f.held.handle, 1.0f));
        const glm::vec3 d = glm::normalize(glm::mat3(held) * f.held.along);
        const glm::vec3 base = p + d * (0.1f * f.length), tip = p + d * f.length;
        if (finite(base) && finite(tip)) m_world.get(f.id).setStrikeVolumes({ Capsule{ base, tip, f.radius } });
    }
}

void ScriptCombat::bind(ScriptVM& vm, std::function<ModelModule*()> models) {
    m_vm = &vm;
    m_models = std::move(models);

    // combat.weapons() -> {{name, title, grip, moves = {{id, input, clip, from = {...}, next = {...}}}}}
    vm.registerFunction("combat", "weapons", [this](lua_State* L) {
        std::vector<std::string> names;
        for (const auto& dir : m_folders) {
            std::error_code ec;
            for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
                const std::string n = e.path().filename().string();
                for (const char* ext : { ".combo.json", ".combo.yml", ".combo.yaml" })
                    if (n.ends_with(ext)) {
                        const std::string base = n.substr(0, n.size() - std::strlen(ext));
                        if (std::find(names.begin(), names.end(), base) == names.end()) names.push_back(base);
                    }
            }
        }
        std::sort(names.begin(), names.end());
        lua_createtable(L, static_cast<int>(names.size()), 0);
        int i = 0;
        for (const std::string& n : names) {
            const Weapon* w = weapon(n);
            if (!w) continue;
            lua_createtable(L, 0, 6);
            setField(L, "name", w->name.c_str());
            setField(L, "title", w->title.c_str());
            setField(L, "grip", w->grip.c_str());
            setBool(L, "shield", w->shield);
            setBool(L, "blunt", w->blunt);
            setField(L, "length", w->length);
            setField(L, "model", w->model.c_str());
            setField(L, "shieldModel", w->shieldModel.c_str());
            lua_createtable(L, static_cast<int>(w->moves.size()), 0);
            for (size_t m = 0; m < w->moves.size(); ++m) {
                const ComboMove& mv = w->moves[m];
                lua_createtable(L, 0, 5);
                setField(L, "id", mv.id.c_str());
                setField(L, "input", toString(mv.input));
                setField(L, "clip", mv.clip.c_str());
                setBool(L, "opener", mv.opener);
                lua_createtable(L, static_cast<int>(mv.from.size()), 0);
                for (size_t k = 0; k < mv.from.size(); ++k) {
                    lua_pushstring(L, toString(mv.from[k]));
                    lua_rawseti(L, -2, static_cast<lua_Integer>(k) + 1);
                }
                lua_setfield(L, -2, "from");
                lua_createtable(L, static_cast<int>(mv.next.size()), 0);
                for (size_t k = 0; k < mv.next.size(); ++k) {
                    lua_pushstring(L, mv.next[k].c_str());
                    lua_rawseti(L, -2, static_cast<lua_Integer>(k) + 1);
                }
                lua_setfield(L, -2, "next");
                lua_rawseti(L, -2, static_cast<lua_Integer>(m) + 1);
            }
            lua_setfield(L, -2, "moves");
            lua_rawseti(L, -2, ++i);
        }
        return 1;
    });

    // combat.add{team, weapon, build = "light"|"medium"|"heavy"|{mass, strength, agility}, hand, directional, health, pos, facing} -> id
    vm.registerFunction("combat", "add", [this](lua_State* L) {
        luaL_checktype(L, 1, LUA_TTABLE);
        const int team = static_cast<int>(ScriptVM::fieldNumber(L, 1, "team", 0.0f));
        const std::string wname = ScriptVM::fieldString(L, 1, "weapon", "sword_shield");
        std::string why;
        const Weapon* w = weapon(wname, &why);
        if (!w) return luaL_error(L, "combat.add: %s", why.c_str());
        Build build = Build::medium();
        lua_getfield(L, 1, "build");
        if (lua_isstring(L, -1)) {
            const std::string b = lua_tostring(L, -1);
            if (b == "light") build = Build::light();
            else if (b == "heavy") build = Build::heavy();
            else if (b != "medium") return luaL_error(L, "combat.add: build must be light, medium, heavy or {mass, strength, agility}, not %s", b.c_str());
        } else if (lua_istable(L, -1)) {
            const int t = lua_gettop(L);
            build.name = "custom";
            build.mass = ScriptVM::fieldNumber(L, t, "mass", build.mass);
            build.strength = ScriptVM::fieldNumber(L, t, "strength", build.strength);
            build.agility = ScriptVM::fieldNumber(L, t, "agility", build.agility);
            if (!(build.mass > 20.0f && build.mass < 400.0f && build.strength > 0.0f && build.agility > 0.0f))
                return luaL_error(L, "combat.add: build mass must be 20-400 kg and strength and agility above 0");
        }
        lua_pop(L, 1);
        const std::string hand = ScriptVM::fieldString(L, 1, "hand", "right");
        if (hand != "right" && hand != "left") return luaL_error(L, "combat.add: hand must be right or left");
        CombatStats st = CombatStats::fighter();
        st.maxHealth = ScriptVM::fieldNumber(L, 1, "health", st.maxHealth);
        if (!(st.maxHealth > 0.0f)) return luaL_error(L, "combat.add: health must be above 0");
        st.directionalGuard = ScriptVM::fieldBool(L, 1, "directional", true);
        st.parryWindow = w->parryWindow;
        st.blockAngle = w->blockAngle;
        st.parryReturn = ScriptVM::fieldNumber(L, 1, "parryReturn", st.parryReturn);
        st.parryReturn = std::clamp(st.parryReturn, 0.0f, 4.0f);
        st = build.apply(st);
        const CombatantId id = m_world.add(team, st);
        Fighter f;
        f.id = id;
        f.weaponName = wname;
        f.source = m_vm ? m_vm->currentSourceCopy() : std::string();
        f.combo = std::make_unique<ComboRunner>(*w, build, hand == "left" ? Hand::Left : Hand::Right);
        Combatant& c = m_world.get(id);
        c.place(ScriptVM::fieldVec3(L, 1, "pos", glm::vec3(0.0f)), ScriptVM::fieldVec3(L, 1, "facing", glm::vec3(0.0f, 0.0f, -1.0f)));
        m_fighters.emplace(id, std::move(f));
        lua_pushinteger(L, static_cast<lua_Integer>(id));
        return 1;
    });

    // combat.remove(id)
    vm.registerFunction("combat", "remove", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.remove");
        const CombatantId id = f->id;
        formOff(*f);
        if (f->item && !f->placed && m_models)
            if (ModelModule* modelsHere = m_models()) modelsHere->detach(f->item);
        m_world.remove(id);
        m_fighters.erase(id);
        return 0;
    });

    // combat.place(id, feet, facing)
    vm.registerFunction("combat", "place", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.place");
        const glm::vec3 p = ScriptVM::toVec3(L, 2, glm::vec3(NAN)), d = ScriptVM::toVec3(L, 3, glm::vec3(NAN));
        if (!finite(p) || !finite(d)) return luaL_error(L, "combat.place: feet and facing must be Vecs");
        m_world.get(f->id).place(p, d);
        return 0;
    });

    // combat.press(id, "light"|"heavy" [, side]) : buffered, starts when it can
    vm.registerFunction("combat", "press", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.press");
        const std::string in = luaL_checkstring(L, 2);
        if (in != "light" && in != "heavy") return luaL_error(L, "combat.press: light or heavy, not %s", in.c_str());
        SwingFrom side = SwingFrom::Any;
        if (!lua_isnoneornil(L, 3) && !sideOf(lua_tostring(L, 3), side))
            return luaL_error(L, "combat.press: side must be left, right, top, thrust or any");
        f->combo->press(in == "heavy" ? MoveInput::Heavy : MoveInput::Light, side);
        return 0;
    });

    // combat.feint(id) -> true if the wind-up was taken back
    vm.registerFunction("combat", "feint", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.feint");
        lua_pushboolean(L, f->combo->feint(m_world.get(f->id)) ? 1 : 0);
        return 1;
    });

    // combat.block(id, on [, side]) : the guard up (to a side: left, right, top)
    vm.registerFunction("combat", "block", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.block");
        Combatant& c = m_world.get(f->id);
        if (!lua_isnoneornil(L, 3)) {
            GuardSide g = GuardSide::Right;
            if (!guardOf(lua_tostring(L, 3), g)) return luaL_error(L, "combat.block: side must be left, right or top");
            c.setGuard(g);
        }
        c.setBlocking(lua_toboolean(L, 2) != 0);
        return 0;
    });

    // combat.dodge(id) -> true if it rolled
    vm.registerFunction("combat", "dodge", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.dodge");
        lua_pushboolean(L, m_world.get(f->id).dodge() ? 1 : 0);
        return 1;
    });

    // combat.reset(id) : full health, stamina and poise (a new round)
    vm.registerFunction("combat", "reset", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.reset");
        m_world.get(f->id).reset();
        // The limbs grow back on the body too (task 177).
        if (f->drawCuts && f->hurtBody && m_models)
            if (ModelModule* modelsHere = m_models()) modelsHere->setBoneCut(f->hurtBody, {});
        return 0;
    });

    // combat.getUp(id) : up early from a knockdown
    vm.registerFunction("combat", "getUp", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.getUp");
        m_world.get(f->id).getUp();
        return 0;
    });

    // combat.body(id, instance [, {wounds = true}]) : the fighter's hurt boxes ride that body's bones (task 175b): the
    // per-part capsules the duel uses (khy::hitboxesFromBodyShape: head, torso, arms, hands, legs),
    // fitted to its skin once per model, placed every combat.step. A blade then hits what it touches
    // and the event says where (zone). combat.body(id, nil) goes back to the upright capsule.
    // {wounds = true} (task 186, khy/Wounds.h): its neck and limbs can be cut off by a blade's edge and a thrust into
    // its head or neck kills at once (khy::applyWoundDefaults). Task 177: every part resists a blade (cut through in one
    // blow, or the blade stops in it), cut limbs bleed, and a limb that comes off is drawn cut off on the body
    // (ModelModule::setBoneCut; {drawCuts = false} leaves the drawing to the game).
    // {skin = true} (G1013, docs/KONTACT.md "Fight hits on the skin"): the body is also cut into one piece per bone, and
    // a blow counts where it meets that skin, not the capsules' air beside a limb; its event then has onSkin = true,
    // piece (which piece) and rest (the point in that piece's rest space: combat.skinPoint puts it back on the body).
    vm.registerFunction("combat", "body", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.body");
        if (lua_isnoneornil(L, 2)) {
            f->hurtBody = 0;
            f->hitboxes.reset();
            f->skin.reset();
            m_world.get(f->id).clearHurtBoxes();
            m_world.get(f->id).clearSkin();
            return 0;
        }
        ModelModule* modelsHere = m_models ? m_models() : nullptr;
        if (!modelsHere) return luaL_error(L, "combat.body: no model module in this game");
        const auto body = static_cast<uint32_t>(luaL_checkinteger(L, 2));
        const ModelData* rig = modelsHere->model(modelsHere->instanceModel(body));
        if (!rig) return luaL_error(L, "combat.body: %d is not a model instance", static_cast<int>(body));
        bool wounds = false, drawCuts = true;
        if (lua_istable(L, 3)) {
            lua_getfield(L, 3, "wounds");
            wounds = lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);
            lua_getfield(L, 3, "drawCuts");
            if (!lua_isnil(L, -1)) drawCuts = lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);
        }
        f->drawCuts = wounds && drawCuts;
        std::shared_ptr<const HitboxSet>& set = (wounds ? m_woundBodies : m_bodies)[rig];
        if (!set) {
            HitboxSet s = hitboxesFromBodyShape(BodyShape::fit(*rig));
            applyZoneScales(s);
            if (wounds) applyWoundDefaults(s);
            set = std::make_shared<const HitboxSet>(std::move(s));
        }
        if (set->empty()) return luaL_error(L, "combat.body: %d has no skinned body to fit hurt boxes to", static_cast<int>(body));
        f->hurtBody = body;
        // G1013: {skin = true} lands its blows on the body's own skin (one piece per bone, cut once per model).
        bool skin = false;
        if (lua_istable(L, 3)) {
            lua_getfield(L, 3, "skin");
            skin = lua_toboolean(L, -1) != 0;
            lua_pop(L, 1);
        }
        f->skin = skin ? skinOf(body) : nullptr;
        if (!f->skin) m_world.get(f->id).clearSkin();
        // A new set of parts starts its wounds afresh; the same set again (a body bound again) keeps them.
        if (f->hitboxes != set) m_world.get(f->id).setParts(*set);
        f->hitboxes = set;
        placeHurtBoxes(*f);
        lua_pushinteger(L, static_cast<lua_Integer>(set->capsules.size()));
        return 1;
    });

    // combat.wield(id, body, item, {bone = "hand_r", length, radius, grip = 0.12, handle = 0.02, offset, turn, grab = true})
    // -> "grab point" | "shape" | "placed": the item follows the hand bone, and while a swing is active its blade
    // is what hits. Without offset/turn the palm holds its handle and the blade points out past the thumb (task
    // 175b): at the item's first grab point in interactions.json (task 202b, the editor's Interactions; grab =
    // false skips it), else `grip` of the way up its long side from the handle's end (khy::modelHandleEnd: the
    // cross guard's side, not the point's), `handle` m thick, the palm on the blade's flat. Neither end ever goes
    // under the fighter's feet.
    // combat.wield(id, nil) lets go.
    vm.registerFunction("combat", "wield", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.wield");
        if (lua_isnoneornil(L, 2)) {
            formOff(*f);
            if (f->item && m_models)
                if (ModelModule* modelsHere = m_models()) modelsHere->detach(f->item);
            f->body = f->item = 0;
            f->bone = -1;
            m_world.get(f->id).clearStrikeVolumes();
            return 0;
        }
        ModelModule* modelsHere = m_models ? m_models() : nullptr;
        if (!modelsHere) return luaL_error(L, "combat.wield: no model module in this game");
        const auto body = static_cast<uint32_t>(luaL_checkinteger(L, 2));
        const auto item = static_cast<uint32_t>(luaL_checkinteger(L, 3));
        const ModelData* rig = modelsHere->model(modelsHere->instanceModel(body));
        if (!rig) return luaL_error(L, "combat.wield: body %d is not a model instance", static_cast<int>(body));
        if (!modelsHere->model(modelsHere->instanceModel(item))) return luaL_error(L, "combat.wield: item %d is not a model instance", static_cast<int>(item));
        const Weapon& w = f->combo->weapon();
        std::string boneName = "hand_r";
        float length = w.length, radius = w.radius;
        glm::vec3 offset(0.0f), turn(0.0f);
        bool manual = false, placed = false, useGrab = true, grabbed = false;
        float gripAt = 0.12f, handleRadius = 0.02f;
        if (lua_istable(L, 4)) {
            // An offset or a turn: the script places it on the bone itself; else the palm holds the handle.
            lua_getfield(L, 4, "offset");
            lua_getfield(L, 4, "turn");
            manual = !lua_isnil(L, -1) || !lua_isnil(L, -2);
            lua_pop(L, 2);
            placed = ScriptVM::fieldBool(L, 4, "placed", false);
            useGrab = ScriptVM::fieldBool(L, 4, "grab", true);
            gripAt = ScriptVM::fieldNumber(L, 4, "grip", gripAt);
            handleRadius = ScriptVM::fieldNumber(L, 4, "handle", handleRadius);
            boneName = ScriptVM::fieldString(L, 4, "bone", boneName);
            length = ScriptVM::fieldNumber(L, 4, "length", length);
            radius = ScriptVM::fieldNumber(L, 4, "radius", radius);
            offset = ScriptVM::fieldVec3(L, 4, "offset", offset);
            turn = ScriptVM::fieldVec3(L, 4, "turn", turn);
        }
        if (!finite(offset) || !finite(turn) || !std::isfinite(length) || !std::isfinite(radius) || !std::isfinite(gripAt) ||
            !std::isfinite(handleRadius))
            return luaL_error(L, "combat.wield: offset, turn, length, radius, grip and handle must be numbers");
        const int bone = rig->findBone(boneName);
        if (bone < 0) return luaL_error(L, "combat.wield: the body has no bone %s (models.boneNames lists them)", boneName.c_str());
        const ModelData* itemData = modelsHere->model(modelsHere->instanceModel(item));
        glm::mat4 g(1.0f);
        if (manual) {
            // The script's own grip: the item's origin on the bone, turned; its +Y the blade.
            g = glm::translate(glm::mat4(1.0f), offset);
            g = glm::rotate(g, glm::radians(turn.y), glm::vec3(0, 1, 0));
            g = glm::rotate(g, glm::radians(turn.x), glm::vec3(1, 0, 0));
            g = glm::rotate(g, glm::radians(turn.z), glm::vec3(0, 0, 1));
            f->held = WeaponGrip{};
            f->held.inBone = g;
            f->held.toTip = std::max(0.0f, itemData->boundsMax.y);
            f->held.toEnd = std::max(0.0f, -itemData->boundsMin.y);
        } else {
            // Task 175b: held like a sword in the palm (weaponGrip), not hung from the bone. Task 202b:
            // at the item's own grab point when its asset has one (the editor's Interactions), else
            // the handle found from its shape.
            const bool left = boneName.size() >= 2 && boneName.compare(boneName.size() - 2, 2, "_l") == 0;
            f->left = left;
            glm::mat4 frame(1.0f);
            float grabRadius = handleRadius;
            if (useGrab && m_grab && m_grab(item, frame, grabRadius)) {
                f->held = weaponGripAt(*rig, bone, left, *itemData, frame, grabRadius);
                grabbed = true;
            } else {
                f->held = weaponGrip(*rig, bone, left, *itemData, gripAt, handleRadius);
            }
            g = f->held.inBone;
        }
        f->body = body;
        if (f->item && f->item != item) modelsHere->detach(f->item); // the hand let go of the one before
        if (placed) modelsHere->detach(item);                        // someone else's hand holds it (player.hold)
        f->item = item;
        f->bone = bone;
        f->grip = g;
        // Task 196: which way across the striking part its edges (or faces) point.
        float flat = 1.0f;
        f->wide = strikeWideAxis(*itemData, f->held, w.strike.from, w.strike.to, &flat);
        f->round = flat < kRoundFlatness;
        f->roll = f->tilt = 0.0f;
        f->adjust = glm::mat4(1.0f);
        f->adjustShared = false;
        f->haveLast = false;
        f->placed = placed;
        f->kept = 0;
        f->haveInHand = false;
        f->gripGap = 0.0f;
        f->armChain.clear();
        for (int b = bone, k = 0; b >= 0 && k < 3; b = rig->bones[static_cast<size_t>(b)].parent, ++k) f->armChain.push_back(b);
        f->lifted = 0;
        f->rest = 0.0f;
        f->length = std::max(0.0f, length);
        f->radius = std::clamp(radius, 0.005f, 0.5f);
        // The sword form (Weapon::form "sword"): the hand, its forearm and upper arm follow the form's keys, the
        // clip keeps the rest of the body. Only on a body without a pose modifier of its own (a first-person view's).
        // A placed item (player.hold) too: the hand that places it is the form's hand (b67: the player's sword hung
        // point-down between cuts and turned inward after a step, while only the partner had the form).
        formOff(*f);
        if (w.form == "sword" && f->armChain.size() == 3 && !modelsHere->hasPoseModifier(body)) {
            f->formArm = TwoBoneChain{ f->armChain[2], f->armChain[1], f->armChain[0] };
            f->formAlong = glm::mat3(g) * f->held.along;
            f->formEdge = glm::mat3(g) * f->wide;
            f->form = SwordForm{};
            f->formOn = true;
            const CombatantId fid = f->id;
            modelsHere->setPoseModifier(body, [this, fid, rig](std::vector<glm::mat4>& bones, float) {
                auto it = m_fighters.find(fid);
                if (it == m_fighters.end() || !it->second.formOn) return;
                const Fighter& ff = it->second;
                applySwordForm(*rig, bones, ff.formArm, ff.form.now(), ff.formAlong, ff.formEdge, ff.left, 1.0f - ff.down);
            });
        } else if (!w.form.empty() && w.form != "sword" && f->armChain.size() == 3 && !modelsHere->hasPoseModifier(body)) {
            // A style file (khy/WeaponForm.h): the whole body follows it. The item stays in the hand that holds it
            // (the style's main hand); the other hand comes onto the weapon when the style has two.
            std::string why;
            const std::shared_ptr<const WeaponFormData> data = weaponForm(w.form, &why);
            if (!data) return luaL_error(L, "combat.wield: weapon %s: form \"%s\": %s", w.name.c_str(), w.form.c_str(), why.c_str());
            f->styleRig = weaponFormRig(*rig);
            if (f->styleRig.valid()) {
                f->formAlong = glm::mat3(g) * f->held.along;
                f->formEdge = glm::mat3(g) * f->wide;
                f->style.setData(data);
                f->styleOn = true;
                f->advance = 0.0f;
                f->walkHave = false;
                f->walkOwed = 0.0f;
                const CombatantId fid = f->id;
                modelsHere->setPoseModifier(body, [this, fid, rig](std::vector<glm::mat4>& bones, float) {
                    auto it = m_fighters.find(fid);
                    if (it == m_fighters.end() || !it->second.styleOn) return;
                    Fighter& ff = it->second;
                    // The body's bones are in the model's own units: a metre is 1 / the instance's scale of them.
                    ModelModule* mm = m_models ? m_models() : nullptr;
                    const float scale = mm && ff.body ? glm::length(glm::vec3(mm->transform(ff.body)[0])) : 1.0f;
                    // Held in one key by the editor (holdStyleKey): the weapon and the chest as that key says, the feet as they stand.
                    WeaponFormPose pose = ff.style.now();
                    if (ff.styleHeld) {
                        pose.key = ff.styleHeldKey;
                        pose.hipTwist = ff.styleHeldKey.twist;
                        pose.drawn = 1.0f;
                    }
                    // The blade's way in the hand, with the style's own grip turn (the hand turns on the blade, the blade keeps the key's way).
                    glm::vec3 along = ff.formAlong, edge = ff.formEdge;
                    if (ff.style.data().hasGrip()) {
                        const glm::mat3 inBone(ff.grip * styleGrip(ff));
                        along = inBone * ff.held.along;
                        edge = inBone * ff.wide;
                    }
                    ff.styleResult = applyWeaponForm(*rig, bones, ff.styleRig, ff.style.data(), pose, along, edge, ff.left, 1.0f - ff.down,
                                                     scale > 1e-6f ? 1.0f / scale : 1.0f, ff.bodyContact.get(), &ff.contactState);
                });
            }
        }
        lua_pushstring(L, manual ? "placed" : (grabbed ? "grab point" : "shape")); // how the hand found the handle
        return 1;
    });

    // combat.bodyContact(id, on, measureOnly) -> true when it is on: this fighter's own arms are kept out of its own body while it
    // fights from a style file (khy/BodyContact.h: the body model cut into a piece per bone; the elbows swing round
    // the body, then the weapon gives way). The first fighter of a model pays for the cut (a tenth of a second or so);
    // the others share it. false: the model has no skin to cut, or `on` was false. `measureOnly`: the pose is left as
    // the style placed it and combat.formInfo's selfBefore says how deep the arms are in the body (old against new).
    vm.registerFunction("combat", "bodyContact", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.bodyContact");
        const bool on = lua_isnone(L, 2) || lua_toboolean(L, 2);
        f->bodyContact.reset();
        f->contactState = WeaponFormContactState{};
        ModelModule* modelsHere = m_models ? m_models() : nullptr;
        if (on && modelsHere && f->body) {
            if (const ModelData* rig = modelsHere->model(modelsHere->instanceModel(f->body))) {
                std::shared_ptr<const BodyContact>& made = m_bodyContacts[rig];
                if (!made) made = std::make_shared<const BodyContact>(BodyContact::build(*rig));
                if (made->valid()) f->bodyContact = made;
            }
        }
        f->contactState.measureOnly = lua_toboolean(L, 3) != 0;
        lua_pushboolean(L, f->bodyContact != nullptr);
        return 1;
    });

    // combat.skinRecord(instance, tick) -> the newest tick kept: a host keeps a body's pose for each net tick (G811,
    // khy/LimbHits.h: 64 ticks; ticks it skipped get the same pose), so a friend's hit can be judged on the pose their
    // screen showed (combat.skinJudge). tick: the shared clock times the tick rate (net.time() * 60), fractions dropped.
    vm.registerFunction("combat", "skinRecord", [this](lua_State* L) {
        const auto instance = static_cast<uint32_t>(luaL_checkinteger(L, 1));
        const double t = luaL_checknumber(L, 2);
        if (!(t >= 0.0)) return luaL_error(L, "combat.skinRecord: the tick is a number from 0");
        glm::mat4 model(1.0f);
        std::vector<glm::mat4> skin;
        if (!skinOf(instance, &model, &skin)) {
            lua_pushnil(L);
            return 1;
        }
        const auto tick = static_cast<uint32_t>(t);
        auto it = m_skinHistory.find(instance);
        if (it == m_skinHistory.end()) it = m_skinHistory.emplace(instance, LimbPoseHistory(64)).first;
        LimbPoseHistory& h = it->second;
        const uint32_t from = h.newest() > 0 && tick > h.newest() ? std::max(h.newest() + 1, tick > 8 ? tick - 8 : 0u) : tick;
        for (uint32_t k = from; k <= tick; ++k) h.record(k, model, skin);
        lua_pushinteger(L, static_cast<lua_Integer>(h.newest()));
        return 1;
    });

    // combat.skinTouch(id, instance) -> nil or {piece, rest = Vec, point = Vec, distance}: where this fighter's strike (its
    // blade, from last step's place to this one) meets that body's skin now, while its swing is active (G811: a joined
    // screen claims the hit it sees with this and combat.skinJudge decides it on the host). Pieces whose ball the blade
    // does not reach are not looked at.
    vm.registerFunction("combat", "skinTouch", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.skinTouch");
        const auto instance = static_cast<uint32_t>(luaL_checkinteger(L, 2));
        const Combatant& c = m_world.get(f->id);
        glm::mat4 model(1.0f);
        std::vector<glm::mat4> skin;
        const std::shared_ptr<const std::vector<BonePiece>> pieces = c.state() == Combatant::State::Active ? skinOf(instance, &model, &skin) : nullptr;
        if (!pieces || !c.hasStrikeVolumes()) {
            lua_pushnil(L);
            return 1;
        }
        ModelModule* modelsHere = m_models();
        const ModelData* rig = modelsHere->model(modelsHere->instanceModel(instance));
        std::vector<glm::vec4>& bounds = m_skinBounds[rig];
        if (bounds.size() != pieces->size()) {
            bounds.clear();
            for (const BonePiece& p : *pieces) {
                glm::vec3 lo(1e30f), hi(-1e30f);
                for (const glm::vec3& q : p.points) { lo = glm::min(lo, q); hi = glm::max(hi, q); }
                const glm::vec3 mid = p.points.empty() ? glm::vec3(0.0f) : (lo + hi) * 0.5f;
                float r = 0.0f;
                for (const glm::vec3& q : p.points) r = std::max(r, glm::length(q - mid));
                bounds.emplace_back(mid, r);
            }
        }
        const std::vector<Capsule>& now = c.strikeVolumes();
        const std::vector<Capsule>& before = c.strikeVolumesBefore();
        int bestPiece = -1;
        LimbSkinPoint best;
        best.distance = 1e30f;
        constexpr int kSweep = 3, kAlong = 6;
        for (size_t v = 0; v < now.size(); ++v) {
            const Capsule& b = v < before.size() ? before[v] : now[v];
            for (int s = 0; s <= kSweep; ++s) {
                const float w = static_cast<float>(s) / kSweep;
                const glm::vec3 a = glm::mix(b.a, now[v].a, w), e = glm::mix(b.b, now[v].b, w);
                const float radius = now[v].radius;
                for (size_t i = 0; i < pieces->size(); ++i) {
                    const BonePiece& p = (*pieces)[i];
                    const glm::mat4 m = model * (p.bone >= 0 && static_cast<size_t>(p.bone) < skin.size() ? skin[static_cast<size_t>(p.bone)] : glm::mat4(1.0f));
                    const glm::vec3 centre(m * glm::vec4(glm::vec3(bounds[i]), 1.0f));
                    const float scale = glm::length(glm::vec3(m[0]));
                    // The blade's segment against the piece's ball first.
                    const glm::vec3 ae = e - a;
                    const float len2 = glm::dot(ae, ae);
                    const float t = len2 > 1e-12f ? std::clamp(glm::dot(centre - a, ae) / len2, 0.0f, 1.0f) : 0.0f;
                    if (glm::length(a + ae * t - centre) > bounds[i].w * scale + radius) continue;
                    for (int k = 0; k <= kAlong; ++k) {
                        const LimbSkinPoint q = nearestOnLimb(p, model, skin, glm::mix(a, e, static_cast<float>(k) / kAlong));
                        if (q.found && q.distance <= radius && q.distance < best.distance) {
                            best = q;
                            bestPiece = static_cast<int>(i);
                        }
                    }
                }
            }
        }
        if (bestPiece < 0) {
            lua_pushnil(L);
            return 1;
        }
        lua_createtable(L, 0, 4);
        setField(L, "piece", static_cast<float>(bestPiece));
        setVec(L, "rest", best.rest);
        setVec(L, "point", best.world);
        setField(L, "distance", best.distance);
        return 1;
    });

    // combat.skinJudge(instance, {piece, rest = Vec, tick, seen = Vec [, onSkin = 0.01, seenOff = 0.25]}) -> {ok, why,
    // seenOff, skinOff, world}: the host's answer to a friend's hit on that body (G811, khy/LimbHits.h judgeLimbHit):
    // its pose at the friend's tick (combat.skinRecord), the claimed rest point posed with it. seenOff (m) is how far
    // that lands from where the friend saw it: the host/client pose difference. why says what failed ("" when ok).
    vm.registerFunction("combat", "skinJudge", [this](lua_State* L) {
        const auto instance = static_cast<uint32_t>(luaL_checkinteger(L, 1));
        luaL_checktype(L, 2, LUA_TTABLE);
        const std::shared_ptr<const std::vector<BonePiece>> pieces = skinOf(instance);
        const auto it = m_skinHistory.find(instance);
        LimbHitClaim c;
        const float piece = ScriptVM::fieldNumber(L, 2, "piece", -1.0f);
        c.tick = ScriptVM::fieldNumber(L, 2, "tick", 0.0f);
        c.rest = ScriptVM::fieldVec3(L, 2, "rest", glm::vec3(0.0f));
        c.seen = ScriptVM::fieldVec3(L, 2, "seen", glm::vec3(0.0f));
        LimbHitRules rules;
        rules.onSkin = ScriptVM::fieldNumber(L, 2, "onSkin", rules.onSkin);
        rules.seenOff = ScriptVM::fieldNumber(L, 2, "seenOff", rules.seenOff);
        LimbHitVerdict v;
        if (!pieces || it == m_skinHistory.end()) v.why = "no skin kept for that body (combat.skinRecord)";
        else if (!(piece >= 0.0f && piece < 256.0f)) v.why = "no such piece";
        else {
            c.piece = static_cast<uint8_t>(piece);
            v = judgeLimbHit(c, *pieces, it->second, rules);
        }
        lua_createtable(L, 0, 5);
        setBool(L, "ok", v.ok);
        setField(L, "why", v.why);
        setField(L, "seenOff", v.seenOff);
        setField(L, "skinOff", v.skinOff);
        setVec(L, "world", v.world);
        return 1;
    });

    // combat.skinPoint(instance, piece, rest) -> Vec or nil: a rest-space point of one of the body's pieces where it is
    // now (G1013): a wound mark that stays on that spot of the arm whatever the pose. nil: no such piece.
    vm.registerFunction("combat", "skinPoint", [this](lua_State* L) {
        const auto instance = static_cast<uint32_t>(luaL_checkinteger(L, 1));
        const lua_Integer piece = luaL_checkinteger(L, 2);
        const glm::vec3 rest = ScriptVM::toVec3(L, 3);
        glm::mat4 model(1.0f);
        std::vector<glm::mat4> skin;
        const std::shared_ptr<const std::vector<BonePiece>> pieces = skinOf(instance, &model, &skin);
        if (!pieces || piece < 0 || static_cast<size_t>(piece) >= pieces->size()) {
            lua_pushnil(L);
            return 1;
        }
        ScriptVM::pushVec3(L, limbPointInWorld((*pieces)[static_cast<size_t>(piece)], rest, model, skin));
        return 1;
    });

    // combat.heldAdjust(id) -> 16 numbers (column major) or nil: the turn about its handle this fighter's
    // weapon wants (its striking side leading the swing, its blade out of a body it hit), for a hand that
    // places the item itself (combat.wield {placed = true}): player.holdAdjust(combat.heldAdjust(me)).
    vm.registerFunction("combat", "heldAdjust", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.heldAdjust");
        if (!f->item || !f->placed) {
            lua_pushnil(L);
            return 1;
        }
        f->adjustShared = true;
        lua_createtable(L, 16, 0);
        for (int i = 0; i < 16; ++i) {
            lua_pushnumber(L, static_cast<lua_Number>(f->adjust[i / 4][i % 4]));
            lua_rawseti(L, -2, i + 1);
        }
        return 1;
    });

    // Free-flow targeting (task 184, khy/CombatTargeting.h, docs/COMBAT.md "Targeting").
    // Numbers given to any of these stay for the fighter: reach, cone, stepSpeed, turnRate, stopDistance, lockRange.
    auto readConfig = [](lua_State* L, int index, targeting::Config& c) {
        if (!lua_istable(L, index)) return;
        c.reach = ScriptVM::fieldNumber(L, index, "reach", c.reach);
        c.coneDegrees = ScriptVM::fieldNumber(L, index, "cone", c.coneDegrees);
        c.stepSpeed = ScriptVM::fieldNumber(L, index, "stepSpeed", c.stepSpeed);
        c.turnRate = ScriptVM::fieldNumber(L, index, "turnRate", c.turnRate);
        c.stopDistance = ScriptVM::fieldNumber(L, index, "stopDistance", c.stopDistance);
        c.maxLockRange = ScriptVM::fieldNumber(L, index, "lockRange", c.maxLockRange);
        c.stickiness = ScriptVM::fieldNumber(L, index, "stickiness", c.stickiness);
        c.reach = std::clamp(c.reach, 0.5f, 30.0f);
        c.coneDegrees = std::clamp(c.coneDegrees, 5.0f, 180.0f);
        c.stepSpeed = std::clamp(c.stepSpeed, 0.0f, 12.0f); // a sprint at most: no teleport
        c.turnRate = std::clamp(c.turnRate, 30.0f, 2000.0f);
        c.stopDistance = std::clamp(c.stopDistance, 0.2f, c.reach);
        c.maxLockRange = std::clamp(c.maxLockRange, 2.0f, 60.0f);
        c.stickiness = std::clamp(c.stickiness, 0.0f, 2.0f);
    };
    // combat.pickTarget(id, aim [, opts]) -> the enemy the stick points at, or nil. aim is a Vec on the ground (the stick, camera-relative);
    // a zero Vec keeps the chosen enemy, else takes the nearest in front. A hard lock keeps its enemy.
    vm.registerFunction("combat", "pickTarget", [this, readConfig](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.pickTarget");
        const glm::vec3 aim = lua_isnoneornil(L, 2) ? glm::vec3(0.0f) : ScriptVM::toVec3(L, 2);
        readConfig(L, 3, f->targeting);
        const Combatant& c = m_world.get(f->id);
        const std::vector<targeting::Candidate> enemies = enemiesOf(*f);
        if (f->lock.hard && f->lock.update(c.feet(), enemies, f->targeting)) {
            f->target = f->lock.target;
        } else {
            f->target = targeting::pick(c.feet(), c.facing(), aim, enemies, f->target, f->targeting);
        }
        if (f->target) lua_pushinteger(L, lua_Integer(f->target));
        else lua_pushnil(L);
        return 1;
    });
    // combat.target(id) -> the enemy chosen now (or nil), and whether it is hard locked.
    vm.registerFunction("combat", "target", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.target");
        const Combatant* t = f->target ? m_world.find(f->target) : nullptr;
        if (t && t->alive()) lua_pushinteger(L, lua_Integer(f->target));
        else lua_pushnil(L);
        lua_pushboolean(L, f->lock.hard ? 1 : 0);
        return 2;
    });
    // combat.lock(id [, on, opts]) -> whether the hard lock is on. No `on`: it toggles. On picks the enemy in front.
    vm.registerFunction("combat", "lock", [this, readConfig](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.lock");
        readConfig(L, 3, f->targeting);
        const Combatant& c = m_world.get(f->id);
        const bool want = lua_isnoneornil(L, 2) ? !f->lock.hard : lua_toboolean(L, 2) != 0;
        if (want != f->lock.hard) f->lock.toggle(c.feet(), c.facing(), enemiesOf(*f), f->targeting);
        if (f->lock.hard) f->target = f->lock.target;
        lua_pushboolean(L, f->lock.hard ? 1 : 0);
        return 1;
    });
    // combat.flick(id, aim) -> the enemy a hard lock moves to: the next one the stick flicks toward, seen from the locked enemy.
    vm.registerFunction("combat", "flick", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.flick");
        const glm::vec3 aim = ScriptVM::toVec3(L, 2);
        const CombatantId id = f->lock.flick(aim, enemiesOf(*f), f->targeting);
        if (f->lock.hard) f->target = f->lock.target;
        if (id && f->lock.hard) lua_pushinteger(L, lua_Integer(id));
        else lua_pushnil(L);
        return 1;
    });
    // combat.approach(id, dt) -> {velocity, facing, yaw, distance, reaches, arrived}: how the body turns and steps to the chosen enemy this step,
    // within the body's limits. Nothing happens to the fighter: the game moves its body by velocity and faces it by facing.
    vm.registerFunction("combat", "approach", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.approach");
        const float dt = static_cast<float>(luaL_checknumber(L, 2));
        if (!(dt > 0.0f && dt <= 1.0f)) return luaL_error(L, "combat.approach: dt is above 0 and at most 1 second");
        const Combatant* t = f->target ? m_world.find(f->target) : nullptr;
        if (!t || !t->alive()) {
            lua_pushnil(L);
            return 1;
        }
        const Combatant& c = m_world.get(f->id);
        const targeting::Approach a = targeting::approach(c.feet(), c.facing(), t->feet(), dt, f->targeting);
        lua_createtable(L, 0, 6);
        ScriptVM::pushVec3(L, a.velocity);
        lua_setfield(L, -2, "velocity");
        const float yaw = glm::radians(a.yawDegrees);
        ScriptVM::pushVec3(L, glm::vec3(std::sin(yaw), 0.0f, std::cos(yaw)));
        lua_setfield(L, -2, "facing");
        setField(L, "yaw", a.yawDegrees);
        setField(L, "distance", a.distance);
        lua_pushboolean(L, a.reaches ? 1 : 0);
        lua_setfield(L, -2, "reaches");
        lua_pushboolean(L, a.arrived ? 1 : 0);
        lua_setfield(L, -2, "arrived");
        return 1;
    });
    // combat.brain(id [, personality]) : gives the fighter an enemy mind (khy::enemy::Brain), or with nil takes it away. Every field of the
    // personality is optional (sightRange, sightCone, hearRange, alertTime, attackRange, circleRadius, patrolSpeed, walkSpeed, runSpeed,
    // aggression, reaction, accuracy, parryChance, dodgeChance, woundedHealth, woundedTime, courage, fleeMorale, woundMorale,
    // allyDeathMorale, moraleRecovery, cowerTime, maimMorale, crawlSpeed); `seed` fixes its random choices; `patrol` is a list of Vecs it walks round.
    vm.registerFunction("combat", "brain", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.brain");
        if (lua_isnoneornil(L, 2)) {
            f->brain.reset();
            return 0;
        }
        luaL_checktype(L, 2, LUA_TTABLE);
        enemy::Personality p;
        auto num = [&](const char* k, float& v, float lo, float hi) { v = std::clamp(ScriptVM::fieldNumber(L, 2, k, v), lo, hi); };
        num("sightRange", p.sightRange, 0.5f, 100.0f);
        num("sightCone", p.sightCone, 10.0f, 360.0f);
        num("hearRange", p.hearRange, 0.0f, 100.0f);
        num("alertTime", p.alertTime, 0.0f, 10.0f);
        num("attackRange", p.attackRange, 0.3f, 10.0f);
        num("circleRadius", p.circleRadius, 0.5f, 30.0f);
        num("patrolSpeed", p.patrolSpeed, 0.0f, 12.0f);
        num("walkSpeed", p.walkSpeed, 0.0f, 12.0f);
        num("runSpeed", p.runSpeed, 0.0f, 12.0f);
        num("aggression", p.aggression, 0.0f, 1.0f);
        num("reaction", p.reaction, 0.0f, 5.0f);
        num("accuracy", p.accuracy, 0.0f, 1.0f);
        num("parryChance", p.parryChance, 0.0f, 1.0f);
        num("dodgeChance", p.dodgeChance, 0.0f, 1.0f);
        num("woundedHealth", p.woundedHealth, 0.0f, 1.0f);
        num("woundedTime", p.woundedTime, 0.0f, 10.0f);
        num("courage", p.courage, 0.0f, 1.0f);
        num("fleeMorale", p.fleeMorale, 0.0f, 1.0f);
        num("woundMorale", p.woundMorale, 0.0f, 10.0f);
        num("allyDeathMorale", p.allyDeathMorale, 0.0f, 1.0f);
        num("moraleRecovery", p.moraleRecovery, 0.0f, 1.0f);
        num("cowerTime", p.cowerTime, 0.0f, 60.0f);
        num("maimMorale", p.maimMorale, 0.0f, 10.0f);
        num("crawlSpeed", p.crawlSpeed, 0.0f, 3.0f);
        const auto seed = static_cast<uint32_t>(ScriptVM::fieldNumber(L, 2, "seed", static_cast<float>(f->id) + 1.0f));
        f->brain = std::make_unique<enemy::Brain>(p, seed);
        lua_getfield(L, 2, "patrol");
        if (lua_istable(L, -1)) {
            std::vector<glm::vec3> pts;
            const int n = static_cast<int>(lua_rawlen(L, -1));
            for (int i = 1; i <= n && i <= 64; ++i) {
                lua_rawgeti(L, -1, i);
                pts.push_back(ScriptVM::toVec3(L, -1));
                lua_pop(L, 1);
            }
            f->brain->setPatrol(std::move(pts));
        }
        lua_pop(L, 1);
        return 0;
    });
    // combat.tokens(team [, n]) -> how many fighters of the team strike at once (default 2); with n it sets it. The brains of the team share it.
    vm.registerFunction("combat", "tokens", [this](lua_State* L) {
        const int team = static_cast<int>(luaL_checkinteger(L, 1));
        enemy::AttackTokens& t = m_tokens.try_emplace(team, 2).first->second;
        if (!lua_isnoneornil(L, 2)) t.setMax(static_cast<int>(luaL_checkinteger(L, 2)));
        lua_pushinteger(L, t.max());
        lua_pushinteger(L, t.out());
        return 2;
    });
    // combat.think(id, dt [, target]) -> {velocity, facing, mode, wounded, action, target}: runs the fighter's mind one step. It looks at `target`
    // (a fighter id; default the nearest living enemy), does what the mind decides (press, guard, dodge) and gives back where to walk (velocity,
    // m/s on the ground) and which way to face; the game moves the body and plays its animation. `wounded` is true on the frame it starts to
    // hold its wound (play the scream); `action` is "light", "heavy", "guard", "dodge" or "" for what it did this step.
    vm.registerFunction("combat", "think", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.think");
        const float dt = static_cast<float>(luaL_checknumber(L, 2));
        if (!(dt > 0.0f && dt <= 1.0f)) return luaL_error(L, "combat.think: dt is above 0 and at most 1 second");
        if (!f->brain) return luaL_error(L, "combat.think: %d has no mind (combat.brain)", static_cast<int>(f->id));
        Combatant& c = m_world.get(f->id);
        const Combatant* t = nullptr;
        if (!lua_isnoneornil(L, 3)) {
            t = m_world.find(static_cast<CombatantId>(luaL_checkinteger(L, 3)));
        } else {
            float best = 1e30f;
            for (const targeting::Candidate& e : enemiesOf(*f)) {
                const float d = glm::length(glm::vec3(e.feet.x - c.feet().x, 0.0f, e.feet.z - c.feet().z));
                if (d < best) {
                    best = d;
                    t = m_world.find(e.id);
                }
            }
        }
        enemy::Senses s;
        s.feet = c.feet();
        s.facing = c.facing();
        s.healthFraction = c.healthFraction();
        s.alive = c.alive();
        s.busy = c.state() != Combatant::State::Idle;
        s.limbsOff = c.wounds().limbsOff();
        s.armed = c.wounds().armed();
        s.crawling = c.state() == Combatant::State::Crawling;
        if (t && t->alive()) {
            s.hasTarget = true;
            s.targetFeet = t->feet();
            s.targetFacing = t->facing();
            s.targetState = t->state();
            s.targetSwingFrom = t->currentAttack().from;
            s.targetWindupLeft = t->windupLeft();
        }
        m_world.forEach([&](const Combatant& e) {
            if (e.team() == c.team() && !e.alive() && glm::length(e.feet() - c.feet()) < 10.0f) ++s.alliesDeadNearby;
        });
        enemy::AttackTokens& tokens = m_tokens.try_emplace(c.team(), 2).first->second;
        const enemy::Decision d = f->brain->think(s, dt, &tokens, f->id);
        using A = enemy::Decision::Action;
        const char* did = "";
        switch (d.action) {
        case A::Light:
            f->combo->press(MoveInput::Light, d.side);
            did = "light";
            break;
        case A::Heavy:
            f->combo->press(MoveInput::Heavy, d.side);
            did = "heavy";
            break;
        case A::GuardUp: {
            const SwingFrom on = arrivesOn(d.side);
            c.setGuard(on == SwingFrom::Left ? GuardSide::Left : on == SwingFrom::Top ? GuardSide::Top : GuardSide::Right);
            c.setBlocking(true);
            did = "guard";
            break;
        }
        case A::GuardDown: c.setBlocking(false); break;
        case A::Dodge:
            c.setBlocking(false);
            if (c.dodge()) did = "dodge";
            break;
        case A::None: break;
        }
        if (d.mode == enemy::Mode::Flee || d.mode == enemy::Mode::Dead || d.mode == enemy::Mode::Crawl) c.setBlocking(false);
        lua_createtable(L, 0, 6);
        ScriptVM::pushVec3(L, d.velocity);
        lua_setfield(L, -2, "velocity");
        ScriptVM::pushVec3(L, d.face);
        lua_setfield(L, -2, "facing");
        setField(L, "mode", enemy::modeName(d.mode));
        setField(L, "action", did);
        lua_pushboolean(L, d.wounded ? 1 : 0);
        lua_setfield(L, -2, "wounded");
        if (t) {
            lua_pushinteger(L, lua_Integer(t->id()));
            lua_setfield(L, -2, "target");
        }
        return 1;
    });

    // combat.swap(id, weapon) -> true when the fighter took up another weapon: only while it is free (idle, in the recovery of a swing or a
    // dodge that is ending), so a combo can go on with another weapon. The next press starts that weapon's combo.
    vm.registerFunction("combat", "swap", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.swap");
        const std::string wname = luaL_checkstring(L, 2);
        std::string why;
        const Weapon* w = weapon(wname, &why);
        if (!w) return luaL_error(L, "combat.swap: %s", why.c_str());
        Combatant& c = m_world.get(f->id);
        const bool free = c.state() == Combatant::State::Idle || c.state() == Combatant::State::Recovery || c.dodgeChains();
        if (!free || c.state() == Combatant::State::Dead) {
            lua_pushboolean(L, 0);
            return 1;
        }
        f->combo->setWeapon(*w);
        c.stats().parryWindow = w->parryWindow;
        lua_pushboolean(L, 1);
        return 1;
    });

    // combat.info(id) -> {state, phase, move, step, from, health, stamina, poise, ..., blocking, guard}
    vm.registerFunction("combat", "info", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.info");
        const Combatant& c = m_world.get(f->id);
        const ComboRunner& r = *f->combo;
        lua_createtable(L, 0, 24);
        setField(L, "state", stateName(c.state()));
        const float len = c.stateLength();
        setField(L, "phase", len > 0.0f ? std::clamp(c.stateTime() / len, 0.0f, 1.0f) : 0.0f);
        setField(L, "move", r.current() ? r.current()->id.c_str() : "");
        setField(L, "step", static_cast<float>(r.step()));
        setField(L, "from", toString(c.currentAttack().from));
        setField(L, "health", c.health());
        setField(L, "maxHealth", c.stats().maxHealth);
        setField(L, "stamina", c.stamina());
        setField(L, "maxStamina", c.stats().maxStamina);
        setField(L, "poise", c.poise());
        setField(L, "maxPoise", c.stats().maxPoise);
        setBool(L, "blocking", c.blocking());
        setField(L, "guard", toString(c.guard()));
        setBool(L, "canAttack", c.canAttack());
        setBool(L, "canFeint", c.canFeint());
        setBool(L, "held", c.held());
        setField(L, "gripGap", f->gripGap); // m between the handle and the fist as drawn last frame (0: the item moves with the hand)
        setField(L, "wristTurn", f->wristTurn); // degrees the blade stands off the fist's line (0 while the weapon lies on the floor)
        setField(L, "weaponLifted", static_cast<float>(f->lifted)); // task 175b: frames the floor guard lifted its weapon
        setField(L, "weaponKeptOut", static_cast<float>(f->kept)); // task 175b: frames its blade was turned out of its own body
        setField(L, "hurtBoxes", static_cast<float>(c.hurtBoxes().size()));
        // Task 186, wounds: whether it still holds its weapon, crawls, holds its wound (and which part), the limbs cut off.
        {
            const Wounds& w = c.wounds();
            setBool(L, "armed", w.armed());
            setBool(L, "crawling", c.state() == Combatant::State::Crawling);
            setBool(L, "holdsWound", c.holdsWound());
            const int wp = c.woundPart();
            const bool named = f->hitboxes && wp >= 0 && static_cast<size_t>(wp) < f->hitboxes->capsules.size();
            setField(L, "woundPart", named ? f->hitboxes->capsules[static_cast<size_t>(wp)].name.c_str() : "");
            lua_createtable(L, 0, 0);
            int n = 0;
            for (Limb l : { Limb::Head, Limb::ArmLeft, Limb::ArmRight, Limb::LegLeft, Limb::LegRight }) {
                if (!w.limbOff(l)) continue;
                lua_pushstring(L, toString(l));
                lua_rawseti(L, -2, ++n);
            }
            lua_setfield(L, -2, "limbsOff");
            lua_createtable(L, 0, 0);
            n = 0;
            for (size_t i = 0; f->hitboxes && i < f->hitboxes->capsules.size(); ++i) {
                if (!w.off(static_cast<int>(i))) continue;
                lua_pushstring(L, f->hitboxes->capsules[i].name.c_str());
                lua_rawseti(L, -2, ++n);
            }
            lua_setfield(L, -2, "partsOff");
            setField(L, "cut", toString(c.strikeCut()));
        }
        // Task 196, strike surfaces: what leads now and the frames it rolled to lead, landed wrong
        // (a blade's flat), was held out of a body it hit.
        setField(L, "surface", f->surface.c_str());
        setField(L, "strike", toString(r.weapon().strike.kind));
        setField(L, "roll", f->roll);
        setField(L, "aimed", static_cast<float>(f->aimed));
        setField(L, "wrongSide", static_cast<float>(f->wrong));
        setField(L, "keptOff", static_cast<float>(f->keptOff));
        setField(L, "weaponLaid", static_cast<float>(f->laid));
        setField(L, "windupLeft", c.windupLeft());
        setBool(L, "alive", c.alive());
        setField(L, "team", static_cast<float>(c.team()));
        setVec(L, "feet", c.feet());
        setVec(L, "facing", c.facing());
        setField(L, "weapon", r.weapon().name.c_str());
        setField(L, "build", r.build().name.c_str());
        setField(L, "hand", r.hand() == Hand::Left ? "left" : "right");
        setField(L, "speed", r.build().speed() * r.weapon().moveSpeed);
        return 1;
    });

    // combat.started(id) -> the move that began in the last combat.step (clip, mirror, rate...) or nil
    vm.registerFunction("combat", "started", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.started");
        if (!f->started) {
            lua_pushnil(L);
            return 1;
        }
        pushMove(L, f->start);
        return 1;
    });

    // combat.formAim(id, yaw, pitch): where the fighter's next attacks go, in degrees to its right and up of
    // straight ahead (a weapon with a style file, khy/WeaponForm.h; the style caps both). Nothing without a style.
    vm.registerFunction("combat", "formAim", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.formAim");
        const float yaw = static_cast<float>(luaL_optnumber(L, 2, 0.0)), pitch = static_cast<float>(luaL_optnumber(L, 3, 0.0));
        if (!std::isfinite(yaw) || !std::isfinite(pitch)) return luaL_error(L, "combat.formAim: yaw and pitch are numbers (degrees)");
        f->aimYaw = std::clamp(yaw, -90.0f, 90.0f);
        f->aimPitch = std::clamp(pitch, -80.0f, 80.0f);
        return 0;
    });

    // combat.formAdvance(id) -> metres the style's steps carried the fighter forward since the last call (a passing
    // step goes one stance forward): the game moves the body that far along its facing, so the planted foot stays put.
    vm.registerFunction("combat", "formAdvance", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.formAdvance");
        lua_pushnumber(L, static_cast<lua_Number>(f->advance));
        f->advance = 0.0f;
        return 1;
    });

    // combat.formDraw(id, drawn, seconds): takes the weapon up into the style's guard (drawn = true, the default)
    // or puts it away (false: the clip's body comes back), over `seconds` (0.4).
    vm.registerFunction("combat", "formDraw", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.formDraw");
        const bool drawn = lua_isnoneornil(L, 2) || lua_toboolean(L, 2);
        const float seconds = static_cast<float>(luaL_optnumber(L, 3, 0.4));
        if (!(seconds >= 0.0f && seconds < 60.0f)) return luaL_error(L, "combat.formDraw: seconds is 0 to 60");
        if (!f->styleOn) return 0;
        if (drawn) f->style.draw(seconds);
        else f->style.sheathe(seconds);
        return 0;
    });

    // combat.formStyle(id, name, seconds) -> true: the fighter changes to another style of its weapon (a style file's
    // name, "longsword_plough"); the blade goes to the new guard over `seconds` (0.3). false when its weapon has no
    // style (nothing to change from). An unknown style is an error with the reason.
    vm.registerFunction("combat", "formStyle", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.formStyle");
        const char* name = luaL_checkstring(L, 2);
        const float seconds = static_cast<float>(luaL_optnumber(L, 3, 0.3));
        if (!(seconds >= 0.0f && seconds < 60.0f)) return luaL_error(L, "combat.formStyle: seconds is 0 to 60");
        std::string why;
        const std::shared_ptr<const WeaponFormData> data = weaponForm(name, &why);
        if (!data) return luaL_error(L, "combat.formStyle: %s", why.c_str());
        if (f->styleOn) f->style.change(data, seconds);
        lua_pushboolean(L, f->styleOn);
        return 1;
    });

    // combat.formInfo(id) -> nil without a style, or {name, title, cutting, drawn, step, stepT, leadLeft, gripGap,
    // handMiss, handsApart, offHand, balance, feetCrossed, feetInLine, footLeft = {x,y,z}, footRight, footLeftDown, footRightDown,
    // tip = {x,y,z}, edge = {x,y,z}, wantTip, wantEdge}: what the style's
    // last frame came to, for tests and films (gripGap: m the other hand is off its place on the weapon; handMiss: m
    // the main hand is off the key; balance: m the hips are outside the feet's support line).
    vm.registerFunction("combat", "formInfo", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.formInfo");
        if (!f->styleOn) {
            lua_pushnil(L);
            return 1;
        }
        const WeaponFormData& d = f->style.data();
        const WeaponFormPose& p = f->style.now();
        const WeaponFormResult& r = f->styleResult;
        const int mainSide = f->left ? 0 : 1, offSide = 1 - mainSide;
        lua_createtable(L, 0, 16);
        setField(L, "name", d.name.c_str());
        setField(L, "title", d.title.c_str());
        setBool(L, "cutting", f->style.cutting());
        setField(L, "drawn", p.drawn);
        setField(L, "step", toString(p.step));
        setField(L, "stepT", p.stepT);
        setBool(L, "leadLeft", f->style.leadLeft());
        setField(L, "gripGap", r.handUsed[offSide] ? glm::length(r.hand[offSide] - r.handWant[offSide]) / r.unitsPerMetre : 0.0f);
        setField(L, "handMiss", r.handUsed[mainSide] ? glm::length(r.hand[mainSide] - r.handWant[mainSide]) / r.unitsPerMetre : 0.0f);
        setField(L, "handsApart", r.handUsed[offSide] ? r.handsApart : 0.0f); // m between the hands as posed
        setField(L, "offHand", d.hands >= 2 ? d.offHand : 0.0f);              // m along the weapon the style puts the second hand
        setField(L, "unitsPerMetre", r.unitsPerMetre); // the body model's units in a metre (1 / its instance's scale)
        setField(L, "balance", r.balance);
        setBool(L, "feetCrossed", r.feetCrossed);
        setBool(L, "feetInLine", r.feetInLine);
        // Body contact: m the arms were inside the body as the style placed them, and m they are left inside.
        setBool(L, "bodyContact", f->bodyContact != nullptr);
        setField(L, "selfBefore", r.selfBefore / r.unitsPerMetre);
        setField(L, "selfAfter", r.selfAfter / r.unitsPerMetre);
        auto vec = [&](const char* name, const glm::vec3& v) {
            lua_createtable(L, 0, 3);
            setField(L, "x", v.x);
            setField(L, "y", v.y);
            setField(L, "z", v.z);
            lua_setfield(L, -2, name);
        };
        // Walking in the guard: where each foot is in the world (the body's own left one, then its right) and whether
        // it is on the floor (not in a walking step's lift), for a film's check that a foot on the floor stays put.
        {
            ModelModule* mm = m_models ? m_models() : nullptr;
            const glm::mat4 world = mm && f->body ? mm->transform(f->body) : glm::mat4(1.0f);
            vec("footLeft", glm::vec3(world * glm::vec4(r.foot[0], 1.0f)));
            vec("footRight", glm::vec3(world * glm::vec4(r.foot[1], 1.0f)));
            // (Of the pose that was drawn, as the feet are: the style itself is a step ahead of it by now.)
            setBool(L, "footLeftDown", r.footDown[0]);
            setBool(L, "footRightDown", r.footDown[1]);
        }
        vec("tip", r.tip);   // model space: the blade as held
        vec("edge", r.edge);
        vec("keyTip", p.key.tip); // the style's frame (x right, y up, z ahead): what the key asked
        vec("keyEdge", p.key.edge);
        return 1;
    });

    // combat.shot(id) -> the arrow's speed (m/s) if a bow let go in the last combat.step, else nil
    vm.registerFunction("combat", "shot", [this](lua_State* L) {
        Fighter* f = fighter(L, 1, "combat.shot");
        if (f->shot > 0.0f) lua_pushnumber(L, static_cast<lua_Number>(f->shot));
        else lua_pushnil(L);
        return 1;
    });

    // combat.step(dt) -> {{attacker, target, outcome, damage, point, push, returned, attack, from, wrongGuard, hitStop, height}}
    vm.registerFunction("combat", "step", [this](lua_State* L) {
        const float dt = static_cast<float>(luaL_checknumber(L, 1));
        if (!(dt >= 0.0f && dt < 1.0f)) return luaL_error(L, "combat.step: dt must be 0 to 1 s");
        for (auto& [id, f] : m_fighters) {
            Combatant& c = m_world.get(id);
            f.combo->update(c, dt);
            f.started = f.combo->started() != nullptr;
            if (f.started) f.start = *f.combo->started();
            if (f.formOn) {
                // A cut starts from wherever the blade is; hit, rolling or guarding, it goes back to the guard.
                using S = Combatant::State;
                if (f.started) f.form.start(f.left ? mirrored(f.start.from) : f.start.from, f.start.attack.windup, f.start.attack.active, f.start.attack.recovery);
                else if (f.form.cutting() && (c.state() == S::Stunned || c.state() == S::Dodging || c.state() == S::Knockdown || c.blocking()))
                    f.form.toGuard(0.2f);
                if (!c.held()) f.form.update(dt); // hit stop holds the blade where it is
            }
            if (f.styleOn) {
                // The same for a style: the attack starts from wherever the blade is, turned to the fighter's aim;
                // its step carries the body (combat.formAdvance). A left-handed fighter's style is mirrored whole.
                using S = Combatant::State;
                if (f.started)
                    f.style.start(f.left ? mirrored(f.start.from) : f.start.from, f.start.attack.windup, f.start.attack.active, f.start.attack.recovery,
                                  f.left ? -f.aimYaw : f.aimYaw, f.aimPitch);
                else if (f.style.cutting() && (c.state() == S::Stunned || c.state() == S::Dodging || c.state() == S::Knockdown || c.blocking()))
                    f.style.toGuard(0.2f);
                if (!c.held()) {
                    const WeaponFormData& d = f.style.data();
                    // (The legs are measured in the model's units: times the instance's scale they are metres.)
                    ModelModule* mm = m_models ? m_models() : nullptr;
                    const float scale = mm && f.body ? glm::length(glm::vec3(mm->transform(f.body)[0])) : 1.0f;
                    const float depth = d.stance.depth * 0.5f * (f.styleRig.legLength[0] + f.styleRig.legLength[1]) * scale; // m
                    // Walking in the guard: how the game moved and turned the body since the last step, in the body's
                    // own frame, less what the style's own steps asked for (combat.formAdvance: that is the step's).
                    glm::vec3 ahead = c.facing() * glm::vec3(1, 0, 1);
                    ahead = glm::length(ahead) > 1e-4f ? glm::normalize(ahead) : glm::vec3(0, 0, 1);
                    if (f.walkHave && dt > 1e-5f && depth > 1e-4f) {
                        const glm::vec3 right = glm::cross(ahead, glm::vec3(0, 1, 0));
                        const glm::vec3 went = (c.feet() - f.walkFeet) * glm::vec3(1, 0, 1);
                        float wentAhead = glm::dot(went, ahead);
                        const float wentRight = glm::dot(went, right);
                        if (f.walkOwed > 0.0f && wentAhead > 0.0f) {
                            const float take = std::min(f.walkOwed, wentAhead);
                            wentAhead -= take;
                            f.walkOwed -= take;
                        }
                        // (A turn to the right: the facing goes toward `right`.)
                        const float turned = std::asin(std::clamp(-glm::cross(f.walkFacing, ahead).y, -1.0f, 1.0f));
                        const float speed = std::sqrt(wentAhead * wentAhead + wentRight * wentRight) / dt;
                        if (speed < 8.0f) f.style.walk(wentAhead / dt / depth, (f.left ? -wentRight : wentRight) / dt / depth, (f.left ? -turned : turned) / dt);
                        else f.style.walk(0.0f, 0.0f, 0.0f); // set down somewhere else: not a walk
                    }
                    f.walkFeet = c.feet();
                    f.walkFacing = ahead;
                    f.walkHave = true;
                    f.walkOwed *= std::exp(-dt / 0.5f); // (a game that never takes the advance: forgotten in a second)
                    f.style.update(dt);
                    const float advanced = f.style.takeAdvance() * depth;
                    f.advance += advanced;
                    f.walkOwed += advanced;
                }
            }
            f.shot = f.combo->shot();
            placeHurtBoxes(f);
            follow(f, dt);
        }
        const std::vector<HitEvent>& events = m_world.step(dt);
        lua_createtable(L, static_cast<int>(events.size()), 0);
        for (size_t i = 0; i < events.size(); ++i) {
            const HitEvent& e = events[i];
            lua_createtable(L, 0, 24);
            setField(L, "attacker", static_cast<float>(e.attacker));
            setField(L, "target", static_cast<float>(e.target));
            setField(L, "outcome", toString(e.outcome));
            setField(L, "damage", e.damage);
            setVec(L, "point", e.point);
            setVec(L, "push", e.push);
            setVec(L, "returned", e.returned);
            setField(L, "attack", e.attack.c_str());
            setField(L, "from", toString(e.from));
            setBool(L, "wrongGuard", e.wrongGuard);
            setField(L, "hitStop", e.hitStop);
            setField(L, "height", e.heightFraction);
            setBool(L, "armored", e.armored);
            setField(L, "zone", e.part >= 0 ? toString(e.zone) : ""); // task 175b: where it landed (combat.body); "" on the upright capsule
            setBool(L, "onSkin", e.onSkin); // G1013: it met the body's own skin (combat.body {skin = true})
            setField(L, "piece", static_cast<float>(e.piece));
            setVec(L, "rest", e.rest);
            // Task 186, wounds: the part's name, how the weapon met it, and what it did beyond the damage.
            {
                auto tf = m_fighters.find(e.target);
                const HitboxSet* parts = tf != m_fighters.end() ? tf->second.hitboxes.get() : nullptr;
                const bool named = parts && e.part >= 0 && static_cast<size_t>(e.part) < parts->capsules.size();
                setField(L, "part", named ? parts->capsules[static_cast<size_t>(e.part)].name.c_str() : "");
            }
            setField(L, "cut", toString(e.cut));
            // Task 177: blade resistance, bleeding, and the cut drawn on the body.
            setField(L, "energy", e.energy);
            setField(L, "absorbed", e.absorbed);
            setBool(L, "cutThrough", e.cutThrough);
            setBool(L, "stuck", e.stuck);
            setVec(L, "bladeBack", e.bladeBack);
            setBool(L, "bled", e.bled);
            if (e.severed) {
                auto tf = m_fighters.find(e.target);
                ModelModule* modelsHere = m_models ? m_models() : nullptr;
                if (tf != m_fighters.end() && tf->second.drawCuts && tf->second.hurtBody && tf->second.hitboxes && modelsHere && e.part >= 0 &&
                    static_cast<size_t>(e.part) < tf->second.hitboxes->capsules.size()) {
                    const int bone = tf->second.hitboxes->capsules[static_cast<size_t>(e.part)].bone;
                    std::vector<int> cut = modelsHere->boneCut(tf->second.hurtBody);
                    if (bone >= 0 && std::find(cut.begin(), cut.end(), bone) == cut.end()) {
                        cut.push_back(bone);
                        modelsHere->setBoneCut(tf->second.hurtBody, std::move(cut));
                    }
                    // The cut bone's name: a game spawns the loose piece as a copy of the body with models.keepBones.
                    const ModelData* rig = modelsHere->model(modelsHere->instanceModel(tf->second.hurtBody));
                    const bool named = rig && bone >= 0 && static_cast<size_t>(bone) < rig->bones.size();
                    setField(L, "cutBone", named ? rig->bones[static_cast<size_t>(bone)].name.c_str() : "");
                }
            }
            setBool(L, "vital", e.vital);
            setBool(L, "severed", e.severed);
            setField(L, "limb", toString(e.limb));
            setBool(L, "dropsWeapon", e.dropsWeapon);
            setBool(L, "pain", e.pain);
            setBool(L, "crawls", e.crawls);
            // Task 196: what of the weapon landed ("edge", "face", "point"; "flat" / "side" = the wrong way, softer)
            // and its share of the damage for that.
            {
                auto af = m_fighters.find(e.attacker);
                setField(L, "surface", af != m_fighters.end() && af->second.item ? af->second.surface.c_str() : "");
                setField(L, "strikeScale", e.strikeScale);
            }
            lua_rawseti(L, -2, static_cast<lua_Integer>(i) + 1);
        }
        return 1;
    });
}

} // namespace khy
