#include "khy/Prefab.h"
#include "khy/Isolation.h"

#include <glm/gtc/matrix_transform.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <cmath>
#include <fstream>
#include <sstream>
#include <system_error>

namespace khy::prefab {

namespace {
constexpr const char* kKindNames[] = { "light", "effect", "sound", "model", "socket", "origin", "prefab" };
static_assert(std::size(kKindNames) == size_t(PartKind::Count));
constexpr const char* kSuffix = ".prefab.json";

glm::vec3 vec3Of(const nlohmann::json& j, const char* key, glm::vec3 fallback) {
    const auto it = j.find(key);
    if (it == j.end() || !it->is_array() || it->size() != 3) return fallback;
    for (const auto& v : *it)
        if (!v.is_number()) return fallback;
    return { (*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>() };
}
// Short numbers in the file: 0.6 rather than 0.6000000238418579. Rounded as a double, since a float 0.4 written as a
// double is 0.4000000059604645 (a saved body's friction, 2026-11-25).
double tidy(float v) { return std::round(double(v) * 10000.0) / 10000.0; }
struct TidyVec {
    double x, y, z;
};
TidyVec tidy(const glm::vec3& v) { return { tidy(v.x), tidy(v.y), tidy(v.z) }; }
nlohmann::json arrayOf(const TidyVec& v) { return nlohmann::json::array({ v.x, v.y, v.z }); }
} // namespace

const char* kindName(PartKind kind) { return kind < PartKind::Count ? kKindNames[size_t(kind)] : "?"; }

bool soundIsFile(const std::string& asset) {
    std::string ext = std::filesystem::path(asset).extension().string();
    for (char& c : ext) c = char(std::tolower(static_cast<unsigned char>(c)));
    return asset.find('/') != std::string::npos || ext == ".wav" || ext == ".ogg" || ext == ".opus" || ext == ".mp3" || ext == ".flac";
}

bool kindFromName(const std::string& name, PartKind& out) {
    for (size_t i = 0; i < std::size(kKindNames); ++i)
        if (name == kKindNames[i]) {
            out = PartKind(i);
            return true;
        }
    return false;
}

glm::mat4 Part::local() const {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), position);
    m = glm::rotate(m, glm::radians(rotationDegrees.y), glm::vec3(0.0f, 1.0f, 0.0f));
    m = glm::rotate(m, glm::radians(rotationDegrees.x), glm::vec3(1.0f, 0.0f, 0.0f));
    m = glm::rotate(m, glm::radians(rotationDegrees.z), glm::vec3(0.0f, 0.0f, 1.0f));
    if (kind == PartKind::Model && scale != 1.0f) m = glm::scale(m, glm::vec3(scale));
    return m;
}

glm::vec3 lightTravels(const glm::mat4& partWorld) {
    const glm::vec3 down = -glm::vec3(partWorld[1]);
    const float len = glm::length(down);
    return len > 1e-6f ? down / len : glm::vec3(0.0f, -1.0f, 0.0f);
}

glm::vec3 rotationForTravels(const glm::vec3& travels) {
    // local() turns by yaw, then pitch (Ry * Rx): -y goes to (-sin p sin y, -cos p, -sin p cos y).
    const float len = glm::length(travels);
    const glm::vec3 t = len > 1e-6f ? travels / len : glm::vec3(0.0f, -1.0f, 0.0f);
    const float pitch = std::acos(std::clamp(-t.y, -1.0f, 1.0f));
    const float yaw = (std::abs(t.x) + std::abs(t.z) > 1e-6f) ? std::atan2(-t.x, -t.z) : 0.0f;
    return glm::vec3(glm::degrees(pitch), glm::degrees(yaw), 0.0f);
}

int Prefab::find(const std::string& partName) const {
    for (size_t i = 0; i < parts.size(); ++i)
        if (parts[i].name == partName) return int(i);
    return -1;
}

std::string Prefab::uniqueName(const std::string& base) const {
    if (find(base) < 0) return base;
    for (int n = 2;; ++n)
        if (const std::string s = base + std::to_string(n); find(s) < 0) return s;
}

namespace {
constexpr const char* kMotionNames[] = { "none", "static", "dynamic", "kinematic" };
constexpr const char* kColliderNames[] = { "box", "sphere", "capsule", "mesh", "fitted" };
constexpr const char* kRoleNames[] = { "prop", "weapon", "tool", "interactable", "pickup" };
static_assert(std::size(kMotionNames) == size_t(Motion::Count) && std::size(kColliderNames) == size_t(ColliderShape::Count) &&
              std::size(kRoleNames) == size_t(Role::Count));
template <typename E, size_t N>
bool byName(const char* const (&names)[N], const std::string& text, E& out) {
    for (size_t i = 0; i < N; ++i)
        if (text == names[i]) {
            out = E(i);
            return true;
        }
    return false;
}
std::vector<std::string> stringsOf(const nlohmann::json& j, const char* key) {
    std::vector<std::string> out;
    if (const auto it = j.find(key); it != j.end() && it->is_array())
        for (const auto& v : *it)
            if (v.is_string()) out.push_back(v.get<std::string>());
    return out;
}
} // namespace

const char* motionName(Motion m) { return m < Motion::Count ? kMotionNames[size_t(m)] : "?"; }
bool motionFromName(const std::string& n, Motion& out) { return byName(kMotionNames, n, out); }
const char* colliderName(ColliderShape c) { return c < ColliderShape::Count ? kColliderNames[size_t(c)] : "?"; }
bool colliderFromName(const std::string& n, ColliderShape& out) { return byName(kColliderNames, n, out); }
const char* roleName(Role r) { return r < Role::Count ? kRoleNames[size_t(r)] : "?"; }
bool roleFromName(const std::string& n, Role& out) { return byName(kRoleNames, n, out); }

bool fromJson(const std::string& text, Prefab& out, std::string* error) {
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return false;
    };
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return fail("not a JSON object");
    Prefab p;
    p.name = out.name;
    p.model = j.value("model", std::string());
    if (p.model.empty()) return fail("no \"model\" (what models.load takes)");
    p.about = j.value("about", std::string());
    p.id = j.value("id", std::string());
    if (const auto sj = j.find("shape"); sj != j.end() && sj->is_object()) {
        p.shape.kind = sj->value("kind", std::string());
        p.shape.size = vec3Of(*sj, "size", p.shape.size);
        p.shape.segments = sj->value("segments", p.shape.segments);
        if (sj->contains("colour")) {
            p.shape.hasColour = true;
            p.shape.colour = glm::clamp(vec3Of(*sj, "colour", p.shape.colour), glm::vec3(0.0f), glm::vec3(1.0f));
        }
    }
    if (const std::string role = j.value("role", std::string()); !role.empty() && !roleFromName(role, p.role))
        return fail("unknown \"role\" \"" + role + "\" (prop, weapon, tool, interactable, pickup)");
    if (const auto bj = j.find("body"); bj != j.end() && bj->is_object()) {
        const std::string motion = bj->value("motion", std::string("static"));
        if (!motionFromName(motion, p.body.motion)) return fail("\"body\": unknown \"motion\" \"" + motion + "\" (none, static, dynamic, kinematic)");
        p.body.mass = bj->value("mass", p.body.mass);
        p.body.friction = bj->value("friction", p.body.friction);
        p.body.bounce = bj->value("bounce", p.body.bounce);
    }
    if (const auto cj = j.find("collider"); cj != j.end() && cj->is_object()) {
        p.collider.on = true;
        const std::string shape = cj->value("shape", std::string("box"));
        if (!colliderFromName(shape, p.collider.shape)) return fail("\"collider\": unknown \"shape\" \"" + shape + "\" (box, sphere, capsule, mesh, fitted)");
        p.collider.autoFit = cj->value("autoFit", p.collider.autoFit);
        p.collider.center = vec3Of(*cj, "center", p.collider.center);
        p.collider.halfSize = vec3Of(*cj, "halfSize", p.collider.halfSize);
        p.collider.radius = cj->value("radius", p.collider.radius);
        p.collider.halfHeight = cj->value("halfHeight", p.collider.halfHeight);
        if (const auto pj = cj->find("parts"); pj != cj->end() && pj->is_array()) {
            for (const auto& e : *pj) {
                if (!e.is_object() || p.collider.parts.size() >= 32) continue;
                shapefit::Frustum f;
                if (const auto pts = e.find("points"); pts != e.end() && pts->is_array()) { // an exact hull part (a prism, a wedge)
                    std::vector<glm::vec3> points;
                    for (const auto& q : *pts)
                        if (q.is_array() && q.size() == 3) points.emplace_back(q[0].get<float>(), q[1].get<float>(), q[2].get<float>());
                    f = shapefit::hullPart(points);
                    if (!f.points.empty()) p.collider.parts.push_back(std::move(f));
                    continue;
                }
                f.centre = vec3Of(e, "center", f.centre);
                f.half = glm::max(vec3Of(e, "half", f.half), glm::vec3(0.005f));
                f.roundness = glm::clamp(e.value("round", 0.0f), 0.0f, 1.0f);
                f.taper = glm::clamp(e.value("taper", 0.0f), -0.9f, 0.9f);
                f.dilation = std::max(0.0f, e.value("dilation", 0.0f));
                if (const auto q = e.find("rot"); q != e.end() && q->is_array() && q->size() == 4) {
                    const glm::quat r((*q)[3].get<float>(), (*q)[0].get<float>(), (*q)[1].get<float>(), (*q)[2].get<float>());
                    if (glm::length(r) > 0.5f) f.rotation = glm::normalize(r);
                }
                p.collider.parts.push_back(f);
            }
        }
    }
    // Made by an older + Add, which gave every shape a Box (lessons gap G50): still the untouched default (it follows its model
    // and says it was made with + Add) means the collider that fits the shape. A box someone set by hand keeps it: they
    // turn Fit to the model off, change the sizes or the "about" line.
    if (p.collider.on && p.collider.shape == ColliderShape::Box && p.collider.autoFit && p.about.rfind("A ", 0) == 0 &&
        p.about.find(" made with + Add") != std::string::npos) {
        if (p.shape.kind == "sphere") p.collider.shape = ColliderShape::Sphere;
        else if (p.shape.kind == "capsule") p.collider.shape = ColliderShape::Capsule;
    }
    p.layers = stringsOf(j, "layers");
    p.collidesWith = stringsOf(j, "collidesWith");
    if (const auto tj = j.find("trigger"); tj != j.end() && tj->is_object()) {
        p.trigger.on = true;
        p.trigger.center = vec3Of(*tj, "center", p.trigger.center);
        p.trigger.halfSize = vec3Of(*tj, "halfSize", p.trigger.halfSize);
        p.trigger.onlyPlayer = tj->value("onlyPlayer", false);
    }
    if (const auto kj = j.find("breakable"); kj != j.end() && kj->is_object()) {
        p.breakable.on = true;
        p.breakable.hits = std::max(1, kj->value("hits", p.breakable.hits));
    }
    if (const auto pj = j.find("player"); pj != j.end() && pj->is_object()) {
        p.player.on = true;
        p.player.speed = std::max(0.0f, pj->value("speed", p.player.speed));
        p.player.jump = std::max(0.0f, pj->value("jump", p.player.jump));
        p.player.winAt = std::max(0, pj->value("winAt", p.player.winAt));
        p.player.animate = pj->value("animate", p.player.animate);
    }
    if (const auto cj = j.find("chase"); cj != j.end() && cj->is_object()) {
        p.chase.on = true;
        p.chase.target = cj->value("target", std::string());
        p.chase.speed = std::max(0.0f, cj->value("speed", p.chase.speed));
        p.chase.stopDistance = std::max(0.0f, cj->value("stopDistance", p.chase.stopDistance));
        p.chase.stayOnGround = cj->value("stayOnGround", p.chase.stayOnGround);
    }
    if (const auto fj = j.find("followCamera"); fj != j.end() && fj->is_object()) {
        p.followCamera.on = true;
        p.followCamera.distance = std::max(0.5f, fj->value("distance", p.followCamera.distance));
        p.followCamera.height = fj->value("height", p.followCamera.height);
    }
    if (const auto sj = j.find("spin"); sj != j.end() && sj->is_object()) {
        p.spin.on = true;
        p.spin.speed = std::clamp(sj->value("speed", p.spin.speed), -3600.0f, 3600.0f);
    }
    if (const auto mj = j.find("mover"); mj != j.end() && mj->is_object()) {
        p.mover.on = true;
        p.mover.a = vec3Of(*mj, "a", p.mover.a);
        p.mover.b = vec3Of(*mj, "b", p.mover.b);
        p.mover.speed = std::clamp(mj->value("speed", p.mover.speed), 0.01f, 1000.0f);
        p.mover.wait = std::clamp(mj->value("wait", p.mover.wait), 0.0f, 3600.0f);
    }
    if (const auto uj = j.find("pickup"); uj != j.end() && uj->is_object()) p.pickup.points = uj->value("points", p.pickup.points);
    p.script = j.value("script", std::string());
    if (const auto parts = j.find("parts"); parts != j.end()) {
        if (!parts->is_array()) return fail("\"parts\" is not a list");
        for (const auto& pj : *parts) {
            if (!pj.is_object()) return fail("a part is not an object");
            Part part;
            part.name = pj.value("name", std::string());
            const std::string kind = pj.value("kind", std::string());
            if (!kindFromName(kind, part.kind)) return fail("part \"" + part.name + "\": unknown kind \"" + kind + "\" (light, effect, sound, model, socket, origin, prefab)");
            if (part.name.empty()) part.name = p.uniqueName(kind);
            if (p.find(part.name) >= 0) return fail("two parts are called \"" + part.name + "\"");
            part.position = vec3Of(pj, "pos", part.position);
            part.rotationDegrees = vec3Of(pj, "rot", part.rotationDegrees);
            part.color = vec3Of(pj, "color", part.color);
            part.intensity = pj.value("intensity", part.intensity);
            part.range = pj.value("range", part.range);
            part.shadows = pj.value("shadows", part.shadows);
            part.inverseSquare = pj.value("inverseSquare", part.inverseSquare);
            part.spotInner = pj.value("spotInner", part.spotInner); // G837
            part.spotOuter = pj.value("spotOuter", part.spotOuter);
            part.asset = pj.value("asset", std::string());
            part.scale = pj.value("scale", part.scale);
            part.volume = pj.value("volume", part.volume);
            if ((part.kind == PartKind::Effect || part.kind == PartKind::Sound || part.kind == PartKind::Model || part.kind == PartKind::Prefab) &&
                part.asset.empty())
                return fail("part \"" + part.name + "\" (" + kind + ") has no \"asset\"");
            p.parts.push_back(std::move(part));
        }
    }
    if (const auto w = j.find("wires"); w != j.end()) {
        nlohmann::json holder;
        holder["wires"] = *w;
        WireSet set;
        if (std::string why; !set.fromJson(holder.dump(), &why)) return fail("\"wires\": " + why);
        p.wires = std::move(set.wires);
    }
    out = std::move(p);
    return true;
}

std::string toJson(const Prefab& prefab) {
    nlohmann::ordered_json j;
    // Read top to bottom: what it is, what it looks like, how physics sees it, what it does.
    if (!prefab.id.empty()) j["id"] = prefab.id;
    if (!prefab.about.empty()) j["about"] = prefab.about;
    j["role"] = roleName(prefab.role);
    j["model"] = prefab.model;
    if (!prefab.shape.empty()) {
        nlohmann::ordered_json sj;
        sj["kind"] = prefab.shape.kind;
        sj["size"] = arrayOf(tidy(prefab.shape.size));
        if (prefab.shape.segments != ShapeInfo{}.segments) sj["segments"] = prefab.shape.segments;
        if (prefab.shape.hasColour) sj["colour"] = arrayOf(tidy(prefab.shape.colour));
        sj["madeBy"] = "engine/src/ShapeMesh.cpp"; // for people: the C++ that makes the mesh (read only)
        j["shape"] = std::move(sj);
    }
    if (prefab.body.motion != Motion::None) {
        nlohmann::ordered_json bj;
        bj["motion"] = motionName(prefab.body.motion);
        if (prefab.body.motion == Motion::Dynamic) bj["mass"] = tidy(prefab.body.mass);
        bj["friction"] = tidy(prefab.body.friction);
        bj["bounce"] = tidy(prefab.body.bounce);
        j["body"] = std::move(bj);
    }
    if (prefab.collider.on) {
        const ColliderInfo& c = prefab.collider;
        nlohmann::ordered_json cj;
        cj["shape"] = colliderName(c.shape);
        cj["autoFit"] = c.autoFit;
        cj["center"] = arrayOf(tidy(c.center));
        if (c.shape == ColliderShape::Box) cj["halfSize"] = arrayOf(tidy(c.halfSize));
        if (c.shape == ColliderShape::Sphere || c.shape == ColliderShape::Capsule) cj["radius"] = tidy(c.radius);
        if (c.shape == ColliderShape::Capsule) cj["halfHeight"] = tidy(c.halfHeight);
        if (c.shape == ColliderShape::Fitted) {
            nlohmann::ordered_json parts = nlohmann::json::array();
            for (const shapefit::Frustum& f : c.parts) {
                nlohmann::ordered_json e;
                if (!f.points.empty()) { // an exact hull part: its corners say it all
                    nlohmann::ordered_json pts = nlohmann::json::array();
                    for (const glm::vec3& q : f.points) {
                        nlohmann::ordered_json corner = arrayOf(tidy(q));
                        pts.push_back(std::move(corner));
                    }
                    e["points"] = std::move(pts);
                    parts.push_back(std::move(e));
                    continue;
                }
                e["center"] = arrayOf(tidy(f.centre));
                e["half"] = arrayOf(tidy(f.half));
                e["rot"] = nlohmann::json::array({ tidy(f.rotation.x), tidy(f.rotation.y), tidy(f.rotation.z), tidy(f.rotation.w) });
                if (f.roundness != 0.0f) e["round"] = tidy(f.roundness);
                if (f.taper != 0.0f) e["taper"] = tidy(f.taper);
                if (f.dilation != 0.0f) e["dilation"] = tidy(f.dilation);
                parts.push_back(std::move(e));
            }
            cj["parts"] = std::move(parts);
        }
        j["collider"] = std::move(cj);
    }
    if (!prefab.layers.empty()) j["layers"] = prefab.layers;
    if (!prefab.collidesWith.empty()) j["collidesWith"] = prefab.collidesWith;
    if (prefab.trigger.on) {
        j["trigger"] = { { "center", arrayOf(tidy(prefab.trigger.center)) }, { "halfSize", arrayOf(tidy(prefab.trigger.halfSize)) } };
        if (prefab.trigger.onlyPlayer) j["trigger"]["onlyPlayer"] = true;
    }
    if (prefab.breakable.on) j["breakable"] = { { "hits", prefab.breakable.hits } };
    if (prefab.player.on) {
        j["player"] = { { "speed", tidy(prefab.player.speed) }, { "jump", tidy(prefab.player.jump) } };
        if (prefab.player.winAt > 0) j["player"]["winAt"] = prefab.player.winAt;
        if (!prefab.player.animate) j["player"]["animate"] = false;
    }
    if (prefab.role == Role::Pickup) j["pickup"] = { { "points", prefab.pickup.points } };
    if (prefab.chase.on) {
        j["chase"] = { { "speed", tidy(prefab.chase.speed) }, { "stopDistance", tidy(prefab.chase.stopDistance) }, { "stayOnGround", prefab.chase.stayOnGround } };
        if (!prefab.chase.target.empty()) j["chase"]["target"] = prefab.chase.target;
    }
    if (prefab.followCamera.on)
        j["followCamera"] = { { "distance", tidy(prefab.followCamera.distance) }, { "height", tidy(prefab.followCamera.height) } };
    if (prefab.spin.on) j["spin"] = { { "speed", tidy(prefab.spin.speed) } };
    if (prefab.mover.on) {
        j["mover"] = { { "a", arrayOf(tidy(prefab.mover.a)) }, { "b", arrayOf(tidy(prefab.mover.b)) }, { "speed", tidy(prefab.mover.speed) },
                       { "wait", tidy(prefab.mover.wait) } };
    }
    if (!prefab.script.empty()) j["script"] = prefab.script;
    nlohmann::ordered_json parts = nlohmann::ordered_json::array();
    const Part defaults;
    for (const Part& part : prefab.parts) {
        nlohmann::ordered_json pj;
        pj["name"] = part.name;
        pj["kind"] = kindName(part.kind);
        pj["pos"] = arrayOf(tidy(part.position));
        if (part.rotationDegrees != glm::vec3(0.0f)) pj["rot"] = arrayOf(tidy(part.rotationDegrees));
        switch (part.kind) {
        case PartKind::Light:
            pj["color"] = arrayOf(tidy(part.color));
            pj["intensity"] = tidy(part.intensity);
            pj["range"] = tidy(part.range);
            if (part.shadows) pj["shadows"] = true;
            if (part.inverseSquare) pj["inverseSquare"] = true;
            if (part.spotOuter > 0.0f) { // G837: only a spot says so
                pj["spotInner"] = tidy(part.spotInner);
                pj["spotOuter"] = tidy(part.spotOuter);
            }
            break;
        case PartKind::Effect:
        case PartKind::Model:
        case PartKind::Prefab:
            pj["asset"] = part.asset;
            if (part.scale != defaults.scale) pj["scale"] = tidy(part.scale);
            break;
        case PartKind::Sound:
            pj["asset"] = part.asset;
            if (part.volume != defaults.volume) pj["volume"] = tidy(part.volume);
            break;
        default: break;
        }
        parts.push_back(std::move(pj));
    }
    j["parts"] = std::move(parts);
    if (!prefab.wires.empty()) {
        WireSet set;
        set.wires = prefab.wires;
        j["wires"] = nlohmann::ordered_json::parse(set.toJson())["wires"];
    }
    return j.dump(2) + "\n";
}

void Library::setFolder(const std::filesystem::path& folder) {
    if (folder == m_folder) return;
    m_folder = folder;
    m_prefabs.clear();
    m_times.clear();
    m_problems.clear();
}

bool Library::refresh() {
    bool changed = false;
    std::error_code ec;
    std::map<std::string, std::filesystem::file_time_type> seen;
    if (!m_folder.empty() && std::filesystem::is_directory(m_folder, ec))
        for (const auto& entry : std::filesystem::directory_iterator(m_folder, ec)) {
            const std::string file = entry.path().filename().string();
            if (file.size() <= std::char_traits<char>::length(kSuffix) || file.compare(file.size() - std::char_traits<char>::length(kSuffix), std::string::npos, kSuffix) != 0)
                continue;
            const std::string name = file.substr(0, file.size() - std::char_traits<char>::length(kSuffix));
            const auto time = entry.last_write_time(ec);
            seen[name] = time;
            if (auto t = m_times.find(name); t != m_times.end() && t->second == time) continue;
            isolation::ifstream in(entry.path(), std::ios::binary);
            std::stringstream ss;
            ss << in.rdbuf();
            Prefab p;
            p.name = name;
            std::string why;
            if (fromJson(ss.str(), p, &why)) {
                m_prefabs[name] = std::move(p);
                m_problems.erase(file);
            } else {
                m_problems[file] = why;
            }
            changed = true;
        }
    for (auto it = m_times.begin(); it != m_times.end();)
        if (!seen.count(it->first)) {
            m_prefabs.erase(it->first);
            it = m_times.erase(it);
            changed = true;
        } else {
            ++it;
        }
    for (const auto& [name, time] : seen) m_times[name] = time;
    return changed;
}

const Prefab* Library::get(const std::string& name) const {
    const auto it = m_prefabs.find(name);
    return it == m_prefabs.end() ? nullptr : &it->second;
}

std::vector<std::string> Library::names() const {
    std::vector<std::string> out;
    out.reserve(m_prefabs.size());
    for (const auto& [name, p] : m_prefabs) out.push_back(name);
    return out;
}

bool Library::save(const Prefab& prefab, std::string* error) {
    std::error_code ec;
    khy::isolation::makeFolders(m_folder, ec);
    const std::filesystem::path file = fileOf(prefab.name);
    {
        khy::isolation::ofstream out(file, std::ios::binary | std::ios::trunc);
        out << toJson(prefab);
        if (!out) {
            if (error) *error = "could not write " + file.string();
            return false;
        }
    }
    m_prefabs[prefab.name] = prefab;
    m_times[prefab.name] = std::filesystem::last_write_time(file, ec);
    return true;
}

glm::vec3 moverOffset(const MoverInfo& mover, float t) {
    const float wait = std::max(0.0f, mover.wait);
    const float travel = glm::length(mover.b - mover.a) / std::max(0.01f, mover.speed);
    const float cycle = 2.0f * (wait + travel);
    if (travel <= 0.0f || cycle <= 0.0f) return mover.a;
    float s = std::fmod(std::max(0.0f, t), cycle);
    if (s < wait) return mover.a; // waits at A
    s -= wait;
    if (s < travel) return glm::mix(mover.a, mover.b, s / travel); // A to B
    s -= travel;
    if (s < wait) return mover.b; // waits at B
    s -= wait;
    return glm::mix(mover.b, mover.a, std::min(1.0f, s / travel)); // back to A
}

glm::vec3 chaseStep(const glm::vec3& from, const glm::vec3& to, const ChaseInfo& chase, float dt, float* turn) {
    glm::vec3 d = to - from;
    if (chase.stayOnGround) d.y = 0.0f;
    const float dist = glm::length(d);
    if (dist < 1e-4f || dist <= chase.stopDistance) return from; // already there: it stands
    if (turn) *turn = std::atan2(-d.x, -d.z);
    const float step = std::min(chase.speed * std::max(dt, 0.0f), dist - chase.stopDistance);
    return from + d / dist * step;
}

Prefab withPlayerControl(Prefab p, bool sceneHasFollowCamera, bool* addedCamera) {
    p.player.on = true;
    // A player is pushed and jumps: a dynamic rigid body with a shape, unless it has its own way of moving.
    if (p.body.motion == Motion::None) p.body.motion = Motion::Dynamic;
    p.collider.on = true;
    const bool add = !sceneHasFollowCamera && !p.followCamera.on;
    if (add) p.followCamera.on = true;
    if (addedCamera) *addedCamera = add;
    return p;
}

} // namespace khy::prefab
