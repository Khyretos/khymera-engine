// Credit: see khy/BreakableBake.h.

// BreakableBake: the baked wreck file (khy/BreakableBake.h, G331).
#include "khy/BreakableBake.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstring>
#include <map>
#include <type_traits>

namespace khy {

namespace {

using json = nlohmann::ordered_json;

const char* kB64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

// A list of plain numbers (float, uint32_t, uint16_t, uint8_t, or structs of them) as base64 bytes, little-endian
// as every machine the engine runs on lays them out.
template <typename T>
std::string pack(const std::vector<T>& v) {
    static_assert(std::is_trivially_copyable_v<T>);
    return bakeBase64(v.data(), v.size() * sizeof(T));
}
template <typename T>
bool unpack(const json& j, const char* key, std::vector<T>& out) {
    static_assert(std::is_trivially_copyable_v<T>);
    out.clear();
    if (!j.contains(key)) return true;
    if (!j[key].is_string()) return false;
    std::vector<uint8_t> bytes;
    if (!bakeUnbase64(j[key].get<std::string>(), bytes) || bytes.size() % sizeof(T) != 0) return false;
    out.resize(bytes.size() / sizeof(T));
    if (!bytes.empty()) std::memcpy(out.data(), bytes.data(), bytes.size());
    return true;
}

json vec(const glm::vec3& v) { return json::array({ v.x, v.y, v.z }); }
json vec(const glm::quat& q) { return json::array({ q.w, q.x, q.y, q.z }); }
glm::vec3 vec3Of(const json& j, const char* key, const glm::vec3& fallback = glm::vec3(0.0f)) {
    if (!j.contains(key) || !j[key].is_array() || j[key].size() != 3) return fallback;
    return { j[key][0].get<float>(), j[key][1].get<float>(), j[key][2].get<float>() };
}
glm::quat quatOf(const json& j, const char* key) {
    if (!j.contains(key) || !j[key].is_array() || j[key].size() != 4) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    return glm::quat(j[key][0].get<float>(), j[key][1].get<float>(), j[key][2].get<float>(), j[key][3].get<float>());
}

json limitsJson(const StressLimits& l) { return json::array({ l.compression, l.tension, l.shear }); }
StressLimits limitsOf(const json& j, const char* key, const StressLimits& fallback) {
    if (!j.contains(key) || !j[key].is_array() || j[key].size() != 3) return fallback;
    StressLimits l;
    l.compression = j[key][0].get<float>();
    l.tension = j[key][1].get<float>();
    l.shear = j[key][2].get<float>();
    return l;
}

// Every field of the options by name: a field added later reads as its default from an older file.
#define KHY_BAKE_OPTION_FIELDS(X)                                                                                                       \
    X(density) X(friction) X(restitution) X(material) X(strength) X(radius) X(minImpulse) X(armAfterSeconds) X(kick) X(breakThrough) \
    X(singlesAreDebris) X(solidAfter) X(solidMinSize) X(minPieceMass) X(solidSpeed) X(gravity) X(structural) X(anchorBottom)        \
    X(mixedGrip) X(stressIterations) X(maxStressBreaks) X(strengthScale) X(bendSection) X(bendGive) X(landingCrush) X(crushSpeed)  \
    X(crushPieces) X(crushKeep) X(crushSpread) X(settleAfter) X(settleSpeed) X(settleFlying) X(settleCalm) X(settleCalmSpeed)      \
    X(settleDamping) X(settleMax)
#define KHY_BAKE_FRACTURE_FIELDS(X)                                                                                                  \
    X(enabled) X(contacts) X(landing) X(blasts) X(strikes) X(young) X(poisson) X(tensile) X(crushEnergy) X(smallest) X(growth)      \
    X(reachScale) X(maxReach) X(extent) X(contactRadius) X(hitterYoung) X(maxCells) X(chunksPerHit) X(piecesPerHit) X(perStep)     \
    X(maxChunks) X(smallestPiece) X(splinterStretch) X(stressStretch) X(cutStrength) X(dust) X(craterDamage)

json optionsJson(const RigidBreakables::Options& o) {
    json j;
#define KHY_PUT(f) j[#f] = o.f;
    KHY_BAKE_OPTION_FIELDS(KHY_PUT)
    j["limits"] = limitsJson(o.limits);
    json fr;
#define KHY_PUT_FR(f) fr[#f] = o.fracture.f;
    KHY_BAKE_FRACTURE_FIELDS(KHY_PUT_FR)
    fr["pattern"] = int(o.fracture.pattern);
    j["fracture"] = std::move(fr);
#undef KHY_PUT
#undef KHY_PUT_FR
    return j;
}

void optionsOf(const json& j, RigidBreakables::Options& o) {
#define KHY_GET(f) \
    if (j.contains(#f)) o.f = j[#f].get<std::decay_t<decltype(o.f)>>();
    KHY_BAKE_OPTION_FIELDS(KHY_GET)
    o.limits = limitsOf(j, "limits", o.limits);
    if (j.contains("fracture") && j["fracture"].is_object()) {
        const json& fr = j["fracture"];
#define KHY_GET_FR(f) \
    if (fr.contains(#f)) o.fracture.f = fr[#f].get<std::decay_t<decltype(o.fracture.f)>>();
        KHY_BAKE_FRACTURE_FIELDS(KHY_GET_FR)
        if (fr.contains("pattern")) o.fracture.pattern = ImpactPatternKind(std::clamp(fr["pattern"].get<int>(), 0, 2));
    }
#undef KHY_GET
#undef KHY_GET_FR
}

json fractureJson(const RigidFracture& f) {
    json j;
    json mats = json::array();
    for (const RigidFracture::Material& m : f.materials)
        mats.push_back({ { "name", m.name }, { "density", m.density }, { "strength", m.strength }, { "limits", limitsJson(m.limits) },
                         { "pattern", int(m.pattern) }, { "young", m.young }, { "poisson", m.poisson }, { "crushEnergy", m.crushEnergy },
                         { "cellSpread", m.cellSpread }, { "burst", m.burst }, { "grain", m.grain }, { "laminated", m.laminated },
                         { "bend", m.bend } });
    j["materials"] = std::move(mats);
    json chunks = json::array();
    for (const RigidFracture::Chunk& c : f.chunks) {
        json cj{ { "hull", pack(c.hull) }, { "centre", vec(c.centre) }, { "volume", c.volume } };
        if (!c.crackFaces.empty()) cj["crack"] = pack(c.crackFaces);
        if (!c.crackFaceNeighbour.empty()) cj["crackNext"] = pack(c.crackFaceNeighbour);
        if (!c.outerFaces.empty()) cj["outer"] = pack(c.outerFaces);
        if (c.material) cj["material"] = c.material;
        if (c.anchor) cj["anchor"] = true;
        if (c.parent != UINT32_MAX) cj["parent"] = c.parent;
        chunks.push_back(std::move(cj));
    }
    j["chunks"] = std::move(chunks);
    // Bonds as columns: a, b, then area, centre, health, normal (8 floats each).
    std::vector<uint32_t> ends;
    std::vector<float> values;
    ends.reserve(f.bonds.size() * 2);
    values.reserve(f.bonds.size() * 8);
    for (const RigidFracture::Bond& b : f.bonds) {
        ends.push_back(b.a);
        ends.push_back(b.b);
        values.insert(values.end(), { b.area, b.centre.x, b.centre.y, b.centre.z, b.health, b.normal.x, b.normal.y, b.normal.z });
    }
    j["bondEnds"] = pack(ends);
    j["bondValues"] = pack(values);
    if (!f.partOfChunk.empty()) j["partOfChunk"] = pack(f.partOfChunk);
    if (!f.partTouching.empty()) j["partTouching"] = pack(f.partTouching);
    j["minBondArea"] = f.minBondArea;
    if (!f.modes.empty()) {
        json modes = json::array();
        for (const std::vector<float>& m : f.modes) modes.push_back(pack(m));
        j["modes"] = std::move(modes);
    }
    return j;
}

bool fractureOf(const json& j, RigidFracture& f, std::string& why) {
    f = RigidFracture{};
    if (j.contains("materials") && j["materials"].is_array())
        for (const json& m : j["materials"]) {
            RigidFracture::Material mat;
            mat.name = m.value("name", mat.name);
            mat.density = m.value("density", mat.density);
            mat.strength = m.value("strength", mat.strength);
            mat.limits = limitsOf(m, "limits", mat.limits);
            mat.pattern = ImpactPatternKind(std::clamp(m.value("pattern", 0), 0, 2));
            mat.young = m.value("young", mat.young);
            mat.poisson = m.value("poisson", mat.poisson);
            mat.crushEnergy = m.value("crushEnergy", mat.crushEnergy);
            mat.cellSpread = m.value("cellSpread", mat.cellSpread);
            mat.burst = m.value("burst", mat.burst);
            mat.grain = m.value("grain", mat.grain);
            mat.laminated = m.value("laminated", mat.laminated);
            mat.bend = m.value("bend", mat.bend);
            f.materials.push_back(std::move(mat));
        }
    if (!j.contains("chunks") || !j["chunks"].is_array() || j["chunks"].empty()) {
        why = "a breakable has no \"chunks\"";
        return false;
    }
    for (const json& cj : j["chunks"]) {
        RigidFracture::Chunk c;
        if (!unpack(cj, "hull", c.hull) || !unpack(cj, "crack", c.crackFaces) || !unpack(cj, "crackNext", c.crackFaceNeighbour) ||
            !unpack(cj, "outer", c.outerFaces)) {
            why = "a piece's corners or faces are not base64 numbers";
            return false;
        }
        if (c.hull.size() < 4) {
            why = "a piece has fewer than four corners";
            return false;
        }
        c.centre = vec3Of(cj, "centre");
        c.volume = cj.value("volume", 0.0f);
        c.material = uint8_t(cj.value("material", 0));
        c.anchor = cj.value("anchor", false);
        c.parent = cj.value("parent", UINT32_MAX);
        if (!f.materials.empty() && c.material >= f.materials.size()) {
            why = "a piece is made of a material the breakable does not list";
            return false;
        }
        f.chunks.push_back(std::move(c));
    }
    std::vector<uint32_t> ends;
    std::vector<float> values;
    if (!unpack(j, "bondEnds", ends) || !unpack(j, "bondValues", values) || ends.size() % 2 != 0 || values.size() != ends.size() * 4) {
        why = "the bonds are not whole";
        return false;
    }
    for (size_t k = 0; k < ends.size() / 2; ++k) {
        RigidFracture::Bond b;
        b.a = ends[k * 2];
        b.b = ends[k * 2 + 1];
        const float* v = &values[k * 8];
        b.area = v[0];
        b.centre = { v[1], v[2], v[3] };
        b.health = v[4];
        b.normal = { v[5], v[6], v[7] };
        f.bonds.push_back(b);
    }
    if (!unpack(j, "partOfChunk", f.partOfChunk) || !unpack(j, "partTouching", f.partTouching)) {
        why = "the parts are not base64 numbers";
        return false;
    }
    f.minBondArea = j.value("minBondArea", 0.0f);
    if (j.contains("modes") && j["modes"].is_array())
        for (const json& m : j["modes"]) {
            std::vector<float> mode;
            json holder{ { "m", m } };
            if (!unpack(holder, "m", mode)) {
                why = "a fracture mode is not base64 numbers";
                return false;
            }
            f.modes.push_back(std::move(mode));
        }
    return true;
}

json snapshotJson(const RigidBreakables::Snapshot& s) {
    json j;
    j["placedAt"] = vec(s.placedAt);
    j["rotation"] = vec(s.rotation);
    j["strengthScale"] = s.strengthScale;
    j["roots"] = s.roots;
    j["rootBonds"] = s.rootBonds;
    j["rootOf"] = pack(s.rootOf);
    j["fractureSeed"] = s.fractureSeed;
    j["options"] = optionsJson(s.options);
    j["fracture"] = fractureJson(s.fracture);
    json bodies = json::array();
    for (const RigidBreakables::Snapshot::Body& b : s.bodies) {
        json bj = { { "chunks", pack(b.chunks) }, { "pos", vec(b.position) }, { "rot", vec(b.rotation) }, { "fixed", b.fixed } };
        if (b.asBuilt) bj["built"] = true; // G450: a part as built (older files: every single piece counted as debris)
        bodies.push_back(std::move(bj));
    }
    j["bodies"] = std::move(bodies);
    json joints = json::array();
    for (size_t i = 0; i < s.joints.size(); ++i) {
        const RigidBreakables::JointInfo& ji = s.joints[i];
        joints.push_back({ { "type", ji.type }, { "partA", ji.partA }, { "partB", ji.partB }, { "point", vec(ji.point) }, { "count", ji.count },
                           { "pull", ji.pull }, { "shear", ji.shear }, { "surface", ji.surface }, { "bonds", s.jointBonds[i] } });
    }
    j["joints"] = std::move(joints);
    return j;
}

bool snapshotOf(const json& j, RigidBreakables::Snapshot& s, std::string& why) {
    s = RigidBreakables::Snapshot{};
    if (!j.contains("fracture") || !fractureOf(j["fracture"], s.fracture, why)) {
        if (why.empty()) why = "a breakable has no \"fracture\"";
        return false;
    }
    s.placedAt = vec3Of(j, "placedAt");
    s.rotation = quatOf(j, "rotation");
    s.strengthScale = j.value("strengthScale", 1.0f);
    s.roots = j.value("roots", uint32_t(s.fracture.chunks.size()));
    s.rootBonds = j.value("rootBonds", uint32_t(s.fracture.bonds.size()));
    s.fractureSeed = j.value("fractureSeed", 1u);
    if (!unpack(j, "rootOf", s.rootOf)) {
        why = "\"rootOf\" is not base64 numbers";
        return false;
    }
    if (j.contains("options") && j["options"].is_object()) optionsOf(j["options"], s.options);
    if (!j.contains("bodies") || !j["bodies"].is_array()) {
        why = "a breakable has no \"bodies\"";
        return false;
    }
    for (const json& bj : j["bodies"]) {
        RigidBreakables::Snapshot::Body b;
        if (!unpack(bj, "chunks", b.chunks)) {
            why = "a body's pieces are not base64 numbers";
            return false;
        }
        if (b.chunks.empty() || std::any_of(b.chunks.begin(), b.chunks.end(), [&](uint32_t c) { return c >= s.fracture.chunks.size(); })) {
            why = "a body names a piece the breakable does not have";
            return false;
        }
        b.position = vec3Of(bj, "pos");
        b.rotation = quatOf(bj, "rot");
        b.fixed = bj.value("fixed", false);
        b.asBuilt = bj.value("built", false);
        s.bodies.push_back(std::move(b));
    }
    if (j.contains("joints") && j["joints"].is_array())
        for (const json& jj : j["joints"]) {
            RigidBreakables::JointInfo ji;
            ji.type = jj.value("type", std::string("nail"));
            ji.partA = jj.value("partA", 0u);
            ji.partB = jj.value("partB", 0u);
            ji.point = vec3Of(jj, "point");
            ji.count = jj.value("count", 1.0f);
            ji.pull = jj.value("pull", 0.0f);
            ji.shear = jj.value("shear", 0.0f);
            ji.surface = jj.value("surface", false);
            s.joints.push_back(std::move(ji));
            s.jointBonds.push_back(jj.contains("bonds") && jj["bonds"].is_array() ? jj["bonds"].get<std::vector<uint32_t>>() : std::vector<uint32_t>{});
        }
    return true;
}

// A texture as the bake keeps it: from the assets folder on ("assets/synty/PolygonTown/Textures/x.png"), not the PC's
// absolute path, so a phone or another PC finds it under its own game, packs or runtime folder (ScriptModule::
// resolveTexture). KD 2026-12-07: the phone's baked wreck had /media/... paths, its walls came out white.
std::string bakedTexturePath(const std::string& path) {
    if (path.empty() || path.front() != '/') {
        if (path.size() < 3 || path[1] != ':') return path; // relative already (a Windows drive is absolute too)
    }
    std::string p = path;
    std::replace(p.begin(), p.end(), '\\', '/');
    const size_t at = p.find("/assets/");
    return at == std::string::npos ? path : p.substr(at + 1);
}

json lookJson(const BreakableLook& l) {
    // Corners as columns of 11 floats: position, colour, normal, uv.
    std::vector<float> corners;
    corners.reserve(l.corners.size() * 11);
    for (const Vertex& v : l.corners)
        corners.insert(corners.end(), { v.position.x, v.position.y, v.position.z, v.color.x, v.color.y, v.color.z, v.normal.x, v.normal.y,
                                        v.normal.z, v.uv.x, v.uv.y });
    json j{ { "corners", pack(corners) }, { "size", vec(l.size) }, { "centre", vec(l.centre) } };
    if (!l.uv.empty()) j["uv"] = pack(l.uv);
    if (!l.triangleTexture.empty()) j["triangleTexture"] = pack(l.triangleTexture);
    if (!l.triangleTint.empty()) j["triangleTint"] = pack(l.triangleTint);
    if (!l.textures.empty()) {
        std::vector<std::string> kept;
        kept.reserve(l.textures.size());
        for (const std::string& t : l.textures) kept.push_back(bakedTexturePath(t));
        j["textures"] = kept;
    }
    if (!l.asset.empty()) j["asset"] = l.asset;
    return j;
}

bool lookOf(const json& j, BreakableLook& l, std::string& why) {
    std::vector<float> corners;
    if (!unpack(j, "corners", corners) || corners.size() % 11 != 0 || !unpack(j, "uv", l.uv) || !unpack(j, "triangleTexture", l.triangleTexture) ||
        !unpack(j, "triangleTint", l.triangleTint)) {
        why = "a look's corners are not whole";
        return false;
    }
    l.corners.resize(corners.size() / 11);
    for (size_t i = 0; i < l.corners.size(); ++i) {
        const float* v = &corners[i * 11];
        Vertex& c = l.corners[i];
        c.position = { v[0], v[1], v[2] };
        c.color = { v[3], v[4], v[5] };
        c.normal = { v[6], v[7], v[8] };
        c.uv = { v[9], v[10] };
    }
    l.size = vec3Of(j, "size", glm::vec3(1.0f));
    l.centre = vec3Of(j, "centre");
    if (j.contains("textures") && j["textures"].is_array()) l.textures = j["textures"].get<std::vector<std::string>>();
    l.asset = j.value("asset", std::string());
    return true;
}

} // namespace

std::string bakeBase64(const void* data, size_t size) {
    const auto* p = static_cast<const uint8_t*>(data);
    std::string out;
    out.reserve((size + 2) / 3 * 4);
    for (size_t i = 0; i < size; i += 3) {
        const uint32_t n = (uint32_t(p[i]) << 16) | (i + 1 < size ? uint32_t(p[i + 1]) << 8 : 0u) | (i + 2 < size ? uint32_t(p[i + 2]) : 0u);
        out += kB64[(n >> 18) & 63];
        out += kB64[(n >> 12) & 63];
        out += i + 1 < size ? kB64[(n >> 6) & 63] : '=';
        out += i + 2 < size ? kB64[n & 63] : '=';
    }
    return out;
}

bool bakeUnbase64(const std::string& text, std::vector<uint8_t>& out) {
    out.clear();
    if (text.size() % 4 != 0) return false;
    auto value = [](char c) -> int {
        if (c >= 'A' && c <= 'Z') return c - 'A';
        if (c >= 'a' && c <= 'z') return c - 'a' + 26;
        if (c >= '0' && c <= '9') return c - '0' + 52;
        if (c == '+') return 62;
        if (c == '/') return 63;
        return -1;
    };
    out.reserve(text.size() / 4 * 3);
    for (size_t i = 0; i < text.size(); i += 4) {
        int v[4];
        int pad = 0;
        for (int k = 0; k < 4; ++k) {
            const char c = text[i + size_t(k)];
            if (c == '=' && i + 4 == text.size() && k >= 2) {
                v[k] = 0;
                ++pad;
                continue;
            }
            if (pad) return false; // a letter after '='
            v[k] = value(c);
            if (v[k] < 0) return false;
        }
        const uint32_t n = (uint32_t(v[0]) << 18) | (uint32_t(v[1]) << 12) | (uint32_t(v[2]) << 6) | uint32_t(v[3]);
        out.push_back(uint8_t(n >> 16));
        if (pad < 2) out.push_back(uint8_t((n >> 8) & 0xFF));
        if (pad < 1) out.push_back(uint8_t(n & 0xFF));
    }
    return true;
}

std::string bakedBreakablesJson(const std::vector<BakedBreakable>& items, const std::string& name) {
    json j;
    j["kind"] = "khymera.wreck";
    j["version"] = kBakedBreakablesVersion;
    if (!name.empty()) j["name"] = name;
    // Looks shared by several breakables (furniture of one model) are written once.
    std::map<const BreakableLook*, size_t> lookIndex;
    json looks = json::array();
    json list = json::array();
    for (const BakedBreakable& b : items) {
        json bj;
        if (b.from >= 0) bj["from"] = b.from;
        if (!b.material.empty()) bj["material"] = b.material;
        bj["color"] = vec(b.color);
        if (b.glass) bj["glass"] = true;
        if (b.crumbs) bj["crumbs"] = true;
        if (b.layers != 1u) bj["layers"] = b.layers;
        if (!b.chunkColors.empty()) bj["chunkColors"] = pack(b.chunkColors);
        if (!b.chunkChar.empty()) bj["chunkChar"] = pack(b.chunkChar);
        if (b.model) {
            auto [it, fresh] = lookIndex.emplace(b.model.get(), looks.size());
            if (fresh) looks.push_back(lookJson(*b.model));
            bj["look"] = it->second;
            bj["modelScale"] = vec(b.modelScale);
            if (!b.partModelled.empty()) bj["partModelled"] = pack(b.partModelled);
        }
        bj["rigid"] = snapshotJson(b.rigid);
        list.push_back(std::move(bj));
    }
    j["looks"] = std::move(looks);
    j["breakables"] = std::move(list);
    return j.dump();
}

bool readBakedBreakables(const std::string& text, std::vector<BakedBreakable>& out, std::string* why) {
    out.clear();
    std::string reason;
    auto fail = [&](const std::string& r) {
        if (why) *why = r;
        out.clear();
        return false;
    };
    json j = json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return fail("not JSON");
    if (j.value("kind", std::string()) != "khymera.wreck") return fail("not a baked wreck (no \"kind\": \"khymera.wreck\")");
    if (j.value("version", 0) > kBakedBreakablesVersion) return fail("made by a newer engine (version " + std::to_string(j.value("version", 0)) + ")");
    std::vector<std::shared_ptr<const BreakableLook>> looks;
    try {
        if (j.contains("looks") && j["looks"].is_array())
            for (const json& lj : j["looks"]) {
                auto look = std::make_shared<BreakableLook>();
                if (!lookOf(lj, *look, reason)) return fail(reason);
                looks.push_back(std::move(look));
            }
        if (!j.contains("breakables") || !j["breakables"].is_array()) return fail("no \"breakables\" list");
        for (const json& bj : j["breakables"]) {
            BakedBreakable b;
            b.from = bj.value("from", -1);
            if (b.from >= int(j["breakables"].size())) return fail("a breakable is crumbled from one the file does not have");
            b.material = bj.value("material", std::string());
            b.color = vec3Of(bj, "color", glm::vec3(1.0f));
            b.glass = bj.value("glass", false);
            b.crumbs = bj.value("crumbs", false);
            b.layers = bj.value("layers", 1u);
            if (!unpack(bj, "chunkColors", b.chunkColors)) return fail("a breakable's colours are not base64 numbers");
            if (!unpack(bj, "chunkChar", b.chunkChar)) return fail("a breakable's char is not base64 numbers");
            if (bj.contains("look")) {
                const int look = bj["look"].get<int>();
                if (look < 0 || look >= int(looks.size())) return fail("a breakable names a look the file does not have");
                b.model = looks[size_t(look)];
                b.modelScale = vec3Of(bj, "modelScale", glm::vec3(1.0f));
                if (!unpack(bj, "partModelled", b.partModelled)) return fail("a breakable's parts are not base64 numbers");
            }
            if (!bj.contains("rigid") || !snapshotOf(bj["rigid"], b.rigid, reason)) return fail(reason.empty() ? "a breakable has no \"rigid\"" : reason);
            out.push_back(std::move(b));
        }
    } catch (const std::exception& e) {
        return fail(std::string("a value of the wrong kind: ") + e.what());
    }
    return true;
}

} // namespace khy
